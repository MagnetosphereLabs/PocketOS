#include "GameSounds.inc"
static_assert(sizeof(arcadeCues)/sizeof(*arcadeCues)==27);

bool alertPending=false;
namespace audio {
constexpr unsigned sourceHz=16000, block=192, dmaBlocks=8;
constexpr unsigned blockMs=block*1000/(3*sourceHz);
static_assert(blockMs==4&&sourceHz==16000&&block==192&&dmaBlocks==8,
 "Check PocketAudio pacing on mixer changes");

constexpr unsigned drainMs=(dmaBlocks+1)*blockMs+2;
constexpr int lastCue=49,powerCue=50,chargeCue=51,messageCue=56;
constexpr int signalCue=59,noticePreview=60,callPreview=61;

static uint8_t noticeVolume=0,callVolume=0;
constexpr bool notice(int idx){return idx>=lastCue&&idx<signalCue;}
static unsigned levelFor(int idx){
 if(idx==callPreview)return callVolume;
 if(notice(idx)||idx==noticePreview)return noticeVolume;
 return profile.volume;
}
static unsigned voiceLevel(voice50::Mode m){
 return m==voice50::Mode::Ring?callVolume:m==voice50::Mode::Chirp?noticeVolume:profile.volume;
}

static int8_t playingCue=-1;
constexpr bool messageAlert(int idx){return idx>=messageCue&&idx<messageCue+3;}
static_assert(voice50::notificationSamples*3%block==0);
constexpr bool batteryCue(int idx){return idx==powerCue||idx==lastCue;}
#include "Charge.inc"
static_assert(sizeof(chargePCM[0])/sizeof(int16_t)*3%block==0);
int queued=-1;

static uint32_t transitionAt=0;
static bool transitionCue(int index){return index==24||index==27;}
static void gameCue(int effect){
 if(!profile.volume||alertPending||notice(queued))return;
 const int next=20+effect-3;
 if(transitionCue(next))transitionAt=millis();
 else if(transitionCue(queued)&&effect!=6&&effect!=14)return;
 queued=next;
}
bool samplePending=false, started=false;
uint32_t startTime=0, minGap=0;

struct Communication {
 int8_t index=-1;
 uint32_t at=0,quiet=0;
 bool pending()const{return index>=0&&uint32_t(millis()-at)<(index==Select?500u:messageAlert(index)?1800u:105u);}
 void request(unsigned sound){
  if(sound>=3||!noticeVolume||alertPending)return;
  index=messageCue+sound;at=quiet=millis();
 }

 void navigation(){
  if(queued!=Move&&queued!=Click&&queued!=Select)return;
  int key=queued;queued=-1;
  if(pending()&&(messageAlert(index)||index==Select))return;
  index=key;at=quiet=millis();
 }
 void sending(){
  if(queued!=Select)return;
  queued=-1;
  if(pending()&&messageAlert(index))return;
  index=Select;at=quiet=millis();
 }
 void service(bool exclusive,bool saving,bool sending){
  if(index<0)return;
  uint32_t t=millis();
  if(!pending()||exclusive||alertPending||!levelFor(index)||samplePending||batteryCue(queued)){
   index=-1;return;
  }

  if(saving||(sending&&!messageAlert(index)&&t-at<180)){quiet=t;return;}
  if((messageAlert(index)&&t-at<100)||t-quiet<24||M5.Speaker.isPlaying(0)||(started&&t-startTime<minGap+drainMs))return;
  if(queued>=0&&!(messageAlert(index)&&queued<Chime))return;
  queued=index;index=-1;
 }
};
enum class Score {Idle,Playing,Fading,Stopping};
Score score=Score::Idle;
uint32_t fadeAt=0;
uint8_t fadeLevel=0;
void cancelScore(){
 if(alertPending)return;
 samplePending=false;
 if(score!=Score::Playing)return;
 started=false;
 fadeAt=millis();fadeLevel=M5.Speaker.getChannelVolume(0);score=Score::Fading;
}

bool releasing(){
 if(score!=Score::Fading&&score!=Score::Stopping)return false;
 if(!M5.Speaker.isPlaying(0)){score=Score::Idle;return false;}
 if(score==Score::Fading){
  constexpr unsigned fadeMs=24;
  uint32_t elapsed=millis()-fadeAt;
  if(elapsed<fadeMs)M5.Speaker.setChannelVolume(0,fadeLevel*(fadeMs-elapsed)/fadeMs);
  else{M5.Speaker.setChannelVolume(0,0);M5.Speaker.stop(0);score=Score::Stopping;}
 }
 return true;
}

struct Alarm {
 uint8_t voice=0,tone=0,failures=0;
 uint16_t plays=0;
 uint32_t began=0,duration=0;
 bool restore=false;
 uint32_t retryAt=0;
} bell;
bool alarming(){return alertPending;}

struct Pulse {
 int16_t pcm[2560]{};
 constexpr Pulse(bool high=false){
  constexpr int bright[]={0,11285,18260,18260,11285,0,-11285,-18260,-18260,-11285};
  const int sine[]={0,7348,13576,17738,19200,17738,13576,7348,0,-7348,-13576,-17738,-19200,-17738,-13576,-7348};
  for(int i=0;i<2560;i++){
   int a=i<192?i:192;
   if(2559-i<a)a=2559-i;
   pcm[i]=int16_t((high?bright[i%10]:sine[i&15])*a*a/(192*192));
  }
 }
};
constexpr Pulse pulse{},loudPulse{true};

struct Motif {
 int16_t pcm[5120]{};
 constexpr Motif(unsigned first,unsigned second){
  constexpr int wave[]={0,4592,8485,11087,12000,11087,8485,4592,0,-4592,-8485,-11087,-12000,-11087,-8485,-4592};
  for(int note=0;note<2;note++){
   unsigned freq=note?second:first;
   unsigned phase=0,inc=unsigned(uint64_t(freq)*4294967296ULL/16000);
   for(int j=0;j<2560;j++){
    int attack=j<150?j:150, a=attack*(2559-j)/2559;
    pcm[2560*note+j]=int16_t(wave[phase>>28]*a*a/22500);
    phase+=inc;
   }
  }
 }
};
constexpr Motif cues[]={{659,988},{1319,1568},{784,587},{1047,784}};

struct LowPair {
 int16_t pcm[3840]{};
 constexpr LowPair(){
  constexpr int wave[]={0,1756,3444,5000,6364,7483,8315,8827,9000,8827,8315,7483,6364,5000,3444,1756,0,-1756,-3444,-5000,-6364,-7483,-8315,-8827,-9000,-8827,-8315,-7483,-6364,-5000,-3444,-1756};
  for(int note=0;note<2;note++){
   int offset=note?1600:128,len=note?2112:1344;
   unsigned phase=0;
   for(int i=0;i<len;i++){
    int up=i<144?i:144,down=len-i;
    int a=up*down/len;
    pcm[offset+i]=int16_t(wave[phase>>27]*a*a/(144*144));
    phase+=note?176965134u:265447701u;
   }
  }
 }
};
constexpr LowPair lowPair{};
static_assert((sizeof(lowPair.pcm)/sizeof(int16_t)*3)%block==0);
int alarmPercent(){
 if(!alertPending)return 0;
 if(bell.duration)return bell.tone==1?78:bell.tone==2?92:bell.tone==3?100:80;
 return 25*(bell.plays?bell.plays:1);
}
void startAlarm(uint8_t tone=0,uint32_t durationMs=0){
 if(alertPending)return;
 cancelScore();
 queued=-1;
 bell.voice=profile.timbre;
 bell.began=millis();
 bell.duration=durationMs>600000?600000:durationMs;
 bell.tone=bell.duration&&tone<=3?tone:0;
 bell.plays=bell.failures=0;
 alertPending=true;
}
void dismissAlarm(){
 if(!alertPending)return;
 alertPending=false;
 if(bell.plays){
  cancelScore();
  started=false;
 }
}
void alarmRetry(){

 if(++bell.failures>=3)dismissAlarm();
 else bell.retryAt=millis()+160;
}
static bool ensurePower(bool alarm);
void prepare(){
 if(M5.Speaker.isRunning())return;

 if(!pocketboard::supported())return;
 auto cfg=M5.Speaker.config();
 cfg.pin_bck=41;cfg.pin_ws=43;cfg.pin_data_out=42;
 cfg.i2s_port=I2S_NUM_1;cfg.magnification=16;
 cfg.sample_rate=sourceHz*3;
 cfg.stereo=false;
 cfg.dma_buf_len=block;
 cfg.dma_buf_count=dmaBlocks;
 cfg.task_priority=5;
 cfg.task_pinned_core=1;
 M5.Speaker.config(cfg);
}
}
void play(SoundEvent e,bool preview=false){
 if(alertPending)return;
 if(!profile.volume||(!preview&&((e==Chime&&!profile.chime)||(e==Click&&!profile.typing)||(e<Click&&!profile.nav))))return;

 if(preview&&e==Chime){
  audio::cancelScore();audio::samplePending=true;audio::queued=-1;return;
 }
 if(!audio::notice(audio::queued))audio::queued=int(e);
}
void sendAudio(){
 using namespace audio;
 if(alertPending&&bell.duration&&uint32_t(millis()-bell.began)>=bell.duration)dismissAlarm();

 if(M5.Mic.isRunning())return;
 if(releasing())return;
 if(!alertPending&&bell.restore){
  M5.Speaker.setChannelVolume(0,profile.volume*255/100);
  bell.restore=false;
 }
 if(queued<0&&!alertPending&&!samplePending)return;
 int idx=queued;queued=-1;
 const bool music=samplePending||alertPending;
 const unsigned requested=levelFor(music?-1:idx);
 if(!alertPending&&!requested){samplePending=false;return;}
 if(alertPending&&bell.failures&&int32_t(millis()-bell.retryAt)<0)return;
 uint32_t t=millis();

 const bool milestone=transitionCue(idx);
 if(milestone&&uint32_t(t-transitionAt)>=240)return;
 if(M5.Speaker.isPlaying(0)||(started&&uint32_t(t-startTime)<minGap)){
  if(milestone)queued=idx;
  return;
 }
 if(alertPending&&!bell.duration&&bell.plays==4){
  alertPending=false;bell.restore=false;score=Score::Idle;
  M5.Speaker.setChannelVolume(0,profile.volume*255/100);
  return;
 }

 if(!ensurePower(alertPending||!profile.volume)){
  if(alertPending)alarmRetry();
  else samplePending=false;
  return;
 }
 samplePending=false;
 auto clip=music?scores[alertPending?bell.voice:profile.timbre]:
           messageAlert(idx)?Clip{voice50::notification(idx-messageCue),voice50::notificationSamples}:
           idx==noticePreview||idx==callPreview?clips[5*profile.timbre+Move]:
           idx==signalCue?Clip{cues[0].pcm,5120}:
           idx>=52&&idx<56?Clip{cues[idx-52].pcm,5120}:
           batteryCue(idx)?Clip{lowPair.pcm,3840}:
           idx==chargeCue?Clip{chargePCM[profile.timbre],3840}:idx>=20&&idx<47?arcadeCues[idx-20]:clips[5*profile.timbre+idx];
 if(alertPending&&bell.tone)clip={bell.tone==3?loudPulse.pcm:pulse.pcm,2560};
 unsigned level=alertPending?(bell.duration?unsigned(alarmPercent()):25u*(bell.plays+1u)):requested;

 const bool finalChime=!music&&idx==lastCue;
 if(finalChime&&level>55)level=55;
 const unsigned repeat=finalChime?3u:1u;
 M5.Speaker.setChannelVolume(0,level*255/100);
 started=M5.Speaker.playRaw(clip.data,clip.n,sourceHz,false,repeat,0,false);
 playingCue=started&&!music?int8_t(idx):-1;
 score=started&&music?Score::Playing:Score::Idle;
 startTime=millis();
 minGap=uint32_t(clip.n*repeat*1000/sourceHz);
 if(alertPending&&bell.tone)minGap=(bell.plays&1)?825:265;
 if(alertPending){
  bell.restore=true;
  if(started){++bell.plays;bell.failures=0;}
  else alarmRetry();
 }
}
void gain(){

 const auto mode=voice50::mode();
 if(mode==voice50::Mode::Ring||mode==voice50::Mode::Ringback||mode==voice50::Mode::Chirp){
  voice50::volume(audio::voiceLevel(mode));return;
 }
 if(voice50::active())return;
 audio::prepare();
 if(alertPending)return;
 if(!profile.volume)audio::samplePending=false;
 if(!audio::levelFor(audio::queued))audio::queued=-1;

 if((audio::started||audio::score!=audio::Score::Idle)&&!audio::levelFor(audio::playingCue)){
  audio::started=false;audio::score=audio::Score::Idle;
  M5.Speaker.setChannelVolume(0,0);
  if(M5.Speaker.isPlaying(0))M5.Speaker.stop(0);
 }

}
