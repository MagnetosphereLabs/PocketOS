namespace home_detail {
#include "NimHomeArt.inc"
#include "NimFoodArt.inc"
enum Page { Den,HowMany,Pick,Guide,Stroke,Supper,CallPet,Rock,Desk,Portrait,Outside,
            Toy,Ribbon,Care,Box,Out,Roster,SetBench,Climate,Pantry,Shop };
enum Activity { Resting=27,Sunbeam,Butterfly,Duet,Cuddle,Grass };
struct Product {const char*title;uint8_t price;};
static constexpr Product shelf[]={
 {"Felt ball",0},{"Desk bell",6},{"Feather wand",7},{"Toy mouse",8},{"Pinwheel",5},
 {"Bubbles",4},{"Bongo",9},{"Spool",6},{"Cushion",8},{"Train",12},{"Hoop",8},
 {"Puzzle box",10},{"Sun scarf",6},{"Leaf clip",4},{"Trout",2},{"Stew",2},
 {"Seed mix",2},{"Berries",2},{"Remedy",3},{"Chime bars",11},{"Spring frog",7},
 {"Glow globe",12},{"Spinning top",5},{"Rocket pad",14},{"Duck parade",9},
 {"Kite reel",8},{"Bowling set",16},
 {"Salmon",3},{"Roast chicken",3},{"Rice bowl",1},{"Pumpkin",2},
 {"Apple slices",1},{"Sweet potato",2},{"Peas",1},{"Carrots",1}
};

static constexpr int products=27, marketSize=sizeof(shelf)/sizeof(shelf[0]);
static constexpr uint8_t meals[]={14,15,16,17,27,28,29,30,31,32,33,34};
static_assert(marketSize==35 && sizeof(meals)==12,"meal and art order");
static bool foodId(int id){return (id>=14&&id<=17)||(id>=products&&id<marketSize);}
static bool owned(const Save& d,int id){return id>=0&&id<products&&(d.toys&(1u<<id));}
template<class S> static auto& stock(S& d,int id){
 return id>=products?d.extraMeals[id-products]:d.home.pantry[id-14];
}

static int neighbor(int id,int step){
 if(step==1)return id==17?27:id==34?18:id==26?0:id+1;
 if(step==-1)return id==27?17:id==18?34:id==0?26:id-1;
 return id;
}
static constexpr uint8_t enjoys[]={14,15,14,15,15,15,15,14,15,17,14,17,16,14,17,17,15,14};
static constexpr uint8_t dislikes[]={16,17,16,16,16,16,16,16,16,16,16,16,15,16,15,15,16,16};
static constexpr uint8_t alsoLikes[]={27,28,27,28,30,32,28,27,28,31,32,31,33,29,33,34,30,29};
static bool favoriteMeal(int pet,int id){return id==enjoys[pet]||id==alsoLikes[pet];}
static constexpr const char* families[]={"Cats","Dogs","Wolves","Foxes","Birds","Dragons"};
static constexpr uint64_t clearedAll=(uint64_t(1)<<40)-1;
static const Color ink=rgb(0x122f3b),paper=rgb(0xfff7dd),gold=rgb(0xffcf58),sea=rgb(0x186458),red=rgb(0x883b40);
static bool isToy(int i){return (i>=0&&i<12)||(i>=19&&i<products);}
static int ordinal(int i){return i<12?i:i-7;}
static void inc(uint8_t& x){if(x<255)++x;}
static int clamp(int x,int low,int high){return x<low?low:x>high?high:x;}
static int delta(int key){return key==Up||key==Left?-1:key==Down||key==Right?1:0;}
static int num(const Save& d,int page){
 switch(page){
 case HowMany:case SetBench:case Climate:return 2;
 case Box:return 1+__builtin_popcount(d.toys&0x07f80fffU);
 case Pantry:return 1+int(sizeof(meals));
 case Roster:return d.count<5 && d.cleared==clearedAll?5:4;
 case Shop:return marketSize;
 default:return 4;
 }
}
static int idAt(const Save& d,int page,int i){
 if(page==Box){
  for(int j=0;j<products;++j)if(isToy(j) && (d.toys&(1u<<j)) && !i--)return j;
  return -1;
 }

 if(page==Pantry&&i)for(bool present:{true,false})for(int id:meals)
  if((stock(d,id)>0)==present&&!--i)return id;
 return 0;
}
static int pantrySlot(const Save& d,int id){
 for(int j=1;j<num(d,Pantry);++j)if(idAt(d,Pantry,j)==id)return j;
 return 0;
}
static const char* label(const Save& d,int page,int i){
 constexpr const char* labels[][5]={
  {"Care","Play","Outing","Home"},
  {"Feed","Pet","Rock","Treat"},{},
  {"Meadow","Race","Orchard","Caves"},
  {"Market","Move","Season","Title","Adopt"},
  {"Bench left","Bench right"},{"North","South"}};
 if(page==HowMany)return i?"Two pets":"One pet";
 if(page==Box){const int id=idAt(d,page,i);return id<0?"Training":shelf[id].title;}
 if(page==Pantry)return i?shelf[idAt(d,page,i)].title:"House meal";
 return labels[page-Ribbon][i];
}
static int favorite(const HomeSave& d,int slot){
 int best=0,id=-1;
 for(int i=0;i<20;++i)if(d.tastes[slot][i]>best){best=d.tastes[slot][i];id=i<12?i:i+7;}
 return id;
}
static int bond(int a,int b){

 return a>b?a*(a-1)/2+b:b*(b-1)/2+a;
}
static int random(HomeState& h,int max){
 h.rng=h.rng*1664525u+1013904223u;
 return int(((h.rng>>16)*unsigned(max))>>16);
}
static int enthusiasm(const Save& d,int who,int n){
 int id=d.ids[who],i=ordinal(n);
 uint32_t a=d.seed^(unsigned(id+1)*0x9e3779b9u)^(unsigned(n+1)*0xd1b54a35u);
 a=(a^(a>>16))*0x7feb352du;
 int score=int((a>>24)&31);
 if(n<products)score+=clamp(d.home.tastes[who][i]*11,0,46);
 if(id/3==4 && (n==6||n==1||n==19||n==4))score+=17;
 if(id/3==3 && (n==25||n==20))score+=11;
 if(id/3==5 && (n==21||n==23))score+=15;
 if(id/3==0 && (n==22||n==2||n==3))score+=13;
 if((id/3==1||id/3==2)&&(n==0||n==24||n==26))score+=12;
 return score;
}
static bool band(int n){return n==1||n==6||n==19;}
static bool rolls(int n){return n==0||n==7||n==3||n==9||n==22||n==24;}
static int group(int n){return band(n)?0:rolls(n)||n==26?1:n==2||n==4||n==25?2:n==5||n==21||n==23?3:4;}
static void plan(State& s,bool fresh){
 auto& d=s.d;auto& h=s.home;auto& a=d.home;
 const bool manual=h.page==Toy, outside=h.page==Outside,night=s.hour<6||s.hour>=22;
 int lead=d.focus,obj=h.toy,high=-10000,link=-1;

 const bool reply=!fresh && h.nextToy>=0;
 if(reply){lead=h.partner;obj=h.nextToy;}
 else if(!manual){
  for(int j=0;j<d.count;++j)for(int n=0;n<=Grass;++n){
   if(n<products && (!isToy(n)||!owned(d,n)))continue;
   if((n==Grass&&!outside)||(n==Cuddle&&d.count<2))continue;
   int score=enthusiasm(d,j,n)+random(h,36)+39/(1+a.history[ordinal(n)]);
   if(n==Resting)score+=night?60:0;
   if(n==Grass)score+=fresh?220:32;
   if(n==Sunbeam && s.hour>=7&&s.hour<13)score+=29;
   if(n==Cuddle && s.hour>=19)score+=22;
   if(n==Butterfly && outside)score+=26;
   if(n==21&&night)score+=25;
   if((band(n)||n==23||n==26)&&night)score-=27;
   if(j==h.actor)score-=21;
   for(int l=0;l<4;++l)if(a.recent[l]==n+1)score-=142-l*33;
   if(score>high){high=score;lead=j;obj=n;}
  }
  if(fresh&&h.page==Den&&a.visits[s.phase]>=3){
   const int fav=favorite(a,d.focus);
   if(fav>=0&&d.toys&(1u<<fav)&&a.recent[0]!=fav+1){lead=d.focus;obj=fav;}
  }
 }
 int partner=lead;
 high=-1000;
 for(int j=0;j<d.count;++j)if(j!=lead){
  int score=enthusiasm(d,j,obj)+random(h,27)+clamp(a.bond[bond(lead,j)]*3,0,21);
  if(j==h.partner)score-=23;
  if(score>high){high=score;partner=j;}
 }
 if(!manual&&!reply&&partner!=lead&&obj<products){
  int threshold=31+random(h,48)-clamp(a.bond[bond(lead,partner)],0,15);
  for(int j=0;j<products;j++)if(j!=obj&&isToy(j)&&(d.toys&(1u<<j))&&j+1!=a.recent[0]){
   bool alternate=band(obj)&&(j==7||j==0);
   if(!alternate&&group(obj)!=group(j))continue;
   int score=enthusiasm(d,partner,j)+random(h,20)+(alternate&&night?25:0);
   if(score>threshold){link=j;threshold=score;}
  }
 }
 h.previous=fresh?-1:h.toy;h.actor=lead;h.partner=partner;h.nextToy=link;h.toy=obj;
 h.variation=random(h,4);h.press=-10000;h.impulse=-10000;h.passStart=-1;h.sceneAge=0;
}
static void finish(State& s,bool manual){
 auto& h=s.home;auto& a=s.d.home;
 if(h.actor!=h.partner&&(band(h.toy)||rolls(h.toy)||h.toy==Cuddle))inc(a.bond[bond(h.actor,h.partner)]);
 if(manual)inc(a.tastes[h.actor][ordinal(h.toy)]);
 for(int i=3;i;--i)a.recent[i]=a.recent[i-1];
 a.recent[0]=h.toy+1;inc(a.history[ordinal(h.toy)]);
}
static void visit(State& s,int page,int item=0){
 auto& h=s.home;
 if(page==Shop)h.returnPage=h.page==Pantry?Pantry:Roster;
 h.page=page;h.item=item;h.timer=0;h.idle=0;h.selection=0;
 if(page==Den||page==Toy||page==Outside)plan(s,true);
 if(page==Rock){h.direction=840;h.passStart=0;h.sceneAge=0;}
 if(page==Desk)h.press=-3000;
}
static void pat(State& s,int dest){
 s.home.returnPage=dest;
 visit(s,Stroke);
}
static void medicate(State& s){
 if(!s.d.home.meds){visit(s,Shop,18);return;}
 --s.d.home.meds;s.d.home.recovery=0;
 pat(s,Den);notice(s,"Resting after medicine");save(s);
}
static void trade(State& s){
 auto& d=s.d;auto& a=d.home;int i=s.home.item;
 if(owned(d,i)){notice(s,"Already at home");fx(Refuse);return;}
 if(i==12||i==13){
  const int wearable=i-11;
  if(a.closet&(1u<<(i-12))){
   a.wear[d.focus]=a.wear[d.focus]==wearable?0:wearable;
   notice(s,a.wear[d.focus]?"Putting it on":"Putting it away");fx(Rustle);save(s);return;
  }
 }
 if(d.coins<shelf[i].price){
  fx(Refuse);
  if(i==18&&a.recovery==2){visit(s,Care);notice(s,"Feed and pet for 3 coins");}
  else notice(s,"Earn coins with care or play");
  return;
 }
 if((i==18&&a.meds==255)||(foodId(i)&&stock(d,i)==255)){
  notice(s,"Pantry full");fx(Refuse);return;
 }
 d.coins-=shelf[i].price;
 if(isToy(i))d.toys|=1u<<i;
 else if(i<14){a.closet|=1u<<(i-12);a.wear[d.focus]=i-11;}
 else if(i==18){
  ++a.meds;
  if(a.recovery==2){medicate(s);fx(Chime);return;}
 }
 else {
  ++stock(d,i);
  if(s.home.returnPage==Pantry)visit(s,Pantry,pantrySlot(d,i));
 }
 char text[42];snprintf(text,sizeof(text),"Bought %s",shelf[i].title);
 notice(s,s.home.page==Pantry?"Bought!":text);fx(Purchase);save(s);
}
static void greet(State& s) {
 auto& d=s.d;
 if(s.away>=30)d.home.recovery=2;
 else if(s.away>=7 && d.home.recovery<2)d.home.recovery=1;
 s.away=0;
 const uint16_t day=uint16_t(d.stamp/86400u);
 if(d.home.visitsDay!=day){inc(d.home.visits[s.phase]);d.home.visitsDay=day;}
 visit(s,d.taught?Den:Guide);
}
static void begin(State& s,int entry) {
 auto& h=s.home;auto& d=s.d;
 h=HomeState{};h.pending=h.actor=h.partner=-1;h.rng=d.seed^s.t^d.stamp;
 d.toys|=1;music(Quiet);
 if(!d.count || entry==Select){visit(s,HowMany);return;}
 switch(entry){
 case Room:greet(s);break;
 case Bar:visit(s,Ribbon);break;
 case Lesson:visit(s,Guide);break;
 case Outing:visit(s,Out);break;
 case Meadow:visit(s,Outside);break;
 case Market:visit(s,Shop);break;
 case Train:visit(s,Box,num(d,Box)-1);break;
 case Adopt:if(d.count<5&&d.cleared==clearedAll){visit(s,Pick);break;}

 default:visit(s,Den);break;
 }
}
static void welcome(State& s) {
 auto& d=s.d;auto& h=s.home;int id=h.item;
 if(!d.count){
  if(h.count==2&&h.pending==-1){h.pending=id;h.item=(id+3)%18;return;}
  if(id==h.pending){notice(s,"Already picked");return;}
  d.focus=0;if(h.pending>=0)d.ids[d.count++]=h.pending;
  d.ids[d.count++]=id;d.age=1;
  greet(s);save(s);fx(AdoptCue);return;
 }
 if(d.count>=5||d.cleared!=clearedAll)return;
 for(int i=0;i<d.count;++i)if(id==d.ids[i]){notice(s,"Already at home");return;}
 d.focus=d.count;d.ids[d.count++]=id;visit(s,Den);
 char buf[34];snprintf(buf,sizeof(buf),"Welcome, %s!",name(id));
 notice(s,buf);save(s);fx(AdoptCue);
}
static void back(State& s) {
 auto& h=s.home;
 switch(h.page){
 case Den:case HowMany:change(s,Title);break;
 case Pick:h.pending=-1;if(s.d.count)visit(s,Roster,4);else visit(s,HowMany,h.count-1);break;
 case Guide:h.lesson=0;s.d.taught=true;visit(s,Den);save(s);break;
 case Shop:
  if(h.returnPage==Pantry)visit(s,Pantry,pantrySlot(s.d,h.item));
  else visit(s,Roster);
  break;
 case SetBench:case Climate:visit(s,Roster,h.page==SetBench?1:2);break;
 case Pantry:visit(s,Care);break;
 case Care:case Box:case Out:case Roster:visit(s,Ribbon,h.page-Care);break;
 case Toy:visit(s,Box,h.item);break;
 case Stroke:if(h.returnPage==Guide)visit(s,Guide);else visit(s,Care,1);break;
 case Supper:visit(s,Care);break;
 case Rock:visit(s,Care,2);break;
 default:visit(s,Den);break;
 }
}
static void liveToy(State& s,int key);
static void key(State& s,int key){
 auto& d=s.d;auto& h=s.home;auto& a=d.home;int i=h.item,step=delta(key);
 h.idle=0;
 if(key==Back){back(s);return;}
 if(h.page==Desk){
  if(key==Up||key==Down){volume(key==Up?1:-1);h.press=h.timer;}
  else visit(s,Den);
  return;
 }
 if(h.page==Guide){
  if(!h.lesson&&key=='p'){h.lesson=1;pat(s,Guide);return;}
  if(key==Ok){if(++h.lesson==3)back(s);else visit(s,Guide);}
  return;
 }
 if(h.page==Pick){
  if(key==Ok)welcome(s);
  if(key==Right||key==Left)h.item=(i+18+3*step)%18;
  else if(step)h.item=i/3*3+(i%3+step+3)%3;
  if(step)h.selection=h.timer;
  return;
 }
 if(h.page==Den||h.page==Outside){
  if(key=='p')pat(s,Den);
  else if(key=='h'){h.lesson=0;visit(s,Guide);}
  else if(key==Up)visit(s,Portrait);
  else if(key==Left||key==Right)d.focus=(d.focus+d.count+step)%d.count;
  else if(key==' ')visit(s,CallPet);
  else if(key==Ok){
   if(a.recovery==2)medicate(s);
   else if(a.recovery==1)visit(s,Care);
   else visit(s,Ribbon);
  }
  return;
 }
 if(h.page==Portrait){if(key==Left||key==Right){h.item=(i+3+step)%3;h.selection=h.timer;}return;}
 if(h.page==Toy){liveToy(s,key);return;}
 if(h.page==Rock){
  if(key==Up||key==Down){

   h.direction=clamp(h.direction+step*840,-1020,1020);
  }
  return;
 }
 if(h.page!=HowMany&&h.page<Ribbon)return;
 if(step){
  int count=num(d,h.page);
  h.item=h.page==Shop?neighbor(i,step):(i+count+step)%count;h.selection=h.timer;return;
 }
 if(key!=Ok)return;
 switch(h.page){
 case HowMany:h.count=i+1;visit(s,Pick);break;
 case Ribbon:visit(s,Care+i);break;
 case Care:
  if(!i)visit(s,Pantry);
  else if(i==1)pat(s,Den);
  else if(i==2)visit(s,Rock);
  else if(a.recovery!=2)notice(s,"Feeling well");
  else medicate(s);
  break;
 case Pantry:{
  int id=idAt(d,Pantry,i);
  if(id&&!stock(d,id)){visit(s,Shop,id);break;}
  if(id==dislikes[s.pet()]){notice(s,"No thanks");fx(Refuse);break;}
  visit(s,Supper,id);break;
 }
 case Out:
  if(a.recovery==2){notice(s,"A remedy first");break;}
  if(!i)visit(s,Outside);
  else if(i==3)change(s,Adventure,Caves);
  else change(s,Play,i==1?Race:Orchard);
  break;
 case Roster:
  if(i==4){visit(s,Pick);break;}
  if(i==3){change(s,Title);break;}
  if(i==0)visit(s,Shop);
  else if(i==1)visit(s,SetBench,a.layout);
  else visit(s,Climate,d.south);
  break;
 case Climate:
  if(bool(i)!=d.south){d.south=i;s.season=(s.season+2)%4;}
  save(s);visit(s,Den);break;
 case SetBench:a.layout=i;save(s);visit(s,Den);break;
 case Shop:trade(s);break;
 case Box:
  h.toy=idAt(d,Box,i);
  if(h.toy<0)change(s,Play,Train);else visit(s,Toy,i);
  break;
 }
}
static void settle(State& s){
 auto& h=s.home;auto& d=s.d;auto& a=d.home;int pay=0,dest=Den;
 if(h.page==Supper){
  if(foodId(h.item)&&stock(d,h.item))--stock(d,h.item);
  if(favoriteMeal(s.pet(),h.item)){d.bonus=true;a.bonusPet=s.pet();}
  if(!a.fed)pay=2;
  a.fed=true;a.supply=3;
  if(a.recovery==1)a.recovery=0;
 }else if(h.page==Stroke){
  if(!a.settled)pay=1;
  a.settled=true;if(a.recovery==1)a.recovery=0;dest=h.returnPage;
 }else if(h.page==Toy){finish(s,true);pay=1;}
 if(pay){d.coins+=pay;if(dest!=Guide)notice(s,pay==2?"+2 coins":"+1 coin");}
 visit(s,dest);save(s);
}

static void pulse(State& s,int dt);
static void advance(State& s,int dt){
 auto& h=s.home;if(dt<=0)return;
 h.timer+=dt;h.idle+=dt;h.sceneAge+=dt;
 if(h.page==Den && s.powered && h.idle>=60000){visit(s,Desk);return;}
 if(h.page==Desk && !s.powered){visit(s,Den);return;}
 if(h.page==Rock){

  h.sceneAge=clamp(h.sceneAge,0,128);
  while(h.sceneAge>=16){
   h.sceneAge-=16;
   h.direction-=h.passStart/686;
   h.passStart+=h.direction;
   if(h.passStart>24576||h.passStart< -24576){h.passStart=clamp(h.passStart,-24576,24576);h.direction=-h.direction/3;}
   h.direction=h.direction*1019/1024;
  }
  return;
 }
 if(h.page==Den||h.page==Outside||h.page==Toy){
  if(h.page==Toy||!s.d.home.recovery)pulse(s,dt);
  if(h.page!=Toy && h.sceneAge>=7800){
   if(!s.d.home.recovery)finish(s,false);
   plan(s,false);
  }
 }

 auto crossed=[&](int when){return h.timer>=when&&h.timer-dt<when;};
 if(h.page==Supper){
  const bool crisp=!h.item||h.item==16||h.item==31||h.item==34;
  const bool wet=h.item==15;
  if(crossed(970))fx(crisp?CrunchOne:wet?Sip:Nibble);
  if(crossed(2290))fx(crisp?CrunchTwo:Munch);
  if(crossed(3610))fx(crisp?CrunchEnd:wet?Sip:Nibble);
 }
 if(h.page==Stroke){
  const int family=s.pet()/3;
  if(crossed(545))fx(family==4?SoftTrill:family==0||family==5?SoftBrush:HappyHuff);
  if(crossed(1490))fx(family==1||family==2?HappyHuff:SoftTrill);
 }
 if((h.page==Supper&&h.timer>5400)||(h.page==Stroke&&h.timer>3450)||
    (h.page==CallPet&&h.timer>2400)||(h.page==Toy&&h.timer>6600))settle(s);
}
#include "NimLife.inc"
static void panel(Scene& c,int x,int y,int w,int h){
 c.box(x,y,w,h+2,ink,7);c.box(x+1,y+1,w-2,h-2,paper,6);
}
static void letter(Scene& c,const char* msg,int x,int y,int widthLimit,Color color,int align=0,Face f=Mini){
 if(width(msg,f)>widthLimit)f=Mini;
 c.text(x,y,msg,f,color,widthLimit,align);
}
static void row(Scene& c,const State& s){
 const auto& h=s.home;int n=num(s.d,h.page),dy=lerp(15,0,ease(h.timer,200));
 const int y=118+dy;
 if(h.page==Box||h.page==Pantry){
  char buf[42];int id=idAt(s.d,h.page,h.item);
  if(h.page==Pantry&&id&&stock(s.d,id))snprintf(buf,sizeof(buf),"<   %s  x %d   >",shelf[id].title,stock(s.d,id));
  else snprintf(buf,sizeof(buf),"<    %s    >",label(s.d,h.page,h.item));
  pill(c,buf,120,y,true);return;
 }
 panel(c,5,y-11,230,23);
 int size=224/n;
 for(int i=0;i<n;++i){
  int x=8+size*i;
  bool on=i==h.item;
  if(on)c.box(x,y-8,size-2,17,sea,5);
  const char* txt=label(s.d,h.page,i);
  letter(c,txt,x+(size-2)/2,y,size-4,on?paper:ink,1,n<=2?Nav:Mini);
 }
}
static void select(Scene& c,const State& s){
 auto& h=s.home;auto& d=s.d;
 int i=h.item,t=h.timer-h.selection,shift=lerp(4,0,ease(t,190));
 char buf[36];
 int n=d.count?d.count+1:h.pending<0?1:2;
 snprintf(buf,sizeof(buf),"Pet %d    /    < %s >",n,families[i/3]);
 panel(c,8,6,224,122);pill(c,buf,120,20);
 c.box(15,38,91,65,rgb(0xfae3b2),33);

 Pose pose=t<950?Front:t<1900?Angle:Side;
 pet(c,i,59+shift,93,pose,s.t%30000);
 for(int j=0;j<3;j++){
  bool on=i%3==j;int y=47+22*j;
  if(on)c.box(109,y-9,115,18,sea,5);
  letter(c,breed(i/3*3+j),166,y,110,on?paper:ink,1,Nav);
 }
 letter(c,"Up / Down = Browse     A = Choose",120,115,211,sea,1);
}
static void guide(Scene& c,const State& s){
 int i=s.home.lesson;char buf[38];
 if(!i)snprintf(buf,sizeof(buf),"Meet %s",name(s.pet()));
 panel(c,6,6,228,63);
 letter(c,!i?buf:i==1?"At home":"Make plans",16,19,157,sea,0,Nav);
 snprintf(buf,sizeof(buf),"%d / 3",i+1);letter(c,buf,224,19,52,red,2);
 snprintf(buf,sizeof(buf),"Press P to pet %s.",name(s.pet()));
 letter(c,!i?buf:i==1?"Up opens the profile.":"A opens Care, Play and Outing.",16,38,209,ink);
 letter(c,!i?"Space gets their attention.":i==1?(s.d.count>1?"Left / Right switches pets.":"H replays this guide."):"Find the market under Home.",16,55,209,ink);
 pet(c,s.pet(),119,123,Angle,s.t%30000,false,s.d.home.wear[s.d.focus],s.d.age);
 pill(c,"Esc = Skip",6,115,false,0);pill(c,i==2?"A = Finish":"A = Next",234,115,true,2);
}
static void shop(Scene& c,const State& s){
 auto& h=s.home;auto& d=s.d;auto& a=d.home;
 int i=h.item,t=s.t%60000;
 char buf[42];
 art(c,hMarket[0],0,0);
 int face=t%4600>1270&&t%4600<1400?3:(t/500)%2?(t/1000)%2?1:2:0;
 if(face)art(c,hKeeper[face-1],15,31);
 if(i==18&&a.recovery==2)pill(c,"Needs remedy",4,15,false,0);
 else if(foodId(i)||i==18){
  snprintf(buf,sizeof(buf),"Stock   %d",i==18?a.meds:stock(d,i));pill(c,buf,5,15,false,0);
 }
 int yPreview=116+lerp(5,0,ease(h.timer-h.selection,170));
 if(i==20)yPreview=127;
 if(i==4||i==10||i==25)yPreview=123;
 preview(c,i,53,yPreview,t);
 panel(c,101,5,135,123);
 letter(c,"Market",110,19,52,ink,0,Nav);
 snprintf(buf,sizeof(buf),"%lu c",(unsigned long)d.coins);
 letter(c,buf,227,19,63,red,2);
 for(int j=-1;j<=1;++j){
  int n=neighbor(i,j),y=61+j*22;
  if(!j)c.box(105,y-9,127,19,sea,4);
  letter(c,shelf[n].title,110,y,85,j?ink:paper);
  snprintf(buf,sizeof(buf),"%d",shelf[n].price);
  bool closet=n>=12&&n<=13&&(a.closet&(1u<<(n-12)));
  const char* price=owned(d,n)?"Own":closet?"Use":buf;
  letter(c,price,227,y,29,j?red:gold,2);
 }
 const char* action=i>=12&&i<=13&&(a.closet&(1u<<(i-12)))?"A = Wear / Remove":
                   owned(d,i)?"Already owned":"A = Buy    Esc = Back";
 letter(c,action,169,110,122,sea,1);
}
static void portrait(Scene& c,const State& s){
 int i=s.home.item,slot=s.d.focus,k=s.pet(),lv=s.level(k);
 char buf[44];
 pill(c,i==0?"< Front >":i==1?"< Angle >":"< Side >",50,23);
 pet(c,k,52,103,i==0?Front:i==1?Angle:Side,s.t%30000,false,s.d.home.wear[slot],s.d.age);
 panel(c,95,6,141,122);letter(c,name(k),104,21,60,sea,0,Nav);
 snprintf(buf,sizeof(buf),"Day %u",unsigned(s.d.age));letter(c,buf,228,21,62,ink,2);
 int a=s.d.training[k];int skills=(a&3)+(a>>2&3)+(a>>4&3);
 snprintf(buf,sizeof(buf),"Lv %d   /   %d HP",lv,5+(lv-1)/2+((a>>2&3)==3));
 pill(c,buf,50,121,true);
 int f=favorite(s.d.home,slot);
 for(int j=0;j<4;++j){
  int y=47+20*j;
  const char* left[]={"Food","Toy","Training","Coins"};
  if(j==2)snprintf(buf,sizeof(buf),"%d / 9",skills);
  if(j==3)snprintf(buf,sizeof(buf),"%lu",(unsigned long)s.d.coins);
  const char* value=!j?shelf[enjoys[k]].title:j==1?(f<0?"Unknown":shelf[f].title):buf;
  letter(c,left[j],104,y,49,ink);letter(c,value,228,y,75,sea,2);
 }
}
static void stroke(Scene& c,const State& s){
 int t=s.home.timer;
 auto k=s.pet();
 bool bird=k/3==4;
 int lift=lerp(66,0,ease(t-120,530)-ease(t-2820,500));
 int x=bird?124:134,y=bird?52:44;
 int q=sine(t-400,2000,10);
 int touch=t>515&&t<2910;
 int bob=touch?arc((t+700)%1040,1040,3):0;
 pet(c,k,112,123-bob,touch?Happy:Angle,t,false,s.d.home.wear[s.d.focus],30,2);
 if(lift<60)art(c,hHand[0],x-14-q*q/10+lift/2,y-68-lift-bob);
 if(touch&&t>910)heart(c,65,43-sine(t-750,1760,3));
}
static void meal(Scene& c,const State& s){
 auto& h=s.home;int t=h.timer,food=h.item?h.item-13:0,id=s.pet();
 int action=std::max(0,t-350),i=std::min(3,action/1320),a=action%1320;
 int bites=i+(a>=620&&i<3);

 int x=101,y=115,bx=x+(id==13?15:id/3==4?23:21);
 if(h.item>=products)art(c,hServing[4*(h.item-products)+bites],bx-16,y-16);
 else art(c,hBowl[4*food+bites],bx-16,y-16);
 int step=clamp(a-120,0,799);
 if(a>920)step=clamp(799-(a-920)*3,0,799);
 pet(c,id,x,y,i==3?Happy:Eat,step,false,s.d.home.wear[s.d.focus]);
 if(a>590&&a<780&&i<3){
  int off=4+(a-590)/44;
  c.dot(bx+off,y-11-arc(a-590,190,4),1,gold);
  c.dot(bx-off,y-11-arc(a-590,190,4),1,gold);
 }
 art(c,hRim[0],bx-16,y-16);
 if(i>=3)heart(c,x+10,64-(t-4310)/120);
}
static void hammock(Scene& c,const State& s){
 const auto& h=s.home;int i=6+clamp((h.passStart+(h.passStart>=0?2048:-2048))/4096,-6,6);
 static constexpr int ground[]={92,92,91,91,91,90,89,88,87,86,85,84,82};
 art(c,hStand[0],0,0);art(c,hammockFar[i],36,44);art(c,hammockFar[i],120,44,true);
 pet(c,s.pet(),120,ground[i],Sleep,s.t%24000,false,s.d.home.wear[s.d.focus]);
 art(c,hammockNear[i],60,54);art(c,hammockNear[i],120,54,true);
 pill(c,"Up / Down = Rock    Esc = Back",120,15);
}
static void tableau(Scene& c,const State& s){
 auto& h=s.home;auto& d=s.d;auto& a=d.home;
 int t=s.t%120000;
 if(a.recovery&&h.page!=Toy){
  bool ill=a.recovery==2;
  pet(c,s.pet(),105,115+(ill?sine(t,470,1):0),Sad,t,false,a.wear[d.focus],d.age);
  pill(c,ill?a.meds?"Feeling ill    A = Treat":"Feeling ill    A = Remedy shop":"Missed you    A = Care",120,16);
  if(ill)for(int i=0;i<3;++i){
   int j=(t+300*i)%1300;glint(c,122+sine(j,1220,8),78-j/58,2,rgb(0xaccfee));
  }
  return;
 }
 dance(c,s);
 if(h.page==Toy){
  const char* actions[]={"Space = Chime","Space = Pop","Space = Sparkle","Space = Spin","Space = Boost","Space = Squeak","Space = Tug","Space = Bowl"};
  pill(c,h.toy>=19?actions[h.toy-19]:h.toy==0?"< > = Pass":"A = Again",6,15,false,0);
  pill(c,h.toy==0?"A = Again":"Esc = Back",234,15,false,2);
 }else if(h.page==Outside)pill(c,"Esc = Home",5,15,false,0);
 else {
  pill(c,"A = Menu",5,15,false,0);pill(c,"Up = Profile",235,15,false,2);
  char buf[28];
  if(d.count>1)snprintf(buf,sizeof(buf),"< %s >",name(s.pet()));
  if(h.idle<4600)pill(c,d.count>1?buf:"P = Pet",114,15,true);
  else if(h.idle<8700)pill(c,"H = Help",114,15,true);
 }
}
static void desk(Scene& c,const State& s){
 dance(c,s,true);
 auto& h=s.home;
 panel(c,7,7,100,43);c.box(8,8,98,41,ink,6);
 char buf[28];
 snprintf(buf,sizeof(buf),"%d:%02d",s.hour%12?s.hour%12:12,s.minute);
 letter(c,buf,44,23,68,paper,1,Hero);letter(c,s.hour<12?"AM":"PM",90,23,25,gold,1);
 snprintf(buf,sizeof(buf),"Volume   %d/10",volume());
 letter(c,h.timer-h.press<1400?buf:"Up/Down = Vol",57,41,93,paper,1);
}
static void choose(Scene& c,const State& s){
 auto& h=s.home;auto& d=s.d;
 int i=h.item,k=s.pet();char buf[48];
 int t=s.t%120000;
 if(h.page==HowMany){
  pill(c,"How many pets?",120,17);
  pet(c,0,i?78:120,100,Angle,t);
  if(i)pet(c,3,162,100,Happy,t+90,true);
 }else{
  if(h.page==Ribbon)pill(c,"Left / Right = Move    A = Choose",120,22,true);
  else {pill(c,name(k),6,14,false,0);pill(c,"Esc = Back",234,14,false,2);}
  int item=idAt(d,h.page,i);
  bool food=h.page==Pantry,box=h.page==Box;
  pet(c,k,(box||food)?83:120,100,Angle,t,false,d.home.wear[d.focus],d.age);
  if(h.page==Out){
   snprintf(buf,sizeof(buf),"Caves    %d of 40 clear",__builtin_popcountll(d.cleared));
   const char* txt[]={"Explore the meadow","Race   /   Choose a course","Orchard   /   Catch five apples",buf};
   pill(c,txt[i],120,36);
  }
  if(h.page==Box||food){
   if(item<0)pill(c,"Learn three battle skills",120,35);
   else if(box)preview(c,item,159,100,t);
   else if(item)preview(c,item,159,100,t);
   else {art(c,hBowl[0],143,84);art(c,hRim[0],143,84);}
   if(food){
    if(!item)pill(c,"Free    /    Browse 12 more",120,36);
    else if(!stock(d,item)){
     snprintf(buf,sizeof(buf),"A = Market    /    %d coin%s",shelf[item].price,shelf[item].price==1?"":"s");
     pill(c,buf,120,36,true);
     if(favoriteMeal(k,item))pill(c,"Favorite",159,58);
     else if(item==dislikes[k])pill(c,"Dislikes",159,58);
    }else if(favoriteMeal(k,item))pill(c,"Favorite    /    Double training",120,36,true);
    else if(item==dislikes[k])pill(c,"Dislikes this food",120,36);
    else pill(c,"A = Feed",120,36);
   }
  }
  if(h.page==Roster&&i==4)pill(c,"Welcome another pet",120,35,true);
  if(h.page==Care&&i==3)pill(c,d.home.recovery==2?"Use a remedy":"Feeling well",120,35,true);
 }
 row(c,s);
}
static void draw(Scene& c,const State& s){
 auto& h=s.home;
 switch(h.page){
 case Shop:shop(c,s);return;
 case Pick:case Outside:case HowMany:case Rock:meadow(c,s,h.page==Rock);break;
 case SetBench:{

  room(c,s);break;
 }
 default:room(c,s);break;
 }
 switch(h.page){
 case Pick:select(c,s);break;
 case Guide:guide(c,s);break;
 case Stroke:stroke(c,s);break;
 case Supper:meal(c,s);break;
 case Portrait:portrait(c,s);break;
 case Rock:hammock(c,s);break;
 case Desk:desk(c,s);break;
 case Den:case Outside:case Toy:tableau(c,s);break;
 case CallPet:
  pet(c,s.pet(),118,112,h.timer>620&&h.timer<1740?Happy:Front,s.t%30000,false,s.d.home.wear[s.d.focus],s.d.age);
  heart(c,148,68-h.timer/190);break;
 default:choose(c,s);break;
 }
}
}
void toy(Scene& c,int n,int x,int y,int t){home_detail::preview(c,n,x,y,t);}
void homeEnter(State& s,int entry){home_detail::begin(s,entry);}
void homeKey(State& s,int button){home_detail::key(s,button);}
void homeTick(State& s,int dt){home_detail::advance(s,dt);}
void homeDraw(Scene& c,const State& s){home_detail::draw(c,s);}
