#include "NimTrials.inc"
namespace trail_detail {
enum Screen:uint8_t {EntrySeal,World,Region,Lock,Fight,Vault,Loot,Finale};
constexpr uint64_t bit(int i){return uint64_t(1)<<i;}
static constexpr char const* sites[]={"Ember Works","Lantern Grove","Sunken Court","Wind Pass","Mirror Lake","Copper Mine","Last Temple","Cloud Spire"};
static constexpr char const* enemies[]={"Cindercrab","Bellwing","Bastion","Galehawk","Snowdrop","Oreclaw","Atlas","Thundercoil",
 "Kilnfang","Briarhart","Marivane","Skyrend","Glacielle","Axlemaw","Heliarch","Starveil"};
static constexpr uint8_t patrol[8][4]={
 {0,1,5,2},{1,3,0,4},{2,4,1,7},{3,0,2,6},
 {4,7,3,2},{5,6,4,0},{6,5,2,7},{7,3,5,6}};
static constexpr Color tint[]={rgb(0xff9567),rgb(0xb4ef89),water,honey,rgb(0xc0eaff),copper,honey,lilac};
static int foe(int n){return n%5==4?8+n/5:patrol[n/5][n%5];}
static int maxFoe(int n){
 static const int plus[]={0,2,3,5};
 return n%5==4?24+5*(n/5):12+3*(n/5)+plus[n%5];
}
static int prize(int n){
 static const int bossCoins[]={10,10,12,12,14,14,18,24};
 return n%5==4?bossCoins[n/5]:3+n/10+n%5;
}
static constexpr uint8_t targetTurns[40]={
 4,4,5,5,7, 5,5,6,6,9, 5,6,6,6,12, 6,8,7,8,10,
 7,8,8,10,16, 11,9,10,11,16, 9,12,10,12,18, 9,10,16,11,21};
static bool crown(const Save& d,int n){
 return d.best[n]&&d.best[n]<=targetTurns[n];
}
static bool accessible(uint64_t win,int route){
 if(route<2)return true;
 if(route<6)return win&bit(5*(route-2)+4);
 if(route==6)return win&(bit(24)|bit(29));
 return (win&(bit(35)-1))==bit(35)-1;
}
static bool canEnter(uint64_t win,int n){
 static constexpr unsigned need[]={0,1,1,6,8};
 unsigned bits=need[n%5];
 return accessible(win,n/5)&&((win>>(n-n%5))&bits)==bits;
}
static int firstStop(uint64_t won,int route){
 int base=route*5;
 for(int i=0;i<5;i++)if(!(won&bit(base+i))&&canEnter(won,base+i))return base+i;
 return base;
}
static int nextWorld(uint64_t won,int from){
 int order[]={from+2,6,7,0,1,2,3,4,5};
 for(int j:order)if(j<8&&!(won&bit(j*5+4))&&accessible(won,j))return j;
 return 7;
}
enum Skill:uint8_t {Direct,Armor,Expose,Heal,Windup,Hide,Crush};
struct Attack {const char* title;uint8_t damage,skill;};
struct Cycle {uint8_t n;Attack hit[9];};

static constexpr Cycle moves[]={
 {3,{{"Claw",2,Armor},{"Soft belly",0,Expose},{"Snap",1,Direct}}},
 {4,{{"Dive",2,Direct},{"Roost",0,Heal},{"Wing slap",1,Direct},{"Landed",0,Expose}}},
 {4,{{"Ram",2,Armor},{"Rolling",2,Armor},{"Tipped over",0,Expose},{"Shell slam",1,Direct}}},
 {4,{{"Climbing",0,Windup},{"Sky dive",3,Direct},{"Flying low",1,Expose},{"Gust",2,Direct}}},
 {4,{{"Frost bite",1,Direct},{"Refreezing",0,Heal},{"Slush",0,Expose},{"Snowball",2,Armor}}},
 {4,{{"Burrowing",0,Hide},{"Eruption",3,Armor},{"Loose earth",0,Expose},{"Drill",2,Armor}}},
 {3,{{"Stone fist",2,Armor},{"Open core",0,Expose},{"Sweep",1,Direct}}},
 {5,{{"Lightning",3,Armor},{"Gliding",0,Windup},{"Thunder",3,Direct},{"Coiling",0,Heal},{"Fangs",2,Direct}}},
 {4,{{"Snap",1,Direct},{"Claw",2,Armor},{"Shell rush",2,Armor},{"Soft belly",0,Expose}}},
 {4,{{"Wing slap",1,Direct},{"Dive",2,Direct},{"Roost",0,Heal},{"Landed",0,Expose}}},
 {5,{{"Rolling",1,Armor},{"Shell slam",2,Direct},{"Mending",0,Heal},{"Ram",3,Armor},{"Tipped over",0,Expose}}},
 {4,{{"Gust",2,Direct},{"Talon rake",1,Direct},{"Climbing",0,Windup},{"Sky dive",3,Direct}}},
 {5,{{"Snowball",2,Armor},{"Frost bite",1,Direct},{"Hard ice",2,Armor},{"Refreezing",0,Heal},{"Slush",0,Expose}}},
 {5,{{"Drill",2,Armor},{"Eruption",3,Armor},{"Burrowing",0,Hide},{"Stone throw",1,Direct},{"Loose earth",0,Expose}}},
 {4,{{"Sweep",1,Direct},{"Stone fist",3,Armor},{"Mending",0,Heal},{"Open core",0,Expose}}},
 {5,{{"Gliding",0,Windup},{"Thunder",3,Direct},{"Tail whip",2,Direct},{"Fangs",2,Direct},{"Lightning",3,Armor}}},
 {5,{{"Tusk rush",2,Armor},{"Sparks",1,Direct},{"Stoke",0,Windup},{"Fireball",3,Armor},{"Ash",0,Expose}}},
 {5,{{"Iron tusk",2,Armor},{"Cinder rain",3,Crush},{"Cooling",0,Expose},{"Stoke",0,Windup},{"Fireball",4,Armor}}},
 {5,{{"Root snare",1,Direct},{"Antler ram",2,Armor},{"Regrow",0,Heal},{"Leaping",0,Windup},{"Hooves",3,Direct}}},
 {5,{{"Root snare",2,Direct},{"Antler ram",3,Crush},{"Thorns",2,Direct},{"Regrow",0,Heal},{"Tangled",0,Expose}}},
 {6,{{"Riptide",3,Direct},{"Ink veil",0,Hide},{"Tentacles",2,Armor},{"Surface",0,Expose},{"Curling",0,Windup},{"Wave",4,Crush}}},
 {6,{{"Undertow",2,Armor},{"Ink veil",0,Hide},{"Whirlpool",4,Crush},{"Tentacles",2,Direct},{"Riptide",3,Armor},{"Surface",0,Expose}}},
 {5,{{"Wind up",0,Windup},{"Razor gust",3,Crush},{"Crosscut",2,Direct},{"Twin blades",3,Armor},{"Perched",0,Expose}}},
 {6,{{"Crosscut",2,Direct},{"Shear",2,Armor},{"Razor gust",4,Crush},{"Wind up",0,Windup},{"Downburst",4,Armor},{"Landed",0,Expose}}},
 {5,{{"Ice lance",3,Armor},{"Refract",0,Hide},{"Frost wing",3,Crush},{"Thawing",0,Expose},{"Refreeze",0,Heal}}},
 {6,{{"Frost wing",2,Direct},{"Ice lance",3,Crush},{"Dive",2,Direct},{"Refract",0,Hide},{"Hail",4,Crush},{"Refreeze",0,Heal}}},
 {5,{{"Flywheel",2,Armor},{"Winding",0,Windup},{"Drill ram",4,Crush},{"Vent",0,Expose},{"Spikes",3,Armor}}},
 {6,{{"Flywheel",2,Armor},{"Piston",3,Armor},{"Drill ram",4,Crush},{"Vent",0,Expose},{"Welding",0,Heal},{"Drill ram",4,Crush}}},
 {5,{{"Claw",3,Direct},{"Radiance",0,Heal},{"Solar flare",4,Crush},{"Fading",0,Expose},{"Sun disc",3,Armor}}},
 {8,{{"Claw",2,Direct},{"Solar flare",4,Crush},{"Claw",3,Direct},{"Gold mask",0,Hide},{"Sun disc",4,Crush},{"Radiance",0,Heal},{"Focus",0,Windup},{"Inferno",5,Crush}}},
 {7,{{"Thunder",3,Armor},{"Eclipse",0,Hide},{"Starfall",4,Crush},{"Gathering",0,Windup},{"Comet",5,Crush},{"Cloud gap",0,Expose},{"Lightning",2,Direct}}},
 {9,{{"Thunder",3,Armor},{"Starfall",4,Crush},{"Eclipse",0,Hide},{"Lightning",3,Direct},{"Shockwave",4,Crush},{"Gathering",0,Windup},{"Comet",5,Crush},{"Moonlight",0,Heal},{"Storm eye",0,Expose}}},
};
static Attack forecast(const TrailState& e,bool again,int ahead=0){
 int n=e.stage,f=foe(n),i=n/5,j=n%5,p=e.step+ahead;
 if(e.stun&&!ahead)return {"Stumbled",0,Expose};
 if(j==4){
  const Cycle& m=moves[16+2*i+e.second];
  return m.hit[(p+(again?m.n-1:0))%m.n];
 }

 int first=moves[f+8*again].n+(j>0),pair=moves[f].n+moves[f+8].n+2*(j>0);
 p%=pair;
 if(p>=first){p-=first;again=!again;}
 const Cycle& m=moves[f+8*again];
 static const char*const terrain[]={"Coal","Roots","Surf","Gust","Hail","Rivet","Flare","Bolt"};
 Attack a;
 if(p==m.n)a={terrain[i],uint8_t(1+i/3),uint8_t(i>=3&&j>=2?Crush:j==2?Armor:Direct)};
 else a=m.hit[p];
 if(i>=4&&a.damage)a.damage++;
 return a;
}
static bool rematch(const State& s){return (s.d.parity&bit(s.trail.stage))!=0;}
static int maxLife(int level,int drill){return 5+(level-1)/2+((drill&12)==12);}
static void resetFight(TrailState& e,int level,int drill){
 e.age=e.step=e.turn=e.move=e.choice=e.deal=e.heal=e.take=0;
 e.hp=maxLife(level,drill);e.foe=maxFoe(e.stage);
 e.charged=(drill&3)==3;e.bonus=(drill&48)==48;
 e.help=e.won=e.lost=e.second=e.stun=false;
}
static void enter(State& s,int page){
 TrailState& e=s.trail;
 bool wasFight=e.screen==Fight;
 e.screen=page;e.age=e.key=e.move=0;e.help=false;
 if(page==Lock)resetTrial(e);
 if(page==Fight){resetFight(e,s.level(s.pet()),s.d.training[s.pet()]);e.help=!wasFight&&!s.d.cleared;}
 if(wasFight!=(page==Fight))music(page==Fight?Battle:Trail);
}
static bool armored(const Attack& a){return a.skill==Armor||a.skill==Crush;}
static bool launch(TrailState& e,Attack a,int level){
 e.deal=e.take=e.heal=0;
 const int strength=(level>=4)+(level>=8);
 if(e.choice==0){
  if(!armored(a)&&a.skill!=Hide)e.deal=2+strength+(a.skill==Expose)+e.bonus;
  if(e.deal<e.foe)e.take=a.damage;
 }else if(e.choice==1){
  if(a.skill==Heal)e.heal=std::min(2+strength,maxFoe(e.stage)-e.foe);
  if(a.skill==Crush)e.take=1;
 }else{
  if(!e.charged||!a.damage)return false;
  e.deal=3+strength;
 }
 e.move=1;
 return true;
}
static void resolve(TrailState& e,Attack a){
 e.foe=uint8_t(std::max(0,e.foe-e.deal+e.heal));
 e.hp=uint8_t(std::max(0,e.hp-e.take));
 if(e.choice==1&&a.damage)e.charged=true;
 if(e.choice==2)e.charged=false;
 if(e.choice==0&&e.deal)e.bonus=false;
 e.move=0;e.stun=(a.skill==Windup&&e.choice==0);
 if(e.turn<255)e.turn++;
 e.step++;
 if(e.foe==0){e.won=true;e.age=0;}
 else if(!e.hp){e.lost=true;e.age=0;}
 else if(e.stage%5==4&&!e.second&&e.foe<=maxFoe(e.stage)/2){
  e.second=true;e.step=0;e.stun=false;
 }
}
static void attempt(State& s,int k){
 TrailState& e=s.trail;
 if(e.move)return;
 if(e.won){if(k==Ok&&e.age>=500){enter(s,Vault);fx(Chime);}return;}
 if(e.lost){if(k==Ok){enter(s,Fight);fx(Slide);}return;}
 if(k==Up||k==Down||k=='h'){e.help=!e.help;return;}
 if(e.help){if(k==Ok)e.help=false;return;}
 if(k==Left||k==Right){e.choice=(e.choice+(k==Right?1:2))%3;fx(Tap);}
 if(k==Ok){
  Attack a=forecast(e,rematch(s));
  if(launch(e,a,s.level(s.pet())))fx(e.choice==0?Jump:e.choice==1?Block:Parry);
  else {notice(s,e.charged?"Counter needs a hit":"Guard a hit first");fx(Refuse);}
 }
}
static void advanceFight(State& s,int dt){
 TrailState& e=s.trail;
 if(!e.move)return;
 int before=e.move;
 int now=before+dt;
 e.move=now;
 auto at=[&](int t){return before<t&&now>=t;};
 Attack a=forecast(e,rematch(s));
 if(at(225)&&a.damage&&e.stage%5==4)fx(Thunder);
 if(at(440))fx(e.deal?Hit:e.heal?Chime:e.take?Ouch:a.damage?Block:Slide);
 if(at(665)&&e.take&&e.deal)fx(Ouch);
 if(now>=950){
  bool second=e.second;resolve(e,a);
  if(e.won)fx(Win);
  else if(e.lost)fx(Fail);
  else if(second!=e.second)fx(Thunder);
 }
}
static void claim(State& s){
 auto& e=s.trail;auto& d=s.d;int n=e.stage;
 bool repeat=(d.cleared&bit(n))!=0;
 e.record=repeat&&(!d.best[n]||e.turn<d.best[n]);
 if(e.record)d.best[n]=e.turn;
 d.coins=std::min<uint32_t>(999999,d.coins+prize(n));
 d.cleared|=bit(n);d.wins[s.pet()]|=bit(n);d.parity^=bit(n);
 enter(s,n==39&&!repeat?Finale:Loot);
 save(s);fx(Chest);
}
static void press(State& s,int k){
 auto& e=s.trail;auto& d=s.d;
 int n=e.stage,i=n/5,j=n%5;
 int side=k==Right?1:k==Left?-1:0;
 if(k==Back){
  if(e.help){e.help=false;return;}
  if(e.screen==Finale&&e.age<2800)return;
  if(e.screen==Vault||(e.screen==Fight&&e.won)){notice(s,"A   Collect your chest");return;}
  if(e.screen==Loot||e.screen==Finale){change(s,Home,Room);return;}
  if(e.screen==World||e.screen==EntrySeal){change(s,Home,Outing);return;}
  enter(s,e.screen==Region?World:Region);fx(GoBack);return;
 }
 switch(e.screen){
 case EntrySeal:
  if(side){e.key=(e.key+5+side)%5;fx(Glass);}
  if(k==Ok){
   if(e.key==3){d.unsealed=true;enter(s,World);save(s);fx(Chime);}
   else notice(s,"Aim at the gold socket");
  }
  break;
 case World:
  if(side){e.stage=5*((i+8+side)%8);fx(Tap);}
  if(k==Ok||k==Up){
   if(!accessible(d.cleared,i)){
    static const char*const need[]={"","","Clear Ember Works","Clear Lantern Grove","Clear Sunken Court","Clear Wind Pass","Clear Lake or Mine","Finish seven trails"};
    notice(s,need[i]);return;
   }
   e.stage=firstStop(d.cleared,i);enter(s,Region);fx(Slide);
  }
  break;
 case Region:
  if(side){e.stage=5*i+(j+5+side)%5;fx(Tap);}
  if(k==Up&&(d.cleared&bit(n))){enter(s,Fight);fx(Slide);}
  if(k==Ok){
   if(!canEnter(d.cleared,n)){notice(s,j==3?"Clear stops 2 and 3":j==4?"Clear stop 4":"Clear stop 1");return;}
   enter(s,Lock);fx(Slide);
  }
  break;
 case Lock:
  if(e.solved){if(k==Ok){enter(s,Fight);fx(Slide);}}
  else inputTrial(e,k);
  break;
 case Fight:attempt(s,k);break;
 case Vault:if(k==Ok)claim(s);break;
 case Loot:
  if(k==Ok){
   int dest=j==4?nextWorld(d.cleared,i):i;
   e.stage=firstStop(d.cleared,dest);enter(s,j==4?World:Region);fx(Slide);
  }
  break;
 case Finale:if(k==Ok&&e.age>=2800)change(s,Home,Adopt);break;
 }
}
static void glitter(Scene& c,int x,int y,int r,Color hue){
 c.line(x-r,y,x+r,y,hue);c.line(x,y-r-1,x,y+r+1,hue);c.dot(x,y,1,ivory);
}
static void gate(Scene& c,const State& s){
 const auto& e=s.trail;
 c.box(0,0,240,19,night);label(c,8,10,"Prism Gate",honey,0);label(c,232,10,"Aim at gold",ivory,2);
 constexpr int height[]={102,84,66,48,30};
 int x=105,y=67,d=height[e.key];
 c.dot(193,48,13,night);c.dot(193,48,10,honey);c.dot(193,48,6,slate);
 c.box(x-1,29,3,38,water);
 c.dot(x,29,8,night);c.dot(x,29,5,water);c.dot(x,29,2,ivory);
 for(int k=-1;k<=1;k++)c.line(x,y+k,193,d+k,k?water:ivory);
 c.box(x-11,y+17,23,17,lilac,3);c.box(x-23,y+32,47,7,night,2);
 c.dot(x,y,17,night);c.dot(x,y,14,lilac);c.dot(x,y,12,slate);

 int spread=8+int(e.key),tilt=13-int(e.key)*2;
 for(int j=-1;j<=1;j++)c.line(x-spread,y-tilt+j,x+spread,y+tilt+j,j?water:ivory);
 int distance=(s.t/6)%(193-x);
 c.dot(x+distance,y+distance*(d-y)/(193-x),2,ivory);
 if(e.key==3)glitter(c,193,48,4+int((s.t/240)%2),honey);
 pet(c,s.pet(),51,109,Side,s.t,false,s.d.home.wear[s.d.focus]);
 strip(c,"Left / Right   Turn      A   Open");
}
static void marker(Scene& c,int x,int y,bool active,bool locked,bool done,bool star,int n){
 if(active)c.dot(x,y,13,night);
 c.dot(x,y,active?12:10,active?honey:night);
 c.dot(x,y,active?9:8,locked?slate:done?teal:ivory);
 if(locked){
  c.box(x-3,y-5,7,7,grey,3);c.box(x-2,y-4,5,5,slate,2);
  c.box(x-4,y-1,9,6,grey,2);c.line(x,y+1,x,y+3,night);
 }else if(star){
  c.box(x-4,y,9,4,copper,1);
  for(int i=-4;i<=4;i+=4)c.line(x+i,y+2,x+i,y-(i?2:4),night);
  c.line(x-4,y+3,x+4,y+3,night);
 }else if(done){
  for(int i=0;i<2;i++){
   c.line(x-4,y+i,x-1,y+3+i,night);
   c.line(x-1,y+3+i,x+5,y-3+i,night);
  }
 }else{
  char num[4];snprintf(num,sizeof num,"%d",n);label(c,x,y,num,night);
 }
}
static void map(Scene& c,const State& s){
 const auto& e=s.trail;
 uint64_t win=s.d.cleared;int i=e.stage/5;
 atlas(c);
 char t[48];
 snprintf(t,sizeof t,"<  %s  >",sites[i]);c.text(9,11,t,Bold,honey,170);
 snprintf(t,sizeof t,"%u / 40",unsigned(__builtin_popcountll(win)));label(c,232,11,t,teal,2);
 static constexpr int xy[][2]={{23,45},{23,80},{69,45},{69,80},{115,45},{115,80},{163,62},{213,62}};
 for(int j=0;j<8;j++)marker(c,xy[j][0],xy[j][1],i==j,!accessible(win,j),win&bit(5*j+4),false,j+1);
 int x=xy[i][0],y=xy[i][1]-16-int(s.t/270%2);
 c.box(x-4,y-2,9,2,honey);c.box(x-2,y,5,2,honey);
 const char* txt=accessible(win,i)?"A   Explore":"A   Unlock info";
 snprintf(t,sizeof t,"%s     %s",enemies[8+i],txt);
 label(c,120,118,t,ivory);
}
static void stops(Scene& c,const State& s){
 const auto& e=s.trail;
 int n=e.stage,i=n/5;uint64_t w=s.d.cleared;bool done=w&bit(n);
 char buf[48];c.box(0,0,240,20,night);
 label(c,6,10,sites[i],honey,0);
 snprintf(buf,sizeof buf,"%s   %d HP",enemies[foe(n)],maxFoe(n));
 label(c,234,10,buf,ivory,2);
 static constexpr int x[]={23,83,83,143,207},y[]={53,37,69,53,53};
 static constexpr int bridge[][2]={{0,1},{0,2},{1,3},{2,3},{3,4}};
 for(auto& link:bridge){
  int a=link[0],b=link[1];
  for(int z=-2;z<=2;z++)c.line(x[a],y[a]+z,x[b],y[b]+z,z==-2||z==2?night:honey);
 }
 for(int j=0;j<5;j++){
  int t=i*5+j;
  marker(c,x[j],y[j],n==t,!canEnter(w,t),w&bit(t),crown(s.d,t),j+1);
 }
 c.box(0,82,240,53,night);
 snprintf(buf,sizeof buf,"<   %02d    %s   >",n+1,puzzles[puzzleOrder[n]]);
 c.text(120,92,buf,Bold,tint[i],230,1);
 if(done&&s.d.best[n])snprintf(buf,sizeof buf,"Best   %d turns      Crown   %d",s.d.best[n],targetTurns[n]);
 else if(done)snprintf(buf,sizeof buf,"Crown in %d turns or less",targetTurns[n]);
 else snprintf(buf,sizeof buf,"Reward   %d coins",prize(n));
 label(c,120,108,buf,honey);
 label(c,120,124,done?"A   Trial       Up   Rematch":"Left / Right   Pick       A   Enter",ivory);
}
static void fightHelp(Scene& c,bool more){
 c.surface(3,21,234,91,8,slate,night,lilac);
 label(c,120,34,more?"! Heavy blow     * Armor":"Read the warning     * Armor",honey);
 label(c,120,53,"Guard a hit to ready one Counter.");
 label(c,120,68,"Counter stops a hit and pierces armor.");
 label(c,120,83,more?"Heavy hits cost 1 HP through Guard.":"Pounce on openings and healing.");
 label(c,120,98,"Pounce on a wind-up to cancel it.",teal);
 strip(c,"A   Continue      Up   Help");
}
static void health(Scene& c,int x,int y,int hp,int cap,Color color){
 c.box(x,y,109,4,slate,1);
 if(hp)c.box(x,y,(109*hp+cap-1)/cap,4,color,1);
}
static void fightingHeader(Scene& c,const State& s){
 const auto& e=s.trail;int n=e.stage,k=s.pet(),level=s.level(k);
 char str[38];
 c.box(0,0,240,20,night);
 snprintf(str,sizeof str,"Lv %d   %d HP   %s",level,e.hp,e.charged?"Ready":"Up Help");
 label(c,6,8,str,e.charged?teal:ivory,0);
 snprintf(str,sizeof str,"%s%s   %d HP",enemies[foe(n)],e.second?" II":"",e.foe);
 label(c,234,8,str,ivory,2);
 health(c,6,14,e.hp,maxLife(level,s.d.training[k]),teal);
 health(c,125,14,e.foe,maxFoe(n),e.second?rose:honey);
}
static const char* statusLine(Attack a){
 switch(a.skill){
 case Windup:return "Wind-up";
 case Heal:return "Healing";
 case Hide:return "Hidden";
 case Expose:return "Open";
 default:return a.title;
 }
}
static void warning(Scene& c,const State& s,Attack a){
 const auto& e=s.trail;
 Attack next=forecast(e,rematch(s),1);
 char str[40];
 c.box(3,23,115,35,night,5);
 if(e.move>=440){
  if(e.deal)snprintf(str,sizeof str,"%s   -%u",e.choice==2?"Counter":"Pounce",unsigned(e.deal));
  else if(e.heal)snprintf(str,sizeof str,"Healed   +%d",e.heal);
  else snprintf(str,sizeof str,"%s",e.choice==0?(a.skill==Hide?"Missed":"Armor"):(e.take?"Cracked":a.damage?"Guarded":"Waited"));
  label(c,60,33,str,e.deal?teal:honey);
  if(e.take)snprintf(str,sizeof str,"Lost   %d HP",e.take);
  else snprintf(str,sizeof str,"%s",a.skill==Windup&&e.choice==0?"Interrupted!":e.choice==1&&a.damage?"Counter ready":"Safe");
  label(c,60,48,str,e.take?rose:ivory);
 }else{
  if(a.damage)snprintf(str,sizeof str,"%s  %d%s",a.title,a.damage,a.skill==Crush?" !":a.skill==Armor?" *":"");
  else snprintf(str,sizeof str,"%s   %s",a.title,statusLine(a));
  if(width(str,Mini)>109)snprintf(str,sizeof str,"%s",statusLine(a));
  label(c,60,33,str,a.skill==Crush?rose:honey);
  if(next.damage)snprintf(str,sizeof str,"Next   %s %d%s",next.title,next.damage,next.skill==Crush?"!":"");
  else snprintf(str,sizeof str,"Next   %s",next.title);
  if(width(str,Mini)>109)snprintf(str,sizeof str,"Next   %s",statusLine(next));
  label(c,60,48,str,grey);
 }
}
static void effect(Scene& c,int f,int t,int x,int y){

 int r=f%8;
 Color hue=tint[r];
 if(r==0||r==6){
  for(int i=3;i>=0;i--)c.dot(x+i*5,y-i,6-i,i?copper:honey);
  c.dot(x,y,3,ivory);if(r==6)glitter(c,x,y,8,honey);
 }else if(r==1){
  for(int j=-1;j<=1;j++){
   int z=x+j*10,h=13+(j+1)*3;c.box(z-2,108-h,5,h,rgb(0x7ba857),2);
   c.line(z,108-h,z-6,101-h,hue);c.line(z,108-h,z+4,95-h,hue);
  }
 }else if(r==2){
  for(int i=0;i<3;i++){c.arc(x+i*9,95-i*3,9,4,255,240,water);c.dot(x+i*9-7,83-i*3,2,ivory);}
 }else if(r==3){
  for(int i=0;i<3;i++)c.arc(x+16+i*6,y,19,2,220,98,i==1?ivory:hue);
 }else if(r==4){
  c.line(x-8,y,x+9,y-4,water);c.line(x-8,y,x+7,y+5,teal);c.line(x-8,y,x+11,y,ivory);
  glitter(c,x+17,y-3,3,hue);
 }else if(r==5){
  c.arc(x,y,8,4,0,360,copper);c.dot(x,y,3,ivory);
  int d=t/70%2;for(int j=-1;j<=1;j+=2){
   c.dot(x+10*j,y+4*d*j,2,copper);c.dot(x-4*d*j,y+10*j,2,copper);}
 }else{
  for(int j=0;j<3;j++){
   c.line(x+7+j,y-21,x-5+j,y,hue);c.line(x-5+j,y,x+4+j,y,hue);
   c.line(x+4+j,y,x-10+j,y+17,hue);
  }
  glitter(c,x-10,y+17,4,ivory);
 }
}
static void duel(Scene& c,const State& s){
 auto& e=s.trail;
 int n=e.stage,f=foe(n),t=e.move,j=t<425?t:std::max(0,850-t);
 Attack a=forecast(e,rematch(s));
 int px=55,py=110,mx=176,my=110;
 Pose p=e.won?Happy:e.lost?Sad:Side;int pose=0;
 if(e.won)pose=3;
 if(t){
  if(e.choice==0||e.choice==2){
   int u=(e.choice==2&&t<220)?0:j;
   px+=u*47/425;py-=u*(460-u)/6600;p=u?Leap:Side;
  }
  if(a.damage&&t>160&&t<450){pose=1;mx+=7;}
  if(e.deal&&t>=450&&t<680){pose=2;mx+=2;}
  if(e.take&&t>=615&&t<880){p=Sad;px-=6;}
 }
 if(!e.won&&a.skill==Hide)for(int i=0;i<5;i++)
  c.dot(mx-26+i*12,88-9*(i%2),11,e.stage/5==2?slate:lilac);

 if(!e.won||f>=8||e.age<260)monster(c,f,mx,my,s.t,pose);
 if(e.won&&e.age<700){
  for(int i=0;i<4;i++)glitter(c,mx+(i*21-30),81-(e.age/24)+i%2*13,2,honey);
 }
 pet(c,s.pet(),px,py,p,s.t,false,s.d.home.wear[s.d.focus]);
 if(t>210&&t<470&&a.damage)effect(c,f,t,154-(t-210)*76/260,83);
 if(e.choice&&t&&t<525)c.arc(68,87,21,4,20,140,e.choice==2?honey:teal);
 if(t>=435&&t<610&&e.deal)glitter(c,130,81,(610-t)/20+1,honey);
 fightingHeader(c,s);
 if(e.help){fightHelp(c,n>=4);return;}
 if(e.won||e.lost){
  pill(c,e.won?"Victory!":"Try again",60,38,e.won);
  strip(c,e.won?"A   To the vault":"A   Retry        Esc   Leave",ivory);return;
 }
 warning(c,s,a);
 c.box(0,115,240,20,night);
 const char*const labels[]={"Pounce","Guard","Counter"};
 for(int i=0;i<3;i++){
  bool on=e.choice==i;
  if(on)c.box(3+79*i,117,76,16,ivory,4);
  label(c,41+79*i,125,labels[i],on?night:i==2?(e.charged?teal:grey):ivory);
 }
}
static void bloom(Scene& c,int x,int y,int phase,Color col){
 if(phase<0||phase>=1360)return;
 if(phase<370){
  int h=111-(111-y)*phase/370;
  c.line(x,h,x,h+8,col);c.dot(x,h,2,ivory);return;
 }
 int q=phase-370;
 constexpr int8_t dx[]={0,7,10,7,0,-7,-10,-7},dy[]={-10,-7,0,7,10,7,0,-7};
 int r=1+q*(1980-q)/32500;
 for(int n=0;n<8;n++){
  int px=x+r*dx[n]/10,py=y+r*dy[n]/10+q*q/43000;
  c.dot(px,py,q>630?1:2,n%2?col:honey);
  if(q<425)c.line(px,py,px-dx[n]/2,py-dy[n]/2,ivory);
 }
}
static void vault(Scene& c,const State& s){
 const TrailState& e=s.trail;int n=e.stage;
 bool open=e.screen!=Vault,finish=e.screen==Finale;
 int t=e.age%6000;char str[50];
 if(finish){
  const int xs[]={51,179,106},ys[]={42,41,57};
  for(int i=0;i<3;i++)bloom(c,xs[i],ys[i],(t+2000-i*590)%2000,tint[i*2+1]);
  for(int i=0;i<12;i++){
   int u=(t+i*187)%2010;
   c.box(9+((i*71+u/64)%224),u/18,2+i%2,2+(u/164)%2,tint[i%8]);
  }
 }
 if(open){
  for(int j=0;j<6;j++){
   int q=(t+151*j)%910;
   int radius=10+q/45;
   int x=133+(2*j-5)*radius/5,y=82-q*(1410-q)/11900;
   c.dot(x,y,3,copper);c.box(x-1,y-2,3,4,honey,1);
  }
 }
 int slide=std::min<int>(e.age,400);
 int base=finish?106:99;
 pet(c,s.pet(),64,base+4,open?Happy:Side,s.t,false,s.d.home.wear[s.d.focus]);
 treasure(c,133,base,open);
 if(finish&&e.age>=1280){
  int offset=std::max(0,1800-int(e.age))/10;
  c.surface(33,6-offset,174,39,9,slate,night,honey);
  c.text(120,18-offset,"Forty chests!",Bold,honey,165,1);
  label(c,120,35-offset,"Room for five unlocked",ivory);
  if(e.age>=2160&&s.other()>=0)pet(c,s.other(),190,base+4,Happy,s.t,true);
 }else if(!finish){
  snprintf(str,sizeof str,"%s     +%d coins",sites[n/5],prize(n));
  pill(c,str,120,17-(open?0:(400-slide)/20),open);
  if(open&&e.record&&crown(s.d,n))pill(c,"Crown earned",120,37,true);
  else if(open&&e.record)pill(c,"New record!",120,37);
  else if(open&&__builtin_popcountll(s.d.cleared)==1&&s.d.best[n]==0)pill(c,"A lamp for home",120,37);
 }
 if(finish){
  snprintf(str,sizeof str,"Cloud Spire    +%d coins",prize(n));
  strip(c,e.age>=2800?"A   Adopt      Esc   Home":str,honey);
 }else strip(c,open?"A   Continue       Esc   Home":"A   Open chest",open?teal:honey);
}
static void draw(Scene& c,const State& s){
 const TrailState& e=s.trail;
 if(e.screen==World){map(c,s);return;}
 cave(c,e.stage/5,s.t);
 switch(e.screen){
 case EntrySeal:gate(c,s);break;
 case Region:stops(c,s);break;
 case Lock:drawTrial(c,s);break;
 case Fight:duel(c,s);break;
 default:vault(c,s);break;
 }
}
}

void trailEnter(State& s,int){
 auto& e=s.trail;e={};
 int r=0;
 while(r<7&&(s.d.cleared&trail_detail::bit(5*r+4)))r++;
 e.stage=trail_detail::firstStop(s.d.cleared,r);
 e.screen=s.d.unsealed||s.d.cleared?trail_detail::World:trail_detail::EntrySeal;
 music(Trail);
}
void trailKey(State& s,int key){trail_detail::press(s,key);}
void trailTick(State& s,int dt){
 using namespace trail_detail;
 auto& e=s.trail;
 auto before=e.age;
 e.age+=dt;
 switch(e.screen){
 case Lock:tickTrial(e,dt);break;
 case Fight:advanceFight(s,dt);break;
 case Finale:
  if(before<370&&e.age>=370)fx(Pop);
  if(before<960&&e.age>=960)fx(AdoptCue);
  if(before<1550&&e.age>=1550)fx(Win);
  if(before<2510&&e.age>=2510)fx(Chime);
  break;
 }
}
void trailDraw(Scene& c,const State& s){trail_detail::draw(c,s);}
