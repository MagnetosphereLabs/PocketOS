#pragma once
#include <cstdint>
#include <cstring>
#include "Paint.h"

namespace ui {

inline bool nimInflate(const uint8_t* src,int bytes,uint8_t* dst,int n){
 const uint8_t* end=src+bytes;
 int used=0;
 auto count=[&](int code)->int{
  if(code==15){
   unsigned b;
   do{
    if(src==end||code>n)return n+1;
    b=*src++;code+=b;
   }while(b==255);
  }
  return code;
 };
 while(src<end){
  unsigned token=*src++;
  int literals=count(token>>4);
  if(literals>n-used||literals>end-src)return false;
  if(literals){
   memcpy(dst+used,src,literals);
   src+=literals;used+=literals;
  }
  if(src==end)return used==n;
  if(end-src<2)return false;
  int distance=src[0]+(int(src[1])<<8);
  src+=2;
  int length=4+count(token&15);
  if(!distance||distance>used||length>n-used)return false;
  uint8_t* out=dst+used;
  if(distance==1)memset(out,out[-1],length);
  else if(distance>=length)memcpy(out,out-distance,length);
  else for(int i=0;i<length;i++)out[i]=out[i-distance];
  used+=length;
 }
 return false;
}

template<class Image>
__attribute__((noinline)) void nimScenery(const Image& im,const Op& o,int left,uint16_t* p){
 constexpr int band=34;
 uint8_t scratch[15*band];
 int scale=o.rad>>1,first=std::max(left,int(o.x)),end=std::min(left+15,int(o.x+o.w));
 const bool direct=scale==8&&!(o.rad&1);
 const uint16_t* pal=im.pal;
 while(first<end){
  int a=first,strip=-1;
  uint8_t map[15];
  if(direct){strip=(first-o.x)/15;first=std::min(end,o.x+15*(strip+1));}
  else while(first<end){
   int x=std::min(int(im.w)-1,((first-o.x)*8+4)/scale);
   if(o.rad&1)x=im.w-1-x;
   if(strip!=-1&&strip!=x/15)break;
   strip=x/15;map[first-left]=x%15;++first;
  }
  int w=std::min(15,int(im.w)-15*strip);
  auto* src=im.stream+im.cols[strip];
  auto* stop=im.stream+im.cols[strip+1];
  for(int j=0;j<im.h;j+=band){
   int h=std::min(band,int(im.h)-j);
   int top=o.y+((j*scale+4)>>3);
   if(top>=135)break;
   if(stop-src<2)return;
   int header=src[0]+(int(src[1])<<8),len=header&0x3fff;
   src+=2;
   if(len>stop-src)return;
   const uint8_t* pix=src;
   src+=len;
   if(o.y+(((j+h)*scale+4)>>3)<=0)continue;
   if(header&0x8000){
    if(len!=w*h)return;
   }else{
    if(!nimInflate(pix,len,scratch,w*h))return;
    pix=scratch;
   }
   const int stride=(header&0x4000)?1:w;
   const int step=(header&0x4000)?h:1;
   if(direct){
    const int y0=std::max(0,-top),y1=std::min(h,135-top);
    const int from=a-o.x-15*strip,offset=a-left;
    if(step==1){
     for(int row=y0;row<y1;row++){
      auto* line=p+15*(top+row)+offset;
      const auto* idx=pix+row*w+from;
      for(int i=0;i<first-a;i++)if(idx[i])line[i]=pal[idx[i]];
     }
    }else{
     for(int i=0;i<first-a;i++){
      const auto* idx=pix+(from+i)*h;
      for(int row=y0;row<y1;row++)if(idx[row])p[(top+row)*15+i+offset]=pal[idx[row]];
     }
    }
   }else{
    for(int x=a-left;x<first-left;x++){
     const auto* idx=pix+map[x]*step;
     int y=top;
     for(int row=0;row<h&&y<135;row++){
      int next=std::min(135,o.y+(((j+row+1)*scale+4)>>3));
      int col=idx[row*stride];
      if(col)for(int k=std::max(0,y);k<next;k++)p[k*15+x]=pal[col];
      y=next;
     }
    }
   }
  }
 }
}
}
