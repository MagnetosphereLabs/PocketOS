struct Point {int x,y;};
struct Slot {int x,y; bool flip;};
static int ease(int t,int duration){
 int q=clamp(t,0,duration)*1024/duration;
 return (q*q/256*(3072-2*q)+2048)/4096;
}
static int lerp(int x,int y,int q){return x+(y-x)*q/1024;}
static int sine(int arg,int span,int amplitude){
 if(span<1)return 0;
 return int(lroundf(amplitude*sinf((arg%span)*6.2831853f/span)));
}
static int arc(int elapsed,int duration,int height){
 int q=clamp(elapsed,0,duration)*256/duration;
 return height*q*(256-q)/16384;
}
static void glint(Scene& c,int x,int y,int r=2,Color co=gold){
 c.line(x-r,y,x+r,y,co);c.line(x,y-r,x,y+r,co);
}
static void heart(Scene& c,int x,int y){
 c.box(x-6,y-3,6,7,ink,2);c.box(x,y-3,6,7,ink,2);
 const Color color=rgb(0xf4554c);
 c.box(x-5,y-2,5,6,color,2);c.box(x,y-2,5,6,color,2);
 c.box(x-4,y+1,8,3,color);c.box(x-3,y+4,6,1,color);
 c.box(x-2,y+5,4,1,color);c.box(x-1,y+6,2,1,color);
 c.box(x-4,y-1,2,2,paper);
}
static void rocket(Scene& c,int x,int y,int p,bool canopy,bool fire){
 art(c,hBase23[0],x-21,y-9);
 int u=y-28-p;
 art(c,hFlying23[0],x-8,u);
 if(canopy){
  for(int i=-15;i<=15;i+=10)c.line(x,u,x+i,u-10,paper);
  c.box(x-16,u-21,33,12,ink,6);
  c.box(x-15,u-20,31,11,rgb(0xed5426),5);
  c.box(x-4,u-20,9,12,gold,4);c.line(x-10,u-17,x-6,u-19,paper);
 }
 if(fire){c.line(x-1,u+23,x,u+30,gold);c.line(x+1,u+23,x,u+29,rgb(0xff5471));}
}
static void kite(Scene& c,int x,int y,int p,int t){
 int dx=sine(t,3300,2+p/4),v=y-22-p;
 c.line(x,y-6,x+dx,v,paper);c.line(x+dx,v+10,x+dx+6,v+16,gold);c.line(x+dx+6,v+16,x+dx+10,v+13,gold);
 art(c,hBase25[0],x-10,y-3);art(c,hFlying25[0],x+dx-10,v-10);
}
static void preview(Scene& c,int n,int x,int y,int t){
 if(n>=products&&n<marketSize)art(c,hMeals[n-products],x-23,y-28);
 else if(n==23)rocket(c,x,y,0,false,false);
 else if(n==25)kite(c,x,y,1,t);
 else if(n>=12&&n<=18)art(c,hShelf[n-12],x-23,y-28);
 else propArt(c,n,n==26||n==1||n==20||n==11?0:t/105,x,y);
}
static Slot place(int size,int j,int n){
 if(size==1)return {n==10?53:n==Resting||n==Sunbeam||n==Duet||n==Butterfly||n==8?120:n==26?48:rolls(n)?65:91,117,false};

 bool near=j<2,flip=j==1||j==3;
 int x=near?60:j==4||size==3?120:33,y=near?(size>2?128:117):96;
 if((n==2||n==11||n==4||n==5||n==20||n==23||n==25||n==21)&&size>=3&&!near)
   x=x==120?76:28;
 if(n==Cuddle&&near)x=96;
 if(n==10&&j==1)x=30;
 if(n==26&&near)x=48;

 if((n==20||n==21||n==25||n==23||n==2||n==11||n==4||n==5)&&near)x=82;
 return {flip?240-x:x,y,flip};
}
static Point contact(const Save& d,int j,int n){
 Slot p=place(d.count,j,n);int id=d.ids[j];
 int reach=(id==13?22:id/3==4?24:27);
 if(j>=2||d.age<=3)reach=reach*6/8;else if(d.count>2||d.age<30)reach=reach*7/8;
 return {p.x+(p.flip?-reach:reach),p.y-2};
}
static int role(const State& s,int nth){
 int m=s.d.count; const auto& h=s.home;
 if(m==1||!nth)return h.actor;
 if(nth==1)return h.partner;
 for(int q=0;q<m;++q)if(q!=h.actor&&q!=h.partner&&--nth==1)return q;
 return h.actor;
}
static int turn(const State& s,int i){
 auto& h=s.home;int count=s.d.count;
 if(!i||count==1)return h.actor;
 const uint8_t phrases[][9]={{0,0,1,1,2,3,4,1,0},{0,1,0,2,1,4,3,2,0},{0,0,2,3,4,1,0,1,0},{0,1,2,3,4,2,1,0,1}};
 int order=i%count;
 if(band(h.toy)){
  order=phrases[h.variation][i%9]%count;
 }else if(count>=3&&h.variation%2)order=order==0?0:count-order;
 return role(s,order);
}
struct Strike {int time;int actor;};
static Strike beat(const State& s,int i){
 const auto& h=s.home;int n=h.toy;
 constexpr int rhythm[]={840,1290,2060,2510,3240,3670,4100,4950,5400};
 constexpr int volleys[]={610,1520,2370,3280,4110,4990,5860};
 constexpr int taps[]={1060,3090,5160};
 constexpr int flight[]={790,1280,1770};
 constexpr int roll[]={830,2420,4060,5580};
 int ms=-1;

 if(s.d.count==1&&rolls(n))return i?Strike{-1,-1}:Strike{780,0};
 if(band(n)){
  if(i<9)ms=rhythm[i];
 }else if((n==0||n==7)&&i<7)ms=volleys[i];
 else if(n==23&&i<3)ms=flight[i];
 else if(n==22&&i<4)ms=roll[i];
 else if(n==26&&i==0)ms=1300;
 else if((n==3||n==9||n==24)&&i<3)ms=920+2380*i;
 else if((n==21||n==25)&&i<2)ms=1050+3470*i;
 else if((n==20||n==2||n==4||n==11)&&i<3)ms=taps[i];
 else if(n==10&&!i)ms=1490;
 else if(n==5&&!i)ms=1650;
 if(ms<0)return {-1,-1};
 const int who=n==23||n==26||n==10?0:n==20||n==2||n==4||n==11||n==5||n==21||n==25||n==24||n==3||n==9?i%2:turn(s,i);
 return {ms,who%s.d.count};
}
static int instrument(const State& s,int j){
 int n=s.home.toy;
 if(n==19 && (s.home.variation&1) && j!=s.home.actor){
  int m=j%2?1:6;
  if(s.d.toys&(1u<<m))return m;
 }
 return n;
}
static Point relay(const State& s,int t){
 const auto& h=s.home;const int n=h.toy;
 if(h.passStart>=0){
  int u=ease(t-h.passStart,790);
  return {lerp(h.originX,h.targetX,u),lerp(h.originY,h.targetY,u)};
 }
 Strike a=beat(s,0),b=beat(s,1);
 for(int i=2;i<=8 && b.time>0&&t>=b.time;++i){a=b;b=beat(s,i);}
 Point p=contact(s.d,a.actor,n);
 if(s.d.count==1){
  int q=ease(t-a.time,2340)-ease(t-a.time-2340,2380);
  return {lerp(p.x,n==24?180:187,q),p.y};
 }
 if(b.time<0 || t<=a.time)return p;
 Point end=contact(s.d,b.actor,n);int u=ease(t-a.time,b.time-a.time);
 int x=lerp(p.x,end.x,u),y=lerp(p.y,end.y,u);
 if(p.y!=end.y){

  x=lerp(lerp(p.x,120,u),lerp(120,end.x,u),u);
 }else if(p.y<100)y+=arc(u,1024,17);
 return {x,y};
}
static Fx soundFor(int n){
 switch(n){
 case 1:return Bell;
 case 0:case 26:return PatBall;
 case 6:return Drum;
 case 2:case 4:return Rustle;
 case 3:case 24:return Squeak;
 case 7:case 9:case 11:case 22:return Rattle;
 case 19:return Bars;
 case 21:return Chime;
 case 23:case 10:return Jump;
 case 5:case 20:return Pop;
 case 25:return Slide;
 default:return Tap;
 }
}
static void pulse(State& s,int dt){
 auto& h=s.home;
 int t=h.sceneAge;
 for(int j=0;j<9;++j){
  Strike e=beat(s,j);if(e.time<0)break;
  if(e.time>t)break;
  if(e.time<=t-dt||(h.passStart>=0 && h.toy==0))continue;
  if((h.toy!=0&&h.toy!=7)||s.d.count!=1||j==0)fx(soundFor(instrument(s,e.actor)));
 }
 if(h.toy==26&&t>=2520&&t-dt<2520)fx(Rattle);
 if(h.toy==0&&h.passStart>=0&&t-h.passStart>=790&&t-dt-h.passStart<790)fx(PatBall);
}
static void liveToy(State& s,int key){
 auto& h=s.home;int t=h.sceneAge;
 if(h.toy==0&&(key==Right||key==Left)){
  Point p=relay(s,t);Point target=contact(s.d,key==Left||s.d.count==1?0:1,0);
  if(key==Right&&s.d.count==1)target.x=186;
  h.originX=p.x;h.originY=p.y;h.targetX=target.x;h.targetY=target.y;
  h.passStart=t;h.direction=key==Left?0:1;return;
 }
 if(key==Ok&&t>620){visit(s,Toy,h.item);return;}
 if(key!=' '||t-h.impulse<220)return;
 if(h.toy==26){
  if(t>=1300&&t<3300)return;
  h.timer=h.sceneAge=1100;return;
 }
 h.impulse=t;fx(soundFor(h.toy));
}
static void dance(Scene& c,const State& s,bool clock=false){
 auto& h=s.home;auto& d=s.d;
 int n=clock?Resting:h.toy,t=h.sceneAge,live=t-h.impulse,count=d.count;
 bool rolling=rolls(n);

 Point pos=rolling?relay(s,t):Point{120,0};
 int base=count>=3?128:117;
 bool emitted=false;
 for(int layer=0;layer<2;++layer){
  int floor=layer?base:96;
  if(rolling&&!emitted&&pos.y<floor){
   bool flip=(n==24||n==9||n==3)&&t>3300;
   int k=n==24?arc(live,520,5):0;
   propArt(c,n,n==22?t/68+clamp(live,0,700)/55:pos.x/4,pos.x,pos.y-k,flip);
   emitted=true;
  }
  for(int i=layer?0:2;i<(layer?std::min(count,2):count);++i){
   Slot p=place(count,i,n);int id=d.ids[i],x=p.x,y=p.y,tm=t;
   if(clock&&i>=2)y+=1;
   int age=std::min<int>(d.age,i>=2?3:count>2?24:30);
   Pose pose=Angle;int since=99000,step=0;
   if(!clock)for(int j=0;j<9;++j){
    Strike e=beat(s,j);if(e.time<0)break;
    if(e.actor==i&&std::abs(t-e.time)<std::abs(since)){since=t-e.time;step=j;}
   }
   if(n==0&&h.passStart>=0)since=i==h.direction?t-h.passStart-790:99000;

   if(i==h.actor&&live<720&&!clock&&!rolling&&n!=10&&(i<2||band(n)))since=live-55;
   if(n==Resting||n==Sunbeam||n==8){
    if(n==8 && i==h.actor){preview(c,n,x,y,t);y-=8;}
    if(clock||t>820+i*425)pose=Sleep;
    else if(t>600+i*425)pose=Happy;
   }else if(n==Grass||n==Butterfly){
    int start=500+620*i;
    if(n==Grass && t>start && t<start+1130){
     x+=(p.flip?-1:1)*lerp(0,18,ease(t-start,1130));pose=Walk;
    }else if(n==Grass&&t>=start+1130)x+=p.flip?-18:18;
    if(t>start+1600&&t<start+2140){pose=Leap;y-=arc(t-start-1600,540,10);}
    if(t>start+2220&&t<start+2900)pose=Happy;
   }else if(n==Cuddle){
    if(i<2&&t>1250&&t<5300)pose=Happy;
    else if(i>=2&&t>2400+i*210)pose=Sleep;
   }else if(n==Duet){

    int order=0;
    while(order+1<count&&role(s,order)!=i)++order;
    int u=t-960-order*580;
    if(count==1||u<0)pose=Front;
    if(u>=0&&u<520){pose=Leap;y-=arc(u,520,order?6:9);}
    else if((u>=520&&u<1550)||(t>=5500&&t<6990))pose=Happy;
   }else if(n==10&&i==0){
    int run=ease(t-330,2880);
    x=lerp(count>1?48:54,count>1?151:183,run);
    int hoopX=count>1?112:129;
    art(c,hHoop[0],hoopX-19,y-86);
    if(t>1090&&t<2720){pose=Leap;y-=arc(t-1090,1630,32);}
    else if(t>330&&t<3210)pose=Run;
    else if(t>3210)pose=Happy;
   }else{
    if(rolling){
     if(count==1&&h.passStart<0){
      if(t>1600&&t<5290)pose=Side;
      if(t>=5500&&t<6350)pose=Happy;
     }
     if(i==h.actor&&live<520)pose=Happy;
     if(since>=-240&&since<240){
      Point paw=contact(d,i,n);
      if(std::abs(pos.x-paw.x)>10||std::abs(pos.y-paw.y)>6)since=99000;
     }
    }else if(n==5){

     if(since>=-240&&since<280){pose=Leap;y-=arc(since+240,520,9);}
     if(since>=280&&since<800)pose=Happy;
     since=99000;
    }else if(!band(n)&&since>-420&&since<420){

     int edge=n==26?75:120+(p.flip?6:-6);
     int near=ease(420-std::abs(since),330);
     x+=lerp(0,edge-contact(d,i,n).x,near);
    }
    if(since>=-240&&since<240){pose=Paw;tm=since+240;}
    else if(since>=240&&since<800)pose=Happy;
    if(n==20&&since>220&&since<730){pose=Leap;y-=arc(since-220,510,10);}
    if(n==23||n==25||n==26){
     int delay=t-2450-i*160;
     if(delay>0&&delay<540){pose=Leap;y-=arc(delay,540,6);}
     else if(delay>540&&delay<1040)pose=Happy;
    }
   }

   if(band(n)){
    Point key=contact(d,i,n);int inst=instrument(s,i);
    int k=inst==19?(std::abs(since)<130?(i+step)%6+1:0):std::abs(since)<130?7:0;
    propArt(c,inst,k,key.x,key.y,p.flip);
    if(0<=since&&since<580)art(c,hNote[0],key.x-7+sine(since,1200,3),key.y-29-since/28);
   }
   bool face=p.flip;
   if(!clock && h.previous>=0 && t<530){
    Slot old=place(count,i,h.previous);
    if(h.previous==10&&!i)old.x=count>1?151:183;
    if(h.previous==Grass)old.x+=old.flip?-18:18;
    if(std::abs(old.x-x)>3){
     face=x<old.x;pose=std::abs(old.x-x)>49?Run:Walk;
     x=lerp(old.x,x,ease(t,530));
    }
   }
   pet(c,id,x,y,pose,pose==Paw?tm:(s.t%120000+i*470),face,d.home.wear[i],age);
   if(n==10&&i==0)art(c,hHoop[1],(count>1?112:129)-19,base-86);
  }
 }
 if(rolling&&!emitted)propArt(c,n,pos.x/4,pos.x,pos.y);
 if(clock)return;
 if(n==Grass||n==Butterfly){
  int x=120+sine(t-1710,6700,79),y=54+sine(t,1700,9);
  art(c,hMoth[(t/60)%6],x-8,y-8);
 }
 if(n==Cuddle&&t>1550&&t<5060)heart(c,120,base-54+sine(t,1300,3));
 if(n==Duet&&t>5800)heart(c,120,base-54-(t-5800)/110);
 if(n==20){
  int q=t<3090?t-1060:t<5160?t-3090:t-5160;
  q=std::min(q,live);int j=arc(q,840,7);
  propArt(c,n,j,120,base);if(j>4)glint(c,137,base-35,2);
 }
 if(n==21){
  propArt(c,n,t/145,120,base);
  if(t>940&&t<6210){
   int u=t-940;
   for(int i=3;i>=0;--i){
    int q=clamp(u-i*69,0,5270),x=120+sine(q,5270,45),y=base-15-arc(q,5270,57)-sine(q,1600,6);
    glint(c,x,y,i?1:3,i?gold:paper);
   }
  }
  if(live<990)for(int i=0;i<6;++i)glint(c,120+sine(i,6,9+live/36),base-17+sine(4*i+6,24,9+live/36)-live/43);
 }
 if(n==23){
  int lift=lerp(0,45,ease(t-1580,850)-ease(t-2630,2770));
  rocket(c,120,base,lift+arc(live,930,10),t>=2580&&t<4920,(t>1580&&t<2370)||live<420);
 }
 if(n==25)kite(c,120,base,lerp(1,44,ease(t-860,1490)-ease(t-4010,2050))+arc(live,830,15),t);
 if(n==26){
  int q=lerp(0,7,ease(t-2520,570));
  propArt(c,n,q,145,base);
  int x=lerp(75,145,ease(t-1300,1220))-lerp(0,13,ease(t-2520,390));
  propArt(c,0,x/4,x,base-arc(t-2520,410,4));
  if(t>2520&&t<3200)for(int k=-1;k<=1;++k)glint(c,145+k*(t-2520)/20,base-19-arc(t-2520,680,17));
 }
 if(n==2||n==4||n==11){
  int dist=std::min(live,std::abs((t+970)%2000-1000));
  int f=n==11?arc(dist+260,520,7):n==4?clamp(t-1050,0,5000)/79+clamp(live,0,520)/42:t/178;
  propArt(c,n,f,120,base);
  if(n==11&&f>4)glint(c,120,base-29);
 }
 if(n==5){
  int q=live<1150?live:t-500;
  if(q>=0&&q<1150)propArt(c,n,0,120+sine(q,2000,8),base-8-q/26);
  if(live>=1150&&t>=2500){
   q=(t-2500)%1760;
   if(q<1150)propArt(c,n,0,120+sine(q,1800,13),base-8-q/26);
  }
  if(q>=1150&&q<1510)for(int j=-1;j<=1;j++)glint(c,124+j*12,base-58-j*4);
 }
 if(h.nextToy>=0&&t>5710&&t<7660 && h.partner<2){
  Slot p=place(count,h.partner,n);
  const int x=clamp(p.x,29,211),y=clamp(p.y-74,51,99);
  int top=y-(h.nextToy==25||h.nextToy==4||h.nextToy==10?26:19);
  c.box(x-25,top,51,y-top+17,paper,8);
  c.dot(x,y+20,2,paper);
  preview(c,h.nextToy,x,y+12,t);
 }
}
