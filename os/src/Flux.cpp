#include "Flux.h"
#include "Native.h"
#include "Arcade.h"
#include "ArcadeMenu.h"
#include "PShell.h"
#include <cstdio>

namespace flux {
namespace {
using namespace ui;
constexpr int W=11,H=17,Pitch=7,X0=82,Y0=11;
constexpr int Sub=15, Row=Pitch*Sub, SlideMs=48;
constexpr uint32_t Rush=120000, LockMs=440, FlashMs=170;
constexpr Color ice=rgb(0x70f3e7),blue=rgb(0x8dafff),pink=rgb(0xff94c2),
 ink=rgb(0x061122),snow=rgb(0xf6fbff),silver=rgb(0xadc1dc),gold=rgb(0xffd477);

struct Link { uint16_t mask; uint8_t side,hue; };
constexpr Link shapes[]={
 {0x0030,2,1}, {0x0070,3,5}, {0x0031,2,4}, {0x0033,2,7},
 {0x00f0,4,3}, {0x0036,3,2}, {0x0071,3,6}, {0x0074,3,1},
 {0x0272,3,4}, {0x0075,3,2}, {0x0037,3,5}, {0x0132,3,7}
};
constexpr int Bag=sizeof(shapes)/sizeof(*shapes);
struct Piece { int id,turn,x,y; };
template<class F> void cells(Piece p,F f){
 const Link s=shapes[p.id];
 for(int i=0;i<16;++i)if(s.mask&(1u<<i)){
  int x=i&3,y=i>>2;
  for(int j=0;j<p.turn;++j){int t=s.side-1-y;y=x;x=t;}
  f(x+p.x,y+p.y);
 }
}
Piece centered(int id){
 int lo=4,hi=0,top=4;
 cells({id,0,0,0},[&](int x,int y){lo=std::min(lo,x); hi=std::max(hi,x);top=std::min(top,y);});
 return {id,0,(W-(hi-lo+1))/2-lo,-top};
}
enum Phase {Title,Play,Pause,Confirm,Over};
struct Round {
 Phase phase=Title;
 bool rush=false, nextRush=false, timedOut=false, usedHold=false;
 int hold=-1, next=0, bagIndex=Bag, resets=0;
 uint8_t well[H][W]{},bag[Bag]{};
 Piece falling{},drop{};

 int8_t dx=0,dySub=0, distance=0;
 uint8_t slide=0, trail=0;
 uint32_t score=0, lines=0, streak=0, cleared=0, marked=0;
 uint32_t last=0,elapsed=0,gravity=0,locked=0,fx=0,lastFrame=0;
};
#ifdef POCKET_NATIVE_PAGING
struct Session {Round round;uint32_t random=0x4e88a0bd;};
native04::Block<Session> TetroidBlock{native04::Tetroid};
#define a ((*TetroidBlock.get()).round)
#define rng (TetroidBlock.get()->random)
#else
Round a;
uint32_t rng=0x4e88a0bd;
#endif
int pull(){
 if(a.bagIndex==Bag){
  for(int i=0;i<Bag;i++){
   rng^=rng<<13;rng^=rng>>17;rng^=rng<<5;
   int j=rng%(i+1);
   a.bag[i]=a.bag[j];a.bag[j]=uint8_t(i);
  }
  a.bagIndex=0;
 }
 return a.bag[a.bagIndex++];
}
int game(){return a.rush?2:1;}
void submit(){if(a.score>arcade::best(game()))arcade::submit(game(),a.score);}
int level(){return int(std::min<uint32_t>(15,a.lines/8+1));}
uint32_t speed(){
 constexpr uint16_t ms[]={880,766,665,579,505,439,380,327,277,230,188,152,122,97,76};
 return ms[level()-1];
}
void add(uint32_t v){a.score=std::min<uint32_t>(9999999,a.score+v);}
void finish(bool timeout){
 a.phase=Over;a.nextRush=a.rush;a.timedOut=timeout;submit();arcade::sound(timeout?1:2);
}
bool fits(Piece p){
 bool ok=true;
 cells(p,[&](int x,int y){if(x<0||x>=W||y<0||y>=H||a.well[y][x])ok=false;});
 return ok;
}
Piece below(Piece p){++p.y;return p;}
Piece landing(Piece p){while(fits(below(p)))++p.y;return p;}
void spawn(int id){
 a.falling=centered(id);a.slide=0;
 a.gravity=a.locked=0;a.resets=0;
 if(!fits(a.falling))finish(false);
}
void advance(){
 int id=a.next;a.next=pull();a.usedHold=false;
 spawn(id);
}
void start(uint32_t now){
 const bool rush=a.rush;a=Round{};a.rush=rush;
 a.phase=Play;a.last=a.lastFrame=now;
 rng^=now;if(!rng)rng=0x812e0291;
 a.next=pull();advance();
}
void hold(){
 if(a.usedHold)return;
 int id=a.hold;a.hold=a.falling.id;
 if(id<0){id=a.next;a.next=pull();}
 a.usedHold=true;spawn(id);
 if(a.phase==Play)arcade::sound(0);
}
bool adjust(Piece to){
 if(!fits(to))return false;

 if(!fits(below(a.falling))&&a.resets<10){a.locked=0;++a.resets;}
 const int dx=a.falling.x-to.x;
 a.slide=(a.falling.turn==to.turn&&dx)?SlideMs:0;
 a.dx=int8_t(dx);a.dySub=0;
 a.falling=to;
 return true;
}
void rotate(int dir){
 Piece to=a.falling;to.turn=(to.turn+4+dir)%4;
 if(shapes[to.id].mask==0x0033||shapes[to.id].mask==0x0272)return;
 constexpr int8_t kicks[][2]={{0,0},{-1,0},{1,0},{0,-1},{0,1},{-2,0},{2,0},{0,-2},{0,2},{-1,-1},{1,-1}};
 for(auto &k:kicks){
  Piece p=to;p.x+=k[0]*dir;p.y+=k[1];
  if(adjust(p))return;
 }
}
void mark(){
 a.marked=0;a.cleared=0;
 for(int r=0;r<H;r++){
  bool full=true;for(auto v:a.well[r])if(!v){full=false;break;}
  if(full){a.marked|=1u<<r;++a.cleared;}
 }
}
void settle(){
 cells(a.falling,[&](int x,int y){a.well[y][x]=shapes[a.falling.id].hue;});
 arcade::sound(0);mark();
 if(!a.cleared){
  a.streak=0;advance();return;
 }
 ++a.streak;
 uint32_t base=60*a.cleared*(a.cleared+1)+45*std::min<uint32_t>(10,a.streak-1);
 add(base*level());
 a.lines=std::min<uint32_t>(99999,a.lines+a.cleared);
 a.fx=FlashMs;arcade::sound(1);
}
void resolve(){
 a.fx=0;
 int out=H-1;
 for(int r=H-1;r>=0;--r)if(!(a.marked&(1u<<r))){
  if(out!=r)std::memcpy(a.well[out],a.well[r],W);
  --out;
 }
 while(out>=0)std::memset(a.well[out--],0,W);
 a.marked=0;advance();
}
void pauseGame(){a.phase=Pause;submit();}

int fallOffset(bool room){
 int pos=0;
 if(room){
  const int period=int(speed());
  pos=(std::min(int(a.gravity),period)*Row+period/2)/period;
 }
 if(a.slide && a.dySub){
  constexpr int span=SlideMs*SlideMs;
  pos+=(a.dySub*a.slide*a.slide-span/2)/span;
 }
 return pos;
}
void descend(){

 a.dySub=int8_t(std::max(0,fallOffset(true))-Row);
 ++a.falling.y;a.dx=0;a.slide=SlideMs;
}
void sync(uint32_t now){
 if(a.phase!=Play)return;
 const uint32_t elapsed=now-a.last;a.last=now;
 if(a.rush){
  if(elapsed>=Rush-a.elapsed){a.elapsed=Rush;finish(true);return;}
  a.elapsed+=elapsed;
 }

 uint32_t dt=std::min(uint32_t(130),elapsed);
 a.slide=dt>=a.slide?0:a.slide-dt;
 a.trail=dt>=a.trail?0:a.trail-dt;
 if(a.fx){
  if(dt>=a.fx)resolve();else a.fx-=dt;
  return;
 }
 if(!fits(below(a.falling))){
  a.locked+=dt;
  if(a.locked>=LockMs)settle();
  return;
 }
 a.gravity+=dt;
 while(a.gravity>=speed()&&fits(below(a.falling))){
  a.gravity-=speed();++a.falling.y;
 }
}
void preview(Scene&c,int x,int y,int id,bool dim){
 if(id<0){c.box(x-9,y,18,2,rgb(0x41556e),1);return;}
 const Piece p=centered(id);
 int w=0,h=0;
 uint8_t buf[12]{};
 cells(p,[&](int u,int v){w=std::max(w,u+1);h=std::max(h,v+1);});
 int off=W;cells(p,[&](int u,int){off=std::min(off,u);});w-=off;
 cells(p,[&](int u,int v){buf[v*w+u-off]=shapes[id].hue|(dim?128:0);});
 c.grid(x-4*w,y-4*h,buf,w,h,8);
}
void label(Scene&c,int x,int y,const char*str,Face f,Color col,int room){
 c.text(x,y,str,f,col,room,1);
}
void modeSwitch(Scene&c,int x,int y,bool rush){
 label(c,x,y,rush?"2m Rush":"Endless",Nav,snow,78);
 for(int s:{-1,1}){
  int k=x+s*44;
  c.line(k,y,k-s*3,y-3,ice);c.line(k,y,k-s*3,y+3,ice);
 }
}
void instructions(Scene& c){

 constexpr uint8_t bar[]={7,7,7,7},cross[]={0,1,0,1,1,1,0,1,0},step[]={0,2,2,2,2,0};
 c.grid(19,13,bar,4,1,6);
 c.grid(49,7,cross,3,3,6);
 c.grid(73,10,step,3,2,6);
 label(c,55,41,"Tetroid",Hero,snow,102);
 char b[24];
 std::snprintf(b,sizeof b,"Best %u",unsigned(arcade::best(game())));
 label(c,55,63,b,Mini,silver,104);
 modeSwitch(c,55,87,a.rush);
 arcade_menu::action(c,6,103,98,"A = Start",ice);
 c.surface(111,5,124,125,11,rgb(0x192f4c),rgb(0x0a182e),rgb(0x314968));
 const char*verb[]={"Move","Rotate","Soft drop","Drop","Hold","Pause"};
 for(int i=0;i<6;i++){
  c.text(169,18+20*i,"=",Mini,silver,10,1);
  c.text(227,18+20*i,verb[i],Mini,ice,53,2);
 }
 auto arrow=[&](int x,int y,int dx,int dy){
  c.box(x-10,y-7,21,15,rgb(0x273f59),4);
  c.line(x-4*dx,y-4*dy,x+4*dx,y+4*dy,snow);
  for(int side:{1,-1})c.line(x+4*dx,y+4*dy,x+dx+3*dy*side,y+dy+3*dx*side,snow);
 };
 arrow(128,18,-1,0);arrow(151,18,1,0);
 arrow(128,38,0,-1);arcade_menu::keycap(c,141,38,21,"Z");
 arrow(128,58,0,1);
 arcade_menu::keycap(c,118,78,44,"Space");
 arcade_menu::keycap(c,118,98,21,"C");
 arcade_menu::keycap(c,118,118,44,"A/Enter");
}
void title(Scene&c){
 arcade_menu::backdrop(c);
 if(a.phase==Title){instructions(c);return;}

 uint8_t data[H*W];
 std::memcpy(data,a.well,sizeof data);
 if(!a.fx&&fits(a.falling))
  cells(a.falling,[&](int x,int y){data[y*W+x]=shapes[a.falling.id].hue;});
 c.surface(5,6,85,123,10,rgb(0x183250),rgb(0x08152a),rgb(0x314968));
 c.grid(21,13,data,W,H,5);
 c.box(13,103,69,1,rgb(0x263a55));
 char b[28];
 std::snprintf(b,sizeof b,"%u %s",unsigned(a.lines),a.lines==1?"row":"rows");
 label(c,47,115,b,Mini,silver,78);
 const bool choose=a.phase!=Pause;
 if(a.phase==Confirm){
  label(c,164,19,"Restart?",Hero,snow,136);
  label(c,164,43,"Replace this run",Nav,silver,137);
  label(c,164,58,"Esc = Cancel",Mini,silver,137);
 }else{
  const char* heading=choose?(a.timedOut?"Time up":"Stack full"):"Paused";
  arcade_menu::results(c,heading,a.score,arcade::best(game()),ice);
 }
 if(choose)modeSwitch(c,164,86,a.nextRush);
 else label(c,164,86,"R = Restart    Esc = Exit",Mini,silver,139);
 arcade_menu::action(c,98,102,132,a.phase==Pause?"A = Resume":a.phase==Confirm?"Enter = Restart":"Enter = Retry",ice);
}
void hud(Scene&c){
 char b[28];
 c.surface(4,5,70,47,11,rgb(0x1c3455),rgb(0x101b34),rgb(0x36516e));
 label(c,39,18,"SCORE",Mini,ice,68);
 std::snprintf(b,sizeof b,"%u",unsigned(a.score));
 label(c,39,36,b,width(b,Bold)>65?Nav:Bold,snow,67);
 if(a.rush){
  const unsigned sec=(Rush-a.elapsed+999)/1000;
  std::snprintf(b,sizeof b,"%u:%02u",sec/60,sec%60);
 }else std::snprintf(b,sizeof b,"Level %d",level());
 label(c,39,65,b,Nav,a.rush&&a.elapsed>=110000?pink:snow,72);
 std::snprintf(b,sizeof b,"%u %s",unsigned(a.lines),a.lines==1?"row":"rows");
 label(c,39,81,b,Mini,silver,74);
 c.box(8,91,62,3,rgb(0x22374e),1);
 c.box(8,91,level()==15?62:62*(a.lines%8)/8,3,blue,1);
 label(c,39,108,"BEST",Mini,silver,72);
 std::snprintf(b,sizeof b,"%u",unsigned(std::max(a.score,arcade::best(game()))));
 label(c,39,123,b,Nav,snow,72);
 for(int i=0;i<2;i++){
  int y=5+i*48;
  c.surface(166,y,70,44,10,rgb(0x152841),rgb(0x0f192f),rgb(0x2e4865));
  label(c,201,y+10,i?"C = Hold":"Next",Mini,i?(a.usedHold?silver:blue):ice,65);
  preview(c,201,y+28,i?a.hold:a.next,i&&a.usedHold);
 }
 if(a.streak>1){
  std::snprintf(b,sizeof b,"Chain %u",unsigned(std::min<uint32_t>(99,a.streak)));
  label(c,201,108,b,Mini,gold,75);
 }else label(c,201,108,"Space = Drop",Mini,silver,75);
 label(c,201,123,"P = Pause",Mini,silver,75);
}
void board(Scene&c){
 uint8_t data[H*W];
 std::memcpy(data,a.well,sizeof data);
 int dy=0,dx=0;
 if(!a.fx){
  const Piece target=landing(a.falling);
  const bool room=target.y!=a.falling.y;
  cells(target,[&](int x,int y){data[y*W+x]=128|shapes[a.falling.id].hue;});
  dy=fallOffset(room);
  if(a.slide&&a.dx){

   Piece from=a.falling;from.x+=a.dx;
   if(fits(from)&&(!dy||fits(below(from)))){
    constexpr int span=SlideMs*SlideMs;
    dx=a.dx*((Pitch*a.slide*a.slide+span/2)/span);
   }
  }
 }
 Color edge=a.fx?gold:blue;

 c.surface(X0-4,Y0-5,W*Pitch+8,H*Pitch+5,4,rgb(0x1c3356),rgb(0x0c1c31),mix(ink,edge,9));
 c.grid(X0,Y0,data,W,H,Pitch);
 if(a.trail){
  int top[W];std::fill_n(top,W,H);
  cells(a.drop,[&](int x,int y){top[x]=std::min(top[x],y);});
  int length=Pitch*a.distance*a.trail/115;
  for(int x=0;x<W;x++)if(top[x]<H){
   int y=Y0+top[x]*Pitch;
   c.box(X0+x*Pitch+3,y-length,1,length,mix(ink,ice,2+a.trail/13));
  }
 }
 if(!a.fx){

  const int py=(dy+Row)/Sub-Pitch, fraction=dy-py*Sub;
  const uint8_t hue=a.locked>340&&!a.slide?8:shapes[a.falling.id].hue;
  cells(a.falling,[&](int x,int y){
   const int at=c.n;
   c.grid(X0+x*Pitch+dx,Y0+y*Pitch+py,&hue,1,1,Pitch);
   if(at<c.n)c.ops[at].bx=fraction;
  });
 }
 if(a.fx){
  int w=5+(W*Pitch-5)*int(FlashMs-a.fx)/int(FlashMs);
  for(int r=0;r<H;++r)if(a.marked&(1u<<r))c.box(X0+(W*Pitch-w)/2,Y0+r*Pitch,w,Pitch-1,a.fx>80?snow:gold,2);
 }
}
}
void open(uint32_t now){a.last=now;}
void leave(){if(a.phase==Play)pauseGame();if(a.phase==Confirm)a.phase=Pause;}
bool back(uint32_t now){
 sync(now);
 if(a.phase==Play){pauseGame();return true;}
 if(a.phase==Confirm){a.phase=Pause;return true;}
 return false;
}
void freeze(bool,uint32_t now){a.last=a.lastFrame=now;}
bool playing(){return a.phase==Play;}
bool tick(uint32_t now){
 if(a.phase!=Play)return false;
 sync(now);
 if(a.phase==Play&&now-a.lastFrame<16)return false;
 a.lastFrame=now;
 return true;
}
void key(int k,uint32_t now){
 if(k>='A'&&k<='Z')k+=32;
 if(k==10)k=13;
 const Phase before=a.phase;sync(now);if(before!=a.phase)return;
 if(a.phase==Title||a.phase==Over){

  bool& selected=a.phase==Over?a.nextRush:a.rush;
  if(k==PShell::LEFT||k==PShell::RIGHT)selected=!selected;
  if(k==13){a.rush=selected;start(now);arcade::sound(0);}
  return;
 }
 if(a.phase==Confirm){
  if(k==PShell::LEFT||k==PShell::RIGHT)a.nextRush=!a.nextRush;
  if(k==13){a.rush=a.nextRush;start(now);}
  return;
 }
 if(a.phase==Pause){
  if(k=='r'){a.nextRush=a.rush;a.phase=Confirm;}
  if(k==13||k=='p'){a.phase=Play;a.last=now;}
  return;
 }
 if(k==13||k=='p'){pauseGame();return;}
 if(a.fx)return;
 if(k==PShell::LEFT||k==PShell::RIGHT){
  Piece p=a.falling;p.x+=k==PShell::LEFT?-1:1;
  adjust(p);
 }else if(k==PShell::UP||k=='x'||k=='z')rotate(k=='z'?-1:1);
 else if(k==PShell::DOWN){
  if(fits(below(a.falling))){descend();add(1);a.gravity=0;}
 }else if(k==' '){
  Piece p=landing(a.falling);
  a.distance=p.y-a.falling.y;a.drop=p;a.trail=a.distance>2?115:0;
  add(2*a.distance);a.falling=p;
  settle();
 }else if(k=='c')hold();
}
void draw(ui::Scene&c,uint32_t){
 c.bg=ink;
 if(a.phase==Play){board(c);hud(c);}else title(c);
}
}

#ifdef POCKET_NATIVE_PAGING
namespace flux {
bool readyTetroid(){return TetroidBlock.ready();}
void parkTetroid(){TetroidBlock.park();}
}
#endif
