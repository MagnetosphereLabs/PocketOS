#include "MusicTypes.h"
#include "MusicUSB.h"
#include "USBRoom.h"
#include <atomic>
#include <algorithm>
#include <new>
#include <cstring>
#include <strings.h>
#include <cstdio>
#include <mbedtls/gcm.h>
#include <mbedtls/md.h>
#include <mbedtls/platform_util.h>
#include "Storage.h"
#include "Virtual.h"
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include "Files.h"
#include "Vault50.h"
#include <ff.h>
#include <esp_random.h>
#include <Arduino.h>

bool usbroom::fits(uint64_t encryptedBytes){
 FATFS* fs=nullptr;DWORD count=0;
 char root[5]="0:";
 if(f_getfree(root,&count,&fs)!=FR_OK||!fs||!fs->csize||
    fs->n_fatent<3||count>uint32_t(fs->n_fatent-2))return false;
 const uint32_t unit=uint32_t(fs->csize)*512;
 const uint64_t margin=std::max<uint64_t>(unit*8,128*1024);
 return available(uint64_t(unit)*count,unit)>=margin+(encryptedBytes+unit-1)/unit*unit;
}

namespace pmusic::usb {
bool publish(uint32_t sectors,bool recovery=false);
bool configured();
bool waitHostSense();
bool enumerationStalled(bool used);
bool allowDriveGrowth(FIL&,uint32_t endOffset);
namespace {
using Byte=uint8_t;
using Word=uint32_t;
constexpr unsigned Sector=512, Page=2048, PagesPerFile=512;
constexpr Word Invalid=UINT32_MAX;
constexpr Word MapPages=1u<<30,StackPages=MapPages+(1u<<16);
std::atomic<int> phase{};
std::atomic<bool> aborting{},requested{},unloaded{},retryQueued{},hostSeen{};

enum Status:int {Free,Building,Pending,Serving,Copying,Complete,Abandoned,Switching};
struct Request {
 std::atomic<int> status{};
 std::atomic<Word> advanced{};
 Word lba=0;
 void* data=nullptr;
 uint16_t n=0,offset=0;
 bool write=false,ok=false;
 StaticSemaphore_t storage{};
 SemaphoreHandle_t signal=nullptr;
 bool borrow(){
  int serving=Serving;
  return status.compare_exchange_strong(serving,Copying);
 }
 void release(){status.store(Serving);}
 void finished(bool success){
  ok=success;
  int serving=Serving;
  if(!status.compare_exchange_strong(serving,Complete)){

   if(serving==Abandoned)status.store(Free);
   return;
  }
  xSemaphoreGive(signal);
 }
} request;

struct EmptyTail {
 Word first[2]{},end[2]{};
 void init(Word base,Word size){
  for(unsigned m=0;m<2;m++){
   first[m]=base+m*size+1;end[m]=base+(m+1)*size;
  }
 }
 void cover(Word start,uint64_t limit){
  for(unsigned m=0;m<2;m++)
   if(start<end[m]&&limit>first[m])first[m]=Word(std::min<uint64_t>(limit,end[m]));
 }
 bool contains(Word start,uint64_t limit)const{
  for(unsigned m=0;m<2;m++)if(start>=first[m]&&limit<=end[m])return true;
  return false;
 }
} blankFAT;

std::atomic<Word> bytes{},high{},version{},requestedAt{},lastAccess{},lastWrite{};
void countBytes(Word n){
 ++version;
 const Word previous=bytes;
 bytes=n?previous+n:0;
 if(!n)high=0;
 else if(previous>UINT32_MAX-n)++high;
 ++version;
}
std::atomic<const char*> issue{""};
bool fail(const char* why){issue.store(why);phase.store(4);return false;}
void put16(Byte* b,Word x){b[0]=x;b[1]=x>>8;}
void put32(Byte* b,Word x){put16(b,x);put16(b+2,x>>16);}
Word le16(const Byte* b){return b[0]|Word(b[1])<<8;}
Word le32(const Byte* b){return le16(b)|le16(b+2)<<16;}
bool marked(const Byte* p,Word n){return p[n/8]&(1u<<(n%8));}
void mark(Byte* p,Word n){p[n/8]|=1u<<(n%8);}

constexpr bool testLegacy=false;
struct Geometry {
 Word sectors=0,spc=0,fats=0,root=0,entries=0,data=0,clusters=0,id=0;
 bool small=false,wide=false;
 #include "ExLayout.inc"
 Word reserved()const{return wide?32:1;}
 void blankRanges(EmptyTail& r)const{
  r.init(reserved(),fats);
  if(ex){

   r.first[0]+=exRoot()/128;
   r.first[1]=data+1;r.end[1]=data+(exBitmapBytes()+511)/512;
  }
 }
 void layout(uint64_t available){

  sectors=Word(std::min<uint64_t>(available/Sector,UINT32_MAX));
  small=sectors<4300;

  wide=sectors>=67584;
  entries=wide?0:sectors<4096?128:512;
  if(wide){
   spc=1;
   while(spc<8&&sectors>=uint64_t(67584)*spc*2)spc*=2;
   if(sectors>=1u<<26)spc=64;
   else if(sectors>=1u<<25)spc=32;
   else if(sectors>=1u<<24)spc=16;
  }else{
   spc=small&&sectors>=4060?2:1;
   while(sectors>=8600*spc)spc*=2;
  }
  const Word bits=small?12:wide?32:16;
  fats=Word(((uint64_t(sectors)/spc+2)*bits+4095)/4096);
  root=reserved()+2*fats;
  data=root+entries/16;
  clusters=(sectors-data)/spc;
  esp_fill_random(&id,sizeof id);
 }
 void initial(Byte* p,Word lba)const{
  if(ex){exInitial(p,lba);return;}
  memset(p,0,Sector);
  if(lba==0||(wide&&lba==6)){
   p[0]=0xeb;p[1]=wide?0x58:0x3c;p[2]=0x90;
   memcpy(p+3,"MSDOS5.0",8);
   put16(p+11,Sector);p[13]=spc;put16(p+14,reserved());
   p[16]=2;put16(p+17,entries);
   if(sectors<65536)put16(p+19,sectors);else put32(p+32,sectors);
   p[21]=0xf8;put16(p+24,32);put16(p+26,64);
   if(wide){
    put32(p+36,fats);put32(p+44,2);
    put16(p+48,1);put16(p+50,6);
   }else put16(p+22,fats);
   auto q=p+(wide?64:36);
   q[0]=0x80;q[2]=0x29;put32(q+3,id);
   memcpy(q+7,driveMode()?"POCKETDRIVE":"POCKETMUSIC",11);
   memcpy(q+18,small?"FAT12   ":wide?"FAT32   ":"FAT16   ",8);
   p[510]=0x55;p[511]=0xaa;
  }else if(wide&&(lba==1||lba==7)){
   put32(p,0x41615252);put32(p+484,0x61417272);
   put32(p+488,clusters-1);put32(p+492,3);put32(p+508,0xaa550000);
  }else if(lba==reserved()||lba==reserved()+fats){
   if(wide){
    put32(p,0x0ffffff8);put32(p+4,0x0fffffff);put32(p+8,0x0fffffff);
   }else{
    p[0]=0xf8;p[1]=p[2]=0xff;if(!small)p[3]=0xff;
   }
  }else if(lba==root){
   memcpy(p,driveMode()?"POCKETDRIVE":"POCKETMUSIC",11);p[11]=8;
  }
 }
};

constexpr char Signature[]="Pocket Music scratch 1";
constexpr char DriveSignature[]="Pocket Drive storage 1";
static_assert(sizeof Signature==sizeof DriveSignature);
struct Packet {
 Byte nonce[12],tag[16],data[Page];
};
static_assert(sizeof(Packet)==Page+28);
struct Stage:Geometry {
 FIL file{};
 int opened=-1;
 char drive=0;
 bool card=false,dirty=false;
 Word missing=Invalid;
 Word page=Invalid,verifiedAt=0;
 bool servingHost=false,probed=false;
 uint64_t serial=0;
 Byte nonceBase[12]{};

 struct Keys {
  Byte data[32]{},spill[32]{};
  ~Keys(){mbedtls_platform_zeroize(this,sizeof *this);}
  bool derive(Word i,Byte* out)const{
   Byte domain[12]={'P','M','S','e','g','0','0','1'};
   put32(domain+8,i);
   auto md=mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
   return md&&!mbedtls_md_hmac(md,i<MapPages/PagesPerFile?data:spill,32,domain,sizeof domain,out);
  }
 };
 Keys* keys=nullptr;
 Byte reads=0;
 const char* fault=nullptr;
 bool stopped(const char* reason){if(!fault)fault=reason;return false;}
 const char* cardError()const{
  if(!card)return nullptr;
  return storage::usbFailure();
 }

 bool fileError(FRESULT rc,const char* operation){
  if(auto why=cardError())return stopped(why);
  if(rc==FR_TIMEOUT)return stopped("Storage lock timed out");
  if(rc==FR_INVALID_OBJECT)return stopped("Storage handle lost");
  if(rc==FR_NOT_READY)return stopped("Storage not ready");
  if(rc==FR_NOT_ENOUGH_CORE)return stopped("Storage memory busy");
  if(rc==FR_DENIED)return stopped("Storage access denied");
  return stopped(operation);
 }

 template<class Op> FRESULT checked(Op op,bool opening=false){
  const Word start=millis();
  auto rc=op();
  if(rc==FR_OK||!card)return rc;
  for(unsigned wait:{3u,15u,45u}){
   if(rc!=FR_TIMEOUT&&rc!=(opening?FR_NOT_READY:FR_INVALID_OBJECT))break;
   if(aborting||cardError()||request.status.load()==Abandoned||
      Word(millis()-start)>=1200)break;
   if(!opening&&(file.err||!file.buf||!file.obj.fs||
                 file.obj.id!=file.obj.fs->id||!file.obj.fs->fs_type))break;
   delay(wait);probed=false;
   if(!medium()||request.status.load()==Abandoned)break;
   rc=op();
  }
  return rc;
 }
 bool seek(Word pos){
  if(f_tell(&file)==pos)return true;
  const auto rc=checked([&]{return f_lseek(&file,pos);});
  if(rc!=FR_OK)return fileError(rc,"Storage seek failed");
  return f_tell(&file)==pos||stopped("USB storage full");
 }
 bool flushFile(){
  const auto rc=checked([&]{return f_sync(&file);});
  return rc==FR_OK||fileError(rc,"Storage flush failed");
 }
 mbedtls_gcm_context aes{};

 Byte present[PagesPerFile/8]{};
 bool changed=false,unflushed=false;

 struct alignas(4) Wire { Packet part[2]; Byte pad[4]; } wire{};
 Byte (&clear)[Page]=wire.part[0].data;
 Byte* scratch=nullptr;
 void releaseBurst(){
  if(!scratch)return;
  mbedtls_platform_zeroize(scratch,Page);
  delete[] scratch;scratch=nullptr;
 }
 Stage(){mbedtls_gcm_init(&aes);}
 ~Stage(){
  releaseBurst();finish();delete keys;
  mbedtls_gcm_free(&aes);
  mbedtls_platform_zeroize(nonceBase,sizeof nonceBase);
  mbedtls_platform_zeroize(clear,sizeof clear);
 }

 void path(char* name,unsigned i)const{

  memset(name,0,48);
  if(driveMode()){
   if(ex&&i<256)snprintf(name,48,"0:/Pocket/Data/USBDrive/X%03u.DRV",i);
   else if(ex)snprintf(name,48,"0:/Pocket/Data/USBDrive/G%04X/X%03u.DRV",i>>8,i&255);
   else if(i<256)snprintf(name,48,"0:/Pocket/Data/USBDrive/P%03u.DRV",i);
   else snprintf(name,48,"0:/Pocket/Data/USBDrive/G%04X/P%03u.DRV",i>>8,i&255);
  }else if(i<256)snprintf(name,48,"%c:/Pocket/Swap/MusicUSB/P%03u.TMP",drive,i);
  else snprintf(name,48,"%c:/Pocket/Swap/MusicUSB/G%04X/P%03u.TMP",drive,i>>8,i&255);
 }
 bool directory(const char* n){
  FILINFO f{};
  auto r=f_stat(n,&f);
  if(r==FR_NO_FILE||r==FR_NO_PATH)return f_mkdir(n)==FR_OK;
  return r==FR_OK&&(f.fattrib&AM_DIR)&&!(f.fattrib&(AM_HID|AM_SYS|AM_RDO));
 }
 bool medium(){
  if(!card)return true;

  Word start=millis();
  if(servingHost&&probed&&Word(start-verifiedAt)<15)return true;
  if(!verifyCard()){
   if(auto why=cardError())return stopped(why);
   return stopped(storage::mounted()?"microSD not responding":"microSD removed");
  }
  verifiedAt=millis();probed=servingHost;return true;
 }

 bool cleanFile(const char* path,bool& removed){
  if(f_open(&file,path,FA_READ)!=FR_OK)return false;
  UINT n=0;char magic[sizeof Signature]={};
  auto rr=f_read(&file,magic,sizeof magic,&n);
  if(f_close(&file)!=FR_OK||rr!=FR_OK)return false;
  if(n!=sizeof magic||memcmp(magic,Signature,n))return true;
  removed=true;return medium()&&f_unlink(path)==FR_OK;
 }
 bool cleanup(bool stale=false,bool spillOnly=false){
  if(!drive||!medium())return false;
  char name[48]="0:/Pocket/Swap/MusicUSB";
  name[0]=drive;
  FF_DIR dirs[2]{};
  if(f_opendir(dirs,name)!=FR_OK)return false;
  unsigned level=0,steps=0;
  const auto base=strlen(name);
  bool ok=true,removed=false;

  static_assert(sizeof(FILINFO)<=Page&&alignof(FILINFO)<=4);
  auto& info=*new(clear) FILINFO{};
  while(ok){
   if(stale&&aborting){ok=false;break;}
   if(!(++steps%16))delay(1);
   if(f_readdir(&dirs[level],&info)!=FR_OK){ok=false;break;}
   const char* p=info.fname;
   if(!*p){
    if(!level)break;
    level=0;
    name[base+6]=0;
    if(f_closedir(&dirs[1])!=FR_OK||!medium()){ok=false;break;}

    if(removed){
     auto rc=f_unlink(name);
     if(rc!=FR_OK&&rc!=FR_DENIED)ok=false;
    }
    continue;
   }
   if(info.fattrib&(AM_SYS|AM_RDO|AM_HID))continue;
   if(info.fattrib&AM_DIR){
    if(level||strlen(p)!=5||*p!='G'||strspn(p+1,"0123456789ABCDEF")!=4)continue;

    if(spillOnly&&strncmp(p,"G2000",5)<0)continue;
    name[base]='/';memcpy(name+base+1,p,6);
    if(f_opendir(&dirs[1],name)!=FR_OK){ok=false;break;}
    level=1;removed=false;
   }else{
    if(spillOnly&&!level)continue;
    if(strlen(p)!=8||*p!='P'||strcmp(p+4,".TMP")||strspn(p+1,"0123456789")!=3)continue;
    const auto k=base+level*6;
    name[k]='/';memcpy(name+k+1,p,9);
    ok=medium()&&cleanFile(name,removed);
   }
  }
  if(level)f_closedir(&dirs[1]);
  return f_closedir(dirs)==FR_OK&&ok;
 }
 bool prepareDisk(){
  if(!medium())return fail("Check microSD card");
  drive=card?'0':pocketfiles::drive()[0];
  char folder[26]="0:/Pocket/Swap/MusicUSB";folder[0]=drive;
  folder[9]=0;
  if(!directory(folder))return fail("Check music storage");
  folder[9]='/';folder[14]=0;
  if(!directory(folder))return fail("Check music storage");
  folder[14]='/';
  if(!directory(folder)||!cleanup(true))return fail("Check music inbox");
  FATFS* fs=nullptr;DWORD count=0;
  char rootname[]={drive,':',0};
  if(f_getfree(rootname,&count,&fs)!=FR_OK||!fs||!fs->csize||
     fs->n_fatent<3||count>Word(fs->n_fatent-2))return fail("Cannot check space");
  const uint64_t cluster=uint64_t(fs->csize)*(card?512:4096);
  const uint64_t free=card?usbroom::available(cluster*count,cluster):cluster*count;

  uint64_t margin=card?std::max<uint64_t>(cluster*8,128*1024):
               (cluster*(fs->n_fatent-2)+9)/10+24*1024;
  if(free<margin+160*1024)return false;
  const uint64_t span=(free-margin)*2/5;

  if(!testLegacy&&span>=4096ull*Sector)exLayout(span);
  else layout(span);
  return true;
 }
 bool init(){
  card=pocketfiles::sd()&&storage::mounted();
  if(!card&&!pocketfiles::ready())return fail("Storage unavailable");
  if(!prepareDisk()){
   if(phase.load()==4)return false;
   if(!card||!pocketfiles::ready())return fail(card?"Not enough card space":"Insert microSD for music");
   card=false;
   if(!prepareDisk())return phase.load()==4?false:fail("Not enough free space");
  }
  if(ex&&card){
   keys=new(std::nothrow) Keys;
   if(keys)return (vault50::passwordRandom(keys->data,32)&&vault50::passwordRandom(keys->spill,32))
               ||fail("Cannot open inbox");
  }
  Byte key[32]{};
  const bool ok=vault50::passwordRandom(key,sizeof key)&&
                !mbedtls_gcm_setkey(&aes,MBEDTLS_CIPHER_ID_AES,key,256);
  mbedtls_platform_zeroize(key,sizeof key);
  return ok||fail("Cannot open inbox");
 }
 bool encrypt(Packet& cipher,Word index,const Byte* data,Word size){
  const auto aad=reinterpret_cast<const Byte*>(&index);
  if(driveMode()){

   if(serial>=UINT32_MAX)return stopped("Reconnect USB drive");
   memcpy(cipher.nonce,nonceBase,sizeof nonceBase);
   put32(cipher.nonce,le32(nonceBase)^Word(++serial));
  }else{
   if(serial==UINT64_MAX)return false;
   ++serial;
   put32(cipher.nonce,Word(serial));put32(cipher.nonce+4,Word(serial>>32));
   put32(cipher.nonce+8,index^id);
  }
  if(mbedtls_gcm_crypt_and_tag(&aes,MBEDTLS_GCM_ENCRYPT,size,cipher.nonce,12,
                              aad,4,data,cipher.data,16,cipher.tag))return stopped("USB encryption failed");
  return true;
 }
 bool decrypt(const Packet& cipher,Word index,Byte* data,Word size){
  const auto aad=reinterpret_cast<const Byte*>(&index);
  return !mbedtls_gcm_auth_decrypt(&aes,size,cipher.nonce,12,aad,4,cipher.tag,16,cipher.data,data)
         ||stopped("Check encrypted data");
 }
 bool packet(Word index,Byte* data,Word size,bool write){
  UINT n=0;const Word length=size+28;
  auto& cipher=wire.part[1];
  if(write){
   if(!encrypt(cipher,index,data,size))return false;
   auto rc=checked([&]{return f_write(&file,&cipher,length,&n);});
   if(rc!=FR_OK)return fileError(rc,size==Page?"Storage page write failed":"Storage map write failed");
   if(n!=length){

    if(size==Page||!driveMode()||!ex||cardError()||!medium()||!seek(sizeof Signature))
     return stopped("USB storage full");
    rc=checked([&]{return f_write(&file,&cipher,length,&n);});
    if(rc!=FR_OK)return fileError(rc,"Storage map write failed");
    return stopped("USB storage full");
   }
   return true;
  }
  auto rc=checked([&]{return f_read(&file,&cipher,length,&n);});
  if(rc!=FR_OK)return fileError(rc,"Storage page read failed");
  if(n!=length)return stopped("USB storage truncated");
  return decrypt(cipher,index,data,size);
 }
 bool commit(){
  if(!changed)return true;
  if(!seek(sizeof Signature)||
     !packet(Invalid-opened,present,sizeof present,true))return false;
  changed=false;return true;
 }
 bool finish(){
  if(opened<0)return true;

  if(cardError()||!medium()){

   file.flag=FA_READ;
   opened=-1;f_close(&file);return false;
  }
  const bool ok=commit();
  opened=-1;unflushed=false;
  const auto rc=f_close(&file);
  return rc==FR_OK?ok:fileError(rc,"Storage close failed");
 }
 bool openSegment(unsigned i,bool create){
  if(!create&&opened<0&&missing==i)return true;

  if(!create&&keys&&int(i)==opened&&phase.load()==3&&reads<8&&
     Word(millis()-verifiedAt)<15&&!cardError()){++reads;return true;}
  reads=0;
  if(int(i)!=opened)probed=false;
  if(!medium())return false;
  if(int(i)==opened)return true;

  const bool vacant=create&&opened<0&&missing==i;
  missing=Invalid;
  if(!finish())return false;
  if(keys){
   Byte key[32]{};
   // ESP32-S3 GCM retains per-key state. Start fresh for each music segment.
   mbedtls_gcm_free(&aes);mbedtls_gcm_init(&aes);
   const bool ok=keys->derive(i,key)&&!mbedtls_gcm_setkey(&aes,MBEDTLS_CIPHER_ID_AES,key,256);
   mbedtls_platform_zeroize(key,sizeof key);
   if(!ok)return stopped("Cannot unlock music");
  }
  char name[48];path(name,i);

  auto rc=vacant?FR_NO_FILE:checked([&]{return f_open(&file,name,FA_READ|FA_WRITE);},true);
  if(rc==FR_NO_PATH||rc==FR_NO_FILE){
   if(!create){missing=i;return true;}
   if(i>=256){
    char* slash=strrchr(name,'/');
    *slash=0;
    if(!directory(name))return stopped("Storage folder unavailable");
    *slash='/';
   }
   rc=checked([&]{return f_open(&file,name,FA_READ|FA_WRITE|FA_CREATE_NEW);},true);
   if(rc!=FR_OK)return fileError(rc,"Storage create failed");
   opened=i;
   if(driveMode()&&!allowDriveGrowth(file,sizeof Signature+sizeof present+28)){
    finish();
    if(medium())f_unlink(name);
    return stopped("USB storage full");
   }
   UINT n=0;
   rc=checked([&]{return f_write(&file,driveMode()?DriveSignature:Signature,sizeof Signature,&n);});
   if(rc!=FR_OK||n!=sizeof Signature){
    if(rc!=FR_OK)fileError(rc,"Storage header failed");
    else stopped("USB storage full");
    finish();
    if(medium())f_unlink(name);
    return false;
   }
   memset(present,0,sizeof present);changed=true;
   return commit()&&flushFile();
  }
  if(rc!=FR_OK)return fileError(rc,"Storage open failed");
  opened=i;

  UINT n=0;auto& cipher=wire.part[1];
  if(f_size(&file)<sizeof Signature+sizeof present+28||
     checked([&]{return f_read(&file,cipher.data,sizeof Signature,&n);})!=FR_OK||n!=sizeof Signature||
     memcmp(cipher.data,driveMode()?DriveSignature:Signature,sizeof Signature))
   return stopped("Check USB storage");
  return packet(Invalid-i,present,sizeof present,false);
 }
 bool position(Word p,bool create,Word count=1){
  const Word offset=sizeof Signature+sizeof present+28+(p%PagesPerFile)*sizeof(Packet);
  const Word end=offset+count*sizeof(Packet);
  if(f_size(&file)<end){
   if(!create)return stopped("USB storage truncated");
   if(driveMode()&&!allowDriveGrowth(file,end))return stopped("USB storage full");
  }
  return seek(offset);
 }
 bool seal(){
  if(!dirty)return true;
  if(page==Invalid||!openSegment(page/PagesPerFile,true)||!position(page,true)||
     !packet(page,clear,Page,true))return false;
  if(!marked(present,page%PagesPerFile)){
   mark(present,page%PagesPerFile);changed=true;
  }

  dirty=false;unflushed=true;
  return true;
 }
 bool sync(){
  if(!seal()||(opened>=0&&(!medium()||!commit()||(unflushed&&!flushFile()))))return false;
  unflushed=false;return true;
 }

 struct MountCopy {Byte boot,fat[4],hint[8],valid;};
 MountCopy mount[2]{};
 bool mountFields(Word lba,Byte* dst,const Byte* src=nullptr){
  if(ex){
   if(lba!=0&&lba!=12)return false;
   auto& m=mount[lba!=0];
   if(src){
    if(memcmp(dst,src,106)||memcmp(dst+108,src+108,4)||
       memcmp(dst+113,src+113,Sector-113))return false;
    memcpy(m.fat,src+106,2);m.boot=src[112];m.valid=1;
   }else if(m.valid){memcpy(dst+106,m.fat,2);dst[112]=m.boot;}
   return true;
  }
  Word offset,length,flag;
  Byte* field;
  MountCopy* copy;
  if(!lba||(wide&&lba==6)){
   copy=&mount[lba!=0];field=&copy->boot;offset=wide?65:37;length=1;flag=1;
  }else if(!small&&(lba==reserved()||lba==reserved()+fats)){
   copy=&mount[lba!=reserved()];field=copy->fat;offset=length=wide?4:2;flag=2;
  }else if(wide&&(lba==1||lba==7)){
   copy=&mount[lba!=1];field=copy->hint;offset=488;length=8;flag=4;
  }else return false;
  if(src){

   const auto tail=offset+length;
   if(memcmp(dst,src,offset)||memcmp(dst+tail,src+tail,Sector-tail))return false;
   memcpy(field,src+offset,length);copy->valid|=flag;
  }else if(copy->valid&flag)memcpy(dst+offset,field,length);
  return true;
 }
 bool get(Word p){
  if(page==p)return true;
  if(!seal())return false;
  page=Invalid;
  const unsigned i=p/PagesPerFile;
  const bool persistent=driveMode();
  const bool backed=persistent||serial!=0;

  if(backed&&(opened!=int(i)||marked(present,p%PagesPerFile))&&!openSegment(i,false))return false;
  if(backed&&opened==int(i)&&marked(present,p%PagesPerFile)){
   if(!position(p,false)||!packet(p,clear,Page,false))return false;
   if(ex&&persistent){

    const Word lba=p*(Page/Sector);
    if(lba==0||lba==12){
     if(!memcmp(clear+3,"EXFAT   ",8)){
      if(le32(clear+72)!=sectors)clear[112]=0xff;
      put32(clear+72,sectors);put32(clear+92,clusters);
     }
    }else if(lba==8||lba==20)exInitial(clear+3*Sector,lba+3);
    else if(lba==root&&clear[32]==0x81&&le32(clear+52)==exBitmap())
     put32(clear+56,exBitmapBytes());
   }
  }else if(p>=MapPages){
   memset(clear,0,Page);
  }else{
   for(unsigned k=0;k<Page/Sector;k++){
    const Word lba=p*(Page/Sector)+k;
    initial(clear+k*Sector,lba);
    if(!persistent)mountFields(lba,clear+k*Sector);
   }
  }
  page=p;return true;
 }

 enum Burst { Ordinary, Failed, CompletePair };
 Burst pair(Word p,Byte* host,bool write){
  const Word slot=p%PagesPerFile;
  if(!scratch||slot+1==PagesPerFile||p==page||p+1==page||
     p*(Page/Sector)<root+(wide?spc:entries/16)||(!serial&&!driveMode()))return Ordinary;
  const auto segment=p/PagesPerFile;
  if(!write&&opened==int(segment)&&(!marked(present,slot)||!marked(present,slot+1)))return Ordinary;
  if(request.status.load()!=Serving||!seal())return Failed;
  page=Invalid;
  if(!openSegment(segment,write))return Failed;
  if(opened!=int(segment))return Ordinary;
  const bool backed=marked(present,slot);
  if(backed!=marked(present,slot+1)||(!write&&!backed))return Ordinary;

  constexpr unsigned length=2*sizeof(Packet);
  constexpr unsigned shift=(sizeof Signature+sizeof present+28)%4;
  static_assert(sizeof(Packet)%4==0&&sizeof(Wire)>=length+shift);
  const auto aligned=reinterpret_cast<Byte*>(&wire);
  const auto span=aligned+shift;
  UINT n=0;
  if(backed){

   if(!position(p,false,2))return Failed;
   const auto rc=checked([&]{return f_read(&file,span,length,&n);});
   if(rc!=FR_OK){fileError(rc,"Storage page read failed");return Failed;}
   if(n!=length){stopped("USB storage truncated");return Failed;}
   memmove(aligned,span,length);
   for(unsigned j=0;j<2;++j){
    if(!decrypt(wire.part[j],p+j,scratch,Page))return Failed;
    if(!write){
     if(aborting||!request.borrow())return Failed;
     memcpy(host+j*Page,scratch,Page);
     request.advanced=millis();request.release();
    }
   }
   if(!write)return CompletePair;
  }
  if(!position(p,true,2))return Failed;
  for(unsigned j=0;j<2;++j){
   if(aborting||!request.borrow())return Failed;
   memcpy(scratch,host+j*Page,Page);
   request.advanced=millis();request.release();
   if(!encrypt(wire.part[j],p+j,scratch,Page))return Failed;
  }
  if(!medium()||aborting||request.status.load()!=Serving)return Failed;
  memmove(span,aligned,length);
  const auto rc=checked([&]{return f_write(&file,span,length,&n);});
  if(rc!=FR_OK){fileError(rc,"Storage page write failed");return Failed;}
  if(n!=length){stopped("USB storage full");return Failed;}

  if(!backed){mark(present,slot);mark(present,slot+1);changed=true;}
  unflushed=true;
  return CompletePair;
 }
 bool transfer(uint64_t pos,void* data,size_t n,bool write=false,bool host=false){
  auto b=static_cast<Byte*>(data);
  const uint64_t limit=uint64_t(sectors)*Sector;
  if(!n||!b||pos>=limit||n>limit-pos)return false;

  if(host&&!pos&&(driveMode()||serial)&&!medium())return false;
  if(host&&n==2*Page&&!(pos%Page)&&!aborting){
   const auto result=pair(pos/Page,b,write);
   if(result!=Ordinary)return result==CompletePair;
  }
  while(n){
   if(aborting||!get(pos/Page))return false;
   const unsigned off=pos%Page;
   unsigned take=std::min<size_t>(n,Page-off);

   if(host&&!request.borrow())return false;
   if(write){
    if(!dirty&&!serial&&!driveMode()&&!(off%Sector)&&take>=Sector){
     take=Sector;
     if(memcmp(clear+off,b,Sector)&&!mountFields(Word(pos/Sector),clear+off,b))dirty=true;
    }else dirty=true;
    memcpy(clear+off,b,take);
   }else memcpy(b,clear+off,take);
   b+=take;pos+=take;n-=take;
   if(host){
    request.advanced=millis();
    request.release();
   }
  }
  return true;
 }
};

constexpr Word Eoc=UINT32_MAX;
struct Cursor {Word current=0,index=0,remaining=0;bool linear=false;};
struct Inbox:Stage {
 bool contiguous=false,linearRun=false;
 Cursor dir{},song{};
 Cursor recent[4]{};
 Word gap=1;
 Word size=0,depth=0,cache=Invalid,map=Invalid,tick=0;
 Byte fat[Sector]{},*used=nullptr;
 char label[261]{};
 Byte expected=0,checksum=0;
 ~Inbox(){
  delete[] used;mbedtls_platform_zeroize(label,sizeof label);
 }
 bool range(Word c)const{return c>=2&&c-2<clusters;}
 uint64_t startOf(Word c)const{return (uint64_t(data)+uint64_t(c-2)*spc)*Sector;}
 bool claim(Word c){
  if(!range(c))return false;
  const Word block=c/(8*Sector);
  if(block!=map){
   if(map!=Invalid){
    if(!get(MapPages+map/(Page/Sector)))return false;
    memcpy(clear+(map%(Page/Sector))*Sector,used,Sector);
    dirty=true;
    if(!get(MapPages+block/(Page/Sector)))return false;
    memcpy(used,clear+(block%(Page/Sector))*Sector,Sector);
   }
   map=block;
  }
  const Word bit=c%(8*Sector);
  if(marked(used,bit))return false;
  mark(used,bit);
  return true;
 }
 bool storeCursor(Word index,Cursor& cursor,bool save){
  if(index<sizeof recent/sizeof *recent){
   if(save)recent[index]=cursor;else cursor=recent[index];
   return true;
  }
  const Word per=Page/sizeof(Cursor);
  if(!get(StackPages+index/per))return false;
  auto p=clear+(index%per)*sizeof(Cursor);
  if(save){memcpy(p,&cursor,sizeof cursor);dirty=true;}
  else memcpy(&cursor,p,sizeof cursor);
  return true;
 }
 bool push(Word first){
  Cursor saved=dir;
  if(depth>=clusters||!storeCursor(depth,saved,true))return false;
  ++depth;dir={first,0};return true;
 }
 bool pop(){
  Cursor saved{};
  if(!depth||!storeCursor(--depth,saved,false))return false;
  dir=saved;return true;
 }
 bool at(Word off,Byte& v){
  if(off>=fats*Sector)return false;
  const auto sector=reserved()+off/Sector;
  if(sector!=cache){
   cache=Invalid;
   if(!transfer(uint64_t(sector)*Sector,fat,sizeof fat))return false;
   cache=sector;
  }
  v=fat[off%Sector];return true;
 }
 Word link(Word c){
  if(!range(c))return 0;
  Word off=small?c+c/2:wide?c*4:c*2;
  Byte lo=0,hi=0;
  if(!at(off,lo)||!at(off+1,hi))return 0;
  Word x=lo|(Word(hi)<<8);
  if(small)x=(c&1)?x>>4:x&4095;
  if(ex)return le32(fat+off%Sector);
  if(wide)x=le32(fat+off%Sector)&0x0fffffff;
  return x>=(small?0xff8u:wide?0x0ffffff8u:0xfff8u)?Eoc:x;
 }
 bool valid(Word first,Word bytes){
  if(!bytes||bytes>uint64_t(clusters)*spc*Sector)return false;

  constexpr Word count=64;
  static_assert(sizeof label>=count*4);
  const Word n=(bytes-1)/(spc*Sector)+1;
  gap=(n+count-1)/count;linearRun=ex;
  for(Word i=0,c=first;i<n;i++){
   if(!(i&255)&&Word(millis()-tick)>=16){delay(1);tick=millis();}
   if(aborting||(ex&&(c<exFirstUser()||!exAllocated(c)))||!claim(c))return false;
   if(i%gap==0)put32(reinterpret_cast<Byte*>(label)+4*(i/gap),c);
   if(c!=first+i)linearRun=false;
   c=contiguous?(i+1==n?Eoc:c+1):link(c);
   if(i+1==n)return c==Eoc;
  }
  return false;
 }
 bool frozen(){
  if(!sync()||!finish())return false;
  page=Invalid;

  used=new(std::nothrow) Byte[std::min<Word>(Sector,(clusters+9)/8)]{};
  if(!used)return false;
  if(ex)return exFrozen();
  initial(fat,0);
  if(!get(0)||memcmp(clear+11,fat+11,wide?41:25)||
     clear[510]!=0x55||clear[511]!=0xaa)return false;
  if(wide){
   if(!claim(2))return false;
   dir={2,0};
  }
  return true;
 }
 bool read(Word pos,void* dst,size_t n){
  if(aborting||!dst||pos>size||n>size-pos)return false;
  if(!n)return true;
  const Word stride=spc*Sector,target=pos/stride;
  if(target<song.index||target-song.index>1){
   const Word slot=target/gap;
   if(target<song.index||slot*gap>song.index){
    song.current=le32(reinterpret_cast<const Byte*>(label)+4*slot);
    song.index=slot*gap;
   }
  }
  auto b=static_cast<Byte*>(dst);
  while(n){
   while(song.index<pos/stride){
    if(aborting)return false;
    song.current=contiguous?song.current+1:link(song.current);
    if(!range(song.current))return false;
    song.index++;
   }
   Word off=pos%stride,take=std::min<size_t>(stride-off,n);
   if(!range(song.current)||!transfer(startOf(song.current)+off,b,take))return false;
   pos+=take;b+=take;n-=take;
  }
  return true;
 }
 static bool readTrack(void* ctx,Word p,void* dst,size_t n){
  auto self=static_cast<Inbox*>(ctx);
  return self->read(p,dst,n)||fail(aborting?"Transfer canceled":"Cannot read music");
 }
 void longName(const Byte* d){
  constexpr Byte positions[]={1,3,5,7,9,14,16,18,20,22,24,28,30};
  const Byte seq=d[0]&0x1f;
  if(d[0]&0x40){
   expected=seq;checksum=d[13];memset(label,0,sizeof label);
  }
  if(seq<1||seq>20||expected!=seq||d[13]!=checksum||(d[0]&0xa0)||d[12]||le16(d+26)){
   expected=0;label[0]=0;return;
  }
  --expected;
  auto p=label+13*expected;
  for(auto i:positions){
   unsigned c=le16(d+i);
   *p++=!c||c==65535?0:c>=32&&c<=126&&!strchr("/\\:*?\"<>|",int(c))?char(c):'_';
  }
 }
 bool resolve(const Byte* d){
  Byte sum=0;
  for(unsigned i=0;i<11;i++)sum=Byte((sum>>1)+(sum<<7)+d[i]);
  if(expected||!label[0]||sum!=checksum){
   auto p=label;
   for(unsigned i=0;i<11;i++){
    if(d[i]==' ')continue;
    if(d[i]<32||d[i]>=127||strchr("/\\:*?\"<>|",d[i]))return false;
    if(i==8)*p++='.';
    *p++=d[i];
   }
   *p=0;
  }
  return label[0]&&label[0]!='.'&&strcasecmp(label,"System Volume Information")&&
         strcasecmp(label,"$RECYCLE.BIN")&&strcasecmp(label,"__MACOSX");
 }
 #include "ExReader.inc"
 bool nextSong(Reader& out,char* name,size_t cap){
  if(ex)return exNextSong(out,name,cap);
  static const char* const suffixes[]={".mp3",".mp2",".mp1",".wav",".wave",".aif",".aiff",".aifc",".flac"};
  Byte d[32]{};
  auto bad=[](){return fail("Invalid music volume");};
  expected=0;label[0]=0;
  while(!aborting){
   auto& cur=dir;
   if(!(cur.index&255)&&Word(millis()-tick)>=16){delay(1);tick=millis();}
   bool done=false;
   if(!depth&&!wide){
    if(cur.index>=entries)return false;
    if(!transfer(root*Sector+32*cur.index++,d,sizeof d))return bad();
   }else{
    if(cur.index>=spc*(Sector/32)){
     cur.current=link(cur.current);cur.index=0;
     if(cur.current==Eoc)done=true;
     else if(!claim(cur.current))return bad();
    }
    if(!done&&!transfer(startOf(cur.current)+32*cur.index++,d,sizeof d))return bad();
   }
   if(done||!d[0]){
    if(!depth)return false;
    if(!pop())return bad();
    expected=0;label[0]=0;continue;
   }
   if(d[0]!=0xe5&&d[11]==0x0f){longName(d);continue;}
   const bool relevant=d[0]!='.'&&d[0]!=0xe5&&!(d[11]&0xce)&&resolve(d);
   expected=0;
   const char* suffix=strrchr(label,'.');
   bool accept=false;
   if(relevant&&suffix)for(auto ext:suffixes)if(!strcasecmp(ext,suffix)){accept=true;break;}
   const Word first=le16(d+26)|(wide?((le16(d+20)&4095u)<<16):0u);
   const Word length=le32(d+28);
   if(relevant&&(d[11]&16)){
    if(!claim(first)||!push(first))return bad();
   }else if(accept&&length){
    const auto ext=strlen(suffix);
    if(cap<=ext+1)return bad();

    const auto prefix=std::min<size_t>(cap-1-ext,suffix-label);
    memcpy(name,label,prefix);memcpy(name+prefix,suffix,ext+1);
    if(!valid(first,length)){name[0]=0;return bad();}
    song={first,0};size=length;
    out={length,this,readTrack};return true;
   }
   label[0]=0;
  }
  return false;
 }
};

Inbox* inbox=nullptr;
bool online=false;

constexpr Word Deadline=8000;
bool submit(Word lba,Word offset,void* data,Word n,bool write){
 int idle=Free;
 if(phase.load()!=2||aborting||unloaded||
    !request.status.compare_exchange_strong(idle,Building))return false;
 if(phase.load()!=2||aborting||unloaded){request.status=Free;return false;}
 if(write)lastWrite=millis();
 const auto end=uint64_t(lba)+(offset+n+Sector-1)/Sector;
 if(n&&!write&&blankFAT.contains(lba,end)){
  memset(data,0,n);
  lastAccess=millis();hostSeen=true;request.status=Free;return true;
 }
 if(n&&write)blankFAT.cover(lba,end);
 request.lba=lba;request.offset=offset;request.data=data;request.n=n;request.write=write;request.ok=false;
 const Word start=millis();
 request.advanced=start;
 request.status=Pending;
 PocketVM::wakeUSB();
 for(;;){
  int state=request.status.load();
  if(state==Complete)break;

  const auto at=request.advanced.load(),now=Word(millis());
  if(aborting||phase.load()!=2||Word(now-at)>=Deadline||Word(now-start)>=2*Deadline){

   if((state==Pending||state==Serving)&&request.status.compare_exchange_strong(
       state,state==Pending?Free:Abandoned)){
    if(phase.load()==2&&!aborting)fail("Storage timed out");
    return false;
   }
  }
  xSemaphoreTake(request.signal,pdMS_TO_TICKS(20));
 }
 const bool ok=request.ok;
 if(ok&&n)hostSeen=true;
 request.status=Free;
 return ok;
}
bool attach(const EmptyTail& ranges){
 int idle=Free;
 if(!request.status.compare_exchange_strong(idle,Switching))return fail("USB busy");
 if(!request.signal)request.signal=xSemaphoreCreateBinaryStatic(&request.storage);
 if(!request.signal){request.status=Free;return fail("USB unavailable");}

 if(inbox->card){
  if(ESP.getFreeHeap()>=16*1024&&ESP.getMaxAllocHeap()>=4*1024)
   inbox->scratch=new(std::nothrow) Byte[Page];
 }
 blankFAT=ranges;hostSeen=false;
 retryQueued=false;
 lastAccess=millis();
 request.status=Free;
 phase=2;
 online=publish(inbox->sectors);
 if(!online)return fail("USB unavailable");
 return true;
}
void detach(){
 if(inbox)inbox->releaseBurst();
 if(online){

  if(*issue.load()&&configured()){

   delay(40);
   for(unsigned i=0;i<100&&waitHostSense()&&configured();++i)delay(10);
  }
  online=false;
  if(!publish(0))fail("USB reconnect failed");
 }
}
}
bool verifyCard(){
  const Word start=millis();
  bool valid=storage::sameCard();
  for(unsigned wait:{3u,15u,45u}){
   if(valid||!storage::mounted()||Word(millis()-start)>=1400||
      request.status.load()==Abandoned)break;
   delay(wait);
   valid=storage::recoverCard();
  }
  return valid;
}
bool exchange(Word lba,Word offset,void* p,Word n,bool write){
 if(offset>=Sector||!p||!n||n>4096)return false;
 return submit(lba,offset,p,n,write);
}
bool flushHost(){return submit(0,0,nullptr,0,false);}
bool available(){return phase.load()==2&&!aborting&&!unloaded;}
void hostReset(){hostSeen=false;}
bool hostReady(){return available()&&hostSeen.load()&&configured();}
bool receiving(){return hostReady()&&received()&&Word(millis()-lastWrite.load())<1200;}
void hostEject(){if(available()){requestedAt=millis();unloaded=true;requested=true;}}
void eject(){if(available()&&!requested){requestedAt=millis();requested=true;}}
void cancel(){if(!driveMode())aborting=true;}
bool canRetry(){
 return available()&&!requested&&!retryQueued&&request.status.load()==Free&&
        Word(millis()-lastAccess.load())>=10000;
}
bool retry(){
 bool idle=false;
 return canRetry()&&retryQueued.compare_exchange_strong(idle,true);
}
int state(){return phase.load();}
uint64_t received(){
 for(;;){
  const Word start=version.load();
  const Word lo=bytes.load(),hi=high.load();
  if(!(start&1)&&start==version.load())return (uint64_t(hi)<<32)|lo;
 }
}
const char* error(){return issue.load();}

bool begin(){
 if(inbox||phase)return false;
 storage::usbSession(true);
 aborting=false;requested=false;unloaded=false;countBytes(0);issue="";phase=1;
 inbox=new(std::nothrow) Inbox;
 if(!inbox)return fail("Memory busy");
 if(!inbox->init())return false;
 if(aborting)return fail("Transfer canceled");
 EmptyTail ranges;
 inbox->blankRanges(ranges);
 return attach(ranges);
}
void service(){
 if(!inbox)return;
 if(aborting&&phase.load()!=4)fail("Transfer canceled");

 if(phase.load()==3&&!online&&!driveMode())return;
 if(phase.load()!=2){detach();return;}
 int pending=Pending;
 if(request.status.compare_exchange_strong(pending,Serving)){
  inbox->servingHost=true;inbox->probed=false;
  bool ok=request.n?inbox->transfer(uint64_t(request.lba)*Sector+request.offset,request.data,request.n,request.write,true):inbox->sync();
  inbox->servingHost=inbox->probed=false;
  if(ok)lastAccess=millis();
  if(ok&&request.write){lastWrite=millis();countBytes(request.n);}
  if(!ok&&phase.load()!=4)fail(aborting?"Transfer canceled":inbox->fault?inbox->fault:
        request.n?(request.write?"USB storage write error":"USB storage read error"):"USB sync failed");
  request.finished(ok);
  return;
 }
 if(pending!=Free)return;
 const auto now=millis();
 if(!requested&&!retryQueued){

  if((inbox->dirty||inbox->changed||inbox->unflushed)&&Word(now-lastAccess.load())>=650&&
     !inbox->sync())fail(inbox->fault?inbox->fault:"USB sync failed");

  if(online&&available()&&enumerationStalled(hostSeen.load()||received()!=0)){
   int idle=Free;
   if(!request.status.compare_exchange_strong(idle,Switching))return;
   if(!requested&&!retryQueued&&available()&&!hostSeen&&!waitHostSense()&&
      !inbox->dirty&&!inbox->changed&&!inbox->unflushed&&!configured()){
    if(!publish(inbox->sectors,true))fail("USB reconnect failed");
   }
   request.status=Free;
  }
  return;
 }
 if(!requested){
  int idle=Free;
  if(!request.status.compare_exchange_strong(idle,Switching))return;

  if(!requested&&Word(millis()-lastAccess.load())>=10000){
   if(!inbox->sync())fail(inbox->fault?inbox->fault:"USB sync failed");
   else {hostSeen=false;if(!publish(inbox->sectors))fail("USB reconnect failed");}
   lastAccess=millis();
  }
  retryQueued=false;
  request.status=Free;
  return;
 }

 if(Word(now-requestedAt.load())<180||Word(now-lastAccess.load())<450)return;
 int idle=Free;
 if(!request.status.compare_exchange_strong(idle,Switching))return;
 if(Word(millis()-lastAccess.load())<450){request.status=Free;return;}
 phase=1;
 detach();
 request.status=Free;
 if(phase.load()==4)return;
 if(driveMode()?!(inbox->sync()&&inbox->finish()):!inbox->frozen())fail(inbox->fault?inbox->fault:"Check transfer and space");
 else phase=3;
}
bool next(Reader& out,char* name,size_t cap){
 out={};if(name&&cap)*name=0;
 return inbox&&phase.load()==3&&!aborting&&name&&cap&&inbox->nextSong(out,name,cap);
}
#include "MusicAdoption.inc"
static void retire(bool cleanup){
 if(driveMode())return;
 aborting=true;phase=1;
 detach();
 if(inbox){
  inbox->finish();
  if(cleanup&&inbox->drive)inbox->cleanup();
  delete inbox;inbox=nullptr;
 }
 storage::usbSession(false);
 phase=0;
}
void end(){retire(true);}
void keepInbox(){retire(false);}
}

#include "USBDrive.inc"
