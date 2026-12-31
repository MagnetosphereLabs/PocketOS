#pragma once
#include <cstdint>

namespace ui {

inline void nimSprite(const uint8_t* src,const uint16_t* pal,int top,int end,
                      int scale,uint16_t* column){
 int pos=4+*src++*scale;
 int y=top+(pos>>3);
 while(y<end){
  unsigned code=*src++;
  if(!code)break;
  unsigned index=code&31;
  pos+=((code>>5)+(index!=0))*scale;
  int next=top+(pos>>3);
  if(index){
   if(index==31)index=*src++;
   const uint16_t colour=pal[index];
   const int stop=next<end?next:end;
   for(int i=y<0?0:y;i<stop;++i)column[15*i]=colour;
  }
  y=next;
 }
}
}
