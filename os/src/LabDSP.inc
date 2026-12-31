constexpr int samples=512, pairCount=samples/2, rate=16000, speakerRate=24000;
constexpr float pi=3.14159265358979323846f;
constexpr float quarterSine(int i){
 const double a=1.57079632679489661923*i/128;
 double sum=a,term=a;
 for(int n=1;n<=8;n++){term*=-a*a/((2*n)*(2*n+1));sum+=term;}
 return float(sum);
}
struct Quarter {
 float a[129]{};
 constexpr Quarter(){for(int i=0;i<=128;i++)a[i]=quarterSine(i);}
};
static constexpr Quarter quarter{};
inline float sine(unsigned i){
 i&=511;
 int t=i&127;
 const float y=quarter.a[i&128?128-t:t];
 return i&256?-y:y;
}
inline float cosine(unsigned i){return sine(i+128);}
inline int db(float x){
 return x>0.f?std::clamp(int(lroundf(20.f*log10f(x/32768.f))),-96,0):-96;
}
struct Analyzer {
 float x[samples]{};
 uint8_t map[packed]{};
 uint8_t bar[bands]{},peak[bands]{};
 int16_t trace[69]{};
 unsigned fill=0;
 int levelDB=-96,peakDB=-96,best=-96;
 int pass=0;
 float hz=0,strongest=0;
 bool clipped=false;
 void transform(float mean){
  for(int i=0;i<samples;i++)x[i]=(x[i]-mean)*(.5f-.5f*cosine(i));
  for(int i=1,j=0;i<pairCount;i++){
   int bit=pairCount/2;
   for(;j&bit;bit>>=1)j^=bit;
   j|=bit;
   if(i<j){std::swap(x[2*i],x[2*j]);std::swap(x[2*i+1],x[2*j+1]);}
  }
  for(int step=2;step<=pairCount;step*=2){
   for(int i=0;i<step;i+=2){
    const float wr=cosine(i*pairCount/step),wi=-sine(i*pairCount/step);
    for(int a=i;a<samples;a+=step*2){
     const int b=a+step;
     float u=x[b]*wr-x[b+1]*wi,v=x[b]*wi+x[b+1]*wr;
     x[b]=x[a]-u;x[b+1]=x[a+1]-v;x[a]+=u;x[a+1]+=v;
    }
   }
  }
  x[0]=0;
  for(int i=1;i<=pairCount/2;i++){
   int a=2*i,b=samples-a;
   float er=(x[a]+x[b])*.5f,ei=(x[a+1]-x[b+1])*.5f;
   float ro=(x[a+1]+x[b+1])*.5f,io=(x[b]-x[a])*.5f;
   float p=cosine(i)*ro+sine(i)*io,q=cosine(i)*io-sine(i)*ro;
   x[a]=(er+p)*(er+p)+(ei+q)*(ei+q);
   x[b]=(er-p)*(er-p)+(ei-q)*(ei-q);
  }
 }
 void analyze(int mode,int gain,int zoom,bool latch){
  int total=0,peakAbs=0;
  float sum=0;
  for(float v:x){total+=int(v);peakAbs=std::max(peakAbs,std::abs(int(v)));sum+=v*v;}
  const float mean=total*(1.f/samples);
  levelDB=db(sqrtf(std::max(0.f,sum/samples-mean*mean)));
  peakDB=db(float(peakAbs));best=std::max(best,peakDB);
  clipped=peakAbs>=32760;
  if(mode==Waveform){
   const int stride=1<<zoom;
   int start=1;
   while(start<220&&(x[start-1]>=mean||x[start]<mean))start++;
   if(start==220)start=0;
   for(int i=0;i<69;i++)trace[i]=int16_t(std::clamp(x[start+i*stride]-mean,-32768.f,32767.f));
  }else if(mode!=Level){
   transform(mean);
   int k=2;
   for(int i=3;i<=254;i++)if(x[2*i]>x[2*k])k=i;
   hz=0;
   if(levelDB>-80&&x[k*2]>128.f*128.f*16.f){
    float a=logf(1.f+x[2*k-2]),b=logf(1.f+x[2*k]),c=logf(1.f+x[2*k+2]);
    float q=a-2*b+c;
    float delta=q<-.00001f?std::clamp(.5f*(a-c)/q,-.5f,.5f):0.f;
    hz=(k+delta)*(float(rate)/samples);
   }
   if(hz>0&&peakDB>=best)strongest=hz;
   if(mode==Spectrum||mode==Graph){

    constexpr int split[bands+1]={1,2,3,4,5,6,7,9,11,13,16,19,23,28,34,41,50,61,75,92,113,139,170,209,256};
    if(mode==Graph)std::memmove(map,map+stride,packed-stride);
    for(int band=0;band<bands;band++){
     float power=0;
     for(int j=split[band];j<split[band+1];j++)power=std::max(power,x[2*j]);
     int size=std::clamp(72+gain+db(sqrtf(power)/128.f),0,72);
     bar[band]=uint8_t(std::max(size,int(bar[band])-6));
     peak[band]=uint8_t(std::max(size,int(peak[band])-int(!latch)));
     if(mode==Graph){
      uint8_t& v=map[packed-stride+band/2];
      const int color=(size*15+36)/72;
      if(band&1)v|=uint8_t(color<<4);else v=uint8_t(color);
     }
    }
   }
  }
  fill=0;
  if(pass<1000)++pass;
 }
};
struct Generator {
 uint32_t phase=0,rng=0x2c679d17;
 float freq=440,ratio=1,envelope=0,p0=0,p1=0,p2=0,brown=0;
 unsigned rendered=0,limit=0;
 float noise(int color){
  rng^=rng<<13;rng^=rng>>17;rng^=rng<<5;
  float white=int(rng>>8)*(1.f/8388608)-1;
  if(!color)return white;
  if(color==1){
   p0=.99765f*p0+white*.099046f;
   p1=.963f*p1+white*.2965164f;
   p2=.57f*p2+white*1.0526913f;
   return std::clamp((p0+p1+p2+white*.1848f)*.28f,-1.f,1.f);
  }
  brown=.993f*brown+.048f*white;
  return std::clamp(brown,-1.f,1.f);
 }
 float tone(){
  const unsigned k=phase>>23;
  const float y=sine(k);
  float t=y+(sine(k+1)-y)*((phase&0x7fffff)*(1.f/8388608));
  phase+=uint32_t(freq*(4294967296.f/speakerRate));
  return t;
 }
};
