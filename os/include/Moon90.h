// Periodic terms from Meeus, Astronomical Algorithms, ch. 47 and NREL TP-3B0-47681, section 3.2.
#pragma once
#include "CompassSun.h"
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace lunar90 {
constexpr float rad=.01745329251994329577f;
struct Harmonic {int8_t d,m,p,f;int32_t micro;};
constexpr Harmonic longitude[]={
 {0,0,1,0,6288774},{2,0,-1,0,1274027},{2,0,0,0,658314},{0,0,2,0,213618},
 {0,1,0,0,-185116},{0,0,0,2,-114332},{2,0,-2,0,58793},{2,-1,-1,0,57066},
 {2,0,1,0,53322},{2,-1,0,0,45758},{0,1,-1,0,-40923},{1,0,0,0,-34720},
 {0,1,1,0,-30383},{2,0,0,-2,15327},{0,0,1,2,-12528},{0,0,1,-2,10980},
 {4,0,-1,0,10675},{0,0,3,0,10034},{4,0,-2,0,8548},{2,1,-1,0,-7888},
 {2,1,0,0,-6766},{1,0,-1,0,-5163},{1,1,0,0,4987},{2,-1,1,0,4036},
 {2,0,2,0,3994},{4,0,0,0,3861},{2,0,-3,0,3665},{0,1,-2,0,-2689},
 {2,0,-1,2,-2602},{2,-1,-2,0,2390},{1,0,1,0,-2348},{2,-2,0,0,2236},
 {0,1,2,0,-2120},{0,2,0,0,-2069},{2,-2,-1,0,2048},{2,0,1,-2,-1773},
 {2,0,0,2,-1595},{4,-1,-1,0,1215},{0,0,2,2,-1110},{3,0,-1,0,-892},
 {2,1,1,0,-810},{4,-1,-2,0,759},{0,2,-1,0,-713},{2,2,-1,0,-700},
 {2,1,-2,0,691},{2,-1,0,-2,596}
};
inline float angle(int64_t utc,float* fraction=nullptr){
 using bearing::solar::wrap;

 const double t=(utc-946728000LL+69.184)/(86400.*36525.);
 const float l=float(wrap(218.3164477+t*(481267.88123421-t*.0015786)));
 const float d=rad*float(wrap(297.8501921+t*(445267.1114034-t*.0018819)));
 const float m=rad*float(wrap(357.5291092+t*(35999.0502909-t*.0001536)));
 const float p=rad*float(wrap(134.9633964+t*(477198.8675055+t*.0087414)));
 const float f=rad*float(wrap(93.2720950+t*(483202.0175233-t*.0036539)));
 const float e=1.f-.002516f*float(t)-.0000074f*float(t*t);
 float sum=0;
 for(auto& h:longitude){
  float a=h.d*d+h.m*m+h.p*p+h.f*f;
  float w=h.m==0?1.f:std::abs(h.m)==1?e:e*e;
  sum+=h.micro*w*sinf(a);
 }
 sum+=3958*sinf(rad*float(wrap(119.75+131.849*t)))+1962*sinf(rad*l-f)+318*sinf(rad*float(wrap(53.09+479264.29*t)));
 const float solar=float(wrap(280.46646+t*(36000.76983+.0003032*t)))
   +(1.914602f-.004817f*float(t))*sinf(m)+(.019993f-.000101f*float(t))*sinf(2*m)+.000289f*sinf(3*m)-.00569f;
 float delta=fmodf(l+sum*.000001f-solar,360.f);
 if(delta<0)delta+=360;
 if(delta>=360)delta-=360;
 if(fraction){
  float beta=5.128122f*sinf(f)+.280602f*sinf(p+f)+.277693f*sinf(p-f)+.173237f*sinf(2*d-f)
    +.055413f*sinf(2*d-p+f)+.046271f*sinf(2*d-p-f)+.032573f*sinf(2*d+f)+.017198f*sinf(2*p+f);
  const float cosine=cosf(rad*delta)*cosf(rad*beta),ratio=.00257f;
  *fraction=std::clamp(.5f+.5f*(ratio-cosine)/sqrtf(1+ratio*ratio-2*ratio*cosine),0.f,1.f);
 }
 return delta;
}
inline const char* phaseName(float delta){
 const unsigned ix=(unsigned((delta+22.5f)/45))%8;
 static constexpr const char* phases[]={"New moon","Waxing crescent","First quarter","Waxing gibbous",
                                        "Full moon","Waning gibbous","Last quarter","Waning crescent"};
 return phases[ix];
}
inline int64_t next(int64_t utc,float phase,int goal){

 constexpr float scale=(29.530589f*86400)/360;
 float error=goal-phase;
 if(error<=0)error+=360;
 int64_t before=utc,at=utc+std::max(1L,std::lround(scale*error));
 for(int i=0;i<5;i++){
  float e=goal-angle(at);
  if(e>180)e-=360;
  if(e< -180)e+=360;
  if(std::abs(e)<.0002f)break;
  float inv=std::abs(error-e)<.0005f?scale:float(at-before)/(error-e);
  before=at;error=e;
  at+=std::lround(e*std::clamp(inv,5000.f,9000.f));
 }
 return std::max(utc+1,at);
}
struct Cycle {
 int64_t at=0,full=0,fresh=0;
 float phase=0,lit=0;
 void update(int64_t utc){
  if(at&&at/60==utc/60)return;
  bool jump=utc<at||utc-at>=86400;
  phase=angle(utc,&lit);
  if(jump||full<=utc)full=next(utc,phase,180);
  if(jump||fresh<=utc)fresh=next(utc,phase,0);
  at=utc;
 }
};
}
