static bool wallCoverage(const State& r){
 if(!r.quickMap||!r.fitted||r.map.path.n!=4||!r.map.matches(r.link,r.format))return false;
 int n[4]{};
 for(int i=0;i<r.map.count;i++){
  auto& q=r.map.sample[i];
  if(q.edge<4&&q.csi.quality()>=5)++n[q.edge];
 }
 for(int hits:n)if(hits<2)return false;
 return true;
}

struct WallCosts {
 float a[4]={99,99,99,99},b[4]={99,99,99,99};
 void add(int j,float score){
  if(score<a[j]){b[j]=a[j];a[j]=score;}
  else if(score<b[j])b[j]=score;
 }
 int decide(float limit,float margin)const{
  int j=-1;float low=99,next=99;
  for(int i=0;i<4;i++){
   if(b[i]>=99)return -1;
   float v=(a[i]+b[i])*.5f;
   if(v<low){next=low;low=v;j=i;}
   else next=std::min(next,v);
  }
  return j>=0&&b[j]<limit&&next-low>margin?j:-1;
 }
};

static int restingWall(const State& r,const DSP& d){
 if(!r.pattern||r.dbm<=-128)return -1;
 int ref[bands],strong=0;
 for(int k=0;k<bands;k++){
  int total=0;
  for(int j=0;j<4;j++)total+=d.reference[4*k+j];
  ref[k]=Window::code(total*.25f);
  strong+=ref[k]==0||ref[k]==3;
 }
 if(strong<3)return -1;
 WallCosts w;
 for(int i=0;i<r.map.count&&i<samples-8;i++){
  auto& q=r.map.sample[i];auto bits=r.fingerprint[i];
  if(q.edge>=4||!bits||!q.csi.quality())continue;
  float cost=.35f*std::abs(int(q.rssi)-r.dbm);
  for(int k=0;k<bands;k++)cost+=std::abs(ref[k]-int((bits>>(k*2))&3));
  w.add(q.edge,cost);
 }
 return w.decide(7.f,3.f);
}
static int similarWall(const Map& m,const DSP& d){

 float sig[bands],mean=0,energy=0;
 for(int k=0;k<bands;k++){
  sig[k]=d.excessDb(k);
  mean+=sig[k];energy+=sig[k]*sig[k];
 }
 float norm=energy-mean*mean/bands;
 if(norm<.04f||norm<.08f*energy)return -1;
 WallCosts w;
 for(int i=0;i<m.count;i++){
  auto& q=m.sample[i];
  if(q.edge>=4||q.csi.quality()<5)continue;
  float sum=0,sq=0,dot=0;
  for(int k=0;k<bands;k++){
   float v=q.csi.band(k);
   sum+=v;sq+=v*v;dot+=v*sig[k];
  }
  float var=sq-sum*sum/bands;

  if(var<.04f||var<.08f*sq)continue;
  float rho=(dot-sum*mean/bands)/sqrtf(var*norm);
  w.add(q.edge,1.f-rho+.012f*std::max(0,9-q.csi.quality()));
 }
 return w.decide(.18f,.16f);
}
static void wallVote(Recognition& c,int candidate){
 if(candidate<0||c.prior!=candidate)c.hits=0;
 c.prior=candidate;
 if(candidate>=0)c.hits=std::min(3,c.hits+1);
 c.confirmed=c.hits>=3?candidate:-1;
}

static bool quickReceiver(const State& r){return r.page>=Resting&&r.page<=Watching;}

static void ready99(State& r,uint32_t now){
 if(!r.readyPending)return;
 if(!profile.volume||now-r.since>1800||audio::alarming()||planner::ringing()||
    comm50::exclusive()||voice50::active()||M5.Mic.isRunning()){
  r.readyPending=false;return;
 }
 if(comm50::cuePending()||audio::samplePending||audio::queued>=0||M5.Speaker.isPlaying(0)||
    (audio::started&&now-audio::startTime<audio::minGap))return;
 audio::queued=audio::signalCue;
 r.readyPending=false;
}
static const char* cueHint99(){
 if(!profile.volume)return "Sound muted    Esc  Back";
 return "Two tones when ready    Esc  Back";
}
constexpr unsigned leave99=4;
static_assert(leave99+DSP::roomLearn+DSP::roomCheck==30);
constexpr unsigned settle99=950;
static bool mapped99(const State& r){return r.fromSummary&&r.fitted&&r.quickMap;}
static void armWatch(State& r,DSP& d,uint32_t now,const char* hint=nullptr){
 new(&r.monitor) Monitor911{};r.route.samples.cut(now);
 r.readyPending=false;new(&r.field) Field98{};r.pattern=false;r.receiverEdge=-1;
 d.reset(true);r.quiet=r.check=r.received=r.drift=0;
 r.verified=r.active=r.csi=r.havePose=false;
 r.level=0;r.reason=hint;r.disturbed=0;r.format=0;
 r.started=now;r.serial=0;r.link=0;
 new(&r.model) Recognition{};new(&r.history) History{};
 go(r,Resting,now);
}
static void beginWatch(State& r,DSP& d,uint32_t now){
 r.fromSummary=r.page==Summary;r.retries=0;
 armWatch(r,d,now);
}
static void watchLive(State& r,DSP& d,uint32_t now){
 r.model.clear();d.gap();r.serial=d.serial;r.started=now;
 r.level=0;r.active=r.csi=false;r.disturbed=0;r.drift=0;
 new(&r.history) History{};
 finishQuiet911(r.monitor);r.route.samples.cut(now);
 r.monitor.fastLimit=d.fastLimit();r.monitor.slowLimit=d.slowLimit();r.monitor.votes=0;
 locate98(r,d);
 r.pattern=!r.field.usable&&r.fromSummary&&!r.verified&&wallCoverage(r);
 r.receiverEdge=int8_t(restingWall(r,d));
 go(r,Watching,now);
}
#include "RoomMotion.inc"
static void watchTick(State& r,const sensors::Snapshot& s,uint32_t now,bool gap,DSP& d){
 uint32_t id=identity();uint8_t fmt=format();
 float mag2=s.ax*s.ax+s.ay*s.ay+s.az*s.az;
 float spin=s.gx*s.gx+s.gy*s.gy+s.gz*s.gz;
 bool shake=!stationaryOnly()&&(!s.available||!std::isfinite(mag2)||!std::isfinite(spin)||mag2<.79f||mag2>1.23f||spin>100);
 if(r.page==Resting){
  if(shake||gap||!id||!fmt){r.started=now;return;}

  if(now-r.started<settle99+(mapped99(r)?leave99*1000:0))return;

  r.havePose=!stationaryOnly()&&s.calibrated&&!s.unreliable;r.poseYaw=s.heading;
  const float inv=stationaryOnly()?0:1/sqrtf(mag2);
  r.poseX=s.ax*inv;r.poseY=s.ay*inv;r.poseZ=s.az*inv;
  r.link=id;r.format=fmt;r.reason=nullptr;r.serial=0;r.started=now;
  if(r.archiving)log98::mark(now,9);
  if(mapped99(r))d.resetRoom();else d.reset(true);
  go(r,Listening,now);return;
 }
 if(gap||!id||id!=r.link||!fmt||fmt!=r.format){
  armWatch(r,d,now,"Refreshing signal");return;
 }
 float dx=s.ax-r.poseX,dy=s.ay-r.poseY,dz=s.az-r.poseZ;
 bool tilted=!stationaryOnly()&&dx*dx+dy*dy+dz*dz>.024f;
 bool moved=r.havePose&&s.calibrated&&fabsf(turn(s.heading-r.poseYaw))>7;
 if(r.page==Watching&&r.field.usable&&mapped99(r)){
  if(!s.available||!std::isfinite(mag2)||!std::isfinite(spin)){
   armWatch(r,d,now,"Refreshing signal");return;
  }
  if(!r.monitor.carry&&(spin>625||tilted||moved||fabsf(mag2-1)>.16f||
       (shake&&r.disturbed&&now-r.disturbed>=240)))moveStart911(r,d,now);
  if(r.monitor.carry){roam911(r,d,s,now,mag2,spin);return;}
 }
 if(shake||tilted||moved){
  if(!r.disturbed)r.disturbed=now;
  if(moved||spin>2500||now-r.disturbed>=240){
   armWatch(r,d,now,"New position");return;
  }

  r.route.samples.cut(now);r.monitor.pending=false;
  d.gap();r.started=now;r.serial=d.serial;
  miss98(r.field,true);r.model.clear();r.active=r.csi=false;return;
 }
 r.disturbed=0;
 if(r.page==Listening){
  r.quiet=d.progress;r.check=d.checked;r.received=d.slots;
  if(d.unstable){
   r.retries=std::min(9,int(r.retries)+1);
   armWatch(r,d,now,"Room changed. Retrying");return;
  }
  if(d.qualified){
   if(mapped99(r)&&r.map.matches(r.link,r.format))storeQuiet98(r,d);
   if(r.archiving){
    endJournal98(r,true);r.queueSave=r.atlas.count()>0;
   }
   watchLive(r,d,now);
   if(mapped99(r)){r.canSave=true;r.readyPending=true;ready99(r,now);}
   else play(Select);
  }
  return;
 }
 if(!d.qualified){armWatch(r,d,now);return;}
 ready99(r,now);
 auto& a=r.monitor;
 if(r.field.usable&&a.pending){
  a.pending=false;
  if(int32_t(now-a.measured)<=300&&int32_t(now-a.measured)>=-40&&d.valid){

   r.active=d.active;updateField98(r,d,now);
  }else miss98(r.field,true);
 }
 if(r.field.usable&&int32_t(now-a.measured)>760)miss98(r.field,true);
 if(d.serial==r.serial&&now-r.started<1800)return;
 bool good=d.serial==r.serial+1&&d.valid;
 r.serial=d.serial;r.started=now;
 if(!good){
  miss98(r.field,true);
  r.model.clear();r.csi=r.active=false;r.history.add(now,History::Gap,r.model);return;
 }
 r.csi=true;r.active=d.active;
 r.level=std::clamp(int(20*d.score),0,100);
 if(!d.active){
  int sum=0;for(int i=0;i<52;++i)sum+=std::abs(d.tone[i]-d.reference[i]);
  r.drift=sum>52*28?r.drift+1:0;
  if(r.drift>=6){armWatch(r,d,now,"Refreshing signal");return;}
 }
 if(r.pattern)wallVote(r.model,r.active&&d.score>1?similarWall(r.map,d):-1);
 else r.history.track(r.model,-1,r.map,now);
 r.model.scores[2]=uint8_t(r.level);
 r.history.add(now,r.active?r.model.confirmed:int(History::Silent),r.model);
}
