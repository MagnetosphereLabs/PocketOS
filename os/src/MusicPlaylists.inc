#include "USBRoom.h"
namespace pmusic::lists {
class Store {
 using Word=uint32_t;
 static constexpr Word PSM1=0x314d5350u, PSL2=0x324c5350u;
 static constexpr Word Head=8, LabelBytes=33, Row=4+LabelBytes;
 static constexpr Word LegacyLength=Head+16*Row;
 using Path=char[64];
 struct Entry {Word key;char label[LabelBytes];};
 struct Location {
  char drive=0,slot='A';
  bool legacy=false,card=false;
  bool present()const{
   if(card)return pocketfiles::sd()&&storage::mounted();
   return pocketfiles::ready()&&drive==pocketfiles::drive()[0];
  }
  bool safe()const{return present()&&(!card||storage::sameCard());}
  void root(Path& out,Word key)const{
   if(legacy)snprintf(out,sizeof out,"%c:/Pocket/Data/Files",drive);
   else if(key)snprintf(out,sizeof out,"%c:/Pocket/Data/L%02X",drive,unsigned(key&15));
   else snprintf(out,sizeof out,"%c:/Pocket/Data/Lists",drive);
  }
  void path(Path& out,Word key)const{
   root(out,key);
   auto n=strlen(out);
   snprintf(out+n,sizeof out-n,"/%c/%s",slot,legacy?"Player/":"");
   n=strlen(out);
   if(key)snprintf(out+n,sizeof out-n,"L%08lx",(unsigned long)key);
   else strcpy(out+n,"Playlists");
  }
 };
 static bool readAt(pfs::File& f,Word offset,void* dst,unsigned bytes){
  UINT got=0;
  return (f.pos==offset||pfs::seek(&f,offset)==FR_OK)&&
         pfs::read(&f,dst,bytes,&got)==FR_OK&&got==bytes;
 }
 static bool append(pfs::File& f,const void* src,unsigned bytes){
  UINT done=0;
  return pfs::write(&f,src,bytes,&done)==FR_OK&&done==bytes;
 }
 static bool drop(const char* path){
  auto r=pfs::remove(path);
  return r==FR_OK||r==FR_NO_FILE||r==FR_NO_PATH;
 }

 struct Table;
 struct Cursor {
  pfs::File file{};
  Table* owner=nullptr;
  bool (*cooperate)(void*)=nullptr;
  void* context=nullptr;
  Word page=UINT32_MAX;
  bool tick(){return !cooperate||cooperate(context);}
  bool close(){
   owner=nullptr;page=UINT32_MAX;
   return !file.active||pfs::close(&file)==FR_OK;
  }
 } cursor{};
 struct Table {
  Cursor& cursor;
  Location at{};
  const uint8_t* snapshot=nullptr;
  Word key=0,n=0;
  bool close(){return cursor.owner!=this||cursor.close();}
  bool read(Word offset,void* dst,unsigned bytes){
   if(cursor.page!=offset/pfs::Block){
    if(!cursor.tick())return false;
    cursor.page=offset/pfs::Block;
   }
   if(snapshot){memcpy(dst,snapshot+offset,bytes);return true;}
   return readAt(cursor.file,offset,dst,bytes);
  }
  bool reset(){
   bool ok=close();
   at={};key=n=0;
   return ok;
  }
  bool open(bool initial=false){
   if(!at.present())return false;
   if(snapshot||cursor.owner==this)return true;
   if(!cursor.close()||!at.safe())return false;
   Path path;at.path(path,key);
   auto& file=cursor.file;
   if(pfs::open(&file,path,FA_READ)!=FR_OK)return false;
   cursor.owner=this;
   Word h[2];
   bool ok=readAt(file,0,h,Head)&&h[0]==(key||at.legacy?PSM1:PSL2)
      &&(initial||h[1]==n);
   if(ok){
    const uint64_t expected=(!key&&at.legacy)?LegacyLength:
       Head+uint64_t(h[1])*(key?4:Row);
    ok=expected==pfs::size(&file)&&(!at.legacy||h[1]<=(key?256u:16u));
   }
   if(!ok){close();return false;}
   n=h[1];return true;
  }
  bool locate(Word which){
   if(!reset()||(!pocketfiles::ready()&&!pocketfiles::sd()))return false;
   key=which;
   for(bool legacy:{false,true})for(char slot:{'A','B'}){
    Location loc{pocketfiles::ready()?pocketfiles::drive()[0]:'0',slot,legacy,false};
    Path path;loc.path(path,key);
    auto r=pfs::locate(path);
    if(r==FR_NO_FILE||r==FR_NO_PATH)continue;
    if(r!=FR_OK)return false;
    loc.drive=path[0];loc.card=loc.drive=='0'&&pocketfiles::sd();
    at=loc;
    return open(true);
   }
   return !which;
  }
  bool entry(Word i,Entry& e){
   if(key||i>=n||!open())return false;
   const Word k=Head+i*(at.legacy?4:Row);
   const Word name=at.legacy?Head+16*4+i*LabelBytes:k+4;
   return read(k,&e.key,4)&&e.key&&read(name,e.label,LabelBytes)
      &&e.label[0]&&!e.label[LabelBytes-1];
  }
  Word id(Word i){
   Word value=0;
   return key&&i<n&&open()&&read(Head+4*i,&value,4)?value:0;
  }
 };
 Table index{cursor},members{cursor};
 int selected=0;
 bool usable=false;
 const char* message="";
 bool fail(const char* why){message=why;return false;}
 bool unavailable(){return fail("Playlist unavailable. Check microSD.");}
 bool valid(int list)const{return usable&&list>0&&Word(list)<=index.n;}
 bool entry(int list,Entry& e){
  return (valid(list)&&index.entry(Word(list-1),e))||unavailable();
 }
 bool select(int list){
  if(!valid(list))return unavailable();
  if(selected==list)return members.open()||unavailable();
  selected=0;
  Entry e;
  if(!entry(list,e)||!members.locate(e.key))return unavailable();
  selected=list;
  return true;
 }
 static bool parents(const Location& where,Word key){
  Path path;
  for(unsigned i=0;i<3;i++){
   if(i==2)where.root(path,key);
   else snprintf(path,sizeof path,"%c:/Pocket%s",where.drive,i?"/Data":"");
   FILINFO fi{};
   auto rc=pfs::info(path,&fi);
   if(rc==FR_NO_FILE&&pfs::mkdir(path)==FR_OK)rc=pfs::info(path,&fi);
   if(rc!=FR_OK||!(fi.fattrib&AM_DIR)||(fi.fattrib&(AM_SYS|AM_HID|AM_RDO)))return false;
  }
  return true;
 }
 bool verify(pfs::File& f,const char* path,Word bytes,const Word (&header)[2]){
  if(pfs::open(&f,path,FA_READ)!=FR_OK)return false;
  Word found[2];
  bool ok=pfs::size(&f)==bytes&&readAt(f,0,found,Head)&&!memcmp(found,header,Head);

  uint8_t sample;
  for(Word p=pfs::Block;ok&&p<bytes;p+=pfs::Block)ok=cursor.tick()&&readAt(f,p,&sample,1);
  return pfs::close(&f)==FR_OK&&ok;
 }
 static bool install(Table& src,Location target,const char* stage){
  const Word key=src.key;
  Path final,from,backup;
  target.path(final,key);
  const bool had=src.at.drive!=0;
  bool moved=false;
  if(!src.close()||!target.safe())return false;
  if(had){
   if(!src.at.safe())return false;
   src.at.path(from,key);
   auto old=src.at;old.slot='B';old.path(backup,key);
   if(src.at.slot=='A'){
    if(!drop(backup)||pfs::move(from,backup)!=FR_OK)return false;
    moved=true;
   }
  }
  if(!target.safe()||pfs::move(stage,final)!=FR_OK){
   if(moved&&(!src.at.safe()||pfs::move(backup,from)!=FR_OK))src.at.slot='B';
   return false;
  }
  if(had&&src.at.safe())drop(backup);
  return true;
 }

 template<class Emit> bool replace(Table& src,Word n,Emit emit){
  const uint64_t size=Head+uint64_t(n)*(src.key?4:Row);
  if(pfs::footprint(size)>UINT32_MAX)return fail("Playlist exceeds the filesystem size");
  if(src.at.drive&&!src.open())return unavailable();
  const Word bytes=Word(size);
  const Word oldBytes=src.at.drive?pfs::size(&cursor.file):0;
  bool internal=pocketfiles::ready()&&!src.at.card&&
    (src.at.drive?pfs::fitsRewrite(oldBytes,bytes):pfs::onFlash(bytes));
  if(!internal&&(!pocketfiles::sd()||!usbroom::fits(pfs::footprint(size))))return fail("No space. Check microSD.");
  Location target{internal?pocketfiles::drive()[0]:'0','T',false,!internal};
  if(!target.safe()||!parents(target,src.key))return unavailable();
  Path stage;target.path(stage,src.key);

  struct Snapshot {
   Table& source;
   ~Snapshot(){delete[] source.snapshot;source.snapshot=nullptr;}
  } cleanup{src};
  if(oldBytes&&internal&&oldBytes<=1032){
   auto data=new(std::nothrow) uint8_t[oldBytes];
   if(!data)return fail("Low memory. Close another app.");
   src.snapshot=data;
   bool copied=readAt(cursor.file,0,data,oldBytes);
   if(!src.close()||!copied)return unavailable();
  }
  pfs::File f{};
  if(!drop(stage)||pfs::open(&f,stage,FA_WRITE|FA_CREATE_NEW)!=FR_OK)
   return fail("Cannot create playlist file");
  Word h[2]={src.key?PSM1:PSL2,n};
  bool ok=append(f,h,Head)&&emit(f)&&pfs::size(&f)==bytes;
  if(!src.close())ok=false;
  target.slot='A';
  if(pfs::close(&f)!=FR_OK||!ok||!verify(f,stage,bytes,h)||!install(src,target,stage)){
   if(target.safe())drop(stage);
   return fail("Playlist save failed. Check storage.");
  }
  if(internal||(!src.at.card&&src.at.drive))pocketfiles::refresh();
  src.at=target;src.n=n;
  return true;
 }
 static bool writeEntry(pfs::File& out,const Entry& e){
  return append(out,&e.key,4)&&append(out,e.label,LabelBytes);
 }
 bool rewrite(int list,const Entry* value){

  const Word n=!list?index.n+1:!value?index.n-1:index.n;
  return replace(index,n,[&](pfs::File& out){
   for(Word i=0;i<index.n;i++){
    Entry e;
    if(!index.entry(i,e))return false;
    auto item=i+1==Word(list)?value:&e;
    if(item&&!writeEntry(out,*item))return false;
   }
   return list||writeEntry(out,*value);
  });
 }
 bool unique(int except,const char* text,Entry& next){
  if(!usable)return unavailable();
  if(!text||!*text||strlen(text)>32||strspn(text," ")==strlen(text))
   return fail("Enter a playlist name");
  for(auto c=text;*c;c++)if((unsigned char)*c<32)return fail("Enter a playlist name");

  Word largest=0;
  if(!except)next.key=esp_random();
  for(Word i=0;i<index.n;i++){
   Entry row;
   if(!index.entry(i,row))return unavailable();
   if(i+1==Word(except))next.key=row.key;
   else if(!strcasecmp(text,row.label))return fail("Playlist already exists");
   if(!except&&next.key==row.key)next.key=0;
   if(row.key>largest)largest=row.key;
  }
  if(!next.key){
   next.key=largest+1;
   if(!next.key){
    next.key=1;
    while(number(next.key))++next.key;
    if(*message)return false;
   }
  }
  strcpy(next.label,text);
  return true;
 }
 void removeMemberFile(Word id){
  for(bool legacy:{false,true})for(char slot:{'A','B'}){
   Location at{pocketfiles::ready()?pocketfiles::drive()[0]:'0',slot,legacy,false};
   Path path;at.path(path,id);
   if(pfs::locate(path)==FR_OK&&(path[0]!='0'||!pocketfiles::sd()||
      (storage::mounted()&&storage::sameCard())))drop(path);
  }
  if(pocketfiles::ready())pocketfiles::refresh();
 }
 bool change(int list,Word id,bool adding){
  message="";
  if(!id)return fail("Track unavailable");
  int at=find(list,id);
  if(*message)return false;
  if(adding&&at>=0)return fail("Already in playlist");
  if(!adding&&at<0)return fail("Track unavailable");
  return replace(members,adding?members.n+1:members.n-1,[&](pfs::File& out){
   for(Word i=0;i<members.n;i++){
    Word v=members.id(i);
    if(!v||(i!=Word(at)&&!append(out,&v,4)))return false;
   }
   return !adding||append(out,&id,4);
  });
 }
public:
 Store()=default;
 Store(const Store&)=delete;
 Store& operator=(const Store&)=delete;
 ~Store(){end();}

 void onSlice(bool (*callback)(void*),void* ctx){
  cursor.cooperate=callback;cursor.context=ctx;
 }
 bool begin(){
  end();
  if(!index.locate(0)){release();return unavailable();}
  if(index.at.legacy){
   Word keys[16];
   for(Word i=0;i<index.n;i++){
    Entry row;
    if(!index.entry(i,row)){release();return unavailable();}
    for(Word j=0;j<i;j++)if(keys[j]==row.key){release();return unavailable();}
    keys[i]=row.key;
   }
  }
  if(!release())return unavailable();
  usable=true;
  return true;
 }

 bool release(){return cursor.close();}
 void end(){
  members.reset();index.reset();selected=0;usable=false;message="";
 }
 int count()const{return usable?int(index.n):0;}
 Word key(int list){
  message="";Entry e;
  return entry(list,e)?e.key:0;
 }
 int number(Word id){
  message="";
  if(!usable||!id)return 0;
  for(Word i=0;i<index.n;i++){
   Entry row;
   if(!index.entry(i,row)){unavailable();return 0;}
   if(row.key==id)return int(i+1);
  }
  return 0;
 }
 bool label(int list,char (&name)[LabelBytes]){
  message="";name[0]=0;
  Entry e;
  if(!entry(list,e))return false;
  memcpy(name,e.label,LabelBytes);return true;
 }
 bool create(const char* name){
  message="";
  Entry e{};
  if(!unique(0,name,e))return false;
  if(!release())return fail("Cannot create playlist");

  for(char slot:{'A','B'}){
   Location loc{pocketfiles::ready()?pocketfiles::drive()[0]:'0',slot,false,false};
   Path path;loc.path(path,e.key);
   auto rc=pfs::locate(path);
   if(rc!=FR_NO_FILE&&rc!=FR_NO_PATH)return fail("Cannot create playlist");
  }
  selected=0;
  if(!members.reset())return unavailable();
  members.key=e.key;
  if(!replace(members,0,[](pfs::File&){return true;}))return false;
  if(!rewrite(0,&e)){
   Path path;members.at.path(path,e.key);
   if(members.at.safe())drop(path);
   members.reset();
   return false;
  }
  selected=count();
  return true;
 }
 bool rename(int list,const char* name){
  message="";Entry next{};
  if(!valid(list))return unavailable();
  return unique(list,name,next)&&rewrite(list,&next);
 }
 bool erase(int list){
  Word id=key(list);
  if(!id)return false;
  selected=0;
  if(!members.reset())return unavailable();
  if(!rewrite(list,nullptr))return false;
  removeMemberFile(id);
  return true;
 }
 int length(int list){message="";return select(list)?int(members.n):-1;}
 Word song(int list,int i){
  message="";
  if(!select(list)||i<0||Word(i)>=members.n)return 0;
  Word id=members.id(Word(i));
  if(!id)unavailable();
  return id;
 }
 int find(int list,Word id){
  message="";
  if(!select(list))return -1;
  for(Word i=0;i<members.n;i++){
   Word v=members.id(i);
   if(!v){unavailable();return -1;}
   if(v==id)return int(i);
  }
  return -1;
 }
 bool add(int list,Word id){return change(list,id,true);}
 bool remove(int list,Word id){return change(list,id,false);}
 bool swap(int list,int i,int j){
  message="";
  if(!select(list))return false;
  if(i<0||j<0||Word(i)>=members.n||Word(j)>=members.n)return fail("Track unavailable");
  if(i==j)return true;
  Word a=members.id(i),b=members.id(j);
  if(!a||!b)return unavailable();
  return replace(members,members.n,[&](pfs::File& out){
   for(Word k=0;k<members.n;k++){
    Word v=members.id(k);
    if(!v)return false;
    if(k==Word(i))v=b;
    else if(k==Word(j))v=a;
    if(!append(out,&v,4))return false;
   }
   return true;
  });
 }
 const char* error()const{return message;}
};
static_assert(sizeof(Store)<=736,"Music playlist cache must remain fixed-size");
}
