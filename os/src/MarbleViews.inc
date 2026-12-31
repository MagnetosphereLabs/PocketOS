namespace {
using namespace ui;
#include "MarbleTitle.inc"
constexpr auto ink=rgb(0x0d1a22),navy=rgb(0x142630),edge=rgb(0x31505a),
 white=rgb(0xfff5de),fog=rgb(0xaac5cb),gold=rgb(0xffcc72),mint=rgb(0x69e4c3),
 shadow=rgb(0x09131c),dim=rgb(0x47636c);
constexpr Color hue[]={rgb(0xffbf72),rgb(0x86e6ff),rgb(0xffab67),rgb(0xb6e983),rgb(0xe1a3ff),rgb(0xff8461),rgb(0x93bbff)};
constexpr const char* land[]={"Workshop","Frostfall","Clockwork","Overgrowth","Crystal Depths","The Foundry","Orbit"};
constexpr const char* menu[]={"Adventure","Endless","Daily","Time Trial","Zen","Marbles","Course code","Options"};
constexpr const char* skins[]={"Steel","Gold","Obsidian","Jade","Pearl","Galaxy","Ember","Frost","Prism","Orbit"};
constexpr const char* desc[]={"Seven worlds, 70 courses","Three falls end your run","One shared course every day",
 "Race your best ghost","No holes, no timer","Collect medals to unlock finishes","Play a friend's six-digit course","Music and steering"};
static void center(Scene& c,int y,const char* s,Face f=Mini,Color col=white,int x=120,int room=224){
 int size=width(s,f);
 if(size>room){f=Mini;size=width(s,f);}

 if(x>=72&&x<=168&&size>90){
  int bound=std::max(0,99-(size+1)/2);
  x=std::clamp(x,120-bound,120+bound);
 }
 c.text(x,y,s,f,col,room,1);
}
static void clockLabel(char* t,unsigned ticks){
 ticks=std::min(ticks,599999u);
 snprintf(t,16,"%u:%02u.%02u",ticks/6000,ticks/100%60,ticks%100);
}
static void mast(Scene& c,const char* name,const char* info){
 c.box(0,0,240,21,navy);c.box(0,20,240,1,edge);
 c.text(10,10,name,Nav,white,154);
 c.text(230,10,info,Mini,gold,75,2);
}
static void gem(Scene& c,int x,int y,Color col,int r=3){
 for(int i=-r;i<=r;i++){const int span=r-abs(i);c.box(x-span,y+i,1+2*span,1,i<=0?col:mix(col,shadow,4));}
 c.dot(x,y-1,0,white);
}
static void arrows(Scene& c,int y){
 for(int i:{-1,1}){
  int x=i<0?11:228;
  for(int k=0;k<2;k++){
   c.line(x-i*k,y,x-i*(5+k),y-5,gold);c.line(x-i*k,y,x-i*(5+k),y+5,gold);
  }
 }
}
static void rule(Scene& c,int y){
 c.box(10,y,220,1,edge);
}
static void footer(Scene& c,const char* text){
 rule(c,111);c.keys(120,123,text,gold,fog);
}
static void medal(Scene& c,int x,int y,bool won,int size=5){
 Color col=won?gold:dim;
 c.dot(x,y,size,col);c.dot(x,y,size-1,won?rgb(0xa25e2c):ink);
 if(won)gem(c,x,y,gold,size-2);
}
static void badge(Scene& c,int x,int y,int i,unsigned phase){

 Color tint=i==7?fog:hue[i];
 c.dot(x,y+2,21,shadow);c.dot(x,y,21,mix(tint,ink,7));c.dot(x,y,20,navy);
 c.dot(x,y,17,mix(ink,tint,2));c.arc(x,y,19,1,250,125,tint);
 switch(i){
 case 0:
  for(int j=0;j<11;j++){
   c.box(x-6-j,y-3+j,1+j*2,1,j<3?white:rgb(0x5a96a2));
   if(j>3)c.box(x-6,y-3+j,j+1,1,edge);
   c.box(x+4-j,y-5+j,1+j*2,1,j<4?white:mint);
   if(j>1)c.box(x+4,y-5+j,j+1,1,rgb(0x387f82));
  }
  c.box(x+4,y-13,1,9,white);c.box(x+5,y-13,7,4,gold);
  break;
 case 1:{
  int lastX=x,lastY=y;
  for(int j=1;j<=25;++j){
   float r=j*.25132741f;
   int u=x+lroundf(13*sinf(r)),v=y+lroundf(6*sinf(2*r));
   c.line(lastX,lastY,u,v,tint);lastX=u;lastY=v;
  }
  float r=phase*.02454369f;
  orb(c,x+lroundf(13*sinf(r)),y+lroundf(6*sinf(2*r)),4,0,phase);break;}
 case 2:
  for(int j=0;j<8;j++){
   float r=j*.78539816f;
   c.line(x+lroundf(10*sinf(r)),y+lroundf(10*cosf(r)),x+lroundf(13*sinf(r)),y+lroundf(13*cosf(r)),tint);
  }
  orb(c,x,y,7,1,phase);break;
 case 3:{
  c.box(x-3,y-14,7,3,gold,1);c.box(x-1,y-12,3,4,fog);
  c.dot(x,y+2,11,white);c.dot(x,y+2,9,navy);c.dot(x,y+2,2,tint);
  float r=phase*.02454369f;
  c.line(x,y+2,x+lroundf(7*sinf(r)),y+2-lroundf(7*cosf(r)),tint);
  c.line(x,y+2,x-4,y-1,white);break;}
 case 4:
  c.dot(x-1,y-2,10,gold);c.dot(x+3,y-5,9,mix(ink,tint,2));gem(c,x+6,y-5,white,2);
  for(int j=0;j<3;j++)c.box(x-10+j*2,y+9+j*3,21-4*j,1,tint);
  break;
 case 5:orb(c,x-6,y+4,7,5,phase);orb(c,x+4,y-4,8,3,phase);orb(c,x+6,y+7,6,1,phase);break;
 case 6:
  for(int j:{-4,4}){
   c.box(x-11,y+j-1,23,3,tint,1);c.line(x+j+1,y-11,x+j-1,y+11,tint);
   c.line(x+j+2,y-11,x+j,y+11,tint);
  }
  break;
 default:
  for(int j=-1;j<2;j++){
   c.box(x-10,y+j*8,21,2,tint,1);c.dot(x+5-j*j*10,y+j*8,3,gold);c.dot(x+5-j*j*10,y+j*8,1,ink);
  }
 }
}
static int slide(const Session& s,uint32_t t){
 if(!full||!s.slide||t>=170)return 0;
 float q=(170-t)/170.f;return int(lroundf(s.slide*48*q*q*q));
}
static void hud(Scene& c,const Session& s){
 const auto& w=s.w;char t[32];
 c.box(0,0,240,11,shadow);
 if(s.mode==Adventure||s.mode==TimeTrial)snprintf(t,sizeof t,"%d-%d%s",s.level/10+1,s.level%10+1,w.stages>1?"  ":"");
 else if(s.mode==Endless)snprintf(t,sizeof t,"%u   %u left",unsigned(s.chain+1),3u-std::min(3u,s.falls+w.crashes));
 else snprintf(t,sizeof t,"%s",s.mode==Zen?"Zen":s.custom?"Code":"Daily");
 c.text(6,5,t,Mini,hue[w.world],84);
 if(w.stages>1){snprintf(t,sizeof t,"%d/3",w.stage+1);c.text(44,5,t,Mini,white,32);}
 if(s.mode==Zen)center(c,5,land[w.world],Mini,fog);
 else{clockLabel(t,s.totalTime+w.ticks);center(c,5,t);}
 gem(c,201,5,rgb(0x6be8ff));
 snprintf(t,sizeof t,"%u/%u",s.gems+w.diamonds,s.possible+w.total);
 c.text(233,5,t,Mini,white,26,2);
}
static void playfield(Scene& c,const Session& s){
 Point p={255,255,0};
 if(s.mode==TimeTrial)p=s.best.at(s.totalTime+s.w.ticks,s.stage);
 board(c,s.w,s.data.skin,p.x,p.y,p.depth);
 hud(c,s);
}
static void grip(Scene& c,const Session& s,unsigned age){
 center(c,16,s.page==Grip?"Set your grip":"Hold steady",Bold);
 const int y=58;int progress=s.page==Grip?0:std::min(360u,unsigned(s.tilt.quiet)*360/540000);
 c.dot(120,y,26,edge);c.dot(120,y,24,shadow);c.dot(120,y,18,navy);
 c.arc(120,y,26,3,0,progress,mint);
 int k=full?int(lroundf(sinf(age*.006f)*2)):0;
 for(int i:{-1,1}){
  c.box(120+i*40-4,y,9,1,fog);c.box(120+i*(49+k)-1,y-2,3,5,mint,1);
 }
 orb(c,120,y,13,s.data.skin,age/6);
 center(c,98,s.page==Grip?"Hold at your playing angle":s.tilt.up.z<.28f?"Tip the screen toward the ceiling":"Keep still until the ring fills",Mini,fog);
 footer(c,s.page==Grip?"Enter = Calibrate    K = Keys":"Esc = Back    K = Keys");
}
static void celebration(Scene& c,unsigned age){
 if(!full||age>=1700)return;
 for(int i=0;i<18;i++){
  unsigned t=(age+i*73)%1700;
  int x=14+i*12+int(6*sinf(t*.006f+i)),y=int(t*135/1700);
  c.box(x,y,1+(i%3),3,hue[i%7],1);
 }
}
}
void draw(ui::Scene& c,uint32_t now){
 c.bg=ink;
 if(!live){center(c,66,"Marble",Hero);return;}
 const auto& s=*live;
 if(stopped)now=s.last;
 unsigned t=now-s.at,phase=full?(now/11)&255:0;
 char b[68],a[24],other[24];
 int dx=slide(s,t);
 switch(s.page){
 case Loading:case ReadProblem:
  if(s.page==Loading){
   orb(c,120,55,15,0,phase);
   c.arc(120,55,22,2,full?(t/2)%360:0,220,gold);
   center(c,96,"Marble",Nav);
  }else{
   center(c,35,"Save unavailable",Bold);center(c,68,"Check storage or play as a guest",Mini,fog);
   footer(c,"Enter = Retry    S = Guest");
  }
  break;
 case Title:{
  c.sprite(0,0,cabinet);c.sprite(120,0,cabinet,true);
  int x=int(std::clamp(-s.tilt.up.x*13,-5.f,5.f)),y=int(std::clamp(s.tilt.up.y*10,-4.f,4.f));
  if(!full)x=y=0;
  orb(c,120+x,33+y,13,s.data.skin,phase);
  c.sprite((240-inlay.w)/2,60,inlay);
  c.box(74,104,92,18,shadow,9);center(c,113,"Enter to start",Nav,gold);
  break;}
 case Choose:{
  snprintf(a,sizeof a,"%02d / %02d",int(s.menu)+1,MenuCount);
  mast(c,"Marble",s.guest?"Guest":a);
  badge(c,120+dx,47,s.menu,phase);arrows(c,57);
  center(c,80,menu[s.menu],Bold,white,120+dx);
  if(s.menu==Endless&&s.data.streak){
   snprintf(b,sizeof b,"Best run   %u cleared",s.data.streak);center(c,99,b,Mini,fog);
  }else center(c,99,desc[s.menu],Mini,fog);
  footer(c,"Left/Right = Browse    Enter = Open");break;}
 case Levels:{
  int l=s.level,theme=l/10;
  snprintf(a,sizeof a,"%d / 70",l+1);
  mast(c,menu[s.mode],a);arrows(c,64);
  center(c,36,land[theme],Nav,hue[theme],120+dx);
  snprintf(b,sizeof b,"%d-%d   %s",theme+1,l%10+1,courseName(l));
  center(c,56,b,Bold,white,120+dx,194);
  if(l>lastUnlocked(s.data))center(c,80,"Locked",Nav,fog);
  else {
   for(int i=0;i<3;++i)medal(c,104+i*16,75,s.data.marks[l]&(1<<i),5);
   if(s.data.best[l]){clockLabel(a,s.data.best[l]);snprintf(b,sizeof b,"Adventure best  %s",a);center(c,97,b,Mini,fog);}
   else center(c,96,"Up / Down changes world",Mini,fog);
  }
  footer(c,"Left/Right = Course    Enter = Open");break;}
 case Customize:{
  unsigned score=medals(s.data);
  snprintf(a,sizeof a,"%u / 210",score);
  mast(c,"Marbles",a);arrows(c,58);
  orb(c,120+dx,49,20,s.skin,phase);center(c,82,skins[s.skin],Bold);
  bool locked=score<unsigned(goals[s.skin]);
  if(locked)snprintf(b,sizeof b,"Earn %u more medals",unsigned(goals[s.skin])-score);
  else strcpy(b,s.skin==s.data.skin?"Equipped":"Available");
  center(c,99,b,Mini,locked?fog:mint);
  footer(c,locked?"Left/Right = Browse    Esc = Back":"Left/Right = Browse    Enter = Use");break;}
 case Code:{
  mast(c,"Course code","6 digits");center(c,40,"Enter a shared course",Nav);
  snprintf(b,sizeof b,"%06u",s.code);
  for(int i=0;i<6;i++){
   int x=34+i*29;c.surface(x,56,27,33,5,navy,shadow,i==s.digits?gold:edge);
   char ch[]={i<s.digits?b[6-s.digits+i]:'-',0};
   center(c,72,ch,Hero,i<s.digits?white:dim,x+13);
  }
  footer(c,"Del = Erase    Enter = Open");break;}
 case Options:
  mast(c,"Options","Marble");
  for(int i=0;i<2;i++){
   int y=43+33*i;
   c.surface(13,y-14,214,29,6,navy,ink,i==s.cursor?gold:edge);
   c.text(25,y,i?"Steering":"Music",Nav,i==s.cursor?gold:white);
   c.text(215,y,i?(s.keys?"Arrow keys":"Tilt"):(s.data.music?"On":"Off"),Nav,white,112,2);
  }
  footer(c,"Enter = Change    Esc = Back");break;
 case Preview:case NextStage:{
  bool authored=s.mode==Adventure||s.mode==TimeTrial;
  if(authored)snprintf(a,sizeof a,"%d-%d",s.level/10+1,s.level%10+1);
  else if(s.mode==Zen)strcpy(a,"Zen");
  else snprintf(a,sizeof a,"%06u",s.seed);
  mast(c,land[s.level/10],a);
  if(s.page==NextStage)snprintf(b,sizeof b,"Chamber %d of 3",s.stage+1);
  else if(authored)snprintf(b,sizeof b,"%s",courseName(s.level));
  else snprintf(b,sizeof b,"%s",s.custom?"Shared course":menu[s.mode]);
  center(c,42,b,Bold);
  if(authored)center(c,64,hint(s.level),Mini,hue[s.level/10]);
  else if(s.generated)center(c,64,s.mode==Zen?"Roll to the gold cup at your pace":s.w.locked?"Touch the switch to open the gate":"Roll to the gold cup",Mini,hue[s.level/10]);
  if(!s.generated||s.submitted)strcpy(b,"Preparing course");
  else if(s.mode==TimeTrial&&s.best.count){clockLabel(a,s.best.time);snprintf(b,sizeof b,"Ghost   %s",a);}
  else if(s.mode==Daily&&!s.custom&&s.data.dailyDate==s.day){clockLabel(a,s.data.dailyBest);snprintf(b,sizeof b,"Best today   %s",a);}
  else if(s.mode==Endless)snprintf(b,sizeof b,"Course %u     Falls   %u / 3",s.chain+1,s.falls);
  else if(!authored)strcpy(b,s.mode==Zen?"No timer or hazards":"Blue gems are optional");
  else {clockLabel(a,s.w.par);snprintf(b,sizeof b,"%s   %s",s.w.stages==3?"Chamber par":"Par",a);}
  center(c,91,b,Mini,fog);
  footer(c,s.keys?"Enter = Play    K = Tilt":"Enter = Play    K = Keys");
  break;}
 case Align:case Grip:grip(c,s,t);break;
 case Run:case Countdown:
  playfield(c,s);
  if(s.page==Countdown){
   c.surface(76,49,88,37,12,navy,shadow,gold);
   center(c,67,t<520?"Ready":"Roll!",Bold,t<520?white:mint);
  }
  break;
 case Pause:{
  mast(c,"Paused",s.keys?"Keys":"Tilt");
  const char* opts[]={"Resume","Restart","Recenter",s.data.music?"Music on":"Music off","Exit course"};
  for(int j=-1;j<=1;j++){
   int y=65+26*j;
   if(!j)c.surface(27,y-13,186,27,9,navy,ink,edge);
   center(c,y,opts[(s.cursor+5+j)%5],j?Nav:Bold,j?fog:gold);
  }
  footer(c,"Enter = Select    Esc = Leave");break;}
 case Retry:
  center(c,39,"Restart?",Hero);center(c,75,s.mode==Endless?"This resets your streak.":"Start the course from the beginning.",Mini,fog);
  footer(c,"Enter = Restart    Esc = Back");break;
 case Results:{
  bool finale=s.mode==Adventure&&s.level==69;
  bool campaign=s.mode==Adventure;
  if(!s.out)celebration(c,t);
  center(c,18,s.out?"Run over":finale?"All 70 cleared!":s.record?"New best!":"Course clear",Bold,gold);
  if(campaign){
   unsigned earned=1|(s.gems==s.possible?2:0)|(s.totalTime<=s.par?4:0);
   for(int i=0;i<3;i++){
    bool win=earned&(1<<i);int x=52+i*68;
    medal(c,x,48,win,8);center(c,69,i==0?"Clear":i==1?"Gems":"Par",Mini,win?white:fog,x);
   }
   clockLabel(a,s.totalTime);clockLabel(other,s.par);
   snprintf(b,sizeof b,"%s     Par  %s",a,other);
   for(int i=1;i<10;i++)if(s.unlockAt<unsigned(goals[i])&&medals(s.data)>=unsigned(goals[i])){
    snprintf(b,sizeof b,"%s marble unlocked",skins[i]);break;
   }
   center(c,92,b,Nav,mint);
  }else{
   if(s.mode==Endless)snprintf(a,sizeof a,"%u cleared",s.chain);
   else if(s.mode==Zen)strcpy(a,"Zen");
   else clockLabel(a,s.totalTime);
   center(c,53,a,Hero);
   if(s.mode==Endless||s.mode==Daily)snprintf(b,sizeof b,"Course code   %06u",s.seed);
   else if(s.mode==TimeTrial&&s.previous&&s.previous!=UINT32_MAX){clockLabel(other,s.previous);snprintf(b,sizeof b,"Previous   %s",other);}
   else snprintf(b,sizeof b,"Gems   %u / %u",s.gems,s.possible);
   center(c,90,b,Nav,mint);
  }
  footer(c,s.submitted?"Saving":s.out||s.mode==TimeTrial||s.mode==Daily?"Enter = Retry    Esc = Back":finale?"Enter = Menu    Esc = Back":"Enter = Next    Esc = Back");break;}
 }
 if(s.failed&&s.read){
  c.surface(6,35,228,65,9,navy,shadow,gold);
  center(c,54,"Storage unavailable",Nav);c.keys(120,79,"Enter = Retry    S = Guest",gold,white);
 }else if(s.note){
  c.surface(8,84,224,26,7,shadow,ink,edge);center(c,97,s.note,Mini,gold);
 }
}
