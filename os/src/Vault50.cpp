#include "Vault50.h"
#include "IdentityReset.h"
#include "Hosts915.h"
#include <Arduino.h>
#include <Preferences.h>
#include <nvs.h>
#include <mbedtls/gcm.h>
#include <mbedtls/pkcs5.h>
#include <mbedtls/md.h>
#include <mbedtls/hmac_drbg.h>
extern "C" {
#include <mbedtls/constant_time.h>
}
#ifdef POCKET_VAULT_KDF
#include "VaultKdf.h"
#endif
#ifdef ARDUINO
#include <esp_heap_caps.h>
#endif
#include <mbedtls/platform_util.h>
#include <esp_random.h>
#include <bootloader_random.h>
#include "Files.h"
#include "Storage.h"
#include <sys/stat.h>
#include <unistd.h>
#include <algorithm>
#include <atomic>
#include <memory>
#include <new>
#include <cstring>
#include <cctype>
namespace {
using u8=uint8_t;
void wipe(void* p,size_t n){mbedtls_platform_zeroize(p,n);}
struct Key {
 u8 b[32]={};
 ~Key(){wipe(b,sizeof b);}
};
struct Envelope {uint32_t version,rounds;u8 salt[16],iv[12],body[32],tag[16];};
Preferences store;
Key live,content;

struct Generator {
 u8 seed[48]{};
 mbedtls_hmac_drbg_context drbg{};
 bool fresh=false,ready=false;
 bool fill(u8* data,size_t len){
  if(fresh){
   mbedtls_hmac_drbg_init(&drbg);
   auto md=mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
   ready=md&&!mbedtls_hmac_drbg_seed_buf(&drbg,md,seed,sizeof seed);
   wipe(seed,sizeof seed);fresh=false;
  }
  if(!ready||!data||!len||mbedtls_hmac_drbg_random(&drbg,data,len)){
   if(data)wipe(data,len);
   return false;
  }
  return true;
 }
} passwordGenerator;
uint32_t generation=0;

std::atomic<bool> valid{false},sealed{false};
bool pending=false;

constexpr uint32_t Rounds=48000;

constexpr const char* identities[]={"netid","n9151","n9152","n9153"};
constexpr char pinPrefixes[]="pABC";
bool isPin(const char* name,char prefix){
 if(!name||name[0]!=prefix||strnlen(name,10)!=9)return false;
 for(unsigned i=1;i<=8;i++)
  if(!(name[i]>='0'&&name[i]<='9')&&!(name[i]>='a'&&name[i]<='f'))return false;
 return true;
}
struct ScopedName {
 const char* key;
 const char* aad;
 char pin[10],binding[19];

 void bind(unsigned slot,uint32_t scope){
  if(!slot)return;
  if(slot>3||!scope){key=aad=nullptr;return;}
  if(*key=='p'){
   memcpy(pin,key,sizeof pin);pin[0]=pinPrefixes[slot];key=pin;
  }else key=identities[slot];
  snprintf(binding,sizeof binding,"%s:%08x",key,unsigned(scope));aad=binding;
 }
 explicit ScopedName(const char* name):key(name),aad(name){
  if(name&&(!strcmp(name,"netid")||isPin(name,'p')))bind(hosts915::active(),hosts915::scope());
 }
 ScopedName(unsigned slot,uint32_t scope):key("netid"),aad("netid"){bind(slot,scope);}
};
bool hasCustom(Preferences& p){
 return p.isKey("hosts915")||p.isKey(identities[1])||p.isKey(identities[2])||p.isKey(identities[3]);
}
bool sdkKdf(const char* pass,const u8* salt,uint32_t rounds,u8* out){
 mbedtls_md_context_t mac;
 mbedtls_md_init(&mac);
 bool ok=!mbedtls_md_setup(&mac,mbedtls_md_info_from_type(MBEDTLS_MD_SHA256),1)&&
    !mbedtls_pkcs5_pbkdf2_hmac(&mac,(const u8*)pass,strlen(pass),salt,16,rounds,32,out);
 mbedtls_md_free(&mac);return ok;
}
#ifdef POCKET_VAULT_KDF
enum class Backend:u8{Unknown,Sdk,Software};
static Backend backend=Backend::Unknown;
static Backend measureKdf(){
 constexpr u8 salt[]={0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15};
 constexpr u8 expected[]={0x12,0xf4,0x1a,0xef,0x36,0x92,0x1f,0x2c,0x51,0x5d,0xf2,0xf8,0x9a,0x0a,0x6c,0x05,
                          0x2d,0x1c,0xb4,0x6d,0x61,0x7f,0x46,0x82,0xfc,0xc1,0x63,0xc1,0xcc,0xcf,0xc1,0x3d};
 uint32_t best[2]={UINT32_MAX,UINT32_MAX};bool good[2]={true,true};
 for(unsigned n=0;n<4;++n){

  const int i=n==1||n==2;
  if(!good[i])continue;
  const auto lib=i?vault510_derive:sdkKdf;
  Key result;const uint32_t started=micros();
  const bool ok=lib("PocketOS-KAT-510",salt,64,result.b);
  const uint32_t elapsed=uint32_t(micros()-started);
  good[i]=ok&&mbedtls_ct_memcmp(expected,result.b,32)==0;
  best[i]=std::min(best[i],elapsed);
 }
 if(good[1]&&(!good[0]||best[1]<best[0]))return Backend::Software;
 return good[0]?Backend::Sdk:Backend::Unknown;
}
#endif
static bool validPass(const char* pass){
 const size_t n=pass?strnlen(pass,33):0;return n>=4&&n<=32;
}
bool derive(const char* pass,const Envelope& e,Key& k){
 if(e.rounds!=Rounds||!validPass(pass))return false;
#ifdef POCKET_VAULT_KDF
 if(backend==Backend::Unknown)backend=measureKdf();
 if(backend==Backend::Unknown)return false;
 if(backend==Backend::Software)return vault510_derive(pass,e.salt,Rounds,k.b);
#endif
 return sdkKdf(pass,e.salt,Rounds,k.b);
}

struct Session {
 Key seed,proof,binding;
 u8 misses=0;
 bool armed=false;
 void retire(){
  armed=false;misses=0;
  wipe(proof.b,sizeof proof.b);wipe(binding.b,sizeof binding.b);
 }

 bool tag(const Envelope& e,const u8* value,size_t len,bool guard,Key& dst)const{
  u8 data[1+sizeof(Envelope)+32+32]={};
  data[0]=guard?2:1;
  memcpy(data+1,&e,sizeof e);memcpy(data+1+sizeof e,live.b,32);
  memcpy(data+1+sizeof e+32,value,len);
  auto md=mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
  const bool ok=md&&!mbedtls_md_hmac(md,seed.b,32,data,sizeof data,dst.b);
  wipe(data,sizeof data);return ok;
 }
 void arm(const Envelope& e,const char* pass){
  retire();
  if(e.version!=1||e.rounds!=Rounds||!validPass(pass))return;
  if(tag(e,(const u8*)pass,strlen(pass),false,proof)&&tag(e,proof.b,32,true,binding))
   armed=true;
  else retire();
 }

 int attempt(const Envelope& e,const char* pass){
  if(!armed)return 0;
  Key check;
  if(misses>=3||!tag(e,proof.b,32,true,check)||mbedtls_ct_memcmp(check.b,binding.b,32)||
     !tag(e,(const u8*)pass,strlen(pass),false,check)){
   retire();return 0;
  }
  if(!mbedtls_ct_memcmp(proof.b,check.b,32)){misses=0;return 1;}
  if(++misses>=3)retire();
  return -1;
 }
};
static Session* session=nullptr;
static bool seedReady=false;
static void seedBoot(){
 if(!session){
#ifdef ARDUINO
  void* memory=heap_caps_malloc(sizeof(Session),MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT);
  if(memory)session=new(memory) Session;
#else
  session=new(std::nothrow) Session;
#endif
 }
 if(session)session->retire();

 bootloader_random_enable();
 esp_fill_random(live.b,32);
 if(session)esp_fill_random(session->seed.b,32);
 esp_fill_random(passwordGenerator.seed,sizeof passwordGenerator.seed);
 passwordGenerator.fresh=true;
 bootloader_random_disable();
 seedReady=true;
}
struct Gcm{
 mbedtls_gcm_context ctx;
 Gcm(){mbedtls_gcm_init(&ctx);}
 ~Gcm(){mbedtls_gcm_free(&ctx);}
 bool init(const u8* k){return !mbedtls_gcm_setkey(&ctx,MBEDTLS_CIPHER_ID_AES,k,256);}
 bool open(const u8* k,const u8* iv,const u8* src,size_t n,const u8* tag,void* out,const char* name){
  return init(k)&&!mbedtls_gcm_auth_decrypt(&ctx,n,iv,12,(const u8*)name,strlen(name),tag,16,src,(u8*)out);
 }
 bool seal(const u8* k,u8* iv,const void* src,size_t n,u8* out,u8* tag,const char* name){
  esp_fill_random(iv,12);
  return init(k)&&!mbedtls_gcm_crypt_and_tag(&ctx,MBEDTLS_GCM_ENCRYPT,n,iv,12,(const u8*)name,strlen(name),(const u8*)src,out,16,tag);
 }
};
constexpr char label[]="PocketOS/Device/1";

bool checksum(const Envelope& e,u8 *out){
 Key hash;
 if(mbedtls_md(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256),(const u8*)&e,sizeof(e)-sizeof(e.tag),hash.b))return false;
 memcpy(out,hash.b,16);return true;
}
bool openUnprotected(const Envelope& e,Key& k){
 u8 h[16];
 if(e.version!=1||e.rounds||!checksum(e,h)||memcmp(h,e.tag,16))return false;
 memcpy(k.b,e.body,32);return true;
}
bool persist(const char* pass){
 Envelope e{};e.version=1;
 if(*pass){
  e.rounds=Rounds;esp_fill_random(e.salt,16);Key derived;
  if(!derive(pass,e,derived)||!Gcm().seal(derived.b,e.iv,live.b,32,e.body,e.tag,label))return false;
 }else {memcpy(e.body,live.b,32);if(!checksum(e,e.tag))return false;}
 bool ok=store.putBytes("master",&e,sizeof e)==sizeof e;
 if(ok){
  sealed=!!e.rounds;
  if(session)session->arm(e,pass);
 }
 wipe(&e,sizeof e);
 return ok;
}
}
namespace vault50 {

static bool activate(const Key& root){
 Key file;
 uint32_t epoch=0;
 if(store.isKey("content")){
  u8 box[60];
  if(store.getBytes("content",box,sizeof box)!=sizeof box||
     !Gcm().open(root.b,box,box+28,32,box+12,file.b,"content"))return false;
  memcpy(&epoch,box,sizeof epoch);
  if(!epoch)return false;
 }else memcpy(file.b,root.b,32);
 if(&root!=&live)memcpy(live.b,root.b,32);
 memcpy(content.b,file.b,32);
 generation=epoch;
 valid=true;
 return true;
}
const uint8_t* key(){return valid?content.b:nullptr;}
bool historyKey67(uint8_t* out){
 if(!out)return false;
 static constexpr char domain[]="PocketOS/history/67";
 const auto scope=hosts915::scope();
 uint8_t context[sizeof(domain)-1+sizeof(scope)];
 memcpy(context,domain,sizeof(domain)-1);
 if(scope)memcpy(context+sizeof(domain)-1,&scope,sizeof(scope));
 Key tmp;
 auto hash=mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
 if(!valid||(!scope&&hosts915::active())||!hash||
    mbedtls_md_hmac(hash,live.b,32,context,scope?sizeof context:sizeof(domain)-1,tmp.b)){
  wipe(out,32);return false;
 }
 memcpy(out,tmp.b,32);return true;
}
bool protectedBoot(){return sealed;}
bool usable(){return valid;}
bool afterIdentityReset(){return valid&&generation!=0;}
bool nextPeer(uint32_t after,uint32_t& id){
 id=0;
 const unsigned slot=hosts915::active();
 if(!valid||slot>3||(slot&&!hosts915::scope()))return false;

 uint32_t best=0;
 bool masterSeen=false;
 auto it=nvs_entry_find("settings","lock50",NVS_TYPE_ANY);
 while(it){
  nvs_entry_info_t entry{};
  nvs_entry_info(it,&entry);
  it=nvs_entry_next(it);
  const char* k=entry.key;
  if(!strncmp(k,"master",sizeof "master"))masterSeen=true;
  if(k[0]!=pinPrefixes[slot]||strnlen(k,sizeof entry.key)!=9)continue;
  uint32_t candidate=0;
  for(unsigned j=1;j<=8;j++){
   char c=k[j];
   if(c>='0'&&c<='9')candidate=(candidate<<4)|(c-'0');
   else if(c>='a'&&c<='f')candidate=(candidate<<4)|(c-'a'+10);
   else {candidate=0;break;}
  }
  if(candidate>after&&(!best||candidate<best))best=candidate;
 }

 if(!masterSeen)return false;
 if(best){
  char name[10];snprintf(name,sizeof name,"p%08x",unsigned(best));
  Key pin;
  if(!secret50::get(name,pin.b,sizeof pin.b))return false;
 }
 id=best;
 return true;
}
void prepareBoot(){
 if(!valid&&!pending&&!seedReady)seedBoot();
}
bool begin(bool setup){
 valid=sealed=pending=false;generation=0;
#ifndef ARDUINO

 prepareBoot();
#endif
 if(!seedReady)return false;
 seedReady=false;
 Key fresh;
 memcpy(fresh.b,live.b,sizeof fresh.b);
 wipe(live.b,sizeof live.b);wipe(content.b,sizeof content.b);
#ifdef POCKET_VAULT_KDF
 backend=Backend::Unknown;
#endif
 if(!store.begin("lock50",false,"settings"))return false;
 if(!store.isKey("master")){
  if(store.isKey("netid")||store.isKey("content")||hasCustom(store))return false;
  memcpy(live.b,fresh.b,sizeof live.b);

  if(setup){pending=true;return true;}
  return persist("")&&activate(live);
 }
 Envelope e{};
 if(store.getBytes("master",&e,sizeof e)!=sizeof e||e.version!=1)return false;
 if(e.rounds&&e.rounds!=Rounds)return false;
 sealed=!!e.rounds;
 if(!sealed&&openUnprotected(e,live))activate(live);
 wipe(&e,sizeof e);return sealed||valid;
}
static Check fullCheck(const Envelope& e,const char* pass){
 Key derived,tested;
 if(!derive(pass,e,derived)){
#ifdef POCKET_VAULT_KDF
  backend=Backend::Unknown;
#endif
  return Check::Unavailable;
 }
 Gcm cipher;
 if(!cipher.init(derived.b))return Check::Unavailable;
 const int rc=mbedtls_gcm_auth_decrypt(&cipher.ctx,32,e.iv,sizeof e.iv,
                  (const u8*)label,sizeof(label)-1,e.tag,sizeof e.tag,e.body,tested.b);
 if(rc==MBEDTLS_ERR_GCM_AUTH_FAILED)return Check::Rejected;
 if(rc!=0)return Check::Unavailable;
 if(valid?mbedtls_ct_memcmp(tested.b,live.b,32)!=0:!activate(tested))
  return Check::Unavailable;
 if(session)session->arm(e,pass);
 return Check::Accepted;
}
Check checkAccess(const char* pass,bool standby){
 if(!sealed||!validPass(pass))return Check::Rejected;
 Envelope e{};
 if(store.getBytesLength("master")!=sizeof e||store.getBytes("master",&e,sizeof e)!=sizeof e||
    e.version!=1||e.rounds!=Rounds){
  if(session)session->retire();
  wipe(&e,sizeof e);return Check::Unavailable;
 }
 int quick=standby&&valid&&session?session->attempt(e,pass):0;
 const Check result=quick>0?Check::Accepted:quick<0?Check::Rejected:fullCheck(e,pass);
 wipe(&e,sizeof e);return result;
}
bool verify(const char* pass){return checkAccess(pass,false)==Check::Accepted;}
bool resume(const char* pass){return checkAccess(pass,true)==Check::Accepted;}
bool passwordRandom(uint8_t* dst,size_t n){return passwordGenerator.fill(dst,n);}
bool passwordLockRequired(){

#ifdef ARDUINO
 nvs_handle_t ns;
 if(nvs_open_from_partition("settings","lock50",NVS_READONLY,&ns)!=ESP_OK)return true;
 size_t n=0;
 auto rc=nvs_get_blob(ns,passwordBook,nullptr,&n);
 nvs_close(ns);
 return rc!=ESP_ERR_NVS_NOT_FOUND;
#else
 return store.isKey(passwordBook);
#endif
}
bool set(const char* pass){
 if((!valid&&!pending)||!pass||(!*pass&&sealed&&passwordLockRequired()))return false;
 if(session)session->retire();
 if(!persist(pass))return false;
 pending=false;return valid||activate(live);
}
}
namespace secret50 {
bool present(const char* name){
 ScopedName record(name);
 return !valid||!record.key||store.isKey(record.key);
}
bool get(const char* name,void* dst,size_t n){
 ScopedName record(name);
 if(!valid||!record.key||!dst||!n||n>512||store.getBytesLength(record.key)!=n+28)return false;
 u8 packet[540];
 return store.getBytes(record.key,packet,n+28)==n+28&&Gcm().open(live.b,packet,packet+28,n,packet+12,dst,record.aad);
}
bool put(const char* name,const void* data,size_t n){
 ScopedName record(name);
 if(!valid||!record.key||!data||!n||n>512||!strcmp(record.key,"master"))return false;
 u8 packet[540];
 return Gcm().seal(live.b,packet,data,n,packet+28,packet+12,record.aad)&&store.putBytes(record.key,packet,n+28)==n+28;
}
bool erase(const char* name){
 ScopedName record(name);
 return valid&&record.key&&strcmp(record.key,"master")&&(!store.isKey(record.key)||store.remove(record.key));
}
}
namespace hosts915 {
bool purge(unsigned slot){
 if(!vault50::usable()||!slot||slot>3||slot==active()||scope(slot))return false;

 for(;;){
  bool masterSeen=false;
  char keys[16][10];unsigned count=0;
  auto it=nvs_entry_find("settings","lock50",NVS_TYPE_ANY);
  while(it){
   nvs_entry_info_t entry{};
   nvs_entry_info(it,&entry);it=nvs_entry_next(it);
   auto k=entry.key;
   if(!strcmp(k,"master"))masterSeen=true;
   if(count<16&&(!strcmp(k,identities[slot])||isPin(k,pinPrefixes[slot]))){
    unsigned j=0;
    while(j<count&&strcmp(k,keys[j]))++j;
    if(j==count)strcpy(keys[count++],k);
   }
  }
  if(!masterSeen||slot==active()||scope(slot))return false;
  if(!count)return true;
  for(unsigned i=0;i<count;i++)if(!store.remove(keys[i]))return false;
 }
}
}
namespace identityreset {
namespace {

static bool grouped(Preferences& prefs,uint8_t* stamp,bool authenticate){

 if(authenticate&&!hosts915::begin())return false;
 struct Bundle {Envelope master;uint32_t len,mask;u8 registry[540],id[4][96];};
 Bundle records{};
 records.len=prefs.getBytesLength("hosts915");
 bool ok=records.len>28&&records.len<=sizeof records.registry&&
   prefs.getBytes("hosts915",records.registry,records.len)==records.len&&
   prefs.getBytes("master",&records.master,sizeof records.master)==sizeof records.master&&
   records.master.version==1&&(records.master.rounds==0||records.master.rounds==Rounds);
 if(ok&&authenticate){
  u8 plain[512];auto p=records.registry;
  ok=Gcm().open(live.b,p,p+28,records.len-28,p+12,plain,"hosts915");
  wipe(plain,sizeof plain);
 }
 for(unsigned i=0;ok&&i<4;i++){
  if(!prefs.isKey(identities[i]))continue;
  records.mask|=1u<<i;
  auto p=records.id[i];
  ok=prefs.getBytes(identities[i],p,96)==96;
  if(ok&&authenticate){
   uint32_t scope=hosts915::scope(i);

   if(i&&!scope)continue;
   ScopedName id(i,scope);
   u8 plain[68]{};
   ok=Gcm().open(live.b,p,p+28,sizeof plain,p+12,plain,id.aad);
   wipe(plain,sizeof plain);
  }
 }
 Key hash;
 ok=ok&&!mbedtls_md(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256),
                    (const u8*)&records,sizeof records,hash.b);
 if(ok)memcpy(stamp,hash.b,16);
 wipe(&records,sizeof records);return ok;
}

bool fingerprint(Preferences& prefs,uint8_t* stamp,bool authenticate){
 if(hasCustom(prefs))return grouped(prefs,stamp,authenticate);
 struct Records {Envelope master;u8 packet[68+28];};
 Records r{};
 bool ok=prefs.getBytes("master",&r.master,sizeof r.master)==sizeof r.master&&
    r.master.version==1&&(r.master.rounds==0||r.master.rounds==48000)&&
    prefs.getBytes("netid",r.packet,sizeof r.packet)==sizeof r.packet;
 if(ok&&authenticate){
  u8 plain[68]{};
  ok=Gcm().open(live.b,r.packet,r.packet+28,sizeof plain,r.packet+12,plain,"netid");
  wipe(plain,sizeof plain);
 }
 Key hash;
 ok=ok&&!mbedtls_md(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256),
                    (const u8*)&r,sizeof r,hash.b);
 if(ok)memcpy(stamp,hash.b,16);
 wipe(&r,sizeof r);return ok;
}
}
bool prepare(Hold& out){
 out={};
 if(!valid)return false;
 if(!store.isKey("netid")&&!hasCustom(store))return true;
 if(!fingerprint(store,out.stamp,true))return false;

 Key salt,next,test;
 esp_fill_random(salt.b,32);
 if(mbedtls_md_hmac(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256),live.b,32,salt.b,32,next.b))return false;
 auto box=out.content;
 if(!Gcm().seal(live.b,box,next.b,32,box+28,box+12,"content")||
    !Gcm().open(live.b,box,box+28,32,box+12,test.b,"content")||memcmp(test.b,next.b,32))return false;
 uint32_t epoch=0;memcpy(&epoch,box,sizeof epoch);
 if(!epoch||epoch==generation)return false;
 out.keep=1;return true;
}
bool matches(const Hold& planned){
 Preferences p;u8 stamp[16];
 return planned.keep==1&&p.begin("lock50",true,"settings")&&
    fingerprint(p,stamp,false)&&!memcmp(stamp,planned.stamp,sizeof stamp);
}
bool rotate(const Hold& planned){

 Preferences p;u8 stamp[16],check[60];
 return planned.keep==1&&p.begin("lock50",false,"settings")&&
    fingerprint(p,stamp,false)&&!memcmp(stamp,planned.stamp,sizeof stamp)&&
    p.putBytes("content",planned.content,sizeof planned.content)==sizeof planned.content&&
    p.getBytes("content",check,sizeof check)==sizeof check&&!memcmp(check,planned.content,sizeof check);
}
}
namespace vault50 {

struct H {uint32_t type,seq,len;u8 iv[12];};
struct Path {char value[110];};
static bool path(Path &p,const char* name,bool sd,unsigned slot,bool create=false){
 if(!valid||!name||!*name||strlen(name)>40||(sd?!storage::mounted():!pocketfiles::ready()))return false;
 for(auto q=name;*q;++q)if(!isalnum((unsigned char)*q)&&!strchr("-_.",*q))return false;
 snprintf(p.value,sizeof(p.value),"%s/Pocket",sd?"/sd":"/flash");
 if(create)mkdir(p.value,0700);
 strcat(p.value,"/Private");if(create)mkdir(p.value,0700);
 auto at=strlen(p.value);
 if(generation)snprintf(p.value+at,sizeof(p.value)-at,"/%08x-%s.%d",unsigned(generation),name,slot);
 else snprintf(p.value+at,sizeof(p.value)-at,"/%s.%d",name,slot);
 return true;
}

static bool onCard(const char* name){
 Path p;struct stat s;
 return path(p,name,false,2)&&!stat(p.value,&s);
}
static bool markCard(const char* name){
 if(!pocketfiles::ready()||onCard(name))return true;
 Path p;if(!path(p,name,false,2,true))return false;
 FILE* f=fopen(p.value,"wb");return f&&fclose(f)==0;
}
struct Source {uint32_t seq=0;bool sd=false;unsigned slot=0;};
static Source newest(const char* name){
 Source best;
 best.sd=onCard(name);
 for(int i=best.sd?2:0;i<4;++i){
  Path p;if(!path(p,name,i>=2,i%2))continue;
  FILE* f=fopen(p.value,"rb");if(!f)continue;
  H h{};
  if(fread(&h,1,sizeof h,f)==sizeof h&&h.type==0x35434f50&&h.len<=65536&&h.seq>best.seq&&
    !fseek(f,0,SEEK_END)&&ftell(f)==long(sizeof h+h.len+16))best={h.seq,i>=2,unsigned(i%2)};
  fclose(f);
 }
 return best;
}
bool exists(const char* name){
 if(onCard(name))return true;
 Path p;struct stat s;
 for(int i=0;i<4;++i)if(path(p,name,i>=2,i%2)&&!stat(p.value,&s))return true;
 return false;
}
static bool transfer(const char* name,void* out,const void* in,size_t n){
 if(!valid||!n||n>65536)return false;
 Source src=newest(name);
 bool write=in!=nullptr;
 if(!write&&!src.seq)return false;
 bool sd=write?(src.sd||!pocketfiles::ready()||!pocketfiles::room(n+48)):src.sd;
 Path p;if(!path(p,name,sd,src.slot^unsigned(write),write))return false;
 FILE* f=fopen(p.value,write?"wb":"rb");if(!f)return false;
 H h{};bool ok=true;
 if(write){
  h.type=0x35434f50;h.seq=src.seq+1;h.len=n;esp_fill_random(h.iv,sizeof h.iv);
  ok=fwrite(&h,1,sizeof h,f)==sizeof h;
 }else ok=fread(&h,1,sizeof h,f)==sizeof h&&h.len==n&&h.seq==src.seq;
 u8 aad[sizeof(H)+40];memcpy(aad,&h,sizeof h);memcpy(aad+sizeof h,name,strlen(name));
 Gcm g;
 ok=ok&&g.init(content.b)&&!mbedtls_gcm_starts(&g.ctx,write?MBEDTLS_GCM_ENCRYPT:MBEDTLS_GCM_DECRYPT,h.iv,12,aad,sizeof h+strlen(name));
 u8 buf[512],tag[16];
 for(size_t at=0;ok&&at<n;at+=sizeof buf){
  const auto k=std::min(n-at,sizeof buf);
  if(write)ok=!mbedtls_gcm_update(&g.ctx,k,(const u8*)in+at,buf)&&fwrite(buf,1,k,f)==k;
  else ok=fread(buf,1,k,f)==k&&!mbedtls_gcm_update(&g.ctx,k,buf,(u8*)out+at);
 }
 ok=ok&&!mbedtls_gcm_finish(&g.ctx,tag,16);
 if(write)ok=ok&&fwrite(tag,1,16,f)==16&&fflush(f)==0&&fsync(fileno(f))==0;
 else if(ok){
  ok=fread(buf,1,16,f)==16;unsigned mismatch=0;
  for(int i=0;i<16;++i)mismatch|=tag[i]^buf[i];ok&=!mismatch;
 }
 ok=fclose(f)==0&&ok;
 if(write&&ok&&sd)ok=markCard(name);
 if(!ok){if(write)remove(p.value);else wipe(out,n);}
 if(write&&ok&&!sd)pocketfiles::refresh();
 return ok;
}
bool readFile(const char* name,void* dst,size_t n){return dst&&transfer(name,dst,nullptr,n);}
bool writeFile(const char* name,const void* data,size_t n){return data&&transfer(name,nullptr,data,n);}
}
