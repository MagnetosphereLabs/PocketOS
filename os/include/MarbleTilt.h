#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace marble {

struct Tilt {
 struct V {
  float x=0,y=0,z=0;
  V operator+(V b)const{return {x+b.x,y+b.y,z+b.z};}
  V operator-(V b)const{return {x-b.x,y-b.y,z-b.z};}
  V operator*(float s)const{return {x*s,y*s,z*s};}
  float dot(V b)const{return x*b.x+y*b.y+z*b.z;}
  V cross(V b)const{return {y*b.z-z*b.y,z*b.x-x*b.z,x*b.y-y*b.x};}
  float len()const{return sqrtf(dot(*this));}
  V unit()const{float m=len();return m>.001f?(*this)*(1/m):V{0,0,1};}
 };
 V up{0,0,1},base{},bias{},right{},top{},aMean{},gMean{};
 uint32_t stamp=0,quiet=0,serial=0;
 int n=0;
 float x=0,y=0;
 bool tracking=false,calibrated=false;
 void gap(){tracking=false;quiet=0;n=0;x=y=0;}
 void begin(){*this=Tilt{};}
 void sample(uint32_t us,V a,V g,bool acquire){
  const float length=a.len(),speed=g.len();
  if(!std::isfinite(length)||!std::isfinite(speed)||length<.12f||speed>1900){gap();return;}
  const V unit=a*(1.f/length);
  if(uint32_t(us-stamp)>100000)gap();
  uint32_t elapsed=tracking?us-stamp:0;
  stamp=us;++serial;
  if(!tracking){up=unit;tracking=true;}
  if(!calibrated){
   up=unit;
   if(!acquire)return;
   if(fabsf(length-1)>.09f||speed>6.f||unit.z<.28f||
      (n&&((unit-aMean).len()>.035f||(g-gMean).len()>3.5f))){
    n=0;quiet=0;return;
   }
   const float weight=1.f/++n;
   aMean=aMean+(unit-aMean)*weight;gMean=gMean+(g-gMean)*weight;
   quiet+=elapsed;
   if(quiet<540000||n<21)return;
   base=up=aMean.unit();bias=gMean;
   right=(V{1,0,0}-base*base.x).unit();
   top=base.cross(right).unit();calibrated=true;
   return;
  }

  float dt=elapsed*1.e-6f;
  V radians=(g-bias)*(.01745329252f*dt);
  V mid=up+up.cross(radians)*.5f;
  up=(up+mid.cross(radians)).unit();
  const float trust=std::clamp(1.f-6.f*fabsf(length-1),0.f,1.f);
  up=(up+(unit-up)*(trust*dt/(.135f+dt))).unit();
  float dx=-up.dot(right),dy=up.dot(top);
  float r=sqrtf(dx*dx+dy*dy);

  float f=std::clamp((r-.009f)*2.735f,0.f,1.f);
  float scale=r>.009f?f*(.80f+.20f*f)/r:0;
  x=dx*scale;y=dy*scale;
 }
};
}
