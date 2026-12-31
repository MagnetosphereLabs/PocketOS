namespace marbleAudio {
using ::marble::sound::Cue;
using ::marble::sound::request;
using ::marble::sound::hush;
namespace timbre {

constexpr int wave(uint32_t phase){
 const int t=int((phase>>4)&2047);
 int y=(t*(2048-t))>>10;
 y-=y*(1024-y)*230/1048576;
 return phase&32768?-y:y;
}
constexpr int level(int t,int span,int attack,int curve){
 int a=1024*(span-1-t)/span;
 int e=a;
 for(int i=1;i<curve;i++)e=e*a/1024;
 return t<attack?e*t/attack:e;
}
struct Clip {const int8_t* pcm;unsigned count;};
template<int N> struct Sound {
 int8_t pcm[N]{};
 constexpr void add(int k,int x){
  int v=pcm[k]+x;pcm[k]=v>92?92:v< -92?-92:v;
 }

 constexpr void tone(int pos,int n,int freq,int endHz,int gain,int curve=2,int attack=24){
  uint32_t phase=0;
  for(int j=0;j<n;j++){
   int a=level(j,n,attack,curve);
   add(pos+j,wave(phase)*a*gain/1048576);
   phase+=8*freq+8*(endHz-freq)*j/n;
  }
 }

 constexpr void grit(int pos,int n,unsigned seed,int gain,int pole=2,int curve=3){
  int y=0,dc=0;
  for(int j=0;j<n;j++){
   seed=1664525u*seed+1013904223u;
   y+=(int(seed>>21)-1024-y)/pole;dc+=(y-dc)/9;
   add(pos+j,(y-dc)*gain*level(j,n,8,curve)/1048576);
  }
 }
 constexpr Clip clip()const{return {pcm,N};}
};

constexpr auto collision(int i){
 constexpr int base[]={455,1160,897,364,1320,690,610};
 constexpr int partial[]={1021,2094,1412,928,1980,1730,1223};
 constexpr int length[]={382,728,494,460,832,662,641};
 Sound<832> s;
 s.tone(0,length[i],base[i],base[i]-57,66,3,7);
 s.tone(0,length[i]*3/5,partial[i],partial[i],24,3,3);
 s.grit(0,131,i+1,36,1);
 return s;
}
constexpr auto surface(int i){

 Sound<1152> s;
 constexpr int texture[]={43,73,56,37,81,49,66};
 uint32_t rand=123321+i;
 int y=0,dc=0;
 for(int j=0;j<1152;j++){
  rand=1664525u*rand+1013904223u;
  y+=(int(rand>>21)-1024-y)/3;dc+=(y-dc)/11;
  unsigned p=65536u*j/1152;
  int ripple=wave(p*texture[i])+wave(p*(texture[i]+4))/2;
  int textureAmp=22+wave(p*3)/128+wave(p*7)/190;
  int edge=j<31?j:j>1120?1151-j:31;
  s.add(j,((y-dc)*textureAmp*2+ripple*3)*edge/(1024*31));
 }
 return s;
}
#define MARBLE_SAMPLES(name,fn) \
 static constexpr auto name##0=fn(0), name##1=fn(1), name##2=fn(2), name##3=fn(3), name##4=fn(4), name##5=fn(5), name##6=fn(6); \
 static constexpr Clip name[]={(name##0).clip(),(name##1).clip(),(name##2).clip(),(name##3).clip(),(name##4).clip(),(name##5).clip(),(name##6).clip()}
MARBLE_SAMPLES(impact,collision);
MARBLE_SAMPLES(roll,surface);

template<int N> constexpr Sound<N> strike(Cue cue){
 Sound<N> s;
 switch(cue){
 case Cue::Tap:
  s.tone(0,256,840,524,57,3,5);s.grit(0,95,1,22);break;
 case Cue::Confirm:
  s.tone(0,635,588,588,56);s.tone(349,675,880,880,49);break;
 case Cue::Back:
  s.tone(0,480,659,648,48);s.tone(311,457,492,481,42);break;
 case Cue::Ready:
  s.tone(0,909,440,440,52);s.tone(515,963,659,659,50);
  s.tone(1038,1490,880,880,51);s.tone(1038,1050,1109,1109,21);break;
 case Cue::Switch:
  s.grit(0,224,5,58,1);s.tone(0,448,412,321,67,3,7);
  s.grit(418,364,12,31,1);s.tone(418,523,762,776,47);break;
 case Cue::Crystal:
  s.tone(0,1180,987,987,52);s.tone(0,508,1987,1987,12);
  s.tone(458,1398,1480,1480,41,2);s.tone(567,1260,1976,1976,15);break;
 case Cue::Gate:
  s.tone(0,335,352,252,64,2,8);s.grit(0,1544,7,52,2,1);
  for(int k=0;k<6;k++)s.tone(210*k,304,604-k*28,442-k*28,42,3,6);
  s.grit(1323,260,7,53,1);s.tone(1323,536,372,242,72);break;
 case Cue::Lift:
  s.tone(0,2500,280,523,47,1,364);s.tone(0,2414,563,1049,19,1,436);
  s.grit(0,1977,1,28);s.tone(2020,540,446,372,41);break;
 case Cue::Fall:
  s.tone(0,2455,819,188,53,1,81);s.tone(0,2314,1224,282,21,2,110);
  s.tone(2140,890,447,197,65,3,11);s.grit(2140,397,9,52);break;
 case Cue::Land:
  s.tone(0,608,472,176,76,3,8);s.grit(0,324,24,46);
  s.tone(408,232,487,312,24,3,5);break;
 case Cue::Checkpoint:
  s.tone(0,934,659,659,41);s.tone(540,1252,987,987,42);
  s.tone(540,917,1319,1319,22);break;
 case Cue::Finish:
  s.tone(0,1528,440,440,50);s.tone(620,1485,554,554,43);
  s.tone(1248,1632,659,659,41);s.tone(1908,2562,988,988,41);
  s.tone(2480,2630,880,880,44,1);s.tone(2480,2516,440,440,31,2);break;
 case Cue::Unlock:
  s.tone(0,1272,494,494,59);s.tone(514,1250,659,659,45);
  s.tone(1028,1335,740,740,39);s.tone(1542,1942,988,988,34);
  s.tone(2048,2060,1319,1319,29);s.tone(2048,2184,659,659,35);break;
 case Cue::Launch:
  s.grit(0,1024,1,43,3,1);s.tone(0,1024,301,804,36,1,210);break;
 case Cue::Bounce:
  s.tone(0,993,320,1088,67,2,9);s.tone(7,644,713,1902,19,3,6);break;
 case Cue::Water:
  for(int k=0;k<4;k++)s.tone(335*k,570,404+82*k,694+115*k,45,2,47);
  s.grit(0,1500,16,42);break;
 case Cue::Ice:
  for(int k=0;k<4;k++)s.tone(k*k*67,529,1382+k*173,1102+k*110,31,3,5);
  s.grit(0,850,42,42,1);break;
 case Cue::Magnet:
  s.tone(0,1442,354,588,39,1,72);s.tone(0,1168,703,1165,29,1,88);break;
 default:break;
 }
 return s;
}
#define MARBLE_FX(id,n) static constexpr auto fx##id=strike<n>(Cue::id)
MARBLE_FX(Tap,256);MARBLE_FX(Confirm,1024);MARBLE_FX(Back,768);
MARBLE_FX(Ready,2560);MARBLE_FX(Switch,960);MARBLE_FX(Crystal,1856);
MARBLE_FX(Gate,1888);MARBLE_FX(Lift,2560);MARBLE_FX(Fall,3072);
MARBLE_FX(Land,640);MARBLE_FX(Checkpoint,1792);MARBLE_FX(Finish,5120);
MARBLE_FX(Unlock,4256);MARBLE_FX(Launch,1024);MARBLE_FX(Bounce,1024);
MARBLE_FX(Water,1600);MARBLE_FX(Ice,1152);MARBLE_FX(Magnet,1472);
#undef MARBLE_FX
static constexpr Clip effects[]={
 fxTap.clip(),fxConfirm.clip(),fxBack.clip(),fxReady.clip(),impact0.clip(),
 fxSwitch.clip(),fxCrystal.clip(),fxGate.clip(),fxLift.clip(),fxFall.clip(),
 fxLand.clip(),fxCheckpoint.clip(),fxFinish.clip(),fxUnlock.clip(),
 fxLaunch.clip(),fxBounce.clip(),fxWater.clip(),fxIce.clip(),fxMagnet.clip()
};
static_assert(sizeof effects / sizeof(Clip)==Cue::Silent);

constexpr auto voice(int i){
 Sound<2496> s;
 switch(i){
 case 0:
  s.tone(0,2330,394,391,65,2,18);s.tone(0,938,1180,1176,18,3,7);
  s.tone(0,490,1529,1529,11);s.grit(0,393,807,17);break;
 case 1:
  s.tone(0,2496,392,392,55,1,91);s.tone(0,2480,396,394,14,1,185);
  s.tone(0,1610,785,784,16);s.tone(0,650,1976,1976,9);break;
 case 2:
  s.tone(0,1794,394,391,63,2,21);s.tone(12,920,785,782,27,2,15);
  s.tone(0,450,1176,1176,7);s.grit(0,140,3,29);break;
 case 3:
  s.tone(0,2476,389,394,72,1,215);s.tone(38,2020,780,786,14,2,190);
  s.tone(325,2108,1171,1180,8,1,81);s.grit(0,2170,45,13,4);break;
 case 4:
  s.tone(0,2496,392,392,56,1,50);s.tone(0,2181,980,980,16,2,42);
  s.tone(0,1812,1572,1572,13);s.tone(0,928,2158,2158,6);break;
 case 5:
  s.tone(0,2155,392,392,67,2,18);s.tone(0,1658,1176,1176,19,2,9);
  s.tone(0,947,1960,1960,13);s.grit(0,331,71,32,1);break;
 default:
  s.tone(0,2486,395,392,52,1,270);s.tone(0,2472,392,389,35,1,61);
  s.tone(0,2362,787,784,18,1,112);break;
 }
 return s;
}
MARBLE_SAMPLES(lead,voice);
#undef MARBLE_SAMPLES
constexpr auto accompaniment(int i){
 Sound<5088> s;
 if(i==0){
  s.tone(0,5062,197,196,46,2,32);s.tone(0,3082,393,392,33,2,14);
  s.tone(0,2287,589,588,14,2,42);s.grit(0,192,48,22);
 }else if(i==1){
  s.tone(0,5088,196,196,50,1,570);s.tone(0,5088,392,392,27,1,504);
  s.tone(0,4876,295,294,19,1,813);s.tone(0,4268,591,588,9,1,803);
 }else{
  s.tone(0,4208,196,196,68,2,39);s.tone(0,3808,392,392,32);
  s.tone(0,3172,588,588,20);s.grit(0,697,25,33,1,2);
 }
 return s;
}
static constexpr auto pluck=accompaniment(0),pad=accompaniment(1),pulse=accompaniment(2);
static constexpr Clip bass[]={pluck.clip(),pad.clip(),pulse.clip()};

struct Score {
 uint16_t stepMs;
 uint8_t span,patch;
 uint16_t scale[10];
 char low[33];
 char tune[16][9];
};
static constexpr Score songs[]={
 {267,8,0,{294,330,370,392,440,494,554,587,659,740},
  "15154625" "13644251" "64421565" "15462351",
  {"3.5.6.53","2..31...","4.6..864","5..3.2..",
   "3.5.9.85","6..53...","2.4..642","5..3.1..",
   "6...865.","4.6.5.4.","3..5.685","9...85..",
   "3.5.6.53","4..6.865","24.3.2..","1......."}},
 {365,8,1,{330,370,392,440,494,523,587,659,740,784},
  "15635641" "15635125" "63411563" "42635151",
  {"5....3..","8..7..5.","3...56..","4..31...",
   "5..3.2..","8.7..5..","9...A.8.","7.......",
   "8...A.9.","6...5.3.","5....3..","8..7..5.",
   "4.6.5...","3....2..","5..3..2.","1......."}},
 {218,8,0,{247,277,294,330,370,392,440,494,554,587},
  "15516725" "15344651" "46635346" "15512451",
  {"1..53.2.","5.7..5.2","6.38..7.","2.4.5...",
   "1..53.2.","3.5..6.8","4..6.53.","2.51....",
   "4.6..8.6","A..98.6.","5.7..9.8","6..53...",
   "1..53.2.","5.78..5.","24.6.4.2","5..31..."}},
 {262,6,0,{349,392,440,466,523,587,659,698,784,880},
  "15461525" "15462351" "64354125" "15462351",
  {"3.5.65","4..6..","8.953.","2...1.",
   "3.5.65","4..68.","2.3.52","1.....",
   "6.8.96","5..3..","4..68.","9.8.5.",
   "3.5.65","4..68.","2.3.52","1....."}},
 {342,6,1,{262,294,330,370,392,440,494,523,587,659},
  "12631555" "12635321" "35126355" "12631521",
  {"3..4.5","8...6.","5.4..2","5.....",
   "3..4.5","8..9.A","7...5.","2..1..",
   "7..9..","8.5.4.","6..8.A","9..75.",
   "3..4.5","8...6.","5.4..2","1....."}},
 {207,8,2,{277,311,330,370,415,440,494,554,622,659},
  "15156745" "15356451" "46157525" "15156451",
  {"1.15..3.","2..51.2.","6.68..7.","4..52...",
   "1.15..3.","5..3.8..","6.4..321","5..1....",
   "4.46..8.","3..5.8.9","7..5.7.8","2..4.52.",
   "1.15..3.","2..51.2.","6.4..321","5..1...."}},
 {305,8,1,{294,330,370,392,440,494,523,587,659,740},
  "15741645" "15745141" "63157445" "15745241",
  {"1..5.8..","7....4..","3..5..6.","4..2....",
   "1..5.8..","7.9..8..","5..3..1.","4..3....",
   "6..8.95.","3....5..","7..9.84.","6..5....",
   "1..5.8..","7....4..","5..3..2.","4..31..."}}
};
constexpr int degree(char note){return note=='A'?9:note-'1';}
constexpr bool valid(){
 for(const auto& song:songs){
  for(char note:song.low)if(note&&(degree(note)<0||degree(note)>9))return false;
  for(int k=0;k<16;k++){
   if(song.tune[k][song.span])return false;
   for(int i=0;i<song.span;i++){
    char note=song.tune[k][i];
    if(note!='.'&&(degree(note)<0||degree(note)>9))return false;
   }
  }
 }
 return true;
}
static_assert(valid(),"Marble score error");
}

struct Mixer {
 uint32_t next=0,fxAt=0,rollAt=0;
 uint8_t track=0,step=0,active=0,master=0,grain=0,surface=0,bed=0;
 Cue recent=Cue::Silent;
 bool alternate=false;
};
static Mixer mixState;
static_assert(sizeof(Mixer)<=24);
constexpr uint8_t leadA=2,contact=3,leadB=4,under=5,floorNoise=6;
static void stop(int channel){
 auto& mask=mixState.active;
 if(mask&(1u<<channel)){M5.Speaker.stop(channel);mask&=~(1u<<channel);}
}

static uint8_t fader(int amount){
 const int allowance=amount>=85?55:amount*11/17;
 const int released=11*int(profile.volume)/20;
 const int gain=amount+(allowance>released?allowance-released:0);
 return uint8_t((gain*(255*profile.volume/100)+127)/255);
}
static bool play(timbre::Clip c,int channel,int rate,int volume,bool loop=false){
 M5.Speaker.setChannelVolume(channel,fader(volume));
 if(!M5.Speaker.playRaw(c.pcm,c.count,rate,false,loop?0:1,channel,true))return false;
 mixState.active|=1u<<channel;
 return true;
}
static void score(unsigned t){
 auto& m=mixState;
 const int id=request.world;
 if(!request.music||m.track!=id+1){
  stop(leadA);stop(leadB);stop(under);
  m.track=0;
  if(!request.music)return;
  m.track=id+1;m.step=0;m.next=t;
 }
 if(int32_t(t-m.next)<0)return;
 const auto& song=timbre::songs[id];

 if(t-m.next>=song.stepMs)m.next=t;
 const int bar=m.step/song.span,here=m.step%song.span;
 const char note=song.tune[bar][here];
 if(!here||here==song.span/2){
  unsigned freq=song.scale[timbre::degree(song.low[bar*2+int(here!=0)])];
  while(freq>=342)freq/=2;
  play(timbre::bass[song.patch],under,(8192u*freq+98)/196,here?80:95);
 }
 if(note!='.'){
  unsigned freq=song.scale[timbre::degree(note)];
  int gain=here==0?106:(here&1)?93:101;
  int old=m.alternate?leadA:leadB;
  if(m.active&(1u<<old))M5.Speaker.setChannelVolume(old,fader(53));
  m.alternate=!m.alternate;
  play(timbre::lead[id],m.alternate?leadA:leadB,(8192u*freq+196)/392,gain);
 }
 if(++m.step==song.span*16)m.step=0;
 m.next+=song.stepMs;
}
static void friction(uint32_t t){
 auto& m=mixState;

 int speed=request.speed;
 if(speed<(m.grain?3:6)){
  stop(floorNoise);m.grain=0;return;
 }
 int target=42+speed*65/100;
 int band=1+speed/17;
 int delta=speed-(int(m.grain)-1)*17;
 bool restart=!m.grain||request.world!=m.surface;
 if(restart||((delta< -4||delta>20)&&t-m.rollAt>=96)){
  if(play(timbre::roll[request.world],floorNoise,4800+900*band,target,true)){
   m.grain=band;m.surface=request.world;m.rollAt=t;m.bed=target;
  }
 }else if(target+3<m.bed||target>m.bed+3){
  m.bed=target;
  M5.Speaker.setChannelVolume(floorNoise,fader(m.bed));
 }
}
static void effect(uint32_t t){
 auto& m=mixState;
 Cue id=request.effect;
 if(id==Cue::Silent)return;
 request.effect=Cue::Silent;

 const uint32_t age=t-m.fxAt;
 if(priority(id)<=2&&m.recent!=Cue::Silent&&
   ((m.recent==id&&age<75)||(priority(m.recent)>2&&age<380&&M5.Speaker.isPlaying(contact))))return;
 auto clip=id==Cue::Impact?timbre::impact[request.world]:timbre::effects[id];
 unsigned pitch=id==Cue::Impact?7380+request.strength*14:8192;
 if(play(clip,contact,pitch,70+request.strength*62/100)){
  m.fxAt=t;m.recent=id;
 }
}
static bool pending(){return profile.volume&&(request.effect!=Cue::Silent||request.music||request.speed>=6);}
static void pump(bool allow){
 const bool voice=voice50::active();
 if(voice||M5.Mic.isRunning()||!M5.Speaker.isRunning()){
  mixState={};
  if(voice||!allow||!profile.volume||alertPending)hush();
  return;
 }
 if(!allow||!profile.volume||alertPending){
  for(int ch=leadA;ch<=floorNoise;ch++)stop(ch);
  mixState={};hush();return;
 }
 if(!audio::powered||audio::ramp.busy())return;

 if(mixState.master&&mixState.master!=profile.volume){
  for(int ch=leadA;ch<=floorNoise;ch++)stop(ch);
  mixState={};
 }
 if(mixState.master!=profile.volume&&pending())mixState.master=profile.volume;
 uint32_t t=millis();
 score(t);friction(t);effect(t);
}
}
