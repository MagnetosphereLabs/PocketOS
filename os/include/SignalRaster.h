#pragma once
#include "Paint.h"
#include <cstddef>
#include <cstdlib>

namespace sigplot {
struct Trace {
 int8_t dbm[201],floor,median;
 uint8_t count,cursor=255,phase,sparse,envelope;
};
struct Spectrum {
 uint8_t value[52],ref[52];
 uint8_t cursor=255,phase,showRef,stale,empty,missingPlusOne=0;
};
struct Change {
 uint8_t data[48][13];
 uint8_t cursor=255,peak,gap[48];
};
struct Surface {
 uint8_t data[25][26];
 int8_t angle;
 uint8_t steep,mesh,gap[25],missingPlusOne[25];
};
struct Stability {
 uint16_t ms[120],high,target;
 uint8_t count,cursor=255;
};
struct Point {uint8_t x,y;};
struct Room {
 Point corner[24],sample[48],zone[8],best,base,ap;
 uint8_t corners,samples,zones,score[8],phase,layer;
 int8_t winner=-1;
 uint8_t heat[18][29];
};

namespace detail {
enum Kind:uint8_t{signal,spectrum,change,surface,stability,room};
template<typename T>
inline bool put(ui::Scene& s,const T& plot,int dx,Kind kind,int x,int w,int y,int h){
 static_assert(sizeof(T)<=704,"preserve room for UI text and notifications");
 if(s.n>=100||s.used<0||s.used>int(sizeof s.words-sizeof(T))||dx<=-240||dx>=240)return false;
 std::memcpy(s.words+s.used,&plot,sizeof(T));
 s.ops[s.n++]={int16_t(x+dx),int16_t(y),int16_t(w),int16_t(h),0,uint16_t(s.used),
               22,kind,int16_t(x),int16_t(sizeof(T)),0,0};
 s.used+=sizeof(T);
 return true;
}
}
inline bool draw(ui::Scene& s,const Trace& t,int dx=0){return detail::put(s,t,dx,detail::signal,1,165,27,72);}
inline bool draw(ui::Scene& s,const Spectrum& t,int dx=0){return detail::put(s,t,dx,detail::spectrum,1,239,27,72);}
inline bool draw(ui::Scene& s,const Change& t,int dx=0){return detail::put(s,t,dx,detail::change,8,201,30,82);}
inline bool draw(ui::Scene& s,const Surface& t,int dx=0){
 if(!detail::put(s,t,dx,detail::surface,7,211,27,87))return false;

 auto sine=[](int d){
  int x=d*(180-d),y=40500-x;
  return int16_t((4096*x+y/2)/y);
 };
 auto& op=s.ops[s.n-1];
 int angle=std::min(90,std::abs(int(t.angle)));
 op.bx=sine(90-angle);op.by=sine(angle);
 return true;
}
inline bool draw(ui::Scene& s,const Stability& t,int dx=0){return detail::put(s,t,dx,detail::stability,8,153,34,65);}
inline bool draw(ui::Scene& s,const Room& t,int dx=0){
 if(!detail::put(s,t,dx,detail::room,3,140,27,86))return false;

 bool animated=!t.layer;
 if(t.layer==3)for(int k=0;k<std::min(8,int(t.zones));++k)if(t.score[k]>=10)animated=true;
 if(!animated)s.words[s.ops[s.n-1].start+offsetof(Room,phase)]=0;
 return true;
}
}
