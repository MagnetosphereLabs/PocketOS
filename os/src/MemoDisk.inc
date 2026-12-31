namespace memoIO {
namespace {
constexpr char folder[]=POCKET_MOUNT "/Pocket/Voice/Memos";
constexpr long dataAt=1024;
constexpr uint32_t metaBase=0x80000000u;
static_assert(dataAt+uint64_t(limit)*sizeof(Stored)<0x7fffffffu);
static_assert(sizeof(Item)<=frameBytes&&sizeof(Stored)+sizeof(Header)<=512);
void filename(char (&s)[72],uint32_t id){
 snprintf(s,sizeof s,"%s/%08lX.M09",folder,(unsigned long)id);
}
static bool allowed(const Item& i){
 if(!i.id||!i.revision||i.nmark>marks||i.first>i.frames||i.last>i.frames||
    i.frames>limit||(i.first>=i.end()&&i.frames)||!i.label[0]||i.label[40])return false;
 for(char c:i.label)if(c&& (c<32||c>126))return false;
 for(unsigned j=0;j<i.nmark;++j)if(i.mark[j]>=i.frames)return false;
 return true;
}
struct MemoFile {
 FILE* file=nullptr;
 uint8_t key[32]{};
 uint32_t cursor=0,end=0;
 bool sync(){return !fflush(file)&&!fsync(fileno(file));}
 bool close(){
  wipe(key,sizeof key);
  if(!file)return true;
  FILE* f=file;file=nullptr;return !fclose(f);
 }
 ~MemoFile(){close();}
 static Header prefix(const Item& i){
  Header h{};memcpy(h.magic,"PCKM09SD",8);h.file=i.id;
  memcpy(h.salt,i.salt,16);return h;
 }
 bool saveSlot(const Item& i){
  if(!allowed(i))return false;
  const auto h=prefix(i);
  const unsigned slot=(i.revision-1)&1u;
  uint8_t raw[frameBytes]{};memcpy(raw,&i,sizeof i);Stored r;
  const bool ok=cryptFrame(true,key,metaBase+slot,r,raw,r.cipher);
  wipe(raw,sizeof raw);
  return ok&&!fseek(file,slot*512,SEEK_SET)&&
   fwrite(&h,1,sizeof h,file)==sizeof h&&fwrite(&r,1,sizeof r,file)==sizeof r&&sync();
 }
 bool readSlot(uint32_t id,unsigned slot,Item& i){
  Header h{};Stored r;
  clearerr(file);
  if(fseek(file,slot*512,SEEK_SET)||fread(&h,1,sizeof h,file)!=sizeof h||
     h.file!=id||memcmp(h.magic,"PCKM09SD",8)||
     fread(&r,1,sizeof r,file)!=sizeof r||!derive(key,h))return false;
  uint8_t raw[frameBytes]{};
  bool ok=cryptFrame(false,key,metaBase+slot,r,r.cipher,raw);
  if(ok)memcpy(&i,raw,sizeof i);
  wipe(raw,sizeof raw);
  return ok&&allowed(i)&&i.id==id&&!memcmp(h.salt,i.salt,16)&&((i.revision-1)&1u)==slot;
 }
 bool seek(uint32_t n){
  if(n>limit||fseek(file,dataAt+long(n*sizeof(Stored)),SEEK_SET))return false;
  cursor=n;
  return true;
 }
 bool append(const uint8_t* p){
  if(cursor>=limit||!Dvi::valid(p))return false;
  Stored r;
  if(!cryptFrame(true,key,cursor,r,p,r.cipher)||fwrite(&r,1,sizeof r,file)!=sizeof r)return false;
  ++cursor;

  return cursor%250||sync();
 }
 bool readFrame(uint8_t* dst){
  Stored r;
  if(cursor>=end||fread(&r,1,sizeof r,file)!=sizeof r||
     !cryptFrame(false,key,cursor,r,r.cipher,dst)||!Dvi::valid(dst)){
   wipe(dst,frameBytes);return false;
  }
  ++cursor;return true;
 }
 bool create(Item& i){
  if(!present()||!secret()||!i.id||i.frames||i.revision||
     !ensureDir(POCKET_MOUNT "/Pocket")||!ensureDir(POCKET_MOUNT "/Pocket/Voice")||
     !ensureDir(folder)||!randomBytes(i.salt,16)||!derive(key,prefix(i)))return false;
  char name[72];filename(name,i.id);
  file=fopen(name,"wbx");
  if(!file)return false;

  static const uint8_t pad[128]{};
  i.revision=1;
  bool ok=true;
  for(int pos=0;ok&&pos<dataAt;pos+=sizeof pad)ok=fwrite(pad,1,sizeof pad,file)==sizeof pad;
  if(ok&&saveSlot(i)&&seek(0))return true;
  close();unlink(name);return false;
 }
 bool load(uint32_t id,Item& out,bool write=false){
  if(!present()||!secret()||!id)return false;
  char name[72];filename(name,id);
  file=fopen(name,write?"r+b":"rb");if(!file)return false;
  Item a{},b{};bool left=readSlot(id,0,a),right=readSlot(id,1,b);
  if(!left&&!right)return false;
  out=left&&(!right||a.revision>b.revision)?a:b;
  clearerr(file);

  if(!derive(key,prefix(out)))return false;
  struct stat info{};
  if(fstat(fileno(file),&info)!=0)return false;
  const auto len=info.st_size;
  if(len<dataAt||uint64_t(len)>dataAt+uint64_t(limit)*sizeof(Stored))return false;
  end=(len-dataAt)/sizeof(Stored);
  if(end!=out.frames&&end){

   uint8_t raw[frameBytes];
   const auto count=end;
   for(;;){
    if(!seek(end-1))return false;
    if(readFrame(raw)){wipe(raw,sizeof raw);break;}
    if(ferror(file)||end<=1||count-end>=2)return false;
    --end;
   }
  }
  out.frames=end;return allowed(out);
 }
 bool finalize(Item& seed){
  if(!sync())return false;
  if(!cursor||cursor==seed.frames)return true;
  Item sealed=seed;sealed.frames=cursor;++sealed.revision;
  if(!saveSlot(sealed))return false;
  seed=sealed;return true;
 }
 bool reopen(const Item& expected,uint32_t offset,bool recording){
  Item saved{};
  if(!load(expected.id,saved,recording)||expected.frames!=saved.frames||
     memcmp(saved.salt,expected.salt,16)||saved.revision!=expected.revision)return false;
  if(recording){
   if(saved.first||saved.last||offset!=end||end>=limit)return false;
  }else{
   end=saved.end();
   if(offset<saved.first||offset>=end)return false;
  }
  return seek(offset);
 }
 bool edit(Item& item,bool erase){
  Item saved{};
  if(!load(item.id,saved,!erase)||memcmp(item.salt,saved.salt,16)||
     saved.revision!=item.revision||saved.frames!=item.frames)return false;
  if(erase){
   char name[72];filename(name,item.id);return close()&&!unlink(name);
  }
  ++item.revision;
  return saveSlot(item)&&close();
 }
};
static uint32_t parseName(const char* p){
 if(strlen(p)!=12||strcasecmp(p+8,".M09"))return 0;
 uint32_t id=0;
 for(unsigned j=0;j<8;++j){
  unsigned c=unsigned(p[j]);
  if(c>='0'&&c<='9')c-='0';
  else if((c|32)>='a'&&(c|32)<='f')c=(c|32)-'a'+10;
  else return 0;
  id=id*16+c;
 }
 return id;
}

struct Job {
 Request req{};
 DIR* dir=nullptr;
 uint32_t pivot=0;
 bool scanned=false;
 unsigned reading=0;
 ~Job(){if(dir)closedir(dir);wipe(&req,sizeof req);}
 void visit(uint32_t id){
  if(!id)return;
  auto& q=req;
  q.ceiling=std::max(q.ceiling,id);++q.count;
  bool newer=q.action==Newer;
  if(q.action==Older&&id>=pivot){++q.above;return;}
  if(newer&&id<=pivot)return;
  if(newer)++q.above;
  unsigned pos=0;
  while(pos<q.rows&&q.row[pos].id>id)++pos;
  if(q.rows==visible&&newer){
   if(!pos)return;
   for(unsigned a=1;a<q.rows;++a)q.row[a-1].id=q.row[a].id;
   --pos;--q.rows;
  }
  if(pos>=visible)return;
  if(q.rows<visible)++q.rows;
  for(unsigned a=q.rows-1;a>pos;--a)q.row[a].id=q.row[a-1].id;
  q.row[pos].id=id;
 }
 bool step(){
  if(!present()||!secret())return true;
  auto& q=req;
  if(q.action==Update||q.action==Erase){
   MemoFile disk;
   q.ok=disk.edit(q.row[0],q.action==Erase);return true;
  }
  if(!scanned){
   if(!dir){
    dir=opendir(folder);
    if(!dir){q.ok=errno==ENOENT;return true;}
   }
   for(unsigned k=0;k<24;++k){
    errno=0;
    const auto f=readdir(dir);
    if(!f){
     if(errno)return true;
     if(closedir(dir)){dir=nullptr;return true;}
     dir=nullptr;scanned=true;
     if(q.action==Newer)q.above-=q.rows;
     break;
    }
    visit(parseName(f->d_name));
   }
   return false;
  }
  if(reading<q.rows){
   Item& target=q.row[reading++];
   const uint32_t id=target.id;
   MemoFile disk;
   if(!disk.load(id,target)){target={};target.id=id;}
   return false;
  }
  q.ok=true;return true;
 }
};
static std::atomic<Job*> mailbox{},reply{};
static std::atomic<bool> working{false},ignore{false};
}
bool busy(){return working.load();}
bool submit(Action action,const Item& item){
 if(busy()||reply.load())return false;
 auto* j=new(std::nothrow) Job;
 if(!j)return false;
 j->req.action=action;j->pivot=item.id;
 if(action==Update||action==Erase)j->req.row[0]=item;
 ignore=false;mailbox=j;working=true;return true;
}
bool take(Request& q){
 Job* j=reply.exchange(nullptr);if(!j)return false;
 q=j->req;delete j;return true;
}
void dismiss(){ignore=true;delete reply.exchange(nullptr);}
void service(){
 if(!working.load())return;
 Job* j=mailbox.load();
 if(j){
  const bool read=j->req.action!=Update&&j->req.action!=Erase;
  if(read&&ignore.load())delete j;
  else if(!j->step())return;
  else{
   reply.store(j);
   if(ignore.load())delete reply.exchange(nullptr);
  }
 }
 mailbox=nullptr;working=false;
}
}
