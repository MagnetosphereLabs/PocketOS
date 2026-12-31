#pragma once
#include <cstddef>
#include "Paint.h"
#include "NimSprite.h"
#include "NimScenery.h"
namespace ui {

struct NimImage {uint16_t w,h; const uint16_t* cols; const uint8_t* stream; const uint16_t* pal;};
inline void nimArt(Scene& c,const NimImage& im,int x,int y,bool flip,int eighths){
 const int w=(im.w*eighths+4)>>3,h=(im.h*eighths+4)>>3;
 if(c.n>=100||x>=240||x+w<=0||y>=135||y+h<=0||!w||!h||eighths<1)return;
 auto& o=c.ops[c.n++];
 o={int16_t(x),int16_t(y),int16_t(w),int16_t(h),0,0,15,uint8_t((eighths<<1)|flip),0,0,0,0};
 const auto* addr=&im;
 static_assert(sizeof(addr)<=sizeof(Op)-offsetof(Op,ax),"op");
 memcpy(reinterpret_cast<unsigned char*>(&o)+offsetof(Op,ax),&addr,sizeof(addr));
}
inline void art(Scene& c,const NimImage& im,int x,int y,bool flip=false,int scale=1){
 nimArt(c,im,x,y,flip,scale*8);
}
inline void nimTile(const Op& o,int left,uint16_t* p){
 const NimImage* im;
 memcpy(&im,reinterpret_cast<const unsigned char*>(&o)+offsetof(Op,ax),sizeof(im));
 const int scale=o.rad>>1, right=std::min(left+15,int(o.x+o.w)),end=std::min(135,int(o.y+o.h));
 if(im->stream[0]==3){nimScenery(*im,o,left,p);return;}
 const bool tight=im->stream[0];
 for(int x=std::max(left,int(o.x));x<right;x++){
  int col=((x-o.x)*8+4)/scale;
  if(col>=im->w)col=im->w-1;
  const uint8_t *src=im->stream+im->cols[(o.rad&1)?im->w-1-col:col];
  if(im->stream[0]==2){nimSprite(src,im->pal,o.y,end,scale,p+x-left);continue;}
  int top=o.y,pos=4;
  while(top<end){
   unsigned code=*src++;
   if(tight||(code&128)){
    unsigned idx=tight?code&31:*src++;
    pos+=(tight?1+(code>>5):(code&127)+1)*scale;
    int next=o.y+(pos>>3);
    if(idx)for(int y=std::max(0,top);y<std::min(end,next);++y)p[y*15+x-left]=im->pal[idx];
    top=next;
   }else{
    for(unsigned i=0;i<=code;++i){
     unsigned idx=*src++;pos+=scale;int next=o.y+(pos>>3);
     if(idx)for(int y=std::max(0,top);y<std::min(end,next);++y)p[y*15+x-left]=im->pal[idx];
     top=next;
    }
   }
  }
 }
}
}
