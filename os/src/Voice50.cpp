#include "Voice50.h"
#include "HardwareProfile.h"
#include "Hosts915.h"
#include "Memos.h"
#include <dirent.h>
#include <strings.h>
#include "PocketAudio.h"
#include "PocketLoad.h"
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <cerrno>
#include <fcntl.h>
#include <new>
#include <sys/stat.h>
#include <unistd.h>
#include <M5Cardputer.h>
#include <driver/i2s.h>
#include <driver/gpio.h>
#include <esp_system.h>
#include <esp_timer.h>
#include <mbedtls/gcm.h>
#include <mbedtls/md.h>
#include "Storage.h"
#include "Vault50.h"
#ifndef POCKET_MOUNT
#define POCKET_MOUNT "/sd"
#endif

namespace voice50 {
namespace {
constexpr unsigned rate=32000, samples=640, quantum=160;
static_assert(rate==32000&&quantum==160,"Check PocketAudio voice pacing on rate changes");
static_assert(samples/2+4==frameBytes && samples*50==rate && !(samples%quantum),"voice cadence");
inline int clamp(int n,int lo,int hi){return n<lo?lo:n>hi?hi:n;}
inline int16_t saturate(int n){return int16_t(clamp(n,-32768,32767));}
void wipe(void* p,size_t bytes){volatile uint8_t* b=(volatile uint8_t*)p;while(bytes--)*b++=0;}

struct Dvi {
 int pcm=0,index=0;
 static constexpr uint16_t stepTable[89]={
  7,8,9,10,11,12,13,14,16,17,19,21,23,25,28,31,34,37,41,45,50,55,60,66,73,80,
  88,97,107,118,130,143,157,173,190,209,230,253,279,307,337,371,408,449,494,544,
  598,658,724,796,876,963,1060,1166,1282,1411,1552,1707,1878,2066,2272,2499,2749,
  3024,3327,3660,4026,4428,4871,5358,5894,6484,7132,7845,8630,9493,10442,11487,
  12635,13899,15289,16818,18500,20350,22385,24623,27086,29794,32767};
 static bool valid(const uint8_t* data){return data&&data[2]<=88&&data[3]==0;}
 void begin(uint8_t* p) const {
  p[0]=uint8_t(uint16_t(pcm)>>8);p[1]=uint8_t(pcm);p[2]=uint8_t(index);p[3]=0;
 }
 bool load(const uint8_t* p){
  if(!valid(p))return false;
  pcm=int16_t(unsigned(p[0])*256+p[1]);index=p[2];return true;
 }
 int advance(int code){
  static constexpr int8_t increment[8]={-1,-1,-1,-1,2,4,6,8};
  int s=stepTable[index],diff=(s>>3)+((code&4)?s:0)+((code&2)?s>>1:0)+((code&1)?s>>2:0);
  pcm=saturate(pcm+((code&8)?-diff:diff));index=clamp(index+increment[code&7],0,88);
  return pcm;
 }
 int decode(const uint8_t* p,unsigned i){return advance((p[4+i/2]>>((i&1)?0:4))&15);}
 void encode(uint8_t* p,unsigned i,int v){
  int delta=v-pcm, s=stepTable[index],code=0;
  if(delta<0){code=8;delta=-delta;}
  if(delta>=s){delta-=s;code|=4;}
  if(delta>=(s>>1)){delta-=s>>1;code|=2;}
  if(delta>=(s>>2))code|=1;
  advance(code);
  if(i&1)p[4+i/2]|=uint8_t(code);else p[4+i/2]=uint8_t(code<<4);
 }
};

inline int softLimit(int v){
 int a=abs(v);
 if(a<=23000)return v;

 a=32400-88360000/(a-13600);
 return v<0?-a:a;
}

struct Clean {
 int dc=0,envQ8=0,floor=40*1024,gainQ16=6*65536,gate=32,callGate=32*256;
 int highpass(int x){
  dc+=(x*128-dc)>>6;return x-(dc>>7);
 }
 int process(int x,bool recording=false){return level(highpass(x),recording);}
 int level(int s,bool recording=false){
  const int am=abs(s);
  const int delta=(am<<8)-envQ8;
  envQ8+=delta>0?((delta+3)>>2):(delta>>10);
  const int env=envQ8>>8;
  if(env*1024<floor*5)floor=clamp(floor+((am*1024-floor)>>11),18*1024,500*1024);
  const int threshold=(floor>>8)+64;

  int fraction=env>=threshold?256:env*256/threshold;

  if(recording&&fraction>104&&fraction<256)
   fraction+=((fraction-104)*(256-fraction))>>8;
  if(!recording&&fraction>80&&fraction<256)
   fraction+=((fraction-80)*(256-fraction))>>10;
  const int goal=8+((248u*fraction*fraction*fraction)>>24);
  if(recording)gate+=goal>gate?((goal-gate+7)>>3):-((gate-goal+255)>>8);
  else{

   int d=goal*256-callGate;
   callGate+=d>0?((d+3)>>2):(d>>8)+(d>>9);
   gate=(callGate+128)>>8;
  }

  const int lift=recording&&env<850?std::min(448,850-env):0;
  const int desired=(env<=1500?2048+lift:std::max(128,3072000/env))<<8;
  gainQ16+=desired>gainQ16?((desired-gainQ16+4095)>>12):-((gainQ16-desired+15)>>4);
  return softLimit((((s*(gainQ16>>8))>>8)*gate)>>8);
 }
};

struct CallSpeaker {
 int previous=0,from=0,blend=0,lowQ8=0,lastHigh=0;
 bool running=false;
 void begin(bool have,bool contiguous){
  if(have&&(!running||!contiguous)){from=previous;blend=64;}
  running=have;
 }
 int process(int sample){
  int x=running?sample:previous*31/32;
  if(blend&&running){
   x+=((from-x)*blend)>>6;
   --blend;
  }
  previous=x;

  lowQ8+=((x*256-lowQ8)*5)>>7;
  const int high=x-(lowQ8>>8);
  const int y=(7*high+lastHigh)>>3;
  lastHigh=high;

  int a=abs(y);
  if(a<=12000)return y;
  a=20000-64000000/(a-4000);
  return y<0?-a:a;
 }
};

struct Playback {
 int peak=0,hold=0,gain=256,target=256;
 inline int process(int x){
  const int a=abs(x);
  if(a>peak){
   peak=a;hold=rate/2;
   if(peak>160)target=clamp(3072000/peak,256,1280);
  }else if(hold>0)--hold;
  else if(peak>0&&!(++age&31)){
   peak-=1+(peak>>9);
   if(peak>160)target=clamp(3072000/peak,256,1280);
  }
  if(gain>target)gain-=(gain-target+7)>>3;
  else if(gain<target&&!(++rise&3))++gain;
  return softLimit(x*gain/256);
 }
 unsigned age=0,rise=0;
};
inline unsigned activity(int peak){

 const unsigned p=unsigned(std::max(0,peak-96));
 return std::min(100u,120u*p/(p+3200));
}

struct Echo {
 static constexpr int taps=256,mask=1023;
 int16_t history[mask+1]{},w[taps]{};
 unsigned pos=0;
 int lag=384,candidate=0,anchor=0,energy=0,atten=256;
 int tail=0,scan=0,parity=0,weak=0,hold=0,misses=0;
 unsigned errorPower=0,modelPower=0;
 int baseline=512,learn=0;
 int target=256,rateShift=0,confidence=0,compressed=0;
 bool adaptOk=true;

 unsigned playback[6]{},slot=0,room=0,micPower=0;
 float direct=0;

 int sendGain=256,nearFrames=0,active=0;
 float coupling=.35f,noise=.1f;
 void finish(int16_t *block){
  int goal=256;
  if(room>1600){

   const float x=micPower,m=modelPower,e=errorPower;
   const float cross=std::max(0.f,x+m-e);
   const float fit=cross*cross/(4.f*(x+80)*(m+80));
   const float echo=std::max(fit,direct);

   const float rel=x/room,rem=e/room;
   const bool trusted=learn>=14&&baseline<75&&noise<coupling*.095f;
   const float margin=std::max(.00035f,noise);
   const bool loud=rel>coupling*3.2f&&echo<.40f&&e<x*1.15f;
   const bool near=e>240&&x>240&&(active>14||rel>1.5f)&&
     (loud||(trusted&&rem>margin*3.0f&&e>m*.12f&&e<x*1.15f&&echo<.63f));

   if(room>4000){
    if(active<80)++active;
    if((echo>.80f&&rel<coupling*2.4f)||(active<36&&rel<1.5f)){
     const float down=active<45?.15f:.027f;
     coupling+=(std::min(4.f,rel)-coupling)*(rel>coupling?.32f:down);
     noise+=(std::min(4.f,rem)-noise)*(rem>noise?.36f:down);
    }
   }
   const bool cutIn=trusted&&e>250&&e<x*1.08f&&echo<.44f&&rem>noise*2.5f;

   if(near||cutIn){
    const int weight=near?(rel>coupling*6.f&&echo<.25f?7:3):2;
    nearFrames=std::min(28,nearFrames+weight);
   }
   else if(nearFrames)nearFrames--;
   if(nearFrames>=8&&e>160&&echo<.75f)goal=256;
   else if(nearFrames>=8&&e>160&&echo<.86f)goal=158;
   else if(echo<.40f&&e<x*1.13f&&e>160)
    goal=clamp(int(60000.f/(e+480.f)),3,85);
   else goal=3;
  }else nearFrames=micPower>1000?14:0;
  if(goal==256&&sendGain==256)return;

  for(unsigned i=0;i<quantum;++i){
   sendGain+=goal>sendGain?((goal-sendGain+15)>>4):-((sendGain-goal+7)>>3);
   block[i]=int16_t((int(block[i])*sendGain+128)>>8);
  }
 }

 void align(const int16_t* mic){
  const unsigned e=errorPower,m=modelPower;
  errorPower=modelPower=0;

  unsigned recent=0;
  for(int i=1;i<=int(quantum);i++){
   const int x=history[(pos-i)&mask];recent+=x*x;
  }
  playback[slot]=recent;slot=(slot+1)%6;
  room-=((room+3)>>2);
  for(unsigned power:playback)room=std::max(room,power);
  direct=micPower=0;
  if(!tail){
   int power=0;
   for(int i=0;i<int(quantum);i+=4){int v=mic[i]>>5;power+=v*v;}
   micPower=power*4;
   if(power>60)hold=30;else if(hold)--hold;
   target=256;adaptOk=false;scan=weak=confidence=compressed=candidate=misses=0;
   return;
  }
  auto match=[&](int d,int step,int xx,int& xy,int& yy){
   xy=yy=0;
   for(int i=0;i<int(quantum);i+=step){
    int r=history[(pos+i-d)&mask];
    xy+=(mic[i]>>5)*r;yy+=r*r;
   }
   return yy>=512&&xx>=120?(float(xy)*xy)/(float(xx)*yy):0.0f;
  };

  int xx=0,sub=0,peak=0;
  for(int i=0;i<int(quantum);++i){
   int v=mic[i]>>5;
   xx+=v*v;
   peak=std::max(peak,abs(v));
   if(!(i&3))sub+=v*v;
  }
  int xy=0,yy=0;
  float quality=match(anchor?anchor:lag+40,1,xx,xy,yy);
  if(!anchor)quality=0;
  if(quality<.30f)weak=std::min(weak+1,3);else weak=0;
  if(scan>0)--scan;
  if(!scan&&sub>=120&&(!anchor||weak>=3)){
   int winner=0,cross=0,power=0;
   float verified=0;
   auto verify=[&](int d){
    int a,b;
    float q=match(d,1,xx,a,b);
    if(q>verified){verified=q;winner=d;cross=a;power=b;}
   };

   if(candidate)verify(candidate);
   if(verified<.28f){
    int delay=0;float best=0;
    for(int d=int(quantum)+parity;d<=928;d+=2){
     int a,b;
     float q=match(d,4,sub,a,b);
     if(q>best){best=q;delay=d;}
    }
    parity^=1;
    if(best>=.19f){
     for(int d=std::max(int(quantum),delay-1);d<=delay+1;++d)verify(d);
    }
   }

   misses=std::min(misses+1,5);
   scan=(anchor||misses>=5)?9:2;
   if(verified>=.28f && verified>quality+.09f){
    const bool repeat=abs(winner-candidate)<=12;
    if((!anchor&&verified>=.47f)||repeat){
     if(!anchor||winner<lag+8||winner>lag+taps-24){
      lag=clamp(winner-40,120,768);
      energy=0;
      for(int i=0;i<taps;++i){int h=history[(pos-lag-i-1)&mask];energy+=h*h;}
      memset(w,0,sizeof w);

      w[winner-lag]=int16_t(clamp(int(int64_t(cross)*4096/power),-4096,4096));
      baseline=512;learn=hold=0;
     }
     anchor=winner;candidate=weak=misses=0;
     quality=verified;yy=power;
    }else{
     if(!candidate)scan=1;
     candidate=winner;
    }
   }else candidate=0;
  }
  micPower=xx;direct=quality;

  const int ratio=m>256?int(std::min(2048u,e*16u/((m>>6)+1))):2048;
  if(m>2048&&ratio<960&&quality>.18f){
   if(learn<64)++learn;
   if(ratio<baseline)baseline-=(baseline-ratio+3)>>2;
   else if(!hold)baseline+=(ratio-baseline+63)>>6;
  }
  confidence+=(int(quality*256)-confidence)>>2;

  if(quality>.32f&&xx>5000&&peak*peak*48<xx&&xx<yy/4)
   compressed=6;
  else if(compressed)--compressed;

  const bool excess=e>260&&ratio>std::max(15,baseline*4+4);
  if(xx>175&&quality<.20f&&(xx>yy/6||(confidence<70&&xx>yy/24)))
   hold=30;
  else if(learn>=10&&excess&&xx>200&&quality<.993f&&
           (confidence<130||xx>yy/24||baseline<58))
   hold=std::max(hold,14);
  else if(hold)--hold;

  const bool playbackDominates=xx<yy/7;
  adaptOk=quality>.44f||(!hold&&quality>.09f)||playbackDominates||(!anchor&&xx<yy);
  rateShift=hold>14?2:(learn>=24&&ratio<170?1:0);
  target=256;
  if(yy>400||m>660){
   if(!hold){
    if(quality>.30f||ratio<240||confidence>96)target=34;
    else if(quality>.14f||ratio<540||confidence>48)target=68;
    else target=134;
   }else if(playbackDominates&&(quality>.27f||confidence>72)){
    target=baseline>58&&hold<=14?94:252;
   }
   if(compressed&&xx<yy/5&&quality>.12f)target=std::min(target,hold>14?116:44);
  }
 }

 __attribute__((optimize("O3"))) int process(int mic,int reference){
  const unsigned p=(pos-lag)&mask;
  const int r=history[p],old=history[(p-taps)&mask];
  energy+=r*r-old*old;
  history[pos]=saturate(reference)>>5;
  if(abs(reference)>=96)tail=mask+1;else if(tail)--tail;
  int sum=0;
  if(energy>0){
   const int split=std::min(int(p)+1,taps);
   for(int i=0;i<split;++i)sum+=w[i]*history[p-i];
   for(int i=split;i<taps;++i)sum+=w[i]*history[p+mask+1-i];
  }
  const int out=saturate(sum>>7),err=saturate(mic-out);
  const int a=err>>5,b=out>>5;
  errorPower+=a*a;modelPower+=b*b;

  if(adaptOk&&!(pos&3)&&energy>8192){
   const int factor=clamp((err*32768)/((energy+131072)>>(4-rateShift)),-65536,65536);
   if(factor)for(int i=0;i<taps;++i){
    const int change=(factor*history[(p-i)&mask]+8192)>>14;
    w[i]=int16_t(clamp(w[i]+change,-4096,4096));
   }
  }
  atten+=target>atten?((target-atten+15)>>4):-((atten-target+63)>>6);
  pos=(pos+1)&mask;
  return (err*atten)>>8;
 }
};

struct Packet { uint32_t sequence; uint8_t bytes[frameBytes]; };
template<unsigned N> struct Queue {
 Packet packets[N]{};
 unsigned head=0,count=0;
 bool put(uint32_t seq,const uint8_t* frame){
  bool room=count<N;
  if(!room){head=(head+1)%N;--count;}
  auto& p=packets[(head+count)%N];
  p.sequence=seq;memcpy(p.bytes,frame,frameBytes);++count;
  return room;
 }
 bool get(uint32_t& seq,uint8_t* frame){
  if(!count)return false;
  seq=packets[head].sequence;memcpy(frame,packets[head].bytes,frameBytes);
  head=(head+1)%N;--count;return true;
 }
};

constexpr uint32_t callBase=0x57000000u;
constexpr uint8_t mode30=0x57;
struct Link {
 Queue<6> rx;
 Queue<2> tx;
 bool seen=false,running=false,capable=false,compact=false;
 uint32_t last=0;
 unsigned depth=3,penalty=0,steady=0,gaps=0,wait=0,pressure=0;
 void glitch(unsigned cost=1){
  penalty=std::min(100u,penalty+12*cost);
  steady=0;
  pressure=std::min(4u,pressure+cost);
  if(capable&&pressure>=3)compact=true;
 }
 bool receive(uint32_t seq,const uint8_t* frame){
  if(!frame||(seen&&int32_t(seq-last)<=0))return false;
  const bool tagged=(seq&0xff000000u)==callBase;
  const bool longer=frame[3]==mode30&&(seen?capable:tagged)&&frame[2]<=88;
  if(!longer&&!Dvi::valid(frame))return false;
  if(!seen)capable=tagged;
  if(longer)compact=true;
  if(seen&&seq!=last+1)glitch(std::min(3u,seq-last-1));
  last=seq;seen=true;
  if(!rx.put(seq,frame))glitch();
  return true;
 }
 bool next(uint8_t* frame){
  if(!running){
   if(!rx.count){
    if(gaps)glitch();
    return false;
   }

   const bool longer=rx.packets[rx.head].bytes[3]==mode30;
   const unsigned target=longer?(depth*2+2)/3:depth;
   if(rx.count<target&&wait++<3)return false;
   running=true;wait=0;
  }
  uint32_t ignored;
  if(!rx.get(ignored,frame)){
   glitch();

   if(++gaps==1)depth=std::min(depth+1,5u);
   else running=false;
   return false;
  }
  gaps=0;
  if(++steady%50==0&&pressure)--pressure;
  if(steady>=500){depth=std::max(2u,depth-1);steady=0;}
  if(penalty)--penalty;
  return true;
 }
};

struct CallFrames {
 unsigned inAt=0,outAt=0;
 uint32_t sequence=callBase;
 bool slowIn=false,slowOut=false;
 int prior=0;
 int16_t history[9]{};
 void beginInput(uint8_t* data,bool have,Dvi& decoder,CallSpeaker& speaker){
  const bool old=slowIn;
  slowIn=have&&data[3]==mode30;
  const int pcm=decoder.pcm,index=decoder.index;
  if(have){
   data[3]=0;
   decoder.load(data);
   prior=decoder.pcm;
  }
  speaker.begin(have,old==slowIn&&decoder.pcm==pcm&&decoder.index==index);
 }
 int read(const uint8_t* data,Dvi& decoder,unsigned i){
  if(!slowIn)return decoder.decode(data,i);

  const unsigned phase=i%3;
  if(phase==2)return prior;
  const int before=prior;
  prior=decoder.decode(data,2*(i/3)+phase);
  return phase?(before*2+prior)/3:(before+prior*2)/3;
 }
 void write(uint8_t* data,Dvi& encoder,unsigned i,int sample){
  if(!slowOut){encoder.encode(data,i,sample);return;}

  for(unsigned n=8;n;--n)history[n]=history[n-1];
  history[0]=int16_t(sample);
  if(i%3!=2)return;
  constexpr int k[]={1,2,-12,-3,101,145,42,-18,-2};
  int a=128,b=128;
  for(unsigned n=0;n<9;++n){a+=k[n]*history[n];b+=k[n]*history[8-n];}
  encoder.encode(data,2*(i/3),saturate(a>>8));
  encoder.encode(data,2*(i/3)+1,saturate(b>>8));
 }
 bool advance(){
  inAt+=quantum;outAt+=quantum;
  if(inAt==(slowIn?960u:samples))inAt=0;
  if(outAt!=(slowOut?960u:samples))return false;
  outAt=0;return true;
 }
 void publish(Link& link,uint8_t* data,Dvi& encoder,bool privateFrame){
  if(privateFrame){

   memset(data,0,frameBytes);encoder={};memset(history,0,sizeof history);
  }
  if(slowOut)data[3]=mode30;
  if(!link.tx.put(++sequence,data))link.glitch();
 }
};

struct Duplex {
 Link* link=nullptr;
 Echo* echo=nullptr;
 Duplex()=default;
 Duplex(const Duplex&)=delete;
 Duplex& operator=(const Duplex&)=delete;
 bool allocate(){
  if(link||echo)return false;
  link=new(std::nothrow) Link{};
  if(pocketboard::classic())return link!=nullptr;
  if(link)echo=new(std::nothrow) Echo{};
  return echo!=nullptr;
 }
 ~Duplex(){

  if(link){wipe(link,sizeof *link);delete link;}
  if(echo){wipe(echo,sizeof *echo);delete echo;}
 }
};
}

namespace {
inline const uint8_t* secret(){return vault50::key();}
inline bool randomBytes(void* p,size_t n){esp_fill_random(p,n);return true;}

struct Header {
 uint8_t magic[8];
 uint32_t file;
 uint8_t salt[16];
 bool valid(uint32_t id)const{return id&&file==id&&!memcmp(magic,"PCKV50SD",8);}
};
struct Stored { uint8_t iv[12],cipher[frameBytes],tag[16]; };
static_assert(sizeof(Header)==28&&sizeof(Stored)==352,"audio record layout");
bool derive(uint8_t* dst,const Header& h){
 const auto key=secret();if(!key)return false;

 const uint32_t scope=h.valid(h.file)?hosts915::scope():0;
 const auto* data=reinterpret_cast<const uint8_t*>(&h);
 uint8_t scoped[sizeof h+sizeof scope];
 size_t bytes=sizeof h;
 if(scope){
  memcpy(scoped,&h,sizeof h);memcpy(scoped+sizeof h,&scope,sizeof scope);
  data=scoped;bytes=sizeof scoped;
 }
 const auto* md=mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
 return md && !mbedtls_md_hmac(md,key,32,data,bytes,dst);
}
bool cryptFrame(bool enc,const uint8_t* key,uint32_t number,Stored& rec,const uint8_t* src,uint8_t* dst){
 if(enc&&!randomBytes(rec.iv,sizeof rec.iv))return false;
 const auto *aad=reinterpret_cast<const uint8_t*>(&number);
 mbedtls_gcm_context ctx;mbedtls_gcm_init(&ctx);
 int rc=mbedtls_gcm_setkey(&ctx,MBEDTLS_CIPHER_ID_AES,key,256);
 if(!rc)rc=enc?mbedtls_gcm_crypt_and_tag(&ctx,MBEDTLS_GCM_ENCRYPT,frameBytes,rec.iv,12,
       aad,sizeof number,src,dst,sizeof rec.tag,rec.tag)
    :mbedtls_gcm_auth_decrypt(&ctx,frameBytes,rec.iv,12,aad,sizeof number,rec.tag,sizeof rec.tag,src,dst);
 mbedtls_gcm_free(&ctx);return !rc;
}

static void path(char (&s)[64],uint32_t id,const char* ext="PV5"){
 const uint32_t scope=hosts915::scope();
 if(scope)snprintf(s,sizeof s,POCKET_MOUNT "/Pocket/Voice/%08lx/%08lx.%s",(unsigned long)scope,(unsigned long)id,ext);
 else snprintf(s,sizeof s,POCKET_MOUNT "/Pocket/Voice/%08lx.%s",(unsigned long)id,ext);
}
bool ensureDir(const char* name){
 struct stat st{};
 if(!stat(name,&st))return S_ISDIR(st.st_mode);
 return errno==ENOENT&&(!mkdir(name,0700)||errno==EEXIST);
}
static bool ensureVoiceDir(){
 if(!ensureDir(POCKET_MOUNT "/Pocket")||!ensureDir(POCKET_MOUNT "/Pocket/Voice"))return false;
 const uint32_t scope=hosts915::scope();
 if(!scope)return true;
 char name[sizeof(POCKET_MOUNT "/Pocket/Voice/00000000")];
 snprintf(name,sizeof name,POCKET_MOUNT "/Pocket/Voice/%08lx",(unsigned long)scope);
 return ensureDir(name);
}
bool length(FILE* file,uint32_t& count){
 if(fseek(file,0,SEEK_END))return false;
 const long length=ftell(file);
 if(length<long(sizeof(Header))||length>long(sizeof(Header)+maxFrames*sizeof(Stored)))return false;
 const size_t body=length-sizeof(Header);
 count=body/sizeof(Stored);
 return !(body%sizeof(Stored));
}
bool header(FILE* file,uint32_t id,Header& h){
 return fread(&h,1,sizeof h,file)==sizeof h&&h.valid(id);
}

constexpr unsigned buttonFrames=25;
static_assert(buttonFrames*20==500,"button guard");
constexpr unsigned capturedFrames(unsigned packets){
 return packets>buttonFrames?packets-buttonFrames:0;
}
constexpr unsigned keptFrames(unsigned recorded){
 if(recorded>=maxFrames)return maxFrames;
 if(recorded<6)return 0;
 return recorded-std::min(buttonFrames,(2*recorded+1)/3);
}
struct Tape {
 FILE* file=nullptr;
 uint32_t cursor=0,total=0;
 uint8_t key[32]{};
 bool close(){
  wipe(key,sizeof key);if(!file)return true;
  FILE* old=file;file=nullptr;return !fclose(old);
 }
 ~Tape(){close();}
 bool open(uint32_t id,bool append,uint32_t offset=0){
  if(!id||!present()||!secret()||offset>=maxFrames*frameBytes)return false;
  char name[64];path(name,id);Header h{};
  if(append&&!offset){
   if(!ensureVoiceDir())return false;

   if(FILE* test=fopen(name,"rb")){
    const bool ours=header(test,id,h);fclose(test);if(!ours)return false;
   }else if(errno!=ENOENT)return false;
   memcpy(h.magic,"PCKV50SD",8);h.file=id;
   if(!randomBytes(h.salt,sizeof h.salt)||!derive(key,h))return false;
   file=fopen(name,"wb");
   return file&&fwrite(&h,1,sizeof h,file)==sizeof h;
  }
  file=fopen(name,append?"r+b":"rb");
  if(!file||!header(file,id,h)||!length(file,total)||!derive(key,h))return false;
  cursor=offset/frameBytes;
  if(append)return total==cursor&&!(offset%frameBytes);
  return cursor<total&&!fseek(file,sizeof(Header)+cursor*sizeof(Stored),SEEK_SET);
 }

 bool finishCapture(){
  const unsigned keep=keptFrames(cursor);
  if(!file||!keep||cursor>maxFrames||fflush(file))return false;
  if(keep<cursor){
   const long end=long(sizeof(Header)+keep*sizeof(Stored));
   if(fseek(file,end,SEEK_SET)||ftruncate(fileno(file),end))return false;
   cursor=keep;
  }
  return fsync(fileno(file))==0;
 }
 bool put(const uint8_t* p){
  if(cursor>=maxFrames||!Dvi::valid(p))return false;
  Stored r;
  if(!cryptFrame(true,key,cursor,r,p,r.cipher)||fwrite(&r,1,sizeof r,file)!=sizeof r)return false;
  ++cursor;return true;
 }
 bool get(uint8_t* p){
  Stored r;
  if(cursor>=total||fread(&r,1,sizeof r,file)!=sizeof r||!cryptFrame(false,key,cursor,r,r.cipher,p)||!Dvi::valid(p)){
   wipe(p,frameBytes);return false;
  }
  ++cursor;return true;
 }
};
}
#include "MemoDisk.inc"
bool present(){
 return storage::mounted()&&storage::ready();
}
uint32_t size(uint32_t id){
 if(!id||!present()||!secret())return 0;
 char name[64];path(name,id);Header h{};uint32_t n=0;
 FILE* f=fopen(name,"rb");if(!f)return 0;
 bool ok=header(f,id,h)&&length(f,n);
 fclose(f);return ok?n*frameBytes:0;
}
void remove(uint32_t id){
 if(!id||!present())return;
 char name[64];path(name,id);Header h{};
 FILE* test=fopen(name,"rb");if(!test)return;
 bool ours=header(test,id,h);fclose(test);if(ours)unlink(name);
}
bool read(uint32_t id,uint32_t offset,uint8_t* dst,size_t n){
 if(!dst||!n||offset>=maxFrames*frameBytes||n>maxFrames*frameBytes-offset)return false;
 Tape tape;
 if(!tape.open(id,false,offset)||offset+n>tape.total*frameBytes)return false;
 uint8_t temp[frameBytes];
 for(size_t done=0;done<n;){
  if(!tape.get(temp)){wipe(dst,done);return false;}
  const size_t skip=(offset+done)%frameBytes, amount=std::min(n-done,frameBytes-skip);
  memcpy(dst+done,temp+skip,amount);done+=amount;
 }
 wipe(temp,sizeof temp);return tape.close();
}
bool write(uint32_t id,uint32_t offset,const uint8_t* src,size_t n){
 if(!src||!n||offset>=maxFrames*frameBytes||n>maxFrames*frameBytes-offset||n%frameBytes||offset%frameBytes)return false;
 for(size_t at=0;at<n;at+=frameBytes)if(!Dvi::valid(src+at))return false;
 Tape tape;if(!tape.open(id,true,offset))return false;
 for(size_t at=0;at<n;at+=frameBytes)if(!tape.put(src+at))return false;
 return tape.close();
}

struct DownloadWriter::State {
 Tape tape;
 Header expected{};
 const uint32_t scope=hosts915::scope();
 char temp[64]{};
 bool open(uint32_t id){
  if(!ensureVoiceDir())return false;
  char name[64];path(name,id);
  struct stat st{};
  if(!stat(name,&st)||errno!=ENOENT)return false;
  expected.file=id;
  memcpy(expected.magic,"PCKV50SD",8);
  if(!randomBytes(expected.salt,sizeof expected.salt)||!derive(tape.key,expected))return false;
  for(unsigned i=0;i<4;i++){
   uint32_t nonce;
   if(!randomBytes(&nonce,sizeof nonce))return false;
   path(name,nonce,"DL5");

   tape.file=fopen(name,"wbx");
   if(!tape.file){if(errno==EEXIST)continue;return false;}
   if(fwrite(&expected,1,sizeof expected,tape.file)!=sizeof expected){
    tape.close();unlink(name);return false;
   }
   strcpy(temp,name);
   return true;
  }
  return false;
 }
 bool ours()const{
  if(!*temp||!present())return false;
  FILE* f=fopen(temp,"rb");if(!f)return false;
  Header h{};
  bool ok=header(f,expected.file,h)&&!memcmp(&h,&expected,sizeof h);
  fclose(f);return ok;
 }
 bool publish(){
  if(fflush(tape.file)||fsync(fileno(tape.file))||!tape.close()||!ours())return false;
  char name[64];path(name,expected.file);
  struct stat st{};
  if(stat(temp,&st)||st.st_size!=long(sizeof(Header)+tape.cursor*sizeof(Stored)))return false;

  if(!stat(name,&st)||errno!=ENOENT||rename(temp,name))return false;
  *temp=0;return true;
 }
 ~State(){
  tape.close();
  if(ours())unlink(temp);
 }
};
DownloadWriter::~DownloadWriter(){cancel();}
void DownloadWriter::cancel(){delete state;state=nullptr;}
bool DownloadWriter::append(uint32_t id,uint32_t offset,const uint8_t* src,size_t bytes,bool final){
 const auto fail=[this](){cancel();return false;};
 if(!id||!src||!bytes||offset>=maxFrames*frameBytes||offset%frameBytes||
    bytes%frameBytes||bytes>maxFrames*frameBytes-offset||!present()||!secret())return fail();
 if(!state){
  if(offset)return false;
  state=new(std::nothrow) State{};
  if(!state||!state->open(id))return fail();
 }
 if(state->scope!=hosts915::scope()||state->expected.file!=id||offset!=state->tape.cursor*frameBytes)return fail();
 for(size_t at=0;at<bytes;at+=frameBytes)if(!state->tape.put(src+at))return fail();
 if(!final)return true;
 const bool ok=state->publish();
 cancel();return ok;
}

namespace {

constexpr int wave(unsigned phase){
 const int x=phase&32767;
 const int u=(x*(32768-x))>>15;
 const int v=u-((u*(8192-u)*7)>>18);
 return (phase&32768)?-v:v;
}
constexpr int osc(unsigned t,unsigned hz){return wave(t*((65536*hz+rate/2)/rate));}
constexpr int note(unsigned t,unsigned when,unsigned length,unsigned hz,int gain,unsigned flavor=0){
 if(t<when*32||t>=(when+length)*32)return 0;
 unsigned at=t-when*32,left=length*32-at;
 int edge=at<160?int(at*256/160):left<640?int(left*256/640):256;
 int body=osc(at,hz);
 if(flavor==1)body+=(osc(at,hz*2)*3+osc(at,hz*3))>>3;
 else if(flavor==2)body+=(osc(at,hz*2+3)+osc(at,hz+2))>>2;
 int env=64+int(192*left/(length*32));
 return (((body*edge)>>8)*env>>8)*gain>>8;
}
constexpr int chirp(unsigned t,unsigned sound){
 return sound==0?note(t,0,144,880,112,2)+note(t,72,188,1320,112,2):
        sound==1?note(t,0,84,1319,153,1)+note(t,65,112,1760,145,1)+note(t,156,108,2093,90):
                 note(t,0,148,698,148,2)+note(t,66,191,1047,123);
}
struct Accent {
 int16_t pcm[notificationSamples]{};
 constexpr Accent(unsigned n){for(unsigned i=0;i<4320;++i)pcm[i]=int16_t(chirp(i*2,n));}
};
constexpr Accent accents[]={Accent(0),Accent(1),Accent(2)};
#include "Ringtones54.inc"

constexpr int expandCue(uint8_t code){
 const unsigned u=code^255;
 const int magnitude=int((132+8*(u&15))<<((u>>4)&7))-132;
 return (u&128)?-magnitude:magnitude;
}
template<size_t N> inline int cueSample(const uint8_t (&clip)[N],unsigned t){
 static_assert(rate==32000);
 const unsigned i=t>>1;
 if(i>=N)return 0;
 int a=expandCue(clip[i]);
 return (t&1)?(a+(i+1<N?expandCue(clip[i+1]):0))/2:a;
}
int ring(unsigned t,unsigned sound){
 t%=rate*4;
 switch(sound){

  case 0:return t<sizeof classicCue?expandCue(classicCue[t])/2:0;
  case 1:return cueSample(auroraCue,t);
  case 2:return cueSample(signalCue,t);
  default:return 0;
 }
}
int ringback(unsigned t){
 t%=rate*6;
 if(t>=rate*2)return 0;
 const int gain=std::min<unsigned>(256,std::min(t,rate*2-t));
 return (osc(t,440)+osc(t,480))*gain/512;
}

std::atomic<Mode> current{Mode::Idle};
std::atomic<bool> halt{false},muted{false};
std::atomic<uint32_t> privacyEpoch{0};
std::atomic<unsigned> gain{70},meter{0},duration{0};
portMUX_TYPE guard=portMUX_INITIALIZER_UNLOCKED;
Link* wire=nullptr;
constexpr i2s_port_t port=I2S_NUM_1;
#include "ClassicAudio.inc"
ClassicAudio classicBus;
bool reg(uint8_t address,uint8_t value){
 if(!pocketboard::adv())return false;
 for(int i=0;i<3;++i)if(M5.In_I2C.writeRegister8(0x18,address,value,100000))return true;
 return false;
}
void quiet(){
 reg(0x32,0x00);reg(0x31,0x60);reg(0x09,0x4c);
}
void relinquish(){
 if(pocketboard::classic()){classicBus.close();return;}

 quiet();reg(0x0a,0x4c);reg(0x0e,0x6a);reg(0x01,0xb5);
 i2s_driver_uninstall(port);
}
bool own(bool capture,unsigned sampleRate=rate,unsigned frames=quantum){
 if(M5.Speaker.isRunning()){
  M5.Speaker.setVolume(0);
  if(pocketboard::adv()){reg(0x32,0);delay(8);quiet();}
  M5.Speaker.end();
 }
 if(M5.Mic.isRunning())M5.Mic.end();
 if(halt.load())return false;
 if(pocketboard::classic())return classicBus.open(capture,sampleRate,frames);

 i2s_config_t c{};
 c.mode=i2s_mode_t(I2S_MODE_MASTER|I2S_MODE_TX|(capture?I2S_MODE_RX:0));
 c.sample_rate=sampleRate;c.bits_per_sample=I2S_BITS_PER_SAMPLE_16BIT;
 c.channel_format=I2S_CHANNEL_FMT_RIGHT_LEFT;c.communication_format=I2S_COMM_FORMAT_STAND_I2S;
 c.dma_buf_count=3;c.dma_buf_len=frames;c.tx_desc_auto_clear=true;
 i2s_pin_config_t pins{-1,41,43,42,capture?46:-1};
 if(i2s_driver_install(port,&c,0,nullptr)!=ESP_OK)return false;
 if(i2s_set_pin(port,&pins)!=ESP_OK||i2s_zero_dma_buffer(port)!=ESP_OK){i2s_driver_uninstall(port);return false;}
 delay(8);

 bool ok=reg(0x00,0x80)&&reg(0x01,capture?0xbf:0xb5)&&reg(0x02,0x18)&&
  reg(0x03,0x10)&&reg(0x04,0x10)&&reg(0x05,0x00)&&reg(0x06,0x03)&&
  reg(0x07,0x00)&&reg(0x08,0xff)&&reg(0x09,0x4c)&&reg(0x0a,capture?0x0c:0x4c)&&
  reg(0x31,0x60)&&reg(0x32,0)&&reg(0x0d,0x01)&&reg(0x12,0x00)&&reg(0x13,0x10)&&reg(0x37,0x18);

 if(capture)ok=ok&&reg(0x0e,0x02)&&reg(0x14,0x17)&&reg(0x17,0xbf)&&reg(0x1c,0x6a);
 delay(24);
 if(!halt&&ok&&reg(0x0d,0x01)&&reg(0x09,0x0c)&&reg(0x31,0x00)){
  delay(3);
  if(reg(0x32,0xbf)){delay(18);return true;}
 }
 relinquish();return false;
}
struct Media {

 uint8_t data[10][frameBytes];
 std::atomic<unsigned> produced{0},consumed{0};
 std::atomic<bool> finish{false},done{false},failed{false},eof{false};
 bool capture;

 std::atomic<bool> signaling{false};
 std::atomic<TaskHandle_t> waiter{nullptr};
 uint32_t id;
 memoIO::Live* memo=nullptr;
 bool full()const{return produced.load()-consumed.load()==10;}
 bool empty()const{return produced.load()==consumed.load();}
 uint8_t* input(){return data[produced.load()%10];}
 uint8_t* output(){return data[consumed.load()%10];}
 void waitForChange(){

  waiter.store(xTaskGetCurrentTaskHandle());
  if(!finish.load()&&(capture?empty():full()))
   ulTaskNotifyTake(pdTRUE,pdMS_TO_TICKS(40));
  waiter.store(nullptr);
 }
 void signal(){
  signaling.store(true);
  if(auto task=waiter.load())xTaskNotifyGive(task);
  signaling.store(false);
 }
 void submit(){++produced;signal();}
 void release(){++consumed;signal();}
 void stop(){finish.store(true);signal();}

 bool runMemo(){
  memoIO::MemoFile f;
  auto& live=*memo;
  const bool fresh=capture&&!live.seed.revision;
  bool ok=fresh?f.create(live.seed):f.reopen(live.seed,live.offset,capture);
  if(capture){
   while(ok){
    if(!empty()){
     ok=f.append(output());++consumed;
     if(ok)live.cursor.store(f.cursor);
    }else if(finish){
     if(empty())break;
    }else waitForChange();
   }
   if(f.file&&ok)ok=f.finalize(live.seed);
   if(!f.close())ok=false;

   if(fresh&&ok&&!f.cursor)f.edit(live.seed,true);
  }else{
   while(ok&&!finish&&f.cursor<f.end){
    if(!full()){
     ok=f.readFrame(input());if(ok)++produced;
    }else waitForChange();
   }
   eof=true;
   if(!f.close())ok=false;
  }
  return ok;
 }
 static void io(void* arg){
  Media& m=*static_cast<Media*>(arg);
  if(m.memo){
   if(!m.runMemo())m.failed=true;
  }else{
  Tape tape;
  bool ok=tape.open(m.id,m.capture);
  if(m.capture){
   while(ok){
    if(!m.empty()){
     ok=tape.put(m.output());++m.consumed;
    }else if(m.finish){

     if(m.empty())break;
    }else m.waitForChange();
   }
   ok=ok&&!m.failed&&tape.finishCapture();
  }else{
   while(ok&&!m.finish&&tape.cursor<tape.total){
    if(!m.full()){
     ok=tape.get(m.input());if(ok)++m.produced;
    }else m.waitForChange();
   }
   m.eof=true;
  }
  ok=tape.close()&&ok;
  if(!ok)m.failed=true;
  }

  while(m.signaling.load())delay(1);
  m.done=true;
  vTaskDelete(nullptr);
 }
};

static __attribute__((noinline)) bool sendMemo(const int16_t* src,unsigned speed,unsigned& at){
 int16_t out[2*((4*quantum+2)/3)];
 size_t used=0,bytes=0;
 for(;at<quantum*4;at+=speed){
  unsigned i=at/4,f=at%4;
  int left=src[2*i],right=src[2*std::min(i+1,quantum-1)];
  int16_t sample=int16_t(left+(right-left)*int(f)/4);
  out[used++]=sample;out[used++]=sample;
 }
 at-=quantum*4;
 const bool ok=i2s_write(port,out,used*sizeof(int16_t),&bytes,pdMS_TO_TICKS(35))==ESP_OK&&bytes==used*sizeof(int16_t);
 wipe(out,used*sizeof(int16_t));return ok;
}
struct Session {
 unsigned scaleAt=0;
 Mode mode;unsigned sound;
 Duplex duplex;
 Media* media=nullptr;
 int16_t stereo[quantum*2]{},mic[quantum]{};
 uint8_t send[frameBytes]{},receive[frameBytes]{};
 Dvi encoder,decoder;
 Clean clean;
 Playback playback;
 CallSpeaker speaker;
 CallFrames live;
 int previous=0,volume=0;
 bool have=false;
 unsigned packet=0,phase=0;
 uint32_t epoch=0;
 bool step(){
  const bool capture=mode==Mode::Call||mode==Mode::Record;
  const bool classic=pocketboard::classic();
  const bool readMic=capture&&(!classic||mode==Mode::Record||!muted.load());
  if(classic&&mode==Mode::Call&&readMic!=(classicBus.direction==ClassicAudio::Talk)){

   if(!classicBus.open(readMic,rate,quantum))return false;
   clean={};speaker={};have=false;volume=0;
   memset(mic,0,sizeof mic);
  }
  const bool keep=mode!=Mode::Record||packet>=buttonFrames;
  const unsigned first=phase*quantum;
  const unsigned t=packet*samples+first;
  if(media&&media->failed)return false;
  if(duplex.link){
   if(!live.inAt||!live.outAt){
    portENTER_CRITICAL(&guard);
    if(!live.inAt)have=duplex.link->next(receive);
    if(!live.outAt)live.slowOut=duplex.link->compact;
    const bool low=PocketAudio::Monitor::linkLow(duplex.link->seen,
                         duplex.link->rx.count,duplex.link->tx.count);
    portEXIT_CRITICAL(&guard);
    if(low)PocketAudio::monitor.low(uint32_t(esp_timer_get_time()));
    if(!live.inAt)live.beginInput(receive,have,decoder,speaker);
    if(!live.outAt){epoch=privacyEpoch.load();encoder.begin(send);}
   }
  }else if(!phase){
   if(mode==Mode::Play){
    if(media->empty()){
     if(media->eof)return false;
     have=false;
    }else{
     memcpy(receive,media->output(),frameBytes);media->release();have=true;
    }
    if(have&&!decoder.load(receive))return false;
   }
   if(capture&&keep)encoder.begin(send);
  }
  size_t n=0;
  if(readMic&&classic){
   if(i2s_read(I2S_NUM_0,mic,sizeof mic,&n,pdMS_TO_TICKS(35))!=ESP_OK||n!=sizeof mic)return false;
  }else if(readMic){
   if(i2s_read(port,stereo,sizeof stereo,&n,pdMS_TO_TICKS(35))!=ESP_OK||n!=sizeof stereo)return false;

   unsigned left=0,right=0;
   for(unsigned i=0;i<quantum;i++){left+=abs(int(stereo[i*2]));right+=abs(int(stereo[i*2+1]));}
   for(unsigned i=0;i<quantum;i++)mic[i]=stereo[2*i+(right>left)];
   if(duplex.echo){

    for(auto& x:mic)x=saturate(clean.highpass(x));
    duplex.echo->align(mic);
   }
  }
  int peak=0;
  const int target=gain.load()*256/100;
  const bool silent=muted.load()||(capture&&!readMic);
  for(unsigned i=0;i<quantum;++i){
   int v=0;
   switch(mode){
    case Mode::Call:
     v=speaker.process(have?live.read(receive,decoder,live.inAt+i):0);
     break;
    case Mode::Play:
     v=have?decoder.decode(receive,first+i):previous*31/32;
     if(have&&first+i<16)v=(previous*3+v)/4;
     break;
    case Mode::Chirp:v=chirp(t+i,sound);break;
    case Mode::Ring:v=ring(t+i,sound);break;
    case Mode::Ringback:v=ringback(t+i);break;
    default:break;
   }
   previous=v;
   if(mode==Mode::Play)v=playback.process(v);
   volume+=(volume<target)-(volume>target);
   int out=saturate(v*volume/256);
   stereo[2*i]=stereo[2*i+1]=out;
   if(readMic){
    if(duplex.echo)mic[i]=saturate(clean.level(duplex.echo->process(mic[i],out)));
    else mic[i]=saturate(clean.process(mic[i],true));
   }else peak=std::max(peak,abs(out));
  }

  if(duplex.echo)duplex.echo->finish(mic);
  if(capture&&keep){
   for(unsigned i=0;i<quantum;++i){
     int sample=mic[i];
     if(silent)sample=0;

     unsigned at=mode==Mode::Record?t+i-buttonFrames*samples:t+i;
     if(at<320)sample=sample*int(at)/320;
     peak=std::max(peak,abs(sample));
     if(duplex.link)live.write(send,encoder,live.outAt+i,sample);
     else encoder.encode(send,first+i,sample);
   }
  }
  if(mode==Mode::Play&&media->memo&&media->memo->quarters!=4){
   if(!sendMemo(stereo,media->memo->quarters,scaleAt))return false;
  }else if(!(classic&&readMic)){
   if(i2s_write(port,stereo,sizeof stereo,&n,pdMS_TO_TICKS(35))!=ESP_OK||n!=sizeof stereo)return false;
  }
  meter.store(std::max(activity(peak),meter.load()*15/16));
  if(duplex.link&&live.advance()){
   portENTER_CRITICAL(&guard);
   live.publish(*duplex.link,send,encoder,muted.load()||silent||epoch!=privacyEpoch.load());
   portEXIT_CRITICAL(&guard);
  }
  if(++phase<samples/quantum)return true;
  phase=0;
  if(mode==Mode::Record&&keep){
   if(media->full()){media->failed=true;return false;}
   memcpy(media->input(),send,frameBytes);media->submit();
  }
  if(media&&PocketAudio::Monitor::mediaLow(media->capture,
     media->produced.load()-media->consumed.load(),media->eof.load()))
   PocketAudio::monitor.low(uint32_t(esp_timer_get_time()));
  if(mode!=Mode::Play||have)++packet;
  const unsigned elapsedFrames=mode==Mode::Record?capturedFrames(packet):packet;
  duration.store(elapsedFrames*20);
  if(media&&media->memo){
   const unsigned at=media->memo->offset+elapsedFrames;
   if(mode==Mode::Play)media->memo->cursor.store(at);
   return mode!=Mode::Record||at<memoIO::limit;
  }
  return (mode!=Mode::Record||elapsedFrames<maxFrames)&&(mode!=Mode::Chirp||packet<14);
 }
 ~Session(){
  if(media){wipe(media,sizeof *media);delete media;}
  wipe(send,sizeof send);wipe(receive,sizeof receive);wipe(stereo,sizeof stereo);wipe(mic,sizeof mic);
 }
 static void run(void* p){
  auto* s=static_cast<Session*>(p);
  bool storageStarted=false;
  if(s->media){
   const int core=(PocketScheduler::load.read()&PocketScheduler::Load::media)?0:1;
   storageStarted=xTaskCreatePinnedToCore(Media::io,"Voice SD",5632,s->media,3,nullptr,core)==pdPASS;
   if(!storageStarted)s->media->failed=true;
  }
  const bool opened=(!s->media||storageStarted)&&own(s->mode==Mode::Record||
                    (s->mode==Mode::Call&&!pocketboard::classic()));
  if(opened){
   PocketAudio::monitor.lease(true);
   while(!halt&&s->step()){}

   if(!halt&&s->mode==Mode::Play)delay(15);
   if(pocketboard::adv()){reg(0x32,0);delay(6);}
   relinquish();
   PocketAudio::monitor.lease(false);
  }
  if(storageStarted){
   s->media->stop();
   while(!s->media->done)delay(1);
   if(!s->media->memo&&s->media->capture&&(!opened||!s->packet||s->media->failed))remove(s->media->id);
  }
  if(s->media&&s->media->memo){
   auto& m=*s->media;
   const bool shortRun=!halt&&(m.capture?m.memo->cursor.load()<memoIO::limit:m.memo->cursor.load()<m.memo->seed.end());
   m.memo->fault=!opened||!storageStarted||m.failed||shortRun;
  }
  portENTER_CRITICAL(&guard);wire=nullptr;portEXIT_CRITICAL(&guard);
  delete s;
  meter=0;current=Mode::Idle;
  vTaskDelete(nullptr);
 }
};
}

const int16_t* notification(unsigned sound){return sound<3?accents[sound].pcm:nullptr;}
bool active(){return current.load()!=Mode::Idle;}
static bool borrowedBus=false;
bool borrowed(){return borrowedBus;}
void giveBack(){
 if(!borrowedBus)return;
 relinquish();borrowedBus=false;
}
bool borrow(bool mic){
 if(active()||borrowedBus||!pocketboard::supported())return false;
 halt=false;

 borrowedBus=own(mic,mic?32000:24000,mic?256:80);
 return borrowedBus;
}
Mode mode(){return current.load();}
void volume(unsigned v){gain.store(std::min(100u,v));}
void mute(bool m){

 portENTER_CRITICAL(&guard);
 if(muted.exchange(m)!=m)++privacyEpoch;
 if(m&&wire)wire->tx.count=0;
 portEXIT_CRITICAL(&guard);
}
uint16_t level(){return uint16_t(meter.load());}
uint32_t elapsed(){return duration.load();}
bool unstable(){
 portENTER_CRITICAL(&guard);bool bad=wire&&wire->penalty>=32;portEXIT_CRITICAL(&guard);
 return bad;
}
bool pop(uint32_t& seq,uint8_t* frame){
 if(!frame)return false;
 portENTER_CRITICAL(&guard);
 bool ok=wire&&wire->tx.get(seq,frame);
 portEXIT_CRITICAL(&guard);return ok;
}
bool push(uint32_t seq,const uint8_t* frame){
 if(!frame)return false;
 portENTER_CRITICAL(&guard);
 bool ok=wire&&wire->receive(seq,frame);
 portEXIT_CRITICAL(&guard);return ok;
}
void stop(){
 halt=true;
 while(active())delay(1);
}
static bool begin(Mode m,uint32_t id,unsigned v,unsigned sound,memoIO::Live* memo){
 if(m==Mode::Idle||unsigned(m)>unsigned(Mode::Chirp)||!pocketboard::supported())return false;
 if(active())return false;
 if((m==Mode::Ring||m==Mode::Chirp)&&(sound>2||!v))return true;
 if((m==Mode::Record||m==Mode::Play)&&(!id||!present()||!secret()))return false;
 if(!memo&&m==Mode::Play&&!size(id))return false;
 giveBack();
 if(m==Mode::Chirp&&M5.Speaker.isRunning()&&M5.Speaker.getVolume()){

  M5.Speaker.setChannelVolume(1,std::min(v,100u)*255/100);
  return M5.Speaker.playRaw(accents[sound].pcm,notificationSamples,16000,false,1,1,true);
 }
 Session* s=new(std::nothrow) Session{};
 if(!s)return false;
 s->mode=m;s->sound=sound;
 if(m==Mode::Call&&!s->duplex.allocate()){delete s;return false;}
 if(m==Mode::Record||m==Mode::Play){
  s->media=new(std::nothrow) Media{};
  if(!s->media){delete s;return false;}
  s->media->capture=m==Mode::Record;s->media->id=id;s->media->memo=memo;
 }

 duration=0;meter=0;halt=false;muted=pocketboard::classic()&&m==Mode::Call;volume(v);
 current=memo?(m==Mode::Record?Mode::MemoRecord:Mode::MemoPlay):m;
 portENTER_CRITICAL(&guard);wire=s->duplex.link;portEXIT_CRITICAL(&guard);
 if(xTaskCreatePinnedToCore(Session::run,"Voice",4096,s,7,nullptr,1)!=pdPASS){
  portENTER_CRITICAL(&guard);wire=nullptr;portEXIT_CRITICAL(&guard);
  delete s;current=Mode::Idle;return false;
 }
 return true;
}
bool start(Mode m,uint32_t id,unsigned v,unsigned sound){
 return begin(m,id,v,sound,nullptr);
}
bool memoIO::start(Live& streaming,bool capture,unsigned volume){
 if(streaming.quarters<3||streaming.quarters>8||streaming.offset>=limit||active())return false;
 streaming.fault=false;streaming.cursor=streaming.offset;
 return begin(capture?Mode::Record:Mode::Play,streaming.seed.id,volume,0,&streaming);
}
}
