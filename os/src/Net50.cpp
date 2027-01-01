#include "Net50.h"
#include "Hosts915.h"
#include "KeyHost.h"
#include "NetTls50.h"
#include "PocketLoad.h"
#include "Vault50.h"
#include "Voice50.h"
#include "Native.h"
#include <Arduino.h>
#include <atomic>
#include <new>
#include <algorithm>
#include <cstring>
#include <lwip/sockets.h>
#include <lwip/netdb.h>
#include "NetHttp50.h"
#include <esp_random.h>
#include <esp_heap_caps.h>
#include <mbedtls/base64.h>
#include <mbedtls/sha1.h>
#include <mbedtls/sha256.h>
#include <mbedtls/ecdsa.h>
#include <mbedtls/ecdh.h>
#include <mbedtls/md.h>
#include <mbedtls/gcm.h>
#include <mbedtls/hmac_drbg.h>
#include <mbedtls/platform_util.h>
namespace net50 {
namespace {
using B=uint8_t;
using U=uint32_t;

constexpr size_t Cap=1460, MediaBlock=1296;

constexpr size_t LoginRx=528, LoginTx=384;
static_assert(LoginTx>=164+20+InviteMax+72,"signed enrollment fits");
static_assert(LoginTx+LoginRx<=912,"preserve the login buffer budget");
static_assert(LoginRx>=482,"HTTP header line fits");

const char* serviceHost(){return hosts915::domain();}
bool official(){
 auto host=serviceHost();
 return host&&!hosts915::custom()&&!strcmp(host,POCKET_SERVER_HOST);
}

enum class Handoff:uint8_t { Ready, Stopping, Stopped };
Handoff handoff=Handoff::Ready;

enum {Key=32,Upload,Audio,Ack,Sync,Ready,Push,Drain,Pulse,Prekey,Hello,Hint};
struct __attribute__((packed)) Wire {B kind,op; U peer,id,local,stamp,aux; B size;};
static_assert(sizeof(Wire)==23,"Wire layout");
static_assert(Cap>=sizeof(Wire)+20+69+28+MediaBlock,"media frame");
struct Identity {U uid;B sign[32],box[32];};
struct Receipt { Event value; U ack; };
template<class T,unsigned N> class Spsc {
 std::atomic<unsigned> take{0},give{0};
 T* queue[N]={};
 public:
 bool any(){return take.load()!=give.load();}

 unsigned count()const{return give.load()-take.load();}
 bool room(){return count()<N;}

 template<class Select> bool expedite(Select choose){
  const unsigned start=take.load(),size=give.load()-start;
  for(unsigned i=0;i<size;++i){
   T* ptr=queue[(start+i)%N];
   if(!choose(*ptr))continue;
   while(i){queue[(start+i)%N]=queue[(start+i-1)%N];--i;}
   queue[start%N]=ptr;
   discard();return true;
  }
  return false;
 }
 bool add(const T& t){
  if(!room())return false;
  auto p=new(std::nothrow) T(t);if(!p)return false;
  unsigned n=give.load();queue[n%N]=p;give.store(n+1);return true;
 }
 bool peek(T& dst){
  if(!any())return false;
  dst=*queue[take.load()%N];return true;
 }
 void discard(){
  if(!any())return;
  unsigned n=take.load();T* p=queue[n%N];
  mbedtls_platform_zeroize(p,sizeof(T));delete p;take.store(n+1);
 }
 bool pop(T& dst){
  if(!any())return false;
  auto n=take.load();T* p=queue[n%N];dst=*p;
  mbedtls_platform_zeroize(p,sizeof(T));delete p;take.store(n+1);return true;
 }
};

struct TypingSlot {
 std::atomic_flag busy=ATOMIC_FLAG_INIT;
 std::atomic<U> peer{0};
 U at=0;bool value=false;
 void set(U who,bool active){
  if(busy.test_and_set())return;
  at=millis();value=active;peer=who;
  busy.clear();
 }
 bool take(U& who,U& active,U ttl){
  if(!peer.load()||busy.test_and_set())return false;
  who=peer.exchange(0);active=value;
  const bool live=who&&millis()-at<ttl;
  busy.clear();return live;
 }
};
#if POCKET_ANONYMOUS_COUNT

struct Count {
 std::atomic<bool> enabled{false};
 bool post=false;
 B attempts=0;
 U last=0,delay=0;
 static constexpr U hour=3600000;
 bool due(U now)const{return now-last>=delay&&enabled.load();}
 void sent(U now){
  last=now;
  if(attempts<3)++attempts;
  delay=attempts<3?300000:hour;
 }
 void accepted(U now){attempts=0;last=now;delay=hour;}
};
#endif
struct Link {
#if POCKET_ANONYMOUS_COUNT
 Count count;
#endif
 Spsc<Command,4> cmds;
 Spsc<Receipt,8> events;

 TypingSlot hintTo,hintFrom;
 std::atomic<Phase> step{Phase::Idle};
 std::atomic<U> uid{0},ack{0};
 std::atomic<bool> run{false},up{false},cancel{false},window{false},done{false},renew{false},blocks{false};

 bool compact=false,preferSmall=false,parked=false;
 uint8_t retries=0;
 std::atomic<bool> reclaim{false};
 std::atomic<U> transferID{0},percent{0};
 U waitAt=0,retry=0,requestedReceipt=0,priorCall=0;
};
Link* link50=nullptr;
void clear(void* p,size_t n){mbedtls_platform_zeroize(p,n);}
bool countOnly(){
#if POCKET_ANONYMOUS_COUNT
 return link50->count.post;
#else
 return false;
#endif
}
#if POCKET_ANONYMOUS_COUNT
struct CountPacket {

 static constexpr size_t length=17;
 B packet[8+length];
 B* body(){return packet+8;}
 ~CountPacket(){clear(packet,sizeof packet);}
 bool prepare(){
  if(!official())return false;
  constexpr char name[]="install92";
  body()[0]=1;
  B* id=body()+1;
  if(secret50::get(name,id,16))return true;

  if(secret50::present(name))return false;
  esp_fill_random(id,16);
  return secret50::put(name,id,16);
 }
};
#endif
int rng(void*,B* dst,size_t n){esp_fill_random(dst,n);return 0;}
bool digest(const B* src,size_t n,B* dst){return !mbedtls_sha256_ret(src,n,dst,0);}
struct Pair {
 mbedtls_ecp_keypair k;
 Pair(){mbedtls_ecp_keypair_init(&k);}
 ~Pair(){mbedtls_ecp_keypair_free(&k);}
 bool load(const B* priv){
  return !mbedtls_ecp_group_load(&k.grp,MBEDTLS_ECP_DP_SECP256R1)&&
    !mbedtls_mpi_read_binary(&k.d,priv,32)&&!mbedtls_ecp_check_privkey(&k.grp,&k.d);
 }
 __attribute__((noinline)) bool create(B* dst){

  auto boot=vault50::key();if(!boot)return false;
  mbedtls_hmac_drbg_context d;mbedtls_hmac_drbg_init(&d);
  bool ok=!mbedtls_hmac_drbg_seed(&d,mbedtls_md_info_from_type(MBEDTLS_MD_SHA256),
    rng,nullptr,boot,32)&&!mbedtls_ecp_group_load(&k.grp,MBEDTLS_ECP_DP_SECP256R1)&&

    !mbedtls_ecp_gen_privkey(&k.grp,&k.d,mbedtls_hmac_drbg_random,&d)&&
    !mbedtls_mpi_write_binary(&k.d,dst,32);
  mbedtls_hmac_drbg_free(&d);return ok;
 }
 bool pub(B* out){
  size_t n=0;
  return !mbedtls_ecp_mul(&k.grp,&k.Q,&k.d,&k.grp.G,rng,nullptr)&&
   !mbedtls_ecp_point_write_binary(&k.grp,&k.Q,MBEDTLS_ECP_PF_UNCOMPRESSED,&n,out,65)&&n==65;
 }
 bool agree(const B* point,B* out){
  mbedtls_mpi z;mbedtls_mpi_init(&z);
  bool ok=!mbedtls_ecp_point_read_binary(&k.grp,&k.Q,point,65)&&
    !mbedtls_ecp_check_pubkey(&k.grp,&k.Q)&&
    !mbedtls_ecdh_compute_shared(&k.grp,&z,&k.Q,&k.d,rng,nullptr)&&
    !mbedtls_mpi_write_binary(&z,out,32);
  mbedtls_mpi_free(&z);return ok;
 }
};
bool pubhash(const B* pub,char* stringOut){
 B hash[32];
 if(!digest(pub,130,hash))return false;
 for(unsigned i=0;i<32;++i)snprintf(stringOut+i*2,3,"%02x",hash[i]);return true;
}
bool pin(U peer,const B* pub,bool knownOnly=false){
 char name[12];snprintf(name,sizeof name,"p%08x",unsigned(peer));
 B prior[32],h[32];if(!digest(pub,130,h))return false;
 if(secret50::get(name,prior,32))return !memcmp(prior,h,32);
 return !knownOnly&&!secret50::present(name)&&secret50::put(name,h,32);
}
struct Secret {
 B key[32]{};U peer=0;
 ~Secret(){clear(key,32);}
 bool set(U who,const B* pub,const Identity& me,bool knownOnly=false){
  if(!who||who==me.uid||!pin(who,pub,knownOnly))return false;
  if(peer==who)return true;

  B shared[32]={},prk[32]={};
  const B salt[]="PocketOS peers";
  B info[9];U a=std::min(who,me.uid),b=std::max(who,me.uid);
  memcpy(info,&a,4);memcpy(info+4,&b,4);info[8]=1;
  Pair pair;auto md=mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
  peer=0;
  bool ok=pair.load(me.box)&&pair.agree(pub+65,shared)&&
    !mbedtls_md_hmac(md,salt,sizeof salt-1,shared,32,prk)&&
    !mbedtls_md_hmac(md,prk,32,info,sizeof info,key);
  clear(shared,32);clear(prk,32);if(ok)peer=who;return ok;
 }

 bool box(bool seal,B type,U sender,U receiver,U local,U index,B* encoded,B* plain,size_t n){
  if(!peer||(sender!=peer&&receiver!=peer))return false;
  const U aad[]={type,sender,receiver,local,index};
  mbedtls_gcm_context ctx;mbedtls_gcm_init(&ctx);
  int err=mbedtls_gcm_setkey(&ctx,MBEDTLS_CIPHER_ID_AES,key,256);
  if(!err&&seal){
   esp_fill_random(encoded,12);
   err=mbedtls_gcm_crypt_and_tag(&ctx,MBEDTLS_GCM_ENCRYPT,n,encoded,12,(const B*)aad,sizeof aad,
      plain,encoded+28,16,encoded+12);
  }else if(!err){
   err=mbedtls_gcm_auth_decrypt(&ctx,n,encoded,12,(const B*)aad,sizeof aad,encoded+12,16,encoded+28,plain);
  }
  mbedtls_gcm_free(&ctx);return !err;
 }
};
#include "Session67.inc"
bool permitted(const char* s,size_t n){
 if(n>20)return false;
 for(size_t j=0;j<n;++j){unsigned char c=s[j];if(!(isalnum(c)||c=='_'))return false;}
 return true;
}
bool textOK(const B* p,size_t n){
 for(size_t i=0;i<n;){
  unsigned b=p[i++];if(b<0x80){if((b<32&&b!=9&&b!=10&&b!=13)||b==127)return false;continue;}
  if(b<0xc2||b>0xf4)return false;
  unsigned count=b<0xe0?1:b<0xf0?2:3;
  if(i+count>n||(b==0xe0&&p[i]<0xa0)||(b==0xed&&p[i]>=0xa0)||(b==0xf0&&p[i]<0x90)||(b==0xf4&&p[i]>=0x90))return false;
  while(count--)if((p[i++]&0xc0)!=0x80)return false;
 }
 return true;
}
bool waiting(U end){return int32_t(end-millis())>0&&!ntls50cancelled();}
bool writeAll(const B* src,int n,U timeout=2500){
 return n>=0&&http::writeAll(src,size_t(n),millis()+timeout,waiting,ntls50send);
}
bool readN(B* dst,int n,U end){
 while(n&&waiting(end)){
  int k=ntls50recv(dst,n);if(k<0)return false;
  if(!k){vTaskDelay(1);continue;}dst+=k;n-=k;
 }
 return n==0;
}
struct Stream {
 const char* problem="Connection interrupted";
 bool blocks=false;
#if POCKET_ANONYMOUS_COUNT
 bool counts=false,countPending=false;
#endif
 int fd=-1;
 ~Stream(){stop();}
 void stop(){if(fd>=0){ntls50close();close(fd);fd=-1;}}
 bool start(){
  stop();
  addrinfo hint{},*a=nullptr;hint.ai_family=AF_INET;hint.ai_socktype=SOCK_STREAM;
  const char* host=serviceHost();
  problem=official()?"Could not find MG Labs":"Server not found";
  if(!host||!*host||getaddrinfo(host,"443",&hint,&a)||!a)return false;
  if(ntls50cancelled()){freeaddrinfo(a);return false;}
  problem=official()?"Could not reach MG Labs":"Server unreachable";
  bool ok=http::connectTcp(fd,a->ai_addr,a->ai_addrlen,millis()+3200,waiting,true,50000);
  freeaddrinfo(a);
  if(!ok||ntls50cancelled())return false;
  if(link50->step==Phase::Connecting)link50->step=Phase::Securing;
  if(!ntls50openService(fd,host,6500)){problem=ntls50problem();return false;}
  problem="Connection interrupted";
  return !ntls50cancelled();
 }

 int header(char* b,int* length,U* after,const char* accept=nullptr){
  U end=millis()+4500;int status=0;bool checked=false;
  if(length)*length=-1;
  unsigned total=0;
  while(total<4096){
   int n=http::line(b,481,total,4095,[end](){
    B ch;return readN(&ch,1,end)?int(ch):-1;
   },true);
   if(n<0)return -1;
   if(!n)break;
   if(!status){
    if(n<12||memcmp(b,"HTTP/1.",7)||(b[7]!='0'&&b[7]!='1')||b[8]!=' '||
       b[9]<'1'||b[9]>'5'||b[10]<'0'||b[10]>'9'||b[11]<'0'||b[11]>'9'||
       (n>12&&b[12]!=' '))return -1;
    status=(b[9]-'0')*100+(b[10]-'0')*10+b[11]-'0';
   }
   else if(length&&!strncasecmp(b,"Content-Length:",15))*length=atoi(b+15);
   else if(after&&!strncasecmp(b,"Retry-After:",12))*after=strtoul(b+12,nullptr,10);
   else if(accept&&!strncasecmp(b,"Sec-WebSocket-Accept: ",22)&&!strcmp(b+22,accept))checked=true;
   else if(accept&&!strcasecmp(b,"X-Pocket-Blocks: 1"))blocks=true;
#if POCKET_ANONYMOUS_COUNT
   else if(accept&&!strcasecmp(b,"X-Pocket-Count: 1"))counts=official();
#endif
  }
  if(total>=4096||(accept&&!checked))return -1;
  return status;
 }
 int post(const char* path,const B* body,unsigned n,B* response,U& after,int* status=nullptr){
  if(!start())return -1;
  if(link50->step==Phase::Securing)link50->step=Phase::Checking;

  char* h=(char*)response;
  int len=snprintf(h,482,"POST /cardputer/%s HTTP/1.1\r\nHost: %s\r\nContent-Type: application/octet-stream\r\nContent-Length: %u\r\nConnection: close\r\n\r\n",path,serviceHost(),n);
  if(len<0||len>=482)return -1;

  bool combine=n<=LoginRx-size_t(len);
  if(combine&&n)memcpy(response+len,body,n);
  bool sent=combine?writeAll(response,len+n):writeAll(response,len)&&writeAll(body,n);
  if(combine&&n)clear(response+len,n);
  if(!sent)return -1;
  int count=0;int code=header(h,&count,&after);
  if(code<0||count<0||count>int(LoginRx)||!readN(response,count,millis()+3500))return -1;
  stop();
  if(status)*status=code;
  return (code==200||(count>=int(sizeof(Wire))&&response[0]==Error))?count:-1;
 }
 __attribute__((noinline)) bool upgrade(const char* token,B* scratch){
  if(!start())return false;
  B nonce[16],key[80],sum[20],check[32];size_t n=0;
  esp_fill_random(nonce,16);
  if(mbedtls_base64_encode(key,32,&n,nonce,16))return false;
  char* h=(char*)scratch;
  int len=snprintf(h,482,"GET /cardputer/live HTTP/1.1\r\nHost: %s\r\nConnection: Upgrade\r\nUpgrade: websocket\r\nSec-WebSocket-Version: 13\r\nSec-WebSocket-Key: %s\r\nAuthorization: Bearer %s\r\n\r\n",serviceHost(),key,token);
  if(len<0||len>=482)return false;
  strcat((char*)key,"258EAFA5-E914-47DA-95CA-C5AB0DC85B11");
  if(mbedtls_sha1_ret(key,strlen((char*)key),sum)||
     mbedtls_base64_encode(check,sizeof check,&n,sum,sizeof sum)||
     !writeAll((B*)h,len))return false;
  return header(h,nullptr,nullptr,(char*)check)==101;
 }
 bool frame(B* data,size_t n,B kind=2){
  if(n>Cap)return false;

  B* head=data-(n<126?6:8);
  head[0]=0x80|kind;head[1]=0x80|(n<126?n:126);
  if(n>=126){head[2]=n>>8;head[3]=n;}
  B* mask=data-4;esp_fill_random(mask,4);
  for(size_t i=0;i<n;i++)data[i]^=mask[i&3];
  return writeAll(head,data+n-head);
 }
 int receive(B* dst){
  int got=ntls50recv(dst,1);if(got<=0)return got;
  B flags=dst[0];int used=0;U end=millis()+2500;
  for(;;){
   B size;if(!readN(&size,1,end)||(size&128)||(flags&112))return -1;
   unsigned n=size;if(n==127)return -1;
   if(n==126){B extra[2];if(!readN(extra,2,end))return -1;n=extra[0]*256+extra[1];}
   unsigned type=flags&15;
   if(type==9||type==10){
    B tmp[134];if(n>125||!(flags&128)||!readN(tmp+8,n,end))return -1;
    if(type==9&&!frame(tmp+8,n,10))return -1;
    if(!used)return 0;
   }else{
    if(type!=(used?0:2)||n>Cap-used||!readN(dst+used,n,end))return -1;
    used+=n;if(flags&128)return used;
   }
   if(!readN(&flags,1,end))return -1;
  }
 }
};
char ticket[65]{};
U expires=0;
bool pushEvent(const Event& event,U ack=0){
 U end=millis()+3000;
 while(!link50->events.room()&&waiting(end))vTaskDelay(1);
 return link50->events.add(Receipt{event,ack});
}
bool fail(const Command& command,const char* message,U retry=0,U ack=0){
 Event e{};e.kind=Error;e.op=command.op;e.peer=command.peer;e.id=command.id;e.local=command.local;e.retry=retry;
 strlcpy(e.text,message,sizeof e.text);return pushEvent(e,ack);
}
struct SessionKeys {
 Secret friendKey,callKey,messageKey;
 Inbox67 box;
 Call67 media;
 U epoch=0,helloStart=0;
 B senderWrap[125]{},ackWrap[60]{};
 bool archiveAck=false;
};
static_assert(sizeof(SessionKeys)<=620,"fit within reclaimed frame budget");
#include "Compose69.inc"
struct Client {
 Stream io;
 Identity me{};

 SessionKeys* keys=nullptr;
 Compose69 compose;
 U joinedLookup=0;
 Command job{};

 B *rx=nullptr,*storage=nullptr;
 bool streaming=false;
 bool buffers(bool live){
  streaming=live;
  if(!rx)rx=new(std::nothrow) B[live?Cap:LoginRx];
  if(!storage)storage=new(std::nothrow) B[live?Cap+8:LoginTx];
  if(live&&!keys)keys=new(std::nothrow) SessionKeys;
  return rx&&storage&&(!live||keys);
 }
 void releaseBuffers(){
  compose.discard();joinedLookup=0;
  delete keys;keys=nullptr;
  if(rx){clear(rx,streaming?Cap:LoginRx);delete[] rx;rx=nullptr;}
  if(storage){clear(storage,streaming?Cap+8:LoginTx);delete[] storage;storage=nullptr;}
 }
 bool replan(){
  if(link50->cancel)return false;
  link50->reclaim=true;link50->step=Phase::Reclaiming;return false;
 }
 PocketScheduler::LinkFlow flow;
 unsigned next=0,ahead=0,off=0,uploadLen=0;
 voice50::DownloadWriter downloadFile;
 U downloadSource=0;
 B downloadType=0;
 bool downloadOwn=false;
 U call=0,since=0,lastPulse=0,lastRx=0,inflight=0;
 bool waitingKey=false,transfer=false,ready=false,drainPending=false;

 struct Archive {
  U peer,token,before,first,last,started;
  unsigned rows;
  bool bad;
 } archive{};
 __attribute__((noinline)) bool archiveError(const char* reason){
  Event e{};e.kind=Error;e.op=History;e.peer=archive.peer;e.local=archive.token;
  e.id=archive.before;strlcpy(e.text,reason,sizeof e.text);
  archive={};return pushEvent(e);
 }
 B* tx(){return storage+8;}
 bool outgoing(B k,Op op=Register,U p=0,U id=0,U local=0,U aux=0,const char* name="",unsigned payload=0){
  size_t n=strlen(name);
  if(n>20||n+payload+sizeof(Wire)>Cap)return false;
  Wire wire{k,B(op),p,id,local,0,aux,B(n)};
  memcpy(tx(),&wire,sizeof wire);memcpy(tx()+sizeof wire,name,n);
  return io.frame(tx(),sizeof wire+n+payload);
 }
 B* body(){return tx()+sizeof(Wire);}
 __attribute__((noinline)) bool sign(bool reg,const char* name,const char* invite,int& size,char* fp){
  size_t n=strlen(name),v=strlen(invite);
  if(!permitted(name,n)||v>InviteMax)return false;
  B* start=storage;

  { Pair agreement;
    if(!agreement.load(me.box)||!agreement.pub(start+65))return false;
  }
  ntls50yield();
  Pair signing;
  if(link50->cancel||!signing.load(me.sign)||!signing.pub(start)||!pubhash(start,fp))return false;
  ntls50yield();
  if(link50->cancel)return false;
  memcpy(start+130,rx,32);start[162]=n;memcpy(start+163,name,n);
  start[163+n]=v;memcpy(start+164+n,invite,v);
  const char* host=serviceHost();
  const char* purpose=reg?"/cardputer/register":"/cardputer/session";
  B hash[32];size_t used=0;
  size=164+n+v;
  mbedtls_sha256_context sha;mbedtls_sha256_init(&sha);
  bool hashed=!mbedtls_sha256_starts_ret(&sha,0)&&
    !mbedtls_sha256_update_ret(&sha,(const B*)host,strlen(host))&&
    !mbedtls_sha256_update_ret(&sha,(const B*)purpose,strlen(purpose))&&
    !mbedtls_sha256_update_ret(&sha,start,size)&&!mbedtls_sha256_finish_ret(&sha,hash);
  mbedtls_sha256_free(&sha);
  if(!hashed||mbedtls_ecdsa_write_signature(&signing.k,MBEDTLS_MD_SHA256,hash,sizeof hash,start+size,&used,rng,nullptr))return false;
  size+=used;return true;
 }
 __attribute__((noinline)) bool profile(const Wire& r,const char* fp){
  Event e{};e.kind=Profile;e.op=Register;e.peer=me.uid;
  memcpy(e.name,rx+sizeof r,r.size);strlcpy(e.text,fp,sizeof e.text);
  clear(rx,LoginRx);return pushEvent(e);
 }
 __attribute__((noinline)) bool provision(){
  if(!Pair().create(me.sign))return false;
  vTaskDelay(1);
  if(link50->cancel||!Pair().create(me.box))return false;
  return secret50::put("netid",&me,sizeof me);
 }
 __attribute__((noinline)) bool login(bool reg,bool fresh=false){
  link50->step=Phase::Connecting;
  U after=0;
  int n=io.post("challenge",nullptr,0,rx,after);
  if(n<0&&ntls50starved())return replan();
  if(n!=32){if(reg&&!link50->cancel)fail(job,after?"Rate limited":io.problem,after);return false;}
  if(link50->cancel)return false;
  link50->step=Phase::Signing;

  if(fresh&&!provision()){
   if(!link50->cancel)fail(job,"Could not save device key");
   return false;
  }
  char fingerprint[65];int size;
  if(!sign(reg,reg?job.name:"",reg?job.text:"",size,fingerprint)){
   if(reg&&!link50->cancel)fail(job,"Could not sign in");return false;
  }
  if(link50->cancel)return false;
  link50->step=Phase::Joining;
  int status=0;
  n=io.post(reg?"register":"session",storage,size,rx,after,&status);clear(storage,LoginTx);
  if(n<0&&ntls50starved())return replan();
  if(n<int(sizeof(Wire))||n>int(LoginRx)){
   if(reg&&!link50->cancel)fail(job,after?"Rate limited":io.problem,after);return false;
  }
  Wire r;memcpy(&r,rx,sizeof r);
  if(r.kind==Error){

   constexpr char required[]="Invite required";
   if(!reg&&status==403&&r.op==Register&&!r.size&&!r.aux&&
      n==sizeof r+sizeof required-1&&!memcmp(rx+sizeof r,required,sizeof required-1)){

    while(link50->cmds.any())link50->cmds.discard();
    link50->renew=true;
   }
   rx[n<LoginRx?n:LoginRx-1]=0;
   if(reg)fail(job,(char*)rx+sizeof r,r.aux?r.aux:after);
   return false;
  }
  if(r.kind!=Profile||r.op!=Register||!r.peer||(me.uid&&r.peer!=me.uid)||!r.size||r.size>20||
     n!=sizeof r+r.size+64||!permitted((char*)rx+sizeof r,r.size)){
   if(reg)fail(job,"Unexpected server reply");
   return false;
  }
  link50->step=Phase::Saving;
  if(!me.uid){
   me.uid=r.peer;
   if(!secret50::put("netid",&me,sizeof me)){fail(job,"Could not save identity");return false;}
  }
  link50->uid.store(me.uid);
  link50->renew=false;
  memcpy(ticket,rx+sizeof r+r.size,64);ticket[64]=0;
  expires=millis()+1740000;
  return profile(r,fingerprint);
 }
 __attribute__((noinline)) bool auth(){
  bool have=secret50::get("netid",&me,sizeof me);
  if(!have||!me.uid||link50->renew){
   if(!link50->cmds.peek(job)||job.op!=Register)return false;

   if((link50->renew&&(!have||!me.uid||me.uid!=link50->uid||job.name[0]))||
      (!have&&secret50::present("netid"))){
    link50->cmds.discard();fail(job,"Check identity backup");return false;
   }
   bool ok=!link50->cancel&&login(true,!have);
   if(!link50->reclaim||link50->cancel)link50->cmds.discard();
   clear(&job,sizeof job);
   if(!ok)return false;
  }
  if(!*ticket||!waiting(expires))if(!login(false))return false;
  link50->step=Phase::Connecting;
  if(io.upgrade(ticket,rx)){
   releaseBuffers();ntls50streaming();

   U until=millis()+1800;
   while(!buffers(true)){
    if(!waiting(until))return replan();
    native04::pressure(12*1024);vTaskDelay(16);
   }
   return true;
  }
  if(ntls50starved())return replan();
  clear(ticket,sizeof ticket);expires=0;return false;
 }
 bool mediaWindow(){
  auto demand=link50->window?0u:PocketScheduler::linkBudget.demand();
  auto refill=flow.refill(job.op!=Download,demand,call!=0);
  auto window=flow.window(job.op!=Download?4u:link50->compact?5u:10u,demand,call!=0);
  if(job.op==Download){
   if(!next)uploadLen=1;

   while(next<uploadLen&&ahead<window&&refill){
    --refill;
    if(!outgoing(Success,job.op,job.peer,job.id,job.local,next))return false;
    ++next;++ahead;
   }
   return true;
  }
  if(!next){
   uploadLen=voice50::size(job.local);
   if(!uploadLen||uploadLen%324||uploadLen>972000){
    transfer=false;return fail(job,"Recording unavailable");
   }
  }
  while(next*MediaBlock<uploadLen&&ahead<window&&refill){
   --refill;
   unsigned bytes=std::min(unsigned(MediaBlock),unsigned(uploadLen-next*MediaBlock));

   B* pcm=rx;
   U index=next|((next*MediaBlock+bytes==uploadLen)?0x80000000u:0u);
   if(!voice50::read(job.local,next*MediaBlock,pcm,bytes)||
      !keys->messageKey.box(true,B(job.op)+64,me.uid,job.peer,job.local,index,body(),pcm,bytes)){
     transfer=false;clear(pcm,bytes);return fail(job,"Recording unavailable");
   }
   clear(pcm,bytes);
   if(!outgoing(Upload,job.op,job.peer,next,job.local,0,"",bytes+28))return false;
   ++next;++ahead;
  }
  if(!ahead){
   transfer=false;
   snprintf(job.text,sizeof job.text,"%u",(uploadLen+16199)/16200);
   return encryptText();
  }
  return true;
 }
 bool encryptText(){
  auto n=strlen(job.text);
  if(!keys->epoch||!n||n>480||!textOK((B*)job.text,n)||
    !keys->messageKey.box(true,job.op,me.uid,job.peer,job.local,0,body()+sizeof keys->senderWrap,(B*)job.text,n))
     return fail(job,"Cannot protect message");
  memcpy(body(),keys->senderWrap,sizeof keys->senderWrap);
  keys->messageKey=Secret{};
  return outgoing(Success,job.op,job.peer,job.id,job.local,keys->epoch,"",sizeof keys->senderWrap+n+28);
 }
 bool submit(bool keyed=false){

  if(job.op>=Block&&!io.blocks)return fail(job,"Update service first");
  if(!keyed){
   if(job.op==Text){
    compose.expire(millis());

    if(job.local&&compose.matches(job.peer,compose.serial)&&millis()-compose.w->started<1000){
     joinedLookup=compose.serial;waitingKey=true;
     compose.discard();return true;
    }
    if(compose.take(me,job,*keys))return encryptText();
   }else if(job.op!=Read&&job.op!=History)compose.discard();
  }
  if(job.op==History){
   if(archive.token)return fail(job,"History busy");
   archive={job.peer,job.local,job.id,0,0,millis(),0,false};

   return outgoing(job.id?B(Success):B(Key),History,job.peer,
                   job.id==UINT32_MAX?0:job.id,job.local);
  }
  if(job.op==Text||job.op==Voice||job.op==Voicemail||job.op==Download){
   if(!keyed&&(job.op!=Download||keys->friendKey.peer!=job.peer)){
    waitingKey=true;
    return outgoing(Key,job.op,job.peer,job.id,job.local,job.op==Download?0:67);
   }
   if(job.op==Text)return encryptText();
   link50->percent=0;link50->transferID=job.local;
   transfer=true;next=ahead=off=0;flow.start(millis());return mediaWindow();
  }
  return outgoing(Success,job.op,job.peer,job.id,job.local,job.op==Call?67:0,job.name);
 }
 void detachPeer(U peer){
  compose.discard();
  if(!peer)return;
  U expected=peer;
  link50->hintFrom.peer.compare_exchange_strong(expected,0);
  expected=peer;link50->hintTo.peer.compare_exchange_strong(expected,0);
  if(call&&keys->callKey.peer==peer){
   call=0;keys->callKey=Secret{};keys->media.reset();keys->helloStart=0;
  }

  if(job.peer==peer&&(transfer||waitingKey)){
   downloadFile.cancel();transfer=waitingKey=false;joinedLookup=0;
   keys->messageKey=Secret{};link50->transferID=0;
  }
  while(link50->cmds.expedite([peer](const Command& c){
   return c.peer==peer&&(c.op==Text||c.op==Voice||c.op==Voicemail||c.op==Download);
  })){}
 }
 __attribute__((noinline)) bool download(Wire& h,B* data,size_t n){
  if(!transfer||job.op!=Download||h.id!=job.id||job.peer!=h.peer||h.op<Voice||h.op>Voicemail||
     (h.aux&0xffffu)!=off||off>=750||!ahead)return false;
  bool own=h.aux&0x40000000u,final=h.aux&0x80000000u;
  unsigned total=(h.aux>>16)&0x0fff,flag=(h.aux>>27)&6;
  if(!off&&!keys->box.open(flag,h.op,own?me.uid:h.peer,own?h.peer:me.uid,h.local,keys->friendKey,data,n,keys->messageKey))return false;
  if((off&&flag)||n<=28||n>MediaBlock+28||(n-28)%324)return false;
  if(!total||total>750||(off&&uploadLen!=total)||final!=(off+1==total)||(!final&&n!=MediaBlock+28))return false;
  if(!off){downloadSource=h.local;downloadType=h.op;downloadOwn=own;}
  else if(h.local!=downloadSource||h.op!=downloadType||own!=downloadOwn)return false;
  uploadLen=total;
  B* pcm=body();
  U index=off|(final?0x80000000u:0u);
  bool ok=keys->messageKey.box(false,h.op+64,own?me.uid:h.peer,own?h.peer:me.uid,h.local,index,data,pcm,n-28)&&
    downloadFile.append(job.local,off*MediaBlock,pcm,n-28,final);
  clear(pcm,n-28);
  if(!ok){
   transfer=false;downloadFile.cancel();return fail(job,"Cannot open audio");
  }
  link50->percent=(off+1)*100/total;
  if(!final){++off;--ahead;flow.reply(millis());return mediaWindow();}
  transfer=false;
  keys->messageKey=Secret{};
  Event e{};e.kind=Downloaded;e.op=Download;e.peer=h.peer;e.id=h.id;e.local=job.local;
  return pushEvent(e);
 }
 __attribute__((noinline)) bool event(B* frame,int bytes){
  U ack=0;
  if(bytes<=0)return false;
  if(frame[0]==Push){
   if(bytes<=5||inflight)return false;
   memcpy(&ack,frame+1,4);if(!ack)return false;
   frame+=5;bytes-=5;inflight=ack;
  }
  if(bytes<int(sizeof(Wire)))return false;
  Wire h;memcpy(&h,frame,sizeof h);
  if(h.size>20||sizeof h+h.size>bytes||h.op>Blocks||!permitted((char*)frame+sizeof h,h.size))return false;
  B* d=frame+sizeof h+h.size;size_t n=bytes-sizeof h-h.size;
  if(h.kind==Hint){
   if(ack||h.op!=Typing||!h.peer||h.size||h.id>1||n)return false;
   if(!link50->window&&!call){
    link50->hintFrom.set(h.peer,h.id);
   }
   return true;
  }

  if(h.op>=Block){
   if(!io.blocks||ack||!h.local||h.size||(h.kind!=Success&&h.kind!=Error))return false;
   if(h.op==Blocks){
    if(h.peer)return false;
    if(h.kind==Success&&(n>BlockPageSize*32-1||(h.aux?(!n||h.id>=h.aux):(n||h.id))))return false;
   }else if(!h.peer||h.peer==me.uid||h.id||(h.kind==Success&&n))return false;
  }
  if(h.op==Typing||(keys->box.publishing&&h.kind==Error&&h.op==Register))return false;
  if(h.op==Text&&!h.local&&(h.kind==Key||h.kind==Error)){
   if(ack)return false;
   if(joinedLookup&&joinedLookup==h.id&&waitingKey&&job.op==Text&&job.peer==h.peer){
    joinedLookup=0;h.local=job.local;h.id=job.id;
   }else{
    compose.response(h,d,n);
    return true;
   }
  }
  if(h.kind==Removed||(h.kind==Success&&h.op==Block))detachPeer(h.peer);
  else if(h.kind==Error&&h.op==Text)compose.discard();
  if(h.kind==Hello){
   if(ack||h.op!=Call||n!=97)return false;
   if(call!=h.id||h.peer!=keys->callKey.peer)return true;
   if(!keys->media.accept(keys->callKey,me.uid,call,d))return false;
   keys->helloStart=0;return true;
  }
  if(h.kind==Audio){
   if(n==352&&h.id==call&&h.peer==keys->callKey.peer&&call){
    B plain[324];
    if(keys->media.frame(false,me.uid,call,h.local,d,plain))voice50::push(h.local,plain);
    clear(plain,sizeof plain);
   }
   return true;
  }
  if(h.kind==Ready){
   if(ack||h.aux!=67||h.peer!=me.uid||!keys->box.load(me.uid,h.id,d,n))return false;
   const bool canRotate=!call&&!transfer&&!waitingKey&&!archive.token&&!inflight;
   if(h.local&&!keys->box.publishing&&canRotate){
    unsigned count=0;
    if(!keys->box.prepare(me,body(),count))return false;
    return outgoing(Prekey,Register,me.uid,h.id,0,0,"",count);
   }
   keys->box.publishing=false;
   if(!keys->box.epoch)return false;
   link50->blocks=io.blocks;
   ready=true;link50->up=true;link50->step=Phase::Idle;
   return !link50->window||outgoing(Sync);
  }
  if(h.kind==Pulse)return true;
  if(h.kind==Drain){

   if(!h.id&&!inflight&&!call){
    drainPending=link50->cmds.any()||transfer||waitingKey||archive.token;
    if(!drainPending)link50->done=true;
   }
   return true;
  }
  if(h.op==History){
   if(ack||!archive.token||h.peer!=archive.peer||h.local!=archive.token)return false;
   Event e{};e.op=History;e.peer=h.peer;e.local=h.local;e.id=h.id;e.time=h.stamp;
   if(h.kind==Key){
    if(archive.before||h.id||n!=130||!h.size)return false;
    if(!pin(h.peer,d,true)||!pubhash(d,e.text))return archiveError("Contact key changed");
    e.kind=Restored;memcpy(e.name,frame+sizeof h,h.size);
   }else if(h.kind==Success){
    if(!archive.before||n||h.id!=archive.first)return false;
    if(archive.bad)return archiveError("Unreadable message");
    e.kind=Success;
   }else if(h.kind==Error){
    if(n>480||!textOK(d,n))return false;
    e.kind=Error;e.retry=h.aux;memcpy(e.text,d,n);
   }else return false;
   archive={};return pushEvent(e);
  }
  if(h.kind==Key){
   if(!waitingKey||job.peer!=h.peer||h.op!=job.op||h.local!=job.local||n<130)return false;
   waitingKey=false;
   if(!keys->friendKey.set(h.peer,d,me,true))return fail(job,"Contact key changed");
   if(job.op!=Download){
    if(!keys->box.start(me,job,keys->friendKey,h.aux,d,n,keys->senderWrap,keys->messageKey))return fail(job,"Cannot verify contact");
    keys->epoch=h.aux;
   }else if(n!=130)return false;
   return submit(true);
  }
  if(h.kind==Upload){
   if(!transfer||job.op==Download||!uploadLen||h.peer!=job.peer||job.local!=h.local||h.id!=off||!ahead)return false;
   ++off;--ahead;flow.reply(millis());
   link50->percent=off*100/((uploadLen+MediaBlock-1)/MediaBlock);
   return mediaWindow();
  }
  if(h.kind==Downloaded)return download(h,d,n);
  if(h.kind>Downloaded)return false;
  Event e{};e.kind=Kind(h.kind);e.op=Op(h.op);e.peer=h.peer;
  e.id=h.id;e.local=h.local;e.time=h.stamp;e.retry=h.aux;
  memcpy(e.name,frame+sizeof h,h.size);
  if(h.kind==Error&&e.peer==job.peer&&e.op==job.op&&e.local==job.local){downloadFile.cancel();transfer=waitingKey=false;}
  if(h.kind==Offer||h.kind==Calling||h.kind==Active||h.kind==Ringing){
   compose.discard();
   if(n!=130||!keys->callKey.set(h.peer,d,me,true)){
    if(!outgoing(Success,End,h.peer,h.id))return false;

    e.kind=Error;strlcpy(e.text,"Contact key changed",sizeof e.text);
    return pushEvent(e,ack);
   }
   if(!h.id)return false;
   if(call!=h.id){
    call=h.id;keys->helloStart=millis();
    ntls50yield();
    if(!keys->media.start(keys->callKey,me.uid,call,body())||!outgoing(Hello,Call,h.peer,call,0,0,"",97))return false;
   }
   if(h.kind==Calling){
    if(link50->priorCall==h.id)return true;
    link50->priorCall=h.id;
   }
  }else if(h.kind==Message){
   if(n<=158||n>707||h.op<Text||h.op>Voicemail||!h.id||!h.local||h.aux>5||(ack&&(h.aux&1)))return false;
   if(!ack){
    if(!archive.token||!archive.before||h.peer!=archive.peer||archive.rows>=4||
       (archive.before!=UINT32_MAX&&h.id>=archive.before)||h.id<=archive.last)return false;
    if(!archive.rows++)archive.first=h.id;
    archive.last=h.id;
    if(archive.bad)return true;
    e.kind=Archived;e.local=archive.token;
   }
   bool own=h.aux&1;
   U from=own?me.uid:h.peer,to=own?h.peer:me.uid;
   e.retry=own;
   Secret other,postKey;
   Secret& source=transfer&&keys->friendKey.peer!=h.peer?other:keys->friendKey;
   B* content=d+130;n-=130;
   if(!source.set(h.peer,d,me,true)||
     !keys->box.open(h.aux&6,h.op,from,to,h.local,source,content,n,postKey)||
     n<=28||n>508||
     !postKey.box(false,h.op,from,to,h.local,0,content,(B*)e.text,n-28)||
     !textOK((B*)e.text,n-28)||
     (ack&&h.aux==4&&!keys->box.wrap(true,h.op,from,to,h.local,keys->ackWrap,postKey))){
    if(!ack){archive.bad=true;return true;}

    clear(e.text,sizeof e.text);e.kind=Error;e.local=0;
    strlcpy(e.text,"Unreadable message",sizeof e.text);pushEvent(e);
    return false;
   }
   if(ack){
    keys->archiveAck=h.aux==4;
    if(link50->hintFrom.peer.load()==h.peer)link50->hintFrom.set(0,false);
   }
  }else if((h.kind==Profile||h.kind==Friend||h.kind==Found||h.kind==Incoming||h.kind==Outgoing)&&h.peer){
   if(n!=130||!pubhash(d,e.text))return false;
   if((h.kind==Friend||h.kind==Incoming||h.kind==Outgoing)&&!pin(h.peer,d)){
    e.kind=Error;strlcpy(e.text,"Contact key changed",sizeof e.text);
    return pushEvent(e)&&!ack;
   }
  }else if(h.kind!=Removed){
   if(n>480||!textOK(d,n))return false;
   memcpy(e.text,d,n);
   if(h.kind==Ended&&call==e.id){call=0;keys->callKey=Secret{};keys->media.reset();keys->helloStart=0;}
  }
  return pushEvent(e,ack);
 }
 __attribute__((noinline)) void loop(){
  auto& budget=PocketScheduler::linkBudget;
  budget.signal(2);
  if(!buffers(false)){replan();return;}
  if(!auth())return;
  lastRx=lastPulse=millis();since=0;link50->ack=0;
  U lastWork=lastRx;
  while(!link50->cancel){
   U now=millis();
   bool worked=false;
   int n=io.receive(rx);if(n<0)break;
#if POCKET_ANONYMOUS_COUNT

   if(n==1&&io.counts&&rx[0]==1){
    if(io.countPending)link50->count.accepted(now);
    io.countPending=false;n=0;
   }
#endif
   if(n){
    if(!call)budget.signal(flow.burst||transfer?2:1);
    lastRx=now;worked=true;if(!event(rx,n))break;
   }
   if(!ready&&now-lastRx>5500)break;
   if(ready&&now-lastRx>40000)break;
   if(call&&keys->helloStart&&millis()-keys->helloStart>10000&&voice50::mode()==voice50::Mode::Call){
    if(!outgoing(Success,End,keys->callKey.peer,call))break;
    keys->helloStart=0;
   }
   if(!call&&archive.token&&now-archive.started>12000)break;
   if(ready&&now-lastPulse>=20000){
    if(!outgoing(Pulse))break;lastPulse=now;
   }
   U ack=link50->ack.exchange(0);
   if(ack&&ack==inflight){
    if(keys->archiveAck)memcpy(body(),keys->ackWrap,sizeof keys->ackWrap);
    if(!outgoing(Ack,Register,0,ack,0,0,"",keys->archiveAck?sizeof keys->ackWrap:0))break;
    keys->archiveAck=false;
    inflight=0;drainPending=false;if(link50->window&&!outgoing(Sync))break;
   }
   if(drainPending&&!archive.token&&!waitingKey&&!transfer&&!inflight&&!link50->cmds.any()){
    drainPending=false;
    if(link50->window&&!outgoing(Sync))break;
   }
   if(ready&&call&&keys->media.session.peer&&voice50::mode()==voice50::Mode::Call){
    U seq;B pcm[324];
    if(voice50::pop(seq,pcm)){
     worked=true;
     if(!keys->media.frame(true,me.uid,call,seq,body(),pcm)||
      !outgoing(Audio,Call,keys->callKey.peer,call,seq,0,"",352))break;
    }
   }
   bool control=false;
   if(ready&&link50->cmds.any()){
    if(waitingKey||transfer){

     U peer=0,id=0,token=0;Op op=End;
     control=link50->cmds.expedite([&](const Command& c){
      if(c.op>=Block&&io.blocks)token=c.local;
      else if(c.op<Call||c.op>End)return false;
      op=c.op;peer=c.peer;id=c.id;return true;
     });
     if(control){worked=true;if(!outgoing(Success,op,peer,id,token,op==Call?67:0))break;}
    }else if(link50->cmds.pop(job)){
     control=job.op>=Call&&job.op<=End;
     worked=true;if(!submit())break;
    }
   }
   if(link50->window||call||transfer||PocketScheduler::radioHandoff.held())compose.discard();
   else compose.expire(millis());
   if(ready&&!worked&&!call&&!transfer&&!waitingKey&&!link50->window){
    U peer,active;
    if(link50->hintTo.take(peer,active,2500)){
     if(!outgoing(Hint,Typing,peer,active))break;
     if(!PocketScheduler::radioHandoff.held())compose.hint(peer,active,millis());
    }else if(compose.wanted&&!ack&&!inflight&&!archive.token&&!keys->box.publishing&&
             !link50->events.any()&&!link50->cmds.any()&&!link50->cancel&&budget.demand()<2){
     if(compose.begin(millis())){
      if(!outgoing(Key,Text,compose.wanted,compose.serial,0,67))break;
     }else if(compose.idle(me,keys->friendKey)){
      ntls50yield();worked=true;
     }
#if POCKET_ANONYMOUS_COUNT
    }else if(io.counts&&link50->count.due(now)&&!ack&&!inflight&&!archive.token&&
             !keys->box.publishing&&!link50->events.any()&&!link50->cmds.any()&&
             !PocketScheduler::radioHandoff.held()&&budget.demand()<2&&voice50::mode()==voice50::Mode::Idle){

     CountPacket report;
     link50->count.sent(now);
     if(report.prepare()&&link50->count.enabled&&!link50->cancel){
      if(!io.frame(report.body(),report.length))break;
      io.countPending=true;
     }
#endif
    }
   }
   auto backlog=link50->events.count();

   if(worked||ack)lastWork=now;
   else if(PocketScheduler::radioHandoff.requested()&&
           PocketScheduler::radioHandoff.grant(now,lastWork,
            !ready||call||link50->window||link50->cancel,
            transfer||archive.token||waitingKey||inflight||drainPending,
            backlog||link50->cmds.any()||link50->ack.load())){
    link50->parked=true;break;
   }
   budget.signal(call||control?3:!ready||backlog>=2||(worked&&(flow.burst||transfer))?2:worked||backlog?1:0);

   if(flow.rest(now,worked,call||control||ack||!ready||link50->window,budget.demand(),backlog))vTaskDelay(1);
   else if(!worked)vTaskDelay(call?1:4);
  }
 }
 ~Client(){clear(&me,sizeof me);clear(&job,sizeof job);releaseBuffers();}
};

__attribute__((noinline)) void reject(const char* why){
 Command pending{};
 if(link50->cmds.pop(pending)){
  if(why)fail(pending,why);
  clear(&pending,sizeof pending);
 }
}
#if POCKET_ANONYMOUS_COUNT

void countTask(void*){
 if(!ntls50cancelled()&&ntls50reserve(true)){
  Stream io;
  CountPacket report;
  B response[LoginRx];U after=0;
  if(report.prepare()&&!ntls50cancelled()&&
     io.post("count",report.body(),report.length,response,after)==1&&response[0]==1)
   link50->count.accepted(millis());
 }
 ntls50release();
 link50->run=false;
 vTaskDelete(nullptr);
}
void startCount(){
 auto& count=link50->count;
 const U now=millis();
 if(!count.due(now)||!official()||PocketScheduler::radioHandoff.held()||PocketScheduler::linkBudget.demand()>=2||
    voice50::mode()!=voice50::Mode::Idle)return;

 constexpr auto caps=MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT;
 if(heap_caps_get_free_size(caps)<46*1024||heap_caps_get_largest_free_block(caps)<11*1024){

  count.last=now;count.delay=30000;return;
 }
 count.sent(now);count.post=true;
 link50->cancel=false;link50->run=true;
 if(xTaskCreatePinnedToCore(countTask,"Pocket Count",10240,nullptr,1,nullptr,0)!=pdPASS)link50->run=false;
}
#endif
void task(void*){

 auto client=(!link50->compact||ntls50reserve(true))?new(std::nothrow) Client:nullptr;
 if(client){
  client->loop();link50->up=false;
  if(!client->ready&&!link50->cancel){clear(ticket,sizeof ticket);expires=0;}
  if(client->waitingKey||client->transfer)fail(client->job,"Connection lost");
  if(client->archive.token)client->archiveError("Connection lost");
  delete client;
 }else link50->reclaim=true;
 if(link50->cancel&&!registered()){link50->cmds.discard();link50->reclaim=false;}
 ntls50release();
 link50->hintTo.set(0,false);link50->hintFrom.set(0,false);
 link50->transferID=0;
 link50->step=link50->reclaim?Phase::Reclaiming:Phase::Idle;
 link50->up=false;
 if(link50->window)link50->done=true;
 PocketScheduler::linkBudget.signal(0);
 link50->run=false;
 vTaskDelete(nullptr);
}
}

static void loadUser(){
 Identity tmp{};if(secret50::get("netid",&tmp,sizeof tmp))link50->uid=tmp.uid;
 clear(&tmp,sizeof tmp);
}
void begin(){
 if(link50||handoff!=Handoff::Ready)return;
 link50=new(std::nothrow) Link;
 if(link50)loadUser();
}
bool stopService(){

 if(handoff==Handoff::Stopped)return true;
 handoff=Handoff::Stopping;
 if(link50){
  link50->cancel=true;
  if(link50->run.load())return false;
 }
 if(!ntls50forgetService())return false;
 clear(ticket,sizeof ticket);expires=0;
 if(link50){
  while(link50->cmds.any())link50->cmds.discard();
  while(link50->events.any())link50->events.discard();
#if POCKET_ANONYMOUS_COUNT

  const U last=link50->count.last,delay=link50->count.delay;
  const B attempts=link50->count.attempts;
  const bool enabled=link50->count.enabled.load();
#endif

  link50->~Link();
  new(link50) Link;
#if POCKET_ANONYMOUS_COUNT
  link50->count.last=last;link50->count.delay=delay;
  link50->count.attempts=attempts;link50->count.enabled=enabled;
#endif
 }
 handoff=Handoff::Stopped;
 return true;
}
void resumeService(){
 if(handoff!=Handoff::Stopped)return;
 handoff=Handoff::Ready;
 if(link50)loadUser();else begin();
}
extern "C" bool ntls50cancelled(void){
 if(!link50||link50->cancel.load())return true;
#if POCKET_ANONYMOUS_COUNT
 if(countOnly())return !link50->count.enabled||link50->cmds.any()||
    PocketScheduler::radioHandoff.held()||millis()-link50->count.last>=8500;
#endif
 return false;
}
#if POCKET_ANONYMOUS_COUNT
void setCounting(bool enabled){
 if(link50&&link50->count.enabled!=enabled)link50->count.enabled=enabled;
}
#endif
extern "C" void ntls50yield(void){vTaskDelay(PocketScheduler::idleProgress.linkTicks());}
Phase phase(){return link50?link50->step.load():Phase::Idle;}
int transferPercent(uint32_t id){
 if(!id||!link50||link50->transferID.load()!=id)return -1;
 return int(std::min(100u,link50->percent.load()));
}
void cancelJoin(){
 if(!link50||registered())return;
 if(link50->run){link50->cancel=true;return;}
 reject(nullptr);link50->step=Phase::Idle;link50->waitAt=0;
}
bool registered(){return link50&&link50->uid&&!link50->renew;}
bool connected(){return link50&&link50->up&&!link50->cancel;}
bool supportsBlocks(){return connected()&&link50->blocks;}
U self(){return link50?link50->uid.load():0;}
bool pending(){return link50&&(link50->events.any()||link50->hintFrom.peer.load());}
bool hintsOnly(){return link50&&link50->hintFrom.peer.load()&&!link50->events.any();}
bool send(const Command& c){
 if(handoff!=Handoff::Ready)return false;
 if(c.op==Typing){
  if(!connected()||!c.peer||c.peer==self()||c.id>1)return false;
  link50->hintTo.set(c.peer,c.id);
  return true;
 }
 if(!link50||c.op>Blocks||strnlen(c.name,sizeof c.name)>20||strnlen(c.text,sizeof c.text)>480)return false;
 if(c.op>=Block){
  if(!supportsBlocks()||!c.local||c.name[0]||c.text[0])return false;
  if(c.op==Blocks?c.peer!=0:!c.peer||c.peer==self()||c.id)return false;
 }
 if(c.op==History&&(!c.local||!c.peer||c.peer==self()))return false;
 if(c.op==Register){
  if((link50->run&&(!countOnly()||link50->cancel))||registered()||link50->cmds.any()||
     (self()?c.name[0]!=0:c.name[0]==0)||!permitted(c.name,strlen(c.name))||
     !c.text[0]||strlen(c.text)>InviteMax)return false;
  for(auto ch=c.text;*ch;++ch)if(*ch<32||*ch>126)return false;
  link50->retry=0;link50->waitAt=0;link50->preferSmall=false;link50->reclaim=false;link50->retries=0;link50->cancel=false;
 }else if(!connected())return false;
 if(!link50->cmds.add(c))return false;
 if(c.op==Register)link50->step=Phase::Preparing;
 return true;
}
bool poll(Event& e){
 Receipt r;if(handoff!=Handoff::Ready||!link50||link50->requestedReceipt)return false;
 if(!link50->events.pop(r)){
  U peer,active;
  if(!link50->hintFrom.take(peer,active,4000))return false;
  e={};e.kind=TypingPulse;e.op=Typing;e.peer=peer;e.id=active;
  return true;
 }
 e=r.value;link50->requestedReceipt=r.ack;return true;
}
void receipt(bool accepted){
 if(!link50||!link50->requestedReceipt)return;
 if(accepted)link50->ack.store(link50->requestedReceipt);else link50->cancel=true;
 link50->requestedReceipt=0;
}
void sleep(){if(link50)link50->cancel=true;}
bool idle(){return !link50||!link50->run;}
void check(){if(link50){link50->window=true;link50->done=false;link50->retry=0;}}
bool checked(){return !registered()||link50->done;}
void tick(bool online,bool window){
 if(handoff!=Handoff::Ready||!link50)return;
 if(!online){
  sleep();link50->waitAt=0;
  if(!registered()&&!link50->run&&link50->cmds.any()){
   reject("Wi-Fi disconnected");link50->step=Phase::Idle;
  }
  return;
 }
 if(!window)link50->window=false;
 if(link50->run||(window&&link50->done))return;
#if POCKET_ANONYMOUS_COUNT
 link50->count.post=false;
#endif
 if(!registered()&&!link50->cmds.any()){
#if POCKET_ANONYMOUS_COUNT
  if(!window)startCount();
#endif
  return;
 }
 if(PocketScheduler::radioHandoff.held())return;

 if(link50->parked){
  link50->parked=false;link50->waitAt=link50->retry=0;

  if(keyhost::bleOn())link50->preferSmall=true;
 }
 U now=millis();
 if(link50->cancel&&!registered()){cancelJoin();return;}
 if(link50->reclaim.exchange(false)){
  link50->preferSmall=true;
  link50->retry=now+(120u<<std::min<unsigned>(link50->retries,4));
  if(link50->retries<4)++link50->retries;
#ifdef POCKET_NATIVE_PAGING
  native04::linkFragmented();
#endif
  return;
 }
 if(link50->retry&&int32_t(now-link50->retry)<0)return;
 if(!link50->preferSmall)link50->retries=0;
 if(!link50->waitAt)link50->waitAt=now;
 U age=now-link50->waitAt;

 auto room=[](size_t target,size_t span){
#ifdef POCKET_NATIVE_PAGING
  return native04::prepareLink(target,span);
#else
  return native04::prepareRadio(target,span);
#endif
 };
 bool full=!link50->preferSmall&&room(56*1024,17*1024);
 bool compact=!full&&(age>=120||link50->preferSmall)&&room(46*1024,11*1024);
 if(compact||(full&&ntls50reserve(false))){
  link50->compact=compact;
  link50->cancel=false;link50->run=true;
  if(xTaskCreatePinnedToCore(task,"Pocket Link",10240,nullptr,2,nullptr,0)==pdPASS){
   link50->waitAt=0;link50->retry=now+5000;link50->preferSmall=false;return;
  }
  link50->run=false;if(full)ntls50release();
  link50->preferSmall=true;
#ifdef POCKET_NATIVE_PAGING
  native04::linkFragmented();
#endif
 }else if(full)link50->preferSmall=true;
 link50->step=Phase::Reclaiming;

 link50->retry=now+(age<800?40:age<4500?100:350);
}
}
