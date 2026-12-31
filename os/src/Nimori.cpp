#include "Nimori.h"
#include "NimShared.h"
#include "Native.h"
#include "Arcade.h"
#include "PShell.h"
#include <atomic>
#include <ctime>
#include <cstring>
#include <algorithm>
#include "UserFiles.h"
namespace nimori {
#include "NimSave.inc"
#include "NimViews.inc"
#include "NimHome.inc"
#include "NimPlay.inc"
#include "NimAdventure.inc"
int State::level(int k)const{
 return 1+std::min(10,std::max(__builtin_popcountll(d.cleared)/6,__builtin_popcountll(d.wins[k])/4));
}
namespace {
struct Session {
 State s;
 uint32_t last,frame,clockAt,persistAt,saveAt,noticeUntil;
 char msg[52];
 bool asked,failed,dirty,reset,visited;
};
static_assert(sizeof(Session)<=1200,"Nimori live-state budget");
native04::Block<Session> block(native04::Nimori);
Session* active=nullptr;
bool stopped=false,parked=false,reopening=false,plug=false,full=true;
int zoneMinutes=0,level10=0,request=-1;
Song track=Quiet;
uint32_t localTime(){
 time_t now=time(nullptr);
 if(now<1577836800)return 0;
 return uint32_t(int64_t(now)+zoneMinutes*60);
}
bool valid(const disk::Blob& b){
 auto& d=b.data;
 if(b.magic!=0x314d494e||b.size!=sizeof(Save)||d.count>5||d.focus>=std::max(1,int(d.count))||
  d.home.layout>1||d.lastCourse>=4||d.home.recovery>2||(d.toys&~0x07f80fffu)||
  d.cleared>>40||d.parity>>40)return false;
 for(int i=0;i<d.count;++i){
  if(d.ids[i]>=18||d.home.wear[i]>2)return false;
  for(int j=0;j<i;j++)if(d.ids[j]==d.ids[i])return false;
 }
 return true;
}
void calendar(State& s,uint32_t current,bool entry){
 auto& d=s.d;
 uint32_t wall=current?current:(d.stamp?d.stamp:1704103200);
 time_t x=wall;struct tm tm{};
 gmtime_r(&x,&tm);
 s.hour=tm.tm_hour;s.minute=tm.tm_min;
 s.phase=s.hour<5?5:s.hour<7?0:s.hour<12?1:s.hour<17?2:s.hour<20?3:4;
 s.season=((tm.tm_mon+10)/3+(d.south?2:0))%4;
 if(!current)return;
 if(current>d.stamp&&d.stamp){
  unsigned days=current/86400-d.stamp/86400;
  if(entry){
   s.away=(current-d.stamp)/86400;

   if(s.away>=7&&d.count)
    d.home.recovery=std::max<uint8_t>(d.home.recovery,s.away>=30?2:1);
  }
  if(days){
   int n=std::min(days,unsigned(d.home.supply));
   d.age=std::min(3650,int(d.age)+n);d.home.supply-=n;
   d.home.fed=d.home.settled=false;
  }
 }
 d.stamp=current;
}
void fresh(State& s){
 s.d=Save{};s.d.toys=1;s.d.age=1;s.d.seed=localTime()^(s.t*2654435761u);
 s.away=0;calendar(s,localTime(),false);
}
bool commit(Session& r,bool leaving=false){
 if(!r.dirty)return true;
 calendar(r.s,localTime(),false);
 if(!disk::submit(&r.s.d,leaving)){
  r.saveAt=r.s.t+1500;notice(r.s,"Retrying save");return false;
 }
 r.dirty=false;r.persistAt=r.s.t;return true;
}
void loading(Session& r){
 if(r.failed)return;
 if(!r.asked){
  if(disk::busy())return;
  if(disk::failure.load()){
   auto* prev=disk::reply.exchange(nullptr);
   if(prev&&!prev->load&&valid(prev->file)){
    r.s.d=prev->file.data;r.dirty=true;r.saveAt=r.s.t+500;
    notice(r.s,"Retrying save");r.asked=true;
   }
   if(r.asked)disk::reserve(prev);else disk::dispose(prev);
  }
  if(!r.asked){r.asked=disk::submit(nullptr);if(!r.asked&&r.s.ms>3000)r.failed=true;return;}
 }
 if(r.s.ms<(full?680u:120u))return;
 if(!r.dirty){
  auto* p=disk::reply.exchange(nullptr);if(!p)return;
  r.failed=p->error||!valid(p->file);
  if(!r.failed)r.s.d=p->file.data;
  if(r.failed){disk::dispose(p);return;}
  disk::reserve(p);
 }
 if(!r.s.d.count)fresh(r.s);
 else calendar(r.s,localTime(),true);
 change(r.s,Title);
}
void titleView(Scene& c,const State& s){
 using namespace visuals;
 meadow(c,s);
 art(c,logo[0],0,full?(wave[s.t/145%16]/3):0);
 auto& d=s.d;int n=d.count?d.count:2;

 for(int i=0;i<n;i++){
  int k=d.count?d.ids[i]:(i?9:0);
  int x=120+(2*i+1-n)*(n==1?0:n==2?44:n==3?36:n==4?28:22);
  int y=105-(n>3&&i%2?5:0);
  pet(c,k,x,y,Angle,full?(s.t%100000+i*725):670,i*2>=n,d.count?d.home.wear[i]:0,
      n>=5?3:n==4?12:30);
 }
 if(!d.count)pill(c,"A / Enter = Start",120,122,true);
 else{pill(c,"A = Continue",6,122,true,0);pill(c,"Del = Reset",234,122,false,2);}
}
void waitView(Scene& c,unsigned ms,bool error){
 using namespace visuals;
 c.bg=navy;
 int y=full?14+std::max(0,12-int(ms/22)):14;
 art(c,logo[0],0,y);
 if(error){
  c.text(120,85,"Could not read your save",Mini,cream,236,1);
  c.text(120,110,"A = Retry    Esc = Close",Mini,gold,235,1);
 }else{
  for(int i=0;i<5;i++){
   int bounce=full?std::max(0,int(wave[(ms/50+16-2*i)%16])):0;
   c.dot(92+i*14,88-bounce,2+bounce/3,bounce>1?gold:cream);
  }
 }
}
}
void change(State& s,Mode m,int entry){
 s.mode=m;s.ms=0;
 if(active)active->noticeUntil=0;
 if(m==Home){
  if(active)active->visited=true;
  calendar(s,localTime(),false);
  homeEnter(s,entry);
 }
 else if(m==Play)playEnter(s,entry);
 else if(m==Adventure)trailEnter(s,entry);
 else music(Quiet);
}
void save(State& s){
 if(!active||active->failed)return;
 if(!active->dirty)active->saveAt=s.t+380;
 active->dirty=true;
}
void notice(State& s,const char* text){
 if(!active)return;
 snprintf(active->msg,sizeof(active->msg),"%s",text);
 active->noticeUntil=s.t+1850;
}
static uint32_t cueSequence=0;
void fx(Fx f){

 if(!parked&&!stopped){++cueSequence;arcade::sound(30+int(f));}
}
void music(Song m){track=m;}
int song(){return !active||stopped||parked?0:int(track);}
int volume(){return level10;}
void volume(int step){level10=std::max(0,std::min(10,level10+step));request=level10*10;}
int takeVolume(){int v=request;request=-1;return v;}
void context(int zone,bool powered,unsigned gain,bool motion){
 zoneMinutes=zone;plug=powered;full=motion;if(request<0)level10=(gain+5)/10;
}
bool ready(){return block.ready();}
void park(){if(!active)block.park();}
bool waiting(){return parked||reopening;}
void open(uint32_t now){

 if(!block.ready()){reopening=true;return;}
 reopening=false;active=block.get();
 *active=Session{};stopped=parked=false;
 active->last=active->frame=now;active->s.powered=plug;music(Quiet);
 loading(*active);
}
void leave(){
 if(active){
  if(active->visited&&active->s.d.count&&active->s.t-active->persistAt>=10000)save(active->s);
  commit(*active,true);
 }
 disk::reserve(nullptr);
 disk::dismiss();reopening=false;
 active=nullptr;stopped=parked=false;music(Quiet);block.park();
}
void interrupt(bool on,uint32_t now){
 if(!on&&reopening){open(now);return;}
 if(on&&!parked&&active){
  if(!commit(*active))return;
  active=nullptr;block.park();parked=true;
 }else if(!on&&parked&&block.ready()){
  active=block.get();parked=false;active->last=now;
  if(active->s.mode==Loading)active->asked=false;
 }
}
void freeze(bool on,uint32_t now){
 stopped=on;if(active)active->last=now;
}
bool playing(){
 if(!active||stopped||parked)return false;
 auto&s=active->s;

 return (s.mode==Play&&!s.play.finished&&s.play.page!=play_detail::PickRace&&s.play.page!=play_detail::PickDrill&&
     !(s.play.page==play_detail::Drill&&s.play.tab==2&&!s.play.pressed))
    ||(s.mode==Home&&plug&&(s.home.page==home_detail::Den||s.home.page==home_detail::Desk))
    ||(s.mode==Adventure&&(s.trail.move||(s.trail.screen==trail_detail::Finale&&s.trail.age<2800)));
}
void key(int raw,uint32_t now){
 if(!active||parked||stopped)return;
 Session& r=*active;State& s=r.s;
 int k=raw;
 switch(raw){
 case PShell::LEFT:k=Left;break;
 case PShell::RIGHT:k=Right;break;
 case PShell::UP:k=Up;break;
 case PShell::DOWN:k=Down;break;
 case 27:k=Back;break;
 case 8:case 127:case PShell::DELKEY:k=Del;break;
 case 'a':case 'A':case 13:case 10:k=Ok;break;
 default:if(k>='A'&&k<='Z')k+=32;else if(k>=256)return;
 }
 if(s.mode==Loading){
  if(r.failed&&k==Ok){r.asked=r.failed=false;s.ms=0;loading(r);}
  return;
 }

 auto before=cueSequence;
 Mode mode=s.mode;
 const auto& h=s.home;
 const auto previousNotice=r.noticeUntil;
 const int page=h.page,item=h.item,lesson=h.lesson,focus=s.d.focus;
 const bool reset=r.reset,finished=s.play.finished,help=s.trail.help;
 const int playPage=s.play.page,screen=s.trail.screen;
 if(s.mode==Title){
  if(k==Ok){change(s,Home,s.d.count?Room:Select);fx(LaunchCue);}
  else if(k==Del&&s.d.count){r.reset=false;change(s,Reset);}
 }else if(s.mode==Reset){
  if(k==Left||k==Right)r.reset=!r.reset;
  if(k==Ok&&r.reset){fresh(s);save(s);commit(r);}
  if(k==Ok||k==Back)change(s,Title);
 }else if(s.mode==Home)homeKey(s,k);
 else if(s.mode==Play)playKey(s,k);
 else if(s.mode==Adventure)trailKey(s,k);
 if(mode==Home&&(page!=h.page||item!=h.item)&&previousNotice==r.noticeUntil&&
    (page==home_detail::Den||page==home_detail::Pantry||page==home_detail::Shop))r.noticeUntil=0;
 if(before!=cueSequence)return;
 if(s.mode!=mode){fx(k==Back?GoBack:Confirm);return;}
 if(mode==Home){
  using namespace home_detail;
  if(page!=h.page){
   if(k==Back)fx(GoBack);
   else if(h.page==Supper)fx(Dish);
   else if(h.page==CallPet)fx(CallCue);
   else if(h.page==Rock)fx(Rustle);
   else if(h.page!=Stroke&&page!=Desk)fx(Confirm);
  }else if(item!=h.item||focus!=s.d.focus||lesson!=h.lesson)fx(k==Ok?Confirm:Tap);
 }else if((mode==Adventure&&(screen!=s.trail.screen||help!=s.trail.help))||
          (mode==Play&&(playPage!=s.play.page||finished!=s.play.finished))){
  fx(k==Back?GoBack:Confirm);
 }else if(mode==Reset&&r.reset!=reset)fx(Tap);
}
bool back(uint32_t now){
 if(waiting()||!active)return false;
 if(active->s.mode==Title||active->s.mode==Loading)return false;
 key(27,now);return true;
}
bool tick(uint32_t now){
 if(!active||parked||stopped)return false;
 Session& r=*active;State& s=r.s;
 unsigned period=s.mode==Loading?32:s.mode==Title?66:s.mode==Home&&s.home.page==home_detail::Desk?100:32;
 if(now-r.frame<period)return false;
 unsigned dt=std::min(100u,now-r.last);r.last=r.frame=now;
 s.t+=dt;s.ms+=dt;s.powered=plug;
 if(s.mode==Loading){loading(r);return true;}
 if(s.t-r.clockAt>=1000){
  r.clockAt=s.t;
  calendar(s,localTime(),false);
  if(r.visited&&s.d.count&&s.mode!=Title&&s.t-r.persistAt>=60000)save(s);
 }
 if(s.mode==Home)homeTick(s,dt);
 else if(s.mode==Play)playTick(s,dt);
 else if(s.mode==Adventure)trailTick(s,dt);
 if(r.dirty&&int32_t(s.t-r.saveAt)>=0)commit(r);
 if(disk::failure.load()&&!disk::busy()&&!r.dirty){
  notice(s,"Save pending   Check storage");
  r.dirty=true;r.saveAt=s.t+15000;
 }
 return true;
}
void draw(Scene& c,uint32_t){
 c.hasStatus=false;
 if(!active){waitView(c,0,false);return;}
 auto& r=*active;auto& s=r.s;
 if(s.mode==Loading)waitView(c,s.ms,r.failed);
 else if(s.mode==Title)titleView(c,s);
 else if(s.mode==Reset){
  c.bg=visuals::navy;
  c.text(120,29,"Reset Nimori?",Nav,visuals::gold,235,1);
  c.text(120,54,"Erase your pets, coins and",Mini,visuals::cream,235,1);
  c.text(120,70,"all adventure progress?",Mini,visuals::cream,235,1);
  pill(c,"Go back",68,104,!r.reset);pill(c,"Reset",172,104,r.reset);
 }else if(s.mode==Home)homeDraw(c,s);
 else if(s.mode==Play)playDraw(c,s);
 else if(s.mode==Adventure)trailDraw(c,s);
 if(r.noticeUntil&&int32_t(r.noticeUntil-s.t)>0){
  int y=20;
  if(s.mode==Home){
   auto p=s.home.page;
   y=p==home_detail::Pantry?15:p==home_detail::Den?40:p==home_detail::Shop||p==home_detail::Pick||p==home_detail::Stroke?118:82;
  }
  pill(c,r.msg,120,y,true);
 }
 if(full&&s.mode!=Loading&&s.ms<140)c.luminance=uint8_t(125+130*s.ms/140);
}
}
