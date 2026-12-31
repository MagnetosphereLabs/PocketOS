#include "Prism.h"
#include "Native.h"
#include "Arcade.h"
#include "ArcadeMenu.h"
#include "PShell.h"
#include <cstdio>
#include <cmath>

namespace prism {
namespace {
using namespace ui;
constexpr int Columns=10, Rows=5, Cells=Columns*Rows;
constexpr int PadY=125, Radius=2;
constexpr float Left=4.f,Right=235.f,Top=20.f,Floor=130.f;
constexpr uint32_t Quantum=4;
constexpr float dt=Quantum*.001f;

struct Stage {uint16_t row[Rows],core[Rows];};
constexpr Stage deck[]={
 {{0x0fc,0x1fe,0x3ff,0x3ff,0x1ce},{}},
 {{0x333,0x3ff,0x0fc,0x3ff,0x333},{}},
 {{0x3ff,0x1fe,0x0fc,0x078,0x030},{0,0,0,0,0x030}},
 {{0x318,0x39c,0x1ce,0x0e7,0x063},{0x108,0,0x084,0,0x042}},
 {{0x1ce,0x3ff,0x2b5,0x3ff,0x1ce},{0,0x084,0x030,0x084,0}},
 {{0x3ff,0x333,0x3ff,0x1fe,0x231},{0x030,0,0,0x102,0x030}},
 {{0x3cf,0x249,0x36d,0x249,0x3cf},{0x084,0,0x201,0,0x084}},
 {{0x333,0x1fe,0x0fc,0x1fe,0x333},{0x102,0x084,0,0x048,0x201}},
 {{0x3ff,0x2b5,0x3ff,0x2b5,0x3ff},{0x102,0,0x0cc,0,0x030}},
 {{0x231,0x3ff,0x1fe,0x3ff,0x231},{0x201,0x084,0,0x048,0x030}},
 {{0x3ff,0x3cf,0x3ff,0x1fe,0x3cf},{0,0x102,0x030,0x048,0x201}},
 {{0x3ff,0x3ff,0x3ff,0x3ff,0x3ff},{0x201,0x084,0,0x030,0x102}},
};
constexpr int Stages=sizeof(deck)/sizeof(deck[0]);
constexpr Color Void=rgb(0x030811),White=rgb(0xfaffff),Mist=rgb(0xb3c8df);
constexpr Color Ice=rgb(0x48ebff),Pink=rgb(0xff74ab),Gold=rgb(0xffcf66);
constexpr Color ramps[][Rows]={
 {rgb(0xff5389),rgb(0xff9561),rgb(0xffd862),rgb(0x4ff1c5),rgb(0x51bcff)},
 {rgb(0x876fff),rgb(0x568aff),rgb(0x49cfff),rgb(0x49f2db),rgb(0xc3fc79)},
 {rgb(0x5befff),rgb(0x5e9bff),rgb(0xa379ff),rgb(0xff65cd),rgb(0xff9771)}
};
enum Mode {Ready, Live, Paused, Restart, Cleared, Defeat, Victory};
enum Drop {Empty,Wide,Slow,Shield};
struct Point {float x,y;};
struct State {
 Mode mode=Ready;
 int level=0,lives=3,remaining=0,hits=0,chain=0,dir=0,aim=1,dry=0;
 uint32_t score=0,record=0,stamp=0,carry=0,wide=0,slow=0,flash=0,burst=0;
 bool online=false,started=false,shield=false;
 uint8_t brick[Cells]{};
 float pad=119.5f;
 Point ball{},unit{},tail[6]{},pickup{},origin{};
 uint8_t slot=0;
 Drop drop=Empty;
 Color particles=Ice;
};
#ifdef POCKET_NATIVE_PAGING
native04::Block<State> BricksBlock{native04::Bricks};
#define g ((*BricksBlock.get()))
#else
State g;
#endif
int bx(int i){return 6+(i%Columns)*23;}
int by(int i){return 26+(i/Columns)*9;}
Color color(int i){
 const auto &p=ramps[g.level%3];
 int row=i/Columns;
 return mix(p[row],p[row+1==Rows?0:row+1],(i%Columns)*6/9);
}
int half(){return g.wide?32:22;}
void move(float amount){
 g.pad=std::clamp(g.pad+amount,2.f+half(),237.f-half());
 if(g.mode==Ready){
  if(amount!=0)g.aim=amount<0?-1:1;
  if(g.pad<30)g.aim=1;
  if(g.pad>209)g.aim=-1;
  g.ball={g.pad,PadY-Radius-1.f};
 }
}
void serve(){
 g.mode=Ready;g.pad=119.5f;g.chain=g.dry=0;g.aim=g.level%2?-1:1;
 g.wide=g.slow=g.flash=g.burst=0;g.shield=false;g.drop=Empty;
 move(0);
 for(auto& p:g.tail)p=g.ball;
}
void rack(){
 g.hits=g.remaining=0;
 defaults(g.level,g.brick);
 arcade::bricks(g.level,g.brick,Cells);

 int cores=0;
 for(auto n:g.brick){
  if(n>2){cores=9;break;}
  if(n==2)++cores;
  if(n)++g.remaining;
 }
 if(!g.remaining||cores>8){
  defaults(g.level,g.brick);
  g.remaining=Cells-std::count(g.brick,g.brick+Cells,0);
 }
 serve();
}
void start(uint32_t now){
 const uint32_t best=std::max(g.record,arcade::best(0));
 g=State{};g.record=best;g.online=g.started=true;g.stamp=now;
 rack();
}
void record(){
 if(g.score>g.record){g.record=g.score;arcade::submit(0,g.record);}
}

void aim(float angle){
 float v=std::clamp(angle,-.84f,.84f);
 if(std::fabs(v)<.14f)v=v<0?-.14f:.14f;
 g.unit={v,-std::sqrt(1.f-v*v)};
}
void launch(){
 aim(g.aim*.48f);g.mode=Live;
 for(auto& p:g.tail)p=g.ball;
 arcade::sound(0);
}
void hit(int i){
 ++g.hits;g.dry=0;
 g.chain=std::min(g.chain+1,9);
 g.origin={float(bx(i)+10),float(by(i)+3)};
 g.particles=color(i);g.burst=208;
 if(!--g.brick[i])--g.remaining;
 g.score+=(g.brick[i]?5u:10u)*g.chain;
 if(!g.remaining){
  g.score+=100u*g.lives+50u*(g.level+1);
  g.mode=g.level+1==Stages?Victory:Cleared;
  if(g.mode==Cleared&&(g.level+1)%3==0)g.lives=std::min(g.lives+1,5);
  arcade::sound(1);
  return;
 }
 if(g.hits%6==4&&g.drop==Empty){
  g.drop=Drop(1+(g.level+g.hits/6)%3);
  g.pickup=g.origin;
 }
 arcade::sound(0);
}

bool edge(bool horizontal,float travel){
 auto &p=g.ball;
 float &axis=horizontal?p.x:p.y;
 float &velocity=horizontal?g.unit.x:g.unit.y;
 float other=horizontal?p.y:p.x;
 float next=axis+travel*velocity;
 if(next<(horizontal?Left:Top)||(horizontal&&next>Right)){
  axis=std::clamp(next,horizontal?Left:Top,Right);velocity=-velocity;
  return false;
 }
 if(p.y<73){
  int r=std::max(0,int(p.y-26)/9-1),lastRow=std::min(Rows-1,r+2);
  int c=std::max(0,int(p.x-6)/23-1),lastCol=std::min(Columns-1,c+2);
  for(int y=r;y<=lastRow;++y)for(int x=c;x<=lastCol;++x){
   int i=y*Columns+x;
   if(!g.brick[i])continue;
   float x1=bx(i)-Radius,y1=by(i)-Radius;
   float x2=x1+20+2*Radius,y2=y1+6+2*Radius;
   if(other<=(horizontal?y1:x1)||other>=(horizontal?y2:x2))continue;
   const float face=velocity>0?(horizontal?x1:y1):(horizontal?x2:y2);
   if(velocity>0 ? axis<=face&&next>face : axis>=face&&next<face){
    axis=face;velocity=-velocity;hit(i);return true;
   }
  }
 }
 axis=next;return false;
}

void assist(){
 int chosen=-1;
 float bestDist=1e6f;
 for(int i=0;i<Cells;++i)if(g.brick[i]){
  float x=bx(i)+10-g.ball.x,y=by(i)+3-g.ball.y;
  float d=x*x+y*y;if(d<bestDist){bestDist=d;chosen=i;}
 }
 if(chosen<0)return;
 float distance=std::sqrt(bestDist);
 g.unit={(bx(chosen)+10-g.ball.x)/distance,(by(chosen)+3-g.ball.y)/distance};
}
void decay(uint32_t& n){if(n)n=n<=Quantum?0:n-Quantum;}
void step(){
 move(g.dir*238.f*dt);
 if(g.mode!=Live)return;
 decay(g.wide);decay(g.slow);decay(g.flash);decay(g.burst);
 if(g.drop!=Empty){
  g.pickup.y+=62.f*dt;
  if(g.pickup.y>=PadY-5 && g.pickup.y<PadY+4 && std::fabs(g.pickup.x-g.pad)<=half()+6){
   if(g.drop==Wide){g.wide=11000;move(0);}
   if(g.drop==Slow)g.slow=8500;
   if(g.drop==Shield)g.shield=true;
   g.drop=Empty;g.score+=75;g.flash=180;
   arcade::sound(1);
  }else if(g.pickup.y>139)g.drop=Empty;
 }
 if((g.slot++&1)==0){
  for(int i=5;i>0;--i)g.tail[i]=g.tail[i-1];
  g.tail[0]=g.ball;
 }
 float speed=(98.f+g.level*4.2f+std::min(g.hits,45)*.44f)*(g.slow?.72f:1.f);
 float oldY=g.ball.y;
 edge(true,speed*dt);
 if(g.mode==Live)edge(false,speed*dt);
 if(g.mode!=Live)return;
 float dx=g.ball.x-g.pad;
 if(g.unit.y>0 && oldY<=PadY-Radius && g.ball.y>=PadY-Radius && std::fabs(dx)<=half()+Radius){
  g.ball.y=PadY-Radius;g.flash=108;
  if(g.chain)g.dry=0;else ++g.dry;
  g.chain=0;
  if(g.dry>3){assist();g.dry=0;}
  else aim(.79f*dx/half()+.11f*g.dir+.07f*g.unit.x);
  arcade::sound(0);
 }else if(g.ball.y>=Floor&&g.shield){
  g.ball.y=Floor;g.unit.y=-std::fabs(g.unit.y);g.shield=false;g.chain=0;
  arcade::sound(1);
 }else if(g.ball.y>=138){
  arcade::sound(2);
  if(--g.lives)serve();else g.mode=Defeat;
 }
}
constexpr Color dropColor[]={White,Gold,Pink,Ice};
const char* const dropName[]={"","Wide","Slow","Guard"};
void drawHUD(Scene& c){
 char buf[24];
 c.box(0,0,240,16,rgb(0x101c30));
 c.box(0,16,240,1,rgb(0x263958));
 std::snprintf(buf,sizeof buf,"%02d / %02d",g.level+1,Stages);
 c.text(7,8,buf,Mini,Ice,49);
 std::snprintf(buf,sizeof buf,"%06lu",(unsigned long)g.score);
 c.text(120,8,buf,Nav,White,62,1);
 if(g.dry>=3)c.text(69,8,"Aim",Mini,Gold,32,1);
 else if(g.chain>1){
  std::snprintf(buf,sizeof buf,"x%d",g.chain);
  c.text(69,8,buf,Nav,Gold,32,1);
 }
 for(int i=0;i<g.lives;++i)c.box(229-i*7,4,4,8,Pink,2);
 if(g.shield)c.box(201,13,32,2,Ice,1);
 if(g.wide||g.slow){
  c.text(176,8,g.wide&&g.slow?"W + S":g.wide?"Wide":"Slow",Mini,g.wide?Gold:Pink,40,1);
  if(g.wide)c.box(160,14,1+g.wide*31/11000,1,Gold);
  if(g.slow)c.box(160,15,1+g.slow*31/8500,1,Pink);
 }
}
void field(Scene& c){
 for(int i=0;i<Cells;++i)if(g.brick[i]){
  Color base=color(i);
  c.surface(bx(i),by(i),21,7,2,mix(base,White,6),mix(base,Void,5),base);
  if(g.brick[i]==2)c.box(bx(i)+7,by(i)+2,7,3,White,1);
 }
 int x=int(g.pad+.5f);
 Color paddle=(g.wide||g.dry>=3)?Gold:Ice;
 if(g.shield)c.box(2,133,236,2,Ice,1);
 c.surface(x-half(),PadY,2*half()+1,6,3,White,paddle,g.flash?White:paddle);
 c.box(x-half()+4,PadY+2,6,2,Void,1);c.box(x+half()-9,PadY+2,6,2,Void,1);
 if(g.mode==Live){
  if(g.drop!=Empty){
   Color col=dropColor[g.drop];
   int px=std::clamp(int(g.pickup.x+.5f),19,220),py=int(g.pickup.y+.5f);
   c.surface(px-18,py-6,37,12,5,col,mix(col,White,5),White);
   c.text(px,py,dropName[g.drop],Mini,Void,35,1);
  }
  if(g.burst){
   int t=208-g.burst;
   for(int j=0;j<6;++j){
    int sign=j%2?-1:1;
    int ax=int(g.origin.x)+sign*(t+10)*(j/2+1)/28;
    int ay=int(g.origin.y)+t*(j/2-1)/20+t*t/3600;
    if(ay>17)c.dot(ax,ay,g.burst>100?1:0,mix(Void,g.particles,3+g.burst/18));
   }
  }
  for(int i=5;i>=0;--i)c.dot(int(g.tail[i].x+.5f),int(g.tail[i].y+.5f),i>2?1:2,mix(Void,g.slow?Pink:Ice,13-i*2));
 }else{

  for(int i=1;i<=4;++i)c.dot(x+g.aim*((11*i+2)/5),122-i*4,1,mix(Void,Ice,15-3*i));
 }
 int px=int(g.ball.x+.5f),py=int(g.ball.y+.5f);
 c.dot(px,py,3,g.slow?Pink:Ice);c.dot(px,py,2,White);
}
void court(Scene& c){

 constexpr uint8_t inlay[8*7]={};
 const Color tint=ramps[g.level%3][4];
 c.surface(0,16,240,120,1,mix(Void,tint,2),Void,mix(Void,tint,4));
 c.grid(7,25,inlay,8,7,15);c.grid(127,25,inlay,8,7,15);
}
void stageCard(Scene& c,bool paused){

 uint8_t map[Cells];
 if(paused)std::memcpy(map,g.brick,Cells);
 else{defaults(g.level,map);arcade::bricks(g.level,map,Cells);}
 c.surface(5,6,85,123,10,rgb(0x203957),rgb(0x09172d),rgb(0x30486a));
 char text[18];
 std::snprintf(text,sizeof text,"Stage %02d",g.level+1);
 c.text(48,18,text,Nav,White,78,1);
 for(int i=0;i<Cells;++i)if(map[i]){
  int x=13+7*(i%Columns),y=32+5*(i/Columns);
  c.box(x,y,6,4,map[i]==2?White:color(i),1);
 }
 int x=paused?13+int(g.pad*70/240):48;
 c.box(x-7,91,15,3,Ice,1);
 if(paused){
  c.dot(13+int(g.ball.x*70/240),29+int(g.ball.y*63/135),2,White);
 }else{
  for(int i=0;i<4;++i)c.dot(50+3*i,84-5*i,1,mix(Void,Ice,5+3*i));
  c.dot(62,64,2,White);
 }
 c.box(13,103,69,1,rgb(0x263a55));
 c.text(48,115,"Bricks",Mini,Mist,78,1);
}
void modal(Scene& c){
 const bool restart=g.mode==Restart,pause=g.mode==Paused||restart;
 const Color tone=g.mode==Defeat?Pink:g.mode==Victory?Gold:Ice;
 arcade_menu::backdrop(c);
 stageCard(c,pause);
 if(restart){
  c.text(164,23,"Restart?",Hero,White,137,1);
  c.text(164,48,"End this run and",Nav,Mist,136,1);
  c.text(164,64,"return to stage 1",Nav,Mist,136,1);
 }else{
  const char* title=pause?"Paused":g.mode==Defeat?"Game over":g.mode==Victory?"All clear!":"Stage clear";
  arcade_menu::results(c,title,g.score,g.record,tone);
 }
 const char* action=restart?"Enter = Restart":pause?"Enter = Resume":g.mode==Cleared?"Enter = Next stage":"Enter = Play again";
 arcade_menu::action(c,98,81,132,action,tone);
 c.text(164,119,restart?"Esc = Cancel":pause?"R = Restart    Esc = Exit":"Esc = Exit",Mini,Mist,138,1);
}
}

void defaults(int level,uint8_t* out){
 if(!out||level<0||level>=Stages)return;
 const Stage &s=deck[level];
 for(int i=0;i<Cells;++i){
  const uint16_t bit=1<<(Columns-1-i%Columns);
  int j=i/Columns;
  out[i]=(s.row[j]&bit)?(s.core[j]&bit?2:1):0;
 }
}
void open(uint32_t now){
 if(!g.started)start(now);
 g.online=true;g.dir=0;g.stamp=now;
}
void leave(){
 if(g.mode==Live||g.mode==Restart)g.mode=Paused;
 g.dir=0;g.online=false;record();
}
bool back(uint32_t now){
 if(g.mode!=Live&&g.mode!=Restart)return false;
 g.stamp=now;g.mode=Paused;g.dir=0;return true;
}
void hold(int dir){g.dir=std::clamp(dir,-1,1);}
void key(int k,uint32_t now){
 if(!g.online)return;
 const bool left=k=='a'||k=='A'||k==PShell::LEFT;
 if(left||k=='s'||k=='S'||k==PShell::RIGHT){
  if(g.mode==Live||g.mode==Ready)move(left?-5.f:5.f);
  return;
 }
 if(g.mode==Paused&&(k=='r'||k=='R')){g.mode=Restart;return;}
 if(k!=13&&k!=10&&(k!=' '||g.mode==Restart))return;
 g.stamp=now;g.carry=0;
 switch(g.mode){
  case Ready:launch();break;
  case Live:g.mode=Paused;g.dir=0;break;
  case Paused:g.mode=Live;break;
  case Restart:record();start(now);break;
  case Cleared:++g.level;rack();break;
  case Defeat:case Victory:start(now);break;
 }
}
void freeze(bool,uint32_t now){g.stamp=now;g.dir=0;}
bool playing(){return g.online&&g.mode==Live;}
bool tick(uint32_t now){
 if(!g.online)return false;
 uint32_t elapsed=now-g.stamp;g.stamp=now;
 if(g.mode!=Live&&!(g.mode==Ready&&g.dir))return false;

 g.carry+=std::min(elapsed,uint32_t(64));
 bool changed=false;
 while(g.carry>=Quantum){
  g.carry-=Quantum;
  Mode before=g.mode;
  step();changed=true;
  if(g.mode!=before){
   g.carry=0;record();break;
  }
 }
 return changed;
}
void draw(ui::Scene& c,uint32_t){
 if(g.mode!=Ready&&g.mode!=Live){modal(c);return;}
 c.bg=Void;
 court(c);
 drawHUD(c);
 field(c);
 if(g.mode==Ready){
  c.text(120,79,"Bricks",Bold,White,228,1);
  arcade_menu::keycap(c,8,95,16,"A");
  c.text(26,95,"= Left",Mini,Mist,34);
  arcade_menu::keycap(c,70,95,16,"S");
  c.text(88,95,"= Right",Mini,Mist,41);
  arcade_menu::keycap(c,140,95,35,"Enter");
  c.text(177,95,"= Launch",Mini,Mist,56);
 }
}
}

#ifdef POCKET_NATIVE_PAGING
namespace prism {
bool readyBricks(){return BricksBlock.ready();}
void parkBricks(){BricksBlock.park();}
}
#endif
