namespace trail_detail {
constexpr Color night=rgb(0x10182f),ivory=rgb(0xfff4dd),honey=rgb(0xffce68),
 teal=rgb(0x76efdf),lilac=rgb(0xaf9dec),rose=rgb(0xff927b),slate=rgb(0x263653),
 grey=rgb(0xc4d2ed),water=rgb(0x6bd6ff),copper=rgb(0xf5a566);
static void label(Scene& c,int x,int y,const char* str,Color col=ivory,int align=1,int room=234){
 c.text(x,y,str,Mini,col,room,align);
}
static void strip(Scene& c,const char* str,Color col=ivory){
 c.box(0,115,240,20,night);
 label(c,120,125,str,col);
}
enum Instrument:uint8_t {Prism,Aqua,Scales,Relay,Bells};
static const char*const puzzles[]={"Prism gate","Aqueduct","Gold scales","Gem relay","Bell vault"};

static constexpr uint8_t puzzleOrder[40]={
 Prism,Scales,Aqua,Bells,Relay, Aqua,Prism,Relay,Scales,Bells,
 Scales,Bells,Prism,Relay,Aqua, Prism,Relay,Bells,Aqua,Scales,
 Bells,Aqua,Scales,Prism,Relay, Scales,Relay,Aqua,Bells,Prism,
 Aqua,Prism,Bells,Relay,Scales, Prism,Scales,Aqua,Relay,Bells
};
struct MirrorBoard {uint8_t start,end,n;uint16_t initial;uint8_t gems[2],parts[12];};
struct PipeBoard {uint8_t start,end,n,parts[15],initial[15];};
struct MassBoard {uint8_t n,initial,mass[8];};
static constexpr MirrorBoard mirrors[] = {
 {6,29,4,9,{31,31},{6,11,17,24}},
 {24,29,6,32,{31,31},{2,7,18,19,24,25}},
 {0,5,6,17,{31,31},{0,1,6,7,20,25}},
 {6,29,8,176,{31,31},{5,6,9,21,22,24,27,28}},
 {12,17,8,206,{31,31},{9,11,12,17,18,21,23,26}},
 {0,23,8,176,{31,31},{0,4,10,13,14,18,19,20}},
 {18,23,10,336,{31,31},{2,18,19,20,21,22,24,26,27,28}},
 {24,23,10,393,{31,31},{1,4,8,10,12,14,15,16,21,24}},
 {12,5,6,4,{4,8},{3,7,9,13,15,27}},
 {12,17,8,110,{3,1},{0,4,6,7,13,16,19,22}},
 {24,23,8,73,{26,19},{7,9,12,13,21,24,25,27}},
 {0,17,10,370,{21,13},{1,4,6,7,10,12,14,16,20,22}},
 {12,17,10,630,{13,10},{0,4,6,7,12,16,18,19,24,28}},
 {12,17,10,322,{13,27},{8,14,15,18,19,20,21,22,25,28}},
 {18,23,12,2010,{26,25},{0,3,8,9,15,17,18,20,21,23,24,27}},
 {18,11,12,346,{4,14},{0,5,6,8,11,12,13,18,19,20,26,29}},
};
static constexpr PipeBoard pipes[] = {
 {18,11,8,{10,11,15,16,18,19,20,21},{9,10,6,9,10,10,10,3}},
 {12,11,9,{10,11,12,13,14,16,20,21,22},{6,10,10,10,12,5,12,10,6}},
 {18,11,10,{0,1,2,3,4,6,10,11,12,18},{12,5,10,10,3,5,3,10,5,3}},
 {24,23,11,{12,13,14,18,20,21,22,23,24,26,27},{9,10,3,5,5,9,10,10,3,12,3}},
 {18,11,12,{1,2,3,4,7,8,9,10,11,12,13,18},{9,9,9,9,5,3,9,3,10,9,6,6}},
 {24,11,13,{0,1,6,7,8,9,10,11,12,13,18,19,24},{9,3,5,3,5,10,10,10,3,9,9,6,6}},
 {6,23,14,{2,3,4,6,7,8,9,10,13,14,15,16,22,23},{9,10,9,10,9,10,9,3,12,3,12,3,3,10}},
 {18,17,15,{0,1,6,7,12,13,14,15,16,17,18,20,21,26,27},{6,3,5,5,5,6,3,6,5,10,9,5,5,6,6}},
};
static constexpr MassBoard masses[] = {
 {5,18,{14,11,3,8,2}},
 {5,14,{5,4,3,7,13}},
 {6,5,{9,13,12,4,16,10}},
 {6,49,{19,4,15,14,3,13}},
 {7,96,{16,20,8,9,19,4,22}},
 {7,11,{20,15,16,14,24,11,22}},
 {8,107,{5,24,4,16,3,17,23,14}},
 {8,122,{5,22,11,14,12,23,4,3}},
};

static constexpr uint8_t tune[8][12]={
 {1,4,3,0,4,2},{3,1,0,4,2,3,4},{4,0,1,4,1,3,2,4},{0,2,4,1,3,4,2,0},
 {4,0,3,1,4,2,3,0,4},{3,4,1,0,4,1,4,2,3,1},{2,4,1,3,0,2,4,0,3,4,1},{1,4,0,2,4,3,4,1,0,4,3,2}};
static constexpr uint8_t beats[8][12]={
 {5,4,3,5,4,3},{5,3,4,5,3,4,3},{5,4,3,3,5,4,3,3},{6,3,4,3,5,3,4,3},
 {6,3,2,4,3,2,4,3,2},{6,3,4,3,2,5,3,4,3,2},{6,4,2,4,2,3,5,3,3,2,4},{7,4,2,3,4,2,3,2,4,2,3,5}};
static constexpr int beatKeys[]={Left,Right,Up,Down,Ok};
static const char*const keyName[]={"Left","Right","Up","Down","A"};
static int notes(int r){return 6+r-(r>=3);}
static int interval(int r,int j){return beats[r][j]*(273-9*r);}
static int window(int r){return 203-13*r;}
static int neighbour(int n,int d){
 switch(d){case 0:return n%6<5?n+1:-1;case 1:return n<24?n+6:-1;
 case 2:return n%6?n-1:-1;default:return n>=6?n-6:-1;}
}
static int gx(int n){return 22+17*(n%6);}
static int gy(int n){return 33+17*(n/6);}
static int findPart(const uint8_t* p,int len,int which){
 for(int i=0;i<len;i++)if(p[i]==which)return i;
 return -1;
}
static int mirror(int n){return n/5+(puzzleOrder[n]==Relay?8:0);}
struct Beam {unsigned gems;bool exit;};

static Beam ray(const TrailState& e,Scene* sc=nullptr){
 const MirrorBoard& b=mirrors[mirror(e.stage)];
 int d=0,p=b.start,x=6,y=gy(p);
 unsigned charged=0;
 for(int j=0;j<120;j++){
  int i=findPart(b.parts,b.n,p);
  for(int k=0;k<2;k++)if(b.gems[k]==p)charged|=1U<<k;
  if(i>=0){
   if(sc)sc->line(x,y,gx(p),gy(p),honey);
   x=gx(p);y=gy(p);
   d^=(e.flips>>i)&1?3:1;
  }
  int q=neighbour(p,d);
  if(q<0){
   if(sc)sc->line(x,y,gx(p)+(d==0?16:d==2?-16:0),gy(p)+(d==1?8:d==3?-8:0),honey);
   return {charged,p==b.end&&d==0};
  }
  p=q;
 }
 return {charged,false};
}
struct Stream {unsigned wet;bool exit;};
static Stream flow(const TrailState& e){
 const PipeBoard& b=pipes[e.stage/5];
 unsigned wet=0;int d=0,p=b.start;
 while(p>=0){
  int i=findPart(b.parts,b.n,p);
  if(i<0||((wet>>i)&1))break;
  unsigned incoming=1U<<(d^2),ports=e.pipe[i];
  if(!(ports&incoming))break;
  wet|=1U<<i;
  d=__builtin_ctz(ports^incoming);
  if(p==b.end&&d==0)return {wet,true};
  p=neighbour(p,d);
 }
 return {wet,false};
}
static int pan(const TrailState& e,int which){
 const MassBoard& b=masses[e.stage/5];int total=0;
 for(int i=0;i<b.n;i++)if(((e.flips>>i)&1)==which)total+=b.mass[i];
 return total;
}
static void resetTrial(TrailState& e){
 int k=puzzleOrder[e.stage],r=e.stage/5;
 e.solved=e.help=e.hit=false;e.key=e.rhythm=0;e.flash=0;e.beat=300;
 if(k==Prism||k==Relay)e.flips=mirrors[mirror(e.stage)].initial;
 if(k==Aqua)for(int i=0;i<pipes[r].n;i++)e.pipe[i]=pipes[r].initial[i];
 if(k==Scales)e.flips=masses[r].initial;
}
static void inputTrial(TrailState& e,int key){
 if(key=='h'){e.help=!e.help;return;}
 if(e.help){if(key==Ok)e.help=false;return;}
 if(key=='r'){resetTrial(e);fx(Slide);return;}
 int k=puzzleOrder[e.stage],r=e.stage/5;
 if(k==Bells){
  if(key<Left||key>Ok)return;
  int target=interval(r,e.rhythm);
  e.hit=beatKeys[tune[r][e.rhythm]]==key && std::abs(int(e.beat)-300-target)<=window(r);
  e.flash=200;
  if(e.hit){

   e.beat-=target;
   e.solved=(++e.rhythm==notes(r));fx(e.solved?Win:Bars);
  }else{e.beat=300;fx(Fail);}
  return;
 }
 int n=k==Scales?masses[r].n:k==Aqua?pipes[r].n:mirrors[mirror(e.stage)].n;
 if(key==Left||key==Right||key==Up||key==Down){
  int delta=(key==Left||key==Up)?-1:1;
  e.key=(e.key+delta+n)%n;fx(Tap);return;
 }
 if(key!=Ok)return;
 if(k==Aqua){
  uint8_t v=e.pipe[e.key];e.pipe[e.key]=((v<<1)|(v>>3))&15;
  Stream s=flow(e);e.solved=s.exit&&s.wet==((1U<<n)-1);
 }else{
  e.flips^=1U<<e.key;
  if(k==Scales)e.solved=pan(e,0)==pan(e,1);
  else{Beam b=ray(e);e.solved=b.exit&&(k!=Relay||b.gems==3);}
 }
 fx(e.solved?Win:k==Aqua?Water:k==Scales?Rattle:Glass);
}
static void tickTrial(TrailState& e,int ms){
 if(puzzleOrder[e.stage]!=Bells||e.solved||e.help)return;
 int r=e.stage/5;
 e.flash=e.flash>ms?e.flash-ms:0;
 int age=e.beat+ms;
 if(age>300+interval(r,e.rhythm)+window(r)){e.beat=300;e.flash=210;e.hit=false;}
 else e.beat=age;
}
static void puzzleHelp(Scene& c,int k){
 static const char*const h[5][3]={
 {"Light the gold socket on the right.","Select a mirror, then flip it with A.","Work back from the gold socket."},
 {"Run water through every pipe to gold.","A rotates the selected bend or tube.","Blue pipes already carry water."},
 {"Move weights until both pans match.","A moves one weight to the other pan.","The target is half the total mass."},
 {"Touch both gems and reach gold","with a single beam of light.","A flips the selected mirror."},
 {"Tap the shown key on the gold zone.","Watch the bead. The tempo varies.","A miss repeats only the current note."}};
 c.surface(8,23,224,86,9,slate,night,lilac);
 for(int i=0;i<3;i++)label(c,120,44+i*22,h[k][i],i==0?honey:ivory);
 strip(c,"A   Return to the lock",teal);
}
static void drawChannels(Scene& c,const State& g){
 const TrailState& e=g.trail;
 int r=e.stage/5,k=puzzleOrder[e.stage];
 const MirrorBoard& m=mirrors[mirror(e.stage)];
 const PipeBoard& p=pipes[r];bool pipesOn=k==Aqua;
 const uint8_t *parts=pipesOn?p.parts:m.parts;
 int n=pipesOn?p.n:m.n,left=gy(pipesOn?p.start:m.start),right=gy(pipesOn?p.end:m.end);
 c.surface(3,21,126,92,5,slate,night,grey);
 for(int i=0;i<7;i++)c.line(13+17*i,25,13+17*i,109,slate);
 for(int i=0;i<6;i++)c.line(13,25+17*i,115,25+17*i,slate);
 c.dot(8,left,4,pipesOn?water:honey);c.dot(121,right,5,honey);
 c.dot(121,right,3,e.solved?honey:night);
 c.box(gx(parts[e.key])-7,gy(parts[e.key])-7,15,15,ivory,3);
 c.box(gx(parts[e.key])-6,gy(parts[e.key])-6,13,13,rgb(0x613c4e),2);
 char t[32];Color accent=teal;
 if(pipesOn){
  Stream f=flow(e);int count=__builtin_popcount(f.wet);
  static const int8_t dx[]={8,0,-9,0},dy[]={0,8,0,-9};
  for(int i=0;i<n;i++){
   int x=gx(parts[i]),y=gy(parts[i]);Color col=(f.wet>>i)&1?water:copper;
   for(int d=0;d<4;d++)if((e.pipe[i]>>d)&1){
    c.box(x-2+(dx[d]<0?dx[d]:0),y-2+(dy[d]<0?dy[d]:0),
      5+std::abs(int(dx[d])),5+std::abs(int(dy[d])),col,2);
   }
   c.dot(x,y,1,ivory);
  }
  snprintf(t,sizeof t,"%d / %d wet",count,n);
  if(f.exit&&!e.solved)accent=rose;
 }else{
  for(int i=0;i<n;i++){
   int x=gx(parts[i]),y=gy(parts[i]),z=((e.flips>>i)&1)?-5:5;
   c.line(x-5,y-z+1,x+5,y+z+1,lilac);c.line(x-5,y-z,x+5,y+z,water);
  }
  Beam b=ray(e,&c);
  if(k==Relay){
   for(int j=0;j<2;j++){
    int x=gx(m.gems[j]),y=gy(m.gems[j]);
    c.dot(x,y,4,(b.gems>>j)&1?teal:rose);c.dot(x,y,2,(b.gems>>j)&1?ivory:night);
   }
   snprintf(t,sizeof t,"%u / 2 gems",unsigned(__builtin_popcount(b.gems)));
  }else snprintf(t,sizeof t,"Mirror %d / %d",int(e.key)+1,n);
 }
 c.box(132,22,105,33,night,5);
 label(c,184,32,pipesOn?"Wet every pipe":k==Relay?"Gems + socket":"Light the socket",ivory);
 label(c,184,46,t,accent);
 pet(c,g.pet(),185,111,e.solved?Happy:Angle,g.t,true);
}
static void drawScales(Scene& c,const TrailState& e){
 const MassBoard& b=masses[e.stage/5];
 int sums[2]={pan(e,0),pan(e,1)};
 char str[32];
 c.surface(3,21,234,91,7,slate,night,lilac);
 snprintf(str,sizeof str,"Target   %d per pan",(sums[0]+sums[1])/2);
 label(c,120,34,str,honey);
 int y=(sums[0]>sums[1]?5:sums[0]<sums[1]?-5:0);
 c.box(116,62,8,13,copper,2);c.box(107,74,26,3,honey,1);
 for(int a=0;a<2;a++){
  int x=a?180:60,v=61+(a?-y:y);Color col=a?rose:water;
  c.line(x,v,120,61,honey);c.line(x,v+1,120,62,copper);
  c.box(x-34,v-16,68,23,night,4);c.box(x-34,v+5,68,4,col,2);
  snprintf(str,sizeof str,"%c   %d",a?'R':'L',sums[a]);c.text(x,v-4,str,Bold,col,62,1);
 }
 c.dot(120,61,4,honey);c.dot(120,61,2,copper);
 for(int i=0;i<b.n;i++){
  int x=120+(2*i+1-b.n)*14;bool right=(e.flips>>i)&1;
  Color col=right?rose:water;
  if(e.key==i)c.box(x-13,80,27,30,ivory,4);
  c.box(x-11,82,23,26,e.key==i?col:slate,3);
  snprintf(str,sizeof str,"%d",b.mass[i]);
  label(c,x,89,str,e.key==i?night:ivory);
  label(c,x,101,right?"R":"L",e.key==i?night:col);
 }
}
static void drawBells(Scene& c,const TrailState& e){
 int r=e.stage/5,count=notes(r),j=e.solved?count-1:e.rhythm;
 Color mark=e.flash?(e.hit?teal:rose):honey;
 c.surface(8,23,224,86,8,slate,night,lilac);char str[28];
 snprintf(str,sizeof str,"%d / %d",e.rhythm,count);label(c,36,36,str,mark);
 label(c,120,36,e.solved?"Song complete":e.flash?(e.hit?"In time!":"Again"):"Tap on gold",mark);
 for(int i=0;i<3&&j+i<count;i++){
  int x=52+i*68;
  c.box(x-30,48,60,21,i?slate:honey,5);
  c.text(x,58,keyName[tune[r][j+i]],Bold,i?ivory:night,57,1);
 }
 c.box(18,88,204,4,slate,2);int half=window(r)*120/1000;
 c.box(52-half,84,2*half,12,honey,5);
 c.line(52,77,52,102,ivory);

 int ms=300-int(e.beat);
 if(!e.solved)for(int i=j;i<count;i++){
  ms+=interval(r,i);int x=52+ms*120/1000;
  if(x>220)break;
  c.dot(x,90,6,i==j?night:slate);c.dot(x,90,4,i==j?teal:grey);c.dot(x-1,89,1,ivory);
 }
}
static void drawTrial(Scene& c,const State& g){
 const TrailState& e=g.trail;int k=puzzleOrder[e.stage];char line[32];
 c.box(0,0,240,19,night);
 snprintf(line,sizeof line,"%02d   %s",e.stage+1,puzzles[k]);label(c,7,10,line,honey,0);
 label(c,233,10,e.solved?"Gate open":e.help?"Help":"H Help   R Reset",teal,2);
 if(e.help){puzzleHelp(c,k);return;}
 if(k==Scales)drawScales(c,e);
 else if(k==Bells)drawBells(c,e);
 else drawChannels(c,g);
 strip(c,e.solved?"A   Face the guardian":k==Bells?"Tap the key as the bead crosses gold":
   k==Scales?"Left / Right   Pick       A   Swap pan":k==Aqua?"Left / Right   Pick       A   Turn":
   "Left / Right   Pick       A   Flip",e.solved?teal:ivory);
}
}
