namespace adaptive912 {
using levels912::Record;
static levels912::Saved saved;
static Record& model=saved.core;

static uint8_t& level(unsigned i){
 return i==0?profile.bright:i==1?profile.volume:i==2?audio::noticeVolume:audio::callVolume;
}
static constexpr char key[]="habits912";
struct Blend {
 uint32_t began=0;
 uint8_t from=0,to=0;
 void aim(uint8_t level,int target){
  if(target<0||target==level){from=to=level;return;}
  if(from==to||to!=target){began=now;from=level;to=uint8_t(target);}
 }
 bool step(uint8_t& value){
  if(from==to)return false;

  uint32_t t=std::min(256u,uint32_t(now-began)/16u);
  int w=int((t*t*(768-2*t)+32768)>>16);
  uint8_t next=uint8_t(((256-w)*from+w*to+128)>>8);
  if(t==256)from=to;
  if(value==next)return false;
  value=next;return true;
 }
};
struct Runtime {
 Blend ramp[4]{};

 levels912::Point* trial[4]{};
 uint32_t checked=0,minute=0,hold[4]{},switchAt=0,failedAt=0;
 bool active=false,sound=false,write=false,animating=false;
 uint8_t held=0,failures=0;
};
static Runtime run;
static bool enabled(){return model.on!=0;}
static void load(){
 run={};
 const size_t length=persistent?prefs.getBytesLength(key):0;
 if(length!=sizeof saved||prefs.getBytes(key,&saved,sizeof saved)!=sizeof saved||!saved.valid()){
  saved={};
  const bool legacy=length==sizeof model&&prefs.getBytes(key,&model,sizeof model)==sizeof model&&model.valid();
  if(!legacy){
   model=Record{};
   model.muted=!profile.volume;
  }

  if(length&&!legacy){saved.chosen[0]=saved.chosen[1]=0;saved.muted=3;}
  else saved.split(profile.volume);
 }
 audio::noticeVolume=saved.chosen[0];audio::callVolume=saved.chosen[1];
}
static void commit(){
 if(!run.write||!personalReady||!persistent||resetRequired||bootAudioPending)return;
 if(prefs.putBytes(key,&saved,sizeof saved)==sizeof saved){
  run.write=false;run.failures=0;
 }else{
  if(run.failures<3)++run.failures;
  run.failedAt=now;
 }
}

static bool pendingSave(){return run.write&&!run.failures;}

static bool retryDue(){
 return run.write&&run.failures&&run.failures<3&&now-run.failedAt>=5000u*run.failures;
}
static uint32_t localMinute(){
 time_t utc=time(nullptr);
 if(wall::approximate||!wall::valid(utc))return 0;
 return uint32_t(utc/60+profile.zone);
}
static void manual(unsigned i){

 if(auto* p=run.trial[i];p&&p->votes==1){
  p->votes=0;run.write=true;run.failures=0;
 }
 run.trial[i]=nullptr;run.ramp[i]={};
 if(i){
  if(i==1)model.muted=!profile.volume;
  else{
   const uint8_t bit=1u<<(i-2);
   saved.chosen[i-2]=level(i);
   if(level(i))saved.muted&=~bit;else saved.muted|=bit;
  }
  run.write=true;run.failures=0;
 }
 if(!enabled())return;
 const uint32_t at=localMinute();
 if(!at){
  run.hold[i]=now;run.held|=1u<<i;
  return;
 }
 run.held&=~(1u<<i);
 if(i<2)model.channels[i].record(at,level(i));
 else saved.alerts[i-2].record(at,level(i));
 run.write=true;run.failures=0;
}
static void toggle(){
 for(auto& p:run.trial)p=nullptr;
 model.on^=1;

 if(!enabled()){saved.chosen[0]=audio::noticeVolume;saved.chosen[1]=audio::callVolume;}
 run.active=false;run.write=true;run.failures=0;
 run.switchAt=now;run.animating=profile.full;
}
static bool moving(){
 return run.animating&&profile.full&&now-run.switchAt<180;
}
static int phase(){
 if(!run.animating||!profile.full||now-run.switchAt>=160){
  run.animating=false;return enabled()?15:0;
 }
 int p=int(15*ease(now-run.switchAt,160)+.5f);
 return enabled()?p:15-p;
}

static int goal(unsigned i,uint32_t at,uint32_t clock,bool soundSafe,levels912::Point** proposal=nullptr){
 if(proposal)*proposal=nullptr;
 if(run.held&(1u<<i)){
  if(clock-run.hold[i]<1800000)return -1;
  run.held&=~(1u<<i);
 }
 if(i==1&&(!soundSafe||model.muted))return -1;
 if(i>=2){

  return (saved.muted&(1u<<(i-2)))?-1:saved.alerts[i-2].target(at,proposal);
 }
 return model.channels[i].target(at,proposal);
}

template<unsigned N>
static bool alternate(const levels912::Schedule<N>& track,const levels912::Point& trial){
 for(auto& p:track.points)
  if(p.votes>=2&&p.level!=trial.level)return true;
 return false;
}
static void arm(unsigned i,levels912::Point* p){
 if(p&&p!=run.trial[i]&&level(i)==p->level&&
    !(i<2?alternate(model.channels[i],*p):alternate(saved.alerts[i-2],*p)))p=nullptr;
 run.trial[i]=p;
}

static void accept(unsigned i,uint32_t at){
 auto* p=run.trial[i];run.trial[i]=nullptr;
 if(!p||p->votes!=1||!p->level||p->level!=level(i))return;
 const uint32_t due=(uint32_t(p->day)+1)*levels912::period+p->minute;
 if(at<due||at-due>levels912::nearTime)return;
 ++p->day;p->votes=2;
 run.write=true;run.failures=0;
}

static void beforeOutput(){
 if(!enabled()||!personalReady||!baseReady||bootAudioPending||resetRequired||
    page.p==Welcome||busyPage()||(!blank&&!access50::locked()))return;
 const uint32_t at=localMinute();
 if(!at)return;
 const uint32_t clock=millis();
 run.active=false;
 const bool freeAudio=!audio::alarming()&&!planner::ringing()&&!comm50::exclusive()&&
    !voice50::active()&&!music::active()&&!musicDesk::owner()&&!memos::active();
 for(unsigned i=blank?0:1;i<4;++i){
  levels912::Point* p=nullptr;
  int next=goal(i,at,clock,freeAudio,&p);
  arm(i,p);
  if(next>=0)level(i)=uint8_t(next);
  if(run.trial[i])accept(i,at);
 }
}

static void maintenance(){
 const uint32_t previous=wall::lastSaved;
 wall::maintain();
 if(previous!=wall::lastSaved)beforeOutput();
}
static void tick(bool active,bool soundSafe){
 if(!active||!enabled()){run.active=false;return;}
 const bool resume=!run.active||now-run.checked>2500;
 if(resume)for(auto& fade:run.ramp)fade={};
 if(!soundSafe){run.ramp[1]={};run.trial[1]=nullptr;}
 if(resume||run.sound!=soundSafe||now-run.checked>=1000){
  run.checked=now;
  const uint32_t at=localMinute();
  if(resume||at!=run.minute||run.sound!=soundSafe){
   for(unsigned i=0;i<4;++i){
    levels912::Point* p=nullptr;
    int next=goal(i,at,now,soundSafe,&p);
    arm(i,p);
    run.ramp[i].aim(level(i),next);
   }
   run.minute=at;
  }
  run.sound=soundSafe;run.active=true;
 }
 for(unsigned i=0;i<4;++i){
  auto& fade=run.ramp[i];
  if(fade.step(level(i))){
   if(i==1&&!profile.volume)gain();
   if(!i||page.p==Sound||page.p==Control)dirty=true;
  }

  if(run.trial[i]&&fade.from==fade.to)accept(i,localMinute());
 }
}
}
