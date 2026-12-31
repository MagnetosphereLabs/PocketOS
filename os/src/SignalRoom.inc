namespace room {
static bool stationaryOnly(){
 return pocketboard::classic();
}
using namespace ::signal94::room;
using ::signal94::room::Page;
using ::signal94::room::Count;
using ::signal94::room::Place;
using ::signal94::room::State;
using ::signal94::room::Name;
using ::signal94::room::samples;
using ::signal94::room::windows;
using ::signal94::room::Map;
using ::signal94::room::Point;
using ::signal94::room::History;
using ::signal94::room::Wait;
using ::signal94::room::Start;
using ::signal94::room::Summary;
using ::signal94::room::Listening;
using ::signal94::room::Watching;
using ::signal94::room::Live;
using ::signal94::room::Quiet;
using ::signal94::room::Record;
using ::signal94::room::Save;
using ::signal94::room::Load;
using ::signal94::DSP;
using PShell::UP;using PShell::DOWN;using PShell::LEFT;using PShell::RIGHT;
#include "FieldLog.inc"
struct Request {
 Map data{};
 Atlas atlas{};
 int slot=0;
 bool write=false,ok=false,hasAtlas=false,automatic=false;
 char areaName[17]{};
 bool listing=false,erasing=false;
 int8_t generation=-1;
 uint32_t listedTag[4]{};
 char names[4][17]{};
 uint8_t occupied=0,unreadable=0;
};
#include "SignalStorage98.inc"
static std::atomic<Request*> jobs{nullptr},replies{nullptr};
static std::atomic<bool> working{false},discard{false};
bool busy(){return jobs.load()!=nullptr||working.load()||log98::busy();}
static void destroy(Request* r){
 if(!r)return;
 auto p=reinterpret_cast<volatile uint8_t*>(r);
 for(unsigned j=0;j<sizeof(*r);j++)p[j]=0;
 delete r;
}
void service(){
 if(log98::busy()){log98::service();return;}
 if(!jobs.load())return;
 working=true;
 auto r=jobs.exchange(nullptr);
 if(r){
  r->ok=disk98::transfer(*r);
  replies=r;if(discard.load())destroy(replies.exchange(nullptr));
 }
 working=false;
}
static bool request(State& r,bool write,bool automatic=false,bool listing=false,bool erasing=false){
 if(erasing&&(write||automatic||listing))return false;
 if(r.pending||busy()||replies.load()||(!automatic&&(r.slot<0||r.slot>=4)))return false;
 auto j=new(std::nothrow) Request{};
 if(!j)return false;
 j->slot=automatic?4:r.slot;j->automatic=automatic;j->write=write;
 j->listing=listing;j->erasing=erasing;
 if(erasing){
  j->listedTag[r.slot]=r.areas.listedTag[r.slot];
  std::memcpy(j->names[r.slot],r.areas.names[r.slot],sizeof j->areaName);
 }
 if(write){
  j->data=r.map;j->atlas=r.atlas;j->hasAtlas=true;
  std::memcpy(j->areaName,automatic?r.areas.current:r.areas.edit,sizeof j->areaName);
 }
 discard=false;r.pending=true;jobs=j;return true;
}
static void finishZero(State& r){
 if(r.ownZero){sensors::cancelCalibration();r.ownZero=false;}
}
void interrupt(State& r){
 if(r.archiving){log98::finish(false);r.archiving=false;r.partialLog=true;r.disk=-1;}
 r.window={};r.route.samples={};r.autoWatch=r.queueSave=r.autoJob=false;
 discard=true;destroy(replies.exchange(nullptr));r.pending=false;
 finishZero(r);r.model.clear();r.havePose=false;
 r.areas.dialog=Areas99::None;r.areas.fetching=r.areas.submit=r.readyPending=false;
 if(r.page>=Resting&&r.page<=Watching){
  r.page=r.fromSummary?Summary:RoomHome;r.verified=false;r.row=0;
 }
 if(r.page==QuickWalk||r.page==Traverse){r.walk.gap();r.relative=true;r.resuming=true;}
 if(r.page>=Wait&&r.page<=Live){r.page=Paused;r.reason="Interrupted";}
 if(r.page==Walk||r.page==Pivot){
  r.walk.gap();r.useYaw=false;r.rotationAt=0;
 }
 if(r.page==Sample)r.page=Pick;
}
void open(State& r){new(&r) State{};}
bool text(const State& r){return r.areas.dialog==Areas99::Label||r.page==Length||r.page==Width||r.page==Name||r.page==Tape;}
bool keepAwake(const State& r){
 return r.autoWatch||r.page==Traverse||r.page==QuickWalk||r.page==Watching||
  ((r.page==Resting||r.page==Listening)&&r.retries<3&&r.last-r.since<60000)||
  (r.page>=Walk&&r.page<=Count)||r.page==Sample||
  (r.page>=Wait&&r.page<=Live);
}
static void flash(State& r,const char* msg,uint32_t now){r.toast=msg;r.notice=now;}
static void go(State& r,Page page,uint32_t now,bool walkingTurn=false){
 if(page==Sample||(page==Walk&&!walkingTurn)||page==Pivot||page==QuickWalk||page==Cancel)r.window.cut(now);
 r.autoWatch=false;
 r.page=page;r.since=now;r.row=0;r.toast=nullptr;r.edit[0]=0;
}
static void top(State& r,uint32_t now){
 finishZero(r);r.havePose=false;r.model.clear();
 go(r,r.fitted?MapMenu:Start,now);
}
static void pause(State& r,const char* reason,uint32_t now){
 r.model.clear();r.reason=reason;r.havePose=false;
 go(r,Paused,now);
}
static void changed(State& r){r.cacheLayer=0;r.modified=true;}
struct Frame {
 int xmin=0,xmax=0,ymin=0,ymax=0;
 float cx=0,cy=0,scale=1;
 void add(Point p){
  xmin=std::min(xmin,int(p.x));xmax=std::max(xmax,int(p.x));
  ymin=std::min(ymin,int(p.y));ymax=std::max(ymax,int(p.y));
 }
 Frame(const Outline& path,Point end={}){
  for(int i=0;i<=path.n;i++)add(path.p[i]);
  add(end);cx=.5f*(xmin+xmax);cy=.5f*(ymin+ymax);
  scale=std::min(119.f/std::max(60,xmax-xmin),70.f/std::max(50,ymax-ymin));
 }
 sigplot::Point screen(Point p)const{
  return {uint8_t(std::clamp(72+int(lroundf((p.x-cx)*scale)),4,141)),
          uint8_t(std::clamp(69+int(lroundf((p.y-cy)*scale)),28,111))};
 }
 Point world(int x,int y)const{
  return point(std::clamp(cx+(x-72)/scale,-30000.f,30000.f),
               std::clamp(cy+(y-69)/scale,-30000.f,30000.f));
 }
};
static void positionCursor(State& r,Point prior={}){
 auto& path=r.map.path;Frame f(path);
 r.cursor=prior;
 if(!prior.x&&!prior.y)r.cursor=f.world(72,69);
 if(!path.inside(r.cursor)){

  float d=1e10f;Point best{};
  for(int y=34;y<106;y+=3)for(int x=12;x<134;x+=3){
   auto p=f.world(x,y);float t=range2(p,r.cursor);
   if(t<d&&path.inside(p)){d=t;best=p;}
  }
  r.cursor=best;
 }
}
static void suggested(State& r){
 auto& m=r.map;auto& p=m.path;
 r.hinted=false;
 if(r.index<0&&m.labels){positionCursor(r,m.receiver);return;}
 if(r.index>=0&&r.index<m.labels){positionCursor(r,r.draft[r.index].p);return;}

 positionCursor(r);if(m.link!=r.link)return;int best=-1;float high=-1.e6f;
 for(int i=0;i<m.count;i++){
  auto& q=m.sample[i];
  if(!p.inside(q.position))continue;
  float score=q.rssi-3.f*q.mad+(q.count>=7?9.f:0);
  if(r.index>=0){
   float distance=range2(q.position,r.tip);
   for(int j=0;j<r.index;j++)distance=std::min(distance,range2(q.position,r.draft[j].p));
   if(distance<10000)continue;
   score=.05f*score+sqrtf(distance)*.01f;
  }
  if(score>high){high=score;best=i;}
 }
 if(best>=0){
  auto q=m.sample[best].position;
  if(r.index>=0){
   auto a=point(.8f*q.x+.2f*r.cursor.x,.8f*q.y+.2f*r.cursor.y);
   if(p.inside(a)&&p.visible(q,a))q=a;
  }
  r.cursor=q;r.hinted=true;
 }
}
static void selectPoint(State& r,int k){
 if(k!=LEFT&&k!=RIGHT&&k!=UP&&k!=DOWN)return;
 r.hinted=false;
 Frame f(r.map.path);int delta=std::max(1,int(lroundf(3/f.scale)));
 r.cursor=point(std::clamp(int(r.cursor.x)+delta*((k==RIGHT)-(k==LEFT)),f.xmin,f.xmax),
                std::clamp(int(r.cursor.y)+delta*((k==DOWN)-(k==UP)),f.ymin,f.ymax));
}
static void dropped(State& r){
 auto& m=r.map;
 while(m.count&&m.sample[m.count-1].edge>=m.path.n)m.sample[--m.count]={};
 if(!m.count){m.link=0;m.csiFmt=0;}else if(!m.profiles())m.csiFmt=0;
}
static void resetTurn(State& r,uint32_t now){
 r.rotationAt=now;r.turnPreview=0;r.useYaw=false;r.manualTurn=0;r.hasTurn=false;
}
static void pointTip(State& r){
 auto& p=r.map.path;auto& w=r.walk;
 int cm=std::min(6000,int(w.steps*p.stride));auto q=p.p[p.n];
 r.tip=point(q.x+cm*cosf(deg*w.heading),q.y+cm*sinf(deg*w.heading));
}
static void resumeLeg(State& r,float yaw,uint32_t now,bool walkingTurn=false){
 r.walk={};r.walk.start=now;r.walk.heading=turn(yaw);
 r.tip=r.map.path.p[r.map.path.n];resetTurn(r,now);go(r,Walk,now,walkingTurn);
}
static void undo(State& r,uint32_t now){
 auto& p=r.map.path;
 if(p.n){p.leg[--p.n]={};p.trace(false);}
 dropped(r);r.map.project();r.fit=Good;r.walk={};resetTurn(r,now);
 if(p.n){r.tip=p.p[p.n];r.walk.start=now;go(r,Pivot,now);}
 else resumeLeg(r,0,now);
 flash(r,"Return to last mark",now);
}
static void captureStep(State& r,int dbm,uint32_t now,bool mark=false);
static void trimSteps(State& r,int leg,int count){
 auto& m=r.map;

 for(int i=0;i<m.count;i++)if(m.sample[i].edge==leg&&m.sample[i].step>count)
  m.sample[i].step=uint8_t(count);
}
static void append(State& r,int cm,uint32_t now){
 auto& m=r.map;auto& p=m.path;
 if(p.n>=sides){flash(r,"16 sides max",now);return;}
 if(!cm&&!r.walk.steps){r.countEdit=1;go(r,Count,now);return;}
 float d=p.square?90.f*roundf(r.walk.heading/90):r.walk.heading;
 p.leg[p.n++]={int16_t(lroundf(10*turn(d))),uint16_t(cm),r.walk.steps};
 r.fit=p.trace(false);
 if(r.fit!=Good){
  p.leg[--p.n]={};p.trace(false);
  if(r.page==Tape)r.edit[0]=0;
  flash(r,r.fit==Range?"Shorten this wall":"Check wall angle",now);
  return;
 }

 --p.n;
 if(!m.count||m.sample[m.count-1].edge!=p.n||m.sample[m.count-1].step!=r.walk.steps)
  captureStep(r,r.dbm,now,true);
 ++p.n;
 m.project();r.tip=p.p[p.n];r.walk={};r.walk.start=now;
 bool seed=r.useYaw&&now-r.rotationAt<160;
 resetTurn(r,now);r.useYaw=seed;go(r,Pivot,now);
}
static void closeLoop(State& r,uint32_t now){
 auto& p=r.map.path;
 r.fit=p.trace(true);if(r.fit!=Good)p.trace(false);
 r.map.project();r.tip=p.p[p.n];r.leg=p.n-1;go(r,Review,now);
}
static void captureStep(State& r,int dbm,uint32_t now,bool mark){
 auto& m=r.map;auto& w=r.walk;
 if(!r.link||dbm>=0||dbm<=-128||(m.link&&m.link!=r.link)||
    stamp()==r.stamp||now-stamp()>1100||(!mark&&w.steps<1))return;

 if(m.count>=samples-8){
  int drop=-1,smallest=100000;
  for(int j=1;j+1<m.count;j++){
   const auto& a=m.sample[j-1];const auto& b=m.sample[j];const auto& c=m.sample[j+1];
   if(a.edge!=b.edge||b.edge!=c.edge||b.edge==255)continue;

   int gap=c.step-a.step;
   int cost=gap*12+std::min(24,std::abs(2*int(b.rssi)-a.rssi-c.rssi));
   if(b.csi.quality()){
    if(!a.csi.quality()||!c.csi.quality())cost+=18;
    else cost+=int(5.f*fabsf(2*b.csi.level()-a.csi.level()-c.csi.level()));
   }
   if(cost<smallest){smallest=cost;drop=j;}
  }
  if(drop<0)return;
  for(int j=drop;j+1<m.count;j++)m.sample[j]=m.sample[j+1];
  --m.count;
 }
 r.stamp=stamp();m.link=r.link;
 m.sample[m.count++]={r.tip,int8_t(dbm),0,1,m.path.n,w.steps,r.window.take(now,m)};
}
static float suggestedTurn(const State& r){
 auto& p=r.map.path;
 if(r.manualTurn!=0)return r.manualTurn;
 if(r.hasTurn){
  if(p.square)return r.turnPreview<0?-90.f:90.f;
  return std::clamp(roundf(r.turnPreview),-165.f,165.f);
 }

 for(int j=p.n-1;j>0;--j){
  float last=turn((p.leg[j].yaw-p.leg[j-1].yaw)*.1f);
  if(fabsf(last)>14)return last;
 }
 return 90;
}
static void takeTurn(State& r,float delta,uint32_t now){
 auto& p=r.map.path;
 if(p.n>=sides){flash(r,"C  Close    U  Undo",now);return;}

 auto steps=r.walk.steps;
 resumeLeg(r,p.leg[p.n-1].yaw*.1f+delta,now,steps!=0);
 if(steps){r.walk.steps=steps;pointTip(r);captureStep(r,r.dbm,now,true);}
}
static void walkTick(State& r,const sensors::Snapshot& s,uint32_t now,int dbm,bool gap){
 auto& p=r.map.path;auto& w=r.walk;
 const uint32_t elapsed=now-r.rotationAt;
 r.rotationAt=now;
 if(gap||!s.available){

  w.gap();r.useYaw=false;
  if(gap&&r.page==Walk)flash(r,"Check steps with Up / Down",now);
  return;
 }
 const float norm=sqrtf(s.ax*s.ax+s.ay*s.ay+s.az*s.az);
 if(r.page==Pivot){
  if(p.n>=sides)return;

  bool valid=s.calibrated&&!s.unreliable&&std::isfinite(s.heading);
  float rotation=0;
  if(valid&&r.useYaw)rotation=turn(s.heading-r.prevYaw);
  else if(norm>.65f&&norm<1.35f&&elapsed<=130){
   float rate=-(s.gx*s.ax+s.gy*s.ay+s.gz*s.az)/norm;
   if(fabsf(rate)>6&&fabsf(rate)<620)rotation=rate*.001f*elapsed;
  }
  r.useYaw=valid;r.prevYaw=s.heading;
  if(std::isfinite(rotation)&&fabsf(rotation)<140)
   r.turnPreview=std::clamp(r.turnPreview+rotation,-175.f,175.f);
  r.hasTurn=fabsf(r.turnPreview)>=(p.square?36.f:19.f);
  if(w.step(now,norm)&&w.steps>=2&&r.hasTurn&&r.manualTurn==0)
   takeTurn(r,suggestedTurn(r),now);
  return;
 }
 r.useYaw=s.calibrated&&!s.unreliable&&std::isfinite(s.heading);r.prevYaw=s.heading;
 if(r.page==Walk&&w.step(now,norm)){
  pointTip(r);captureStep(r,dbm,now);
 }
}
#include "FieldWalk.inc"
#include "FieldModel.inc"
#include "QuickWalk.inc"
#include "QuickWatch.inc"
bool needCSI(const State& r){return (r.page>=Wait&&r.page<=Live)||quickReceiver(r);}
constexpr int transit=10;
static void prompt(State& r,DSP& d,uint32_t now){
 r.seen=0;r.model.clear();r.serial=d.serial;
 go(r,Prompt,now);
}
static int target(const State& r){return r.test?r.order[r.index]:r.index%r.map.labels;}
static void next(State& r,DSP& d,uint32_t now){
 auto& c=r.model;int n=r.map.labels;
 if(!r.test){
  int label=target(r);

  if(c.learnedCount[label]<r.pass+3){
   c.learnedCount[label]=r.pass;
   if(++r.separate>=3){pause(r,"Weak activity",now);return;}
   prompt(r,d,now);flash(r,"Repeat this pass",now);return;
  }
  r.separate=0;
  if(++r.index==n*passes){
   c.fit(n);r.test=true;r.index=0;r.total=2*n+2;
   for(int i=0;i<r.total;i++)r.order[i]=i<2*n?i%n:n+i-2*n;

   uint32_t seed=now^d.frames;
   for(int i=r.total-1;i>0;i--){
    seed=1664525u*seed+1013904223u;
    std::swap(r.order[i],r.order[(seed>>8)%(i+1)]);
   }
  }

 }else{
  const int prediction=c.verdict(n);
  c.score(target(r),prediction,n);
  if(++r.index==r.total){
   c.clear();r.verified=c.passed(n);r.paused=0;go(r,Results,now);return;
  }
 }
 if(!r.test)r.pass=c.learnedCount[target(r)];
 prompt(r,d,now);
}
static void parked(State& r,const sensors::Snapshot& s,uint32_t now,
                   bool gap,uint32_t id,uint8_t fmt,DSP& d){
 auto& c=r.model;
 r.quiet=d.progress;r.check=d.checked;r.received=d.slots;
 if(r.page==Wait){
  if(s.available&&!s.calibrated&&!s.calibrating&&!r.ownZero){
   sensors::calibrate(0);r.ownZero=true;return;
  }
  if(now-r.since>35000){finishZero(r);pause(r,"Check IMU and CSI",now);return;}
  if(!s.available||!s.calibrated||!r.settled||!id||!fmt||now-r.since<10000)return;
  finishZero(r);
  r.link=id;r.format=fmt;r.poseX=s.upX;r.poseY=s.upY;r.poseZ=s.upZ;r.poseYaw=s.heading;
  r.havePose=s.calibrated;r.started=now;r.drift=0;
  d.reset();r.serial=0;r.quiet=r.check=0;
  go(r,Quiet,now);return;
 }
 if(!id||id!=r.link||(fmt&&fmt!=r.format)){pause(r,"Link changed",now);return;}
 if(!s.available||gap){pause(r,"Sensor gap",now);return;}
 float dx=s.upX-r.poseX,dy=s.upY-r.poseY,dz=s.upZ-r.poseZ;
 if(s.moving||dx*dx+dy*dy+dz*dz>.0012f||
    (r.havePose&&(!s.calibrated||fabsf(turn(s.heading-r.poseYaw))>5))){
  pause(r,"Receiver moved",now);return;
 }
 if(r.page==Quiet){
  if(d.unstable){pause(r,"Unstable baseline",now);return;}
  if(now-r.since>150000){pause(r,"Sparse CSI",now);return;}
  if(!d.qualified)return;
  r.test=false;r.index=r.pass=r.separate=0;r.total=passes*r.map.labels;
  prompt(r,d,now);return;
 }
 if(!d.qualified){pause(r,"Baseline lost",now);return;}
 if(r.page==Prompt){
  if(now-r.since>=transit*1000){
   d.gap();r.serial=d.serial;r.started=now;go(r,Record,now);
  }
  return;
 }
 if(r.page==Results){

  if(now-r.since>=5500&&!r.paused){
   d.gap();r.serial=d.serial;r.started=now;go(r,Live,now);
  }
  return;
 }
 if(d.serial==r.serial&&now-r.started<1800)return;
 bool valid=d.serial==r.serial+1&&d.valid;
 r.serial=d.serial;r.started=now;
 if(!valid){
  c.clear();r.csi=r.active=false;
  if(r.page==Live)r.history.add(now,History::Gap,c);
  if(r.page==Record){
   if(!r.test)c.learnedCount[target(r)]=r.pass;
   prompt(r,d,now);flash(r,"Gap. Repeat visit",now);
   if(++r.separate>=3)pause(r,"Sparse CSI",now);
  }
  return;
 }
 r.csi=true;r.active=d.active;
 r.level=std::clamp(int(20*d.score),0,100);

 if(r.page==Live&&!d.active){
  int sum=0;
  for(int i=0;i<52;i++)sum+=std::abs(d.tone[i]-d.reference[i]);
  if(sum>52*28){if(++r.drift>=6){pause(r,"Baseline shifted",now);return;}}
  else r.drift=0;
 }
 Vector v;int prediction=-1;
 const bool motion=d.active&&d.score>1&&v.encode(d.normalized);
 if(motion){
  if(r.test){if(r.page==Record||r.verified)prediction=c.predict(v,r.map.labels);}
  else{
   int i=target(r);
   if(c.learnedCount[i]<passes*windows)c.learned[i][c.learnedCount[i]++]=v;
  }
 }else std::memset(c.scores,0,sizeof c.scores);
 if(r.page==Record){
  if(d.active)c.activity++;
  if(prediction>=0)c.votes[prediction]++;
  if(++r.seen>=windows)next(r,d,now);
 }else{
  r.history.track(c,prediction,r.map,now);
  r.history.add(now,d.active?c.confirmed:int(History::Silent),c);
 }
}
#include "AreaControls.inc"
void tick(State& r,const sensors::Snapshot& s,uint32_t now,int dbm,DSP& d){

 if((r.page==QuickWalk||r.page==Traverse)&&(r.resuming||(r.last&&now-r.last>300))){
  r.walk.start+=std::min(now-r.last,now-r.walk.start);
  uint32_t lost=std::min(now-r.last,now-r.route.started);
  r.route.started+=lost;r.route.stride.start+=lost;r.route.samples.cut(now);r.route.gap=true;
  r.resuming=false;r.window.cut(now);r.stamp=stamp();
 }
 bool gap=r.last&&(now-r.last>300||s.fifoDrops!=r.drops);
 r.last=now;r.drops=s.fifoDrops;r.dbm=dbm;
 if(gap||!s.available||s.moving)r.stable=0;
 else if(!r.stable)r.stable=now;
 r.settled=r.stable&&now-r.stable>=140;

 if(r.queueSave&&!r.pending&&!busy()&&!r.archiving){
  r.queueSave=false;r.autoJob=request(r,true,true);
  if(!r.autoJob){r.disk=-1;flash(r,"Map in memory",now);}
 }
 if(r.pending){
  if(auto reply=replies.exchange(nullptr)){
   bool ok=reply->ok;
   r.pending=r.autoJob=false;
   if(reply->erasing)deleted911(r,*reply,now);
   else if(reply->listing)listed99(r,*reply,now);
   else if(reply->automatic&&reply->write){
    r.disk=ok?1:-1;
    if(ok)r.modified=false;
    if(!r.areas.dialog)flash(r,!ok?"Map in memory":(r.partialLog||log98::status()<0)?"Map saved. Log incomplete":"Saved to microSD",now);
   }else if(reply->write){
    if(ok){
     r.areas.currentSlot=reply->slot;
     std::memcpy(r.areas.current,reply->areaName,sizeof r.areas.current);
     r.modified=false;r.areas.dialog=Areas99::None;
     if(r.page==Replace)top(r,now);
    }
    flash(r,ok?"Area saved":"Save failed",now);
   }else if(ok&&reply->data.valid()&&(!reply->hasAtlas||reply->atlas.valid(reply->data))){
    std::fill_n(r.fingerprint,samples-8,0u);
    new(&r.field) Field98{};
    if(reply->hasAtlas)r.atlas=reply->atlas;else new(&r.atlas) Atlas{};
    r.map=reply->data;r.relative=quickRelative(r.map);
    const auto& tag=r.map.path.leg[sides-1];
    r.quickMap=r.relative||(r.map.path.n==4&&tag.yaw==0x5157&&tag.length==0x4553);
    r.fitted=true;r.modified=false;r.cacheLayer=0;r.verified=false;r.disk=1;
    r.areas={};r.canSave=false;r.readyPending=false;std::memcpy(r.areas.current,reply->areaName,sizeof r.areas.current);
    if(!reply->automatic)r.areas.currentSlot=reply->slot;
    if(r.quickMap||reply->automatic){
     go(r,Summary,now);

     r.autoWatch=r.quickMap&&!reply->automatic&&r.map.link&&r.map.csiFmt&&r.map.link==identity();
    }else top(r,now);
    if(!r.autoWatch)flash(r,"Map loaded",now);
   }else flash(r,"Area unavailable",now);
   destroy(reply);
  }
 }
 serviceAreas99(r,now);
 if(r.toast&&now-r.notice>=2300)r.toast=nullptr;
 if(r.page==Summary&&r.autoWatch){
  if(!format()&&r.map.link==identity()&&now-r.since<2600)return;
  if(!r.map.matches(identity(),format())){
   r.autoWatch=false;endJournal98(r,true);r.queueSave=r.atlas.count()>0;
  }
  else if(now-r.since>=2600){beginWatch(r,d,now);return;}
 }
 if(quickReceiver(r)){watchTick(r,s,now,gap,d);return;}
 if(needCSI(r)){
  parked(r,s,now,gap,identity(),format(),d);return;
 }
 r.link=identity();
 if(r.page==QuickWalk||r.page==Traverse)walkMotion98(r,s,now,gap);
 if(r.page==Traverse)return;
 if(r.page==QuickWalk){tickQuickWalk(r,s,now,dbm,gap);return;}
 if(r.page==Sample){
  if(now-r.since>8000){go(r,Pick,now);flash(r,"Check Wi-Fi and retry",now);return;}
  if(!r.link||r.link!=r.map.link){
   go(r,Pick,now);flash(r,"Link changed",now);return;
  }

  if(now-r.started>=150&&stamp()!=r.stamp&&dbm>-128&&dbm<0&&
     now-stamp()<550&&now-r.display>=170){
   r.display=now;r.stamp=stamp();r.dwell.data[r.dwell.n++]=int8_t(dbm);
   if(r.dwell.n==9){
    auto q=r.dwell.finish(r.cursor);
    Probe98 extra{};
    if(r.window.n)for(int k=0;k<bands;k++)
     extra.mean[k]=int8_t(lroundf(float(r.window.sums[k])/r.window.n));
    q.csi=r.window.take(now,r.map);
    auto& m=r.map;int i=0;
    while(i<m.count&&(m.sample[i].edge!=255||range2(m.sample[i].position,q.position)>225))i++;
    if(i<samples){
     if(r.quickMap&&r.atlas.count()){
      auto& a=r.atlas;auto& end=m.path.p[2];
      int slot=0;
      if(q.csi.quality()){
       extra.x=uint8_t(std::clamp(int(q.position.x)*255/std::max(1,int(end.x)),0,255));
       extra.y=uint8_t(std::clamp(int(q.position.y)*255/std::max(1,int(end.y)),0,255));
       extra.trust=250;extra.spread=q.csi;extra.rssi=q.rssi;
       extra.tilt=uint8_t(std::isfinite(s.az)?acosf(std::clamp(s.az,-1.f,1.f))/deg:90);
       while(slot<a.extra&&distance98(extra.x,extra.y,a.manual[slot].x,a.manual[slot].y)>100)slot++;
       if(slot==8){
        for(int j=1;j<8;j++)a.manual[j-1]=a.manual[j];
        slot=7;
       }
       a.manual[slot]=extra;if(slot==a.extra)a.extra++;
      }
     }
     m.sample[i]=q;if(i==m.count)m.count++;
     changed(r);r.selected=i;go(r,Inspect,now);
    }else{go(r,Pick,now);flash(r,"Map full",now);}
   }
  }
 }else if(r.page==Walk||r.page==Pivot)walkTick(r,s,now,dbm,gap);
}
static void setup(State& r,bool measured,uint32_t now){
 r.areas={};r.canSave=r.readyPending=false;
 new(&r.atlas) Atlas{};new(&r.field) Field98{};r.quickMap=r.relative=false;bool feet=r.map.feet;
 new(&r.map) Map{};r.map.feet=feet;r.walking=!measured;r.cacheLayer=0;r.fitted=r.modified=false;r.fit=Good;r.walk={};r.press=0;
 go(r,measured?Length:WalkGuide,now);
}
static void entry(State& r,int k,uint32_t now){
 auto& m=r.map;auto& p=m.path;
 int n=int(std::strlen(r.edit));
 if(k==8){if(n)r.edit[n-1]=0;return;}
 if(k!=13){
  bool num=(k>='0'&&k<='9')||(k=='.'&&!std::strchr(r.edit,'.'));
  if(r.page==Name?(k>=32&&k<=126&&n<11):(num&&n<6)){
   r.edit[n]=char(k);r.edit[n+1]=0;
  }
  return;
 }
 if(r.page==Name){
  auto& a=r.draft[r.index];
  while(n&&r.edit[n-1]==' ')r.edit[--n]=0;
  if(!n&&a.name[0])std::memcpy(r.edit,a.name,sizeof a.name);
  if(!r.edit[0]){flash(r,"Enter a zone name",now);return;}
  for(int i=0;i<r.index;i++)if(!std::strcmp(r.draft[i].name,r.edit)){
   flash(r,"Use a unique name",now);return;
  }
  std::memcpy(a.name,r.edit,sizeof r.edit);
  if(++r.index<r.total){
   suggested(r);go(r,Place,now);
  }else{
   m.receiver=r.tip;m.labels=r.total;std::memcpy(m.zone,r.draft,sizeof r.draft);
   changed(r);go(r,Park,now);
  }
  return;
 }
 float v=std::strtof(r.edit,nullptr)*(m.feet?30.48f:100);
 if(!(v>=20&&v<6000.5f)){flash(r,m.feet?"0.7 to 196 ft":"0.2 to 60 m",now);return;}
 auto cm=uint16_t(lroundf(v));
 if(r.page==Length){p.leg[0].length=cm;go(r,Width,now);}
 else if(r.page==Width){
  p.n=4;p.leg[2]={1800,p.leg[0].length,0};p.leg[1]={900,cm,0};p.leg[3]={-900,cm,0};
  closeLoop(r,now);
 }else if(r.previous==Review){
  p.leg[r.leg].length=cm;int i=r.leg;closeLoop(r,now);r.leg=i;
 }else if(r.previous==Pivot){
  auto old=p.leg[p.n-1].length;p.leg[p.n-1].length=cm;
  if(p.trace(false)!=Good){p.leg[p.n-1].length=old;p.trace(false);flash(r,"Length out of range",now);return;}
  r.tip=p.p[p.n];m.project();r.walk={};r.walk.start=now;resetTurn(r,now);go(r,Pivot,now);
 }else append(r,cm,now);
}
static void startTraining(State& r,DSP& d,uint32_t now){
 if(!identity()){flash(r,"Connect Wi-Fi",now);return;}
 new(&r.model) Recognition{};new(&r.history) History{};if(!r.relative)r.history.layout(r.map);
 r.active=r.csi=r.verified=false;r.paused=0;r.stable=0;r.settled=false;r.quiet=r.check=0;
 d.reset();go(r,Wait,now);
}
static Point nextReading(const State& r);
static void pickNext(State& r,uint32_t now){
 if(r.map.count>=samples){
  if(r.page==Inspect&&r.map.sample[r.selected].edge==255){
   r.cursor=r.map.sample[r.selected].position;r.hinted=false;go(r,Pick,now);
   flash(r,"Enter to remeasure",now);return;
  }
  flash(r,"48 points. Map full",now);return;
 }
 r.cursor=nextReading(r);r.hinted=true;go(r,Pick,now);
}
bool key(State& r,int k,uint32_t now,DSP& d){
 auto& m=r.map;auto& p=m.path;
 if(r.areas.dialog){keyArea99(r,k,now);return true;}
 if(r.pending&&!r.autoJob)return true;
 if(r.autoJob&&r.page!=Watching&&r.page!=Summary)return true;
 if(r.autoJob&&r.page==Summary&&k==9)return true;
 if(r.page==RoomHome){
  if(stationaryOnly()){
   if(k==13||k==' ')beginWatch(r,d,now);
   return !(k==27||k==LEFT||k==RIGHT||(k>='1'&&k<='8'&&k!='4'));
  }
  if(k=='n'||k=='N'){newArea99(r,now);return true;}
  if(k=='l'||k=='L'){
   if(r.modified){flash(r,"Save this map first",now);return true;}
   if(!request(r,false,true))flash(r,"Storage busy",now);
   return true;
  }
  if(k==9){go(r,r.fitted?MapMenu:Start,now);return true;}
  if(k==UP||k==DOWN){r.row=(r.row+(k==DOWN?1:2))%3;return true;}
  if(k==13||k==' '){
   if(r.row==2)areas99(r,false,now);
   else if(r.row)beginWatch(r,d,now);
   else if(r.fitted)go(r,Summary,now);
   else{startQuickWalk(r,now);r.quickMap=true;}
   return true;
  }
  if(k==27||k==LEFT||k==RIGHT||(k>='1'&&k<='8'&&k!='4')){
   if(r.modified){go(r,Replace,now);r.row=3;return true;}
   return false;
  }
  return true;
 }
 if(r.page==Traverse){
  if(k==27||k==' ')endAcross98(r,now,false);
  else if(k==13&&now-r.route.started>=210)endAcross98(r,now,true);
  return true;
 }
 if(r.page==QuickWalk){
  if(k==27){
   if(r.map.path.n){r.previous=QuickWalk;go(r,Cancel,now);}
   else{endJournal98(r,false);go(r,RoomHome,now);}
  }else if((k==13||k==' ')&&now-r.walk.start>=210)markQuickWalk(r,now);
  return true;
 }
 if(r.page==Summary){
  if(k!=UP&&k!=DOWN&&k!=13&&k!=' '&&k!=9&&k!=27)return true;
  if(k!=13&&k!=' '&&r.archiving){endJournal98(r,true);r.queueSave=r.atlas.count()>0;}
  r.autoWatch=false;
  if((k==UP||k==DOWN)&&(m.profiles()||r.atlas.count())){r.row^=1;return true;}
  if(k==13||k==' ')beginWatch(r,d,now);
  else if(k==9)go(r,MapMenu,now);
  else if(k==27)go(r,RoomHome,now);
  return true;
 }
 if(quickReceiver(r)){
  if(k==27){
   if(r.archiving){endJournal98(r,true);r.queueSave=r.atlas.count()>0;}
   d.reset();go(r,r.fromSummary?Summary:RoomHome,now);if(r.page==RoomHome)r.row=1;
  }else if((r.page==Watching||r.canSave)&&r.fromSummary&&k==13){
   areas99(r,!r.areas.current[0],now);
  }
  return true;
 }
 if(k==27&&r.page==Start){go(r,RoomHome,now);return true;}
 if(k==27&&r.page==MapMenu&&r.quickMap){go(r,Summary,now);return true;}
 if(r.page==Replace&&r.row==3){
  if(k=='d'||k=='D'){r.fitted=r.modified=false;go(r,r.quickMap?RoomHome:Start,now);return true;}
  if(k==13)areas99(r,true,now);else top(r,now);
  return true;
 }
 if((r.page==Start||r.page==MapMenu)&&(k==LEFT||k==RIGHT||k==27||(k>='1'&&k<='8'&&k!='4'))){
  if(!r.modified)return false;
  go(r,Replace,now);r.row=3;return true;
 }
 if(k==27){
  if(r.page==Replay){go(r,Paused,now);return true;}
  if(r.page==Cancel){
   if(r.previous==QuickWalk){
    r.route.started+=now-r.since;r.route.stride.start+=now-r.since;
    r.route.samples.cut(now);r.route.gap=true;
    r.walk.start+=now-r.since;r.walk.gap();r.last=now;r.stamp=stamp();
   }
   go(r,r.previous,now);return true;
  }
  if(r.page==Tape){go(r,r.previous,now);return true;}
  if(r.page==Count){go(r,Walk,now);return true;}
  if(r.page==Sample){go(r,Pick,now);return true;}
  if(r.page==Name){go(r,Place,now);return true;}
  if(r.page==Replace){go(r,MapMenu,now);return true;}
  if(r.page==Width){go(r,Length,now);return true;}
  if(r.page>=Walk&&r.page<=Review&&p.n&&r.walking){
   r.previous=r.page;go(r,Cancel,now);return true;
  }
  if(needCSI(r))d.reset();
  top(r,now);return true;
 }
 if(text(r)){entry(r,k==DOWN&&r.page!=Name?'.':k,now);return true;}
 if(k>='A'&&k<='Z')k+=32;
 bool enter=k==13;
 int nav=(k==DOWN)-(k==UP),h=(k==RIGHT)-(k==LEFT);
 if((k=='f'||k==9)&&(r.page==Start||r.page==Setup||r.page==MapMenu||r.page==Coverage||r.page==Variation||r.page==CsiField)){
  m.feet=!m.feet;return true;
 }
 if(k=='i'&&(r.page==MapMenu||r.page==Inspect||r.page==Variation||r.page==Coverage||r.page==CsiField)){
  go(r,Findings,now);return true;
 }
 if(enter&&(r.page==Walk||r.page==Pivot||r.page==Review)){
  if(r.press&&now-r.press<135)return true;
  r.press=now;
 }
 switch(r.page){
 case Start:
  r.row=(r.row+nav+3)%3;
  if(enter){if(r.row==2)areas99(r,false,now);else setup(r,r.row==1,now);}
  break;
 case WalkGuide:if(enter)go(r,Setup,now);break;
 case Setup:
  if(nav)p.square=!p.square;
  if(h)p.stride=std::clamp(int(p.stride)+h,30,140);
  if(enter)resumeLeg(r,0,now);
  break;
 case Walk:
  if(k==8||k=='u'){undo(r,now);break;}
  if(h&&p.n){

   r.walk.heading=turn(p.leg[p.n-1].yaw*.1f+90.f*h);
   pointTip(r);
   for(int j=0;j<m.count;j++)if(m.sample[j].edge==p.n){
    auto& q=m.sample[j];auto a=p.p[p.n];float len=q.step*p.stride;
    q.position=point(a.x+len*cosf(r.walk.heading*deg),a.y+len*sinf(r.walk.heading*deg));
   }
   flash(r,h<0?"Turn set left":"Turn set right",now);
  }else if(nav){
   r.walk.steps=std::clamp(int(r.walk.steps)-nav,0,80);
   trimSteps(r,p.n,r.walk.steps);pointTip(r);r.walk.gap();r.walk.last=now;
  }else if(k=='l'){r.previous=Walk;go(r,Tape,now);}
  else if(k=='c'&&p.n>=3&&!r.walk.steps){
   dropped(r);closeLoop(r,now);
  }else if(enter||k=='c'){
   append(r,0,now);
   if(k=='c'&&r.page==Pivot&&p.n>=3)closeLoop(r,now);
  }
  break;
 case Count:
  if(nav||h)r.countEdit=std::clamp(int(r.countEdit)-nav+h,1,80);
  if(k>='1'&&k<='9')r.countEdit=k-'0';
  if(enter){r.walk.steps=r.countEdit;pointTip(r);go(r,Walk,now);append(r,0,now);}
  else if(k=='l'){r.previous=Walk;go(r,Tape,now);}
  break;
 case Pivot:
  if(k==8||k=='u'){undo(r,now);break;}
  if(k=='l'){r.previous=Pivot;go(r,Tape,now);}
  else if(k=='c'){
   if(p.n>=3)closeLoop(r,now);else flash(r,"Mark at least 3 walls",now);
  }else if(h||k==UP)takeTurn(r,h*90.f,now);
  else if(!p.square&&(k=='+'||k=='='||k=='-')){
   float value=std::clamp(suggestedTurn(r)+(k=='-'?-5:5),-165.f,165.f);
   if(fabsf(value)<15)value=k=='-'?-15.f:15.f;
   r.manualTurn=value;
  }else if(enter)takeTurn(r,suggestedTurn(r),now);
  break;
 case Review:
  r.leg=(r.leg+nav+p.n)%p.n;
  if(h&&r.walking){
   int i=r.leg;auto& e=p.leg[i];
   if(e.length){flash(r,"L  Edit measured length",now);break;}
   uint8_t count=e.steps;
   e.steps=std::clamp(int(e.steps)+h,1,80);
   if(p.trace(false)!=Good)e.steps=count;
   trimSteps(r,i,e.steps);
   closeLoop(r,now);r.leg=i;
  }else if(k=='l'){r.previous=Review;go(r,Tape,now);}
  else if((k=='u'||k==8)&&r.walking)undo(r,now);
  else if(enter&&r.fit==Good){
   r.fitted=true;m.project();changed(r);go(r,MapMenu,now);
  }
  break;
 case Cancel:
  if(enter){if(r.previous==QuickWalk)endJournal98(r,false);finishZero(r);go(r,r.previous==QuickWalk?RoomHome:Start,now);}
  break;
 case MapMenu:
  r.row=(r.row+nav+8)%8;
  if(enter)switch(r.row){
   case 0:go(r,Coverage,now);break;
   case 1:go(r,Findings,now);break;
   case 2:pickNext(r,now);break;
   case 3:r.total=m.labels?m.labels:2;go(r,ZoneGuide,now);break;
   case 4:go(r,Variation,now);break;
   case 5:areas99(r,true,now);break;
   case 6:areas99(r,false,now);break;
   case 7:go(r,Replace,now);break;
  }
  break;
 case Findings:
  r.row=(r.row+nav+h+3)%3;
  if(enter||k=='m')pickNext(r,now);
  break;
 case Coverage:case Variation:case CsiField:{
  if(nav){
   int n=m.profiles()?3:2,here=r.page==Coverage?0:r.page==Variation?1:2;
   int next=(here+nav+n)%n;
   go(r,next==0?Coverage:next==1?Variation:CsiField,now);
  }
  int selected=0;
  if(r.page==CsiField)while(selected<m.count&&!m.sample[selected].csi.quality())selected++;
  if(r.page==Variation)while(selected<m.count&&m.sample[selected].count<7)selected++;
  if(k=='m'||(enter&&selected==m.count)){pickNext(r,now);}
  else if(enter){r.selected=selected;go(r,Inspect,now);}
  break;
 }
 case Inspect:
  r.selected=(r.selected+nav+h+m.count)%m.count;
  if(k=='m'||k=='n'){pickNext(r,now);}
  else if(enter)go(r,Coverage,now);
  break;
 case Pick:
  selectPoint(r,k);
  if(enter){
   if(!p.inside(r.cursor)){flash(r,"Choose inside",now);break;}
   if(!r.link||(m.link&&r.link!=m.link)){flash(r,"Use the same AP",now);break;}
   m.link=r.link;r.dwell.n=0;r.started=now;r.stamp=stamp();go(r,Sample,now);
  }
  break;
 case ZoneGuide:if(enter)go(r,LabelCount,now);break;
 case LabelCount:
  if(nav||h)r.total=5-r.total;
  if(k=='r'&&m.labels)go(r,Park,now);
  if(enter){
   r.index=-1;std::memcpy(r.draft,m.zone,sizeof m.zone);
   suggested(r);go(r,Place,now);
  }
  break;
 case Place:
  selectPoint(r,k);
  if(enter){
   if(!p.inside(r.cursor)){flash(r,"Choose inside",now);break;}
   if(r.index<0){
    r.tip=r.cursor;r.index=0;suggested(r);
   }else{
    for(int i=0;i<r.index;i++)if(range2(r.cursor,r.draft[i].p)<6400){
     flash(r,"Space zones apart",now);return true;
    }
    r.draft[r.index].p=r.cursor;go(r,Name,now);
   }
  }
  break;
 case Park:case Paused:
  if(r.page==Paused&&r.history.count&&nav){go(r,Replay,now);break;}
  if(enter)go(r,Timing,now);
  break;
 case Timing:
  if(enter)startTraining(r,d,now);
  break;
 case Results:
  if(nav)r.row=(r.row+nav+m.labels+2)%(m.labels+2);
  if(enter){
   d.gap();r.serial=d.serial;r.started=now;go(r,Live,now);
  }
  break;
 case Live:case Replay:
  if(k=='r'&&r.page==Live){r.paused=1;r.model.clear();r.history.add(now,History::Gap,r.model);go(r,Results,now);}
  else if(enter)r.history.offset=0;
  else r.history.offset=std::clamp(r.history.offset-nav-h,0,std::max(0,r.history.count-1));
  break;
 case Replace:
  if(enter&&!r.row){r.fitted=false;r.modified=false;r.areas={};go(r,RoomHome,now);}
  break;
 default:break;
 }
 return true;
}
namespace ink {
using ui::Color;using ui::rgb;
constexpr Color ice=rgb(0xf2f7ff),blue=rgb(0x54dfff),green=rgb(0x6ef4c8),
 warm=rgb(0xffbb6d),muted=rgb(0x9eb4cc),grid=rgb(0x223852),night=rgb(0x040913);
}
static void meter(ui::Scene& s,int x,int y,int w,int level,ui::Color color){
 s.box(x,y,w,4,ink::grid,2);
 if(level>0)s.box(x,y,std::clamp(w*level/100,3,w),4,color,2);
}
static void metric(char* out,size_t cap,float v,bool feet,bool area=false){
 float value=v*(feet?(area?10.76391f:3.28084f):1.f);
 snprintf(out,cap,area?"%.1f %s2":"%.2f %s",value,feet?"ft":"m");
}
static const char* targetName(const State& r,int k){
 return k<r.map.labels?r.map.zone[k].name:k==r.map.labels?"Stay still":"Other area";
}
static void legend(ui::Scene& s,bool mad){
 static constexpr uint32_t stops[][6]={{0x182e66,0x2658b1,0x177d9f,0x1da89e,0x7bdda8,0xffda7a},
  {0x18204b,0x46449e,0x99459d,0xea537e,0xff9357,0xffdf81}};
 auto pal=stops[int(mad)];
 for(int j=0;j<20;j++)
  s.box(151+4*j,64,4,4,ui::mix(ui::rgb(pal[j/4]),ui::rgb(pal[j/4+1]),4*(j%4)));
 s.text(151,78,mad?"0":"-90",ui::Mini,ink::muted);
 s.text(231,78,mad?"6+":"-30",ui::Mini,ink::muted,40,2);
}
#include "SignalInsights.inc"
static void floorHeat98(State& r,Frame& f,bool spread){

 auto& p=r.map.path;
 int w=std::max(1,int(p.p[2].x)),h=std::max(1,int(p.p[2].y));
 for(int j=0;j<18;j++)for(int i=0;i<29;i++){
  Point at=f.world(3+5*i,27+5*j);
  auto& pixel=r.cache[j][i];pixel=0;
  if(at.x<0||at.x>w||at.y<0||at.y>h)continue;
  int x=int(at.x)*255/w,y=int(at.y)*255/h;
  float mass=0,total=0;
  auto add=[&](int dd,float trust,float value){
   if(dd>=56*56)return;
   float slope=1.f-dd/(56.f*56.f);
   float weight=trust*slope*slope/(90+dd);
   mass+=weight;total+=weight*value;
  };
  for(int k=0;k<legs98;k++)for(int a=0;a<r.atlas.n[k];a++){
   auto& v=r.atlas.point[k][a];int dd=distance98(x,y,v.x,v.y);
   if(dd<56*56)add(dd,v.trust,spread?v.spread.level():float(v.rssi));
  }
  for(int j=0;j<r.map.count;j++){
   auto& v=r.map.sample[j];if(v.edge!=255||(spread&&!v.csi.quality()))continue;
   add(distance98(x,y,int(v.position.x)*255/w,int(v.position.y)*255/h),255,
       spread?v.csi.level():float(v.rssi));
  }
  if(mass>0){
   float v=total/mass;
   pixel=1+uint8_t(std::clamp(spread?42.f*v:4.23f*(v+90.f),0.f,254.f));
  }
 }
}
static void plot(State& r,ui::Scene& s,uint32_t now){
 using namespace ink;
 auto& m=r.map;auto& p=m.path;
 bool open=r.page==Walk||r.page==Pivot||(r.page==Review&&r.fit!=Good);
 Frame f(p,open?r.tip:Point{});
 sigplot::Room g{};
 g.phase=uint8_t(now/5);
 g.layer=open?0:3;
 for(int j=0;j<p.n;j++)g.corner[g.corners++]=f.screen(p.p[j]);
 if(open){
  g.corner[g.corners++]=f.screen(p.p[p.n]);
  if(r.page==Walk&&r.walk.steps)g.corner[g.corners++]=f.screen(r.tip);
 }
 bool dense=(r.page==Summary||r.page==CsiField||r.page==Coverage)&&r.quickMap&&r.atlas.count();
 bool csi=r.page==CsiField||(r.page==Summary&&!r.row&&(dense||m.profiles()));
 bool field=csi||r.page==Summary||r.page==Coverage||r.page==Variation||r.page==Inspect||
            r.page==Pick||r.page==Sample;
 int high=-129,best=-1;bool mad=r.page==Variation;
 if(field){
  g.layer=(mad||csi)?2:1;
  const int key=dense?(csi?6:5):csi?4:g.layer;
  if(r.cacheLayer!=key){
   if(dense)floorHeat98(r,f,csi);
   else for(int y=0;y<18;y++)for(int x=0;x<29;x++)
    r.cache[y][x]=m.heat(f.world(3+x*5,27+y*5),mad,csi);
   r.cacheLayer=key;
  }
  std::memcpy(g.heat,r.cache,sizeof r.cache);
 }
 if(dense){
  int step=std::max(1,(r.atlas.count()+39)/40),z=0;
  auto dot=[&](Point at,int v,bool draw){
   auto a=f.screen(at);
   if(draw&&g.samples<48)g.sample[g.samples++]=a;
   if(v>high){best=0;high=v;g.best=a;}
  };
  for(int k=0;k<legs98;k++)for(int j=0;j<r.atlas.n[k];j++){
   auto& v=r.atlas.point[k][j];
   Point where=point(p.p[2].x*v.x/255.f,p.p[2].y*v.y/255.f);
   dot(where,csi?int(lroundf(v.spread.level()*100)):int(v.rssi),!(z++%step));
  }
  for(int j=0;j<m.count;j++){
   auto& v=m.sample[j];
   if(v.edge==255&&(!csi||v.csi.quality()))
    dot(v.position,csi?int(lroundf(v.csi.level()*100)):int(v.rssi),true);
  }
 }else if(open||field){
  for(int j=0;j<m.count;j++){
   auto& q=m.sample[j];if((mad&&q.count<7)||(csi&&!q.csi.quality()))continue;
   g.sample[g.samples++]=f.screen(q.position);
   int v=csi?int(lroundf(100*q.csi.level())):mad?int(q.mad):int(q.rssi);
   if(v>high){best=j;high=v;}
  }
  if(r.page==Inspect)g.best=f.screen(m.sample[r.selected].position);
  else if(r.page==Pick||r.page==Sample)g.best=f.screen(r.cursor);
  else if(!open&&best>=0)g.best=f.screen(m.sample[best].position);
 }
 if(r.page==Review)g.best=f.screen(p.p[r.leg]);
 if(r.page==Place){
  if(r.index>=0)g.base=f.screen(r.tip);
  for(int j=0;j<r.index;j++)g.zone[g.zones++]=f.screen(r.draft[j].p);
  g.best=f.screen(r.cursor);
 }
 auto past=r.history.count?&r.history.ago(r.history.offset):nullptr;
 if(r.page==Live||r.page==Replay||r.page==Park||r.page==Paused){
  g.base=f.screen(m.receiver);
  for(int j=0;j<m.labels;j++)g.zone[g.zones++]=f.screen(m.zone[j].p);
  if((r.page==Live||r.page==Replay)&&past&&past->zone>=0&&past->zone<m.labels){
   g.winner=past->zone;
   g.score[g.winner]=past->score[g.winner];
  }
 }
 sigplot::draw(s,g);
 for(int i=0;i<g.zones;i++){
  auto a=g.zone[i];char label[]={char('A'+i),0};bool on=i==g.winner;
  s.box(a.x-6,a.y-7,13,14,on?green:night,5);
  s.text(a.x,a.y,label,ui::Mini,on?night:(i==0?green:i==1?blue:ui::rgb(0xc496ff)),12,1);
 }
 s.box(144,30,1,79,grid);
 auto line=[&](int y,const char* t,ui::Color color,bool big=false){
  char out[42];auto face=big&&ui::width(t,ui::Bold)<84?ui::Bold:ui::Mini;
  s.text(151,y,ui::ellipsize(out,t,face,85),face,color,85);
 };
 char b[40]{};
 switch(r.page){
 case Walk:
  snprintf(b,sizeof b,"Wall %d",p.n+1);line(36,b,muted);
  metric(b,sizeof b,r.walk.steps*p.stride*.01f,m.feet);line(54,b,green,true);
  snprintf(b,sizeof b,"%d step%s",int(r.walk.steps),r.walk.steps==1?"":"s");line(75,b,ice);
  line(98,"Up / Down +/-",blue);
  break;
 case Pivot:{
  float delta=suggestedTurn(r);
  if(p.n>=sides){
   line(36,"16 marks",muted);line(54,"Finish",green,true);line(76,"C  Close",blue);break;
  }
  if(p.n>=3&&p.error<=125&&p.perimeter>0&&
     range2(p.p[0],p.p[p.n])<.016f*p.perimeter*p.perimeter){
   line(36,"Near start",green);line(54,"C  Finish",ice,true);
   line(76,"or continue",muted);line(97,"with arrows",blue);break;
  }
  line(36,r.manualTurn?"Set angle":r.hasTurn?"Detected":"Suggested",muted);
  line(54,delta<0?"Left":"Right",green,true);
  if(p.square)line(76,"Enter to go",ice);
  else{snprintf(b,sizeof b,"%d deg",int(lroundf(fabsf(delta))));line(76,b,ice);}
  if(r.walk.steps){snprintf(b,sizeof b,"%d steps",r.walk.steps);line(97,b,blue);}
  else line(97,p.square?"or arrows":"Enter to go",blue);
  break;
 }
 case Review:
  if(r.fit!=Good){
   static const char* errors[]={"","Too few sides","Out of range","Gap too large","Check lengths","Crossed path"};
   line(36,errors[r.fit],warm);
  }else line(36,p.measured()?"Area":"Walked area",muted);
  if(r.fit==Good){metric(b,sizeof b,p.area,m.feet,true);line(54,b,green,true);}
  snprintf(b,sizeof b,"Gap %.1f%%",p.error*.1f);line(74,b,warm);
  snprintf(b,sizeof b,"#%d %.2f %s",r.leg+1,p.leg[r.leg].cm(p.stride)/(m.feet?30.48f:100.f),m.feet?"ft":"m");
  line(98,b,ice);
  break;
 case Summary:{
  line(36,r.relative?"Room shape":"Est. area",muted);
  if(r.relative)line(55,"Relative",blue,true);
  else{metric(b,sizeof b,p.area,m.feet,true);line(55,b,green,true);}
  if(best<0){line(79,"No Wi-Fi",warm);line(98,"Map only",muted);}
  else if(csi){
   line(78,"Peak change",muted);
   snprintf(b,sizeof b,"%.1f dB",high*.01f);line(98,b,warm,true);
  }else{
   line(78,"Best signal",muted);
   snprintf(b,sizeof b,"%d dBm",high);line(98,b,green,true);
  }
  break;
 }
 case Coverage:case Variation:case CsiField:
  if(csi){
   line(36,"Peak change",muted);
   snprintf(b,sizeof b,"%.1f dB",high*.01f);line(51,b,ice,true);
   legend(s,true);line(100,"Walk + marks",green);break;
  }
  line(36,mad?"Max spread":"Strongest",muted);
  snprintf(b,sizeof b,"%d %s",high,mad?"dB":"dBm");line(51,best<0?"No samples":b,ice,true);
  legend(s,mad);
  metric(b,sizeof b,p.area,m.feet,true);line(100,r.relative?"Relative":b,green,true);break;
 case Inspect:{
  auto q=m.sample[r.selected];
  snprintf(b,sizeof b,"Point %d / %d",r.selected+1,int(m.count));line(36,b,muted);
  snprintf(b,sizeof b,"%d dBm",int(q.rssi));line(54,b,ice,true);
  snprintf(b,sizeof b,"Spread %d dB",int(q.mad));line(76,q.count>1?b:"One sample",warm);
  if(q.csi.quality()){snprintf(b,sizeof b,"CSI %.1f dB",q.csi.level());line(97,b,blue);}
  else line(97,q.edge==255?"Marked":p.leg[q.edge].length?"On edge":"Est. position",blue);
  break;
 }
 case Sample:
  line(37,"Measuring",green);
  snprintf(b,sizeof b,"%d of 9",r.dwell.n);line(58,b,ice,true);
  meter(s,151,75,80,100*r.dwell.n/9,blue);line(97,"Fresh RSSI",muted);break;
 case Place:case Pick:{
  bool ok=p.inside(r.cursor);
  snprintf(b,sizeof b,"Zone %c",'A'+std::max(0,r.index));
  line(37,r.page==Pick?"Stand here":r.index<0?"Receiver":b,muted);
  if(r.relative){
   line(55,"Relative",blue);line(74,"position",ice);
  }else{
   metric(b,sizeof b,r.cursor.x*.01f,m.feet);line(55,b,blue,true);
   metric(b,sizeof b,r.cursor.y*.01f,m.feet);line(74,b,ice,true);
  }
  line(97,!ok?"Outside":r.hinted?"Suggested":"X / Y",ok?muted:warm);
  break;
 }
 case Live:case Replay:{
  int winner=past?past->zone:int(History::Gap);
  if(!r.verified){
   line(36,"Link only",warm);
   line(55,winner==History::Gap?"No sample":winner==History::Silent?"Quiet":"Activity",ice,true);
   meter(s,151,72,80,r.level,blue);line(96,"R  Results",muted);break;
  }
  line(36,winner==History::Gap?"Sparse CSI":winner==History::Silent?"Quiet":winner>=0?"Likely zone":"Unresolved",winner>=0?green:warm);
  for(int j=0;j<m.labels;j++){
   snprintf(b,sizeof b,"%c  %s",'A'+j,m.zone[j].name);
   line(51+21*j,b,winner==j?green:ice);
   meter(s,151,58+21*j,80,past&&winner>=-1?past->score[j]*100/255:0,
         j==0?green:j==1?blue:ui::rgb(0xc496ff));
  }
  break;
 }
 case Park:case Paused:
  line(36,r.page==Park?"Set down":"Paused",r.page==Park?green:warm);
  line(56,r.page==Park?"At blue ring":r.reason?r.reason:"Recheck",ice);
  line(76,"Keep still",muted);line(97,"60s quiet",blue);break;
 default:break;
 }
}
static void trail(State& r,ui::Scene& s,uint32_t now){
 auto& h=r.history;
 static constexpr ui::Color pal[]={ink::night,ink::grid,ink::warm,ink::green,ink::blue,ui::rgb(0xc496ff)};
 s.box(10,114,220,5,ink::night);

 int mode=History::Gap,from=0;
 for(int j=0;j<=60;j++){
  int z=j<h.count?h.ago(j).zone:int(History::Gap);
  if(z==mode)continue;
  if(mode!=History::Gap)s.box(230-j*220/60,114,j*220/60-from*220/60,5,pal[mode+3]);
  mode=z;from=j;
 }
 if(h.offset)s.box(228-h.offset*220/60,112,2,9,ink::ice);
 char a[54]{};
 if(h.offset||r.page==Replay)snprintf(a,sizeof a,"%lus ago     %s",(unsigned long)((now-h.ago(h.offset).ms)/1000),r.page==Live?"Enter  Live":"Esc  Back");
 else{
  char transition[24];
  snprintf(transition,sizeof transition,"%lus",(unsigned long)(h.count?(now-h.ago(h.count-1).ms)/1000:0));
  if(h.count&&h.ago(0).zone>=0){
   for(int i=1;i<h.count;i++){
    const auto& q=h.ago(i);
    if(q.zone<=History::Silent||now-q.ms>8000)break;
    if(q.zone>=0&&q.zone!=h.ago(0).zone){
     snprintf(transition,sizeof transition,"%c to %c   %lus",'A'+q.zone,'A'+h.ago(0).zone,
              (unsigned long)((now-q.ms)/1000));break;
    }
   }
  }
  snprintf(a,sizeof a,"%s    Up  History    R  Tests",transition);
 }
 s.text(120,127,a,ui::Mini,ink::muted,231,1);
}
#include "FieldView.inc"
void view(State& r,ui::Scene& s,uint32_t now){
 using namespace ink;
 auto& m=r.map;auto& p=m.path;
 auto age=now-r.since;
 char buf[54]{},stat[30]{};
 auto title=[&](const char* t,const char* tag){header(s,t,tag,blue);};
 auto center=[&](int y,const char* t,ui::Color color,bool big=false){
  s.text(120,y,t,big&&ui::width(t,ui::Bold)<220?ui::Bold:ui::Mini,color,224,1);
 };
 auto foot=[&](const char* t){
  s.box(8,115,224,1,grid);
  center(125,r.toast?r.toast:t,r.toast?warm:muted);
 };
 auto panel=[&](const char* top,const char* main,const char* hint){
  center(39,top,muted);
  s.surface(18,51,204,35,10,ui::rgb(0x132c40),ui::rgb(0x0c1d2e),grid);
  center(69,main,green,true);center(101,hint,ice);
 };
#include "AreaView.inc"
 switch(r.page){
#include "QuickView.inc"
 case Start:case MapMenu:{
  bool saved=r.page==MapMenu;
  if(saved)snprintf(stat,sizeof stat,"%d pts%s",int(m.count),r.modified?" *":"");
  else snprintf(stat,sizeof stat,"%s",m.feet?"Feet":"Metres");
  title(saved?"Room layers":"More options",stat);
  static const char* start[]={"Custom walk","Set dimensions","Open saved room"};
  static const char* layers[]={"Coverage","Findings","Add reading","Motion zones","Variation","Save area","Saved areas","New area"};
  int n=saved?8:3,first=std::clamp(r.row-1,0,n-3);
  for(int k=first;k<first+3;k++){
   bool on=k==r.row;int y=42+28*(k-first);
   if(on)s.surface(7,y-13,220,26,8,ui::rgb(0x103544),ui::rgb(0x102937),ui::rgb(0x225967));
   snprintf(buf,sizeof buf,"%02d",k+1);s.text(17,y,buf,ui::Mini,on?green:muted);
   s.text(42,y,saved?layers[k]:start[k],on?ui::Bold:ui::Body,on?ice:muted,167);
   if(on)s.text(211,y,">",ui::Mini,green);
  }
  if(saved){s.box(232,31,2,77,grid);s.box(232,31+r.row*67/7,2,10,green);}
  foot("Up / Down    Enter    F  Units");break;
 }
 case WalkGuide:case ZoneGuide:case Timing:{
  bool walk=r.page==WalkGuide,prep=r.page==ZoneGuide;
  title(walk?"Trace a room":prep?"Motion zones":"Timed walks",walk?"Survey":prep?"Setup":"Get ready");
  const char* steps[4]={
   walk?"Start at a corner. Walk a wall.":prep?"Mark where the device will rest.":"Keep the room quiet for 60s.",
   walk?"Enter marks a point as you walk.":prep?"Pick separate areas to walk in.":"10s travel. Walk for 6s on cue.",
   walk?"Left / Right turn. Up goes straight.":prep?"Name each. Keep the ADV fixed.":"Other area = outside all zones.",
   walk?"At the start again? Enter then C.":prep?"Follow the timed walking test.":"Pass blind checks to go live."};
  for(int j=0;j<4;j++){
   int y=37+j*22;
   s.box(9,y-8,17,17,grid,6);char v[]={char('1'+j),0};
   s.text(17,y,v,ui::Mini,green,12,1);s.text(33,y,steps[j],ui::Mini,ice,204);
  }
  foot(r.page==Timing?"Enter  Start    Esc  Back":"Enter  Continue    Esc  Back");
  break;
 }
 case Setup:
  title("Walk survey","Set stride");
  metric(buf,sizeof buf,p.stride*.01f,m.feet);
  panel(p.square?"Square turns":"Free angles",buf,"Enter to start at your first corner");
  foot("Up  Shape    Left / Right  Step    Enter");break;
 case Length:case Width:case Tape:
  title("Wall length",m.feet?"Feet":"Metres");
  snprintf(buf,sizeof buf,"%s_",r.edit);
  panel(r.page==Length?"First side":r.page==Width?"Second side":"Measured edge",buf,
        "Use a measured distance");
  foot("Enter  Set    Esc  Back");break;
 case Count:
  title("Step count","Manual");
  snprintf(buf,sizeof buf,"%d step%s",r.countEdit,r.countEdit==1?"":"s");
  panel("No steps counted",buf,"Up / Down to adjust");
  foot("Enter  Mark    L  Length    Esc  Back");break;
 case Walk:
  snprintf(stat,sizeof stat,"%d points",int(m.count));
  title("Walk survey",stat);
  plot(r,s,now);
  foot("Enter  Mark    L  Length    U  Undo");break;
 case Pivot:
  snprintf(stat,sizeof stat,"Mark %d",int(p.n));
  title(p.n==sides?"Finish walk":"Next direction",stat);
  plot(r,s,now);
  foot(p.n>=sides?"C  Close loop    U  Undo":p.n>=3?"C  Close    U  Undo    L  Edit":p.square?
       "Left / Right    Up  Straight    U  Undo":"Left / Right    Up  Straight    +/-  Angle");break;
 case Review:
  title("Check outline",p.measured()?"Measured":"Estimated");plot(r,s,now);
  foot(!r.walking?"Up  Edge    L  Edit    Enter  Use":r.fit==Good?
       "Up  Edge    L  Edit    Enter  Use":"Left / Right  Steps    L  Fix    U  Undo");break;
 case Findings:{
  const char* names[]={"Signal range","Best spot","Most variable"};
  snprintf(stat,sizeof stat,"%d / 3",r.row+1);
  title(names[r.row],stat);insights(r,s,now);
  foot(m.count==samples?"Up / Down    Esc  Back":"Up / Down    Enter  Next point");break;
 }
 case Coverage:case Variation:case CsiField:{
  int pts=0;for(int j=0;j<m.count;j++)if(r.page==CsiField?bool(m.sample[j].csi.quality()):r.page==Coverage||m.sample[j].count>=7)pts++;
  snprintf(stat,sizeof stat,"%d point%s",pts,pts==1?"":"s");title(r.page==CsiField?"CSI change":r.page==Coverage?"Coverage":"Variation",stat);
  plot(r,s,now);foot(pts?"Up  Layer   I  Findings   Enter  View":"Enter  Add a reading");break;
 }
 case Pick:case Sample:
  title("Add reading",r.page==Pick?"Place":"Sampling");
  plot(r,s,now);foot(r.page==Pick?"Arrows  Move    Enter  Measure":"Stay nearby    Esc  Cancel");break;
 case Inspect:
  title("Readings","Measured");plot(r,s,now);
  foot("M  Next point    I  Findings    Enter  Map");break;
 case LabelCount:
  title("Motion zones","Layout");
  panel("Start with two broad areas",r.total==2?"2 zones":"3 zones","Use separate, distinct areas");
  foot(m.labels?"Up  Count    R  Reuse    Enter  Set":"Up  Count    Enter  Place");break;
 case Place:
  title("Mark location",r.index<0?"Fixed spot":"Test area");plot(r,s,now);
  foot("Arrows  Move    Enter  Place");break;
 case Name:
  snprintf(stat,sizeof stat,"Zone %c",'A'+r.index);title("Name area",stat);
  snprintf(buf,sizeof buf,"%s_",r.edit);
  panel("Type a short name",buf,r.draft[r.index].name[0]?r.draft[r.index].name:"e.g. Desk or Entrance");
  foot("Enter  Keep    Esc  Back");break;
 case Park:case Paused:
  title("Motion zones",r.page==Park?"Park":"Paused");plot(r,s,now);
  foot(r.page==Park?"Enter  Timed guide    Esc  Back":r.history.count?"Up  History    Enter  Recalibrate":"Enter  Recalibrate    Esc  Back");break;
 case Wait:
  title("Settle","Receiver");
  snprintf(buf,sizeof buf,"%d s",std::max(0,10-int(age/1000)));
  panel("Set down on a table",age<10000?buf:!r.settled?"Keep device still":"Waiting for CSI",
        age>13000?"Check Wi-Fi and device placement":"Then follow timed prompts");
  meter(s,24,89,192,std::min(100,int(age/100)),blue);
  foot("Esc  Cancel");break;
 case Quiet:{
  int done=r.quiet+r.check;
  title("Quiet baseline",r.quiet<30?"Learn":"Verify");
  snprintf(buf,sizeof buf,"%d / 60 s",done);
  snprintf(stat,sizeof stat,"%d / 25 slots",int(r.received));
  panel("Keep the room quiet",buf,stat);meter(s,24,89,192,done*100/60,blue);
  foot(r.received<20&&age>1800?"Weak CSI. Move closer if it stalls":"Starts automatically");break;
 }
 case Prompt:case Record:{
  int j=target(r);bool transitNow=r.page==Prompt;
  snprintf(stat,sizeof stat,"%d / %d",r.index+1,r.total);
  title(r.test?"Blind check":"Train zones",stat);
  int left=transitNow?std::max(0,transit-int(age/1000)):windows-r.seen;
  const char* instruction=j==m.labels?"Remain still":j>m.labels?"Walk outside zones":
   transitNow?"Go to this area":r.test?"Walk in this zone":r.index/m.labels==1?"Walk in reverse":
   r.index/m.labels==2?"Vary your speed":"Walk in this zone";
  const char* name=targetName(r,j);
  auto hue=transitNow?blue:green;
  center(37,transitNow?"GET READY":"MEASURING",hue);
  auto face=ui::width(name,ui::Hero)<165?ui::Hero:ui::Bold;
  s.text(14,66,name,face,ice,166);
  s.arc(208,66,18,3,0,360,grid);
  int progress=transitNow?std::min(360,int(age)*360/(transit*1000)):360*r.seen/windows;
  s.arc(208,66,18,3,0,progress,hue);
  snprintf(buf,sizeof buf,"%d",left);s.text(208,66,buf,ui::Bold,hue,31,1);
  center(99,instruction,hue,true);
  foot("Keep device still    Esc  End");break;
 }
 case Results:{
  bool pass=r.model.passed(m.labels);
  title("Blind checks",pass?"Passed":"No match");
  auto t=r.model.result[r.row];
  center(37,targetName(r,r.row),green,true);
  snprintf(buf,sizeof buf,"%d correct     %d wrong",int(t.correct),int(t.wrong));center(59,buf,ice);
  snprintf(buf,sizeof buf,"%d missed     %d unclear",int(t.missed),int(t.unclear));center(79,buf,ice);
  center(102,pass?"Validated for this placement":"Location off. Activity only",pass?green:warm);
  foot("Up / Down  Results    Enter  Live");break;
 }
 case Live:case Replay:
  title("Zone estimate",r.history.offset||r.page==Replay?"History":"Live");plot(r,s,now);trail(r,s,now);break;
 case Cancel:case Replace:
  title("Room map","Confirm");
  if(r.row==3){
   panel("Unsaved changes","Save before leaving?","D   Discard and return to start");
   foot("Enter  Save    Esc  Stay");break;
  }
  snprintf(buf,sizeof buf,"Room %d",r.slot+1);
  panel(r.row==1?"Replace saved map?":r.row==2?"Load instead?":"Discard survey?",
        r.pending?"Working...":r.row==1||r.row==2?buf:"Unsaved map",
        r.row==1?"Stored in private app files":"Unsaved changes will be lost");
  foot("Enter  Confirm    Esc  Back");break;
 }
}
}
