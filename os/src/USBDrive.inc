#include "USBDrive.h"
namespace pmusic::usb {
namespace {
std::atomic<bool> persistent{};
constexpr char folderPath[48]="0:/Pocket/Data/USBDrive";
constexpr char keyPath[48]="0:/Pocket/Data/USBDrive/VOLUME.KEY";
constexpr char exKeyPath[48]="0:/Pocket/Data/USBDrive/EXFAT.KEY";
constexpr char stagePath[48]="0:/Pocket/Data/USBDrive/PREP.KEY";
constexpr char exKeyLabel[]="PocketOS USB Drive 2";
constexpr char keyLabel[]="PocketOS USB Drive 1";
static_assert(sizeof keyLabel==sizeof exKeyLabel);
constexpr uint64_t chunkBytes=PagesPerFile*Page;
constexpr Word minBlocks=67584;
constexpr Word packetHeader=sizeof Signature+64+28;
struct Space {
 Word unit=0;
 uint64_t budget=0,maximum=0;
 bool refresh(){
  FATFS* fs=nullptr;
  DWORD n=0;
  char root[5]="0:";
  if(f_getfree(root,&n,&fs)!=FR_OK||!fs||!fs->csize||fs->n_fatent<3||
     n>Word(fs->n_fatent-2))return false;
  unit=fs->csize*Sector;
  const uint64_t margin=std::max<uint64_t>(unit*8,128*1024);
  uint64_t room=usbroom::available(uint64_t(unit)*n,unit);
  budget=room>margin?room-margin:0;
  maximum=uint64_t(fs->n_fatent-2)*unit;
  return true;
 }
 uint64_t cost(uint64_t len)const{return (len+unit-1)/unit*unit;}

 uint64_t logical(uint64_t bytes)const{
  return bytes*chunkBytes/(cost(packetHeader+PagesPerFile*sizeof(Packet))+unit/128);
 }
};
struct Envelope {Byte iv[12],tag[16],body[40];};
struct Target {uint64_t at=0;Byte raw[32]{};};
struct Volume:Inbox {
 Space space{};
 EmptyTail ranges{};
 bool empty=false;

 bool loadKey(bool create,bool staging=false,bool published=false){
  if(!vault50::key())return stopped("Unlock Pocket OS first");
  if(!space.refresh())return stopped("Cannot check space");
  char folder[48]{};strcpy(folder,folderPath);
  FILINFO info{};
  auto rc=f_stat(folder,&info);
  if(rc==FR_NO_FILE||rc==FR_NO_PATH){
   if(!create){empty=true;return true;}
   if(space.logical(space.budget)<uint64_t(minBlocks)*Sector)return stopped("Not enough space after VM reserve");
   folder[9]=0;
   if(!directory(folder))return false;
   folder[9]='/';folder[14]=0;
   if(!directory(folder))return false;
   folder[14]='/';
   if(!directory(folder))return false;
  }else if(rc!=FR_OK||!(info.fattrib&AM_DIR))return false;

  const char* header=staging?stagePath:exKeyPath;
  rc=f_stat(header,&info);
  if(published&&rc!=FR_OK)return false;
  if(!staging&&rc==FR_NO_FILE){
   rc=f_stat(keyPath,&info);
   if(rc==FR_OK||testLegacy)header=keyPath;
  }
  const bool fresh=rc==FR_NO_FILE;
  if(staging&&(fresh!=create))return false;
  const bool modern=header!=keyPath;
  if(fresh&&!staging){

   FF_DIR dir{};
   if(f_opendir(&dir,folderPath)!=FR_OK)return false;
   bool blank=f_readdir(&dir,&info)==FR_OK&&!*info.fname;
   if(f_closedir(&dir)!=FR_OK||!blank)return stopped("Check drive header");
   if(!create){empty=true;return true;}
   if(space.logical(space.budget)<uint64_t(minBlocks)*Sector)return stopped("Not enough space after VM reserve");
  }else if(!fresh&&(rc!=FR_OK||info.fsize!=sizeof(Envelope)))return stopped("Check drive header");
  if(!vault50::passwordRandom(nonceBase,sizeof nonceBase)||
      mbedtls_gcm_setkey(&aes,MBEDTLS_CIPHER_ID_AES,vault50::key(),256))return false;
  struct Secret {Byte data[40]{};~Secret(){mbedtls_platform_zeroize(data,sizeof data);}} plain;
  Envelope enc{};UINT n=0;
  const auto aad=reinterpret_cast<const Byte*>(modern?exKeyLabel:keyLabel);
  if(fresh){
   if(!vault50::passwordRandom(plain.data,32)||!vault50::passwordRandom(enc.iv,12))return false;
   if(modern)exLayout(space.logical(space.maximum));
   else layout(space.logical(space.maximum));
   const auto minimum=modern?(staging?std::max<Word>(4096,data+(exFirstUser()-1)*spc):minBlocks)
                             :data+uint64_t(spc)*65536;
   if(!sectors||space.logical(space.budget)/Sector<minimum)
    return stopped("Not enough space after VM reserve");
   put32(plain.data+32,sectors);put32(plain.data+36,id);
   if(mbedtls_gcm_crypt_and_tag(&aes,MBEDTLS_GCM_ENCRYPT,sizeof plain.data,enc.iv,12,aad,sizeof keyLabel,
          plain.data,enc.body,16,enc.tag))return false;
   if(!medium()||f_open(&file,header,FA_WRITE|FA_CREATE_NEW)!=FR_OK)return false;
   bool ok=f_write(&file,&enc,sizeof enc,&n)==FR_OK&&n==sizeof enc&&f_sync(&file)==FR_OK;
   if(f_close(&file)!=FR_OK||!ok){
    if(medium())f_unlink(header);
    return false;
   }
   Envelope check{};
   if(!medium()||f_open(&file,header,FA_READ)!=FR_OK)return false;
   ok=f_size(&file)==sizeof check&&f_read(&file,&check,sizeof check,&n)==FR_OK&&
      n==sizeof check&&!memcmp(&check,&enc,n);
   if(f_close(&file)!=FR_OK||!ok)return false;
  }else{
   if(f_open(&file,header,FA_READ)!=FR_OK)return false;
   bool ok=f_read(&file,&enc,sizeof enc,&n)==FR_OK&&n==sizeof enc;
   if(f_close(&file)!=FR_OK||!ok)return false;
   if(mbedtls_gcm_auth_decrypt(&aes,sizeof plain.data,enc.iv,12,aad,sizeof keyLabel,
        enc.tag,16,enc.body,plain.data))return stopped("Drive locked or header damaged");
   if(modern)exLayout(uint64_t(le32(plain.data+32))*Sector);
   else layout(uint64_t(le32(plain.data+32))*Sector);
   id=le32(plain.data+36);
   if(!wide||!sectors)return stopped("Check drive format");
  }
  return !mbedtls_gcm_setkey(&aes,MBEDTLS_CIPHER_ID_AES,plain.data,256);
 }

 bool unused(Word segment,Word lastPage){
  const uint64_t first=uint64_t(segment)*chunkBytes/Sector;
  if(first<data)return false;
  Word firstCluster=2+(first-data)/spc;
  Word lastCluster=2+(first-data+(uint64_t(lastPage)+1)*Page/Sector-1)/spc;
  if(!range(lastCluster))return false;
  if(ex){
   if(firstCluster<exFirstUser())return false;
   for(Word c=firstCluster;c<=lastCluster;++c){
    bool owned;
    if(!exBit(c,owned)||owned)return false;
   }
   return true;
  }
  for(Word c=firstCluster;c<=lastCluster;++c){
   Byte b;
   if(!at(c*4,b)||(le32(fat+c*4%Sector)&0x0fffffff))return false;
  }

  for(Word c=firstCluster;c<=lastCluster;++c){
   Byte b[4];
   if(!transfer(uint64_t(reserved()+fats)*Sector+4*c,b,4)||(le32(b)&0x0fffffff))return false;
  }
  return true;
 }
 bool allocation(uint64_t& allocated,uint64_t& highest,bool release,bool purge=false){
  char folder[48];strcpy(folder,folderPath);
  FF_DIR dirs[2]{};
  FILINFO fi{};
  if(f_opendir(dirs,folder)!=FR_OK)return false;
  Word group=0,steps=0;
  bool ok=true;
  while(ok){
   if(!(++steps%32))delay(1);
   if(f_readdir(&dirs[group?1:0],&fi)!=FR_OK){ok=false;break;}
   auto name=fi.fname;
   if(!*name){
    if(!group)break;
    group=0;
    if(f_closedir(dirs+1)!=FR_OK){ok=false;break;}
    continue;
   }
   if(fi.fattrib&AM_DIR){
    if(group||*name!='G'||strlen(name)!=5||strspn(name+1,"0123456789ABCDEF")!=4)continue;
    const Word g=strtoul(name+1,nullptr,16);
    if(!g||g>(purge&&ex?0x2000u:0x1fffu))continue;
    snprintf(folder,sizeof folder,"%s/G%04X",folderPath,g);
    if(f_opendir(dirs+1,folder)!=FR_OK){ok=false;break;}
    group=g;
    continue;
   }
   if(*name!=(ex?'X':'P')||strlen(name)!=8||strspn(name+1,"0123456789")!=3||strcmp(name+4,".DRV"))continue;
   Word leaf=(name[1]-'0')*100+(name[2]-'0')*10+name[3]-'0';
   if(leaf>255)continue;
   Word segment=group*256+leaf;
   if(fi.fsize<packetHeader||fi.fsize>packetHeader+PagesPerFile*sizeof(Packet)){ok=false;break;}
   Word pages=(fi.fsize-packetHeader+sizeof(Packet)-1)/sizeof(Packet);

   if(!release&&pages)ranges.cover(Word(uint64_t(segment)*chunkBytes/Sector),
                     (uint64_t(segment)*chunkBytes+uint64_t(pages)*Page)/Sector);
   if(purge||(release&&pages&&unused(segment,pages-1))){

    char pathName[48];path(pathName,segment);
    if(!openSegment(segment,false)||opened!=int(segment)||!finish()||!medium()||
       f_unlink(pathName)!=FR_OK){ok=false;break;}
    missing=Invalid;page=Invalid;
    continue;
   }
   highest=std::max<uint64_t>(highest,uint64_t(segment)*chunkBytes+pages*Page);
   allocated+=space.cost(fi.fsize);
  }
  if(group)f_closedir(dirs+1);
  return f_closedir(dirs)==FR_OK&&ok;
 }
 #include "ExDrive.inc"
 #include "ExMigrate.inc"
 bool prepare(bool create){
  drive='0';card=true;
  if(!medium()||!loadKey(create))return false;
  if(empty)return true;
  if(ex)return prepareEx(create);
  uint64_t allocated=0,highest=0;
  ranges.init(reserved(),fats);
  if(create&&!allocation(allocated,highest,false))return stopped("Check drive storage");
  const auto maxSectors=sectors;
  const auto wanted=create?std::max<uint64_t>(space.logical(space.budget+allocated),highest)/Sector:maxSectors;
  const auto minimum=data+uint64_t(spc)*65536;
  if(minimum>maxSectors)return stopped("Not enough card space");
  Word span=std::min<uint64_t>(maxSectors,std::max<uint64_t>(minimum,wanted));
  if(!get(0))return false;
  initial(fat,0);
  if(memcmp(clear+11,fat+11,21)||memcmp(clear+36,fat+36,16)||
     clear[510]!=85||clear[511]!=170)return stopped("Unsupported USB drive format");
  const auto before=le32(clear+32);
  if(before<minimum||before>maxSectors)return stopped("Check drive size");

  if(!create||!testLegacy||before==span){
   sectors=before;clusters=(before-data)/spc;return true;
  }
  const Word oldClusters=(before-data)/spc;
  Word newClusters=(span-data)/spc;

  if(allocated&&newClusters<oldClusters){
   for(Word c=oldClusters+1;c>newClusters+1;--c){
    Byte b;if(!at(c*4,b))return false;
    if(le32(fat+c*4%Sector)&0x0fffffff){
     newClusters=c-1;span=data+newClusters*spc;break;
    }
    if(!(c%8192))delay(1);
   }
  }
  for(int mirror=1;mirror>=0;--mirror){
   const auto base=mirror*6*Sector;
   Byte head[4],hint[8];
   if(!transfer(base+Sector+488,hint,8))return false;
   auto free=le32(hint);
   if(free<=oldClusters&&oldClusters-free<=newClusters)free=newClusters-(oldClusters-free);
   else free=Invalid;
   put32(hint,free);
   if(le32(hint+4)>newClusters+1)put32(hint+4,3);
   put32(head,span);
   if(!transfer(base+32,head,4,true)||!transfer(base+Sector+488,hint,8,true))return false;
  }
  sectors=span;clusters=newClusters;
  return sync();
 }
 struct Level {Word current,index;char prefix[22];};
 struct Walk {
  Level here{2,0,{}};
  unsigned depth=0;
  Level* up=nullptr;
  unsigned limit=0;
  uint64_t left=0;
  ~Walk(){delete[] up;}
  bool descend(Word c,const char* prefix){
   if(depth==limit){
    if(limit>=65536)return false;
    const unsigned size=limit?2*limit:4;
    auto next=new(std::nothrow) Level[size];
    if(!next)return false;
    if(limit)memcpy(next,up,limit*sizeof(Level));
    delete[] up;up=next;limit=size;
   }
   for(unsigned i=0;i<depth;++i)if(up[i].current==c)return false;
   if(here.current==c)return false;
   up[depth++]=here;here={c,0,{}};
   snprintf(here.prefix,sizeof here.prefix,"%.20s/",prefix);return true;
  }
 };
 bool eraseChain(Word c,Word length){
  cache=Invalid;
  while(length){
   if(!range(c))return false;

   const Word sector=c/128;
   const Word first=c,remaining=length;
   for(unsigned i=0;i<2;i++){
    const auto pos=uint64_t(reserved()+i*fats+sector)*Sector;
    if(!transfer(pos,fat,Sector))return false;
    c=first;length=remaining;
    do{
     auto p=fat+4*(c%128);
     Word value=le32(p);
     put32(p,value&0xf0000000);
     c=value&0x0fffffff;--length;
    }while(length&&c/128==sector&&c>=3);
    if(!transfer(pos,fat,Sector,true))return false;
   }
   if(remaining/128!=length/128)delay(1);
  }
  return sync();
 }
 bool removeFile(Word c,Word length,const Target& item,const uint64_t* names,Word parts){
  const Word count=length?(length-1)/(spc*Sector)+1:0;
  if(!count&&c)return false;
  if(item.raw[11]&AM_RDO)return stopped("File is read-only");

  for(Word i=0,k=c;i<count;i++){
   if(!range(k)||k==2)return false;
   Word next=link(k);Byte other[4];
   if(!transfer(uint64_t(reserved()+fats)*Sector+4*k,other,4)||
      (le32(other)&0x0fffffff)!=(le32(fat+4*k%Sector)&0x0fffffff)||
      (i+1==count?next!=Eoc:!range(next)))return false;
   k=next;if(!(i%128))delay(1);
  }
  Byte gone=0xe5;
  if(!transfer(item.at,&gone,1,true))return false;
  for(unsigned i=0;i<parts;++i)if(!transfer(names[i],&gone,1,true))return false;
  if(!sync()||!eraseChain(c,count))return false;
  cache=Invalid;
  for(Word m:{1u,7u}){
   Byte b[8];auto pos=m*Sector+488;
   if(!transfer(pos,b,8))return false;
   const auto old=le32(b);
   put32(b,old<=clusters-count?old+count:Invalid);
   if(c>=2)put32(b+4,c);
   if(!transfer(pos,b,sizeof b,true))return false;
  }
  return sync();
 }
 bool list(pdrive::State& s,Target* targets,Word removeIndex=Invalid){
  if(empty)return removeIndex==Invalid;
  if(ex)return exList(s,targets,removeIndex);
  Walk walk;
  uint64_t names[20]{};
  Word parts=0,index=0,steps=0;
  expected=0;label[0]=0;
  while(++steps){
   if(!(steps%256))delay(1);
   auto& cur=walk.here;
   Byte raw[32]{};
   if(cur.index>=spc*(Sector/32)){
    cur.current=link(cur.current);cur.index=0;
    if(++walk.left>clusters)return false;
   }
   uint64_t at=0;
   if(cur.current!=Eoc){
    if(!range(cur.current))return false;
    at=startOf(cur.current)+32*cur.index++;
    if(!transfer(at,raw,sizeof raw))return false;
   }
   if(!raw[0]){
    if(!walk.depth)return removeIndex==Invalid;
    cur=walk.up[--walk.depth];expected=parts=0;label[0]=0;continue;
   }
   if(raw[0]!=0xe5&&raw[11]==0x0f){
    if(raw[0]&64)parts=0;
    longName(raw);
    if(parts<20)names[parts++]=at;
    else return false;
    continue;
   }
   Byte sum=0;
   for(unsigned i=0;i<11;++i)sum=Byte((sum>>1)+(sum<<7)+raw[i]);
   const bool hasLong=parts&&sum==checksum&&!expected&&*label;
   const bool relevant=raw[0]!=0xe5&&raw[0]!='.'&&!(raw[11]&0xce)&&resolve(raw);
   const Word slots=hasLong?parts:0;
   expected=parts=0;
   const auto first=le16(raw+26)|((le16(raw+20)&4095)<<16);
   if(relevant&&(raw[11]&AM_DIR)){
    if(!range(first)||!walk.descend(first,label))return false;
   }else if(relevant){
    const Word size=le32(raw+28);
    if(index==removeIndex){
     const auto& saved=targets[index-s.first];
     if(saved.at!=at||memcmp(saved.raw,raw,32))return stopped("Files changed. Refresh the list.");
     return removeFile(first,size,saved,names,slots);
    }
    if(removeIndex==Invalid&&index>=s.first){
     if(s.count>=4){s.more=true;return true;}
     auto& token=targets[s.count];token.at=at;memcpy(token.raw,raw,32);
     auto& row=s.rows[s.count++];
     row.size=size;
     if(!hasLong&&raw[12]){
      bool ext=false;
      for(char* p=label;*p;++p){
       if(*p=='.')ext=true;
       if((raw[12]&(ext?16:8))&&*p>='A'&&*p<='Z')*p+=32;
      }
     }
     size_t n=strlen(label);
     if(n+strlen(cur.prefix)<sizeof row.name)snprintf(row.name,sizeof row.name,"%s%s",cur.prefix,label);
     else if(n<sizeof row.name)strcpy(row.name,label);
     else snprintf(row.name,sizeof row.name,"%.47s...%s",label,label+n-21);
    }
    ++index;
   }
   label[0]=0;
  }
  return false;
 }
};
Volume* volume=nullptr;

bool upgradeDrive(){
 auto src=volume;
 auto dst=new(std::nothrow) Volume;
 if(!dst)return true;
 volume=dst;
 dst->drive='0';dst->card=true;
 bool ready=dst->clearStage();
 if(ready)ready=dst->loadKey(true,true);
 if(ready)ready=src->migrateInto(*dst)&&src->finish()&&dst->sync()&&dst->finish();
 if(ready){
  dst->page=dst->missing=Invalid;
  ready=dst->exMetadata()&&dst->finish()&&dst->medium();
 }
 if(!ready||f_rename(stagePath,exKeyPath)!=FR_OK){

  dst->dirty=false;
  bool safe=dst->finish()&&dst->medium()&&dst->absent(exKeyPath);
  if(safe)dst->clearStage();
  volume=src;delete dst;
  if(!safe||src->fault||!src->medium())return src->stopped("Check encrypted drive");
  return src->space.refresh();
 }
 inbox=dst;
 dst->page=dst->missing=Invalid;
 bool ok=dst->loadKey(false,false,true)&&dst->ex&&dst->exMetadata()&&dst->finish();
 if(ok){

  uint64_t n=0,high=0;
  if(src->allocation(n,high,false,true)&&src->medium())f_unlink(keyPath);
 }
 delete src;
 return ok&&dst->space.refresh()&&dst->prepareEx(true);
}
bool startVolume(bool create){
 if(inbox||phase||persistent)return false;
 aborting=false;requested=false;unloaded=false;countBytes(0);issue="";phase=1;
 persistent=true;storage::usbSession(true);
 volume=new(std::nothrow) Volume;
 inbox=volume;
 if(!volume)return fail("Memory busy");
 if(!volume->prepare(create)||(create&&!volume->ex&&!testLegacy&&!upgradeDrive()))return fail(volume->fault?volume->fault:"Check encrypted drive");
 return true;
}
bool stopVolume(bool reclaim){
 if(!persistent)return false;
 phase=1;detach();
 bool ok=phase!=4;
 if(volume){

  if(!volume->cardError()&&!volume->sync())ok=false;
  if(!volume->finish()||volume->cardError())ok=false;
  if(reclaim&&ok&&volume->wide&&!volume->fault){
   uint64_t n=0,h=0;
   volume->cache=Invalid;
   if(volume->ex){
    volume->page=volume->missing=Invalid;
    if(!volume->exMetadata())ok=false;
    else if(volume->exClean()&&!volume->allocation(n,h,true))ok=false;
   }else if(!volume->allocation(n,h,true))ok=false;
   if(!volume->finish())ok=false;
  }
  delete volume;volume=nullptr;inbox=nullptr;
 }
 storage::usbSession(false);persistent=false;phase=0;return ok;
}
}
bool driveMode(){return persistent.load();}
bool allowDriveGrowth(FIL& file,uint32_t end){
 if(!volume)return false;
 auto& s=volume->space;
 if(!s.unit)return false;

 if(!f_size(&file)&&!s.refresh())return false;
 const uint64_t needed=s.cost(end)-s.cost(f_size(&file));
 if(!needed)return true;
 if(s.budget<needed)return false;
 s.budget-=needed;
 return true;
}
}

namespace pdrive {
namespace {
namespace u=pmusic::usb;
portMUX_TYPE mux=portMUX_INITIALIZER_UNLOCKED;
struct Guard {
 Guard(portMUX_TYPE&){portENTER_CRITICAL(&mux);}
 ~Guard(){portEXIT_CRITICAL(&mux);}
};
enum Cmd {Idle,Start,Host,Browse,Erase,Close};
struct App {
 State view{};
 u::Target rows[4]{};
 Cmd action=Idle;
 uint32_t number=0;
 bool closing=false;
};
App* app=nullptr;
std::atomic<bool> work{};
bool post(Cmd cmd,uint32_t index=0){
 Guard lock(mux);
 if(!app||app->action!=Idle||app->closing||!app->view.card)return false;
 auto& s=app->view;
 if(cmd==Erase&&(s.mode||index<s.first||index-s.first>=s.count))return false;
 app->action=cmd;app->number=index;
 s.mode=cmd==Start?1:5;s.pending=true;s.status[0]=0;
 work=true;return true;
}
}
bool busy(){return work.load();}
bool open(){
 {Guard lock(mux);if(app||u::driveMode())return false;}
 auto p=new(std::nothrow) App;
 if(!p)return false;
 p->view.card=storage::mounted()&&pocketfiles::sd();
 Guard lock(mux);app=p;return true;
}
void close(){
 Guard lock(mux);
 if(!app)return;
 app->closing=true;
 if(app->action==Idle)app->action=Close;
 work=true;
}
bool snapshot(State& state){
 Guard lock(mux);if(!app)return false;
 state=app->view;return true;
}
bool connect(){return post(Start);}
void eject(){if(u::driveMode())u::eject();}
bool canRetry(){return u::driveMode()&&u::canRetry();}
bool retry(){return u::driveMode()&&u::retry();}
bool browse(uint32_t first){return post(Browse,first);}
bool erase(uint32_t index){return post(Erase,index);}
void service(){
 App* a;Cmd command;uint32_t index;bool closing;
 {
  Guard lock(mux);
  if(!(a=app)||a->action==Idle)return;
  command=a->action;index=a->number;closing=a->closing;
  if(closing&&command!=Host)command=Close;
 }
 if(command==Close){
  {Guard lock(mux);app=nullptr;work=false;}
  mbedtls_platform_zeroize(a,sizeof *a);delete a;return;
 }
 if(command==Host){
  if(closing)u::eject();
  u::service();
  if(u::state()==2){
   Guard lock(mux);
   a->view.received=u::received();a->view.hostReady=u::hostReady();a->view.receiving=u::receiving();
   if(u::requested)a->view.mode=3;
   return;
  }
 }
 State next{};
 next.card=storage::mounted()&&pocketfiles::sd();
 bool ok=next.card;
 const char* message="Check microSD card";
 if(command==Host){
  next.received=u::received();
  ok=ok&&u::state()==3;
  message=u::error();
 }else{
  ok=ok&&u::startVolume(command==Start);
  if(ok){
   auto& v=*u::volume;
   next.capacity=uint64_t(v.sectors)*u::Sector;
   if(command==Start){
    if(u::attach(v.ranges)){
     Guard lock(mux);
     a->action=Host;next.mode=2;a->view=next;return;
    }
    ok=false;message="USB unavailable";
   }else{
    next.first=command==Browse?index:a->view.first;
    if(command==Erase)ok=v.list(next,a->rows,index);
    if(ok)ok=v.list(next,a->rows);
    message=v.fault?v.fault:"Check USB drive files";
   }
  }else if(next.card)message=u::error();
 }
 if(u::driveMode()&&!u::stopVolume(ok&&(command==Erase||(command==Host&&next.received)))){
  ok=false;if(!*message)message="Check drive storage";
 }
 if(!ok){
  next.mode=4;
  snprintf(next.status,sizeof next.status,"%s",*message?message:"Drive unavailable");
 }
 Guard lock(mux);
 a->view=next;
 a->action=a->closing?Close:Idle;
 work=a->closing;
}
}
