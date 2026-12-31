namespace musicDesk {
static uint32_t audibleUntil=0,retry=0;
static bool blocked(){
 return blank||comm50::overlay()||comm50::exclusive()||voice50::active()||
        access50::active()||audio::alarming()||planner::ringing()||lowBattery.visible;
}
static bool engaged(){
 if(retry)return false;
 return (page.p==MusicStudio&&studio::active())||(page.p==Metronome&&metro::active())||
        (page.p==Tuner&&tuner::active())||(page.p==SoundLab&&lab90::active());
}
static void step(){
 if(restoring){
  dirty=true;
  if(!sessions::pin(page.p))return;
  restoring=false;sessions::find(page.p)->open();
 }
 const bool hold=blocked()||(audibleUntil&&int32_t(now-audibleUntil)<0);
 bool paint=false;
 switch(page.p){
 case MusicStudio:studio::freeze(hold,now);if(!hold)paint=studio::tick(now);break;
 case Metronome:metro::freeze(hold,now);if(!hold)paint=metro::tick(now);break;
 case SoundLab:lab90::freeze(hold,now);if(!hold)paint=lab90::tick(now);break;
 case Tuner:tuner::freeze(hold,now);if(!hold)paint=tuner::tick(now);break;
 default:break;
 }
 dirty|=paint;
}

struct Port {
 int16_t pcm[512]{};
 bool rx=false;
 size_t sent=0,left=0;
 int history[15]{};int pos=0;bool odd=false;
 void input(){
  const bool mono=pocketboard::classic();
  const unsigned stride=mono?1:2;
  for(int b=0;b<3;++b){
   size_t n=0;
   if(i2s_read(mono?I2S_NUM_0:I2S_NUM_1,pcm,256*stride*sizeof(*pcm),&n,0)!=ESP_OK||n<2*stride)return;
   const unsigned samples=n/(2*stride);
   int a=0,z=0;
   if(!mono)for(unsigned i=0;i<samples;++i){a+=abs(int(pcm[2*i]));z+=abs(int(pcm[2*i+1]));}

   unsigned out=0;
   for(unsigned i=0;i<samples;++i){
    history[pos]=pcm[stride*i+(z>a)];pos=(pos+1)%15;
    odd=!odd;
    if(odd)continue;
    auto tap=[&](int k){return history[(pos+k)%15];};
    int f=8192*tap(7)+5076*(tap(6)+tap(8))-1127*(tap(4)+tap(10))+
          265*(tap(2)+tap(12))-118*(tap(0)+tap(14));
    pcm[out++]=int16_t(std::clamp(f/16384,-32768,32767));
   }
   if(out){if(page.p==SoundLab)lab90::sample(pcm,out);else tuner::sample(pcm,out);}
  }
 }
 void output(){
  for(int b=0;b<3;++b){
   if(!left){
    if(page.p==MusicStudio){if(!studio::active())return;studio::render(pcm,80);}
    else if(page.p==SoundLab){if(!lab90::active()||lab90::input())return;lab90::render(pcm,80);}
    else{if(!metro::audible())return;metro::render(pcm,80);}
    const int gain=profile.volume*profile.volume;
    for(int i=79;i>=0;--i)pcm[2*i]=pcm[2*i+1]=int16_t(int(pcm[i])*gain/10000);
    sent=0;left=320;
   }
   size_t bytes=0;
   if(i2s_write(I2S_NUM_1,reinterpret_cast<const uint8_t*>(pcm)+sent,left,&bytes,0)!=ESP_OK||!bytes)return;
   sent+=bytes;left-=bytes;

  }
 }
};
static Port* port=nullptr;

static bool owner(){return voice50::borrowed();}
void close(){
 if(port){
  voice50::giveBack();memset(port->pcm,0,sizeof port->pcm);
  delete port;port=nullptr;
 }
 retry=0;
}
static void pump(bool suspend){
 if(port&&!owner())close();
 const bool capture=page.p==Tuner||(page.p==SoundLab&&lab90::input());

 if(port&&port->rx!=capture)close();
 if(suspend||restoring||!musicPage(page.p)||(page.p==SoundLab&&!lab90::active())||(page.p==Tuner&&!tuner::active())||(page.p==Metronome&&!metro::audible())){
  if(port)close();
  return;
 }
 if(!port){
  if(retry&&int32_t(now-retry)<0)return;
  audio::cancelScore();audio::powered=audio::started=false;audio::ramp={};
  port=new(std::nothrow) Port{};
  if(!port||!voice50::borrow(capture)){
   const bool first=!retry;
   close();
#ifdef POCKET_NATIVE_PAGING
   native04::pressure(14336);
#endif
   if(first&&!capture&&page.p!=SoundLab)toast("Audio unavailable");
   if(page.p==Tuner)tuner::available(false);
   if(page.p==SoundLab)lab90::available(false);
   retry=now+1800;
   return;
  }
  retry=0;
  port->rx=capture;
  if(page.p==Tuner)tuner::available(true);
  if(page.p==SoundLab)lab90::available(true);
 }
 if(capture)port->input();else port->output();
}

static void refill(){
 if(port&&owner()&&!blocked()&&!restoring&&!audibleUntil&&!port->rx&&page.p!=Tuner&&
    !audio::messageAlert(audio::queued)&&!audio::batteryCue(audio::queued)&&
    audio::queued!=audio::chargeCue)port->output();
}
static void mix(){
 const bool player=musicPage(page.p);
 if(!player&&!owner())return;
 const int q=audio::queued;
 const bool cue=audio::messageAlert(q)||audio::batteryCue(q)||q==audio::chargeCue;
 if(cue)audibleUntil=now+160;
 if(audibleUntil&&audio::started&&now-audio::startTime<audio::minGap+audio::drainMs)
  audibleUntil=audio::startTime+audio::minGap+audio::drainMs;
 if(audibleUntil&&int32_t(now-audibleUntil)>=0)audibleUntil=0;
 const bool exclusive=comm50::overlay()||comm50::exclusive()||voice50::active();
 const bool alert=cue||audibleUntil||audio::alarming()||planner::ringing()||lowBattery.visible;
 if(player&&!alert&&!exclusive&&q>=0&&!audio::samplePending)audio::queued=-1;
 if(player&&alert){
  if(page.p==MusicStudio)studio::freeze(true,now);
  if(page.p==Metronome)metro::freeze(true,now);
  if(page.p==Tuner)tuner::freeze(true,now);
  if(page.p==SoundLab)lab90::freeze(true,now);
 }
 pump(alert||blocked());
}
}
