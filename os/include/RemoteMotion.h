#pragma once
#include <math.h>
#include <stdint.h>
#include <new>

namespace remote6 {
struct Report {
  int16_t x, y;
  uint8_t buttons;
  bool changed;
};
class Pointer {

  struct Group {
    uint32_t released=0;
    uint8_t keys=0;
    bool down=false,blocked=false;
    bool tick(uint32_t ms,uint8_t raw) {
      if(!raw){
        if(down)released=ms;
        down=blocked=false;
      }else if(!blocked){
        if(down)keys|=raw;
        else if(keys && ms-released<72 && (keys|raw)==3) blocked=true;
        else {down=true;keys=raw;}
      }
      if(!raw && ms-released>=72)keys=0;
      return down;
    }
  } left,right;
  struct V {
    float x=0,y=0,z=0;
    V operator+(V v)const{return {x+v.x,y+v.y,z+v.z};}
    V operator-(V v)const{return {x-v.x,y-v.y,z-v.z};}
    V operator*(float k)const{return {x*k,y*k,z*k};}
    float dot(V v)const{return x*v.x+y*v.y+z*v.z;}
    V cross(V v)const{return {y*v.z-z*v.y,z*v.x-x*v.z,x*v.y-y*v.x};}
    float size2()const{return dot(*this);}
    float plane()const{return sqrtf(x*x+y*y);}
  };
  struct Attitude {
    float w=1;
    V v;

    void advance(V halfAngle,float support){
      const float nw=w-v.dot(halfAngle);
      v=v+halfAngle*w+v.cross(halfAngle);

      v.x*=support;v.y*=support;
      const float k=1.f/sqrtf(nw*nw+v.size2());
      w=nw*k;v=v*k;
    }
    V transform(V a)const {
      const V t=v.cross(a)*2.f;
      return a+t*w+v.cross(t);
    }
  } orientation;
  static constexpr float rad=.01745329252f, g=9.80665f;
  static float limit(float x,float lo,float hi){return x<lo?lo:x>hi?hi:x;}

  V reference,bias,previous,fast,slow,velocity;
  V mean,stillPoint,stopped,wobble,zeroRate;
  uint32_t rollAt=0;
  float dx=0,dy=0,peak=0,noise=.00000225f,spin=0,rotLimit=0;
  float normal=0,rise=0,gyroNoise=.000008f;
  V drift,corner,approach;
  float strength=0,low=0;
  uint32_t cornerTime=0;
  uint32_t phaseUs=0;
  bool airborne=false;
  bool descending=false,landed=false;
  uint32_t last=0,age=0,quiet=0,still=0,shield=0,settle=0;
  uint8_t buttons=0;
  bool released=false,tracking=false,aligned=false,started=false;

  struct Support {
    V accel,rate,accum,omega;
    uint32_t span=0,block=0;
    bool measure(uint32_t elapsed,V a,V w,float sigma){

      if(fabsf(a.size2()-1.f)>.14f || w.size2()>2.5f*2.5f){
        *this={};return false;
      }
      block+=elapsed;
      accum=accum+a*float(elapsed);
      omega=omega+w*float(elapsed);
      if(block<50000u)return false;
      const float scale=1.f/float(block);
      const V x=accum*scale,y=omega*scale;
      const float margin=limit(2.4f*sigma,.0041f,.0065f);
      if(!span || (x-accel).size2()>margin*margin ||
         (y-rate).size2()>.24f*.24f)span=0;
      span+=block;
      const float share=float(block)/span;
      accel=accel+(x-accel)*share;
      rate=rate+(y-rate)*share;
      if(span>1000000u)span=1000000u;
      block=0;omega=accum={};
      return true;
    }
  } support;

  void anchor(V a) {
    orientation={};
    previous=stillPoint=mean=reference=a;
    velocity=fast=slow=drift={};
    phaseUs=0;
    sweep[0]=sweep[1]={};head=used=0;reach=0;cyclic=false;age=quiet=0;
    strength=low=0;cornerTime=0;peak=spin=rotLimit=normal=rise=0;settle=0;
    fine=tracking=false;still=0;guide={};guided=0;floorSpeed=0;
  }
  void align(uint32_t elapsed,V a,V gyro){
    if(!still || (a-reference).size2()>.023f*.023f ||
       (gyro-bias).size2()>6.f*6.f || gyro.size2()>10.f*10.f){
      reference=a;bias=gyro;still=1;return;
    }
    still+=elapsed;
    const float weight=float(elapsed)/float(still);
    reference=reference+(a-reference)*weight;
    bias=bias+(gyro-bias)*weight;
    if(still<85000)return;

    if(bias.size2()>1.6f*1.6f)bias={};
    anchor(reference);aligned=true;
  }

  struct Crossing {
    float m=0,t=0,removed=0;
  };
  struct Sweep {
    Crossing events[2],prior[2],first[2],candidate;
    int state=0;
    float integral=0,prev=0,maxSpeed=0,last=0,balance=0;
    float phase=0;
    float bias=0,emitted=0;
    void step(float t,float dt,float measured,bool warm){
      const float v=measured-bias;

      balance+=(v-balance)*(dt/(.92f+dt));
      if(t-last>1.25f && (t>2.8f||warm)){
        const float residual=balance-limit(balance,-.004f,.004f);
        bias+=residual*dt*2.7f;
      }
      integral+=measured*dt;
      maxSpeed=fmaxf(maxSpeed,fabsf(v));phase=0;
      emitted+=bias*dt;
      if(state && state*prev>0 && state*v<=0){

        const float u=dt*v/(v-prev);
        candidate={integral-u*measured,t-u,emitted-u*bias};
      }
      if(fabsf(v)>.012f && (state==0 || v*state<0)){
        if(state && candidate.t){
          Crossing &one=events[state>0], &two=prior[state>0];
          Crossing &anchor=first[state>0];
          if(!anchor.t)anchor=candidate;
          const float span=candidate.t-one.t;
          if(one.t && span>.15f && span<3.4f){
            phase=span;

            const float mid=(candidate.t+one.t)*.5f;
            float rate=(candidate.m-one.m)/(span*mid);
            if(two.t && candidate.t-two.t<4.0f){
              const float mid2=(candidate.t+two.t)*.5f;
              const float slow=(candidate.m-two.m)/((candidate.t-two.t)*mid2);
              rate=slow;
            }
            const float bound=two.t?(warm?.045f:.023f):(warm?.038f:.0075f);
            if(fabsf(rate)<bound){
              const float target=rate*t;
              const float miss=.5f*target*t-emitted;

              const float phaseError=candidate.m-anchor.m-candidate.removed+.5f*rate*anchor.t*anchor.t;
              const float consistency=two.t ? fabsf(span-(one.t-two.t))/span : 1.f;
              const float share=limit(1.f-consistency/.060f,0.f,1.f);
              float err=miss+share*(phaseError-miss);
              last=t;
              err*=limit(3.3f*span/t,.2f,1.f);
              const float raw=target+.31f*rate*span+limit(1.09f*err/span,-.016f,.016f);
              float blend=.26f;
              if(two.t && consistency>.06f)blend=.45f;
              if(!warm)blend*=limit((t-4.f)*.5f,0.f,1.f);
              const float change=(raw-bias)*(1.f-blend);
              const float allowance=.009f+span*.018f;
              bias+=limit(change,-allowance,allowance);
            }
          }
          two=one;one=candidate;
          candidate={};
        }
        state=v>0?1:-1;
      }
      prev=measured-bias;
    }
  } sweep[2];
  void correctDrift(uint32_t elapsed,float dt){
    if(phaseUs>=8000000u){

      V correction=drift*(1.35e6f/(g*phaseUs));
      const float norm=correction.plane();
      if(norm>.005f)correction=correction*(.005f/norm);
      reference=reference+correction;
      velocity=velocity-drift;drift={};
      sweep[0]=sweep[1]={};phaseUs=0;
    }
    phaseUs+=elapsed;
    const float t=phaseUs*.000001f;
    const bool warm=age>phaseUs+1500000u;
    sweep[0].step(t,dt,velocity.x,warm);
    sweep[1].step(t,dt,velocity.y,warm);

    for(int i=0;i<2;++i){
      Sweep &axis=sweep[i], &other=sweep[1-i];
      if(other.phase && axis.maxSpeed<other.maxSpeed*.18f){
        const float rate=2*axis.integral/(t*t);
        if(fabsf(rate)<.014f){
          const float error=axis.integral-axis.emitted;
          axis.bias=rate*(t+.3f*other.phase)+limit(error/other.phase,-.018f,.018f);
        }
      }
    }
    if(sweep[0].phase || sweep[1].phase)cyclic=true;
    drift.x=sweep[0].bias;drift.y=sweep[1].bias;
  }

  struct Trail {
    static constexpr unsigned capacity=401;

    struct Point {int16_t ax,ay,vx,vy;uint16_t dt;};
    Point samples[capacity];
    uint16_t next=0,count=0;
    uint32_t duration=0;
    void clear(){next=count=0;duration=0;}
    static int16_t pack(float value){
      const float x=limit(value*16384.f,-32767.f,32767.f);
      return int16_t(x+(x<0?-.5f:.5f));
    }
    void append(uint32_t elapsed,V a,V v){
      if(count==capacity){
        --count;
        const unsigned oldest=next+1u==capacity?0:next+1u;
        duration-=samples[oldest].dt;
      }
      if(count)duration+=elapsed;
      samples[next]={pack(a.x),pack(a.y),pack(v.x),pack(v.y),uint16_t(elapsed)};
      if(++next==capacity)next=0;
      ++count;
      while(duration>2000000u && count>1){
        --count;
        const int oldest=int(next)-count;
        duration-=samples[oldest<0?oldest+int(capacity):oldest].dt;
      }
    }

    struct Evidence {float peak=0,change=0;uint32_t span=0;};
    template<class Read>
    static Evidence scan(V target,uint32_t lookback,int count,Read read){
      Evidence e;
      int sx=0,sy=0,n=0;
      uint32_t block=0;
      for(int i=0;i<count;++i){
        const auto &p=read();
        const float x=float(p.vx),y=float(p.vy);
        e.peak=fmaxf(e.peak,x*x+y*y);
        if(e.span<lookback){
          sx+=p.ax;sy+=p.ay;++n;
          block+=p.dt;
          if(block>=60000u){
            const float k=1.f/(16384.f*n);
            const float u=sx*k-target.x,v=sy*k-target.y;
            e.change=fmaxf(e.change,u*u+v*v);
            sx=sy=n=0;block=0;
          }
        }
        if(i+1<count)e.span+=p.dt;
      }
      e.peak=sqrtf(e.peak)*(1.f/16384.f);
      e.change=sqrtf(e.change);
      return e;
    }
    Evidence evidence(V target,uint32_t lookback)const{
      int j=next;
      return scan(target,lookback,count,[&]()->const Point&{
        if(!j)j=capacity;
        return samples[--j];
      });
    }
  };
  static_assert(sizeof(Trail)<=4096,"Air Mouse trail exceeds one page");
  Trail *trail=nullptr;
  struct Reading {float vx,vy,ax,ay;};
  static constexpr uint8_t historySize=70;

  static constexpr uint32_t fineWindowUs=(historySize-1u)*5000u;
  Reading window[historySize];

  uint16_t spacing[historySize];
  V guide;
  uint32_t guided=0;
  float floorSpeed=0,yawMean=0,absYaw=0;
  uint8_t head=0,used=0;
  float reach=0;
  bool cyclic=false,calibrated=false,fine=false;
  void record(uint32_t elapsed,V cursor,V a){
    spacing[head]=uint16_t(elapsed);
    window[head]={cursor.x,cursor.y,a.x,a.y};
    if(++head==historySize)head=0;
    if(used<historySize)++used;
  }

  Trail::Evidence evidence(V target,uint32_t lookback)const{
    if(trail)return trail->evidence(target,lookback);
    int j=head;
    return Trail::scan(target,lookback,used,[&](){
      if(!j)j=historySize;
      const auto &p=window[--j];
      return Trail::Point{Trail::pack(p.ax),Trail::pack(p.ay),
                          Trail::pack(p.vx),Trail::pack(p.vy),spacing[j]};
    });
  }

  bool gentle(float sigma,V cursor,float speed)const {
    V sum,longSum;
    int count=0,longCount=0;
    uint32_t span=0;
    for(int i=0,j=head;i<used;++i){
      if(!j)j=historySize;
      const auto &h=window[--j];
      const uint32_t lag=span;span+=spacing[j];
      if(lag>fineWindowUs)break;
      if(lag<=110000u){
        longSum.x+=h.ax;longSum.y+=h.ay;
        ++longCount;
      }
      if(lag>55000u){
        const float prior=h.vx*cursor.x+h.vy*cursor.y;
        if(prior<=-.00125f*speed)return false;
        continue;
      }
      sum.x+=h.ax;sum.y+=h.ay;
      ++count;
    }

    const float bound=fmaxf(sigma,.0012f)*6.f;
    if(count<5 || sum.dot(cursor)<=.9f*speed*sum.plane())return false;
    if(sum.size2()>count*bound*bound)return true;

    return calibrated && spin<.004f && orientation.v.size2()<.0000001f &&
           longCount>count && longSum.size2()>longCount*bound*bound &&
           longSum.dot(cursor)>.94f*speed*longSum.plane();
  }

  bool aimPush(float sigma,V cursor,float speed)const{
    V sum;int n=0;uint32_t span=0;
    const float threshold=fmaxf(sigma,.00114f)*(spin>.0048f?4.55f:6.25f);
    for(int i=0,j=head;i<used && span<185000u;i++){
      if(!j)j=historySize;
      const auto &h=window[--j];
      span+=spacing[j];++n;
      sum.x+=h.ax;sum.y+=h.ay;
      if(span<35000u || n<5)continue;
      if(sum.size2()>n*threshold*threshold && sum.dot(cursor)>.91f*speed*sum.plane())return true;
    }
    return false;
  }
  struct Recent {V prior;float peak=0,jitter=0,impulse=0;};

  Recent recent()const{
    Recent r;
    V average;
    float sum=0;
    int n=0;
    uint32_t span=0;
    for(int i=0,j=head;i<used;i++){
      if(!j)j=historySize;
      const auto &h=window[--j];
      const uint32_t lag=span;span+=spacing[j];
      if(lag>(fine?fineWindowUs:190000u))break;
      if(lag>=35000u){
        const float power=h.ax*h.ax+h.ay*h.ay;
        if(power>r.impulse)r.impulse=power;
        const float v=h.vx*h.vx+h.vy*h.vy;
        if(v>r.peak){r.peak=v;r.prior={h.vx,h.vy,0};}
      }else{
        average.x+=h.ax;average.y+=h.ay;sum+=h.ax*h.ax+h.ay*h.ay;n++;
      }
    }
    r.peak=sqrtf(r.peak);
    r.jitter=n<3?1.f:sum/n-average.size2()/(n*n);
    return r;
  }
public:
  explicit Pointer(bool active=true){if(active)prepare();}
  ~Pointer(){delete trail;}
  Pointer(const Pointer&)=delete;
  Pointer& operator=(const Pointer&)=delete;

  void prepare(){if(!trail)trail=new(std::nothrow) Trail;}

  void reset(bool active=true){
    Trail *keep=active?trail:nullptr;
    if(keep){keep->clear();trail=nullptr;}
    this->~Pointer();
    new (this) Pointer(false);
    trail=keep;
    if(active)prepare();
  }
  bool ready()const{return aligned&&!airborne;}

  void gap(){
    dx=dy=0;
    if(trail)trail->clear();
    yawMean=absYaw=0;calibrated=false;
    started=aligned=false;support={};
    still=0;airborne=false;wobble={};anchor({});
  }
  void sample(uint32_t us,float ax,float ay,float az,float gx,float gy,float gz){
    const V a{ax,ay,az},gyro{gx,gy,gz};
    const uint32_t elapsed=started?us-last:0;

    if(!(a.size2()<72.f && (aligned || a.size2()>.08f) &&
         gyro.size2()<1200.f*1200.f)||
       elapsed>32000u){
      gap();return;
    }
    if(started&&elapsed<1000)return;
    started=true;last=us;
    if(!aligned){calibrated=false;align(elapsed,a,gyro);return;}
    const float dt=float(elapsed)*.000001f;
    const V omega=(gyro-bias)*rad;
    const float rate=sqrtf(omega.size2());

    const float mix=dt/(.070f+dt);
    yawMean+=(omega.z-yawMean)*mix;
    absYaw+=(fabsf(omega.z)-absYaw)*mix;
    wobble=wobble+(omega-wobble)*(dt/(.014f+dt));
    const float floor2=limit(gyroNoise*2.f,.000016f,.000064f);
    const bool planted=wobble.size2()<floor2 && rate<.025f;

    if(!tracking || wobble.plane()>.0055f)rollAt=us;
    const bool stablePlane=us-rollAt>285000u && !airborne && peak>.025f;
    orientation.advance(omega*(dt*.5f),stablePlane?1.f-dt*.85f:1.f);
    const V obs=orientation.transform(a);
    const V acc=obs-reference;
    const V difference=obs-previous;
    previous=obs;

    fast=fast+(acc-fast)*(dt/(.008f+dt));
    slow=slow+(acc-slow)*(dt/(.023f+dt));
    const float planar=fast.plane();
    const float sigma=sqrtf(noise);
    const float gate=limit(1.97f*sigma,.0028f,.0075f);
    const bool turning=rate>.062f;
    const bool resting=planar<gate && slow.plane()<gate && !turning;
    mean=mean+(a-mean)*(dt/(.019f+dt));

    const float tilt=orientation.v.x*orientation.v.x+orientation.v.y*orientation.v.y;
    const float roll=omega.x*omega.x+omega.y*omega.y;

    normal=(normal+acc.z*(dt*g))*(.145f/(.145f+dt));
    rise+=(normal-rise)*(dt/(.036f+dt));
    if(airborne){
      yawMean=absYaw=0;
      if(normal<-.011f)descending=true;
      if(descending && normal>.007f)landed=true;

      const bool level=tilt<.00055f;
      const bool calm=planted && (a-mean).size2()<.00045f &&
                      fabsf(mean.size2()-reference.size2())<.045f;
      const bool quick=level && landed;
      if(calm && quick && planar<.016f && fabsf(fast.z)<.016f)
        still+=elapsed;
      else still=0;

      const bool steady=rate<.040f && (a-mean).size2()<.00045f &&
                        fabsf(mean.size2()-1.f)<.12f;
      if(steady && settle && (mean-stillPoint).size2()<.000064f &&
         (wobble-(zeroRate-bias)*rad).size2()<floor2){
        settle+=elapsed;
        const float share=float(elapsed)/float(settle);
        zeroRate=zeroRate+(gyro-zeroRate)*share;
        stopped=stopped+(a-stopped)*share;
      }else{
        settle=steady?elapsed:0;stillPoint=mean;zeroRate=gyro;stopped=a;
      }
      if(still>=55000u || settle>=875000u){
        airborne=false;
        if(settle>=875000u){bias=zeroRate;anchor(stopped);}
        else {

          anchor(mean*sqrtf(reference.size2()/mean.size2()));
        }
      }
      return;
    }
    if(rate>.047f || (mean-stillPoint).size2()>gate*gate*.72f ||
       (a-mean).size2()>gate*gate*9.f){
      settle=0;stillPoint=mean;
    }else if(settle<1000000)settle+=elapsed;
    const bool tipping=tilt>.00008f || (tilt>.00002f&&roll>.016f);
    const float travel=(velocity-drift).plane();
    const bool subtle=!tracking && planar<.006f && (tilt>.0000010f||wobble.x*wobble.x+wobble.y*wobble.y>.000025f);
    const float verticalGate=(subtle?.0042f:tipping?.006f:.010f)+.024f*travel;
    if(tilt>.00075f || fabsf(rise)>verticalGate || fabsf(normal)>.064f+travel*.1f){
      if(trail)trail->clear();
      descending=normal<-.011f;landed=false;
      dx=dy=0;airborne=true;support={};calibrated=false;settle=still=0;
      velocity={};tracking=false;
      return;
    }
    if(trail)trail->append(elapsed,acc,tracking?velocity-drift:V{});

    if(support.measure(elapsed,a,gyro,sigma) && support.span>=200000u &&
       (a-support.accel).size2()<.00016f && (mean-support.accel).size2()<.000021f){

      if(!tracking && !calibrated && support.span>=950000u && (support.rate-bias).size2()>.35f*.35f &&
         (mean-support.accel).size2()<.002f*.002f && evidence({},390000u).change<gate){
        bias=support.rate;anchor(support.accel);
        return;
      }
      const V error=orientation.transform(support.accel)-reference;
      const float mismatch=error.plane();

      const bool residual=mismatch>.0022f && mismatch<.034f && slow.plane()>.0015f;
      const bool braked=travel<.036f && travel<.20f*reach && mismatch<.012f;
      const bool building=support.span>=300000u && (reach<.055f || age<=support.span+50000u);
      bool opposite=false;
      if(tracking && residual && !fine && reach<.055f){
        uint32_t span=0;
        for(int j=head,i=0;i<used;++i){
          if(!j)j=historySize;
          const auto &h=window[--j];if(span>270000u)break;span+=spacing[j];
          if(h.vx*error.x+h.vy*error.y<-.003f*mismatch){opposite=true;break;}
        }
      }
      const bool runaway=!opposite&&!fine && age>55000u && (velocity-drift).dot(error)>=0 &&
                         (braked || building);
      const bool badRate=!calibrated && age>45000u && mismatch>.0039f &&
                         (support.rate-bias).size2()>.45f*.45f;

      const bool exhausted=!guided && age>1100000u && quiet>=100000u && spin<.025f &&
                           travel<.085f && evidence({},120000u).change<gate*1.35f;

      const bool unstable=!guided && !cyclic && age>235000u &&
                          (!calibrated || (age>350000u && travel>.009f)) &&
                          mismatch>.0035f && travel>.006f && (velocity-drift).dot(error)>.90f*travel*mismatch &&
                          travel>reach*.84f && rate<.035f &&
                          (mean-support.accel).size2()<.000008f;
      const bool expired=(support.span>=800000u && ((!guided && age>=800000u) ||
                           (age>=260000u && mismatch>(guided?.0035f:.0012f))));
      if(tracking && (unstable || expired || exhausted || (residual && (runaway || badRate)))){

        const auto e=evidence(error,360000u);
        const bool moving=e.peak>.004f && e.change>.0021f;
        if(calibrated && !expired && (support.span<500000u || moving)){
          orientation.v=orientation.v*(-1.f);
          anchor(orientation.transform(reference));return;
        }
        bias=support.rate;
        anchor(support.accel);

        return;
      }
    }

    const bool desk=!tracking && !shield && rate<.025f && wobble.size2()<floor2*2.1f &&
                    planar<gate*2.4f && slow.plane()<gate*1.8f;
    if((resting || desk)&&fabsf(fast.z)<gate*2.4f){

      if(desk){
        if(still>2000000u)still=0;
        if(!still){zeroRate=gyro;stopped=a;}
        still+=elapsed;
        const float share=float(elapsed)/float(still);
        zeroRate=zeroRate+(gyro-zeroRate)*share;
        stopped=stopped+(a-stopped)*share;

        const bool inspect=still>=400000u && still/50000u!=(still-elapsed)/50000u;
        if((inspect || still>=800000u) && slow.plane()<gate*.5f && planar<gate){

          const auto e=evidence({},350000u);
          const bool quietHistory=e.change<limit(1.4f*sigma,.00185f,.003f);
          if(tilt>.0000008f || (calibrated && (zeroRate-bias).size2()>.045f*.045f))still=0;
          else if(quietHistory && (still>=800000u || (calibrated && trail && e.peak>=.001f))){
            if((zeroRate-bias).size2()<.0144f){bias=zeroRate;calibrated=true;}
            anchor(stopped);
            return;
          }
        }
      }else still=0;
      gyroNoise+=(limit(omega.size2(),0.f,.000050f)-gyroNoise)*(dt/(.55f+dt));
      noise+=(limit(difference.size2()/6.f,0.f,.000023f)-noise)*(dt/(.6f+dt));
    }else still=0;

    shield=elapsed>=shield?0:shield-elapsed;

    velocity=velocity+V{fast.x,fast.y,0}*(dt*g);

    if(age>90000 && peak>.022f && (velocity-drift).plane()<limit(peak*.32f,0.f,.046f)){
      if(planar<strength*.36f && (!low || planar<low)){
        low=planar;
        corner=velocity;
      }else if(low && planar>low*1.27f && planar>.011f &&
               fabsf(fast.x*approach.x+fast.y*approach.y)<.65f*planar*approach.plane()){
        const uint32_t side=cornerTime?us-cornerTime:age;
        if(side>130000u && side<1100000u){
          const V error=(corner-drift)*(.46f*1000000.f/(g*float(side)));
          if(error.size2()<.003f*.003f)reference=reference+error;
        }
        cornerTime=us;
        velocity=velocity-corner;drift={};sweep[0]=sweep[1]={};
        strength=low=peak=0;phaseUs=0;
      }
    }else low=0;
    if(planar>strength)approach=fast;
    strength=planar>strength?planar:strength*(.16f/(.16f+dt));
    if(tracking)correctDrift(elapsed,dt);
    V cursor=velocity-drift;
    float speed=cursor.plane();
    spin=rate>spin?rate:spin*(.041f/(.041f+dt));
    if(!tracking){

      const float onset=limit(.0001f+sigma*1.62f,.00195f,.008f);

      const bool vibrating=absYaw>.0036f+fabsf(yawMean)*1.28f && speed<.012f && planar<.016f;
      const bool rocking=(!calibrated && spin>.0045f && speed<.012f && planar<.005f) ||
                         vibrating || (tilt>.000004f && planar<gate*2.5f && speed<.0095f);
      record(elapsed,cursor,acc);
      const bool weak=speed<onset || (slow.plane()<gate*1.25f&&planar<gate*2.25f);

      const bool uncertainLean=!calibrated && wobble.plane()>.00185f;
      fine=speed>=onset*.75f && speed<=.013f && planted && spin<.014f &&
           tilt<(uncertainLean?.00000011f:.0000004f) && sigma<.0026f && !shield && slow.plane()>gate*.65f &&
           fabsf(fast.z)<gate*1.25f && gentle(sigma,cursor,speed);
      if(calibrated && !fine && weak && speed>=.00118f && speed<.013f && !shield && !rocking &&
         spin<.015f && tilt<.00000035f && wobble.plane()<.0065f && fabsf(fast.z)<gate*1.5f &&
         slow.plane()>.0011f && planar>.0008f && slow.dot(cursor)>.001f*speed){
        fine=aimPush(sigma,cursor,speed);
      }
      if(rocking || (weak&&!fine) || fabsf(fast.z)>.040f+planar*1.7f){
        velocity=velocity*(.17f/(.17f+dt));
        if(settle>90000&&spin>.063f){anchor(mean);return;}

        if(planar<.008f && slow.plane()<.005f && rate<.06f && fabsf(fast.z)<.01f &&
           !calibrated && fabsf(yawMean)<.0017f &&
           (wobble.plane()>.0042f || tilt>(uncertainLean?.000000115f:.00000016f))){
          bias=bias+reference.cross(slow)*(10.f*dt/rad);
          reference=reference+acc*(dt/(.285f+dt));
          if(orientation.v.size2()>.0001f)anchor(mean);
        }else if(resting&&planted&&fabsf(fast.z)<gate){
          reference=reference+acc*(dt/(.285f+dt));

          if(calibrated && tilt<.000000115f && wobble.plane()<.0042f)bias=bias+(gyro-bias)*(dt/(.8f+dt));
          if(still>400000 && orientation.v.size2()>.0001f)anchor(mean);
        }
        return;
      }

      if(fine && calibrated && speed<.0048f && spin<.018f && fabsf(wobble.z)>.0012f){
        const float amount=limit(speed*.16f,0,.00058f);
        const V missing=cursor*(amount/speed);
        velocity=velocity+missing;
        cursor=cursor+missing;
        speed+=amount;
        reference=reference-missing*(1.f/(.21f*g));
      }

      if(calibrated && !rocking && spin<.018f && !shield && speed<.0105f &&
         fabsf(fast.z)<gate*1.5f && planar<.013f && slow.dot(cursor)>.0010f*speed)fine=true;
      settle=0;tracking=true;

      used=head=0;
    }
    if(age<60000000u)age+=elapsed;
    peak=speed>peak?speed:peak;
    reach=speed>reach?speed:reach;

    if(reach>.013f || spin>.025f)fine=false;
    record(elapsed,cursor,acc);

    const auto r=recent();
    const float uncertainty=fine?.00175f:limit(.0038f+age*.000000003f+sigma*1.8f,.005f,.023f);
    const bool reversal=(r.peak>0) && cursor.dot(r.prior)<=.12f*r.peak*speed &&
                        speed<r.peak*.32f+.004f;
    const bool decel=age>1100000u && speed<.52f*r.peak && speed<.115f &&
                     rate<.033f && planar<gate*1.4f;

    const bool launching=age<=140000u && planted && peak<.013f && speed>.0018f &&
                         speed>=peak*.65f && !rotLimit && tilt<.0000001f && spin<.004f;
    bool braking=(fine && speed<peak*.58f) || decel || (!launching && speed<uncertainty) || reversal ||
                       ((r.peak>.060f || slow.plane()<gate) && speed<.24f*peak &&
                        speed<(age>1400000u?.047f:.026f));
    const bool settled=r.jitter<gate*gate*2.3f && rate<.14f;
    const bool calm=fine ? (slow.plane()<gate*.75f && planar<gate)
                         : (planar<gate*1.55f && slow.plane()<gate) ||
                           (braking && planar<gate*1.44f && settled);
    if(calm && rate<.044f){
      quiet+=elapsed;
      stopped=stopped+(a-stopped)*(float(elapsed)/float(quiet));
    }else quiet=0;

    if(!guided && !cyclic && age<530000u && !rotLimit && speed<.042f &&
       quiet>=20000u && planar<gate*1.08f && spin<.055f){
      const float forward=cursor.dot(r.prior)/fmaxf(r.peak,.0001f);
      const bool easing=reach>.056f && r.peak>reach*.18f && r.peak>speed*1.8f;

      const float bound=.00067f+1.94f*sigma*g*sqrtf(dt*age*.000001f)+age*2.5e-9f;
      if(easing && age>90000 && forward>bound && forward>.78f*speed){
        guide=cursor*.24f+r.prior*(.76f*forward/r.peak);
        floorSpeed=guide.plane();guided=1;
      }
    }
    if(guided){
      guided+=elapsed;
      const float forward=cursor.dot(guide)/floorSpeed;
      if((planar>.009f && speed>floorSpeed*1.5f)||speed>.06f||spin>.065f){
        guided=0;
      }else{

        const bool brakeForce=slow.dot(guide)<-.0021f*floorSpeed;
        const bool ending=(forward<floorSpeed*.54f && (brakeForce || forward<0)) ||
               guided>1120000u ||
               (r.peak>0 && r.prior.dot(guide)/floorSpeed-forward>floorSpeed*.53f && guided>180000u);
        if(ending){
          if(planar<gate*1.25f&&quiet>=29000 && slow.plane()<gate*.94f){
            orientation.v=orientation.v*(-1.f);
            anchor(orientation.transform(reference));
          }
          return;
        }
        braking=false;
      }
    }
    const float arc=spin*.060f;
    if(spin>.063f && speed<arc+.003f && (peak<arc+.006f||rotLimit>0)){
      const float uncertain=arc+.004f;
      if(uncertain>rotLimit)rotLimit=uncertain;
    }
    if(rotLimit>0&&speed>rotLimit*1.3f&&settle<10000)rotLimit=0;
    const bool tilted=tilt>.00008f;

    const bool cruising=speed>.025f&&!rotLimit;

    const bool glide=(fine || reach<.024f) && (quiet<55000u || fabsf(wobble.z)>.0025f) &&
                     quiet<410000u && peak>.003f && speed>peak*.76f &&
                     !rotLimit && !braking && spin<.016f;
    const uint32_t coast=guided?1350000u:cruising?720000u:glide?550000u:225000u;
    const bool quietTurn=cyclic && age>1400000u && planted && quiet>=35000u &&
                         (speed<.125f || speed<reach*.55f) && slow.plane()<gate && settled;

    const bool spent=cyclic && age>1700000u && planted && settled &&
                     ((r.impulse>.030f*.030f && planar<gate*2.10f) ||
                      (settle>23000u && age>3000000u && planar<gate*2.45f && speed<.068f)) &&
                     (speed<.15f || speed<reach*.52f);

    const uint32_t steadyLimit=!guided && !glide && !braking && speed<=.025f ? fineWindowUs:coast;
    if((spent && settle>=68000u) || quietTurn || quiet>=(braking?37000u:coast) ||
       (rotLimit>0&&settle>=62000) ||
       (!fine && settle>65000u && braking && speed<.034f && planar<gate*1.5f) || settle>steadyLimit){
      V start=quiet>=30000?stopped:mean;
      if(!rotLimit&&!tilted&&(settle<240000 || (calibrated && reach<.05f))){

        const uint32_t span=cornerTime?us-cornerTime:age;
        if(braking && quiet>=30000u && span>=200000u && span<1250000u){
          const V error=cursor*(.48f*1000000.f/(g*float(span)));
          if(error.size2()<.0025f*.0025f)reference=reference+error;
        }
        orientation.v=orientation.v*(-1.f);
        const V predicted=orientation.transform(reference);
        start=predicted+(start-predicted)*(cyclic && age>1700000u?.76f:.14f);
      }
      anchor(start);return;
    }

    if((fine && reversal) || spent || shield || rotLimit>0 || speed<.0018f || (braking&&quiet>5000u))return;
    float weight=spin>.063f&&peak<arc*2+.012f?limit((speed-arc-.003f)/(arc+.002f),0.f,1.f):1.f;
    if(quiet>coast-150000)weight*=limit((float(coast)-quiet)/150000.f,0,1);

    const float boost=limit(((guided?floorSpeed:reach)-.013f)/.075f,0,1);
    const float scale=(9650.f+12600.f*boost)*dt*weight*
                      (speed>3.f?3.f/speed:1.f);

    V out=cursor;
    if(guided && planar<gate*2.f)out=cursor*.26f+guide*.74f;
    dx=limit(dx+out.y*scale,-8192,8192);
    dy=limit(dy+out.x*scale,-8192,8192);
  }
  Report read(uint32_t ms,bool ctrl,bool fn,bool esc,bool tab){

    const bool opening=!released&&!(ctrl||fn||esc||tab);
    if(opening)released=true;
    const uint8_t next=released?uint8_t(left.tick(ms,ctrl+2*fn)+2*right.tick(ms,esc+2*tab)):0;
    bool edge=next!=buttons;
    if(edge&&(!tracking||age<18000)){
      shield=40000;
      dx=dy=0;
    }
    buttons=next;
    const int16_t x=int16_t(dx),y=int16_t(dy);
    dx-=x;dy-=y;
    return {x,y,buttons,opening||edge||x!=0||y!=0};
  }
};
}
