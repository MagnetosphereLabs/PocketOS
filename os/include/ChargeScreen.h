#pragma once
#include <stdint.h>
#include <stdio.h>

namespace chargeui {
namespace detail {
constexpr uint16_t green=0x4f33;
inline int clip(int n){return n<=0?0:n>=16?16:n;}
inline int magnitude(int n){return n<0?-n:n;}
inline uint16_t blend(unsigned a,unsigned b,int opacity){
 const unsigned w=clip(opacity);
 return ((((a&0xf81f)*(16-w)+(b&0xf81f)*w+0x4008)>>4)&0xf81f)
       |((((a&0x07e0)*(16-w)+(b&0x07e0)*w+0x0100)>>4)&0x07e0);
}

inline int bolt(int x,int y){
 if(y<4||y>21)return 0;
 int left=0,right=0;
 if(y<14)left=112-(y-4)*4-2;
 else left=96-(y-14);
 if(y<12)right=104+(11-y);
 else right=126-(y-12)*4;
 const int l=left>4*x?left:4*x,r=right<4*x+4?right:4*x+4;
 return clip((r-l)*4);
}
template<class Display> void battery(Display& d,int pct,uint32_t ms){

 alignas(4) uint16_t strip[54*2];
 const int phase=int(ms%2400u)*90/600-80;
 const int fill=2+(pct*46+50)/100;
 for(int pair=0;pair<26;pair+=2){
  for(int y=pair;y<pair+2;++y)for(int x=0;x<54;++x){
   uint16_t pixel=0;
   if(x<50){
    const int xx=magnitude(2*x-49),yy=magnitude(2*y-25);
    const int dx=xx>36?xx-36:0,dy=yy>12?yy-12:0;
    const int r=dx*dx+dy*dy;
    const int sweep=clip(19-magnitude(x*4+y-13-phase)/3);
    const uint16_t shade=blend(0x0103,0x03cc,sweep);
    pixel=blend(0,green,(225-r)*16/56);
    pixel=blend(pixel,x<fill?green:shade,(121-r)*16/40);
    pixel=blend(pixel,0xffff,bolt(x,y));
   }else if(x>50&&y>=8&&y<18){
    pixel=x==53&&(y==8||y==17)?0:x==53&&(y==9||y==16)?0x35ae:green;
   }
   strip[(y-pair)*54+x]=__builtin_bswap16(pixel);
  }
  d.pushImage(93,21+pair,54,2,strip);
 }
}
}
template<class Display> void draw(Display& d,int percent,bool charging,uint32_t elapsed,bool initial){
 const int pct=percent<0?0:percent>100?100:percent;
 if(initial){
  if(d.width()!=240)d.setRotation(1);
  d.fillScreen(0);d.setTextDatum(middle_center);d.setFont(&fonts::Font2);
  d.setTextColor(0xffff,0);
  char line[32];
  if(!charging){
   d.drawRoundRect(103,20,32,16,4,0xf30a);
   d.fillRoundRect(136,25,3,6,1,0xf30a);
   d.fillRoundRect(106,23,3,10,1,0xf30a);
   snprintf(line,sizeof line,"Battery at %d%%,",pct);
   d.drawString(line,120,58);
   d.setTextColor(0xce59,0);
   d.drawString("please recharge to continue using.",120,82);
   return;
  }
  d.setSwapBytes(false);
  snprintf(line,sizeof line,"Charging   %d%%",pct);
  d.drawString(line,120,65);

  const int dot=120-d.textWidth(line)/2+d.textWidth("Charging")+d.textWidth("   ")/2;
  d.fillRoundRect(dot-2,63,3,3,1,detail::green);
  d.setTextColor(0xce59,0);
  d.drawString("PocketOS will resume at 10%.",120,89);
 }
 if(charging)detail::battery(d,pct,elapsed);
}
}
