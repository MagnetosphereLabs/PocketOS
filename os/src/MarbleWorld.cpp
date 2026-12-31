#include "MarbleWorld.h"
#include <cmath>
#include <algorithm>
#include <cstring>

namespace marble {
namespace {
constexpr int d[4]={-Cols,1,Cols,-1};
constexpr int reverse(int n){return n^2;}
int heading(int from,int to){return to==from-1?3:to==from+1?1:to>from?2:0;}
bool border(int i,int n){
 return n==0?i<Cols:n==1?i%Cols==Cols-1:n==2?i>=Count-Cols:i%Cols==0;
}
int index(float x,float y){return int(x-6)/12+Cols*(int(y-12)/12);}
void stamp(World& w,int i,Tile kind,int info=0){
 w.cells[i]=uint8_t((w.cells[i]&15)+(int(kind)<<4));w.detail[i]=info;
}
void cut(World& w,int i,int n){
 w.cells[i]&=~(1<<n);w.cells[i+d[n]]&=~(1<<reverse(n));
}
struct Random {
 uint32_t v;
 unsigned pick(unsigned length){
  v^=v<<13;v^=v>>17;v^=v<<5;
  return v%length;
 }
};

enum Feature { Pits=1, Posts=2, Frost=4, Shutters=8, Key=16, Flow=32, Poles=64, Thin=128 };
struct Card {const char* name;const char* route;unsigned char features;};
constexpr int H=Pits,B=Posts,I=Frost,T=Shutters,K=Key,F=Flow,M=Poles,C=Thin;
constexpr Card book[]={

 {"The First Turn","A1G3",0},
 {"Brake Point","A3D0G",0},
 {"Rail Yard","G0B2F3",H},
 {"Spring Return","A2C0F3G",B},
 {"Brass Pins","B0E2C3G",H+B},
 {"Brass Latch","A1E3G0",K},
 {"Side Pocket","F1B3G0A",K+H},
 {"Double Back","A0C3E1G3",B+K},
 {"The Flyover","A1F3D0G",H+B},
 {"Cabinet Works","A3C0F2B1A",H+B+K},

 {"First Frost","A3F1C0",I},
 {"Cold Front","G0E3B1A",I+H},
 {"Thin Ice","A0B2E1G",I+C},
 {"Meltwater","A3C1F2G",I+F},
 {"Snowbank","G2D0B3F",I+B+T},
 {"Broken Lake","B3F0D2G",I+C+H},
 {"Frozen Arch","A2E0B3G",I+K},
 {"Glass Channel","G0A3D1F3",I+F+H},
 {"Avalanche","C1G3A0E2",I+B+C+H},
 {"Ice Palace","G1B3E0A2",I+H+C+K},

 {"Tick Tock","A2D0G3",T},
 {"Escapement","G3C0A2",T+B},
 {"Moving Parts","B0E2G3A",F+B},
 {"Long Hand","A0D3F1B",T+F},
 {"Counterweight","G2C0A3E",K+B},
 {"Crown Wheel","A1G3D0F",T+B+H},
 {"Two Shafts","C2F0A3G",T+F+B},
 {"Clock Tower","F3A1D2G0B",K+F+H},
 {"The Regulator","A2D0G3B1C",T+B+F+H},
 {"Midnight Chime","G3A1E0C2F",T+H+F+B},

 {"Mill Stream","A1C3F0",F},
 {"Water Wheel","G2B0E3",F+B},
 {"Mossy Steps","A3B1E0G2",K+H},
 {"Sinkholes","A0C3G1E2",H+C},
 {"Vine Bridge","G1A3D0",F+C},
 {"Old Aqueduct","G2D0A3F1",F+K},
 {"River Bend","A3C0G2E1B",F+C+H},
 {"Broken Temple","B2E1A0G3",H+K+C},
 {"The Spillway","G1C3A0F2D",F+H+C+B},
 {"Hidden Basin","A1G3B0A",F+H+C+K},

 {"Under and Over","D0F3A1G",H},
 {"Mirror Span","G1C3E0A",K},
 {"Quartz Vein","C3F1A0E2",H+B},
 {"Two Horizons","A2G0D3F",F+H+T},
 {"Glacial Rift","G2B0E3A",I+H+C},
 {"Blue Diamond","D3G1A2F0",H+K+B},
 {"Fault Lines","C0F2A1D3",F+K+H},
 {"Twin Spires","B1F3C0A2",C+H+B+T},
 {"The Great Chasm","G1C3E0B",I+B+H+K},
 {"Prism Canyon","A2F0B3G",F+K+H+C},

 {"Ingot Run","B0F3C1",T+F},
 {"Hammer Fall","G0A2E1C3",T+H},
 {"The Crucible","G2C3A0F1",F+H+B},
 {"Steam Press","B2G0D3A",T+B+H},
 {"Furnace Door","G3A1F2C0",K+H+F},
 {"Pouring Line","A2D3G0B1F",T+F+B},
 {"Blast Pipe","A3F1B2D0G",T+F+H},
 {"Hot Rivets","B0G2A3E1",K+F+B+H},
 {"Molten Core","G2A0C3F",T+B+H+C},
 {"Iron Cathedral","A1G3C0B",T+F+H+B+C},

 {"Weightless","A0E2B3G",M},
 {"Flux Lines","G2A0D3",M+B},
 {"Gravity Well","B1F3A0G",M+H},
 {"Transfer Burn","A2E3G0D1",M+F},
 {"Magnetic Lock","G3A1D0F2",M+K},
 {"Stellar Wind","A0G2C3E1",M+H+F},
 {"Two Moons","A3G0B2E1C",M+B+T},
 {"Event Horizon","G1A3D0B",M+K+C+H},
 {"Nebula","C2G3A0F1D",M+H+T+F},
 {"Escape Velocity","G2A0E3B",M+B+F+H+T}
};
static_assert(sizeof(book)/sizeof(*book)==70);
constexpr const char* tips[][10]={
 {"Tilt gently toward the gold cup","Reverse tilt early to brake","Steer around dark pits","Bank off the round pins","Brake before a tight corner","Light the pad to open the gate","Pass the pad before the door","Mint arrows launch over a pit","Go under the bridge vertically","Finish all three boards"},
 {"Ice keeps you rolling longer","Brake early on blue ice","Keep moving over cracked tiles","Ride the arrows on the floor","Use snow to slow down","Stay off thin ice near turns","Cross the high bridge sideways","Currents carry you faster","Slow down before turning","Finish all three ice courses"},
 {"Wait for the shutter to open","Gears can bounce you back","Ride the moving belt","Brake before the shutter","Step on the pressure plate","Watch the shutter cycle","Lean against moving belts","The pad powers the gate","Wait just short of the shutter","Clear three clockwork boards"},
 {"Follow or resist the current","Keep clear of spinning posts","Light the switch on the floor","Cross weak tiles quickly","Pass underneath from the top","Touch the pad to open the gate","Slow down before each bend","Visit the pad before the door","Counter the current with tilt","Complete the three river runs"},
 {"The upper deck runs sideways","Find the pad before the gate","Watch the bridge shadow","Roll straight under the bridge","Look for a safe braking lane","Take the overpass sideways","Find the pad on the way up","Cracked floors can give way","Ice carries your momentum","Three chambers below ground"},
 {"Brake as the shutter closes","Wait for a gap in the cycle","Arrows carry you along","Pins can launch you sideways","Tap the pad to unlock the door","Time the door before crossing","Cross the belt at an angle","Power the door at the switch","Brake before the rail ends","Escape all three furnaces"},
 {"Magnets alternate push and pull","Approach a pole from the side","Pull away before the next turn","Arrows add to your speed","Power the gate at the switch","Brake early in low gravity","Cross during the open cycle","Pass the pad to power the door","Tilt against magnetic pull","Three final orbital courses"}
};

unsigned phase(const World& w,int i){return (w.ticks+unsigned(i)*17u)%200u;}
}
const char* courseName(unsigned l){return book[l%70].name;}
const char* hint(unsigned l){return tips[l%70/10][l%10];}
bool open(const World& w,int i){
 return timed(w,i)?w.last==i||phase(w,i)<116:!w.locked;
}
namespace {
struct Layout {
 World& w;
 Random r;
 uint8_t region[Count]{};
 int gate=-1;
 bool trace(const char* s){
  int xs[7],ys[4];
  bool mirror=r.pick(2),flip=r.pick(2);
  for(int i=0;i<7;i++){
   int x=3*i+(i==6?0:int(r.pick(2)));
   xs[i]=mirror?18-x:x;
  }
  for(int i=0;i<4;i++){
   int y=3*i+(i>1?-int(r.pick(2)):int(r.pick(2)));

   if(i==2&&y==5)y=6;
   ys[i]=flip?9-y:y;
  }
  int pos=xs[s[0]-'A']+Cols*ys[s[1]-'0'];
  int bridge=-1;
  region[pos]=1;w.path[w.length++]=pos;
  for(s+=2;*s;s++){
   int target=*s>='A'?pos-pos%Cols+xs[*s-'A']:pos%Cols+Cols*ys[*s-'0'];
   while(pos!=target){
    int n=target/Cols==pos/Cols?(target>pos?1:3):(target>pos?2:0);
    cut(w,pos,n);pos+=d[n];
    if(region[pos]){
     if(bridge!=-1||pos%Cols==0||pos%Cols==Cols-1)return false;
     bridge=pos;
    }
    region[pos]=1;
    if(w.length==Count)return false;
    w.path[w.length++]=pos;
   }
  }
  if(bridge>=0){
   if(w.cells[bridge]&15)return false;
   stamp(w,bridge,Bridge);
   stamp(w,bridge-1,Ramp,1);
   stamp(w,bridge+1,Ramp,3);
   if(w.world==2||w.world==4||w.world==5)
    w.detail[bridge+(r.pick(2)?1:-1)]|=8;
  }
  stamp(w,w.path[0],Start);
  stamp(w,w.path[w.length-1],Exit);
  w.checkpoint=w.last=w.path[0];
  w.x=cx(w.last);w.y=cy(w.last);
  return true;
 }

 bool improvise(int difficulty){
  char plan[17];
  bool occupied[4][7]{};
  int x=r.pick(7),y=r.pick(4),crossings=0,len=2;
  plan[0]='A'+x;plan[1]='0'+y;occupied[y][x]=true;
  int target=6+difficulty/2+r.pick(3);
  while(len<target){
   bool horizontal=!(len&1);
   int n=horizontal?7:4,start=r.pick(n),best=-1,top=0,tax=0;
   for(int trial=0;trial<n;trial++){
    int ix=(start+trial)%n,dx=horizontal?ix-x:0,dy=horizontal?0:ix-y;
    if(occupied[y+dy][x+dx])continue;
    int dist=std::abs(dx+dy);
    int fee=0;
    for(int j=1;j<dist;j++)fee+=occupied[y+j*dy/dist][x+j*dx/dist];
    if(fee+crossings>1)continue;
    int q=int(r.pick(10))+std::min(3,dist);
    if(q>top){top=q;best=ix;tax=fee;}
   }
   if(best<0)break;
   crossings+=tax;
   plan[len++]=(horizontal?'A':'0')+best;
   int& at=horizontal?x:y;
   while(at!=best){at+=(best>at?1:-1);occupied[y][x]=true;}
  }
  plan[len]=0;
  return len>=6&&trace(plan)&&w.length>=20;
 }

 void visit(int j,Tile kind,bool branch){
  int i=w.path[j];
  if(branch&&w.length<=Count-2){
   int k=r.pick(4);
   for(int t=0;t<4;t++,k=(k+1)&3){
    int off=i+d[k];
    if(border(i,k)||region[off])continue;
    cut(w,i,k);region[off]=region[i];
    memmove(&w.path[j+3],&w.path[j+1],w.length-j-1);
    w.path[j+1]=off;w.path[j+2]=i;w.length+=2;
    stamp(w,off,kind);return;
   }
  }
  stamp(w,i,kind);
 }
 int find(int desired,bool straight=false){
  for(int k=0;k<w.length;k++){
   int j=desired+((k&1)?-1:1)*((k+1)/2);
   if(j<1||j+1>=w.length||tile(w,w.path[j])!=Floor)continue;
   if(straight&&w.path[j+1]+w.path[j-1]!=2*w.path[j])continue;
   return j;
  }
  return -1;
 }
 bool accents(int features,bool zen,bool easy,int difficulty){
  int n=w.length;
  if(features&(Key|Shutters)){
   gate=find(n*3/4,true);
   if(gate<0)return false;
   stamp(w,w.path[gate],Gate,heading(w.path[gate],w.path[gate+1])+(features&Shutters?((w.world==1||w.world==4||w.level==56||w.level==69)?12:4):0));
   for(int i=gate+1;i<n;++i)region[w.path[i]]=2;
   if(features&Key){
    int k=find(n/3);
    if(k<1||k>=gate)return false;
    visit(k,Pad,!easy);w.locked=true;
   }
  }
  if(!easy&&!zen){
   int k=find(n/2);
   if(k>0)stamp(w,w.path[k],Flag);
  }
  if(!zen)for(int target:{n/5,n*2/5+1,n*4/5}){
   int k=find(target);
   if(k<0)return false;
   visit(k,Crystal,!easy&&(w.total==1||(difficulty>5&&w.total==0)));++w.total;
  }
  if(features&Flow)for(int j=0;j<3;j++){
   int k=find(n*(2+j*3)/10,true);
   if(k>0)stamp(w,w.path[k],Belt,heading(w.path[k],w.path[k+1]));
  }
  if(features&Frost){

   int budget=12;
   for(int i=1;i<n-1&&budget;i++){
    int k=w.path[i];if(tile(w,k)!=Floor)continue;
    bool bend=w.path[i+1]+w.path[i-1]!=2*k;
    if(bend||r.pick(5)<3){
     stamp(w,k,bend?Snow:Ice);
     --budget;
    }
   }
  }

  int holes=(features&H)?2+difficulty/3:0,pins=(features&B)?2+difficulty/5:0;
  int cracks=features&C?2:0,magnets=(features&M)?3:0;
  for(int turn=1;turn>=0;turn--)for(int a=0;a<80&&(holes||pins||cracks||magnets);a++){
   int j=2+r.pick(n-4),i=w.path[j];
   if(tile(w,i)==Ramp||tile(w,i)==Gate||tile(w,i)==Bridge)continue;
   int dir=turn?heading(w.path[j-1],i):r.pick(4);
   if(border(i,dir))continue;
   int h=i+d[dir];
   if(region[h])continue;
   cut(w,i,dir);region[h]=region[i];
   if(magnets){stamp(w,h,Magnet);w.magnet[w.poles++]=h;--magnets;}
   else if(cracks){stamp(w,h,Crack);--cracks;}
   else if(pins){stamp(w,h,Bumper);--pins;}
   else {stamp(w,h,Hole);--holes;}
  }
  return true;
 }

 void jump(){
  for(int a=1;a<w.length-4;a++)for(int b=a+8;b<w.length-1;b++){
   int first=w.path[a],last=w.path[b],dif=last-first;
   if(std::abs(dif)!=4*Cols&&!(first/Cols==last/Cols&&std::abs(dif)==4))continue;
   if(fixed(first)||fixed(last)||region[first]!=region[last])continue;
   int dx=dif/4;
   int run=first+dx,hole=run+dx,land=hole+dx;
   if(region[run]||region[hole]||region[land])continue;
   region[run]=region[hole]=region[land]=region[first];
   int dir=heading(first,run);
   for(int i=first;i!=last;i+=dx)cut(w,i,dir);
   stamp(w,run,Belt,8+dir);stamp(w,hole,Hole);
   return;
  }
 }
 bool fixed(int i)const{
  Tile k=tile(w,i);return k==Gate||k==Ramp||k==Bridge;
 }
 void branches(int loops){

  uint8_t fringe[Count];int count=0;
  for(int i=0;i<Count;i++)if(region[i]&&!fixed(i))fringe[count++]=i;
  while(count){
   int a=r.pick(count),i=fringe[a],n=r.pick(4),todo=4;
   while(todo&&(border(i,n)||region[i+d[n]])){--todo;n=(n+1)&3;}
   if(!todo){fringe[a]=fringe[--count];continue;}
   int j=i+d[n];
   cut(w,i,n);region[j]=region[i];fringe[count++]=j;
  }
  for(int a=0;a<180&&loops;a++){
   int i=r.pick(Count),n=r.pick(2),j=i+d[n];
   if(!border(i,n)&&region[i]==region[j]&&!fixed(i)&&!fixed(j)&&(w.cells[i]&(1<<n))){
    cut(w,i,n);--loops;
   }
  }
 }
};
uint32_t scramble(uint32_t v){
 v^=v>>16;v*=0x7feb352d;v^=v>>15;v*=0x846ca68b;v^=v>>16;return v?v:1;
}
bool design(World& w,Mode mode,unsigned level,uint32_t seed,unsigned stage,int attempt){
 bool story=mode==Adventure||mode==TimeTrial,zen=mode==Zen;
 level%=70;
 w=World{};w.seed=story?level+1:seed;
 w.level=level;w.world=level/10;
 w.stages=story&&level%10==9?3:1;
 w.stage=stage%w.stages;
 int difficulty=level%10;
 Layout m{w,{scramble(w.seed+0xadd024u*level+0xe5c7587u*w.stage+0x1674616bu*attempt)}};
 memset(w.cells,15,sizeof w.cells);

 if(attempt==4){
  if(!m.trace("A1G3")||!m.accents(0,zen,true,0))return false;
  m.branches(22);return true;
 }
 unsigned course=story?(w.stage?level-1-m.r.pick(4):level):m.r.pick(70);
 int features=book[level].features;
 if(zen)features&=Frost|Flow;
 if(!story&&!zen&&difficulty>4&&!(features&Key)&&m.r.pick(3)==0)features|=Shutters;
 if(!story&&attempt<2&&w.world!=4){
  if(!m.improvise(difficulty))return false;
 }else if(!m.trace(book[course].route))return false;
 if(!m.accents(features,zen,level<2,difficulty))return false;
 if(!zen&&difficulty>=3&&w.world!=3)m.jump();
 m.branches(zen?38:25-difficulty);
 return true;
}
}
namespace {
constexpr float dt=.01f;
inline float sq(float x){return x*x;}
inline float clamp(float x,float margin){return x>margin?margin:x<-margin?-margin:x;}
void impact(World& w,uint16_t& result,float speed){
 if(speed>=18.f){result|=Hit;w.impact=std::max(w.impact,std::min(1.f,speed*.012f));}
}

void hit(World& w,float& velocity,uint16_t& result,float rebound){
 impact(w,result,std::abs(velocity));
 velocity=std::abs(velocity)<14.f?0.f:-rebound*velocity;
}
void separate(World& w,float x,float y,float radius,float bounce,uint16_t& result,bool post){
 float dx=w.x-x,dy=w.y-y,rr=sq(dx)+sq(dy);
 if(rr>=sq(radius)||rr<.000001f)return;
 float scale=1.f/std::sqrt(rr);dx*=scale;dy*=scale;
 w.x=x+dx*radius;w.y=y+dy*radius;
 float dot=w.vx*dx+w.vy*dy;
 if(dot<0){
  impact(w,result,-dot);
  float impulse=-dot*(dot<-12.f?1.f+bounce:1.f);
  if(post&&dot<-12.f){impulse=std::max(impulse,45.f-dot);result|=Bounce;}
  w.vx+=dx*impulse;w.vy+=dy*impulse;
 }
}
void walls(World& w,int i,uint16_t& result){

 float x=cx(i),y=cy(i),dx=w.x-x,dy=w.y-y;
 bool nearX=std::abs(dx)>3,nearY=std::abs(dy)>3;
 if(!(nearX||nearY))return;
 int h=dx>0?1:3,v=dy>0?2:0;
 int a=i+d[h],b=i+d[v];
 int rails=w.cells[i]&15;
 if(tile(w,i)==Bridge)rails=w.deck?5:10;
 auto closed=[&](int n,int j){
  return (rails&(1<<n))||border(i,n)||(tile(w,j)==Gate&&!open(w,j));
 };
 bool xHit=nearX&&closed(h,a),yHit=nearY&&closed(v,b);
 float rebound=w.world==1?.53f:w.world==3?.27f:.39f;
 if(xHit){w.x=x+(h==1?3:-3);hit(w,w.vx,result,rebound);}
 if(yHit){w.y=y+(v==2?3:-3);hit(w,w.vy,result,rebound);}
 if(nearX&&nearY&&!xHit&&!yHit){
  if((w.cells[a]&(1<<v))||(w.cells[b]&(1<<h)))
   separate(w,x+(h==1?6:-6),y+(v==2?6:-6),3.f,.21f,result,false);
 }
}
void gravity(World& w,float ax,float ay){

 int i=w.last;
 Tile t=tile(w,i);
 float m2=sq(ax)+sq(ay);
 float force=w.world==6?294.f:410.f;
 if(m2>1.f)force/=std::sqrt(m2);
 ax*=force;ay*=force;
 if(t==Belt&&!w.vz){
  int n=direction(w,i);
  ax+=n==1?100:n==3?-100:0;ay+=n==2?100:n==0?-100:0;
 }
 if(t==Ramp&&!(w.detail[i]&8))ax+=direction(w,i)==1?-55:55;
 float mx=0,my=0;
 for(int j=0;j<w.poles;j++){
  int p=w.magnet[j];
  float u=cx(p)-w.x,v=cy(p)-w.y;
  float q=sq(u)+sq(v);
  if(q<576){

   float k=13.f*(1.f-q/576.f)*(((w.ticks/160)&1)?-1.f:1.f);
   mx+=u*k;my+=v*k;
  }
 }

 if(w.poles){
  const float field2=mx*mx+my*my;
  const float strength=field2>104.f*104.f?104.f/std::sqrt(field2):1.f;
  ax+=mx*strength;ay+=my*strength;
 }
 bool flight=w.vz!=0;
 float drag=flight?0.f:t==Ice?.37f:t==Snow?4.4f:w.world==6?1.2f:1.73f;
 float coast=flight?0.f:t==Ice?1.f:t==Snow?19.f:w.world==6?4.f:8.f;

 float vx=w.vx+(ax*(flight?.12f:1.f)-w.vx*drag)*dt;
 float vy=w.vy+(ay*(flight?.12f:1.f)-w.vy*drag)*dt;
 float speed=std::sqrt(sq(vx)+sq(vy));
 if(speed<=coast*dt){w.vx=w.vy=0;return;}
 float scale=std::min(118.f,speed-coast*dt)/speed;
 w.vx=vx*scale;w.vy=vy*scale;
 w.x+=w.vx*dt;w.y+=w.vy*dt;
}
void lift(World& w,Tile t,int i,uint16_t& result){
 if(w.vz!=0){
  w.vz-=8.f;w.z+=w.vz*dt;
  if(w.z<=0){w.z=w.vz=0;result|=Land;}
 }else if(t==Bridge)w.z=w.deck?3.f:0.f;
 else if(t==Ramp){
  if(w.detail[i]&8){w.z=w.deck?0.f:3.f;return;}
  float h=1.5f+(w.x-cx(i))*(direction(w,i)==1?.25f:-.25f);
  w.z=std::min(3.f,std::max(0.f,h));
 }else {w.z=0;w.deck=false;}
}
}
uint16_t step(World& w,float ax,float ay){
 if(w.finished||!w.length)return 0;
 ++w.ticks;w.impact=0;
 if(w.fall){
  if(--w.fall)return 0;
  w.x=cx(w.checkpoint);w.y=cy(w.checkpoint);w.z=w.vz=w.vx=w.vy=0;
  w.last=w.checkpoint;w.deck=false;w.crackAge=0;
  while(w.broken)stamp(w,w.fallen[--w.broken],Crack);
  return Respawn;
 }
 if(w.lift){

  float q=std::min(1.f,(36-w.lift)*.1f);
  w.x+=(cx(w.last)-w.x)*q;w.y+=(cy(w.last)-w.y)*q;
  w.vx=w.vy=0;
  float h=clamp((26-int(--w.lift))/26.f,1);
  h=std::max(0.f,h);h=h*h*(3-2*h);
  w.z=w.deck?3*(1-h):3*h;
  return w.lift?0:Land;
 }
 uint16_t result=0;
 int prev=w.last;
 gravity(w,ax,ay);
 walls(w,prev,result);
 int i=index(w.x,w.y);
 Tile t=tile(w,i);
 if(t==Bumper){
  separate(w,cx(i),cy(i),5.45f,.92f,result,true);

  walls(w,i,result);
  i=index(w.x,w.y);t=tile(w,i);
 }
 if(prev!=i){
  if(tile(w,prev)==Crack&&w.broken<2){
   w.fallen[w.broken++]=prev;stamp(w,prev,Hole);
  }
  w.crackAge=0;
  if(t==Bridge)w.deck=(prev==i+1||prev==i-1);
  if(t==Ramp&&(w.detail[i]&8)){
   w.deck=tile(w,prev)==Bridge;
   w.lift=36;w.last=i;w.vx=w.vy=0;
   return result|Ascend;
  }
  if(t==Ramp&&tile(w,prev)!=Bridge)result|=Ascend;
  w.last=i;
 }
 lift(w,t,i,result);
 float r=sq(w.x-cx(i))+sq(w.y-cy(i));
 if(t==Belt&&(w.detail[i]&8)&&!w.vz&&r<7.f){
  int n=direction(w,i);
  w.vx=n==1?99:n==3?-99:0;w.vy=n==0?-99:n==2?99:0;
  w.vz=106;result|=Launch;
 }
 if(w.vz!=0)return result;
 bool crack=t==Crack&&++w.crackAge>=50;
 if((t==Hole&&r<=16)||crack){
  w.fall=48;++w.crashes;w.x=cx(i);w.y=cy(i);
  return result|Crash;
 }
 if(r<=25){
  if(t==Crystal){++w.diamonds;stamp(w,i,Floor);result|=Pickup;}
  if(t==Pad&&w.locked){w.locked=false;result|=Switch;}
  if(t==Flag&&w.checkpoint!=i){w.checkpoint=i;result|=Checkpoint;}
  if(t==Exit&&!w.locked&&r<=14.f){
   w.finished=true;w.x=cx(i);w.y=cy(i);w.vx=w.vy=0;
   result|=Finish;
  }
 }
 return result;
}
namespace {

bool pilot(World& w){
 int goal=1;
 int budget=160+w.length*65;
 while(!w.finished&&budget-->0){
  int p=w.path[goal],prev=w.path[goal-1];
  if(w.last==p&&goal+1<w.length){
   float x=cx(p)-w.x,y=cy(p)-w.y;
   bool turn=prev+w.path[goal+1]!=2*p;
   if((!turn&&sq(x)+sq(y)<5.f)||(turn&&sq(x)+sq(y)<1.f&&sq(w.vx)+sq(w.vy)<300.f)){
    prev=p;p=w.path[++goal];
   }
  }
  bool wait=tile(w,p)==Gate&&timed(w,p)&&w.last!=p&&phase(w,p)>=74;
  int target=wait?prev:p;
  float tx=cx(target)-w.x,ty=cy(target)-w.y;

  bool turn=wait||goal+1==w.length||prev+w.path[goal+1]!=2*p;
  float k=turn?9.f:26.f;
  float ux=clamp(tx*k,46.f),uy=clamp(ty*k,46.f);
  uint16_t e=step(w,clamp((ux-w.vx)*.063f,.84f),clamp((uy-w.vy)*.063f,.84f));
  if(e&Crash)return false;
 }
 return w.finished&&w.diamonds==w.total;
}
}
bool generate(World& w,Mode mode,unsigned level,uint32_t seed,unsigned stage){
 for(int k=0;k<=4;k++)if(design(w,mode,level,seed,stage,k)){
  World sim=w;
  if(pilot(sim)){
   w.par=sim.ticks*9/5+250;return true;
  }
 }

 return false;
}
}
