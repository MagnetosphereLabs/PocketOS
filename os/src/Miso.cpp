#include "Miso.h"
#include "Native.h"
#include "PShell.h"
#include "Arcade.h"
#include "GameCheckpoint.h"
#include <cmath>
#include <cstdio>

namespace miso {
namespace {
using namespace ui;
#include "MisoTrails.inc"
#include "MisoArt.inc"

constexpr int Quantum=5, Game=3, BoostMs=4400;
constexpr float Dt=Quantum*.001f;
enum Mode:uint8_t {Cover,Select,Help,Live,Paused,Restart,Lost,Clear,Morning,Nest,Finale};
enum Prize:uint8_t {Biscuit,Sardine,Bell,Mint};
struct Pad {
 int base,x,y,w;
 uint8_t eaten;
 bool visited;
 int timer=0,wasY=0;
};
struct Point {int x,y;};
struct Loot {Point pos;Prize kind;int slot;};
constexpr int FlyAwayMs=460;
struct Bird {
 float x,y;
 int life,dir;
 bool thanked;bool perched=false;
};
struct State {
 Mode mode=Cover,previous=Cover;
 bool online=false,frozen=false,left=false,right=false,down=false,action=false;
 bool pendingLeap=false,low=false,usedLeap=false,bell=false,newScore=false,newTime=false;
 int level=0,cursor=0,hp=3,score=0,treats=0,total=0,width=0,count=0,dir=1;
 uint32_t stamp=0,carry=0,time=0,clock=0;
 float x=36,y=108,vx=0,vy=0,cam=0,miles=0;
 bool reached=false;
 int foot=0,hang=-1,edge=1,climb=0,drop=0,grace=80,queue=0,leap=0,leapWait=0;
 int hurt=0,immune=0,boost=0,land=0,air=0,rest=0,turn=0,burst=0;
 Point sparks{};
 Color flash=0;
 Pad pads[25]{};
 int echo=0,glide=0,drops=0,trailMark=0;
 bool bounced=false,recoil=false,windmill=false,collar=false,arrival=false;
 int16_t prints[6]{},printY[6]{};
 uint32_t born[6]{};
 Bird bird{};
 arcade_menu::Checkpoint checkpoint{};
};
static_assert(sizeof(State)<4096);
native04::Block<State> slot(native04::Miso);
#define g (*slot.get())

const Step& stepAt(int i){return trails[g.level].land[i];}
uint32_t stat(unsigned key){return arcade::stat(Game,key);}
void save(unsigned key,uint32_t value){arcade::save(Game,key,value);}
int lastOpen(){return int(std::min(stat(0),uint32_t(Count-1)));}
static_assert(Count==arcade::trail::Released);
bool collected(int k){return (stat(1+k/32)>>(k%32))&1u;}
int bells(){
 int n=0;
 for(int i=0;i<Count;i+=32){
  const auto mask=Count-i>=32?~0u:(1u<<(Count-i))-1u;
  n+=__builtin_popcount(stat(1+i/32)&mask);
 }
 return n;
}
int best(int level){return int(std::min(stat(arcade::trail::Score+level),999999u));}
uint32_t fastest(int level){return stat(arcade::trail::Time+level);}
bool golden(){return stat(arcade::trail::Collar)&&bells()==Count;}
int roundPos(float x){return int(x+.5f);}
float toward(float from,float target,float by){
 return from+std::clamp(target-from,-by,by);
}
void decay(int& t){t=std::max(0,t-Quantum);}
void stopInput(){
 g.left=g.right=g.action=g.down=false;
 g.queue=0;g.pendingLeap=false;
}
void change(Mode mode,uint32_t now){
 g.mode=mode;g.stamp=now;g.carry=0;g.clock=0;
 stopInput();
}
int wave(uint32_t t,int period,int radius){
 const int phase=int(t%period);
 return (4*radius*std::abs(phase-period/2)+period/2)/period-radius;
}
#include "MisoMotion.inc"
bool danger(Encounter mark){
 return mark==Crab||mark==Briars||mark==Curl||mark==Toad||mark==Hive||mark==Under||mark==Nuts;
}

Point animal(int i){
 const Pad& p=g.pads[i];
 const uint32_t t=g.time+i*427;
 const int x=p.x+p.w/2,y=p.y;
 switch(stepAt(i).mark){
  case Crab:return {x+orbit(t,3080,19),y-5};
  case Curl:return {x+wave(t,2420,16),y-5};
  case Toad:{
   int hop=std::max(0,260-std::abs(int(t%1560)-260));
   return {x+wave(t,3120,12),y-5-(hop*(520-hop))/4000};
  }
  case Under:return {x+wave(t,1780,24),y-18};
  case Hive:return {x+wave(t,2310,14),y-27+wave(t,1740,10)};
  case Nuts:{
   const int f=int(t%2120);

   if(g.level/3!=5&&f<1225)return {x,y-46-(1225-f+4)/10};
   return {x,f<940?y-60:f<1510?y-60+(f-940)*(f-940)/5700:y+64};
  }
  default:return {x,y-4};
 }
}
Point perch(const Pad& p){
 return {p.x+p.w/2+((g.level%3)-1)*9,p.y-31-(g.level*5)%8};
}
int lootCount(int i){
 switch(stepAt(i).mark){
  case Loft:return 4;
  case Scout:return 5;
  case Crumbs:case High:case Secret:return 3;
  case Plain:return i+1==g.count?0:2;
  case Under:return 2;
  default:return 1;
 }
}
Loot pickup(int i,int k){
 const Pad& p=g.pads[i];
 int x=p.x+p.w/2,y=p.y;
 switch(stepAt(i).mark){
  case Loft:{
   Point b=perch(p);
   return {{k<2?b.x+(k?14:-14):x+(k==2?-22:22),k<2?b.y-14:y-13},Biscuit,k};
  }
  case Kit:return {{x,y-15},Mint,k};
  case Silver:return {{x,y-16},Sardine,k};
  case Secret:{
   Point b=perch(p);
   if(k==2)return {{b.x,b.y-19},Bell,k};
   x=b.x+(k?-11:-28);y=k?b.y+7:y-14;break;
  }
  case High:x+=18*(k-1);y-=k==1?39:29;break;
  case Crumbs:x+=19*(k-1);y-=k==1?27:16;break;
  case Scout:x+=19*(k-2);y-=31-4*std::abs(k-2);break;
  case Plain:x+=i?(k?13:-13):(k?30:7);y-=13;break;
  case Under:x+=k?20:-20;y-=7;break;
  case Hive:case Nuts:y-=9;break;
  default:y-=35;break;
 }
 return {{x,y},Biscuit,k};
}
void start(int stage,uint32_t now){
 g=State{};
 g.level=stage;g.online=true;g.collar=golden();
 change(Live,now);
 for(const auto& s:trails[stage].land){
  if(!s.tiles)break;
  g.width+=s.gap;
  g.pads[g.count++]={g.width,g.width,s.y,s.tiles*32,0,false};
  g.width+=s.tiles*32;
 }
 g.y=g.pads[0].y;
 for(int i=0;i<g.count;i++)
  for(int k=0;k<lootCount(i);k++)g.total+=pickup(i,k).kind==Biscuit;
 movePads();
}
void sparkle(Point p,Color color){
 g.sparks=p;g.flash=color;g.burst=290;
}
void reward(int i,Loot loot,bool friendOnly=false){
 g.pads[i].eaten|=1u<<loot.slot;
 int cue=4;
 Color tone=rgb(0xfff8a3);
 switch(loot.kind){
  case Biscuit:++g.treats;g.score+=10;break;
  case Mint:g.boost=BoostMs;g.score+=50;cue=12;tone=rgb(0x79ffb1);break;
  case Bell:g.bell=true;g.score+=250;cue=5;break;
  case Sardine:g.hp=std::min(3,g.hp+1);g.score+=60;cue=5;tone=rgb(0x8bffff);break;
 }
 sparkle(loot.pos,tone);
 if(!friendOnly||!g.bird.thanked)arcade::sound(cue);
 if(friendOnly)g.bird.thanked=true;
}

float birdScreenX(const Bird& b){
 return b.life<=FlyAwayMs?b.x:std::clamp(b.x-roundPos(g.cam),9.f,230.f);
}
float birdScreenY(const Bird& b){
 return b.life<=FlyAwayMs?b.y:std::max(24.f,b.y);
}
void wing(){
 Bird& b=g.bird;
 if(!b.life)return;
 if(b.life<=FlyAwayMs+Quantum){
  if(b.life>FlyAwayMs){
   b.perched=false;
   b.x=birdScreenX(b);b.y=birdScreenY(b);
   if(b.x<116)b.dir=1;
   if(b.x>140)b.dir=-1;
   b.life=FlyAwayMs;
  }

  float bank=(b.life-1)*(1.f/(FlyAwayMs-1));
  b.x+=std::clamp((128+b.dir*12-b.x)*4.2f,-160.f,160.f)*Dt;
  b.y-=(175-100*bank)*Dt;
  b.life=roundPos(b.y)-6+art::Bird0.h<=0?0:std::max(1,b.life-Quantum);
  return;
 }
 decay(b.life);
 if(g.level>=18 && b.life<=1230){

  for(int i=0;i<g.count;i++){
   if(stepAt(i).mark!=Secret)continue;
   Point target=perch(g.pads[i]);
   if(target.x<g.x-30||target.x>g.x+152)break;
   b.dir=target.x<b.x?-1:1;
   b.x=toward(b.x,target.x-22,Dt*204);b.y=toward(b.y,target.y-10,Dt*114);
   b.perched=b.x==target.x-22&&b.y==target.y-10;return;
  }
 }
 b.perched=false;

 Point goal{roundPos(g.x)+25,roundPos(g.y)-38};
 int bestDistance=180*180;
 for(int i=0;i<g.count;i++){
  auto& p=g.pads[i];
  if(p.x+p.w<g.x-40||p.x>g.x+145)continue;
  for(int j=0;j<lootCount(i);j++){
   if(p.eaten&(1<<j))continue;
   const auto l=pickup(i,j);
   if(l.kind!=Biscuit)continue;
   int dx=l.pos.x-roundPos(b.x),dy=l.pos.y-roundPos(b.y);
   int distance=dx*dx+dy*dy;
   if(distance<64){reward(i,l,true);continue;}
   if(distance<bestDistance){goal=l.pos;bestDistance=distance;}
  }
 }
 if(std::abs(goal.x-b.x)>2)b.dir=goal.x<b.x?-1:1;
 b.x=toward(b.x,goal.x,150*Dt);
 b.y=toward(b.y,goal.y,95*Dt);
}
void finish(){
 g.score+=g.hp*100+100+(g.total==g.treats?150:0);
 g.newScore=g.score>best(g.level);
 g.newTime=!fastest(g.level)||g.time<fastest(g.level);
 if(g.newScore)save(arcade::trail::Score+g.level,g.score);
 if(g.newTime)save(arcade::trail::Time+g.level,g.time);
 if(g.bell){const unsigned k=1+g.level/32;save(k,stat(k)|(1u<<(g.level%32)));}
 if(g.level>=lastOpen()&&g.level+1<Count)save(0,g.level+1);
 g.x=g.width-47;g.dir=1;g.cam=g.width-240;
 change(Clear,g.stamp);arcade::sound(7);
 g.checkpoint.begin(Game);
}

void markHalfway(){
 if(g.reached)return;
 const auto mid=midway[g.level];
 const Pad& p=g.pads[mid.pad];
 if(g.x>=std::max(g.width/2,p.x+mid.inset)&&(g.foot>=0||g.y<=p.y))
  g.reached=true;
}
void damage(bool fall){
 if(g.immune&&!fall)return;
 if(g.hp&&(!g.immune||g.immune<810))--g.hp;
 if(!g.hp){change(Lost,g.stamp);arcade::sound(14);return;}

 g.glide=g.leap=g.leapWait=g.queue=g.drop=g.climb=g.air=g.rest=0;
 g.hang=-1;g.boost=g.drops=g.land=g.turn=g.burst=0;
 g.recoil=g.windmill=g.bounced=g.usedLeap=g.pendingLeap=g.low=false;
 g.hurt=240;g.immune=1450;g.grace=80;
 const auto at=g.reached?midway[g.level]:Midpoint{0,36};
 const Pad& safe=g.pads[at.pad];
 g.foot=at.pad;g.x=safe.x+at.inset;
 g.y=stepAt(at.pad).kind==Reef?perch(safe).y:safe.y;
 g.cam=std::clamp(g.x-97,0.f,float(g.width-240));
 g.vx=g.vy=0;g.dir=1;
 if(g.bird.life>FlyAwayMs){g.bird.x=g.x-27;g.bird.y=g.y-36;g.bird.perched=false;}
 arcade::sound(6);
}
void encounter(){
 wing();
 for(int i=0;i<g.count;i++){
  Pad& p=g.pads[i];
  if(p.x>g.x+135||p.x+p.w<g.x-12)continue;
  const auto mark=stepAt(i).mark;
  if(mark==Chime&&g.leap&&g.x>=p.x-16&&g.x<=p.x+p.w+8&&g.y>p.y-46){
   if(!g.echo)arcade::sound(18);
   g.echo=4200;
  }
  if(mark==Scout&&!p.visited&&g.x>p.x-105){
   p.visited=true;
   g.bird={g.x-27,std::max(30.f,g.y-63),3150,1,false};
   arcade::sound(10);
  }
  for(int j=0;j<lootCount(i);j++){
   if(p.eaten&(1<<j))continue;
   const auto l=pickup(i,j);
   if(std::abs(g.x-l.pos.x)<=11&&l.pos.y<g.y+3&&l.pos.y>g.y-(g.low?14:22))
    reward(i,l);
  }
  if(mark==Crab&&(g.time+i*427)%3080>=2040)continue;
  if(!danger(mark)||g.immune||g.leap||g.boost)continue;
  const auto enemy=animal(i);
  if(mark==Nuts&&g.level/3!=5&&(enemy.y+4<=0||enemy.y>=p.y))continue;
  if(std::abs(g.x-enemy.x)<(mark==Nuts?8:11)&&
      enemy.y+4>g.y-(g.low?11:16)&&enemy.y-4<g.y){
   damage(false);break;
  }
 }
 if(g.foot==g.count-1&&g.x>=g.width-56)finish();
}
void jump(){
 takeoff(g.foot);g.vy=g.boost?-281:-264;
 g.grace=g.queue=g.land=g.leap=0;
 g.foot=g.hang=-1;g.low=false;
 arcade::sound(3);
}
void walk(){
 int motion=int(g.right)-int(g.left);
 int stand=g.foot;
 surfaces();
 if(g.hang>=0&&!deck(g.hang)){g.hang=-1;g.drop=220;}
 if(stand>=0&&!deck(stand)&&g.y>=g.pads[stand].y){
  g.foot=stand=-1;g.grace=80;g.drop=180;
 }
 if(stand>=0&&stepAt(stand).kind==Awning&&g.pads[stand].timer>=85&&!g.hurt){
  g.bounced=true;g.vy=g.action?-305:-237;
  if(g.recoil){g.vx=g.dir*147;g.glide=140;}
  g.pads[stand].timer=105;g.foot=stand=-1;g.grace=g.queue=0;g.air=0;g.low=false;
  arcade::sound(15);
 }
 int oldX=0,oldY=0;
 if(stand>=0){oldX=g.pads[stand].x;oldY=g.pads[stand].y;}
 movePads();
 if(stand>=0){
  g.x+=g.pads[stand].x-oldX;
  g.y+=g.pads[stand].y-oldY;
  g.grace=80+Quantum;
 }
 if(g.hang>=0){
  const auto& p=g.pads[g.hang];
  g.x=p.x+(g.edge==1?-5:p.w+5);g.y=p.y+12;
  if(g.down||motion==-g.edge){
   g.hang=-1;g.drop=220;
  }else if(g.queue){
   g.x+=g.edge*6;g.usedLeap=false;jump();
  }else if(!g.climb){
   g.foot=g.hang;g.hang=-1;g.bounced=false;g.windmill=false;if(g.level>=18)touch(g.foot,false);g.x+=g.edge*12;g.y=p.y;g.land=65;
   g.usedLeap=false;
   return;
  }else return;
 }
 if(g.hurt)motion=0;
 if(!g.leap&&motion){
  if(g.dir!=motion&&std::fabs(g.vx)>55)g.turn=110;
  g.dir=motion;
 }
 g.low=g.down&&g.foot>=0&&!g.leap&&!g.hurt;
 if(!g.hurt&&g.queue&&(g.foot>=0||g.grace)&&(g.foot<0||stepAt(g.foot).kind!=Awning))jump();
 if(!g.hurt&&g.pendingLeap&&!g.leapWait&&!g.usedLeap){
  g.leap=165;g.leapWait=410;g.usedLeap=true;g.low=false;
  g.vx=(g.boost?231:194)*g.dir;g.vy=std::min(g.vy,-79.f);
  g.foot=-1;g.grace=0;arcade::sound(8);
 }
 g.pendingLeap=false;
 if(!g.leap&&!g.hurt){
  const bool ice=g.foot>=0&&stepAt(g.foot).kind==Ice&&!g.low;
  float speed=g.low?46:(g.boost?139:111);
  float accel=ice?410:(g.foot>=0?1210:(motion?830:575));
  if(g.glide&&motion*g.vx>0)accel=84;
  const int windSpeed=g.level>=18?wind():0;
  g.vx=toward(g.vx,speed*motion+windSpeed,Dt*accel);
 }
 float previousX=g.x;
 g.x=std::clamp(g.x+g.vx*Dt,9.f,float(g.width-10));

 for(int i=0;i<g.count;i++){
  const auto& p=g.pads[i];
  if(g.y<=p.y||g.x<p.x-5||g.x>p.x+p.w+5)continue;
  if(stepAt(i).kind!=Earth&&stepAt(i).kind!=Ice)continue;
  if(previousX<=p.x-5&&g.x>p.x-5)g.x=p.x-5;
  else if(previousX>=p.x+p.w+5&&g.x<p.x+p.w+5)g.x=p.x+p.w+5;
 }
 g.miles+=std::fabs(g.vx)*Dt;
 if(g.foot>=0){
  const auto& p=g.pads[g.foot];
  int a=p.x,b=a+p.w;
  if(g.y<p.y){int mid=perch(p).x;a=mid-32;b=mid+32;}
  if(g.x<a-4||g.x>b+4)g.foot=-1;
 }
 if(g.foot>=0){
  if(g.level/3==11&&stepAt(g.foot).kind==Earth&&g.y==g.pads[g.foot].y&&std::fabs(g.vx)>35){
   int prev=(g.trailMark+5)%6;
   if(!g.born[prev]||std::fabs(g.x-g.prints[prev])>15){
    const int id=g.trailMark;g.prints[id]=roundPos(g.x);g.printY[id]=roundPos(g.y);
    g.born[id]=g.time;g.trailMark=(id+1)%6;
   }
  }
  return;
 }
 float before=g.y;

 if(!g.action&&g.vy<-132&&!g.leap&&!g.bounced)g.vy=-132;

 g.vy=std::min(295.f,g.vy+Dt*(g.leap?435.f:846.f));
 g.y+=g.vy*Dt;
 g.air+=Quantum;
 if(g.vy>=0){
  for(int i=0;i<g.count;i++){
   auto& p=g.pads[i];
   if(g.x<p.x-11||g.x>p.x+p.w+11)continue;
   bool side=shelves(i)&&std::fabs(g.x-perch(p).x)<=36&&before<=perch(p).y;
   if(!side&&!deck(i))continue;
   const int h=side?perch(p).y:p.y;
   if(g.x>=p.x-4&&g.x<=p.x+p.w+4){
    if(before<=(side?h:(g.level>=18?std::max(h,p.wasY):h+(stepAt(i).kind==Lift?1:0)))&&g.y>=h){
     if(g.air>315){g.land=85;arcade::sound(13);}
     if(g.level>=18){
      if(!side)touch(i,g.leap>0);
      g.bounced=false;g.windmill=false;g.glide=0;
     }
     g.foot=i;g.y=h;g.vy=0;g.usedLeap=false;g.air=g.leap=0;
     const auto kind=stepAt(i).kind;
     if(g.queue&&!g.hurt&&kind!=Awning)jump();
     return;
    }
   }else if(!side&&!g.drop&&!g.hurt&&!g.down&&g.y>=h&&g.y<=h+10&&
           (g.x<p.x?motion==1:motion==-1)&&g.vy<275){
    g.hang=i;g.edge=motion;g.climb=160;g.vx=g.vy=0;
    g.usedLeap=false;g.leap=0;g.air=0;g.grace=0;
    return;
   }
  }
 }
 if(g.y>155||(g.level/3==11&&g.y>sea(g.time)+10))damage(true);
}
void simulate(){
 g.time+=Quantum;
 decay(g.boost);decay(g.burst);decay(g.hurt);decay(g.immune);
 decay(g.leap);decay(g.leapWait);decay(g.turn);decay(g.land);
 decay(g.climb);decay(g.drop);
 walk();
 if(g.mode!=Live)return;
 markHalfway();
 decay(g.grace);decay(g.queue);
 if(g.foot>=0&&!g.hurt&&!g.low&&std::fabs(g.vx)<1)
  g.rest=std::min(9000,g.rest+Quantum);
 else g.rest=0;
 const float goal=std::clamp(g.x-97+g.vx*.12f,0.f,float(g.width-240));
 g.cam=toward(g.cam,goal,std::min(218.f*Dt,std::fabs(goal-g.cam)*.064f));
 encounter();
}

namespace a=art;
#include "MisoLand.inc"

void panorama(Scene& c,int x,int y,const Sprite& image){
 const int before=c.n;
 c.sprite(x,y,image,false,2);
 if(c.n!=before)c.ops[before].rad|=4;
}
#include "MisoScenery.inc"
const Sprite& dressed(const Sprite& original){return g.collar?a::withGold(original):original;}
constexpr const Sprite* skies[]={&a::Sky0,&a::Sky1,&a::Sky2,&a::Sky3,&a::Sky4,&a::Sky5};
constexpr const Sprite* trees[]={a::Tree0,a::Tree1,a::Tree2,a::Tree3,a::Tree4};
constexpr const Sprite* tufts[]={a::Grass0,a::Grass1,a::Grass2};
constexpr const Sprite* ripples[]={&a::Ripple0,&a::Ripple1,&a::Ripple2};
constexpr const Sprite* wings[]={&a::Bird0,&a::Bird1,&a::Bird2,&a::Bird1};
constexpr const Sprite* items[]={&a::Treat,&a::Fish,&a::Bell,&a::Nip};
constexpr const Sprite* sit[]={&a::Sit0,&a::Sit1,&a::Sit2,&a::Sit3,&a::Sit4,
                               &a::Sit5,&a::Sit6,&a::Sit7,&a::Sit8,&a::Sit9};
constexpr const Sprite* big[]={&a::Portrait0,&a::Portrait1,&a::Portrait2,&a::Portrait3,
                               &a::Portrait4,&a::Portrait5,&a::Portrait6,&a::Portrait7,
                               &a::Portrait8,&a::Portrait9};
constexpr const Sprite* running[]={&a::Run0,&a::Run1,&a::Run2,&a::Run3,
                                  &a::Run4,&a::Run5,&a::Run6,&a::Run7};
constexpr const Sprite* walking[]={&a::Walk0,&a::Walk1,&a::Walk2,&a::Walk3,
                                  &a::Walk4,&a::Walk5,&a::Walk6,&a::Walk7};
constexpr Color Ink=rgb(0x231b33),Shadow=rgb(0x151529),Paper=rgb(0xfff6df),
                Gold=rgb(0xffdb73),Teal=rgb(0x92efd5),Soft=rgb(0xd2c5dc);
int sitCel(uint32_t t){
 int m=t%5800;
 if(m<125|| (m>4780&&m<4880))return 6;
 if(m>970&&m<1180)return 2;
 if(m>1260&&m<2140)return 3+(m>1690);
 if(m>3400&&m<4040)return 7;
 return (t/370)%2;
}
void bird(Scene& c,int x,int y,uint32_t t,bool mirror=false){
 c.sprite(x-9,y-6,*wings[(t/85)%4],mirror);
}
void forest(Scene& c,int region,int cam,uint32_t t,bool panel=false){
 c.bg=Ink;
 if(region>=6){
  scenery::draw(c,region,cam,t,(panel?(g.mode==Select?g.cursor:lastOpen()):g.level)%3);
  return;
 }
 const int w=skies[region]->w;
 panorama(c,-(cam/9%w),0,*skies[region]);

 if(region!=2){
  c.sprite(-(cam/4%144),89,a::Bush[region],false,3);
 }
 int step=region==1||region==4?185:241;
 if(panel)step=232;
 int pos=cam*4/9+70;
 for(int i=pos/step;i*step-pos<240;i++){
  int k=region==5?2:region==2?3:region==0&&i%3==0?4:(i+region)%2;
  c.sprite(i*step-pos,0,trees[k][region],i%2);
 }
 int wind=region==3?7:region==5?29:54;
 for(int j=0;j<(region==5?12:7);j++){
  int x=int((j*127u+t/wind+8192u-cam/2)%267)-8;
  int y=region==5?int((j*79+t/31)%140)-4:
        region==3?int((j*53+t/44)%124):32+(j*91)%71+wave(t+1301*j,2500,4);
  if(region==5)c.sprite(x,y,a::Flake);
  else if(region==3){
   c.box(x,y,3,1,Gold);c.box(x+int(t/240+j)%2,y+1,2,1,rgb(0xff814a));
  }else if(region==0&&j%3==0)c.sprite(x,y,a::Puff);
  else if(region==4&&((j+t/185)%7<3))c.sprite(x,y,a::Spark);
  else c.box(x,y,2,2,region==4?Gold:Paper);
 }
 if(region!=5&&region!=4){
  c.sprite(213-int((t/31+cam/3)%269),56+wave(t,1560,7),
           (t/140)%2?a::Butterfly:a::Butterfly2);
 }
}
void log(Scene& c,int x,int y,int units,int region){
 c.sprite(x,y,a::Bough[region],false,units);
 c.sprite(x,y,a::Knot[region]);
 c.sprite(x+units*32-5,y,a::Knot[region],true);
}
void floor(Scene& c,int x,int y,int units,int region,bool ice=false){
 c.sprite(x,y+5,a::Dirt[region],false,units,2);
 c.sprite(x,y,a::Sod[region],false,units);
 int w=units*32;
 if(ice){
  c.box(x,y,w,3,rgb(0x72dfff));
  c.box(x,y,w,1,Paper);
  for(int i=0;i<units;i++)c.line(x+i*32+12,y+1,x+i*32+10,y+4,Paper);
 }
}
#include "MisoTerrain.inc"
void terrain(Scene& c,int region,int cam){
 const uint32_t t=g.time;
 if(region==11)c.sprite(-cam%32,sea(t)-2,*land::Surf[t/184%4],false,9);
 for(int i=0;i<g.count;i++){
  const Pad& p=g.pads[i];
  const Step& s=stepAt(i);
  const int x=p.x-cam,y=p.y;
  if(x>240||x+p.w<0)continue;
  if(region>=6)newSurface(c,region,cam,i);
  else if(s.kind==Earth||s.kind==Ice){
   floor(c,x,y,s.tiles,region,s.kind==Ice);
   if(s.kind==Earth){
    if(region==2)c.sprite(x+2,y-21,a::Rush[region]);
    else c.sprite(x+2,y-16,tufts[i%3][region]);
    c.sprite(x+p.w-32,y-16,tufts[(i+1)%3][region],true);
   }
   if(i==0)c.sprite(x+66,y-16,a::Post);
   if(i+1==g.count)c.sprite(x+p.w-63,y-14,a::Bed);
  }else if(region==5&&s.tiles==2){
   c.sprite(x,y,a::FrostBough);
  }else{
   log(c,x,y,s.tiles,region);
  }
  if(region<6&&s.mark==Secret){
   const auto b=perch(p);
   log(c,b.x-cam-32,b.y,2,region);
   c.sprite(b.x-cam-12,b.y-16,a::Grass2[region]);
  }
  if(danger(s.mark)){
   auto enemy=animal(i);
   int u=enemy.x-cam,v=enemy.y;
   const bool alternate=(t/165)%2;
   const bool face=(t+i*427)%2420<1210;
   switch(s.mark){
    case Crab:c.sprite(u-9,v-8,(t+i*427)%3080>=2040?land::Crab2:(alternate?land::Crab0:land::Crab1),face);break;
    case Curl:c.sprite(u-9,v-7,alternate?a::Hog0:a::Hog1,face);break;
    case Toad:c.sprite(u-8,v-7,alternate?a::Frog0:a::Frog1,!face);break;
    case Under:case Hive:c.sprite(u-9,v-8,alternate?a::Bee0:a::Bee1,face);break;
    case Nuts:
     if(region!=5){
      if(v+4>0&&v<y)c.sprite(u-4,v-4,a::Acorn);
     }else if(v<y){
      c.sprite(u-4,v-4,a::Frost);
      int fall=int((g.time+i*427)%2120);
      int z=2+std::min(7,fall/160);
      c.box(u-z,y-2,z*2,2,fall<640?Ink:rgb(0xff6955));
      if(fall>510&&fall<950)c.sprite(u-2,v+9,a::Spark);
     }
     break;
    default:c.sprite(u-a::Briar.w/2,y-a::Briar.h,a::Briar);break;
   }
  }
  for(int k=0;k<lootCount(i);k++){
   if(p.eaten&(1<<k))continue;
   auto l=pickup(i,k);
   int u=l.pos.x-cam,v=l.pos.y+wave(t+i*111+k*242,1350,1);
   if(l.kind==Bell&&std::fabs(g.x-l.pos.x)>53){
    if((t/200)%3)c.sprite(u-2,v-3,a::Spark);
   }else{
    const auto& image=*items[l.kind];
    c.sprite(u-image.w/2,v-image.h/2,image);
    if(l.kind!=Biscuit&&(t/165)%4==0)c.sprite(u+3,v-9,a::Spark);
   }
  }
 }
 if(region>=6)shore(c,region,cam);
 if(region==2)c.sprite(-cam%32,126,*ripples[(t/170)%3],false,9);
}
bool butterfly(){

 return (g.level/3==7||g.level/3==10)&&g.rest>950&&g.rest<2980&&g.foot>=0&&
        stepAt(g.foot).kind==Earth&&g.mode!=Clear;
}
const Sprite& pose(){
 bool odd=(g.time/120)%2;
 if(g.hurt)return odd?a::Ouch1:a::Ouch0;
 if(g.hang>=0)return odd?a::Hang0:a::Hang1;
 if(g.leap)return odd?a::Leap0:a::Leap1;
 if(g.foot<0){
  if(g.windmill){
   if(g.vy<18)return odd?a::WindJump1:a::WindJump0;
   return odd?a::WindFall0:a::WindFall1;
  }
  if(g.vy<18)return odd?a::Jump1:a::Jump0;
  return odd?a::Fall0:a::Fall1;
 }
 if(g.low)return odd?a::Low1:a::Low0;
 if(g.land||g.turn)return a::Land0;
 if(std::fabs(g.vx)>6){
  int index=roundPos(g.miles/3.25f)%8;
  return *(std::fabs(g.vx)<77?walking:running)[index];
 }
 if(g.level>=18){
  const auto& p=g.pads[g.foot];
  if(butterfly()&&g.rest>1430)return a::Sit7;
  if(g.rest>5500)return odd?a::Nap0:a::Nap1;
  if(g.rest>3000&&g.rest<4150){
   constexpr const Sprite* wash[]={&a::Wash0,&a::Wash1,&a::Wash2,&a::Wash3};
   return *wash[(g.rest/106)%4];
  }
  if(g.drops&&g.rest>50){
   constexpr const Sprite* shake[]={&a::Shake0,&a::Shake1,&a::Shake2,&a::Shake3};
   return *shake[(g.drops/55)%4];
  }
  if(g.rest>260&&g.rest<1600&&(g.dir>0?p.x+p.w-g.x:g.x-p.x)<13)
   return odd?a::Peer0:a::Peer1;
 }
 if(g.rest>900)return *sit[sitCel(g.time)];
 return (g.time/315)%3==0?a::Idle0:(g.time/315)%3==1?a::Idle1:a::Idle2;
}
#include "MisoStory.inc"
void actors(Scene& c,int cam){
 const int x=roundPos(g.x)-cam,y=roundPos(g.y);
 const uint32_t t=g.time;
 if(g.bird.life){
  const int bx=roundPos(birdScreenX(g.bird)),by=roundPos(birdScreenY(g.bird));
  if(g.level>=18&&g.bird.life<=1230&&g.bird.life>FlyAwayMs&&g.bird.perched)
   c.sprite(bx-9,by-6,story::Perch,g.bird.dir<0);
  else bird(c,bx,by,t,g.bird.dir<0);
 }
 if(butterfly()){
  int off=std::max({1460-g.rest,g.rest-2470,0});
  c.sprite(x+g.dir*(16+off/7+wave(t,870,5))-4,y-35+wave(t,580,4)-off*off/2070,
           (t/121)%2?a::Butterfly:a::Butterfly2);
 }
 if(g.foot>=0)c.box(x-9,y,18,2,rgb(0x624354),1);
 if(g.boost||g.leap){
  for(int j=0;j<3;j++){
   int dx=10+j*5+((t/31+3*j)%5);
   int dy=6+j*4;
   c.box(x-g.dir*dx-(g.dir>0?6:0),y-dy,6,1,g.boost?Teal:Gold);
  }
 }else if((g.land||g.turn||std::fabs(g.vx)>101)&&g.foot>=0){
  int phase=t/45%6;
  c.box(x-g.dir*(13+phase),y-phase,3,2,Paper);
  c.box(x-g.dir*(18+phase),y-3,2,1,Gold);
 }
 if(g.burst){
  for(int j=0;j<6;j++){
   int f=290-g.burst,a=(j%2?1:-1)*(4+(f*(j/2+1))/48);
   int b=-f/14+f*f/4500-(j%3)*4;
   c.box(g.sparks.x-cam+a,g.sparks.y+b,g.burst>90?2:1,2,g.flash);
  }
 }
 if(g.mode==Clear){
  if(g.clock<630)c.sprite(x-16,y-26-wave(g.clock,315,2),dressed(g.clock%360<180?a::Cheer0:a::Cheer1));
  else{
   c.sprite(x-16,y-27,dressed((g.clock/630)%2?a::Nap0:a::Nap1));
   c.sprite(x+9,y-23-(g.clock/180)%6,a::Doze);
   c.sprite(x+16,y-29-(g.clock/180)%6,a::Doze);
  }
 }else if(!g.immune||g.hurt||t/70%4!=0){
  c.sprite(x-16,y-24,dressed(pose()),g.dir<0);
  if(g.level>=18&&g.rest>5500)c.sprite(x+9,y-26-int(t/217%5),a::Doze);
  if(g.drops&&g.rest>50)for(int j:{-1,1})c.box(x+j*(10+int(490-g.drops)/28),y-17+wave(t,270,5),2,2,Teal);

 }
}
void hud(Scene& c){
 char msg[32];
 c.box(4,3,g.bell?93:76,15,Ink,5);
 for(int n=0;n<3;n++)c.sprite(9+12*n,7,g.hp>n?a::Heart:a::Hollow);
 c.sprite(50,7,a::Treat);
 std::snprintf(msg,sizeof msg,"%d",g.treats);
 c.text(60,10,msg,Mini,Paper,17);
 if(g.bell)c.sprite(81,4,a::Bell);
 c.box(159,3,77,15,Ink,5);
 c.sprite(164,7,g.usedLeap||g.leapWait?a::PawWait:a::Paw);
 std::snprintf(msg,sizeof msg,"%d-%d",1+g.level/3,1+g.level%3);
 c.text(180,10,msg,Mini,Soft,25);
 std::snprintf(msg,sizeof msg,"%d",g.score);
 c.text(231,10,msg,Mini,Gold,30,2);
 if(g.boost){
  c.box(100,4,56,13,Ink,5);
  c.sprite(103,6,a::Nip);c.box(116,9,1+35*g.boost/BoostMs,3,Teal);
 }
 if(g.time<1620&&g.x<105){
  const auto* name=trails[g.level].name;
  int w=width(name,Nav)+20;
  c.box(120-w/2,24,w,18,Ink,6);
  c.text(120,33,name,Nav,Paper,w,1);
 }
}
void panel(Scene& c,int x,int y,int w,int h){
 c.box(x,y+2,w,h,Shadow,8);
 c.box(x,y,w,h,Ink,8);
}
void button(Scene& c,int x,int y,int w,const char* label){
 c.box(x,y+2,w,18,rgb(0xc77a4d),5);
 c.box(x,y,w,18,Gold,5);
 c.text(x+w/2,y+9,label,Nav,Ink,w-4,1);
}
void cover(Scene& c){
 const auto t=g.clock;
 int n=lastOpen(),r=n/3;
 forest(c,r,0,t,true);
 if(r<6){
  floor(c,0,89,8,r);
  for(int j=0;j<8;j++)if(j!=1&&j!=2)c.sprite(j*32,73,tufts[j%3][r]);
 }else{
  bank(c,r-6,0,89,8);
  c.sprite(5,70,*land::Edge[r-6]);c.sprite(207,70,*land::Edge[r-6],true);
 }
 c.sprite(32,41,golden()?a::withGold(*big[sitCel(t)]):*big[sitCel(t)]);
 bird(c,80+wave(t,3700,3),35+wave(t,1730,5),t,true);
 c.sprite(91,13+wave(t,2300,1),a::Logo);
 if(t/240%6<3)c.sprite(194,24,a::Spark);
 char msg[40];
 std::snprintf(msg,sizeof msg,"%d-%d   %s",n/3+1,n%3+1,Woods[r]);
 int w=width(msg,Mini)+16;
 c.box(162-w/2,65,w,16,Ink,5);
 c.text(162,73,msg,Mini,Paper,w,1);
 c.box(0,98,240,37,Ink);

 button(c,6,106,n?118:104,n?"Enter = Continue":"Enter = Play");
 c.text(n?156:147,115,"L = Levels",Mini,Paper,55,1);
 c.text(n?211:207,115,"H = Help",Mini,Teal,48,1);
}
void duration(char* b,size_t n,uint32_t t){
 if(!t)std::snprintf(b,n,"--.- s");
 else std::snprintf(b,n,"%u.%u s",unsigned(t/1000),unsigned(t/100%10));
}
void levels(Scene& c){
 const auto t=g.clock;
 const int k=g.cursor,r=k/3,limit=lastOpen();
 forest(c,r,31,t,true);
 c.box(12,6,216,21,Ink,7);
 c.text(23,16,"<",Bold,Gold);
 c.text(120,16,Woods[r],Bold,Paper,173,1);
 c.text(207,16,">",Bold,Gold);
 int n=k%3;
 char msg[60];
 for(int j=0;j<3;j++){
  int x=24+76*j,num=3*r+j;
  if(j<2)c.box(x+37,44,39,2,Paper);
  c.box(x,33,38,23,Ink,6);
  if(n==j)c.box(x+2,35,34,19,Gold,5);
  if(num>limit)c.sprite(x+15,41,a::Lock);
  else{
   std::snprintf(msg,sizeof msg,"%d-%d",r+1,j+1);
   c.text(x+19,44,msg,Nav,n==j?Ink:Paper,33,1);
   if(collected(num))c.sprite(x+29,29,a::Bell);
  }
 }
 c.box(0,64,240,71,Ink);
 const char* label=trails[k].name;
 c.text(k>=18?96:120,76,label,width(label,Bold)>168?Nav:Bold,Paper,k>=18?178:142,1);
 c.sprite(188,70,a::Bell);
 std::snprintf(msg,sizeof msg,"%d/%d",bells(),Count);
 c.text(201,76,msg,Mini,Gold,39);
 if(k>limit)c.text(120,95,"Finish the previous trail to unlock",Mini,Soft,234,1);
 else{
  char tm[20];
  duration(tm,sizeof tm,fastest(k));
  std::snprintf(msg,sizeof msg,"Best   %d       Fastest   %s",best(k),tm);
  c.text(120,95,msg,Mini,Teal,233,1);
 }
 if(bells()==Count){
  c.keys(120,118,golden()?"C = Standard collar    Enter = Play":"C = Gold collar    Enter = Play",Paper,Gold,236);
 }else c.keys(120,118,k>limit?"Left/Right = Browse    Esc = Back":
        "Left/Right = Browse    Enter = Play    Esc = Back",Paper,Gold,236);
}
void help(Scene& c){
 c.bg=Ink;
 c.text(10,12,"Miso",Bold,Gold);
 c.text(230,12,"Esc = Back",Mini,Soft,90,2);
 c.keys(120,33,"Left/Right = Move    Down = Crouch",Gold,Paper,236);
 c.keys(120,48,"Hold A = Jump higher    S = Pounce",Gold,Paper,236);
 c.sprite(11,59,a::Paw);
 c.text(25,63,"Ready    Enter = Pause or resume",Mini,Paper,212);
 c.box(11,75,218,1,rgb(0x64536b));
 c.sprite(12,86,a::Fish);c.text(30,91,"Heal",Mini,Teal);
 c.sprite(76,86,a::Nip);c.text(91,91,"Boost",Mini,Teal);
 c.sprite(143,85,a::Bell);c.text(160,91,"Hidden bell",Mini,Teal);
 c.sprite(10,106,a::Bed);
 c.text(51,114,"Find the bed on each trail",Nav,Gold,185);
}
#include "MisoFinish.inc"
void modal(Scene& c){
 const bool clear=g.mode==Clear,won=clear&&g.level==Count-1;
 int x=clear?7:29,w=clear?158:182,m=x+w/2;
 panel(c,x,10,w,112);
 char msg[60];
 if(clear){
  char tm[24];duration(tm,sizeof tm,g.time);
  c.text(m,26,won?"Journey complete":g.level==17?"Home at last!":"Trail clear!",Bold,Gold,w-4,1);
  std::snprintf(msg,sizeof msg,"%d pts      %s",g.score,tm);
  c.text(m,46,msg,Nav,Paper,w-8,1);
  if(won){
   std::snprintf(msg,sizeof msg,"%d of %d bells found",bells(),Count);
   c.text(m,62,msg,Mini,Teal,w-6,1);
  }else c.text(m,62,g.newScore?"New best score":g.newTime?"New best time":
              g.bell?"Bell found":"Sweet dreams",Mini,Teal,w-6,1);
  if(g.bell)c.sprite(x+w-20,19,a::Bell);
  if(g.checkpoint.visible()){
   g.checkpoint.lane(c,m,93,rgb(0x3b2b4c),Paper,Gold,*walking[g.checkpoint.frame/2%8]);
   return;
  }
  button(c,x+13,75,w-26,won?"Enter = Finale":"Enter = Next");
  c.text(m,107,"R = Replay    Esc = Exit",Mini,Soft,w-8,1);
  return;
 }
 const bool pause=g.mode==Paused;
 const bool retry=g.mode==Lost;
 c.text(m,26,pause?"Paused":retry?"Out of hearts":"Restart trail?",Bold,Gold,w-4,1);
 c.text(m,46,trails[g.level].name,Nav,Paper,w-6,1);
 if(pause)std::snprintf(msg,sizeof msg,"R = Restart    H = Help");
 else if(retry)std::snprintf(msg,sizeof msg,"%d pts      Best   %d",g.score,best(g.level));
 else std::snprintf(msg,sizeof msg,"Lose this run's treats");
 c.text(m,62,msg,Mini,Soft,w-8,1);
 button(c,x+26,75,w-52,pause?"Enter = Resume":retry?"Enter = Try again":"Enter = Restart");
 c.text(m,107,pause||retry?"L = Levels    Esc = Exit":"Esc = Cancel",Mini,Teal,w-4,1);
}
}

bool ready(){return slot.ready();}
void park(){slot.park();}
void open(uint32_t now){
 if(!ready())return;
 g.online=true;g.frozen=false;g.stamp=now;g.carry=0;
 g.checkpoint.resume(Game);
 stopInput();
}
void leave(){
 if(!slot.get())return;
 if(g.mode==Live||g.mode==Restart)g.mode=Paused;
 g.online=g.frozen=false;g.checkpoint.action=0;
 stopInput();
}
void freeze(bool on,uint32_t now){
 if(!slot.get()||on==g.frozen)return;
 g.frozen=on;g.stamp=now;g.carry=0;
 stopInput();
}
bool saving(){return slot.get()&&g.online&&g.checkpoint.busy();}
bool storyActive(){
 return slot.get()&&g.online&&(g.mode==Morning||g.mode==Nest||
       (g.mode==Finale&&g.clock<ShowTotalMs));
}
bool playing(){return slot.get()&&g.online&&!g.frozen&&g.mode==Live;}
bool back(uint32_t now){
 if(!slot.get()||g.frozen)return false;
 switch(g.mode){
  case Morning:start(18,now);change(Paused,now);return true;
  case Nest:case Finale:g.previous=Cover;g.cursor=Count-1;change(Select,now);return true;
  case Live:case Restart:change(Paused,now);return true;
  case Select:case Help:change(g.previous,now);return true;
  default:return false;
 }
}
void held(bool left,bool right,bool down,bool action,bool special){
 if(!playing())return;
 g.left=left;g.right=right;g.down=down;
 g.action=action;
 (void)special;
}
void key(int k,uint32_t now){
 if(!slot.get()||!g.online||g.frozen)return;
 if(k>='a'&&k<='z')k-='a'-'A';
 if(k==27){back(now);return;}
 bool enter=k==13||k==10;
 if(g.mode==Clear&&g.checkpoint.visible()){
  if(g.checkpoint.resolve(Game,enter,k=='S'))return;
  if(enter||k=='R'||k=='L')g.checkpoint.queue(k);
  return;
 }
 if(g.mode==Live){
  if(enter)change(Paused,now);
  else if(k=='A'||k==' ')g.queue=90;
  else if(k=='S')g.pendingLeap=true;
  return;
 }
 if(g.mode==Morning||g.mode==Nest||g.mode==Finale){
  if(enter){
   if(g.mode==Morning)start(18,now);
   else if(g.mode==Nest)change(Finale,now);
   else if(g.clock<ShowTotalMs){g.clock=ShowTotalMs;arcade::sound(29);}
   else back(now);
  }
  return;
 }
 if(g.mode==Select){
  if(k=='C'&&bells()==Count){
   g.collar=!golden();save(arcade::trail::Collar,g.collar?1u:0u);
   return;
  }
  int d=k==PShell::LEFT?-1:k==PShell::RIGHT?1:k==PShell::UP?-3:k==PShell::DOWN?3:0;
  g.cursor=(g.cursor+d+Count)%Count;
  if(enter&&g.cursor<=lastOpen())start(g.cursor,now);
  return;
 }
 if(g.mode==Help){if(enter||k=='H')change(g.previous,now);return;}
 if(g.mode==Paused&&k=='R'){change(Restart,now);return;}
 if(g.mode==Clear&&k=='R'){start(g.level,now);return;}
 if(g.mode==Clear&&g.level==Count-1&&enter){change(Nest,now);return;}
 if(g.mode!=Restart&&k=='L'){
  g.previous=g.mode==Clear&&enter?Cover:g.mode;
  g.cursor=g.mode==Cover?lastOpen():g.level;
  change(Select,now);return;
 }
 if((g.mode==Cover||g.mode==Paused)&&k=='H'){g.previous=g.mode;change(Help,now);return;}
 if(!enter)return;
 switch(g.mode){
  case Cover:arcade::sound(9);start(lastOpen(),now);break;
  case Paused:change(Live,now);break;
  case Restart:case Lost:start(g.level,now);break;
  case Clear:
   if(g.level==17)change(Morning,now);
   else start(g.level+1,now);
   break;
  default:break;
 }
}
bool tick(uint32_t now){
 if(!slot.get()||!g.online||g.frozen)return false;
 const uint32_t elapsed=std::min(now-g.stamp,80u);
 g.stamp=now;
 if(g.mode==Morning||g.mode==Nest||g.mode==Finale){
  const bool idle=g.mode==Finale&&g.clock>=ShowTotalMs;
  const uint32_t frame=g.clock/110;
  tale(elapsed,now);
  return !idle||frame!=g.clock/110;
 }
 if(g.mode==Clear&&g.checkpoint.advance(Game,now)){
  g.clock+=elapsed;

  if(!g.checkpoint.visible()&&g.checkpoint.action){
   int k=g.checkpoint.action;g.checkpoint.action=0;key(k,now);
  }
  if(g.mode==Clear&&g.level==Count-1&&!g.checkpoint.visible())change(Nest,now);
  return true;
 }
 if(g.mode!=Live){
  if(g.mode!=Clear&&g.mode!=Cover&&g.mode!=Select)return false;
  const uint32_t frame=g.clock/80;
  g.clock+=elapsed;
  return frame!=g.clock/80;
 }
 g.carry+=elapsed;
 bool dirty=false;
 while(g.carry>=Quantum&&g.mode==Live){
  g.carry-=Quantum;simulate();dirty=true;
 }
 return dirty;
}
void draw(Scene& c,uint32_t){
 if(!slot.get())return;
 switch(g.mode){
  case Morning:morning(c,g.clock);return;
  case Nest:nest(c,g.clock);return;
  case Finale:celebration(c);return;
  case Cover:cover(c);return;
  case Select:levels(c);return;
  case Help:help(c);return;
  default:break;
 }
 const int region=g.level/3,cam=roundPos(g.cam);
 forest(c,region,cam,g.time);
 terrain(c,region,cam);
 actors(c,cam);
 if(g.mode==Live){
  hud(c);
  if(g.arrival&&g.time<220)c.luminance=uint8_t(255*g.time/220);
 }else modal(c);
}
#undef g
}
