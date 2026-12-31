#pragma once

namespace contactbook {
struct Record {
 uint32_t magic,revision;
 Contact person;
 uint8_t slot,alternate;
 uint32_t checksum;
};
#if POCKET_PRIVATE_FILES
static_assert(pfs::footprint(sizeof(Record))<=4096,"One sealed contact per cluster");
#else
static_assert(sizeof(Record)<=4096,"One internal cluster per contact");
#endif
inline uint32_t integrity(const Record& r){
 uint32_t crc=~0u;
 auto bytes=reinterpret_cast<const uint8_t*>(&r);
 for(size_t i=0;i<offsetof(Record,checksum);i++){
  crc^=bytes[i];
  for(int b=0;b<8;b++)crc=(crc>>1)^((crc&1)?0xedb88320u:0u);
 }
 return ~crc;
}
struct Volume {
 char path[48]="0:/Pocket/Data/Contacts";
 static constexpr int base=23;
 bool sd;
 bool open(bool onCard){
  sd=onCard;
  if(sd){if(!storage::mounted()||!storage::sameCard())return false;path[0]='0';}
  else{if(!pocketfiles::ready())return false;path[0]=pocketfiles::drive()[0];}
  path[base]='\0';
  return true;
 }

 int root(bool create){
  FILINFO f{};
  for(int len:{9,14,base}){
   const char ch=path[len];path[len]=0;
   FRESULT rc=pfs::info(path,&f);
   if(rc==FR_NO_FILE&&create&&pfs::mkdir(path)==FR_OK)rc=pfs::info(path,&f);
   bool valid=rc==FR_OK&&(f.fattrib&AM_DIR)&&!(f.fattrib&(AM_HID|AM_SYS|AM_RDO))
              &&!strcasecmp(strrchr(path,'/')+1,f.fname);
   path[len]=ch;
   if(!valid)return rc==FR_NO_FILE?0:-1;
  }
  return 1;
 }
 void target(int id,bool b){
  snprintf(path+base,sizeof path-base,"/C%03d%c.PCB",id,b?'B':'A');
 }
 int status(){
  FILINFO f{};
  FRESULT rc=pfs::info(path,&f);
  if(rc==FR_NO_FILE)return 0;
  if(rc!=FR_OK||f.fattrib&(AM_DIR|AM_RDO|AM_HID|AM_SYS)||
     strcasecmp(strrchr(path,'/')+1,f.fname)||f.fsize!=sizeof(Record))return -1;
  return 1;
 }
};
static_assert(sizeof("0:/Pocket/Data/Contacts")-1==Volume::base);
struct Buffer {
 pfs::File file;
 Record disk;
 bool read(Volume& v,int id,bool b,bool stage=false,pfs::Directory* dir=nullptr){
  if(!stage)v.target(id,b);
#if POCKET_PRIVATE_FILES
  if(dir){
   if(pfs::openListed(&file,dir)!=FR_OK)return false;
   if(pfs::size(&file)!=sizeof disk){pfs::close(&file);return false;}
  }else
#endif
  if(v.status()!=1||pfs::open(&file,v.path,FA_READ)!=FR_OK)return false;
  UINT got=0;
  bool ok=pfs::read(&file,&disk,sizeof disk,&got)==FR_OK&&got==sizeof disk;
  return pfs::close(&file)==FR_OK&&ok&&disk.magic==0x31424350&&disk.revision
       &&disk.slot==id&&disk.alternate==uint8_t(b)&&disk.checksum==integrity(disk)&&valid(disk.person);
 }
 bool save(Volume& v,int id,bool b,uint32_t rev,const Contact& c){
  v.target(id,b);
  clear(disk);disk.slot=id;disk.alternate=b;disk.revision=rev;
  disk.magic=0x31424350;disk.person=c;disk.checksum=integrity(disk);

  char destination[sizeof v.path];
  strcpy(destination,v.path);
  bool vacant=false;
  for(int i=0;i<16;i++){
   snprintf(strrchr(v.path,'.'),5,".T%02d",i);
   if(v.status()==0){vacant=true;break;}
  }
  if(!vacant||pfs::open(&file,v.path,FA_WRITE|FA_CREATE_NEW)!=FR_OK)return false;
  UINT put=0;
  bool ok=true;
  ok=ok&&pfs::write(&file,&disk,sizeof disk,&put)==FR_OK&&put==sizeof disk;
  ok=ok&&pfs::sync(&file)==FR_OK;
  ok=pfs::close(&file)==FR_OK&&ok;
  if(!ok||!read(v,id,b,true)||disk.revision!=rev||memcmp(&disk.person,&c,sizeof c)
     ||pfs::move(v.path,destination)!=FR_OK){
   pfs::remove(v.path);return false;
  }
  return true;
 }
 void describe(Entry& e,bool sd){
  e.revision=disk.revision;e.slot=disk.slot;e.alternate=disk.alternate;e.sd=sd;
  copy(e.title,sizeof e.title,disk.person.name);
 }
 bool list(Book& book,Volume& v){
  int ready=v.root(false);
  if(ready!=1)return ready==0;
  pfs::Directory dir{};
  if(pfs::scan(&dir,v.path)!=FR_OK)return false;
  bool ok=true;
  FILINFO info{};
  for(int examined=0;;examined++){
   if(pfs::next(&dir,&info)!=FR_OK){ok=false;break;}
   const char* name=info.fname;
   if(!*name)break;
   if(examined>=2*maxEntries+16){book.warning=true;break;}
   if(strlen(name)!=9||(name[0]!='C'&&name[0]!='c')||strcasecmp(name+5,".PCB"))continue;
   int slot=calendar::decimal(name+1,3);
   if(slot<1||slot>maxEntries||!strchr("AaBb",name[4]))continue;
   bool alt=name[4]=='B'||name[4]=='b';
   if(!read(v,slot,alt,false,&dir)){book.warning=true;continue;}
   int i=0;
   while(i<book.size&&(book.entries[i].slot!=slot||book.entries[i].sd!=v.sd))++i;
   if(i==book.size){
    if(i>=maxEntries){book.warning=true;break;}
    ++book.size;
   }else if(book.entries[i].revision>=disk.revision)continue;
   describe(book.entries[i],v.sd);book.order(i);
  }
  return pfs::finish(&dir)==FR_OK&&ok;
 }
 Result process(Book& book,Work op){
  Volume v{};
  if(op==Scan){
   book.size=0;book.warning=false;
   bool any=false;
   if(v.open(false)){any=list(book,v);if(!any)book.warning=true;}
   if(v.open(true)){if(list(book,v))any=true;else book.warning=true;}
   book.selected=0;book.loaded=any;
   return any?OK:Offline;
  }
  if(op==Commit&&!valid(book.person))return Invalid;
  if(op==Commit&&!book.existing){
   if(book.size>=maxEntries)return Full;
   bool room=pfs::onFlash(sizeof(Record));
   if(!v.open(!room))return Full;
   if(v.root(true)!=1)return IO;
   int slot=1;
   for(;slot<=maxEntries;slot++){
    bool used=false;
    for(int i=0;i<book.size;++i)if(book.entries[i].sd==v.sd&&book.entries[i].slot==slot){used=true;break;}
    if(used)continue;
    v.target(slot,false);if(v.status()!=0)continue;
    v.target(slot,true);if(v.status()==0)break;
   }
   if(slot>maxEntries)return Full;
   if(!save(v,slot,false,1,book.person))return IO;
   describe(book.entries[book.size],v.sd);
   ++book.size;book.order(book.size-1);book.existing=true;
  }else{
   if(book.selected>=book.size)return Changed;
   auto& e=book.entries[book.selected];
   if(!v.open(e.sd)||v.root(false)!=1)return Offline;
   if(!read(v,e.slot,e.alternate)||disk.revision!=e.revision)return Changed;
   if(op==Load){book.person=disk.person;book.existing=true;return OK;}

   v.target(e.slot,!e.alternate);
   int other=v.status();
   if(other!=0&&(!read(v,e.slot,!e.alternate)||disk.revision>=e.revision||pfs::remove(v.path)!=FR_OK))
     return Changed;
   if(op==Erase){
    v.target(e.slot,e.alternate);
    if(pfs::remove(v.path)!=FR_OK)return IO;
    memmove(&e,&e+1,(book.size-1-book.selected)*sizeof e);
    --book.size;
    if(book.selected&&book.selected==book.size)--book.selected;
    book.existing=false;clear(book.person);
   }else{
    if(e.revision==UINT32_MAX)return Full;
    if(!save(v,e.slot,!e.alternate,e.revision+1,book.person))return IO;
    v.target(e.slot,e.alternate);
    if(pfs::remove(v.path)!=FR_OK)book.warning=true;
    describe(e,v.sd);book.order(book.selected);
   }
  }
  if(!v.sd)pocketfiles::refresh();
  return OK;
 }
};
inline Result execute(Book& b,Work op){

 Buffer* buf=new(std::nothrow) Buffer{};
 if(!buf)return IO;
 Result result=buf->process(b,op);
 delete buf;return result;
}
}
