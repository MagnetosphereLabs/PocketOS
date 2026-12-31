#pragma once
#include "Paint.h"

namespace lab90 {
constexpr int bands=24, columns=56, stride=bands/2, packed=stride*columns;
inline void waterfall(const ui::Scene& s,const ui::Op& o,int left,ui::Color* p,int y0,int y1){
 using ui::rgb;
 static constexpr ui::Color heat[]={
  rgb(0x0c1628),rgb(0x142444),rgb(0x1d305b),rgb(0x27407d),
  rgb(0x354c9d),rgb(0x4159bf),rgb(0x336dd6),rgb(0x218ee5),
  rgb(0x26b5e0),rgb(0x2cd4c1),rgb(0x73e7a0),rgb(0xc7f77f),
  rgb(0xffea6e),rgb(0xffb752),rgb(0xff8147),rgb(0xff5265)
 };
 if(o.ay!=packed||o.start+packed>s.used)return;
 const uint8_t* data=reinterpret_cast<const uint8_t*>(s.words)+o.start;
 const int end=std::min(y1,int(o.y)+bands*3);
 for(int x=std::max(left,int(o.x));x<std::min(left+15,int(o.x)+columns*4);++x){
  const auto* col=data+((x-o.x)/4)*stride;
  for(int y=std::max(y0,int(o.y));y<end;++y){
   const int row=bands-1-(y-o.y)/3;
   const int value=(col[row/2]>>(4*(row%2)))&15;
   p[y*15+x-left]=heat[value];
  }
 }
}
}
