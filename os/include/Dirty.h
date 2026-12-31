#pragma once
#include "Paint.h"

namespace screen::dirty {
constexpr uint16_t all = 0xffff;

inline uint16_t span(int left,int right) {
 if(right<0 || left>=240 || left>right)return 0;
 const unsigned start=unsigned(std::max(0,left))/15u;
 const unsigned end=unsigned(std::min(239,right))/15u;
 return uint16_t((0xffffu<<start)&((1u<<(end+1))-1u));
}

inline uint16_t bounds(const ui::Op& o) {
 switch(o.type) {
  case 0:
  case 4:
  case 5:
  case 6:
  case 7:
  case 8:
  case 10:
  case 21:
  case 24:
  case 23:
  case 22:
  case 20:
  case 13:
  case 16:case 17:case 18:
  case 15:
  case 12:
  case 11:
   return span(o.x,int(o.x)+o.w-1);
  case 1:
   return span(std::min(o.x,o.w),std::max(o.x,o.w));
  case 2:
   return span(int(o.x)-2,int(o.x)+o.w+2);
  case 3:
   return span(int(o.x)-o.w,int(o.x)+o.w);
  default: return all;
 }
}

constexpr int bands=23;
constexpr int boundary(int i){
 return !i?0:i==bands?135:6*i-(i<=4?2:4);
}
constexpr int bandAt(int y){
 return y<26?(y+2)/6:std::min(bands-1,(y+4)/6);
}
struct Range {uint8_t first,end;};
constexpr Range whole{0,bands};
struct Rows {
 Range range[16];

 Range window(int col)const{
  const auto r=range[col];
  return !r.end||r.end-r.first>=bands-2?whole:r;
 }
 bool add(unsigned bits,const ui::Op& o){
  int lo=o.y,hi=o.y+o.h;
  switch(o.type){
   case 0:case 4:case 5:case 6:case 7:case 8:case 10:
   case 12:case 13:case 15:case 16:case 17:case 18:case 20:case 21:case 22:case 23:case 24:break;
   case 1:lo=std::min(o.y,o.h);hi=std::max(o.y,o.h)+1;break;
   case 2:ui::textBounds(o,lo,hi);break;
   case 3:lo=o.y-o.w;hi=o.y+o.w+1;break;
   default:return false;
  }
  lo=std::max(0,lo);hi=std::min(135,hi);
  if(lo>=hi)return true;
  const auto first=uint8_t(bandAt(lo)),end=uint8_t(bandAt(hi-1)+1);
  if(bits==all&&end-first>=bands-2)return false;
  while(bits){
   auto& r=range[__builtin_ctz(bits)];
   bits&=bits-1;
   r.first=r.end?std::min(first,r.first):first;
   r.end=std::max(end,r.end);
  }
  return true;
 }
};
static_assert(sizeof(Rows)==32,"one band pair per panel strip");

inline bool sameShape(const ui::Op& a,const ui::Op& b) {
 return a.x==b.x && a.y==b.y && a.w==b.w && a.h==b.h && a.c==b.c &&
        a.rad==b.rad && a.ax==b.ax && a.ay==b.ay && a.bx==b.bx && a.by==b.by;
}
inline bool matches(const ui::Scene& from,const ui::Op& a,
                    const ui::Scene& to,const ui::Op& b,uint16_t& mask) {
 if(a.type!=b.type)return false;
 if(a.type==2)return sameShape(a,b) && !std::strcmp(from.words+a.start,to.words+b.start);
 if(a.type==13||a.type==19||a.type==20||a.type==22)return sameShape(a,b) && !std::memcmp(from.words+a.start,to.words+b.start,a.ay);
 if(a.type==16)return sameShape(a,b)&&!std::memcmp(from.cells+a.start,to.cells+b.start,a.ax*a.ay);
 if(a.type!=7)return std::memcmp(&a,&b,sizeof a)==0;
 if(!sameShape(a,b))return false;
 const auto* p=from.cells+a.start;
 const auto* q=to.cells+b.start;
 if(!std::memcmp(p,q,a.ax*a.ay))return true;

 for(int x=0;x<a.ax;++x)for(int i=x;i<a.ax*a.ay;i+=a.ax){
  if(p[i]!=q[i]){
   const int left=a.x+x*a.rad;
   mask|=span(left,left+a.rad-1);
   break;
  }
 }
 return true;
}

inline uint16_t columns(const ui::Scene& from,const ui::Scene& to,Rows* rows=nullptr) {
 if(rows)*rows={};
 if(from.luminance!=to.luminance || from.bg!=to.bg || from.fg!=to.fg ||
    from.muted!=to.muted || from.plate!=to.plate || from.accent!=to.accent ||
    from.focus!=to.focus || from.round!=to.round)return all;
 if(from.luminance!=255)rows=nullptr;
 int m=from.n,n=to.n;
 uint16_t mask=0,grid=0;

 int budget=48;
 auto change=[&](const ui::Op& o){
  const auto bits=bounds(o);
  mask|=bits;
  if(rows&&bits&&(--budget<0||!rows->add(bits,o))){
   *rows={};rows=nullptr;
  }
 };

 if(m!=n)while(m && n && matches(from,from.ops[m-1],to,to.ops[n-1],grid)){
  --m;--n;
 }
 int i=0;
 for(;i<m&&i<n;++i){
  auto& a=from.ops[i];auto& b=to.ops[i];
  if(!matches(from,a,to,b,grid)){change(a);change(b);}
  if(!rows&&(mask|grid)==all)return all;
 }
 for(int j=i;j<m;++j)change(from.ops[j]);
 for(int j=i;j<n;++j)change(to.ops[j]);

 if(rows&&grid)for(int j=0;j<16;++j)if(grid&(1u<<j))rows->range[j]=whole;
 return mask|grid;
}
}
