#include "Bearing.h"
#include "ClockText.h"
#include "Native.h"
#include "Paint.h"
#include "PShell.h"
#include "Sensors.h"
#include "CompassSun.h"
#include "ZipDB.h"
#include <ctime>
#include <cmath>
#include <cstdio>

namespace bearing {
namespace {
using namespace ui;
constexpr int cx = 55, cy = 81;
constexpr float rad = .01745329252f;
float origin = 0;
int aim = 0;
bool aiming = false;
bool initializing = false;
int displayedTenths = 0;

float shortest(float d) {
  while (d > 180.f) d -= 360.f;
  while (d < -180.f) d += 360.f;
  return d;
}
void align();
#include "CompassLogic.inc"
void align() {
  lostNorth=lostNorth||trueNorth; trueNorth=false;
  initializing = true;
  displayedTenths = 0;
  origin = 0;
  sensors::calibrate(0);
}
struct Ray {
  float x, y;
  explicit Ray(float deg) : x(sinf(deg*rad)), y(-cosf(deg*rad)) {}
  int X(float r, float side=0) const {return cx+lroundf(x*r-y*side);}
  int Y(float r, float side=0) const {return cy+lroundf(y*r+x*side);}
  void stroke(Scene& c, float r1, float side1, float r2, float side2, Color b) const {
    c.line(X(r1,side1),Y(r1,side1),X(r2,side2),Y(r2,side2),b);
  }
};

void dial(Scene& c, float turn, bool ready, int progress, bool aligned, Color ink) {

  c.dot(cx,cy,44,mix(c.bg,c.plate,6));
  c.arc(cx,cy,45,2,0,360,c.plate);
  if (!ready && progress>0)
    c.arc(cx,cy,45,3,0,progress*360/100,c.accent);
  if (ready && fabsf(turn) >= 1)
    c.arc(cx,cy,45,2,turn>=0 ? 360-int(lroundf(turn)) : 0,int(lroundf(fabsf(turn))),ink);
  for (int i=0;i<36;i++) {
    Ray r(i*10.f-turn);
    const bool major=(i%9==0), half=(i%3==0);
    if(trueNorth&&ready&&major) {
      const char* const marks[]={"N","E","S","W"};
      c.text(r.X(34),r.Y(34),marks[i/9],Mini,i?c.fg:c.accent,14,1);
      continue;
    }
    r.stroke(c,40,0,major?32:half?35:38,0,major?c.fg:half?c.muted:mix(c.plate,c.muted,8));
  }

  c.box(cx-3,cy-49,7,2,c.fg,1);
  c.box(cx-2,cy-47,5,2,c.fg);
  c.box(cx-1,cy-45,3,1,c.fg);
  if(!ready) {
    char n[12]; snprintf(n,sizeof n,"%d%%",progress);
    c.text(cx,cy+1,progress<0?"--":n,Bold,progress<0?c.muted:c.accent,62,1);
    return;
  }
  if (aiming) {
    Ray t(aim-turn);
    c.dot(t.X(43),t.Y(43),5,aligned?ink:c.fg);
    c.dot(t.X(43),t.Y(43),3,c.bg);
    c.dot(t.X(43),t.Y(43),1,ink);
  }
  Ray a(-turn);

  bool vertical=fabsf(a.y)>=fabsf(a.x);
  for (int i=-4;i<=4;++i) {
    int bx=vertical?cx+i:cx, by=vertical?cy:cy+i;
    bool lit=(vertical ? -a.y : a.x)*i<=0;
    c.line(a.X(-24),a.Y(-24),bx,by,mix(c.plate,c.muted,lit?4:8));
    c.line(bx,by,a.X(trueNorth?24:30),a.Y(trueNorth?24:30),lit?ink:mix(c.bg,ink,10));
  }
  c.dot(cx,cy,6,c.bg); c.dot(cx,cy,4,ink); c.dot(cx,cy,2,c.bg);
}
#include "CompassPanels.inc"
}

void connect(Reader load, Writer save){
  readPrefs=load;writePrefs=save;
}
void setTime(int64_t utc,int localOffsetMinutes,bool reliable){
  stamp=utc;zone=std::clamp(localOffsetMinutes,-720,840);
  validTime=reliable&&stamp>=1640995200LL&&stamp<2145916800LL;
}
void open() {
  Data d{};
  if(readPrefs&&readPrefs(&d,sizeof d)&&validData(d))saved=d;
  else saved={};
  active=aim=0;aiming=trueNorth=lostNorth=askClock=false;
  sunAt=0;tool=Tool::Sun;show(View::Main);
  align();
}
void close() {
  initializing=trueNorth=askClock=false;
  show(View::Main);
  sensors::cancelCalibration();
}
void update(uint32_t ms) {
  const auto& s=sensors::snapshot();
  panelNow=ms;
  if(s.calibrated) initializing=false;
  else {
    if(trueNorth){lostNorth=true;trueNorth=false;aiming=false;}
    if(initializing&&s.available&&!s.calibrating&&!s.crtBusy)align();
  }
  if(view==View::Shadow)positionSun();
}
bool editing(){
  return view==View::Zip||view==View::Lat||view==View::Lon||view==View::Name;
}
bool clockRequested(){bool r=askClock;askClock=false;return r;}
bool back(){
  switch(view){
    case View::Main:return false;
    case View::Tools:show(View::Main);break;
    case View::Clear:case View::Lat:show(View::Zip);break;
    case View::Lon:show(View::Lat);strcpy(entry,latText);break;
    case View::Name:show(View::Pick);break;
    case View::Erase:case View::Point:show(View::Lines);break;
    case View::Zip:
      if(returnToSun&&saved.located)solarSetup();else show(View::Tools);break;
    default:show(View::Tools);break;
  }
  return true;
}
void key(int k) {
  const auto& s=sensors::snapshot();
  if(view!=View::Main){
    auto prev=tool;int old=active;
    navigate(k);
    if((view==View::Tools&&prev!=tool)||(view==View::Lines&&old!=active))scrollAt=panelNow;
    return;
  }
  if(k==' '){tool=Tool::Sun;show(View::Tools);return;}
  if(k=='s'||k=='S'){solarSetup();return;}
  if(k=='f'||k=='F'){tool=Tool::Lines;show(View::Lines);return;}
  if(k==13) {
    if(trueNorth){
      if(s.unreliable)solarSetup();
      else{tool=Tool::Save;show(View::Pick);}
    }else if(s.calibrated&&!s.unreliable) {origin=s.heading;displayedTenths=0;lostNorth=false;}
    else if(!s.calibrating){lostNorth=false;align();}
  } else if(k==8) {
    aiming=false; aim=0;
  } else if(k=='r'||k=='R') {
    if(trueNorth)solarSetup();else{lostNorth=false;align();}
  } else if(k==PShell::LEFT || k==PShell::RIGHT || k==PShell::UP || k==PShell::DOWN) {
    int step=(k==PShell::RIGHT ? 45 : k==PShell::LEFT ? -45 : k==PShell::UP ? 1 : -1);
    aim=trueNorth?(aim+step+360)%360:int(shortest(aim+step)); aiming=true;
  }
}
void draw(ui::Scene& c, uint32_t) {
  const auto& s=sensors::snapshot();
  const Color warn=c.bg==rgb(0xf5f8fa) ? rgb(0x9d3f00) : rgb(0xffb67e);
  if(view!=View::Main){drawPanel(c,warn);return;}
  const bool ready=s.available && s.calibrated;
  const bool steep=trueNorth&&!usableIncline(s);
  const float heading=trueNorth?forward(s):s.heading;
  const float turn=ready ? shortest(heading-origin) : 0;
  const float delta=shortest(aim-turn);
  const bool onTarget=aiming && fabsf(delta)<=1.f && !s.unreliable;
  const Color ink=!ready ? c.accent : s.unreliable||steep ? warn : c.accent;
  dial(c,turn,ready&&!steep,s.available&&s.calibrating?s.progress:-1,onTarget,ink);
  if(!ready||steep) {
    if(steep){
      c.text(112,51,"Hold flatter",Bold,warn,123);
      c.text(112,76,"Tracking on",Nav,c.fg,123);
      c.text(112,118,"Space = Tools",Mini,c.muted,123);
    }else if(s.crtBusy){
      c.text(112,55,"Tuning gyro",Bold,c.accent,123);
      c.text(112,81,"Hold still",Nav,c.fg,123);
    }else if(!s.available) {
      c.text(112,58,"No IMU",Bold,warn,123);
      c.text(112,81,"Open again",Nav,c.fg,123);
      c.text(112,118,"Esc = Back",Mini,c.muted,123);
    } else if(!s.calibrating) {
      c.text(112,50,lostNorth?"North lost":"Zero lost",Bold,warn,123);
      c.text(112,74,"Enter = Retry",Nav,c.fg,123);
      c.text(112,96,"S = Solar",Nav,c.accent,123);
      c.text(112,119,"Space = Tools",Mini,c.muted,123);
    } else {
      c.text(112,48,"Setting zero",Bold,c.accent,123);
      c.text(112,72,"At any angle",Nav,c.fg,123);
      c.text(112,92,"Hold still",Nav,c.fg,123);
      c.keys(112,117,"S = Solar    Space = Tools",c.fg,c.muted,123,0);
    }
    return;
  }

  float val=trueNorth?azimuth(turn):turn;
  if(fabsf(val*10.f-displayedTenths)>.8f) displayedTenths=int(lroundf(val*10.f));
  const int tenths=trueNorth?displayedTenths%3600:displayedTenths;
  const char* mode=s.unreliable ? (s.impact?"Impact":s.quality<40?"Drift":"Shaking") :
                   onTarget ? "On target" : trueNorth ? cardinal(val) :
                   !tenths ? "At zero" : tenths>0 ? "Right" : "Left";
  c.text(112,41,mode,Nav,ink,84);
  c.box(198,39,31,4,c.plate,2);
  c.box(198,39,(s.quality*31+50)/100,4,ink,2);
  char n[32];
  const int mag=tenths<0 ? -tenths : tenths;
  snprintf(n,sizeof n,"%s%d.%d",trueNorth||!tenths?"":tenths>0?"+":"-",mag/10,mag%10);
  const Face face=width(n,Word)<110?Word:Hero;
  c.text(111,69,n,face,c.fg,112);
  int dx=111+width(n,face)+6,dy=face==Word?60:63;
  c.dot(dx,dy,3,c.fg);c.dot(dx,dy,1,c.bg);
  if(s.unreliable) {
    c.text(112,96,s.impact||s.quality<40?(trueNorth?"Check north":"Check your zero"):"Hold steady",Nav,warn,123);
    c.text(112,119,trueNorth?"S = Realign":"Enter = Recalibrate",Mini,c.muted,123);
  } else if(aiming) {
    snprintf(n,sizeof n,trueNorth?"Aim %d":"Aim %+d",aim);
    c.text(112,95,n,Nav,c.accent,76);
    if(!onTarget) {
      int left=int(lroundf(fabsf(delta)));
      snprintf(n,sizeof n,"%d %c",left,delta>0?'R':'L');
      c.text(231,95,n,Nav,c.fg,45,2);
    }
    c.text(112,119,"Del = Clear aim",Mini,c.muted,123);
  } else if(trueNorth) {
    c.text(112,95,usingLine?"Saved north":"Solar north",Nav,c.accent,123);
    c.keys(112,119,"A = Save    Space = Tools",c.fg,c.muted,123,0);
  } else {
    c.text(112,95,"Enter = Zero",Nav,c.accent,123);
    c.keys(112,119,"S = Solar    Space = Tools",c.fg,c.muted,123,0);
  }
}
}

#ifdef POCKET_NATIVE_PAGING
namespace bearing {
bool readyCompass(){return CompassBlock.ready();}
void parkCompass(){CompassBlock.park();}
}
#endif
#include "Astronomy.inc"
