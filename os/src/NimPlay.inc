namespace play_detail {
#include "NimPlayArt.inc"
enum Activity {PickRace,Running,Picking,PickDrill,Drill};
constexpr int start=1800;
constexpr int winds[2][6]={{391,611,1080,1320,0,0},{310,498,990,1202,1840,2070}};
constexpr Color navy=rgb(0x153044), cream=rgb(0xfff5d8), gold=rgb(0xffd35d),
 teal=rgb(0x126962), scarlet=rgb(0x913949), coral=rgb(0xff8059);
static int clip(int n,int a,int b){return std::max(a,std::min(n,b));}
static int rival(const State& s){return s.other()>=0?s.other():s.pet()==6?3:6;}
static int length(int n){return n<2?1590:2370;}
static int laneX(int lane){return 56+lane*32;}
static int due(int i){return 2850+i*1830;}
static int rank(const State& s){return (s.d.training[s.pet()]>>(2*s.play.tab))&3;}
static int delay(const State& s){return 1320-rank(s)*150;}
static int dodgeX(int lane){return 51+lane*69;}

constexpr int arcX[]={172,170,165,157,146,132,115,96,75};
constexpr int arcY[]={33,38,42,46,50,54,57,60,63};
static int gap(int n){return n==0?12:n==1?10:8;}
static int ballX(int ms,int n){
 const int travel[]={2150,1740,1380,1510};
 return 196-clip(ms-360,0,travel[n])*100/travel[n];
}
static int randomIndex(PlayState& p,int n){
 p.seed=int((uint32_t(p.seed)*1664525u+1013904223u)&0x7fffffffu);
 return (p.seed>>8)%n;
}
static void reset(State& s,int page,int tab){
 PlayState& p=s.play;p={};p.page=page;p.tab=tab;
 p.seed=int((s.d.seed^s.t^(s.d.coins*937u))&0x7fffffffu);
 if(page==Running){p.energy=55000;p.pace=1;}
 if(page==Picking){
  p.nudges=2;p.lane=2;p.px=120000;

  static const int8_t drops[][5]={{1,4,2,0,3},{0,3,1,2,4},{1,3,4,0,2},{0,4,2,3,1},{1,2,0,3,4}};
  int k=randomIndex(p,5),flip=randomIndex(p,2);
  for(int i=0;i<5;i++)p.order[i]=flip?4-drops[k][i]:drops[k][i];
 }
 if(page==Drill){
  p.lane=1;p.px=dodgeX(1)*1000;
  p.aim=2;p.target=4+randomIndex(p,4);
  int side=randomIndex(p,2)*2;
  for(int i=0;i<5;i++){
   p.order[i]=side;
   side=(side+1+randomIndex(p,2))%3;
  }
 }
}
static bool inWind(int n,int dist,int lead=0){
 if(!(n&1))return false;
 for(int i=0;i<(n<2?4:6);i+=2)
  if(dist>=winds[n/2][i]-lead&&dist<winds[n/2][i+1])return true;
 return false;
}
static void prize(State& s,bool win,int coins){
 PlayState& p=s.play;
 if(p.finished)return;
 p.finished=true;p.won=win;p.points=coins;
 if(p.page==Running&&win){
  uint16_t& r=s.d.record[p.tab];
  if(!r||p.age-start<r)r=p.age-start;
 }
 if(coins){
  s.d.coins=std::min<uint32_t>(999999,s.d.coins+coins);save(s);
 }
 fx(win?Win:Fail);
}
static void trialResult(State& s,bool success){
 PlayState& p=s.play;
 if(p.finished)return;
 const int old=rank(s);
 if(success){
  int n=old+1;
  if(old<3&&s.d.bonus&&s.d.home.bonusPet==s.pet()){
   n++;s.d.bonus=false;
  }
  s.d.training[s.pet()]+=uint8_t((std::min(3,n)-old)<<(2*p.tab));
  p.scored=old<3&&n>=3;
 }
 prize(s,success,success?2:0);
}
static void input(State& s,int key){
 PlayState& p=s.play;
 const int dir=key==Right?1:key==Left?-1:0;
 if(key==Back){
  if(p.page==Running)reset(s,PickRace,p.tab);
  else if(p.page==Drill)reset(s,PickDrill,p.tab);
  else change(s,Home,p.page==PickDrill?Train:Outing);
  return;
 }
 if(p.finished){
  if(key==Ok&&p.coast>=500){
   if(p.page==Picking)change(s,Home,Outing);
   else if(p.page==Running)reset(s,PickRace,p.tab);
   else if(p.tab==2&&!p.won){

    p.pressed=p.finished=false;p.coast=p.step=p.age=0;
   }else reset(s,p.won&&rank(s)==3?PickDrill:Drill,p.tab);
  }
  return;
 }
 switch(p.page){
  case PickRace:case PickDrill:{
   const int tabs=p.page==PickRace?4:3;
   if(dir||key==Up||key==Down){
    p.tab=(p.tab+tabs+(dir?dir:key==Up?-1:1))%tabs;fx(Tap);
   }else if(key==Ok){
    if(p.page==PickRace)s.d.lastCourse=p.tab;
    reset(s,p.page==PickRace?Running:Drill,p.tab);fx(Confirm);
   }
   break;
  }
  case Running:
   if(dir){
    int next=clip(p.pace+dir,0,2);
    if(p.pace!=next){p.pace=next;p.active=true;fx(Tap);}
   }else if(key==Ok&&p.age>=start&&p.burst<=0){
    if(p.energy>=25000){p.burst=860;p.energy-=25000;p.active=true;fx(DashCue);}
    else p.warn=600;
   }
   break;
  case Picking:
   if(dir){p.lane=clip(p.lane+dir,0,4);p.active=true;}
   if(key==Ok&&p.nudges&&!p.burst&&p.lane!=p.order[p.wave]){
    p.lane+=p.order[p.wave]>p.lane?1:-1;
    --p.nudges;p.burst=520;p.active=true;fx(DashCue);
   }
   break;
  case Drill:
   if(p.tab==0&&key==Ok){
    p.aim=ballX(p.age,rank(s));
    trialResult(s,std::abs(p.aim-130)<=gap(rank(s)));
   }else if(p.tab==1&&dir){
    p.lane=clip(p.lane+dir,0,2);fx(Tap);
   }else if(p.tab==2&&!p.pressed){
    if(key==Up||key==Down){p.aim=clip(p.aim+(key==Up?1:-1),0,8);fx(Tap);}
    if(key==Ok){p.pressed=true;p.age=0;fx(Jump);}
   }
   break;
 }
}
static void raceStep(State& s,int dt){
 PlayState& p=s.play;
 if(p.age<=start){
  if(p.age%600<dt)fx(p.age==start?RaceGo:Drum);
  return;
 }
 const int n=p.tab,r=p.rx/1000;
 int target=268000;
 if(p.pace==2&&p.energy==0){p.pace=1;p.warn=600;}
 if(p.burst>0)p.burst-=dt;
 else{
  constexpr int speed[]={94000,143000,181000};
  constexpr int recharge[]={13,7,-16};
  target=speed[p.pace];
  if(inWind(n,p.px/1000))target=target*53/100;
  p.energy=clip(p.energy+recharge[p.pace]*dt,0,100000);
 }
 int rivalPace=(r<460?210:r>=1050?204:141)*1000;
 if(inWind(n,r))rivalPace=r<900?rivalPace*78/100:222000;
 if(n==2)rivalPace=(r<460||(r>=1060&&r<1550)||r>=2010?209:145)*1021;
 if(n==3)rivalPace=(inWind(n,r)&&r<1500?119:r<500||r>=1800?217:169)*1021;
 p.velocity+=clip(target-p.velocity,-445*dt,820*dt);
 p.rivalSpeed+=clip(rivalPace-p.rivalSpeed,-445*dt,820*dt);
 const int finish=length(n)*1000;
 const int a=p.velocity*dt/1000,b=p.rivalSpeed*dt/1000;
 if(p.px+a>=finish||p.rx+b>=finish){

  int x=finish-p.px,y=finish-p.rx;
  bool first=int64_t(x)*b<=int64_t(y)*a;
  int f=first?x:y,d=first?a:b;
  p.px+=a*f/d;p.rx+=b*f/d;
  p.age-=dt-dt*f/d;
  prize(s,first,!p.active?0:first?5:2);
 }else{
  p.px+=a;p.rx+=b;
 }
}
static void harvestStep(State& s,int dt){
 PlayState& p=s.play;
 const int v=(p.burst?191:78)*dt;
 const int dx=clip(laneX(p.lane)*1000-p.px,-v,v);
 p.px+=dx;p.distance=(p.distance+std::abs(dx)/10)%2600;
 p.burst=std::max(0,p.burst-dt);
 if(p.age>=due(p.wave)){
  p.scored=std::abs(p.px-laneX(p.order[p.wave])*1000)<=15000;
  if(p.scored)p.hits++;
  if(p.wave<4)fx(p.scored?CatchApple:Drum);
  p.warn=520;
  if(++p.wave==5)prize(s,p.hits>=3,p.active?p.hits+(p.hits==5?2:0):0);
 }
}
static void drillStep(State& s,int dt){
 PlayState& p=s.play;
 if(p.tab==0&&p.age>=3100){p.aim=96;trialResult(s,false);}
 if(p.tab==1){
  p.px+=clip(dodgeX(p.lane)*1000-p.px,-dt*340,dt*340);
  if(p.age>=delay(s)){
   if(std::abs(p.px-dodgeX(p.order[p.wave])*1000)>22000){
    trialResult(s,false);return;
   }
   p.age=0;
   if(++p.wave==4)trialResult(s,true);else fx(Slide);
  }
 }
 if(p.tab==2&&p.pressed&&p.age>=780)trialResult(s,std::abs(arcX[p.aim]-arcX[p.target])<=gap(rank(s)));
}
static void advance(State& s,int dt){
 PlayState& p=s.play;
 if(p.page==PickRace||p.page==PickDrill)return;
 if(p.finished){p.coast=std::min(4000,p.coast+std::min(dt,4000));return;}

 p.step+=std::min(dt,250);
 while(p.step>=10&&!p.finished){
  p.step-=10;
  if(p.age<20000)p.age+=10;
  p.warn=std::max(0,p.warn-10);
  if(p.page==Running)raceStep(s,10);
  if(p.page==Picking)harvestStep(s,10);
  if(p.page==Drill)drillStep(s,10);
 }
}

static int glide(int v,int t){
 int cut=std::min(t,580);
 return (v/100*cut/100)*(1160-cut)/116000;
}
static void landscape(Scene& c,int n,int t,int camera){
 const int autumn=n&1;
 art(c,summits[autumn],-20-camera*95/1000,0);
 const int grove=50+camera*2/5;
 for(int j=0;j<3;j++)art(c,pavilions[j*2+autumn],416*j-grove,16);
 for(int x=-(camera+158)%128;x<240;x+=128)art(c,grass[autumn],x,54);
 const int railX=camera*3/4;
 for(int x=-(railX+120)%120;x<240;x+=120)art(c,rail[0],x,53);
 for(int j=0;j<4;j++)art(c,cheer[(t/135+j*3)%7],-50+570*j-railX,33);
 const int flag=length(n)-camera;
 if(-22<flag&&flag<240){
  art(c,flags[t/95%6],flag-1,29);
  art(c,stripe[0],flag,59);
  art(c,stripe[0],flag,98);
 }else if(-camera>=14&&camera>-257){
  for(int y=59;y<105;y+=39)c.box(-camera-16,y,3,30,cream);
 }
 if(autumn){
  for(int i=0;i<(n<2?4:6);i+=2){
   int x=winds[n/2][i]-camera;
   int span=winds[n/2][i+1]-winds[n/2][i];
   if(x>264||x+span<-8)continue;
   art(c,gusts[t/73%6],x-24,26);
   for(int j=0;j<11;j++){
    int dx=x+(span*50+j*61-t/7)%span;
    if(dx<-9||dx>243)continue;
    int wave=(t/22+13*j)%36;
    int y=34+(j*13%34)+std::abs(wave-18);
    c.box(dx-1,y,5,2,j%2?coral:gold,1);
    c.box(dx-2,y+1,3,1,scarlet);
    if(j%3==0)c.box(dx+6,y,7,1,cream);
   }
  }
 }
}
static void runner(Scene& c,int k,int pos,int camera,int y,int speed,bool won,int wear,const PlayState& p){
 int x=pos-camera,phase=(pos%57)*320/57;
 int time=p.age+p.coast;
 if(x<-8||x>249){
  pill(c,x<0?"< Rival":"Rival >",x<0?30:210,y-9);return;
 }
 const bool idle=p.age<start||p.coast>=470;
 if(!idle){
  if(speed>226000&&p.coast<120){
   for(int j=0;j<4;j++){
    int dx=x-26-(time/9+j*8)%17;
    c.box(dx-8-j*2,y-6*j-5,10+j*2,1,j&1?gold:cream);
   }
  }
  if(k<12){
   int age=(phase%160)/20;
   c.box(x-17-3*age,y-3-age,7,4,cream,2);
   c.box(x-22-3*age,y-6-age,2,2,gold,1);
  }
 }
 pet(c,k,x,y,idle?(won&&p.finished?Happy:Side):Run,idle?time:phase,false,wear,7);
}
static void drawRace(Scene& c,const State& s){
 const PlayState& p=s.play;
 const int pos=p.px/1000+glide(p.velocity,p.coast);
 const int other=p.rx/1000+glide(p.rivalSpeed,p.coast);
 const int center=pos+clip((other-pos)/2,-67,67);
 const int camera=center-116+std::max(0,60-center*44/100);
 const int elapsed=p.age+p.coast;
 landscape(c,p.tab,elapsed,camera);
 runner(c,rival(s),other,camera,82,p.rivalSpeed,!p.won,s.other()<0?0:s.d.home.wear[(s.d.focus+1)%s.d.count],p);
 runner(c,s.pet(),pos,camera,124,p.velocity,p.won,s.d.home.wear[s.d.focus],p);
 for(int x=-(camera*4/3+109)%109;x<240;x+=109)
  art(c,p.tab&1?clover[0]:daisy[0],x,127);
 if(p.finished){
  if(p.won&&p.coast<1540){
   for(int i=0;i<20;i++){
    int y=p.coast/9-i*3;
    if(y<32||y>=133)continue;
    c.box((i*37+p.coast/36)%238,y,2,3,i%3?gold:coral);
   }
  }
  char text[40];int ms=p.age-start;
  const char* tail=p.coast>850?"   A = Courses":" coins";
  if(p.won)snprintf(text,sizeof text,"Victory!   %d.%02d s   +%d%s",ms/1000,ms%1000/10,int(p.points),tail);
  else snprintf(text,sizeof text,"Second place   +%d%s",int(p.points),tail);
  pill(c,text,120,13,p.won);
  return;
 }
 if(p.age<start){
  pill(c,(p.tab&1)?"Lower lane   A = Dash into wind":"Lower lane    < > Pace    A = Dash",120,12);
  pill(c,"< You",120,110,true);
  char counter[2]={char('3'-p.age/600),0};
  c.dot(178,103,12,navy);c.text(178,103,counter,Bold,gold,30,1);
  return;
 }
 bool wind=inWind(p.tab,pos,85);
 static constexpr const char* speeds[]={"Easy","Run","Sprint"};
 pill(c,p.burst?"Dash!":speeds[p.pace],5,11,p.burst>0,0);
 c.box(68,3,86,16,navy,5);
 for(int j=0;j<4;j++){
  int fill=clip(((p.energy-j*25000)*17+12500)/25000,0,17);
  c.box(74+j*19,7,17,8,rgb(0x577077),1);
  if(fill)c.box(74+j*19,7,fill,8,p.energy>=25000?gold:coral,1);
 }
 const char* prompt=p.burst?"Full speed":p.warn||p.energy<25000?"Recover":wind?"Wind! A":"A = Dash";
 pill(c,prompt,235,11,wind,2);

 c.box(6,23,228,5,navy,2);
 if(p.tab&1){
  const int *marks=winds[p.tab/2];
  for(int i=0;i<(p.tab<2?4:6);i+=2){
   int from=marks[i]*222/length(p.tab),to=marks[i+1]*222/length(p.tab);
   c.box(9+from,23,to-from,5,scarlet);
   c.box(9+from,22,to-from,2,coral);
  }
 }
 for(int j=0;j<2;j++){
  int w=(j?p.px:p.rx)*222/(length(p.tab)*1000);
  Color col=j?gold:cream;
  c.box(9,24+j*2,w,1,col);c.box(7+w,23+j*2,4,3,col,1);
 }
}
static void drawOrchard(Scene& c,const State& s){
 const PlayState& p=s.play;
 art(c,orchard[0],0,0);
 int time=p.age+p.coast;
 for(int j=0;j<8;j++){
  int drift=(time/67+j*19)%75;
  int x=(j*79+drift/2+std::abs(drift%23-11))%240;
  c.box(x,drift+27,4,2,coral,1);
  c.box(x,drift+26,2,1,gold);
 }
 const int x=p.px/1000,y=laneX(p.lane);
 const bool move=!p.finished&&y!=x;
 Pose pose=(p.finished?p.won:p.warn&&p.scored)?Happy:move?Run:Side;
 pet(c,s.pet(),std::max(21,x-(p.burst?35:41)),116,pose,pose==Run?p.distance*320/2600:time,y<x,s.d.home.wear[s.d.focus],2);
 art(c,baskets[p.hits],x-24,74);
 char text[40];
 if(p.finished){
  snprintf(text,sizeof text,"%d / 5    %s    +%d coins",int(p.hits),p.won?"Basket full!":"Try again",int(p.points));
  pill(c,text,120,14,p.won);if(p.coast>850)pill(c,"A = Outing",120,35);
  return;
 }
 int eta=due(p.wave)-p.age;
 if(eta<=1780){
  int where=laneX(p.order[p.wave]);
  int u=clip(1120-eta,0,1120);
  int travel=p.hits<3?51:p.hits==3?43:36;
  if(eta<1240)c.box(where-5-u/188,113,10+u/94,3,rgb(0xaf6743),1);
  art(c,drop[0],where-8+(u?0:(time/90)%3-1),31+travel*u*u/1254400);
  if(!u){
   c.box(where-4,23,9,2,navy);c.box(where-2,25,5,2,gold);c.box(where,27,1,2,cream);
   for(int i=-9;i<=9;i+=18){c.box(where+i-2,39,5,1,cream);c.box(where+i,37,1,5,cream);}
  }
 }
 if(p.warn)pill(c,p.scored?"Caught!":"Missed",x,66,p.scored);
 if(time<1060)pill(c,"Catch 3   < > Cart   A = Help",120,13);
 else{
  snprintf(text,sizeof text,"%d / 5",int(p.hits));pill(c,text,6,12,false,0);
  snprintf(text,sizeof text,"A = Help  %d",int(p.nudges));pill(c,p.burst?"Nudge!":text,234,12,p.burst>0,2);
 }
}

static void picker(Scene& c,const State& s){
 const PlayState& p=s.play;const int n=p.tab;
 const bool race=p.page==PickRace;
 static constexpr const char* courses[]={"Meadow Cup","Wind Run","Long Chase","Gale Cup"};
 static constexpr const char* tips[]={"Save one dash for the finish.","Dash on both red bands.","Dash halfway. Sprint at the end.","Save a bar for each red band."};
 static constexpr const char* drills[]={"Ball stop","Sidestep","Long leap"};
 static constexpr const char* instructions[]={"Stop the ball inside the ring.","Dodge four waves of felt balls.","Land on the yellow mat."};
 static constexpr const char* controls[]={"A when the ball is on gold.","Left or Right to reach safety.","Up = shorter    Down = farther"};
 static constexpr const char* rewards[]={"Start with Counter ready","+1 HP in every battle","+1 on first Pounce hit"};
 if(race)landscape(c,n,s.t%60000,-56);
 else room(c,s);
 c.box(7,6,226,101,navy,10);c.box(9,8,222,97,cream,8);
 char line[48];
 snprintf(line,sizeof line,"<  %s  >",race?courses[n]:drills[n]);
 c.text(120,22,line,Bold,teal,214,1);
 c.box(20,34,200,1,rgb(0xe2b687));
 if(race){
  snprintf(line,sizeof line,"Top lane    %s from %s",name(rival(s)),s.other()<0?"town":"home");
  c.text(120,45,line,Mini,scarlet,212,1);
  c.text(120,60,"You run below. Right speeds up.",Mini,navy,212,1);
  c.text(120,75,"Left saves energy. A uses 1 bar.",Mini,navy,212,1);
  c.text(120,91,tips[n],Mini,teal,212,1);
  int ms=s.d.record[n];
  if(ms)snprintf(line,sizeof line,"Best   %d.%02d s",ms/1000,ms%1000/10);
  pill(c,ms?line:"Esc = Back",6,121,false,0);pill(c,"A = Race",234,121,true,2);
 }else{
  snprintf(line,sizeof line,"%s    %d / 3",name(s.pet()),rank(s));
  c.text(120,45,line,Mini,scarlet,212,1);
  c.text(120,60,instructions[n],Mini,navy,212,1);
  c.text(120,75,controls[n],Mini,navy,212,1);
  c.text(120,91,rewards[n],Mini,teal,212,1);
  bool boost=s.d.bonus&&s.d.home.bonusPet==s.pet()&&rank(s)<3;
  pill(c,boost?"Next win counts twice":rank(s)==3?"Skill learned":"3 marks to learn",6,121,false,0);
  pill(c,"A = Train",234,121,true,2);
 }
}
static void mat(Scene& c,int x,int y,int w,Color color){
 c.box(x-w-2,y-5,w*2+5,11,navy,5);
 c.box(x-w,y-4,w*2+1,9,color,4);
 c.box(x-w+3,y-2,w*2-5,5,navy,2);
}
static void drawDrill(Scene& c,const State& s){
 const PlayState& p=s.play;
 const int k=s.pet(),t=s.t%60000,lv=rank(s),wear=s.d.home.wear[s.d.focus];
 const char* hint="";
 char label[44];
 if(p.tab==2)meadow(c,s,true);else room(c,s);
 if(p.tab==0){
  int x=p.finished?p.aim:ballX(p.age,lv);
  mat(c,130,112,gap(lv),gold);
  if(p.won)x+=std::min(p.coast,570)*68/570;

  toy(c,0,x,113,p.won?std::max(0,p.age-p.coast*2):p.age);
  pet(c,k,96,115,p.finished&&p.coast<450?Paw:p.won?Happy:Side,p.finished?p.coast:t,false,wear,15);
  hint=!p.finished?"A = Stop the ball on gold":p.aim>130?"Too early. Wait for gold.":"Too late. Tap sooner.";
 }
 if(p.tab==1){
  int wave=std::min(3,int(p.wave));
  int safe=p.order[wave],time=std::min(1000,p.age*1000/delay(s));
  for(int i=0;i<3;i++){
   mat(c,dodgeX(i),112,22,i==safe?gold:coral);
   if(i!=safe&&(!p.finished||!p.won)){
    int y=37+74*time*time/1000000;
    toy(c,0,dodgeX(i),y,t);
   }
  }
  int x=p.px/1000,dx=dodgeX(p.lane)-x;
  pet(c,k,x,114,p.finished?(p.won?Happy:Sad):dx?Run:Front,t,dx<0,wear,12);
  snprintf(label,sizeof label,"< >   Move to gold    %d / 4",wave+1);
  hint=p.finished?"Stay clear of both balls":label;
 }
 if(p.tab==2){
  const int x=35,feet=116,dist=arcX[p.aim],height=arcY[p.aim];
  mat(c,x+arcX[p.target],feet,gap(lv),gold);
  int phase=clip(p.age*1000/780,0,1000);
  if(!p.pressed){
   for(int i=2;i<=6;i++){
    int dx=x+i*dist/10;
    int y=feet-4*i*(10-i)*height/100;
    c.dot(dx,y,2,teal);c.dot(dx,y,1,cream);
   }
   snprintf(label,sizeof label,"Up / Down  %d deg     A = Leap",45+4*p.aim);
   hint=label;
   pet(c,k,x,feet,Side,t,false,wear,12);
  }else{
   const int xpos=x+dist*phase/1000,y=feet-4*height*phase*(1000-phase)/1000000;
   const int half=13-(feet-y)/9;
   if(!p.finished)c.box(xpos-half,feet-1,2*half+1,3,rgb(0x5e7648),1);
   pet(c,k,xpos,y,p.finished?(p.won?Happy:Side):Leap,p.finished?p.coast:p.age,false,wear,12);
   hint=!p.finished?"Aim for the yellow mat":dist>arcX[p.target]?"Too far. Aim higher.":"Too short. Aim lower.";
  }
 }
 if(p.won)hint=p.scored?(p.tab==0?"Counter ready!    +2 coins":p.tab==1?"Max HP +1    +2 coins":"Pounce +1    +2 coins"):"Great job!   +2 coins";
 pill(c,hint,120,12,p.won);
 if(p.finished&&p.coast>=500){
  snprintf(label,sizeof label,"%d / 3    A = %s",lv,p.won&&lv==3?"Training":"Try again");
  pill(c,label,120,34,false);
 }
}
}

void playEnter(State& s,int entry){
 play_detail::reset(s,entry==Race?play_detail::PickRace:entry==Orchard?play_detail::Picking:play_detail::PickDrill,
                    entry==Race?s.d.lastCourse%4:0);
 music(entry==Train?Quiet:Field);
}
void playKey(State& s,int key){play_detail::input(s,key);}
void playTick(State& s,int dtMs){if(dtMs>0)play_detail::advance(s,dtMs);}
void playDraw(Scene& c,const State& s){
 switch(s.play.page){
  case play_detail::Running:play_detail::drawRace(c,s);break;
  case play_detail::Picking:play_detail::drawOrchard(c,s);break;
  case play_detail::Drill:play_detail::drawDrill(c,s);break;
  default:play_detail::picker(c,s);
 }
}
