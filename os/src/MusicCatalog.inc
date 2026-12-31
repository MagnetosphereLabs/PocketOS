struct Song {
 u32 id,ordinal,duration;
 char drive;
 int8_t shard;
 char title[65];
};
static_assert(sizeof(Song)==80);
enum class Sort:u8 { Id,Added,Name,Custom };
struct Comparison {
 Sort by;
 bool operator()(const Song& a,const Song& b)const{
  if(by==Sort::Name){
   auto d=strcasecmp(a.title,b.title);
   if(d)return d<0;
  }
  if(by!=Sort::Id&&a.ordinal!=b.ordinal)return a.ordinal<b.ordinal;
  return a.id<b.id;
 }
};
struct Stamp {
 u32 magic=0x31494350,n=0,last=0,a=0,b=0,c=0,kind=0;

 void record(u32 id,char drive,int shard,const u8* token){
  u32 words[3];memcpy(words,token,sizeof words);
  ++n;a+=words[0]^id;b+=words[1]+(u32(drive)<<24)+u32(shard+1);c^=words[2];
 }
 bool matches(const Stamp& s)const{
  return magic==s.magic&&a==s.a&&b==s.b&&c==s.c&&n==s.n;
 }
};

struct Yield {
 void* owner=nullptr;
 void (*hook)(void*)=nullptr;
 u32 since=0;
 bool check(){
  if(u32(millis()-since)<12)return true;
  since=millis();
  {Lock lock;if(closing)return false;}
  if(hook)hook(owner);
  delay(1);
  return true;
 }
};
struct Sequence {

 static constexpr int Run=16;
 const char slot;
 char drive=0;
 int part=0,count=0,used=0,capacity=0;
 Sort by=Sort::Id;
 Song* chunk=nullptr;
 const Song* baseSongs=nullptr;

 u8 offsets[Run]{};
 std::unique_ptr<pfs::File> file;
 bool openFile(const char* name,int mode){
  if(!file)file.reset(new(std::nothrow) pfs::File{});
  return file&&pfs::open(file.get(),name,mode)==FR_OK;
 }
 bool closeFile(){
  bool ok=!file||!file->active||pfs::close(file.get())==FR_OK;
  file.reset();return ok;
 }
 int list=-1;
 bool alpha=false;
 explicit Sequence(char s):slot(s){}
 Sequence(const Sequence&)=delete;
 ~Sequence(){reset();}
 static bool base(char d){
  char path[]="0:/Pocket/Data/Files";path[0]=d;
  FILINFO f{};
  auto rc=pfs::info(path,&f);
  if(rc==FR_NO_FILE)return pfs::mkdir(path)==FR_OK;
  return rc==FR_OK&&(f.fattrib&AM_DIR)&&!(f.fattrib&(AM_HID|AM_SYS|AM_RDO));
 }
 void path(char* out,int which)const{
  snprintf(out,64,"%c:/Pocket/Data/Files/MusicCache/%c%d",drive,slot,which);
 }
 void removePart(int k){
  if(!drive)return;
  char name[64];path(name,k);
  pfs::remove(name);
 }
 void reset(bool keep=false){
  closeFile();baseSongs=nullptr;
  delete[] chunk;chunk=nullptr;
  if(drive&&!keep)removePart(part);
  used=count=part=0;drive=0;list=-1;
 }
 void park(){
  if(file&&!file->writable)closeFile();
 }
 bool start(Sort mode,int expected=Run,const Song* resident=nullptr){
  reset();by=mode;
  if(resident&&expected<=Run){baseSongs=resident;return true;}
  capacity=std::clamp(expected,1,Run);
  chunk=new(std::nothrow) Song[capacity];
  return chunk;
 }
 bool validSize()const{
  return uint64_t(count)*sizeof(Song)<=UINT32_MAX&&
         uint64_t(pfs::size(file.get()))>=uint64_t(count)*sizeof(Song);
 }
 bool reopen(){
  char name[64];path(name,part);
  return openFile(name,FA_READ)&&validSize();
 }

 bool cached(Stamp& saved){
  reset();by=Sort::Id;
  drive=cardOK()?'0':flash();
  char name[64];
  for(part=0;part<2;++part){
   path(name,part);
   if(!openFile(name,FA_READ))continue;
   const u32 bytes=pfs::size(file.get());
   if(bytes>sizeof(saved)&&pfs::seek(file.get(),bytes-sizeof(saved))==FR_OK&&
       readAll(*file,&saved,sizeof saved)&&saved.magic==Stamp{}.magic&&saved.last&&
       uint64_t(saved.n)*sizeof(Song)+sizeof(saved)==bytes){
    count=int(saved.n);park();removePart(1-part);return true;
   }
   closeFile();removePart(part);
  }
  closeFile();drive=0;part=0;return false;
 }
 bool room(size_t n)const{
  if(drive=='0'&&pocketfiles::sd())return usbroom::fits(pfs::footprint(n));
  return pfs::onFlash(n);
 }
 bool flush(){
  if(!used)return true;
  if(!drive){
   drive=cardOK()?'0':flash();
   if(!base(drive))return false;
   removePart(0);removePart(1);
   char name[64];path(name,0);
   if(!room(used*sizeof(Song))||!openFile(name,FA_WRITE|FA_CREATE_NEW))return false;
  }
  if(by!=Sort::Custom)std::sort(chunk,chunk+used,Comparison{by});
  if(!room(used*sizeof(Song))||!writeAll(*file,chunk,used*sizeof(Song)))return false;
  used=0;return true;
 }
 bool append(const Song& s,int pos=-1){
  if(baseSongs){
   if(pos<0||pos>=Run||count>=Run)return false;
   offsets[count++]=u8(pos);return true;
  }
  if(!chunk||(used==capacity&&!flush()))return false;
  chunk[used++]=s;++count;return true;
 }
 static bool at(pfs::File& f,int i,Song& s){
  return pfs::seek(&f,u32(i)*sizeof(Song))==FR_OK&&readAll(f,&s,sizeof s)&&
    s.id&&s.ordinal&&s.duration&&!s.title[64]&&s.title[0]&&
    (s.drive=='0'||s.drive=='1')&&s.shard>=-1&&s.shard<SongShards;
 }
 bool get(int index,Song& s){
  if(index<0||index>=count)return false;
  if(baseSongs){s=baseSongs[offsets[index]];return true;}
  if(chunk){s=chunk[index];return true;}
  if((!file||!file->active)&&!reopen())return false;
  return at(*file,index,s);
 }

 int find(u32 id,Song& s,Yield* cooperate=nullptr){
  int left=0,right=count;
  while(left<right){
   if(cooperate&&!cooperate->check())return -2;
   int i=by==Sort::Id?left+(right-left)/2:left;
   if(!get(i,s))return -2;
   if(s.id==id)return i;
   if(by==Sort::Id&&s.id>id)right=i;
   else left=i+1;
  }
  return -1;
 }
 struct Merge {
  pfs::File out{};
  std::unique_ptr<pfs::File> other;
  Song a{},b{};
  ~Merge(){
   if(out.active)pfs::close(&out);
   if(other&&other->active)pfs::close(other.get());
  }
 };
 bool pass(int width,Yield& cooperate,const Stamp* footer){
  std::unique_ptr<Merge> work(new(std::nothrow) Merge);
  if(!work)return false;
  auto& w=*work;
  char name[64];
  path(name,part);

  if(drive=='0'&&pocketfiles::sd()){
   w.other.reset(new(std::nothrow) pfs::File{});
   if(w.other){
    auto rc=pfs::open(w.other.get(),name,FA_READ);
    if(rc==FR_NOT_ENOUGH_CORE)w.other.reset();
    else if(rc!=FR_OK)return false;
   }
  }
  auto& rightFile=w.other?*w.other:*file;
  path(name,1-part);
  if(!room(size_t(count)*sizeof(Song)+sizeof(Stamp))||
     pfs::open(&w.out,name,FA_WRITE|FA_CREATE_NEW)!=FR_OK)return false;
  bool good=true;
  const Comparison less{by};
  for(int first=0;good&&first<count;first+=2*width){
   int left=first,mid=std::min(count,first+width),right=mid,stop=std::min(count,first+2*width);
   bool av=false,bv=false;
   while(left<mid||right<stop){
    if(!cooperate.check()||
       (left<mid&&!av&&!at(*file,left,w.a))||
       (right<stop&&!bv&&!at(rightFile,right,w.b))){good=false;break;}
    av=left<mid;bv=right<stop;
    if(!bv||(av&&!less(w.b,w.a))){
     good=writeAll(w.out,&w.a,sizeof(Song));++left;av=false;
    }else{
     good=writeAll(w.out,&w.b,sizeof(Song));++right;bv=false;
    }
    if(!good)break;
   }
  }
  if(good&&footer)good=writeAll(w.out,footer,sizeof(*footer));
  if(pfs::close(&w.out)!=FR_OK)good=false;
  if(w.other)pfs::close(w.other.get());
  if(!good){removePart(1-part);return false;}
  closeFile();removePart(part);part=1-part;
  return reopen();
 }
 bool drop(int index,Yield& cooperate){
  if(index<0||index>=count)return false;
  if(chunk){
   --count;used=count;memmove(chunk+index,chunk+index+1,(count-index)*sizeof(Song));
   return true;
  }
  std::unique_ptr<pfs::File> out(new(std::nothrow) pfs::File{});
  if(!out||!room(size_t(count-1)*sizeof(Song)))return false;
  char name[64];path(name,1-part);
  if(pfs::open(out.get(),name,FA_WRITE|FA_CREATE_NEW)!=FR_OK)return false;
  bool ok=true;
  for(int i=0;i<count;i++){
   if(i==index)continue;
   Song s{};
   if(!cooperate.check()||!get(i,s)||!writeAll(*out,&s,sizeof(s))){ok=false;break;}
  }
  if(pfs::close(out.get())!=FR_OK)ok=false;
  if(!ok){removePart(1-part);return false;}
  closeFile();removePart(part);part=1-part;--count;
  return reopen();
 }
 bool finish(Yield& cooperate,const Stamp* footer=nullptr){
  if(baseSongs){
   if(by!=Sort::Custom)std::sort(offsets,offsets+count,[&](u8 a,u8 b){
    return Comparison{by}(baseSongs[a],baseSongs[b]);
   });
   return true;
  }
  if(!drive){
   if(by!=Sort::Custom)std::sort(chunk,chunk+used,Comparison{by});
   if(used<capacity){
    auto smaller=used?new(std::nothrow) Song[used]:nullptr;
    if(smaller||!used){
     if(used)memcpy(smaller,chunk,used*sizeof(Song));
     delete[] chunk;chunk=smaller;capacity=used;
    }
   }
   return true;
  }
  if(!flush()||!closeFile())return false;
  delete[] chunk;chunk=nullptr;
  if(!reopen())return false;
  if(by!=Sort::Custom){
   for(int width=Run;width<count;width*=2){
    if(!pass(width,cooperate,2*width>=count?footer:nullptr))return false;
   }
  }
  return true;
 }
};
struct Catalog {
 Sequence ids{'I'},a{'A'},b{'B'};
 Sequence* playing=nullptr;
 Yield cooperate{};
 Stamp saved{};
 bool reuse=false;
 void park(){ids.park();a.park();b.park();}
 void save(){
  ids.reset(true);
  for(auto q:{&a,&b})if(q->list==0)q->reset(true);
 }
 void discardViews(){
  for(auto q:{&a,&b})q->reset();
 }
 bool begin(){
  reuse=ids.cached(saved);
  if(reuse&&saved.kind!=u32(Sort::Id)){ids.reset();reuse=false;}
  for(auto q:{&a,&b}){
   Stamp prev{};
   if(!q->cached(prev))continue;
   if(!reuse||!saved.matches(prev)||(prev.kind!=u32(Sort::Name)&&prev.kind!=u32(Sort::Added))){
    q->reset();continue;
   }
   q->list=0;q->by=Sort(prev.kind);q->alpha=q->by==Sort::Name;
  }
  return reuse||ids.start(Sort::Id);
 }
};

struct ShuffleOrder {
 u32 seed=0,offset=0;
 static u32 blend(u32 x){
  x^=x>>16;x*=0x7feb352du;x^=x>>15;x*=0x846ca68bu;return x^(x>>16);
 }
 u32 map(u32 i,u32 n,bool reverse)const{
  for(int k=0;k<12;k++){
   u32 salt=blend(seed+u32(reverse?11-k:k)*0x9e3779b9u);
   u32 j=(salt%n+n-i)%n;
   if(blend(std::min(i,j)^salt)&1)i=j;
  }
  return i;
 }
 void reset(int n,int first=-1){
  seed=esp_random();offset=first>=0&&n?map(first,n,true):0;
 }
 int at(int cursor,int n)const{
  return n?int(map((offset+cursor)%n,n,false)):0;
 }
};
struct Scan {
 pfs::Directory dir{};
 FILINFO fi{};
 pfs::File file{};
 Stamp stamp{};
 int phase=0,shard=-1;
 bool corrupt=false;
 ~Scan(){pfs::finish(&dir);}
};
