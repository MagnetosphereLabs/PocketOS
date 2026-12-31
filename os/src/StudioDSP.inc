namespace dsp {
constexpr int partials[Shapes][12]={
 {100}, {100,23,10, 5, 2}, {100,55,31,14,10,6,3}, {36,62,91,46,61,21,15,24,8,8,5},
 {56,19,70,11, 6,80,11,23,15}, {100,6,51,4,29,2,15,1,8,0,5}, {90,71,22,48,8,18,4,19},
 {85,65,6,42,23,3,15,9,5,9,5}, {100,46,12,15,17,4,3,6}, {84,55,57,19,38,18,14,23,5,15,9,10},
 {53,90,68,20,42,14,29,35,10,11,7,10}, {100,18,4,2}, {78,82,52,40,31,19,15,10,6,4,3},
 {100,50,33,25,20,17,14,12,11,10,9,8}, {100,0,33,0,20,0,14,0,11,0,9},
 {72,49,27,0,-17,-17,-11,0,9,10,6}, {100,0,-11,0,4,0,-2,0,1},
 {78,11,13,61,24,3,63,5,6,4,18}, {80,15,3,4,55,3,8,11,37,5,5,63}
};

constexpr int wave(int phase){
 int t=phase&127;
 int v=t*(128-t);
 v-=v*(4096-v)*230/4194304;
 return phase&128?-v:v;
}
template<int band>struct Bank{
 int16_t item[Shapes][257]{};
 constexpr Bank(){
  for(int s=0;s<Shapes;s++){
   int peak=1;
   int temp[256]{};
   for(int x=0;x<256;x++){
    int sum=0;
    for(int h=1;h<=band;h++)sum+=wave(h*x)*partials[s][h-1];
    temp[x]=sum/32;
    int m=temp[x]>=0?temp[x]:-temp[x];if(peak<m)peak=m;
   }
   for(int x=0;x<=256;x++)item[s][x]=int16_t(temp[x&255]*14000/peak);
  }
 }
};
constexpr Bank<12> low;
constexpr Bank<8> high;
constexpr Bank<5> top;
constexpr Bank<4> air;
constexpr const int16_t* table(Shape which,int midi){
 return midi<=92?midi<=80?low.item[which]:midi<=86?high.item[which]:top.item[which]:air.item[which];
}
inline int read(const int16_t* t,uint32_t p){
 int ix=p>>24,frac=(p>>16)&255;
 int v=t[ix];return v+((t[ix+1]-v)*frac>>8);
}
constexpr uint32_t inc(float hz){return uint32_t(hz*(4294967296.f/Hz)+.5f);}
constexpr uint32_t pitch(int key){
 constexpr float base[12]={261.625565f,277.182631f,293.664768f,311.126984f,329.627557f,349.228231f,
  369.994423f,391.995436f,415.304698f,440,466.163762f,493.883301f};
 return inc(base[key%12]*float(1<<(key/12))/32.f);
}
constexpr unsigned attackMs(int v){return 1+v*v*14/100;}
constexpr unsigned decayMs(int v){return 16+v*v*32/100;}
constexpr unsigned releaseMs(int v){return 10+v*v*34/100;}
constexpr unsigned frames(int ms){return ms*(Hz/1000);}
constexpr int full=1<<24;
constexpr int decay(unsigned ms){return int((full*5u)/frames(ms));}
inline uint32_t adjust(uint32_t frequency,int amount){
 return frequency+uint32_t(int(frequency>>12)*amount/256);
}

struct Ramp {
 int last=0,from=0;unsigned remaining=0;
 void start(int sample){from=limit(sample,-22000,22000);remaining=sample?48:0;}
 inline void mix(int& out,int sample){
  if(remaining){sample+=from*int(remaining)/48;--remaining;}
  last=sample;out+=sample;
 }
};
struct Voice {
 Ramp ramp;
 const int16_t* a=nullptr;
 const int16_t* b=nullptr;
 uint32_t first=0,second=0,incA=0,incB=0,lfo=0;
 uint32_t age=0,hold=0;
 int env=0,peak=0,tail=0,attack=0,decay=0,loss=0,release=0;
 int blend=0,attackBlend=0,cut=0,ring=0,drive=0;
 int filter=0,smooth=0,depth=0,pulse=0,gain=0;
 int note=-1,owner=-1,channel=0;
 bool sustain=false,releasing=false;
 bool active()const{return note>=0;}
 void lift(){releasing=true;}
 int priority()const{return !active()?-100000:((releasing?0:owner>=0?30000:15000)+(env>>12));}
 void on(const Track& t,int key,int finger,int track,unsigned ticks,int amp=100){
  int previous=active()?ramp.last:0;
  *this=Voice{};ramp.start(previous);note=key;owner=finger;hold=ticks;channel=track;
  auto& sound=presets[t.sound];auto q=t.patch.knob;
  a=table(sound.a,key);b=table(sound.b,key);

  incA=adjust(pitch(key),-int(q[Width])*145*q[Blend]/100);
  incB=adjust(incA,q[Width]*145);
  gain=amp*t.volume*122/10000;
  attack=full/frames(attackMs(q[Attack]));
  peak=int(full*q[Sustain]/100);tail=full;
  decay=dsp::decay(decayMs(q[Decay]));
  release=dsp::decay(releaseMs(q[Release]));
  if(sound.life)loss=dsp::decay(sound.life*500);
  blend=q[Blend]*256/100;attackBlend=sound.life?blend*3/4:0;
  cut=320+q[Color]*q[Color]*3;
  ring=q[Resonance]*2;drive=q[Drive];
  depth=q[Vibrato];pulse=q[Tremolo];lfo=uint32_t(key)*0x11111111u;
 }

 static int drop(int x,int rate){return int((uint32_t(x>>12)*uint32_t(rate))>>12)+1;}
 void mix(int32_t* dst,unsigned n){
  unsigned i=0;
  while(i<n){
   int amount=low.item[Pure][lfo>>24]>>6;
   uint32_t da=depth?adjust(incA,(amount*depth)>>1):incA;
   uint32_t db=depth?adjust(incB,(amount*depth)>>1):incB;
   int level=gain*(65536-pulse*(220-amount))>>16;
   unsigned stop=std::min(i+32,n);
   lfo+=inc(5.16f)*(stop-i);
   for(;i<stop;i++){
    ++age;
    if(releasing){
     if(env<=2048){note=-1;return;}
     env-=drop(env,release);
    }else if(!sustain){
     env+=attack;
     if(env>=full){env=full;sustain=true;}
    }else{
     if(env>peak)env-=drop(env-peak,decay);
     if(loss){tail-=drop(tail,loss);if(tail<=2048){note=-1;return;}}
     if(peak==0&&env<=2048){note=-1;return;}
    }

    int q=blend-std::min(attackBlend,int(age>>5));
    int u=read(a,first),v=read(b,second);
    first+=da;second+=db;
    int in=u+((v-u)*q>>8);
    filter+=(in-filter)*cut>>15;
    smooth+=(filter-smooth)*cut>>15;
    int body=filter+((filter-smooth)*ring>>8);
    if(drive){
     body=limit((body*(128+drive))>>7,-19000,19000);
     body-=((body*(std::abs(body)>>4))>>12);
    }
    int levelNow=((env>>10)*(tail>>10))>>14;
    ramp.mix(dst[i],((body*levelNow>>14)*level)>>8);
   }
  }
 }
};

struct Kit{
 uint8_t pitch,decay,metal,noise,grain;
};
constexpr Kit drumkit[]={{100,100,85,84,0},{80,135,94,95,0},{124,53,40,48,1},{109,80,65,100,0},{152,67,47,61,0}};
struct Hit{
 Ramp ramp;
 int id=-1,amp=0,env=0,fall=0,bend=0,shine=0,noise=0;
 int lo=0,hi=0;
 uint32_t age=0,phase=0,second=0,f=0,f2=0,rng=1;
 bool pixel=false;
 bool active()const{return id>=0;}
 void strike(int kit,int which,int volume,uint32_t serial){
  constexpr int notes[]={66,191,388,474,117,169,3791,4420,2857};
  constexpr int length[]={361,251,153,97,358,298,89,472,971};
  const auto& k=drumkit[kit];
  int previous=active()?ramp.last:0;
  *this=Hit{};ramp.start(previous);id=which;env=full;pixel=k.grain;shine=k.metal;noise=k.noise;
  amp=volume*111/100;
  fall=decay(length[id]*k.decay/100);
  int hz=notes[id]*k.pitch/100;
  f=inc(float(hz));f2=inc(float(hz)*(id>=6?1.43f:1.74f));
  bend=id==0?860:id>=4&&id<=5?215:75;
  rng=0xf41dea71u+1731u*serial;
 }
 void mix(int32_t* dst,unsigned n){
  for(unsigned i=0;i<n;i++){
   if(env<=4096){id=-1;return;}
   ++age;
   rng^=rng<<13;rng^=rng>>17;rng^=rng<<5;
   int white=(int(rng>>17)-16384);
   lo+=(white-lo)>>4;hi+=(white-hi)>>1;
   int x=0;
   phase+=f+(f>>8)*bend;
   second+=f2;
   if(bend)bend-=1+(bend>>7);
   int drum=low.item[Pure][phase>>24];
   if(pixel)drum=drum<0?-9600:9600;
   int ring=low.item[Pure][second>>24];
   if(id==0)x=drum+(ring>>2)+(age<155?white>>2:0);
   else if(id==1)x=(drum>>1)+((hi-lo)*noise>>7);
   else if(id==2){
    x=hi-lo;
    if(age<950&&age%307>144)x>>=2;
   }else if(id==3)x=(drum>>1)+(ring>>1)+(white>>3);
   else if(id<=5)x=drum+(ring>>2)+(age<200?white>>3:0);
   else{
    int metal=drum+ring;
    x=((white-hi)*noise>>7)+((metal*shine)>>10);
   }
   int sample=((x*(env>>10)>>14)*amp)>>8;
   if(age<12)sample=sample*int(age)/12;
   ramp.mix(dst[i],sample);
   env-=Voice::drop(env,fall);
  }
 }
};
}
struct Engine {
 dsp::Voice voices[Voices];
 dsp::Hit hits[Hits];
 uint32_t strikes=0,clock=0,clickHz=0;
 int click=0;
 void note(const Song& song,int track,int pitch,int finger,unsigned duration){
  auto& ch=song.channels[track];if(ch.mute||!ch.volume)return;
  auto* best=voices;
  for(auto& v:voices){
   if(!v.active()){best=&v;break;}
   if(v.priority()<best->priority()||(v.priority()==best->priority()&&v.age>best->age))best=&v;
  }
  best->on(ch,pitch,finger,track,duration);
 }
 void drum(const Song& song,int id,bool accent){
  if(!song.volume||!song.mix[id])return;
  auto* best=hits;
  for(auto& h:hits){
   if(id==6&&h.id==7)h.fall=dsp::decay(12);
   if(!h.active()||(best->active()&&h.age>best->age))best=&h;
  }
  best->strike(song.kit,id,int(song.volume)*song.mix[id]*(accent?145:98)/10000,++strikes);
 }
 void lift(int key){
  for(auto& v:voices)if(v.owner==key&&v.active()){
   v.lift();v.owner=-2;
  }
 }
 void beat(){for(auto& v:voices)if(v.owner==-1&&v.hold&&!--v.hold)v.lift();}
 bool active()const{
  if(click)return true;
  for(auto& v:voices)if(v.active())return true;
  for(auto& h:hits)if(h.active())return true;
  return false;
 }
 void pulse(bool first){clock=0;click=first?650:470;clickHz=dsp::inc(first?1532.f:1087.f);}
 void stream(int16_t* out,unsigned n){
  while(n){
   int32_t sum[64]{};
   unsigned size=std::min(64u,n);
   for(auto& v:voices)if(v.active())v.mix(sum,size);
   for(auto& h:hits)if(h.active())h.mix(sum,size);
   for(unsigned i=0;i<size;i++){
    int s=sum[i];
    if(click){
     clock+=clickHz;
     s+=((dsp::low.item[Pure][clock>>24]*click)>>11);--click;
    }
    int t=std::abs(s);
    if(t>23200){int extra=t-23200;t=23200+8500*extra/(8500+extra);s=s<0?-t:t;}
    *out++=int16_t(s);
   }
   n-=size;
  }
 }
};
