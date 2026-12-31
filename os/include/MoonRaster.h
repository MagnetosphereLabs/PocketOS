#pragma once
#include "Paint.h"

namespace lunar90 {
constexpr int radius=35;
struct Edges {
 uint16_t row[4*radius]{};
 constexpr Edges(){
  for(int i=0;i<4*radius;i++){
   const int y=4*i+2,remaining=(16*radius)*(16*radius)-y*y;
   int lo=0,hi=16*radius+1;
   while(hi-lo>1){
    int m=(lo+hi)/2;
    if(m*m<=remaining)lo=m;else hi=m;
   }
   row[i]=lo;
  }
 }
};
inline void disk(const ui::Op& o,int left,ui::Color* pixels,int y0,int y1){
 using namespace ui;
 static constexpr Edges edges{};
 const int cx=o.x+radius,cy=o.y+radius;
 int first=std::max(left,int(o.x)),last=std::min(left+15,int(o.x)+2*radius);
 if(last<=first)return;
 for(int y=std::max(int(o.y),y0);y<std::min(y1,cy+radius);y++){
  const int row=y>=cy?y-cy:cy-1-y;
  int extent[4],rim[4];
  for(int i=0;i<4;i++){
   extent[i]=int(edges.row[4*row+i]);
   rim[i]=extent[i]*o.ax/1024;
  }
  for(int x=first;x<last;x++){
   const int a=(o.ay?x-cx:cx-1-x)*16;
   int area=0,sun=0;
   for(int i=0;i<4;i++){
    const int high=std::min(a+16,extent[i]);
    area+=std::max(0,high-std::max(-extent[i],a));
    sun+=std::max(0,high-std::max(rim[i],a));
   }
   if(!area)continue;

   const int u=x-cx,v=y-cy;
   auto mark=[&](int dx,int dy,int r){return (u-dx)*(u-dx)+(v-dy)*(v-dy)<r*r;};
   bool sea=mark(-9,-13,9)||mark(-19,-4,7)||mark(7,-6,5)||mark(14,1,6)||mark(22,-6,3)||mark(-4,20,4);
   auto light=sea?rgb(0xdad7c7):rgb(0xfff4d9);
   auto dark=sea?rgb(0x25324b):rgb(0x303f58);
   auto color=mix(dark,light,(sun*15+area/2)/area);
   auto& pixel=pixels[y*15+x-left];
   pixel=mix(pixel,color,(area*o.rad+32)/64);
  }
 }
}
}
