#pragma once
#include <cstdint>
#include <cmath>
#include <algorithm>

namespace idle {
constexpr uint32_t FadeMs=15000, DarkMs=600000;
struct Output {
 uint8_t pwm, pixels;
};
struct Policy {
 bool black=false, blocked=false;
 uint32_t since=0;

 void observe(bool off,uint32_t now){
  if(!off){black=blocked=false;}
  else if(!black){black=true;since=now;blocked=false;}
 }
 bool due(uint32_t now,uint32_t timeout)const{
  return timeout&&black&&!blocked&&now-since>=DarkMs;
 }

 void failed(){blocked=true;}
};
inline Output fade(int level,uint32_t elapsed){
 if(elapsed>=FadeMs)return {0,0};
 if(!elapsed)return {uint8_t(level),255};

 float x=1.f-elapsed/float(FadeMs);
 float f=x*x*(3.f-2.f*x);
 int pwm=std::clamp(int(lroundf(10+(level-10)*f)),10,level);
 return {uint8_t(pwm),uint8_t(lroundf(255*sqrtf(f)))};
}

inline Output playbackFade(int level,uint32_t elapsed){
 auto light=fade(level,elapsed);
 if(!light.pwm||light.pixels==255)return light;
 const unsigned energy=unsigned(light.pwm)*light.pixels;
 if(energy>=2550)return {uint8_t((energy+127)/255),255};
 return {10,uint8_t((energy+5)/10)};
}

constexpr uint32_t RiseMs=1500;
struct Rise {
 uint32_t start=0, remaining=0;
 void begin(uint32_t now,uint32_t from=FadeMs){
  start=now;remaining=std::min(from,FadeMs);
 }
 void clear(){remaining=0;}
 uint32_t phase(uint32_t now){
  const uint32_t elapsed=now-start;
  if(!remaining || elapsed>=RiseMs || elapsed*(FadeMs/RiseMs)>=remaining){
   clear();return 0;
  }
  return remaining-elapsed*(FadeMs/RiseMs);
 }
};
}
