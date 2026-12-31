#include "Pip.h"
#include "NimPacked.h"
#include "Arcade.h"
#include "GameCheckpoint.h"
#include "ArcadeMenu.h"
#include "Native.h"
#include "PShell.h"
#include <cstdio>
#include <cstdlib>

namespace pip {
namespace {
using namespace ui;
constexpr unsigned Game=4, Stages=6, Leg=12, Finish=Stages*Leg;
constexpr int StepMs=16, X=55, Margin=18, Edge=5, Unit=64;
constexpr int Slots=5;
#include "PipArt.inc"
constexpr const char* names[]={"Sunny Orchard","Riverside","Deep Forest","Mountain Pass",
                              "Twilight Garden","Above the Clouds"};
enum Phase:uint8_t {Title,Flight,Paused,Restart,Fallen,Home};
enum Item:uint8_t {Nothing,Berry,Feather};
struct Bird { int y=68*Unit, v=0; };
struct Gate {
 int x=0;
 int speed=16, span=0, center=68, half=28, wind=0;
 unsigned number=0;
 Item item=Nothing;
 bool mirror=false, passed=false;
 unsigned world()const{return (number/Leg)%Stages;}
 int column()const{return ((X+32)*16+x+8)/16-32;}
 int progress(int scale)const{return scale-(x+Margin*16)*scale/span;}
};
struct Ribbon {
 int offset=0;
 uint8_t worlds[3]{};
};
struct Run {
 Phase phase=Title;
 bool endless=false, selected=false, queued=false, frozen=false, record=false;
 Bird bird{}, proof{};
 Gate gates[Slots]{};
 int count=0, ahead=0, lastGoal=68, remainder=0;
 unsigned planned=0, featherAt=0, cleared=0, chain=0, berries=0, feathers=0;
 uint32_t score=0, frames=0, last=0, presented=0;
 unsigned flapAge=0, flash=0, banner=0;
 int pickupY=0, gain=0;
 Ribbon far{}, near{};
 uint32_t air=0;
 arcade_menu::Checkpoint checkpoint{};
 unsigned world()const{return endless?(cleared/Leg)%Stages:std::min(Stages-1,cleared/Leg);}
};
struct State { Run run; uint32_t random=0x1b0a9971; };
static_assert(sizeof(State)<4096,"Pip must fit in one native page");
native04::Block<State> block{native04::Pip};
Run& run(){return block.get()->run;}
int dice(int sides){
 uint32_t& r=block.get()->random;
 r^=r<<13;r^=r>>17;r^=r<<5;
 return int(r%unsigned(sides));
}
uint32_t best(bool endless){return arcade::stat(Game,endless?1:0);}
void submit(){
 auto& a=run();
 if(a.score>best(a.endless)){
  a.record=true;
  arcade::save(Game,a.endless?1:0,a.score);
 }
}
int combo(unsigned chain){return 1+std::min(4u,chain/3);}
void add(unsigned points){
 auto& a=run();
 a.score=std::min(9999999u,a.score+points*combo(a.chain));
}

void fly(Bird& b,bool flap,int wind){
 if(flap)b.v=-107;
 b.v=std::min(176,b.v+7+wind);
 b.y+=b.v;
}
bool outside(const Bird& b){return b.y<Edge*Unit||b.y>(134-Edge)*Unit;}
bool nearBank(const Bird& b,const Gate& g,int x){
 return std::abs(x)<Margin*16 && std::abs(b.y-g.center*Unit)>(g.half-Edge)*Unit;
}
bool collected(const Bird& b,const Gate& g,int x){
 return std::abs(x)<=8*16&&std::abs(b.y-g.center*Unit)<=8*Unit;
}

bool hits(const Bird& b,const Gate& g){
 if(outside(b))return true;
 if(!nearBank(b,g,g.x))return false;
 const int y=(b.y+Unit/2)/Unit-g.center;
 const bool above=y<0;
 const Sprite& im=above?*high[g.world()]:*low[g.world()];
 const int x=14+(above==g.mirror?1:-1)*(g.column()-X);
 for(int j=-4;j<=4;++j){
  const int row=std::abs(y)+j-g.half;
  if(row<0||row>=im.h)continue;
  constexpr int radius[]={1,3,3,4,4,4,3,3,1};
  const int r=radius[j+4];
  const uint8_t* scan=im.pixels+row*((im.w+1)/2);
  for(int i=std::max(0,x-r);i<=std::min(int(im.w)-1,x+r);++i)
   if(scan[i/2]&(i%2?15:240))return true;
 }
 return false;
}
bool guide(const Bird& b,int goal){
 return b.y>=(goal+6)*Unit && b.v>=-28;
}

bool prove(Bird& b,const Gate& g,int steps){
 bool reached=false;
 for(int i=steps-1;i>=0;--i){
  fly(b,(!g.number&&i==steps-1)||guide(b,g.center),g.wind);
  const int x=i*g.speed-Margin*16;
  if(outside(b)||nearBank(b,g,x))return false;
  reached|=collected(b,g,x);
 }
 return reached;
}
bool plan(){
 auto& a=run();
 Gate g;
 g.number=a.planned;
 const int d=std::min(16u,g.number/5);
 g.speed=16+d;
 g.half=29-(d*2)/3;
 const int change=12+d,limit=std::max(41,g.half+16);
 for(int attempt=0;attempt<4;++attempt){
  int steps;
  if(attempt==3){

   g.center=a.lastGoal;g.wind=0;g.half=29;steps=120;
  }else{
   g.center=std::clamp(a.lastGoal+dice(change*2+1)-change,limit,135-limit);
   g.wind=g.world()==3?(dice(2)?1:-1):0;
   steps=g.number?((130-2*d+dice(13))*16/g.speed):165;
  }
  Bird b=a.proof;
  if(!prove(b,g,steps))continue;
  a.proof=b;
  g.span=steps*g.speed;
  a.ahead+=steps;
  g.x=a.ahead*g.speed-Margin*16;
  g.mirror=dice(2);

  if(g.number%Leg==0)a.featherAt=g.number?3+dice(9):9+dice(3);
  g.item=g.number%Leg==a.featherAt?Feather:Berry;
  a.lastGoal=g.center;
  a.gates[a.count++]=g;
  ++a.planned;
  return true;
 }
 return false;
}
void endFlight(Phase phase){
 run().phase=phase;
 submit();
 arcade::sound(phase==Home?7:6);
 run().checkpoint.begin(Game);
}
void fill(){
 auto& a=run();
 while(a.count<Slots && (a.endless||a.planned<Finish) &&
       (!a.count||a.gates[a.count-1].column()<260)){

  if(!plan()){if(!a.count)endFlight(Fallen);break;}
 }
}
void start(uint32_t now){
 auto& a=run();
 bool endless=a.selected;
 a=Run{};a.endless=a.selected=endless;
 auto& r=block.get()->random;
 r^=now;if(!r)r=7;
 a.phase=Flight;a.last=a.presented=now;
 a.banner=100;a.queued=true;
 fill();
}
void pause(){run().phase=Paused;submit();}
void titleAfterExit(){
 auto& a=run();
 const bool selected=a.selected;
 a=Run{};a.selected=selected;
}
void advance(Ribbon& strip,int speed,int width,unsigned world){
 strip.offset+=speed;
 if(strip.offset>=width*96){
  strip.offset-=width*96;
  strip.worlds[0]=strip.worlds[1];strip.worlds[1]=strip.worlds[2];
  strip.worlds[2]=world;
 }
}
void scenery(int speed){
 auto& a=run();
 const auto next=[&](unsigned lead){
  return (a.endless?((a.cleared+lead)/Leg)%Stages:
          std::min(Stages-1,(a.cleared+lead)/Leg));
 };
 advance(a.far,speed*2,160,next(8));
 advance(a.near,speed*3,144,next(5));
 a.air+=speed;
}
Gate& active(){
 auto& a=run();
 int i=0;
 while(i+1<a.count && a.gates[i].passed)++i;
 return a.gates[i];
}
void step(){
 auto& a=run();
 Gate& g=active();
 ++a.frames;--a.ahead;
 if(a.flash)--a.flash;
 if(a.banner)--a.banner;
 if(a.queued){
  arcade::sound(11);
  a.flapAge=0;
 }else if(a.flapAge<100)++a.flapAge;
 fly(a.bird,a.queued,g.wind);a.queued=false;
 for(int i=0;i<a.count;++i)a.gates[i].x-=a.gates[i].speed;
 scenery(g.speed);
 if(hits(a.bird,g)){
  endFlight(Fallen);return;
 }
 if(g.item!=Nothing&&collected(a.bird,g,g.x)){
  a.pickupY=g.center;a.flash=24;
  const uint32_t before=a.score;
  if(g.item==Feather){++a.feathers;add(100);arcade::sound(5);}
  else{++a.berries;add(15);arcade::sound(4);}
  a.gain=int(a.score-before);
  g.item=Nothing;
 }
 if(g.x<=-Margin*16){
  g.passed=true;
  ++a.cleared;
  a.chain=g.item==Nothing?a.chain+1:0;
  add(10);
  if(a.cleared%Leg==0){
   add(50);
   if(!a.endless&&a.cleared==Finish){endFlight(Home);return;}
   submit();
   a.banner=86;arcade::sound(10);
  }
 }
 if(a.gates[0].column()<-18){
  --a.count;
  for(int i=0;i<a.count;++i)a.gates[i]=a.gates[i+1];
 }
 fill();
}
void sync(uint32_t now){
 auto& a=run();
 const uint32_t dt=std::min<uint32_t>(80,now-a.last);
 a.last=now;
 if(a.frozen||(a.phase!=Flight&&a.phase!=Title))return;
 a.remainder+=int(dt);
 while(a.remainder>=StepMs){
  a.remainder-=StepMs;
  if(a.phase==Title){++a.frames;scenery(7);}
  else if(a.phase==Flight)step();
  else break;
 }
}
#include "PipView.inc"
}
bool ready(){return block.ready();}
void park(){block.park();}
void open(uint32_t now){
 if(!ready())return;
 auto& a=run();

 if(a.checkpoint.busy()){
  a.checkpoint.resume(Game);
  if(!a.checkpoint.visible())titleAfterExit();
 }
 a.last=a.presented=now;
 a.frozen=false;
}
void leave(){
 if(!block.get())return;
 auto& a=run();
 if(a.phase==Flight)pause();
 if(a.phase==Restart){a.phase=Paused;a.selected=a.endless;}
 if(a.phase==Fallen||a.phase==Home){
  if(a.checkpoint.busy())a.checkpoint.action=0;
  else titleAfterExit();
 }
 a.frozen=false;
}
bool saving(){return block.get()&&run().checkpoint.busy();}
bool playing(){return block.get()&&run().phase==Flight;}
bool back(uint32_t now){
 if(!block.get())return false;
 auto& a=run();
 if(a.frozen)return true;
 const auto before=a.phase;
 sync(now);
 if(before!=a.phase)return true;
 if(a.phase==Flight){pause();return true;}
 if(a.phase==Restart){a.phase=Paused;a.selected=a.endless;return true;}
 return false;
}
bool tick(uint32_t now){
 if(!block.get())return false;
 auto& a=run();
 if(a.frozen)return false;
 if(a.checkpoint.advance(Game,now)){
  if(!a.checkpoint.visible()&&a.checkpoint.action){
   int k=a.checkpoint.action;a.checkpoint.action=0;key(k,now);
  }
  return true;
 }
 if(a.phase!=Flight&&a.phase!=Title)return false;
 sync(now);
 if((a.phase==Flight||a.phase==Title)&&now-a.presented<(a.phase==Title?48u:16u))return false;
 a.presented=now;
 return true;
}
void key(int k,uint32_t now){
 if(!block.get())return;
 auto& a=run();
 if(a.frozen)return;
 if(k>='A'&&k<='Z')k+=32;
 if(k==10)k=13;
 if(k==27){back(now);return;}
 const auto before=a.phase;
 sync(now);if(a.phase!=before)return;
 const bool tap=k==13||k=='a'||k==' ';
 if(a.checkpoint.visible()){
  if(a.checkpoint.resolve(Game,tap,k=='s'))return;
  if(tap)a.checkpoint.queue(k);
  else if(!a.checkpoint.action&&(k==PShell::LEFT||k==PShell::RIGHT))a.selected=!a.selected;
  return;
 }
 switch(a.phase){
 case Flight:
  if(tap)a.queued=true;
  if(k=='p')pause();
  break;
 case Paused:
  if(k=='r'){a.selected=a.endless;a.phase=Restart;}
  if(tap||k=='p'){a.phase=Flight;a.last=a.presented=now;}
  break;
 default:
  if(k==PShell::LEFT||k==PShell::RIGHT)a.selected=!a.selected;
  if((a.phase==Restart?k==13:tap))start(now);
  break;
 }
}
void freeze(bool on,uint32_t now){
 if(!block.get())return;
 auto& a=run();
 if(a.frozen==on)return;
 if(on)sync(now);
 a.frozen=on;a.last=a.presented=now;
}
void draw(ui::Scene& c,uint32_t){if(block.get())paint(c);}
}
