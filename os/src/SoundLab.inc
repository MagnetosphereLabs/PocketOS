#include "LabRaster.h"
namespace lab90 {
namespace {
enum Mode:uint8_t {Spectrum,Waveform,Graph,Frequency,Level,Tone,Sweep,Noise,Choices};
constexpr const char* names[]={"Spectrum","Waveform","Spectrogram","Frequency","Level","Tone","Sweep","Noise"};
constexpr const char* colors[]={"White","Pink","Brown"};
constexpr int durations[]={2,5,10,20,30};
constexpr int steps[]={1,5,10,50,100,500};
constexpr int lo=20,hi=10000;
#include "LabDSP.inc"
struct Preferences {
 int16_t hz=440,start=100,end=6000;
 int8_t gain=24,zoom=1,color=0,step=2,length=1,level=2;
 bool latch=false;
};
struct State {
 Analyzer analyzer;
 Generator synth;
 Preferences pref;
 Mode mode=Spectrum;
 bool hold=false,frozen=false,playing=false,received=false,connected=false,setup=false;
 bool smooth=true,dirty=true,typing=false,linkError=false,animating=false;
 int row=0,typed=0,direction=1;
 tuneUI::Scroll scroll;
 uint32_t frame=0,last=0,change=0;
 void animate(uint32_t now,int dir=1){
  change=now;direction=dir;animating=smooth;dirty=true;
 }
 bool listening()const{return mode<Tone;}
 int itemCount()const{return mode==Sweep?4:mode==Level?1:mode==Tone?3:mode==Frequency?1:mode==Graph?1:2;}
 void clearPeaks(){
  analyzer.best=-96;analyzer.strongest=0;
  std::memset(analyzer.peak,0,sizeof analyzer.peak);
 }
 void resetSignal(){

  new(&analyzer) Analyzer{};
  received=false;
 }
 void enable(bool play){
  playing=play;dirty=true;linkError=false;
  if(!play)return;
  synth=Generator{};
  synth.freq=mode==Sweep?pref.start:pref.hz;
  if(mode==Sweep){
   synth.limit=speakerRate*durations[pref.length];
   synth.ratio=logf(float(pref.end)/pref.start)/synth.limit;
  }
 }
 bool editable()const{return mode==Tone?(!setup||row==0):mode==Sweep&&setup&&row<2;}
 void setHz(int value){
  if(mode==Tone){pref.hz=value;synth.freq=value;}
  else if(row==0)pref.start=value;
  else pref.end=value;
 }
 void changeItem(int d){
  auto& p=pref;
  if(listening()){
   if(mode==Level||mode==Frequency||(mode==Spectrum&&row==1)){p.latch=!p.latch;clearPeaks();}
   else if(mode==Waveform&&row==1)p.zoom=(p.zoom+3+d)%3;
   else p.gain=std::clamp(p.gain+6*d,-12,36);
  }else if((mode==Tone&&row==2)||(mode==Sweep&&row==3)||(mode==Noise&&row==1))
   p.level=std::clamp(p.level+d,1,5);
  else if(mode==Noise)p.color=(p.color+3+d)%3;
  else if(mode==Sweep&&(row==2||!setup))p.length=(p.length+d+5)%5;
  else if(mode==Tone&&row==1)p.step=(p.step+6+d)%6;
  else setHz(std::clamp((mode==Tone?p.hz:row==0?p.start:p.end)+d*(mode==Tone?steps[p.step]:50),lo,hi));
 }
};
static_assert(sizeof(State)<=3456,"Sound Lab working set");
static native04::Block<State> block(native04::SoundLab);
static State* live=nullptr;
static Preferences defaults;
}
bool ready(){return block.ready();}
void park(){if(!live)block.reset();}
void open(uint32_t now,bool smooth){
 if(!ready())return;
 live=block.get();live->pref=defaults;live->smooth=smooth;live->frame=live->last=now;
 live->animate(now);
}
void leave(){
 if(live){defaults=live->pref;live->resetSignal();live=nullptr;}
 park();
}
bool active(){return live&&!live->frozen&&!live->setup&&(live->listening()?!live->hold:live->playing);}
bool input(){return live&&live->listening();}
void freeze(bool on,uint32_t now){
 if(!live||live->frozen==on)return;
 auto& s=*live;s.frozen=on;s.last=now;s.connected=false;s.analyzer.fill=0;s.dirty=true;

 if(on)s.enable(false);
}
void available(bool on){
 if(live){live->connected=on;live->linkError=!on;live->dirty=true;}
}
void select(int n,uint32_t now){
 if(!live||unsigned(n)>=Choices)return;
 auto& s=*live;
 s.mode=Mode(n);s.row=0;s.hold=s.setup=s.typing=false;s.enable(false);
 s.connected=false;s.last=now;s.resetSignal();s.animate(now);
}
void sample(const int16_t* blockIn,unsigned n){
 if(!active()||!input()||!blockIn||!n)return;
 auto& s=*live;auto& a=s.analyzer;
 s.received=s.connected=true;s.linkError=false;
 for(unsigned i=0;i<n;i++){
  a.x[a.fill++]=blockIn[i];
  if(a.fill==samples){
   a.analyze(s.mode,s.pref.gain,s.pref.zoom,s.pref.latch);
   s.dirty=true;
  }
 }
}
void render(int16_t* out,unsigned n){
 if(!n||!out)return;
 if(!active()||input()){std::memset(out,0,n*sizeof *out);return;}
 auto& s=*live;auto& g=s.synth;
 float gain=1450.f*s.pref.level;
 for(unsigned i=0;i<n;i++){
  if(g.limit&&g.rendered>=g.limit){
   std::memset(out+i,0,(n-i)*sizeof *out);s.playing=false;s.dirty=true;break;
  }

  if(g.limit&&g.rendered%24==0)g.freq=s.pref.start*expf(g.ratio*g.rendered);
  const float x=s.mode==Noise?g.noise(s.pref.color):g.tone();
  g.envelope=std::min(1.f,g.envelope+1.f/240);
  if(g.limit)g.envelope=std::min(g.envelope,(g.limit-g.rendered)*(1.f/240));
  out[i]=int16_t(x*g.envelope*gain);
  ++g.rendered;
 }
}
bool tick(uint32_t now){
 if(!live||live->frozen)return false;
 auto& s=*live;
 if(s.received){s.last=now;s.received=false;}
 if(active()&&input()&&now-s.last>550&&!s.linkError){available(false);s.analyzer.fill=0;}
 if(now-s.frame<16)return false;
 if(!s.dirty&&!s.animating&&!s.scroll.tick(now,s.frame)&&
    !(s.playing&&(s.smooth||now-s.frame>=80)))return false;
 s.frame=now;s.dirty=false;
 if(now-s.change>=215)s.animating=false;
 return true;
}
bool back(uint32_t now){
 if(!live)return false;
 auto& s=*live;
 if(s.typing){s.typing=false;s.dirty=true;return true;}
 if(s.setup){s.setup=false;s.row=0;s.last=now;s.animate(now,-1);return true;}
 if(s.hold||s.playing){s.enable(false);s.hold=false;s.last=now;return true;}
 return false;
}
void key(int k,uint32_t now){
 if(!live||live->frozen)return;
 auto& s=*live;s.dirty=true;
 const int d=(k==PShell::RIGHT)-(k==PShell::LEFT),dy=(k==PShell::DOWN)-(k==PShell::UP);
 if(k>='0'&&k<='9'&&s.editable()){
  if(!s.typing){s.typed=0;s.typing=true;}
  if(s.typed<10000)s.typed=s.typed*10+k-'0';
  return;
 }
 if(s.typing){
  if(k==8){s.typed/=10;if(!s.typed)s.typing=false;}
  if(k==13&&s.typed>=lo&&s.typed<=hi){s.setHz(s.typed);s.typing=false;}
  return;
 }
 if(k==9){
  if(s.setup){back(now);return;}
  s.setup=true;s.row=0;s.scroll={};s.enable(false);s.analyzer.fill=0;s.animate(now);
  return;
 }
 if(s.setup){
  if(k==13){back(now);return;}
  if(dy&&s.itemCount()>1){
   s.row=(s.row+dy+s.itemCount())%s.itemCount();
   if(s.smooth)s.scroll.start(dy,now);
  }
  if(d)s.changeItem(d);
  return;
 }
 if(d){select((s.mode+Choices+d)%Choices,now);s.direction=d;return;}
 if(dy){if(s.mode==Sweep&&s.playing)s.enable(false);s.changeItem(-dy);return;}
 if(k==8){s.clearPeaks();return;}
 if(k==13||k==' '||k=='a'||k=='A'){
  if(s.listening()){
   s.hold=!s.hold;s.last=now;s.analyzer.fill=0;s.connected=false;
  }else s.enable(!s.playing);
 }
}
namespace {
using namespace ui;
void setupView(Scene& c,State& s,uint32_t now){
 using namespace tuneUI;
 const auto& p=s.pref;
 header(c,names[s.mode],"Options");
 selector(c);
 for(int d=-2;d<=2;d++){
  int count=s.itemCount(),i=(d+count*2+s.row)%count;
  if(count<=2&&(d+s.row<0||d+s.row>=count))continue;
  int dy=27*d+s.scroll.offset(now);
  const char* label="Peak hold";
  char val[30];
  std::snprintf(val,sizeof val,"%s",p.latch?"On":"Off");
  if(s.listening()){
   if(!i&&s.mode!=Level&&s.mode!=Frequency){
    label="Display gain";std::snprintf(val,sizeof val,"%+d dB",p.gain);
   }else if(s.mode==Waveform){
    label="Window";std::snprintf(val,sizeof val,"%.2f ms",4.25f*(1<<p.zoom));
   }
  }else if(s.mode==Tone&&i==1){
   label="Step";std::snprintf(val,sizeof val,"%d Hz",steps[p.step]);
  }else if((s.mode==Tone&&!i)||(s.mode==Sweep&&i<=1)){
   label=s.mode==Tone?"Frequency":i?"End":"Start";
   std::snprintf(val,sizeof val,"%d Hz",!d&&s.typing?s.typed:s.mode==Tone?p.hz:i?p.end:p.start);
  }else if(s.mode==Sweep&&i==2){
   label="Duration";std::snprintf(val,sizeof val,"%d s",durations[p.length]);
  }else if(s.mode==Noise&&!i){
   label="Color";std::snprintf(val,sizeof val,"%s",colors[p.color]);
  }else{
   label="Output";std::snprintf(val,sizeof val,"%d / 5",p.level);
  }
  choice(c,dy,label,val);
 }
 footer(c,s.typing?"20 - 10000 Hz    Enter = Apply":s.editable()?"Type Hz    Enter = Done":"Arrows = Adjust    Enter = Done");
}
void readout(char* b,size_t n,float f){
 if(f<1)std::snprintf(b,n,"-- Hz");
 else std::snprintf(b,n,"%.1f Hz",f);
}
void curve(Scene& c,const State& s,uint32_t now,int x,int reveal){
 const Color teal=tuneUI::green(c);
 const int span=69;
 int before=69;
 const float gain=s.listening()?exp2f(s.pref.gain*(1.f/6.0206f))/32768:0;
 const float toneTurns=s.mode==Tone?1.2f+log2f(s.pref.hz/20.f)*.56f:0;
 for(int i=0;i<span&&i*15<=reveal*(span-1);++i){
  float value=0;
  if(s.listening())value=std::clamp(s.analyzer.trace[i]*gain,-1.f,1.f);
  else{
   unsigned offset=s.playing&&s.smooth?now/2:0;
   if(s.mode==Noise){
    auto hex=[](unsigned t){t=(t^(t>>10))*0x45d9f3b;t^=t>>16;return int(t&1023)-512;};
    unsigned j=i+offset/35;
    value=hex(j)*(1.f/600);
    if(s.pref.color)value=.6f*value+.4f*hex(j/4)*(1.f/600);
    if(s.pref.color==2)value=.45f*value+.55f*hex(j/7)*(1.f/600);
   }else{
    float turns=s.mode==Sweep?1.f+i*.052f:toneTurns;
    value=.67f*sine(unsigned(turns*i*(512.f/68))+offset);
   }
  }
  int y=69-int(std::round(value*(s.listening()?31.f:17.f)));
  if(i)c.line(x+3*i-3,before,x+3*i,y,mix(c.accent,teal,i*15/68));
  before=y;
 }
}
}
void draw(ui::Scene& c,uint32_t now){
 if(!live)return;
 using namespace ui;
 auto& s=*live;const auto& a=s.analyzer;
 const int age=s.smooth?int(std::min(216u,now-s.change)):216;
 int tail=216-age;
 const int dx=s.direction*(tail*tail*14/46656);
 const int reveal=15-tail*tail*15/46656;
 if(s.setup)setupView(c,s,now);
 else{
  const Color line=mix(c.bg,c.muted,4),green=tuneUI::green(c),amber=tuneUI::amber(c);
  const Color warning=c.focus==rgb(0xffffff)?rgb(0xb21f38):rgb(0xff7995);
  char right[28],t[36];
  if(s.hold)std::strcpy(right,"Frozen");
  else if(s.linkError)std::strcpy(right,"Unavailable");
  else if(s.listening()&&!a.pass)std::strcpy(right,"Listening");
  else if(s.mode==Waveform)std::snprintf(right,sizeof right,"%+d dB",s.pref.gain);
  else if(s.mode==Frequency)std::strcpy(right,"Dominant");
  else if(s.mode==Level)std::strcpy(right,a.clipped?"Clipping":"Relative");
  else if(s.listening())readout(right,sizeof right,a.hz);
  else if(s.mode==Sweep)std::snprintf(right,sizeof right,"%d s",durations[s.pref.length]);
  else std::strcpy(right,s.playing?"Playing":"Ready");
  c.text(10,12,names[s.mode],Bold,c.fg,126);
  c.text(230,12,right,Nav,s.linkError||(!s.hold&&s.mode==Level&&a.clipped)?warning:c.accent,100,2);
  for(int i=0;i<Choices;i++)
   c.box(17+i*26,25,24,2,i==s.mode?c.accent:line,1);
  for(int x:{10,229}){
   int dir=x==10?1:-1;
   c.line(x+dir*3,23,x,26,c.muted);c.line(x+dir*3,29,x,26,c.muted);
  }
  if(s.mode==Spectrum){
   for(int y:{42,64,86})c.box(10,y,220,1,line);
   for(int i=0;i<bands;i++){
    int height=1+(a.bar[i]*reveal*61)/(15*72),top=(a.peak[i]*reveal*61)/(15*72);
    Color ink=mix(green,c.accent,i*15/bands);
    c.box(13+dx+i*9,98-height,7,height,ink,2);
    if(top>height)c.box(13+dx+i*9,96-top,7,1,amber);
   }
   c.text(11,105,"31 Hz",Mini,c.muted,50);
   c.text(127,105,"750",Mini,c.muted,54,1);
   c.text(228,105,"8 kHz",Mini,c.muted,52,2);
  }else if(s.mode==Graph){
   if(c.n<96&&c.used+packed<=int(sizeof c.words)){
    std::memcpy(c.words+c.used,a.map,packed);
    c.ops[c.n++]={int16_t(8+dx),34,224,72,c.accent,uint16_t(c.used),20,0,0,packed,0,0};
    c.used+=packed;
   }
   c.box(231+dx,34,1,72,c.accent);
  }else if(s.mode==Waveform){
   for(int i=0;i<=6;i++)c.box(18+i*34,34,1,66,line);
   c.box(18,69,204,1,mix(c.bg,c.muted,8));
   curve(c,s,now,18+dx,reveal);
   std::snprintf(t,sizeof t,"%.2f ms",4.25f*(1<<s.pref.zoom));
   c.text(222,105,t,Mini,c.muted,91,2);
  }else if(s.mode==Frequency){
   readout(t,sizeof t,a.hz);c.text(120+dx,57,t,Hero,c.fg,210,1);
   c.box(16,84,208,4,c.plate,2);
   if(a.hz>0){
    int x=std::clamp(int(208*log2f(a.hz/50)/7.32f),0,208)*reveal/15;
    c.box(16,84,x,4,c.accent,2);c.dot(16+x,86,4,green);
   }
   if(s.pref.latch&&a.strongest>0){std::snprintf(t,sizeof t,"Held    %.1f Hz",a.strongest);c.text(120,101,t,Mini,amber,212,1);}
   else{c.text(16,101,"50 Hz",Mini,c.muted,54);c.text(224,101,"8 kHz",Mini,c.muted,60,2);}
  }else if(s.mode==Level){
   std::snprintf(t,sizeof t,"%d dBFS",a.levelDB);
   c.text(120+dx,54,t,Hero,c.fg,214,1);
   int count=std::clamp(32+a.levelDB/3,0,32)*reveal/15;
   int peak=std::clamp(31+(s.pref.latch?a.best:a.peakDB)/3,0,31);
   for(int i=0;i<32;i++){
    const Color ink=i>=30?warning:i>=26?amber:green;
    c.box(9+i*7,76,5,14,i<count?ink:i==peak?c.fg:c.plate,2);
   }
   std::snprintf(t,sizeof t,"%s peak   %d dBFS",s.pref.latch?"Held":"Frame",s.pref.latch?a.best:a.peakDB);
   c.text(120,102,t,Mini,c.muted,212,1);
  }else{
   if(s.mode==Noise)std::snprintf(t,sizeof t,"%s noise",colors[s.pref.color]);
   else if(s.mode==Sweep&&!s.playing)std::snprintf(t,sizeof t,"%d - %d Hz",s.pref.start,s.pref.end);
   else std::snprintf(t,sizeof t,"%d Hz",s.typing?s.typed:s.mode==Tone?s.pref.hz:int(std::lround(s.synth.freq)));
   c.text(120+dx,45,t,Bold,s.typing?amber:c.fg,216,1);
   curve(c,s,now,18+dx,reveal);
   if(s.mode==Sweep&&s.playing){
    c.box(17,97,206,4,c.plate,2);c.box(17,97,int(s.synth.rendered*206/s.synth.limit),4,green,2);
   }else{
    const char* adjust=s.mode==Tone?"Type Hz":s.mode==Sweep?"Up/Down = Time":"Up/Down = Color";
    c.text(120,100,s.typing?"20 - 10000 Hz":adjust,Mini,c.muted,204,1);
   }
  }
  tuneUI::footer(c,s.typing?"Enter = Apply    Esc = Cancel":s.listening()?
   (s.hold?"Enter = Live    Tab = Options":"Enter = Freeze    Tab = Options"):
   (s.playing?"Enter = Stop    Tab = Options":"Enter = Play    Tab = Options"));
 }
 if(reveal<15)c.luminance=uint8_t(128+reveal*127/15);
}
}
