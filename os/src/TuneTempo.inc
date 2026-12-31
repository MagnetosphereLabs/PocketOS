namespace metro {
namespace beat {
constexpr unsigned sampleRate=24000,period=60*sampleRate;
constexpr unsigned sounds=4,tones=3;
constexpr unsigned clickLength=720;
constexpr int wave(unsigned phase){
 int p=(phase>>16)&32767;
 int y=(p*(32768-p))>>14;
 y+=((y*(16384-y))>>14)*23/100;
 return phase>>31?-y:y;
}

struct Hits {
 int16_t pcm[sounds][tones][clickLength]{};
 constexpr Hits(){
  unsigned freq[sounds]={1040,1530,860,1970};
  for(unsigned j=0;j<sounds;j++)for(unsigned k=0;k<tones;k++){
   unsigned hz=freq[j]*(k==0?127:k==1?100:78)/100;
   unsigned a=0,b=0,seed=8571;
   int prev=0;
   for(unsigned i=0;i<clickLength;i++){
    seed=seed*1664525+1013904223;
    int white=int(seed>>17)-16384;
    int edge=(white-prev)/2;prev=white;
    int env=int((clickLength-i)*1024/clickLength);
    env=env*env/1024;
    int snap=std::max(0,112-int(i));
    a+=(hz+unsigned((j==0?4:1)*snap))*178957u;
    b+=((hz*(j==1?167:223))/100)*178957u;
    int x=j==0?(wave(a)*6+wave(b)*2+edge*snap/60)/9:
          j==1?(wave(a)*3+wave(b)*3+edge*5)/10:
          j==2?wave(a)*9/10:(wave(a)*3+edge*7)/9;
    if(j==1||j==3)env=env*env/1024;
    if(j==3)env=env*env/1024;
    const int attack=std::min(8,int(i));
    pcm[j][k][i]=int16_t((x*env/1024)*attack/8*(k==0?100:k==1?78:50)/100);
   }
  }
 }
};
constexpr Hits hits{};
struct Meter {const char* label;uint8_t beats;};
constexpr Meter meters[]={{"2/4",2},{"3/4",3},{"4/4",4},{"5/4",5},{"6/8",6},{"7/8",7},{"9/8",9},{"12/8",12}};
constexpr unsigned trainStep[]={0,1,2,5,10},bars[]={1,2,4,8,16};
constexpr const char* voices[]={"Wood","Rim","Soft","Tick","Silent"};
constexpr const char* accents[]={"Off","First","Groups"};
struct State {
 tuneUI::Scroll scroll;
 uint16_t bpm=120,limit=180;
 uint8_t meter=2,divide=1,sound=0,accent=2,ramp=0,every=2;
 unsigned phase=0,beat=0,bar=0,part=0;
 unsigned clip=clickLength,voice=0;
 uint32_t last=0,frame=0,tapped=0,typedAt=0,blink=0,renderAt=0;
 unsigned typed=0;
 uint16_t gaps[6]{};
 int8_t row=0;
 uint8_t taps=0;
 bool right=false,trigger=true,running=false,frozen=false,setup=false,flashed=false,hasTap=false,typing=false;
 bool rendered=false;
 void reset(){
  phase=beat=bar=part=0;right=false;trigger=true;clip=clickLength;rendered=false;
 }
 void pulse(){
  if(part){voice=2;}
  else if(!accent){voice=1;}
  else if(!beat){voice=0;}
  else if(accent==2&&meter>=4&&(meter==5?(beat==2||beat==4):!(beat%3))){voice=0;}
  else voice=1;
  clip=0;trigger=false;
 }
 void tempo(int v){bpm=std::clamp(v,20,300);}
 void tap(uint32_t now){
  unsigned gap=now-tapped;
  if(hasTap&&gap<150)return;
  typed=0;typing=false;
  if(!hasTap||gap>3200)taps=0;
  else{
   if(taps&&(gap*3<gaps[0]*2u||gap*2>gaps[0]*3u))taps=0;
   for(unsigned i=5;i;i--)gaps[i]=gaps[i-1];
   gaps[0]=gap;
   if(taps<6)++taps;
   unsigned sum=0,lo=3201,hi=0;
   for(unsigned i=0;i<taps;i++){
    sum+=gaps[i];lo=std::min(lo,unsigned(gaps[i]));hi=std::max(hi,unsigned(gaps[i]));
   }
   unsigned n=taps;
   if(n>=4){sum-=lo+hi;n-=2;}
   tempo((60000*n+sum/2)/sum);
  }
  tapped=now;hasTap=true;

  if(running){
   if(phase>period/2){right=!right;beat=(beat+1)%meters[meter].beats;}
   trigger=(trigger&&!part)||phase>period/2||phase>unsigned(bpm)*sampleRate/12;
   phase=part=0;
  }
 }
 void next(){
  if(++part==divide){
   phase-=period;part=0;
   right=!right;
   if(++beat==meters[meter].beats){
    beat=0;
    if(++bar>=bars[every]){
     bar=0;
     if(ramp&&bpm<limit)bpm=uint16_t(std::min(unsigned(limit),bpm+trainStep[ramp]));
    }
   }
  }
  trigger=true;
 }

 void advance(int16_t* dst,unsigned n){
  while(n){
   if(trigger)pulse();
   unsigned edge=period/divide*(part+1);
   unsigned run=std::min(n,(edge-phase+bpm-1u)/bpm);
   unsigned play=std::min(run,clickLength-clip);
   if(dst){
    if(play)std::memcpy(dst,hits.pcm[sound][voice]+clip,play*2);
    std::memset(dst+play,0,2*(run-play));
    dst+=run;
   }
   clip+=play;n-=run;phase+=run*bpm;
   if(phase>=edge)next();
  }
 }
 void change(int delta){
  switch(row){
   case 0:meter=uint8_t((meter+8+delta)%8);beat=bar=0;break;
   case 1:divide=uint8_t(1+(divide-1+4+delta)%4);part=phase/(period/divide);break;
   case 2:accent=uint8_t((accent+3+delta)%3);break;
   case 3:sound=uint8_t((sound+5+delta)%5);clip=clickLength;break;
   case 4:ramp=uint8_t((ramp+5+delta)%5);bar=0;break;
   case 5:every=uint8_t((every+5+delta)%5);bar=0;break;
   case 6:limit=uint16_t(std::clamp(int(limit)+5*delta,20,300));break;
  }
 }
};
static_assert(sizeof(State)<128,"metronome state");
static native04::Block<State> memory(native04::Metronome);
static State* view=nullptr;
}
bool ready(){return beat::memory.ready();}
void park(){if(!beat::view)beat::memory.park();}
void open(uint32_t now){
 using namespace beat;
 if(!ready())return;
 view=memory.get();
 auto& m=*view;
 m.running=m.setup=m.frozen=m.flashed=m.hasTap=m.typing=false;
 m.last=m.frame=now;m.reset();
}
void leave(){
 if(beat::view)beat::view->running=false;
 beat::view=nullptr;park();
}
void freeze(bool on,uint32_t now){
 if(auto s=beat::view;s&&s->frozen!=on){
  s->last=now;s->frozen=on;s->clip=beat::clickLength;
  s->typing=s->hasTap=s->rendered=s->flashed=false;
  s->renderAt=now;
 }
}
bool active(){auto s=beat::view;return s&&s->running&&!s->frozen;}
bool audible(){return active()&&beat::view->sound<beat::sounds;}
void render(int16_t* block,unsigned n){
 if(!n||!block)return;
 if(!audible()){std::memset(block,0,n*2);return;}
 auto& m=*beat::view;
 m.rendered=true;m.advance(block,n);
}
bool tick(uint32_t now){
 auto* s=beat::view;
 if(!s||s->frozen)return false;
 auto& m=*s;
 unsigned dt=std::min(1000u,unsigned(now-m.last));m.last=now;
 bool repaint=m.setup&&m.scroll.tick(now,m.frame);
 if(m.typing&&uint32_t(now-m.typedAt)>1050){
  m.typing=false;
  if(m.typed>=20&&m.typed<=300)m.tempo(m.typed);
  repaint=true;
 }
 if(m.flashed&&now-m.blink>1200){m.flashed=false;repaint=true;}
 if(m.running){
  if(m.rendered){m.renderAt=now;m.rendered=false;}
  else if(!audible()||now-m.renderAt>=56)m.advance(nullptr,dt*(beat::sampleRate/1000));
  repaint|=!m.setup&&now-m.frame>=16;
 }
 if(repaint)m.frame=now;
 return repaint;
}
bool back(uint32_t){
 auto m=beat::view;
 if(!m)return false;
 if(m->setup){m->setup=false;return true;}
 if(m->typing){m->typing=false;return true;}
 return false;
}
void key(int k,uint32_t now){
 using namespace beat;
 if(!view||view->frozen)return;
 auto& m=*view;
 bool enter=k==13||k=='a'||k=='A';
 bool up=k==PShell::UP,down=k==PShell::DOWN,left=k==PShell::LEFT,right=k==PShell::RIGHT;
 if(k==9){
  m.setup=!m.setup;m.scroll={};m.row=0;m.typing=false;m.flashed=false;return;
 }
 if(m.setup){
  if(up||down){
   int d=down?1:-1;m.scroll.start(d,now);
   m.row=int8_t((m.row+7+d)%7);
  }
  if(left||right)m.change(right?1:-1);
  if(enter)m.setup=false;
  return;
 }
 if(k==' '){m.tap(now);m.flashed=true;m.blink=now;return;}
 if(k>='0'&&k<='9'){
  if(!m.typing||m.typed>=100||now-m.typedAt>1050)m.typed=0;
  m.typed=m.typed*10+k-'0';m.typing=true;m.typedAt=now;
  m.flashed=m.hasTap=false;
  return;
 }
 if(k==8&&m.typing){m.typed/=10;if(!m.typed)m.typing=false;return;}
 if(enter&&m.typing){
  if(m.typed>=20&&m.typed<=300){m.tempo(m.typed);m.typing=false;}
  return;
 }
 if(enter){
  m.running=!m.running;
  m.reset();m.last=m.renderAt=now;
 }else if(left||right||up||down){
  m.tempo(int(m.bpm)+(left?-5:right?5:up?1:-1));
  m.hasTap=m.typing=m.flashed=false;
 }
}
}
