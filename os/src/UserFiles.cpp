#include "UserFiles.h"
#ifdef POCKET_PRIVATE_FILES
#include "Vault50.h"
#include <algorithm>
#include <memory>
#include <new>
#include <cstring>
#include <strings.h>
#include <esp_random.h>
#include <mbedtls/gcm.h>
#include <mbedtls/platform_util.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <esp_heap_caps.h>

namespace pfs {
namespace record {
using u8=uint8_t;
struct Tag { u8 iv[12],auth[16]; };
static_assert(sizeof(Tag)==Overhead);

constexpr size_t MaxName=140, PathBytes=296;
static_assert(4+((MaxName+12+sizeof(Tag))*8+5)/6<=244);
static_assert(sizeof(FILINFO::fname)>=256,"requires FAT long file names");
constexpr char digits[]="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
struct Auth {
 u8 label[8]={'P','o','c','k','e','t','6','7'};
 u8 domain,kind;
 u8 id[12]{},revision[12]{},page[4]{};
 Auth(u8 d,u8 k):domain(d),kind(k){}
 Auth(const File& f,u8 kind,uint32_t index=0):Auth(f.domain,kind){
  memcpy(id,f.id,12);
  if(kind=='B'){
   memcpy(revision,f.revision,12);memcpy(page,&index,4);
  }
 }
};
static_assert(sizeof(Auth)==38);

struct Cipher {
 mbedtls_gcm_context ctx;
 bool ok;
 Cipher(){
  mbedtls_gcm_init(&ctx);
  const u8* key=vault50::key();
  ok=key && !mbedtls_gcm_setkey(&ctx,MBEDTLS_CIPHER_ID_AES,key,256);
 }
 ~Cipher(){mbedtls_gcm_free(&ctx);}
 bool run(bool encode,const Auth& aad,Tag& t,const u8* in,u8* out,unsigned n){
  if(!ok||!n)return false;
  const u8* data=reinterpret_cast<const u8*>(&aad);
  if(encode){
   esp_fill_random(t.iv,sizeof t.iv);
   return !mbedtls_gcm_crypt_and_tag(&ctx,MBEDTLS_GCM_ENCRYPT,n,t.iv,sizeof t.iv,
                                      data,sizeof aad,in,out,sizeof t.auth,t.auth);
  }
  int rc=mbedtls_gcm_auth_decrypt(&ctx,n,t.iv,sizeof t.iv,data,sizeof aad,
                                  t.auth,sizeof t.auth,in,out);

  if(rc&&rc!=MBEDTLS_ERR_GCM_AUTH_FAILED)ok=false;
  return !rc;
 }
};
}
namespace {
using namespace record;

struct Path {
 char base[48]{};
 const char* leaf=nullptr;
 u8 domain=0;
 bool parse(const char* path){
  if(!path||(path[0]!='0'&&path[0]!='1')||path[1]!=':'||path[2]!='/')return false;
  const char* roots[]={"/Pocket/Home","/Pocket/Data/Notes","/Pocket/Data/Arcade","/Pocket/Data/Contacts","/Pocket/Data/Files","/Pocket/Data/Lists"};
  for(unsigned i=0;i<sizeof(roots)/sizeof(*roots);++i){
   const size_t n=2+strlen(roots[i]);
   if(strncasecmp(path+2,roots[i],n-2)||(path[n]&&path[n]!='/'))continue;
   memcpy(base,path,n);base[n]=0;
   domain=i+1;
   if(!path[n])return true;
   leaf=path+n+1;
   return valid(leaf);
  }

  constexpr size_t prefix=sizeof("0:/Pocket/Data/")-1;
  if(!strncasecmp(path+2,"/Pocket/Data/",prefix-2)){
   auto s=path+prefix;
   if((*s!='M'&&*s!='L')||!s[1]||!s[2]||(s[3]&&s[3]!='/'))return false;
   constexpr char hex[]="0123456789ABCDEF";
   auto hi=strchr(hex,s[1]),lo=strchr(hex,s[2]);
   if(!hi||!lo||hi-hex>(*s=='M'?3:0))return false;
   domain=u8((*s=='M'?32:16)+16*(hi-hex)+(lo-hex));
   memcpy(base,path,prefix+3);base[prefix+3]=0;
   if(!s[3])return true;
   leaf=s+4;
   return valid(leaf);
  }
  if(strcasecmp(path+2,"/Pocket")&&strcasecmp(path+2,"/Pocket/Data"))return false;
  strcpy(base,path);return true;
 }
 static bool valid(const char* name){
  if(!*name||strlen(name)>MaxName)return false;
  for(auto p=name;*p;){
   const size_t n=strcspn(p,"/");
   if(!n||n>80||*p=='.'||*p==' '||p[n-1]==' '||p[n-1]=='.')return false;
   for(size_t i=0;i<n;i++)
     if(p[i]<32||p[i]>126||strchr("~:\\*?\"<>|",p[i]))return false;
   p+=n;
   if(*p){++p;if(!*p)return false;}
  }
  return true;
 }
};

struct Turn {
 unsigned examined=0;
 TickType_t since=xTaskGetTickCount();
 bool more(){
  if((examined&15)==15&&xTaskGetTickCount()-since>=pdMS_TO_TICKS(8)){
   vTaskDelay(1);since=xTaskGetTickCount();
  }
  return examined++<32768;
 }
};
struct Label {
 u8 id[12]{};
 char name[MaxName+1]{};
 ~Label(){mbedtls_platform_zeroize(this,sizeof *this);}
};
static_assert(sizeof(Label)==12+MaxName+1);
struct Encoded {
 Tag t;
 u8 bytes[12+MaxName];
};
struct Name {
 char physical[PathBytes]{};
 Label clear{};
 bool directory=false;
 bool generate(const Path& p,bool folder){
  if(!p.leaf)return false;
  strcpy(clear.name,p.leaf);
  Encoded box{};
  const unsigned len=12+strlen(p.leaf);
  if(!Cipher().run(true,Auth(p.domain,folder?'D':'F'),box.t,
                   reinterpret_cast<const u8*>(&clear),box.bytes,len))return false;
  strcpy(physical,p.base);strcat(physical,folder?"/P67D":"/P67F");
  auto* dst=physical+strlen(physical);
  auto* raw=reinterpret_cast<const u8*>(&box);
  uint32_t acc=0;unsigned bits=0;
  for(unsigned i=0;i<sizeof(Tag)+len;++i){
   acc=(acc<<8)|raw[i];bits+=8;
   while(bits>=6){bits-=6;*dst++=digits[(acc>>bits)&63];}
  }
  if(bits)*dst++=digits[(acc<<(6-bits))&63];
  *dst=0;
  return true;
 }
 bool decode(Cipher& cipher,u8 domain,const char* s){
  if(strncmp(s,"P67",3)||(s[3]!='D'&&s[3]!='F'))return false;
  directory=s[3]=='D';
  Encoded box{};
  auto* raw=reinterpret_cast<u8*>(&box);
  unsigned n=0,acc=0,bits=0;
  for(s+=4;*s;s++){
   const auto* k=strchr(digits,*s);
   if(!k)return false;
   acc=(acc<<6)|unsigned(k-digits);bits+=6;
   if(bits>=8){
    bits-=8;
    if(n==sizeof box)return false;
    raw[n++]=u8(acc>>bits);
   }
  }
  if(bits>=6||(acc&((1u<<bits)-1u))||n<=sizeof(Tag)+12)return false;
  if(!cipher.run(false,Auth(domain,directory?'D':'F'),box.t,box.bytes,
                 reinterpret_cast<u8*>(&clear),n-sizeof(Tag)))return false;
  const unsigned chars=n-sizeof(Tag)-12;
  clear.name[chars]=0;
  return strlen(clear.name)==chars&&Path::valid(clear.name);
 }
 FRESULT describe(FILINFO* info){
  if(directory){
   info->fattrib|=AM_DIR;
   if(info->fsize)return FR_DISK_ERR;
  }else{
   const uint64_t size=info->fsize;
   if(size<Header||size>UINT32_MAX)return FR_DISK_ERR;
   const uint64_t chunks=(size-Header+Block+Overhead-1)/(Block+Overhead);
   if(size<Header+chunks*Overhead)return FR_DISK_ERR;
   uint32_t plain=size-Header-chunks*Overhead;
   if(footprint(plain)!=size)return FR_DISK_ERR;
   info->fsize=plain;
  }
  auto* leaf=strrchr(clear.name,'/');
  strcpy(info->fname,leaf?leaf+1:clear.name);
  return FR_OK;
 }
 FRESULT find(const Path& p,FILINFO* details=nullptr){
  if(!p.leaf)return FR_INVALID_NAME;
  Cipher cipher;
  if(!cipher.ok)return FR_NOT_READY;
  FF_DIR d{};
  auto rc=f_opendir(&d,p.base);if(rc!=FR_OK)return rc;
  FILINFO fi{};
  Turn turn;
  for(;;){
   if(!turn.more()||!cipher.ok){rc=FR_DISK_ERR;break;}
   rc=f_readdir(&d,&fi);
   if(rc!=FR_OK)break;
   if(!fi.fname[0]){rc=FR_NO_FILE;break;}
   if((fi.fattrib&AM_DIR)||!decode(cipher,p.domain,fi.fname)||strcasecmp(clear.name,p.leaf))continue;
   if(fi.fattrib&(AM_SYS|AM_HID|AM_RDO)){rc=FR_DENIED;break;}
   strcpy(physical,p.base);strcat(physical,"/");strcat(physical,fi.fname);
   if(details){rc=describe(&fi);*details=fi;}
   break;
  }
  if(f_closedir(&d)!=FR_OK)return FR_DISK_ERR;
  return rc;
 }
};
struct Packet{
 Tag t;
 u8 payload[Block];
};
bool rawRead(FIL& f,void* b,unsigned n){
 UINT got=0;return f_read(&f,b,n,&got)==FR_OK&&got==n;
}
bool rawWrite(FIL& f,const void* b,unsigned n){
 UINT put=0;return f_write(&f,b,n,&put)==FR_OK&&put==n;
}
bool block(File& f,bool write,uint32_t page,unsigned len){
 Packet wire{};
 if(f_lseek(&f.raw,Header+page*(Block+Overhead))!=FR_OK)return false;
 if(write)return Cipher().run(true,Auth(f,'B',page),wire.t,f.buffer,wire.payload,len)&&
                 rawWrite(f.raw,&wire,Overhead+len);
 return rawRead(f.raw,&wire,Overhead+len)&&Cipher().run(false,Auth(f,'B',page),
                                    wire.t,wire.payload,f.buffer,len);
}
struct Meta {uint32_t length;u8 revision[12];};
struct Envelope {Tag t;u8 payload[sizeof(Meta)];};
static_assert(sizeof(Envelope)==Header);
bool start(File& f){

 Envelope blank{};
 esp_fill_random(f.revision,sizeof f.revision);
 f.page=UINT32_MAX;f.bytes=f.pos=0;f.writing=true;
 return f_lseek(&f.raw,0)==FR_OK&&rawWrite(f.raw,&blank,sizeof blank);
}
bool load(File& f){
 Envelope box{};Meta m{};
 if(!rawRead(f.raw,&box,sizeof box)||!Cipher().run(false,Auth(f,'H'),box.t,
    box.payload,reinterpret_cast<u8*>(&m),sizeof m)||footprint(m.length)!=f_size(&f.raw))return false;
 memcpy(f.revision,m.revision,12);f.bytes=m.length;return true;
}
bool commit(File& f){
 const unsigned tail=f.pos%Block;
 if(tail&&!block(f,true,f.pos/Block,tail))return false;
 Envelope box{};Meta m{};
 m.length=f.bytes;memcpy(m.revision,f.revision,sizeof m.revision);
 return f_size(&f.raw)==footprint(f.bytes)&&
   Cipher().run(true,Auth(f,'H'),box.t,reinterpret_cast<const u8*>(&m),box.payload,sizeof m)&&
   f_lseek(&f.raw,0)==FR_OK&&rawWrite(f.raw,&box,sizeof box)&&f_sync(&f.raw)==FR_OK;
}
}
FRESULT info(const char* path,FILINFO* data){
 Path p;
 if(!p.parse(path))return FR_INVALID_NAME;
 if(!p.leaf)return f_stat(p.base,data);
 return Name().find(p,data);
}
FRESULT mkdir(const char* path){
 Path p;if(!p.parse(path))return FR_INVALID_NAME;
 if(!p.leaf)return f_mkdir(p.base);
 Name name;
 auto rc=name.find(p);
 if(rc!=FR_NO_FILE)return rc==FR_OK?FR_EXIST:rc;
 esp_fill_random(name.clear.id,12);
 if(!name.generate(p,true))return FR_DISK_ERR;

 std::unique_ptr<FIL> f(new(std::nothrow) FIL{});
 if(!f)return FR_NOT_ENOUGH_CORE;
 rc=f_open(f.get(),name.physical,FA_WRITE|FA_CREATE_NEW);
 return rc==FR_OK?f_close(f.get()):rc;
}
FRESULT move(const char* src,const char* dst){
 Path a,b;
 if(!a.parse(src)||!b.parse(dst)||!a.leaf||!b.leaf||a.domain!=b.domain||src[0]!=dst[0])return FR_DENIED;
 Name first,last;
 auto rc=first.find(a);
 if(rc!=FR_OK)return rc;
 if(first.directory)return FR_DENIED;
 rc=last.find(b);
 if(rc!=FR_NO_FILE)return rc==FR_OK?FR_EXIST:rc;
 memcpy(last.clear.id,first.clear.id,12);
 if(!last.generate(b,false))return FR_DISK_ERR;
 return f_rename(first.physical,last.physical);
}
FRESULT remove(const char* path){
 Path p;if(!p.parse(path)||!p.leaf)return FR_INVALID_NAME;
 Name name;auto rc=name.find(p);
 if(rc!=FR_OK)return rc;
 return name.directory?FR_DENIED:f_unlink(name.physical);
}
FRESULT scan(Directory* d,const char* path,bool merge){
 Path p;if(!p.parse(path)||!p.domain)return FR_INVALID_NAME;
 if(!vault50::key())return FR_NOT_READY;
 d->domain=p.domain;
 strcpy(d->root,p.leaf?p.leaf:"");
 strcpy(d->base,p.base);d->last[0]=0;d->second=false;
 d->merge=merge&&path[0]=='1'&&pocketfiles::sd();
 memset(d->seen,0,sizeof d->seen);
 auto rc=f_opendir(&d->raw,p.base);
 d->active=rc==FR_OK;
 return rc;
}
FRESULT next(Directory* d,FILINFO* info){
 if(!d->active){info->fname[0]=0;return FR_OK;}
 const size_t k=strlen(d->root);
 Cipher cipher;
 if(!cipher.ok)return FR_NOT_READY;
 Name name;
 Turn turn;
 for(;;){
  if(!turn.more()||!cipher.ok)return FR_DISK_ERR;
  auto rc=f_readdir(&d->raw,info);
  d->last[0]=0;
  if(rc!=FR_OK)return rc;
  if(!info->fname[0]){
   if(!d->merge||d->second)return FR_OK;
   d->active=false;
   if(f_closedir(&d->raw)!=FR_OK)return FR_DISK_ERR;
   d->base[0]='0';d->second=true;
   rc=f_opendir(&d->raw,d->base);
   if(rc==FR_NO_FILE||rc==FR_NO_PATH)return FR_OK;
   if(rc!=FR_OK)return rc;
   d->active=true;continue;
  }
  if((info->fattrib&AM_DIR)||!name.decode(cipher,d->domain,info->fname))continue;
  auto* s=name.clear.name;
  if(k&&(strncasecmp(s,d->root,k)||s[k]!='/'))continue;
  if(strchr(s+k+(k>0),'/'))continue;
  if(d->merge){

   unsigned hash=0;
   for(auto* a=s;*a;++a)hash=(hash*33u+unsigned(*a|32))&255u;
   const uint32_t mask=1u<<(hash%32);
   if(!d->second)d->seen[hash/32]|=mask;
   else if(d->seen[hash/32]&mask){
    char check[200];strcpy(check,d->base);check[0]='1';strcat(check,"/");strcat(check,s);
    FILINFO dupe{};
    auto located=pfs::info(check,&dupe);
    if(located==FR_OK)continue;
    if(located!=FR_NO_FILE)return located;
   }
  }
  if(!name.directory&&!(info->fattrib&(AM_HID|AM_SYS|AM_RDO))){
   strcpy(d->last,d->base);strcat(d->last,"/");strcat(d->last,info->fname);
   memcpy(d->id,name.clear.id,sizeof d->id);
  }
  if(name.describe(info)!=FR_OK){

   const auto leaf=strrchr(s,'/');
   strcpy(info->fname,leaf?leaf+1:s);
   info->fattrib|=AM_RDO;info->fsize=UINT32_MAX;d->last[0]=0;
  }
  return FR_OK;
 }
}
FRESULT finish(Directory* d){
 if(!d->active)return FR_OK;
 d->active=false;return f_closedir(&d->raw);
}
FRESULT openListed(File* f,Directory* d){
 if(!d->active||!d->last[0]||f->active||!vault50::key())return FR_DENIED;
 auto rc=f_open(&f->raw,d->last,FA_READ);
 if(rc!=FR_OK)return rc;
 f->domain=d->domain;memcpy(f->id,d->id,12);
 f->pos=0;f->page=UINT32_MAX;f->writable=f->failed=f->writing=false;
 if(!load(*f)){f_close(&f->raw);return FR_DISK_ERR;}
 f->active=true;return FR_OK;
}
FRESULT open(File* f,const char* path,int mode){
 Path p;
 if(!p.parse(path)||!p.leaf||f->active)return FR_INVALID_NAME;
 Name name;
 auto rc=name.find(p);
 const bool create=(mode&FA_CREATE_NEW)!=0;
 if(create){
  if(rc!=FR_NO_FILE)return rc==FR_OK?FR_EXIST:rc;
  esp_fill_random(name.clear.id,12);
  if(!name.generate(p,false))return FR_DISK_ERR;
 }else if(rc!=FR_OK)return rc;
 else if(name.directory)return FR_DENIED;
 if(mode!=FA_READ&&mode!=(FA_READ|FA_WRITE)&&mode!=(FA_WRITE|FA_CREATE_NEW))return FR_DENIED;
 rc=f_open(&f->raw,name.physical,mode);
 if(rc!=FR_OK)return rc;
 f->domain=p.domain;memcpy(f->id,name.clear.id,12);
 f->pos=0;f->page=UINT32_MAX;f->failed=f->writing=false;
 if(create?!start(*f):!load(*f)){
  f_close(&f->raw);
  if(create)f_unlink(name.physical);
  return FR_DISK_ERR;
 }
 f->active=true;f->writable=(mode&FA_WRITE)!=0;
 return FR_OK;
}
FRESULT seek(File* f,uint32_t offset){
 if(!f->active||f->writing||f->failed||offset>f->bytes)return FR_DENIED;
 f->pos=offset;return FR_OK;
}
FRESULT read(File* f,void* data,UINT len,UINT* got){
 *got=0;
 if(!f->active||f->writing||f->failed||!vault50::key())return FR_DENIED;
 auto* dst=static_cast<u8*>(data);
 while(*got<len&&f->pos<f->bytes){
  const uint32_t page=f->pos/Block;
  const unsigned n=std::min<uint32_t>(Block,f->bytes-page*Block);
  if(page!=f->page){
   if(!block(*f,false,page,n)){
    f->failed=true;
    mbedtls_platform_zeroize(data,*got);*got=0;
    return FR_DISK_ERR;
   }
   f->page=page;
  }
  const unsigned at=f->pos%Block,take=std::min<unsigned>(n-at,len-*got);
  memcpy(dst+*got,f->buffer+at,take);f->pos+=take;*got+=take;
 }
 return FR_OK;
}
FRESULT write(File* f,const void* data,UINT len,UINT* put){
 *put=0;
 if(!f->active||!f->writable||f->failed||!vault50::key())return FR_DENIED;
 if(footprint(uint64_t(f->pos)+len)>UINT32_MAX){f->failed=true;return FR_DISK_ERR;}
 if(!f->writing){

  if(f->pos||len<f->bytes)return FR_DENIED;
  if(!start(*f)){f->failed=true;return FR_DISK_ERR;}
 }
 auto* src=static_cast<const u8*>(data);
 while(*put<len){
  const unsigned at=f->pos%Block,take=std::min<unsigned>(Block-at,len-*put);
  memcpy(f->buffer+at,src+*put,take);
  f->pos+=take;f->bytes=f->pos;*put+=take;
  if(f->pos%Block==0&&!block(*f,true,f->pos/Block-1,Block)){
   f->failed=true;return FR_DISK_ERR;
  }
 }
 return FR_OK;
}
FRESULT sync(File* f){
 if(!f->active||f->failed)return FR_DISK_ERR;
 if(f->writing&&!commit(*f)){f->failed=true;return FR_DISK_ERR;}
 f->writing=false;
 return FR_OK;
}
FRESULT close(File* f){
 if(!f->active)return FR_INVALID_OBJECT;
 auto rc=sync(f);
 if(f_close(&f->raw)!=FR_OK)rc=FR_DISK_ERR;
 f->active=false;
 mbedtls_platform_zeroize(f->buffer,sizeof f->buffer);
 return rc;
}

struct MusicStream::Window {
 static constexpr unsigned Capacity=4*Block;
 alignas(4) u8 bytes[Capacity];
 Cipher cipher;
 const File* owner;
 uint32_t pos;
 unsigned next=0,end=0;
 bool writing;
 explicit Window(const File& f):owner(&f),pos(f.pos),writing(f.writing){}
 ~Window(){mbedtls_platform_zeroize(bytes,sizeof bytes);}
 unsigned run(File& f)const{return Capacity-unsigned(f_tell(&f.raw)%Block);}
 bool flush(File& f){
  if(end&&!rawWrite(f.raw,bytes,end))return false;
  end=0;return true;
 }
 bool push(File& f,uint32_t page){
  alignas(4) Packet wire;
  if(!cipher.run(true,Auth(f,'B',page),wire.t,f.buffer,wire.payload,Block))return false;
  auto* p=reinterpret_cast<const u8*>(&wire);
  unsigned left=sizeof wire;
  while(left){
   const unsigned limit=run(f),take=std::min(left,limit-end);
   memcpy(bytes+end,p,take);p+=take;left-=take;end+=take;
   if(end==limit&&!flush(f))return false;
  }
  return true;
 }
 bool pull(File& f,uint32_t page,unsigned length){
  alignas(4) Packet wire;
  auto* p=reinterpret_cast<u8*>(&wire);
  unsigned left=Overhead+length;
  while(left){
   if(next==end){
    if(f_tell(&f.raw)>=f_size(&f.raw))return false;
    next=0;end=std::min<unsigned>(run(f),f_size(&f.raw)-f_tell(&f.raw));
    if(!rawRead(f.raw,bytes,end))return false;
   }
   const unsigned take=std::min(left,end-next);
   memcpy(p,bytes+next,take);next+=take;p+=take;left-=take;
  }
  return cipher.run(false,Auth(f,'B',page),wire.t,wire.payload,f.buffer,length);
 }
};
MusicStream::~MusicStream(){delete window;}
bool MusicStream::ready(File& f,bool writing){
 if(!f.active||f.failed||!vault50::key()||f.writing!=writing)return false;
 if(!tried){
  if(writing){
   if(!f.writable||f.pos!=f.bytes||f_tell(&f.raw)!=Header+(f.pos/Block)*(Block+Overhead))
    return false;
  }else if(f.pos||f_tell(&f.raw)!=Header)return false;
  tried=true;

  if(heap_caps_get_free_size(MALLOC_CAP_8BIT)>=16*1024)
   window=new(std::nothrow) Window(f);
  if(window&&!window->cipher.ok){delete window;window=nullptr;}
 }
 return !window||(window->owner==&f&&window->pos==f.pos&&window->writing==writing);
}
bool MusicStream::write(File& f,const void* data,UINT length){
 if(!ready(f,true)||footprint(uint64_t(f.pos)+length)>UINT32_MAX){
  f.failed=true;return false;
 }
 if(!window){
  UINT n=0;return pfs::write(&f,data,length,&n)==FR_OK&&n==length;
 }
 auto* p=static_cast<const u8*>(data);
 while(length){
  const unsigned at=f.pos%Block,take=std::min<unsigned>(Block-at,length);
  memcpy(f.buffer+at,p,take);p+=take;length-=take;
  f.bytes=f.pos+=take;
  if(f.pos%Block==0&&!window->push(f,f.pos/Block-1)){
   f.failed=true;return false;
  }
 }
 window->pos=f.pos;
 return true;
}
bool MusicStream::finish(File& f){

 if(!f.active||!f.writing||f.failed||!vault50::key()||
    (window&&(window->owner!=&f||window->pos!=f.pos||!window->writing||!window->flush(f))))
  f.failed=true;
 delete window;window=nullptr;tried=false;
 return !f.failed;
}

template<class Fetch>
static bool readMusicPages(File& f,void* data,UINT length,Fetch fetch){
 auto* p=static_cast<u8*>(data);
 for(unsigned done=0;done<length;){
  const uint32_t page=f.pos/Block;
  const unsigned n=std::min<uint32_t>(Block,f.bytes-page*Block);
  if(f.page!=page){
   if(!fetch(page,n)){
    mbedtls_platform_zeroize(data,done);f.failed=true;return false;
   }
   f.page=page;
  }
  const unsigned at=f.pos%Block,take=std::min<unsigned>(n-at,length-done);
  memcpy(p+done,f.buffer+at,take);f.pos+=take;done+=take;
 }
 return true;
}
bool MusicStream::read(File& f,void* data,UINT length){
 if(!ready(f,false)||f.pos>f.bytes||length>f.bytes-f.pos){
  f.failed=true;return false;
 }
 if(!window){
  UINT n=0;return pfs::read(&f,data,length,&n)==FR_OK&&n==length;
 }
 if(!readMusicPages(f,data,length,[&](uint32_t page,unsigned n){return window->pull(f,page,n);}))
  return false;
 window->pos=f.pos;
 return true;
}
void MusicStream::cancel(File& f){
 if(f.active&&f.writing)f.failed=true;
 delete window;window=nullptr;tried=false;
}
bool readMusic(File& f,void* data,UINT length){
 if(!f.active||f.writing||f.failed||!vault50::key()||f.pos>f.bytes||length>f.bytes-f.pos)return false;
 if(!length)return true;

 if(f.page==f.pos/Block&&length<=Block-f.pos%Block){
  memcpy(data,f.buffer+f.pos%Block,length);f.pos+=length;return true;
 }
 Cipher cipher;
 return readMusicPages(f,data,length,[&](uint32_t page,unsigned n){
  const auto target=Header+page*(Block+Overhead);
  if(f_tell(&f.raw)!=target&&(f_lseek(&f.raw,target)!=FR_OK||f_tell(&f.raw)!=target))return false;
  alignas(4) Packet packet;
  return rawRead(f.raw,&packet,Overhead+n)&&
         cipher.run(false,Auth(f,'B',page),packet.t,packet.payload,f.buffer,n);
 });
}

FRESULT locate(char* path){
 FILINFO i{};
 auto rc=info(path,&i);
 if(rc==FR_OK)return rc;
 if(rc!=FR_NO_PATH&&rc!=FR_NO_FILE)return rc;
 if(path[0]!='1'||!pocketfiles::sd())return FR_NO_FILE;
 path[0]='0';rc=info(path,&i);
 if(rc!=FR_OK)path[0]='1';
 return rc==FR_NO_PATH?FR_NO_FILE:rc;
}
namespace {
bool ensure(char* path){
 FILINFO f{};
 auto rc=info(path,&f);
 if(rc==FR_NO_FILE&&mkdir(path)==FR_OK)rc=info(path,&f);
 return rc==FR_OK&&(f.fattrib&AM_DIR)&&!(f.fattrib&(AM_HID|AM_SYS|AM_RDO))&&
        !strcasecmp(strrchr(path,'/')+1,f.fname);
}
bool parents(const char* path,bool baseOnly=false){
 Path p;
 if(!p.parse(path)||!p.leaf)return false;
 char copy[200];strcpy(copy,path);
 for(char* s=copy+3;(s=strchr(s,'/'));++s){
  *s=0;
  if(!ensure(copy))return false;
  if(baseOnly&&strlen(copy)==strlen(p.base))break;
  *s='/';
 }
 return true;
}
}
bool place(char* path,size_t payload){
 Path p;if(!p.parse(path)||!p.leaf||!vault50::key())return false;
 if(path[0]=='0'&&pocketfiles::sd())return true;
 if(!pocketfiles::ready()||path[0]!=pocketfiles::drive()[0])return false;
 if(onFlash(payload))return true;
 if(!pocketfiles::sd())return false;
 path[0]='0';
 FILINFO check{};
 if(parents(path)&&info(path,&check)==FR_NO_FILE)return true;
 path[0]=pocketfiles::drive()[0];return false;
}

namespace {
struct Object {
 char main[172]{},backup[172]{},stage[80]{};
 bool found=false,recovered=false,old=false;
 bool lookup(const char* name){
  if(!vault50::key()||!name||!Path::valid(name)||strlen(name)>MaxName-2||!strchr(name,'/'))return false;
  char drive=pocketfiles::ready()?pocketfiles::drive()[0]:'0';
  if(!pocketfiles::ready()&&!pocketfiles::sd())return false;
  strcpy(main,"0:/Pocket/Data/Files/A/");strcat(main,name);main[0]=drive;
  strcpy(backup,main);backup[sizeof("0:/Pocket/Data/Files/")-1]='B';
  auto a=locate(main),b=locate(backup);
  if((a!=FR_OK&&a!=FR_NO_FILE)||(b!=FR_OK&&b!=FR_NO_FILE))return false;
  if(b==FR_OK)old=true;
  recovered=a!=FR_OK&&old;found=a==FR_OK||old;
  if(recovered)main[0]=backup[0];
  return true;
 }
 const char* current()const{return recovered?backup:main;}
};
bool verified(File& f,const char* path,const void* data,size_t n){
 if(open(&f,path,FA_READ)!=FR_OK)return false;
 bool ok=!data||f.bytes==n;
 uint8_t b[128];UINT got=0;
 for(unsigned off=0;ok&&off<f.bytes;off+=got){
  ok=read(&f,b,sizeof b,&got)==FR_OK&&got&&
    (!data||!memcmp(b,static_cast<const uint8_t*>(data)+off,got));
 }
 mbedtls_platform_zeroize(b,sizeof b);
 return close(&f)==FR_OK&&ok;
}
}
int objectState(const char* name){
 Object o;
 if(!o.lookup(name))return -1;
 return o.found?1:0;
}
bool load(const char* name,void* data,size_t capacity,size_t& bytes){
 bytes=0;
 Object object;
 if(!data||!object.lookup(name)||!object.found)return false;
 std::unique_ptr<File> f(new(std::nothrow) File{});
 if(!f||open(f.get(),object.current(),FA_READ)!=FR_OK)return false;
 UINT got=0;
 const bool ok=f->bytes<=capacity&&read(f.get(),data,f->bytes,&got)==FR_OK&&got==f->bytes;
 if(close(f.get())!=FR_OK||!ok){mbedtls_platform_zeroize(data,got);return false;}
 bytes=got;return true;
}
bool store(const char* name,const void* data,size_t n){
 Object o;
 if(!data||footprint(n)>UINT32_MAX||!o.lookup(name))return false;
 std::unique_ptr<File> f(new(std::nothrow) File{});
 if(!f)return false;
 const char prior=o.main[0];
 bool internal=pocketfiles::ready()&&prior==pocketfiles::drive()[0];
 if(o.found){
  if(!verified(*f,o.current(),nullptr,0))return false;
  if(!o.recovered&&o.old&&remove(o.backup)!=FR_OK)return false;
 }
 if(internal&&!(o.found?fitsRewrite(f->bytes,n):onFlash(n))){
  if(!pocketfiles::sd())return false;
  o.main[0]='0';
 }
 if(!parents(o.main,true))return false;
 strcpy(o.stage,"0:/Pocket/Data/Files/T/");
 o.stage[0]=o.main[0];
 u8 salt[12];esp_fill_random(salt,sizeof salt);
 for(unsigned i=0;i<sizeof salt;i++){
  char part[]={digits[salt[i]>>4],digits[salt[i]&15],0};strcat(o.stage,part);
 }
 if(open(f.get(),o.stage,FA_WRITE|FA_CREATE_NEW)!=FR_OK)return false;
 UINT put=0;
 bool ok=write(f.get(),data,n,&put)==FR_OK&&put==n;
 if(close(f.get())!=FR_OK||!ok||!verified(*f,o.stage,data,n)){
  remove(o.stage);return false;
 }
 char original[sizeof o.main];strcpy(original,o.main);original[0]=prior;
 if(o.found&&!o.recovered){
  o.backup[0]=prior;
  if(move(original,o.backup)!=FR_OK){remove(o.stage);return false;}
 }
 if(move(o.stage,o.main)!=FR_OK){
  if(o.found&&!o.recovered)move(o.backup,original);
  remove(o.stage);return false;
 }
 if(o.found)remove(o.backup);
 if(internal)pocketfiles::refresh();
 return true;
}
}
#endif
