#include "Marble.h"
#include "MarbleWorld.h"
#include "MarbleTilt.h"
#include "MarbleArt.h"
#include "MarbleSound.h"
#include "Native.h"
#include "PShell.h"
#include <atomic>
#include <ctime>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "UserFiles.h"
namespace marble {
#include "MarbleSave.inc"
namespace {
enum Page:uint8_t {Loading,Title,Choose,Levels,Customize,Code,Preview,Grip,Align,Countdown,
                   Run,Pause,Retry,NextStage,Results,ReadProblem,Options};
constexpr int MenuCount=8;
struct Session {
 Progress data;
 World w;
 Tilt tilt;
 Trail best,trail;
 Page page=Loading,origin=Choose,returnTo=Preview;
 Mode mode=Adventure;
 uint8_t menu=0,skin=0,level=0,stage=0,cursor=0,digits=0;
 int8_t dx=0,dy=0,slide=0;
 float kx=0,ky=0;
 uint32_t at=0,last=0,frame=0,accumulator=0,lastSample=0,serial=0;
 uint32_t totalTime=0,par=0,gems=0,possible=0,falls=0,chain=0;
 uint32_t seed=0,code=0,day=0,unlockAt=0,previous=0,toastAt=0,rollAt=0;
 const char* note=nullptr;
 bool read=false,submitted=false,save=false,saveTrail=false,failed=false,guest=false;
 bool keys=false,custom=false,out=false,generated=false,record=false,recenter=false;
 bool paused=false;
};
static_assert(sizeof(Session)<=8192,"foreground budget");
native04::Block<Session> game(native04::Marble);
Session* live=nullptr;
bool stopped=false,suspended=false,recovering=false,full=true;
int offset=0;
uint32_t localDay(){
 const time_t t=time(nullptr);
 return t>1609459200?uint32_t((int64_t(t)+offset*60)/86400):0;
}
unsigned medals(const Progress& p){
 unsigned n=0;for(auto bits:p.marks)n+=__builtin_popcount(unsigned(bits));return n;
}
int lastUnlocked(const Progress& p){
 int n=0;while(n<69&&p.marks[n])++n;return n;
}
constexpr int goals[]={0,3,9,18,33,54,78,105,135,165};
void go(Session& s,Page page,uint32_t now){
 s.page=page;s.at=s.last=now;s.frame=now-32;s.slide=0;s.dx=s.dy=0;s.kx=s.ky=0;
 s.accumulator=0;s.note=nullptr;
 if(page!=Run)sound::scene(s.w.world,false,0);
}
void flash(Session& s,const char* t,uint32_t now){s.note=t;s.toastAt=now;}
void pause(Session& s,uint32_t now){
 s.cursor=0;go(s,Pause,now);sound::hush();s.tilt.gap();
}
bool needsSave(const Session& s){return s.save||s.saveTrail;}
void queue(Session& s){
 if(s.submitted||s.failed||s.guest||disk::busy())return;
 if(!s.read)s.submitted=disk::submit(disk::ProfileIn,0,s.data);
 else if(s.saveTrail)s.submitted=disk::submit(disk::TrailOut,s.trail.level,s.trail);
 else if(s.save)s.submitted=disk::submit(disk::ProfileOut,0,s.data);
 else if(s.mode==TimeTrial&&s.page==Preview&&s.best.level!=s.level)
  s.submitted=disk::submit(disk::TrailIn,s.level,s.best);
 else return;
 if(!s.submitted)s.failed=true;
}
void files(Session& s,uint32_t now){
 if(auto r=disk::receipt.exchange(0)){
  if(r==disk::Stored)s.save=false;
  if(r==disk::Recorded)s.saveTrail=false;
  s.failed=(r==disk::Failed);s.submitted=false;
 }
 if(s.submitted)if(auto p=disk::done.exchange(nullptr)){
  bool ok=p->ok;
  if(p->cmd==disk::ProfileIn){
   auto& data=static_cast<disk::Job<Progress>*>(p)->data;
   if(ok&&data.valid()){s.data=data;s.level=data.last;s.read=true;}
   else ok=false;
  }else if(p->cmd==disk::TrailIn){
   auto& data=static_cast<disk::Job<Trail>*>(p)->data;
   if(ok&&p->found&&data.valid(p->id))s.best=data;
   else{
    s.best.start(p->id);
    if(!ok||p->found){flash(s,"Ghost unavailable",now);s.best.time=UINT32_MAX;}
    ok=true;
   }
  }
  disk::destroy(p);s.submitted=false;s.failed=!ok;
 }
 queue(s);
 if(s.failed&&!s.read&&s.page!=ReadProblem)go(s,ReadProblem,now);
}

void releaseRead(Session& s){
 if(!s.submitted||needsSave(s))return;
 disk::discard=true;
 disk::destroy(disk::done.exchange(nullptr));s.submitted=false;
}
void persist(Session& s){
 if(!s.guest){s.save=true;queue(s);}
}
uint32_t hash(uint32_t x){
 x^=x>>16;x*=0x7feb352du;x^=x>>15;x*=0x846ca68bu;return x^(x>>16);
}
void setCode(Session& s,uint32_t code){
 s.seed=code%1000000;s.level=s.seed%70;
}
void preview(Session& s,uint32_t now){
 s.stage=0;s.totalTime=s.par=s.gems=s.possible=s.falls=0;
 s.out=s.record=s.generated=false;
 s.paused=s.recenter=false;s.best.start(255);s.trail.start(s.level);
 go(s,Preview,now);queue(s);
}
void pick(Session& s,uint32_t now){
 s.custom=false;s.origin=Choose;s.chain=0;
 switch(s.menu){
 case Adventure:case TimeTrial:s.mode=Mode(s.menu);s.level=s.data.last;go(s,Levels,now);break;
 case Endless:
  s.mode=Endless;setCode(s,hash(now+localDay())%14285*70+hash(now)%7*10);preview(s,now);break;
 case Daily:
  s.mode=Daily;s.day=localDay();
  if(!s.day){flash(s,"Set the system clock first",now);return;}
  setCode(s,hash(s.day));preview(s,now);break;
 case Zen:s.mode=Zen;setCode(s,hash(now^localDay()));preview(s,now);break;
 case 5:s.skin=s.data.skin;go(s,Customize,now);break;
 case 6:s.code=s.digits=0;go(s,Code,now);break;
 case 7:s.cursor=0;go(s,Options,now);break;
 }
}
void prepare(Session& s,uint32_t now){
 if(!s.generated||s.submitted||needsSave(s))return;
 s.paused=false;s.unlockAt=medals(s.data);s.recenter=false;
 go(s,s.keys||s.tilt.calibrated?Countdown:Grip,now);
 if(s.page==Grip)s.tilt.begin();
 else s.tilt.gap();
}
void resume(Session& s,uint32_t now){
 s.tilt.gap();go(s,Countdown,now);sound::cue(sound::Ready);
}
void finish(Session& s,uint32_t now){
 auto& w=s.w;
 s.totalTime+=w.ticks;s.gems+=w.diamonds;s.possible+=w.total;
 s.falls+=w.crashes;s.par+=w.par;
 if(s.stage+1<w.stages){
  s.stage++;s.generated=false;go(s,NextStage,now);sound::cue(sound::Gate);return;
 }
 go(s,Results,now);
 auto& p=s.data;
 if(s.mode==Adventure){
  s.previous=p.best[s.level];
  if(!s.previous||s.totalTime<s.previous){s.record=true;p.best[s.level]=s.totalTime;}
  p.marks[s.level]|=1|(s.gems==s.possible?2:0)|(s.totalTime<=s.par?4:0);
  p.last=lastUnlocked(p);persist(s);
 }else if(s.mode==TimeTrial){
  s.previous=s.best.time;
  if(s.previous!=UINT32_MAX&&(!s.previous||s.totalTime<s.previous)){
   s.trail.time=s.totalTime;s.record=true;
   if(!s.guest){s.saveTrail=true;queue(s);}
  }
 }else if(s.mode==Daily&&!s.custom){
  s.previous=p.dailyDate==s.day?p.dailyBest:0;
  if(!s.previous||s.totalTime<s.previous){
   s.record=true;p.dailyDate=s.day;p.dailyBest=s.totalTime;persist(s);
  }
 }else if(s.mode==Endless){
  s.previous=p.streak;s.chain++;
  if(s.chain>p.streak){s.record=true;p.streak=s.chain;persist(s);}
 }
 sound::cue(s.mode==Adventure&&s.level==69?sound::Unlock:sound::Finish);
}
void next(Session& s,uint32_t now){
 if(s.mode==Adventure){
  if(s.level>=69){go(s,Choose,now);return;}
  ++s.level;
 }else if(s.mode==Endless||s.mode==Zen){
  unsigned seed=hash(s.seed+1);
  unsigned progress=s.mode==Endless?std::min(9u,s.chain/2):seed%10;
  setCode(s,(seed%14285)*70+(seed/19%7)*10+progress);
 }
 const unsigned falls=s.falls;
 preview(s,now);
 if(s.mode==Endless)s.falls=falls;
}
void simulate(Session& s,uint32_t now){
 float dx=s.tilt.x,dy=s.tilt.y;
 if(s.keys){
  s.kx+=(s.dx-s.kx)*.11f;s.ky+=(s.dy-s.ky)*.11f;
  float gain=.77f/std::max(1.f,hypotf(s.kx,s.ky));dx=s.kx*gain;dy=s.ky*gain;
 }
 auto& w=s.w;
 if(s.mode==TimeTrial)s.trail.record(w,s.totalTime+w.ticks);
 const auto before=w.last;
 const auto events=step(w,dx,dy);
 if(before!=w.last&&w.last<Count){
  const auto material=tile(w,w.last);
  if(material==Belt&&w.world==3)sound::cue(sound::Water,68);
  else if(material==Magnet)sound::cue(sound::Magnet,65);
  else if(material==Crack)sound::cue(sound::Ice,65);
 }
 if(events&Crash){
  sound::cue(sound::Fall);
  if(s.mode==Endless&&s.falls+w.crashes>=3){
   s.out=true;go(s,Results,now);return;
  }
 }
 if(events&Finish){finish(s,now);return;}
 if(events&Pickup)sound::cue(sound::Crystal);
 if(events&Switch)sound::cue(sound::Switch);
 if(events&Checkpoint)sound::cue(sound::Checkpoint);
 if(events&Ascend)sound::cue(sound::Lift);
 if(events&Launch)sound::cue(sound::Launch);
 if(events&(Land|Respawn))sound::cue(sound::Land);
 if(events&Bounce)sound::cue(sound::Bounce);
 if((events&Hit)&&w.impact>.07f&&now-s.rollAt>=65){
  sound::cue(sound::Impact,int(18+82*w.impact));s.rollAt=now;
 }
}
void calibrate(Session& s,uint32_t now){
 s.tilt.begin();s.lastSample=now;s.serial=0;s.keys=false;
 go(s,Align,now);sound::cue(sound::Confirm);
}
void rotate(Session& s,int& index,int d,int count,uint32_t now){
 index=(index+d+count)%count;s.slide=d;s.at=now;
 sound::cue(sound::Tap);
}
void quitRun(Session& s,uint32_t now){
 go(s,s.mode==Adventure||s.mode==TimeTrial?Levels:Choose,now);
}
}
bool ready(){return game.ready();}
void park(){if(!live)game.park();}
void context(int zone,bool animate){offset=zone;full=animate;}
bool motion(){
 if(!live||stopped||suspended)return false;
 const auto& s=*live;
 return !s.keys&&(s.page==Align||s.page==Run||s.page==Countdown||(full&&s.page==Title));
}
void sample(uint32_t us,float ax,float ay,float az,float gx,float gy,float gz){
 if(!motion())return;
 auto& s=*live;
 s.tilt.sample(us,{ax,ay,az},{gx,gy,gz},s.page==Align);
}
bool playing(){return live&&!stopped&&!suspended&&(live->page==Run||live->page==Countdown||live->page==Align);}
void held(int x,int y){if(live){live->dx=x;live->dy=y;}}
void open(uint32_t now){
 stopped=suspended=false;recovering=!game.ready();
 if(recovering)return;
 live=game.get();auto& s=*live;
 if(s.page==Run||s.page==Countdown)pause(s,now);
 else if(s.page==Align)go(s,Grip,now);
 s.at=s.frame=s.last=now;s.tilt.begin();s.recenter=false;
 if(s.page!=Pause)s.paused=false;
}
void leave(){
 bool release=false;
 if(live){
  if(live->page==Run||live->page==Countdown)pause(*live,live->last);
  live->tilt.gap();
  releaseRead(*live);
  release=(live->page==Title||live->page==Loading||live->page==ReadProblem)&&!needsSave(*live);
 }
 sound::hush();live=nullptr;recovering=stopped=suspended=false;
 if(release)game.reset();else game.park();
}
void freeze(bool on,uint32_t now){
 stopped=on;
 if(live){
  if(!on){
   live->at+=now-live->last;
   live->lastSample=now;
  }
  live->last=now;
  if(on){sound::hush();live->tilt.gap();}
 }
}
bool interrupt(bool on,uint32_t now){
 if(on&&live&&!suspended){
  auto& s=*live;
  if(s.page==Run||s.page==Countdown)pause(s,now);
  if(s.page==Align)go(s,Grip,now);
  releaseRead(s);sound::hush();live=nullptr;game.park();suspended=true;return true;
 }
 if(!on&&suspended&&game.ready()){
  live=game.get();live->last=live->frame=now;suspended=false;return true;
 }
 return false;
}
bool tick(uint32_t now){
 if(recovering){open(now);return true;}
 if(!live||stopped||suspended)return false;
 auto& s=*live;
 const auto previousPage=s.page;
 const bool waiting=s.submitted,toast=s.note,built=s.generated;
 files(s,now);
 uint32_t dt=std::min(80u,uint32_t(now-s.last));s.last=now;
 if(s.note&&now-s.toastAt>1750)s.note=nullptr;
 if(s.serial!=s.tilt.serial){s.serial=s.tilt.serial;s.lastSample=now;}
 unsigned age=now-s.at;
 switch(s.page){
 case Loading:if(s.read&&age>=135)go(s,Title,now);break;
 case Preview:case NextStage:
  if(!s.generated&&age>=48){
   s.generated=generate(s.w,s.mode,s.level,s.seed,s.stage);
   if(!s.generated){go(s,Choose,now);flash(s,"Try a different course",now);}
  }
  break;
 case Align:
  if(s.tilt.calibrated){sound::cue(sound::Ready);go(s,Countdown,now);}
  else if(now-s.lastSample>1400){go(s,Grip,now);flash(s,"No motion data   K = Keys",now);}
  break;
 case Countdown:
  if(age>=850){
   go(s,Run,now);s.lastSample=now;
   sound::scene(s.w.world,s.data.music,0);sound::cue(sound::Launch);
  }
  break;
 case Run:{
  if(!s.keys&&now-s.lastSample>240){pause(s,now);flash(s,"Sensor paused   K = Keys",now);break;}
  s.accumulator+=dt;
  while(s.accumulator>=10&&s.page==Run){s.accumulator-=10;simulate(s,now);}
  if(s.page==Run)sound::scene(s.w.world,s.data.music,(s.w.fall||s.w.vz!=0||s.w.lift)?0:int(hypotf(s.w.vx,s.w.vy)*.85f));
  break;
 }
 default:break;
 }
 const bool changed=previousPage!=s.page||waiting!=s.submitted||toast!=bool(s.note)||built!=s.generated;
 const bool active=playing();
 const bool animate=full&&(s.page==Title||s.page==Loading||s.page==Grip||s.page==Customize||
   (s.page==Choose&&(s.menu==Endless||s.menu==Daily||s.menu==TimeTrial||s.menu==5))||
   (s.page==Results&&age<1725)||(s.slide&&age<190));
 if(!changed&&!active&&!animate&&age>=100)return false;
 if(!changed&&now-s.frame<(active||(s.slide&&age<190)?16u:32u))return false;
 s.frame=now;return true;
}
bool back(uint32_t now){
 if(!live)return !suspended;
 auto& s=*live;
 sound::cue(sound::Back);
 switch(s.page){
 case Title:case Loading:case ReadProblem:return false;
 case Choose:go(s,Title,now);break;
 case Levels:case Customize:case Code:case Options:go(s,Choose,now);break;
 case Preview:quitRun(s,now);break;
 case NextStage:pause(s,now);s.paused=true;break;
 case Grip:case Align:
  if(s.recenter){pause(s,now);s.recenter=false;}
  else go(s,s.stage?NextStage:Preview,now);
  break;
 case Countdown:case Run:pause(s,now);break;
 case Pause:return false;
 case Retry:pause(s,now);break;
 case Results:quitRun(s,now);break;
 }
 return true;
}
void key(int k,uint32_t now){
 if(!live||stopped||suspended)return;
 auto& s=*live;
 bool enter=k==13||k=='a'||k=='A';
 bool up=k==PShell::UP,down=k==PShell::DOWN;
 int d=k==PShell::LEFT||up?-1:k==PShell::RIGHT||down?1:0;
 if(k>='A'&&k<='Z')k+=32;
 if(s.failed&&s.read){
  if(enter){s.failed=false;queue(s);}
  else if(k=='s'){s.save=s.saveTrail=s.failed=false;s.guest=true;}
  return;
 }
 if((s.submitted||needsSave(s))&&s.page!=Run)return;
 if(enter)sound::cue(sound::Confirm);
 switch(s.page){
 case Loading:break;
 case Title:if(enter)go(s,Choose,now);break;
 case Choose:
  if(d){int index=s.menu;rotate(s,index,d,MenuCount,now);s.menu=index;}
  if(enter)pick(s,now);
  break;
 case Levels:
  if(d){
   int index=s.level;
   if(up||down)index=((index/10+(up?-1:1)+7)%7)*10;
   else index=(index+70+d)%70;
   s.level=index;s.slide=d;s.at=now;sound::cue(sound::Tap);
  }else if(enter){
   if(s.level>lastUnlocked(s.data)){flash(s,"Clear the previous course",now);return;}
   preview(s,now);
  }
  break;
 case Code:
  if(k>='0'&&k<='9'&&s.digits<6){s.code=s.code*10+k-'0';s.digits++;sound::cue(sound::Tap);}
  if(k==8&&s.digits){s.code/=10;s.digits--;}
  if(enter&&s.digits==6){s.mode=Daily;s.custom=true;setCode(s,s.code);preview(s,now);}
  break;
 case Customize:
  if(d){int index=s.skin;rotate(s,index,d,10,now);s.skin=index;}
  if(enter&&medals(s.data)>=unsigned(goals[s.skin])){
   if(s.data.skin!=s.skin){s.data.skin=s.skin;persist(s);}
   go(s,Choose,now);
  }
  break;
 case Options:
  if(d){s.cursor^=1;sound::cue(sound::Tap);}
  if(enter){
   if(s.cursor){s.keys=!s.keys;s.tilt.gap();}
   else{s.data.music^=1;persist(s);}
  }
  break;
 case Preview:case NextStage:
  if(k=='k')s.keys=!s.keys;
  if(enter)prepare(s,now);
  break;
 case Grip:case Align:
  if(k=='k'){s.keys=true;resume(s,now);}
  else if(enter&&s.page==Grip)calibrate(s,now);
  break;
 case Run:
  if(k=='r')go(s,Retry,now);
  else if(k==' '){s.recenter=true;go(s,Grip,now);sound::hush();}
  else if(enter||k=='p')pause(s,now);
  break;
 case Countdown:break;
 case Pause:
  if(d){s.cursor=(s.cursor+5+d)%5;sound::cue(sound::Tap);}
  if(k=='r')go(s,Retry,now);
  else if(k=='k'){s.keys=true;if(s.paused){go(s,NextStage,now);}else resume(s,now);}
  else if(enter)switch(s.cursor){
   case 0:
    if(s.paused)go(s,NextStage,now);
    else if(s.keys||s.tilt.calibrated)resume(s,now);
    else{s.recenter=true;go(s,Grip,now);}
    break;
   case 1:go(s,Retry,now);break;
   case 2:if(s.paused){s.tilt.begin();s.keys=false;go(s,NextStage,now);}else{s.recenter=true;go(s,Grip,now);}break;
   case 3:s.data.music^=1;persist(s);break;
   case 4:quitRun(s,now);break;
  }
  break;
 case Retry:
  if(enter){
   if(s.mode==Endless){s.chain=0;s.seed=s.seed/10*10;s.level=s.seed%70;}
   preview(s,now);
  }
  break;
 case Results:
  if(s.out){if(enter)pick(s,now);}
  else if(enter)next(s,now);
  else if(k=='r'&&s.mode!=Endless)preview(s,now);
  break;
 case ReadProblem:
  if(enter){s.failed=false;go(s,Loading,now);}
  if(k=='s'){s.failed=false;s.read=s.guest=true;go(s,Title,now);}
  break;
 }
}
#include "MarbleViews.inc"
}
