#include "Instruments.h"
#include "Native.h"
#include "PShell.h"
#include <cstdio>
#include <cmath>

namespace instruments {
namespace {
using namespace ui;
using namespace PShell;
constexpr uint32_t MaxDuration=5999000u, WatchLimit=86400000u;
constexpr unsigned LapCapacity=12;
constexpr int MaxCount=99999;
bool animate=true;
struct Chrono {
  uint32_t held=0, last=0;
  bool running=false;
  uint32_t value(uint32_t now) const {
    return held+(running?now-last:0);
  }
  void stop(uint32_t now) {
    held=value(now); running=false;
  }
  void play(uint32_t now) {
    last=now; running=true;
  }
};
struct TimerState {
  Chrono down, watch;
  bool stopwatch=false, alarms=false, finished=false, alert=false;
  uint32_t duration=300000;
  int digits=0, entry=0, direction=0;
  uint32_t slide=0;
  uint32_t laps[LapCapacity]{};
  unsigned total=0, ago=0;
  uint32_t split=0;
  uint32_t typed() const {
    return std::min(MaxDuration,uint32_t(entry/100*60+entry%100)*1000u);
  }
  void update(uint32_t now) {
    if(down.running && down.value(now)>=duration) {
      down={}; finished=true; alert=true;
    }
    if(watch.running && watch.value(now)>=WatchLimit) {
      watch={};total=ago=split=0;
    }
  }
  void enterLap(uint32_t now) {
    uint32_t elapsed=watch.value(now);
    if(elapsed<=split)return;
    laps[total++%LapCapacity]=elapsed-split;
    split=elapsed; ago=0;
  }
} timer;

struct Count {
  int n=0,prior=0,goal=0,entry=0;
  bool undo=false,redo=false,goalEdit=false,entered=false,help=false;
  bool bumped=false;
  uint32_t bump=0;
  void set(int x,uint32_t now){
    x=std::clamp(x,0,MaxCount);
    if(x==n)return;
    prior=n;n=x;undo=true;redo=false;
    bumped=true;bump=now;
  }
  void reverse(uint32_t now){
    if(!undo)return;
    std::swap(n,prior);redo=!redo;
    bumped=true;bump=now;
  }
};
#ifdef POCKET_NATIVE_PAGING
native04::Block<Count> TallyBlock{native04::Tally};
inline Count& heldCount(){return *TallyBlock.get();}
#else
Count count;
inline Count& heldCount(){return count;}
#endif
uint32_t lastAction=0;
bool acted=false;
void mark(uint32_t now){lastAction=now;acted=true;}
float remaining(uint32_t age){
  if(!animate || age>=180)return 0;
  float a=1-float(age)/180.f;
  return a*a*a;
}
int pixel(float value){ return int(std::lround(value)); }
void chevron(Scene& c,int x,int y,int dir,Color color){
  c.line(x-2*dir,y-4,x+2*dir,y,color);
  c.line(x+2*dir,y,x-2*dir,y+4,color);
}
void durationText(char *s, uint32_t ms, bool fractions){
  unsigned sec=ms/1000;
  if(!fractions)std::snprintf(s,24,"%02u:%02u",sec/60,sec%60);
  else if(sec>=3600)std::snprintf(s,24,"%02u:%02u:%02u",sec/3600,sec/60%60,sec%60);
  else std::snprintf(s,24,"%02u:%02u.%02u",sec/60,sec%60,unsigned(ms/10%100));
}

void number(Scene& c,int x,int y,const char* value,Face face,Color ink,int cap){
  const int len=int(std::strlen(value));
  int digit=0,span=0;
  auto measure=[&](){
    digit=width("0",face); span=0;
    for(int i=0;i<len;++i)span+=(value[i]=='.'||value[i]==':') ? digit/2 : digit;
  };
  measure();
  if(span>cap){face=Hero;measure();}
  if(span>cap){face=Bold;measure();}
  x-=span/2;
  for(int i=0;i<len;++i){
    int advance=(value[i]=='.'||value[i]==':') ? digit/2 : digit;
    char s[]={value[i],0};
    c.text(x+advance/2,y,s,face,ink,36,1); x+=advance;
  }
}
void timerDial(Scene& c,bool done,float degrees){
  constexpr int x=47,y=72;
  Color shade=mix(c.bg,c.accent,2),track=mix(c.plate,c.muted,2);
  const Color tone=done?c.fg:c.accent;

  c.dot(x,y,36,shade);
  c.arc(x,y,38,7,0,360,track);
  if(done){
    c.arc(x,y,38,7,0,360,c.accent);
    for(int k=-1;k<=1;++k){
      c.line(x-11,y+k,x-4,y+7+k,tone);
      c.line(x-4,y+7+k,x+11,y-8+k,tone);
    }
    return;
  }
  int sweep=pixel(degrees);
  const float angle=degrees*.01745329252f;
  const float ux=std::sin(angle),uy=-std::cos(angle);
  if(sweep>0){
    c.arc(x,y,38,7,0,sweep,mix(tone,c.fg,3));
    c.arc(x,y,36,5,0,sweep,tone);
    c.arc(x,y,33,2,0,sweep,mix(tone,shade,3));
    if(sweep<360){
      c.dot(x,y-34,3,tone);
      c.dot(x+pixel(34*ux),y+pixel(34*uy),3,tone);
    }
  }

  const bool vertical=std::abs(uy)>std::abs(ux);
  const float major=vertical?uy:ux,minor=vertical?ux:uy;
  const int length=pixel(25*std::abs(major));
  const float delta=minor/std::abs(major);
  for(int i=3;i<=length;++i){
    const int u=major<0?-i:i;
    const float pos=.4f+i*delta;
    const int lo=int(std::floor(pos)),weight=pixel(15*(pos-lo));
    for(int j=0;j<2;++j){
      const int alpha=j?weight:15-weight;
      if(!alpha)continue;
      const int v=lo+j;
      c.box(x+(vertical?v:u),y+(vertical?u:v),1,1,mix(shade,c.fg,std::min(15,(3*alpha+1)/2)));
    }
  }
  c.dot(x,y,4,c.fg);c.dot(x,y,2,shade);
}
#include "AlarmFaces.inc"
}

wakeclock::Book& alarms(){return calendar;}
bool timerBack(){return timer.alarms&&editor.cancel();}
bool alarmText(){return timer.alarms&&editor.stage==AlarmEditor::Edit&&editor.field==AlarmEditor::Name;}
void resumeCountdown(uint32_t left,uint32_t now){
  if(left&&left<=MaxDuration){
    timer.down={};timer.finished=timer.alert=false;
    timer.duration=left;timer.down.play(now);
  }
}
const char* quickClock(int seconds,bool watch,bool play,uint32_t now){
  if(editor.stage!=AlarmEditor::Browse)return "Finish editing your alarm";
  timer.alarms=false;
  timer.stopwatch=watch;
  timer.slide=now;timer.direction=1;
  if(watch){
    if(play&&!timer.watch.running)timer.watch.play(now);
  }else if(seconds>0){
    if(timer.down.running||timer.down.held||timer.alert||timer.digits)return "Timer already in use";
    if(seconds>5999)return "Maximum timer is 99:59";
    resumeCountdown(seconds*1000u,now);
  }
  return nullptr;
}
const char* quickAlarm(int minute,int days,bool tomorrow){
  timer.alarms=true;
  if(editor.stage!=AlarmEditor::Browse)return "Finish editing your alarm";
  if(minute<0)return nullptr;
  if(calendar.data.count>=wakeclock::Capacity)return "Alarm list full";
  if(tomorrow&&!calendar.trusted)return "Set the clock first";
  editor.start(true);
  editor.draft.minute=minute;
  editor.draft.days=editor.mask=days;
  editor.selected=days==31?2:days==96?3:days==127?1:0;
  if(tomorrow)editor.scheduledDay=wakeclock::Book::today(calendar.wall)+1;
  return nullptr;
}
uint32_t countdownLeft(uint32_t now){
  if(timer.alert)return 0;
  if(!timer.down.running)return UINT32_MAX;
  auto elapsed=timer.down.value(now);
  return elapsed>=timer.duration?0:timer.duration-elapsed;
}

void motion(bool full){animate=full;}
bool animating(uint32_t now){return animate && acted && now-lastAction<180u;}
bool running(){return timer.down.running||timer.watch.running;}
bool activeTimer(){return !timer.alarms&&(timer.stopwatch?timer.watch:timer.down).running;}
bool tick(uint32_t now){
  timer.update(now);
  bool fired=timer.alert;timer.alert=false;
  return fired;
}

void timerKey(int k,uint32_t now,bool clock24){
  auto&t=timer;
  t.update(now);

  if(t.alert)return;
  mark(now);
  if(t.alarms&&(editor.stage!=AlarmEditor::Browse||(k!=LEFT&&k!=RIGHT))){editor.key(k,now,clock24);return;}
  if(k==LEFT||k==RIGHT){
    const int page=t.alarms?2:t.stopwatch?1:0;
    t.direction=k==RIGHT?1:-1;
    int target=(page+t.direction+3)%3;
    t.stopwatch=target==1;t.alarms=target==2;t.slide=now;return;
  }
  if(t.stopwatch){
    if(k==13){
      if(t.watch.running)t.watch.stop(now);
      else if(t.watch.held<WatchLimit)t.watch.play(now);
    }else if(k==' '&&t.watch.running)t.enterLap(now);
    else if(k==8&&!t.watch.running){t.watch={};t.ago=t.total=t.split=0;}
    else if(k==UP&&t.ago+1<std::min(t.total,LapCapacity))++t.ago;
    else if(k==DOWN&&t.ago)--t.ago;
    return;
  }
  if(k==13){
    if(t.down.running)t.down.stop(now);
    else {
      if(t.digits){
        if(!t.typed())return;
        t.duration=t.typed();t.down={};t.digits=t.entry=0;
      }
      t.finished=false;t.down.play(now);
    }
  }else if(k==' '&&t.down.running){
    t.duration=std::min(MaxDuration,t.duration+30000u);
  }else if(!t.down.running){
    if(k>='0'&&k<='9'){
      if(t.digits==4)t.entry=t.digits=0;
      ++t.digits;t.entry=t.entry*10+k-'0';t.finished=false;
    }else if(k==8){
      if(t.digits){t.entry/=10;--t.digits;}
      else {t.down={};t.finished=false;}
    }else if(k==UP||k==DOWN){
      int n=int(t.digits?t.typed():t.duration);
      int delta=n<=60000 && (k==DOWN||n<60000)?5000:60000;
      t.duration=std::clamp(n+(k==UP?delta:-delta),1000,int(MaxDuration));
      t.down={};t.digits=t.entry=0;t.finished=false;
    }
  }
}

void drawTimer(ui::Scene& c,uint32_t now,bool clock24){
  auto&t=timer;
  t.update(now);
  if(t.alarms){drawAlarms(c,now,clock24);return;}
  bool sw=t.stopwatch, running=activeTimer();
  uint32_t total=t.digits?t.typed():t.duration;
  uint32_t remainingMs=t.finished?0:t.digits?total:t.duration-t.down.value(now);
  uint32_t value=sw?t.watch.value(now):remainingMs;
  const float arc=sw?(value%60000)*.006f:total?remainingMs*360.f/total:0;
  timerDial(c,sw?t.watch.held==WatchLimit:t.finished,arc);
  const int x=160+t.direction*pixel(6*remaining(now-t.slide));
  chevron(c,100,43,-1,c.muted);chevron(c,221,43,1,c.muted);
  c.text(x,43,sw?"Stopwatch":"Countdown",Nav,c.accent,112,1);
  char digits[24]{},sub[48]{};
  durationText(digits,sw?value:(value+999),sw);
  number(c,x,72,digits,Word,!sw&&t.digits?c.accent:c.fg,145);
  const char* help="";
  if(sw){
    if(t.total){
      char lap[24];durationText(lap,t.laps[(t.total-1-t.ago)%LapCapacity],true);
      std::snprintf(sub,sizeof sub,"Lap %u    %s",t.total-t.ago,lap);
    }else std::snprintf(sub,sizeof sub,"%s",running?"Timing":value?"Paused":"Ready");
    help=running?"Enter = Pause    Space = Lap":value?"Enter = Resume    Del = Reset":"Enter = Start    Space = Lap";
    if(t.watch.held==WatchLimit) help="Del = Reset stopwatch";
  }else{
    if(t.digits){
      std::snprintf(sub,sizeof sub,"%s",total?"New duration":"Enter a duration");
      help="Enter = Start    Del = Correct";
    }else if(t.finished){
      std::snprintf(sub,sizeof sub,"Time's up");
      help="Enter = Repeat    Del = Reset";
    }else if(running){
      char duration[24];durationText(duration,t.duration,false);
      std::snprintf(sub,sizeof sub,"of %s",duration);
      help="Enter = Pause    Space = +30s";
    }else if(t.down.held){
      std::snprintf(sub,sizeof sub,"Paused");
      help="Enter = Resume    Del = Reset";
    }else{
      std::snprintf(sub,sizeof sub,"Type MMSS");
      help="Enter = Start    Up/Down = Adjust";
    }
  }
  c.text(x,99,sub,Mini,c.muted,150,1);
  c.hint(help);
}

void tallyKey(int k,uint32_t now){
  auto& a=heldCount();
  mark(now);
  if(a.help){a.help=false;return;}
  if(a.goalEdit){
    if(k==13){a.goal=a.entry;a.goalEdit=false;}
    else if(k=='g'||k=='G')a.goalEdit=false;
    else if(k==8){a.entry/=10;a.entered=true;}
    else if(k==UP||k==DOWN){
      a.entry=std::clamp(a.entry+(k==UP?1:-1),0,MaxCount);a.entered=true;
    }else if(k>='0'&&k<='9'){
      if(!a.entered)a.entry=0;
      a.entered=true;a.entry=std::min(MaxCount,a.entry*10+k-'0');
    }
    return;
  }
  if(k=='h'||k=='H'){a.help=true;return;}
  if(k=='g'||k=='G'){
    a.goalEdit=true;a.entry=a.goal;a.entered=a.bumped=false;return;
  }
  if(k==UP)a.set(a.n+1,now);
  else if(k==DOWN)a.set(a.n-1,now);
  else if(k==8)a.set(0,now);
  else if(k=='u'||k=='U')a.reverse(now);
}

void drawTally(ui::Scene& c,uint32_t now){
  const auto& a=heldCount();
  char s[48]{};
  if(a.help){
    const char* actions[]={"Up = Add one","Down = Subtract one","G = Set or remove goal","Del = Clear count","U = Undo / redo"};
    for(int i=0;i<5;i++)c.text(120,41+i*19,actions[i],Nav,i==0?c.accent:c.fg,228,1);
    return;
  }
  if(a.goalEdit){
    c.text(120,42,a.goal?"Edit goal":"Set a goal",Nav,c.accent,224,1);
    std::snprintf(s,sizeof s,"%d",a.entry);
    number(c,120,70,s,Word,c.fg,218);
    c.box(68,87,104,2,c.accent,1);
    c.text(120,102,"Type a number, or 0 for no goal",Mini,c.muted,221,1);
    c.hint("Enter = Save    G = Cancel");
    return;
  }

  float bounce=a.bumped?remaining(now-a.bump):0;
  int direction=a.n>a.prior?1:-1;
  const int middle=a.goal?59:72;
  for(int sign:{-1,1}){
    const int x=120+sign*89;
    const int press=sign==direction?pixel(9*bounce):0;
    Color fill=mix(c.bg,c.accent,(sign>0?4:2)+press);
    Color ink=press>5?c.focus:c.accent;
    c.box(x-21,middle-19,42,41,fill,12);
    c.box(x-7,middle-8,15,3,ink,1);
    if(sign>0)c.box(x-1,middle-14,3,15,ink,1);
    c.text(x,middle+10,sign>0?"Up":"Down",Mini,press>5?c.focus:c.fg,40,1);
  }
  std::snprintf(s,sizeof s,"%d",a.n);
  number(c,120,middle+2+direction*pixel(4*bounce),s,Word,c.fg,124);
  if(a.goal){
    constexpr int span=210;
    auto length=[&](int n){return std::min(span,(n*span+a.goal/2)/a.goal);};
    int filled=length(a.n);
    filled+=pixel(float(length(a.prior)-filled)*bounce);
    c.box(15,89,span,5,c.plate,2);
    c.box(15,89,filled,5,c.accent,2);
    if(a.n<a.goal)std::snprintf(s,sizeof s,"Goal %d     %d to go",a.goal,a.goal-a.n);
    else std::snprintf(s,sizeof s,"Goal of %d reached",a.goal);
    c.text(120,105,s,Mini,c.accent,220,1);
  }
  std::snprintf(s,sizeof s,"G = %s    U = %s    Del = Clear",a.goal?"Edit goal":"Set goal",a.redo?"Redo":"Undo");
  c.hint(s);
}
}

#ifdef POCKET_NATIVE_PAGING
namespace instruments {
bool readyTally(){return TallyBlock.ready();}
void parkTally(){TallyBlock.park();}
}
#endif

#ifdef POCKET_NATIVE_PAGING
namespace instruments {
bool readyClock(){return ClockBlock.ready();}
void parkClock(){ClockBlock.park();}
}
#endif
