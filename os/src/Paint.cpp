#include "DisplayText.h"
#include "Paint.h"
#include "MusicLibrary.h"
#ifndef ARDUINO_ARCH_ESP32

namespace pmusic::lib { __attribute__((weak)) bool column(uint32_t,int,uint8_t*,int){return false;} }
#endif
#include "LabRaster.h"
#include "SignalRaster.h"
#include "SignalRaster.inc"
#include "MoonRaster.h"
#include "MarbleWorld.h"
#include "NimPacked.h"
#include <cstdio>
#include <cstddef>
#include <cmath>
namespace ui {
using namespace std;

struct Glyph{uint16_t pos;uint8_t x:3,w:5;int8_t y;uint8_t h,adv;};
static_assert(sizeof(Glyph)==6);
struct Font{const uint8_t *px;const Glyph *g;int middle;};
#include "AtlasColumns.inc"

struct IconRow {uint16_t offset,palette;};
struct IconImage {
 const IconRow* rows;
 const uint16_t* colors;
 const uint8_t* indices;
 const uint16_t* corners;
 const uint8_t* edge;
};
#include "IconRows.inc"
#include "MarbleArt.inc"
static_assert(sizeof(music38)==3*sizeof(IconImage)&&sizeof(music56)==3*sizeof(IconImage));
static_assert(sizeof(icons38)/sizeof(IconImage)==22&&sizeof(badges)/sizeof(IconImage)==11);
static_assert(sizeof(folders38)==4*sizeof(IconImage)&&sizeof(folders56)==4*sizeof(IconImage));
void textBounds(const Op& op,int& first,int& stop){
 const unsigned face=op.ax?unsigned(Mini):op.rad;
 if(face>=sizeof(glyphRange)/sizeof(*glyphRange)){first=0;stop=135;return;}
 first=op.y+glyphRange[face][0];
 stop=op.y+glyphRange[face][1];
 if(op.ax){
  const int center=op.y-faces[Mini].middle;
  first=min(first,center-4);stop=max(stop,center+5);
 }
}
#include "BootMark.inc"
static const Glyph& glyph(Face f,unsigned char c){return faces[f].g[(c>=32&&c<127?c:63)-32];}
int width(const char*t,Face f){
 int w=0;
 while(*t)if(char c=displaytext::next(t))w+=glyph(f,c).adv;
 return w;
}
TextTail fitSuffix(const char* text,int caret,Face face,int room){
 const char* from=text+caret;
 int pixels=0;
 while(from>text){
  const char* start=from-1;
  while(start>text&&from-start<4&&displaytext::continuation(*start))--start;
  const char* p=start;
  char c=displaytext::ascii(displaytext::decode(p,from));
  if(p!=from){start=from-1;c='?';}
  int next=pixels+(c?glyph(face,c).adv:0);
  if(next>room)break;
  from=start;pixels=next;
 }
 return {from,pixels};
}
int fitPrefix(const char* text,Face face,int room,int reserve){
 int used=0,shorter=0;
 const char* p=text;
 while(*p){
  if(char c=displaytext::next(p))used+=glyph(face,c).adv;
  if(used>room)return shorter;
  if(used<=room-reserve)shorter=p-text;
 }
 return p-text;
}
const char* ellipsize(char* out,int capacity,const char* text,Face face,int room){
 int n=fitPrefix(text,face,room,3*glyph(face,'.').adv);
 if(!text[n]||capacity<4)return text;
 n=min(n,capacity-4);
 while(n>0&&displaytext::continuation(text[n]))--n;
 if(text!=out)memmove(out,text,n);
 memcpy(out+n,"...",4);
 return out;
}
Color mix(Color a,Color b,int t){
 if(t<=0)return a;if(t>=15)return b;
 int r=((a>>11)*(15-t)+(b>>11)*t+7)/15;
 int g=(((a>>5)&63)*(15-t)+((b>>5)&63)*t+7)/15;
 int s=((a&31)*(15-t)+(b&31)*t+7)/15;
 return (r<<11)|(g<<5)|s;
}
void Scene::begin(int theme,int tint,bool alt){
 forgetPrivate();
 transition={};n=used=filled=0;luminance=255;round=alt;hasStatus=false;scrolling=false;fixedHeader=false;
 const uint32_t dark[]={0x88efcb,0x8ac8ff,0xc3afff,0xffb788,0xffa9c1,0xffdb76};
 const uint32_t light[]={0x006951,0x155bae,0x5733a0,0x9b430c,0xa02746,0x825800};
 bool day=theme==2;
 bg=rgb(day?0xf5f8fa:(theme==1?0x000000:0x0b1220));
 fg=rgb(day?0x0b182a:0xf4f7fc);muted=rgb(day?0x455974:0xa2b3cb);
 plate=rgb(day?0xe0e7ee:(theme==1?0x1a1c20:0x213148));
 accent=rgb(day?light[tint%6]:dark[tint%6]);focus=rgb(day?0xffffff:0x07172a);
}

void Scene::grid(int x,int y,const uint8_t* data,int cols,int rows,int cellSize){
 if(!data||n>=100||cols<1||cols>12||rows<1||rows>20||cellSize<3||cellSize>16||
    filled+cols*rows>int(sizeof cells))return;
 memcpy(cells+filled,data,cols*rows);
 ops[n++]={int16_t(x),int16_t(y),int16_t(cols*cellSize),int16_t(rows*cellSize),
           0,uint16_t(filled),7,uint8_t(cellSize),int16_t(cols),int16_t(rows),0,0};
 filled+=cols*rows;
}

void Scene::qr(int x,int y,const uint8_t* bits,int side,int scale){
 if(!bits||n>=100||side<21||side>57||scale<1||scale>6)return;
 int bytes=(side*side+7)/8;
 if(used+bytes>int(sizeof words))return;
 memcpy(words+used,bits,bytes);
 ops[n++]={int16_t(x),int16_t(y),int16_t(side*scale),int16_t(side*scale),
           0,uint16_t(used),13,uint8_t(scale),int16_t(side),int16_t(bytes),0,0};
 used+=bytes;
}
void Scene::sprite(int x,int y,const Sprite& im,bool flipX,int nx,int ny,bool flipY){
 if(n>=100||!im.w||!im.h||!im.pixels||!im.palette||nx<1||ny<1||
    nx>32767/im.w||ny>32767/im.h||x>=240||y>=135||x<=-nx*im.w||y<=-ny*im.h)return;
 Op& op=ops[n++];
 op={int16_t(x),int16_t(y),int16_t(nx*im.w),int16_t(ny*im.h),0,0,12,uint8_t(flipX+2*flipY),0,0,0,0};
 const Sprite* addr=&im;
 static_assert(sizeof(addr)<=sizeof(Op)-offsetof(Op,ax));
 memcpy(reinterpret_cast<unsigned char*>(&op)+offsetof(Op,ax),&addr,sizeof(addr));
}
void Scene::box(int x,int y,int w,int h,Color c,int r){
 if(n<100&&w>0&&h>0)ops[n++]={int16_t(x),int16_t(y),int16_t(w),int16_t(h),c,0,0,uint8_t(min(r,min(w,h)/2))};
}
void Scene::line(int x,int y,int x2,int y2,Color c){
 if(n<100)ops[n++]={int16_t(x),int16_t(y),int16_t(x2),int16_t(y2),c,0,1,0};
}
void Scene::icon(int x,int y,int id,int size,int strength){
 if(n>=100||id<0||id>=55||strength<=0)return;
 int z=id>=16&&id<27?18:clamp(size,12,56);
 ops[n++]={int16_t(x),int16_t(y),int16_t(z),int16_t(z),0,uint16_t(min(15,strength)),4,uint8_t(id)};
}
void Scene::folderShell(int x,int y,bool games,int opacity){

 const int before=n;
 icon(x,y,games?32:31,56,opacity);
 if(n!=before)ops[before].ax=1;
}
void Scene::surface(int x,int y,int w,int h,int radius,Color top,Color bottom,Color rim){
 if(n>=100||w<3||h<3)return;
 ops[n++]={int16_t(x),int16_t(y),int16_t(w),int16_t(h),top,bottom,6,uint8_t(clamp(radius,1,min(24,min(w,h)/2))),0,0,0,0};

 ops[n-1].ax=int16_t(rim);
}
void Scene::glow(int x,int y,Color color){
 if(n<100)ops[n++]={int16_t(x-58),int16_t(y-36),116,72,color,0,5,0};
}
void Scene::arc(int x,int y,int radius,int thickness,int start,int sweep,Color color){
 if(n>=100||radius<1||radius>160||thickness<1||!sweep)return;
 if(sweep<0){start+=sweep;sweep=-sweep;}
 constexpr float toRad=3.14159265f/180.f;
 auto axis=[](float a){return int16_t(lroundf(a*8192));};
 auto& op=ops[n++];
 op={int16_t(x),int16_t(y),int16_t(radius),int16_t(min(360,sweep)),color,0,3,uint8_t(min(radius,thickness))};

 if(sweep>=360)return;
 float a=start*toRad,b=(start+sweep)*toRad;
 op.ax=axis(sinf(a));op.ay=axis(-cosf(a));op.bx=axis(sinf(b));op.by=axis(-cosf(b));
}
void Scene::text(int x,int mid,const char*t,Face f,Color c,int room,int align){
 if(!t||!*t||n>=100||used>=980)return;
 if(round&&f==Body)f=Round;if(round&&f==Bold)f=RoundBold;
 int w=0,start=used;
 while(*t&&used<988){
  char ch=displaytext::next(t);
  if(!ch)continue;
  if(w+glyph(f,ch).adv>room)break;
  w+=glyph(f,ch).adv;words[used++]=ch;
 }
 words[used++]=0;
 if(align==1)x-=w/2;else if(align==2)x-=w;
 ops[n++]={int16_t(x),int16_t(mid+faces[f].middle),int16_t(w),0,c,uint16_t(start),2,uint8_t(f)};
}
static constexpr Color alertInk(Color bg){
 return bg==rgb(0xf5f8fa)?rgb(0xba2235):rgb(0xff615f);
}
void Scene::status(const char* title,const char* clock,int battery,int wifi,int bt,bool hot,uint8_t supply){
 hasStatus=true;
 constexpr int center=11;
 const bool full=supply==2,low=!supply&&battery>=0&&battery<=10;
 const Color green=bg==rgb(0xf5f8fa)?rgb(0x007544):rgb(0x48e69a);
 const Color outline=low?alertInk(bg):full?green:fg;
 box(207,center-5,21,11,outline,3);box(229,center-2,2,5,outline,1);
 if(!full){
  box(208,center-4,19,9,bg,2);
  if(battery<0){if(!supply)box(214,center,7,1,muted);}
  else{

   const int area=167*min(battery,100);
   const int w=area<700?0:area>=16700?19:min(18,1+(area-700)/900);
   const int edge=(w==0||w==18)?7:9;
   const int part=w==19?0:area-(w?700+(w-1)*900:0);
   const Color fill=low?alertInk(bg):supply?green:accent;

   if(area&&n<100)ops[n++]={208,center-4,int16_t(w+(part!=0)),9,fill,
      mix(bg,fill,(15*part+50*edge)/(100*edge)),24,uint8_t(w)};
  }
 }
 if(supply&&n<100)ops[n++]={213,center-4,9,9,full?bg:fg,0,10,supply,0,0,0,0};

 const char* period=strchr(clock,' ');
 int x;
 if(period && period-clock>=4 && period-clock<=6 && (!strcmp(period," AM") || !strcmp(period," PM"))){
  char digits[7]={};
  const int len=period-clock;
  memcpy(digits,clock,len);

  const auto &first=glyph(Nav,period[1]), &m=glyph(Nav,'M'), &last=glyph(Nav,digits[len-1]);
  constexpr int gap=5;
  const int label=207-gap-(first.adv+m.x+m.w);
  const int digitEnd=label+first.x-gap+(last.adv-last.x-last.w);
  text(digitEnd,center+1,digits,Nav,fg,46,2);
  text(label,center+1,period+1,Nav,fg,22);
  digits[len-2]=digits[len-1]='0';

  const int end=207-2*gap-(glyph(Nav,'A').adv+m.x+m.w)+glyph(Nav,'A').x;
  x=end-width(digits,Nav)-5+min(1,int(glyph(Nav,digits[0]).x));
 }else{
  period=nullptr;
  text(199,center+1,clock,Nav,fg,49,2);
  x=199-width(clock,Nav)-9;
 }
 if(bt){
  Color b=bt==2?accent:mix(bg,muted,10);

  x-=7;
  for(int j=0;j<2;++j){
   line(x+3+j,center-5,x+3+j,center+5,b);
   line(x+3+j,center-5,x+6+j,center-2,b);
   line(x+6+j,center-2,x+j,center+3,b);
   line(x+j,center-3,x+6+j,center+2,b);
   line(x+6+j,center+2,x+3+j,center+5,b);
  }
  x-=period?4:7;
 }
 if(wifi>=0){
  x-=11;for(int k=0;k<3;k++)box(x+4*k,center+2-k*3,3,3+3*k,wifi>k?accent:mix(bg,muted,8),1);
  x-=period?4:7;
 }
 if(hot){
  if(period){x-=4;dot(x+2,center,2,rgb(0xff7555));}
  else{x-=9;dot(x+3,center,3,rgb(0xff7555));}
 }
 const int room=x-(period?13:12);

 const bool compact=width(title,Nav)>room;
 text(10,compact?center:center+1,title,compact?Mini:Nav,fg,room);
 box(9,center*2,222,1,plate);
}
void Scene::lowBattery(int percent,uint32_t ageMs,bool animate){
 if(percent<0||n>100||(n&&(ops[n-1].type==11||ops[n-1].type==14)))return;
 if(percent==1){

  constexpr uint32_t hold=6000,span=280,cube=span*span*span;
  if(ageMs>=hold)return;
  const uint32_t t=animate?min({ageMs,hold-ageMs,span}):span;
  const int reveal=(135u*t*t*(3*span-2*t)+cube/2)/cube;
  if(!reveal)return;

  const Color paper=fg==rgb(0x0b182a)?rgb(0xf5f8fa):bg;
  transition={};
  ops[n++]={0,int16_t(reveal-135),240,135,paper,0,14,0,0,0,0,0};
  return;
 }
 if(ageMs>=3800)return;

 const int t=animate?200-int(min<uint32_t>({200,ageMs,3800-ageMs})):0;
 const int y=1-(28*t*t*t+4000000)/8000000;
 if(y<=-27)return;
 Color red=alertInk(bg);
 const Color base=bg==rgb(0xf5f8fa)?Color(0xffff):plate;

 const int16_t side=hasStatus?7:40;
 ops[n++]={side,int16_t(y),int16_t(240-2*side),27,mix(base,red,1),base,11,12,
           int16_t(mix(base,red,6)),int16_t(min(percent,100)),0,0};
}
void Scene::menu(int idx,float highlight,const char* title,const char* value,int x){
 int y=28+idx*26;int dy=int(roundf(highlight*26));
 int t=max(0,15-abs(idx*26-dy)*15/18);
 Color tc=mix(fg,focus,t),vc=mix(muted,focus,t);
 int w=value?min(110,width(value,Nav)):14;
 text(15+x,y+12,title,t>7?Bold:Body,tc,199-w);
 if(value)text(223+x,y+12,value,Nav,vc,w,2);
 else {line(217+x,y+9,220+x,y+12,vc);line(220+x,y+12,217+x,y+15,vc);}
}

enum class HintPart : uint8_t { Letter,Vertical,Horizontal,Group,Equals };
static inline HintPart nextHint(const char*& s,int& advance){
 const char ch=*s++;
 if(ch==' ' && *s==' '){
  while(*s==' ')++s;
  advance=0;return HintPart::Group;
 }
 if(ch==' ' && s[0]=='=' && s[1]==' '){
  s+=2;advance=glyph(Mini,'=').adv;return HintPart::Equals;
 }
 if(ch=='U' && !strncmp(s,"p/Down = ",9)){
  s+=6;advance=17;return HintPart::Vertical;
 }
 if(ch=='L' && !strncmp(s,"eft/Right = ",12)){
  s+=9;advance=21;return HintPart::Horizontal;
 }
 advance=glyph(Mini,ch).adv;return HintPart::Letter;
}
void Scene::keys(int x,int mid,const char*t,Color key,Color label,int room,int align){
 if(!t||!*t||n>=100||used>=980)return;

 if(!strstr(t," = ")){text(x,mid,t,Mini,label,room,align);return;}
 int base=0,gaps=0,marks=0;
 const char* s=t;
 while(*s){
  int w;
  const HintPart part=nextHint(s,w);
  gaps+=part==HintPart::Group;marks+=part==HintPart::Equals;
  base+=w;
 }
 int pad=3;
 while(pad>1&&base+2*marks*pad+gaps*12>room)--pad;
 int gap=gaps?clamp((room-base-2*marks*pad)/gaps,6,18):1;
 const int w=base+2*marks*pad+gaps*gap;
 const int bytes=int(s-t)+1;
 if(w>room||used+bytes>989){text(x,mid,t,Mini,label,room,align);return;}
 if(align==1)x-=w/2;else if(align==2)x-=w;
 memcpy(words+used,t,bytes);
 ops[n++]={int16_t(x),int16_t(mid+faces[Mini].middle),int16_t(w),0,label,uint16_t(used),2,Mini,
           int16_t(gap),int16_t(pad),int16_t(key),int16_t(mix(bg,label,12))};
 used+=bytes;
}
void Scene::hint(const char* t){keys(120,124,t,mix(muted,fg,12),muted);}

void Scene::brand(int x,int y,int opacity){
 if(n>=100 || opacity<=0)return;
 ops[n++]={int16_t(x),int16_t(y),markSide,markSide,0,uint16_t(min(15,opacity)),8,0};
}
void Scene::boot(const char* name,float t){
 constexpr int gap=9;
 constexpr char product[]="PocketOS";
 const int opacity=clamp(int(roundf(t*15)),0,15);
 const int y=52+int(6*(1-t));
 const int start=(240-markSide-gap-width(product,Word))/2;
 brand(start,y-markSide/2,opacity);
 text(start+markSide+gap,y,product,Word,mix(bg,fg,opacity),190);
 char s[50];snprintf(s,sizeof(s),"Welcome%s%.19s",name[0]?", ":"",name);
 text(120,88+int(6*(1-t)),s,Body,mix(bg,muted,opacity),225,1);
}
#include "Intro.inc"
static void hintArrows(int left,Color*p,int x,int mid,bool vertical,Color ink){

 for(int k=0;k<2;k++){
  const int cx=x+(vertical?3+10*k:4+12*k),dir=k?1:-1;
  if(cx+4<left||cx-4>=left+15)continue;
  auto plot=[&](int a,int b){
   int u=cx+(vertical?b:dir*a)-left,y=mid+(vertical?dir*a:b);
   if(unsigned(u)<15&&unsigned(y)<135)p[y*15+u]=ink;
  };
  for(int a=-4;a<=4;a++)plot(a,0);
  for(int j=1;j<=3;j++){plot(4-j,j);plot(4-j,-j);}
 }
}

static inline uint32_t lanes(Color color){
 return (uint32_t(color)*65537u)&0x07e0f81fu;
}

static inline __attribute__((always_inline)) Color blendText(Color dst,uint32_t colors,unsigned n){
 uint32_t v=lanes(dst)*(15-n)+colors*n+8*0x00200801u;
 v+=(v>>4)&0x07e0f81fu;
 v+=(v>>8)&0x00600801u;
 v=(v>>4)&0x07e0f81fu;
 return Color(v|(v>>16));
}

static __attribute__((noinline)) void drawColumns(Color* p,int yy,const uint8_t* pixels,
                                                const Glyph& g,int lx,int rx,Color paint,uint32_t colors){
 const int top=max(0,-yy),end=min(int(g.h),135-yy);
 if(top>=end)return;
 const uint8_t* src=pixels+(g.pos&0x7fff);
 const int tall=g.h;
 auto put=[&](int i,int j,unsigned a) __attribute__((always_inline)){
  if(a){
   auto& d=p[(yy+j)*15+(i-lx)];
   d=a==15?paint:blendText(d,colors,a);
  }
 };
 if(g.pos&0x8000){

  const int section=lx>>2;
  const uint8_t* ptr=src+((g.w-1)>>2)+(section?src[section-1]:0);
  for(int i=section*4;i<rx;++i){
   if(i<lx){
    int j=0;
    while(j<tall){
     unsigned v=*ptr++;
     j+=v<0xe0?2:1+(v&15);
    }
    continue;
   }
   int j=0;
   while(j<tall){
    unsigned v=*ptr++;
    if(v<0xe0){

     if(j>=top&&j<end)put(i,j,(v>>4)+1);
     ++j;
     if(j>=top&&j<end)put(i,j,v&15);
     ++j;
    }else{

     const int stop=j+1+(v&15);
     if(v>=0xf0){
      for(int a=max(top,j);a<min(end,stop);a++)p[(yy+a)*15+(i-lx)]=paint;
     }
     j=stop;
    }
   }
  }
  return;
 }

 for(int i=lx;i<rx;i++){
  int b=i*tall+top;
  int j=top;
  if(b&1){put(i,j++,src[b>>1]>>4);++b;}
  const uint8_t* at=src+(b>>1);
  for(;j+1<end;j+=2){
   const unsigned v=*at++;
   if(v){put(i,j,v&15);put(i,j+1,v>>4);}
  }
  if(j<end)put(i,j,*at&15);
 }
}

template<bool rich=false>
static void letters(int left,Color*p,int x,int y,Face f,Color ink,const char* s,const Op* hints=nullptr){
 const int right=left+15;
 Color active=rich?Color(hints->bx):ink;
 while(*s&&x<right+2){
  char ch=*s;
  int pad=0;
  Color paint=active;
  if constexpr(!rich)++s;
  else{
   int w;
   const auto part=nextHint(s,w);
   if(part==HintPart::Group){x+=hints->ax;active=Color(hints->bx);continue;}
   if(part==HintPart::Vertical||part==HintPart::Horizontal){
    hintArrows(left,p,x,y-faces[Mini].middle,part==HintPart::Vertical,paint);
    x+=w;continue;
   }
   if(part==HintPart::Equals){
    pad=hints->ay;x+=pad;paint=Color(hints->by);active=ink;ch='=';
   }
  }
  const auto& g=glyph(f,ch);
  const int next=x+g.adv+pad;
  if(next<=left){x=next;continue;}
  const int xx=x+g.x,yy=y+g.y;
  x=next;
  const int lx=max(left-xx,0),rx=min(right-xx,int(g.w));
  if(lx>=rx)continue;
  drawColumns(p+(xx+lx-left),yy,faces[f].px,g,lx,rx,paint,lanes(paint));
 }
}
static void powerSymbol(const Op& o,int left,Color*p,Color bg){

 constexpr uint16_t bolt[]={0,0x060,0x030,0x018,0x0fe,0x030,0x018,0x00c,0};
 constexpr uint16_t plug[]={0x044,0x044,0x0fe,0x0fe,0x0fe,0x07c,0x038,0x010,0x010};
 const bool full=o.rad==2;
 for(int j=0;j<9;j++){
  const int y=o.y+j;if(y<0||y>=135)continue;
  unsigned mask=full?plug[j]:bolt[j];
  const unsigned cutout=full?0:((mask<<1)|(mask>>1)|(j?bolt[j-1]:0)|(j<8?bolt[j+1]:0));
  for(int i=max(0,left-o.x);i<min(9,left+15-o.x);i++){
   const unsigned bit=1u<<i;
   if(bit&(mask|cutout))p[y*15+o.x+i-left]=(bit&mask)?o.c:bg;
  }
 }
}
static void powerLabel(const Op& o,int left,Color*p,Color ink,Color red){
 const int mid=o.y+13;
 if(left<o.x+34){

  constexpr uint32_t image[]={0x0fffc,0x10002,0x20001,0x20039,0xe0039,0xe0039,
                              0xe0039,0x20039,0x20001,0x10002,0x0fffc};
  const int x=o.x+12;
  for(int j=0;j<11;j++){
   const int y=mid+j-5;if(y<0||y>=135)continue;
   for(int i=max(0,left-x);i<min(20,left+15-x);i++)
    if(image[j]&(1u<<i))p[y*15+x+i-left]=red;
  }
 }
 if(left<o.x+118)letters(left,p,o.x+39,mid+1+faces[Nav].middle,Nav,ink,"Low battery");
 if(left+15>o.x+o.w-56){
  char s[5]{};unsigned at=0,v=o.ay;
  if(v==100)s[at++]='1';
  if(v>=10)s[at++]='0'+(v/10)%10;
  s[at++]='0'+v%10;s[at++]='%';
  letters(left,p,o.x+o.w-12-width(s,Nav),mid+1+faces[Nav].middle,Nav,red,s);
 }
}

static void lastCharge(const Op& o,int left,Color* p,Color ink,Color muted,bool round){
 const int rows=135+o.y;
 const Color paper=o.c,red=alertInk(paper);
 if(rows<135){
  fill_n(p,15*rows,paper);

  const int depth=min(135-rows,4);
  for(int y=0;y<depth;++y)for(int x=0;x<15;++x){
   Color& v=p[(rows+y)*15+x];
   v=mix(v,muted,depth-y);
  }
 }

 const int center=40+o.y;
 for(int j=max(-15,-center);j<=15;++j){
  const int dy=max(0,abs(j)-7);
  for(int x=max(90,left);x<min(150,left+15);++x){
   const int dx=max(0,abs(x-117)-19);
   const int d=dx*dx+dy*dy;
   int alpha=clamp((81-d)*15/17,0,15);
   if(x>=97)alpha=min(alpha,max(0,(d-25)*15/11));
   if(x>=147&&abs(j)<=5)alpha=x==149&&abs(j)==5?4:15;
   if(alpha)p[(center+j)*15+x-left]=mix(paper,red,alpha);
  }
 }
 auto label=[&](const char* s,Face face,int y,Color color){
  letters(left,p,120-width(s,face)/2,o.y+y+faces[face].middle,face,color,s);
 };
 label("1% battery remaining",round?RoundBold:Bold,78,ink);
 label("Your device will shut down soon.",Nav,102,muted);
}

static void misoSky(const Sprite& im,int lo,int hi,int x,int y,int left,
                    int bottom,int hiddenStart,int hiddenEnd,uint16_t* p){
 const auto* data=im.pixels;
 int u=(lo-x)%im.w;
 for(int i=lo;i<hi;i++){
  const auto* src=data+(data[2*u]|(unsigned(data[2*u+1])<<8));
  int a=y;
  if(y>=0&&y+im.h<=135&&hiddenStart>=bottom){

   do{
    unsigned code=*src++;
    int count=(code>>4)+1;
    if(count==16)count=*src++;
    int b=a+count,ink=code&15;
    if(ink){
     const Color color=im.palette[ink];
     do{p[15*a+i-left]=color;}while(++a<b);
    }else a=b;
   }while(a<bottom);
  }else while(a<bottom){

   unsigned code=*src++;
   int count=(code>>4)+1;
   if(count==16)count=*src++;
   int b=a+count,ink=code&15;
   if(ink){
    const Color color=im.palette[ink];
    int r=max(a,0),z=min(b,bottom);
    if(hiddenStart<z&&hiddenEnd>r){
     for(;r<hiddenStart;r++)p[15*r+i-left]=color;
     r=hiddenEnd;
    }
    for(;r<z;r++)p[15*r+i-left]=color;
   }
   a=b;
  }
  if(++u==im.w)u=0;
 }
}
#include "CalcPlot.inc"
void Scene::tile(int left,uint16_t* p,int hiddenStart,int hiddenEnd,int y0,int y1)const{
 static constexpr uint8_t threshold[16]={0,8,2,10,12,4,14,6,3,11,1,9,15,7,13,5};
 int right=left+15;
 const bool covered=n&&ops[n-1].type==14&&!ops[n-1].y;
 const bool partial=y0!=0||y1!=135;
 fill_n(p+y0*15,15*(y1-y0),covered?ops[n-1].c:bg);
 for(int k=covered?n-1:0;k<n;k++){
  auto&o=ops[k];int x=o.x,y=o.y;

  if(partial){
   if(o.type==2){
    int top,end;textBounds(o,top,end);
    if(top>=y1||end<=y0)continue;
   }else if(o.type==1){
    if(max(y,int(o.h))<y0||min(y,int(o.h))>=y1)continue;
   }else if(o.type==3){
    if(y+o.w<y0||y-o.w>=y1)continue;
   }else if(o.type!=9&&o.type!=11&&o.type!=14&&(y+o.h<=y0||y>=y1))continue;
  }
  if(o.type==3){
   int r=o.w,ri=r-o.rad,rs=r*r,is=ri*ri;
   if(x+r<left||x-r>=right)continue;
   for(int j=max(-r,-y);j<=min(r,134-y);j++){
    int yy=j*j;
    for(int i=max(-r,left-x);i<min(r+1,right-x);i++){
     int d=i*i+yy;if(d>rs+r||d<is-ri)continue;
     if(o.h<360){
      bool after=o.ax*j-o.ay*i>=0, before=i*o.by-j*o.bx>=0;
      if(o.h<=180?(!after||!before):(!after&&!before))continue;
     }
     int a=15;
     if(d>rs-r)a=(rs+r-d)*15/(2*r);
     if(ri&&d<is+ri)a=min(a,(d-is+ri)*15/(2*ri));
     auto& v=p[(y+j)*15+x+i-left];v=a==15?o.c:mix(v,o.c,a);
    }
   }continue;
  }
  if(o.type==1){
   if(max<int>(x,o.w)<left||min<int>(x,o.w)>=right)continue;
   int dx=abs(x-o.w),sx=x<o.w?1:-1,dy=-abs(y-o.h),sy=y<o.h?1:-1,err=dx+dy;
   for(;;){
    if(x>=left&&x<right&&y>=0&&y<135)p[y*15+x-left]=o.c;
    if(x==o.w&&y==o.h)break;
    int e=err*2;if(e>=dy){err+=dy;x+=sx;}if(e<=dx){err+=dx;y+=sy;}
   }continue;
  }
  if(x>=right+2||x+o.w<left-2)continue;
  if((o.type==0||o.type==4||o.type==6||o.type==7||o.type==8)&&
     y>=hiddenStart&&y+o.h<=hiddenEnd)continue;
  if(o.type==24){

   for(int col=max(0,left-x);col<min(int(o.w),right-x);++col){
    const int trim=(col==0||col==18);
    const Color ink=col<o.rad?o.c:o.start;
    for(int row=max(y0,y+trim);row<min(y1,y+9-trim);++row)
     p[row*15+x+col-left]=ink;
   }
   continue;
  }
  if(o.type==23){

   const uint32_t id=(uint32_t(o.c)<<16)|o.start;
   uint8_t pixels[pmusic::ArtSide];
   for(int x=max(0,left-o.x);x<min(pmusic::ArtSide,left+15-o.x);++x){
    if(!pmusic::lib::column(id,x,pixels,pmusic::ArtSide))break;
    int edge=min(x,pmusic::ArtSide-1-x);
    int inset=edge==0?4:edge==1?2:edge<4?1:0;
    for(int y=max(inset,y0-o.y);y<min(pmusic::ArtSide-inset,y1-o.y);++y){
     unsigned v=pixels[y];
     p[(y+o.y)*15+x+o.x-left]=Color(((v>>5)*31/7<<11)|(((v>>2)&7)*9<<5)|((v&3)*31/3));
    }
   }
   continue;
  }
  if(o.type==22){sigplot::tile(*this,o,left,p,y0,y1);continue;}
  if(o.type==21){lunar90::disk(o,left,p,y0,y1);continue;}
  if(o.type==20){lab90::waterfall(*this,o,left,p,y0,y1);continue;}
  if(o.type==19){calcPlot(*this,o,left,p,y0,y1);continue;}
  if(o.type>=16&&o.type<=18){marbleArt::tile(o,cells,left,p,y0,y1);continue;}
  if(o.type==15){nimTile(o,left,p);continue;}
  if(o.type==14){lastCharge(o,left,p,fg,muted,round);continue;}
  if(o.type==13){
   const int lo=max(x,left),hi=min(right,x+o.w),top=max(0,y),bottom=min(135,y+o.h);
   const auto bits=reinterpret_cast<const uint8_t*>(words+o.start);
   for(int j=top;j<bottom;++j){
    const int row=(j-y)/o.rad*o.ax;
    for(int i=lo;i<hi;++i){
     const int cell=row+(i-x)/o.rad;
     p[j*15+i-left]=(bits[cell>>3]>>(cell&7))&1?0:0xffff;
    }
   }
   continue;
  }
  if(o.type==12){
   int lo=max(x,left),hi=min(right,x+o.w),top=max(0,y),bottom=min(135,y+o.h);
   if(lo>=hi||top>=bottom)continue;
   const Sprite* im;
   memcpy(&im,reinterpret_cast<const unsigned char*>(&o)+offsetof(Op,ax),sizeof(im));
   if(o.rad&4){
    misoSky(*im,lo,hi,x,y,left,bottom,hiddenStart,hiddenEnd,p);
    continue;
   }
   const int w=im->w,h=im->h,stride=(w+1)>>1;
   int sy=(top-y)%h,first=(lo-x)%w;
   if(o.rad&1)first=w-1-first;
   const int dx=(o.rad&1)?-1:1;
   for(int j=top;j<bottom;j++){
    if(j<hiddenStart||j>=hiddenEnd){
     auto src=im->pixels+((o.rad&2)?h-1-sy:sy)*stride;
     auto dst=p+j*15+lo-left;
     int u=first;
     for(int i=lo;i<hi;i++,dst++){
      const unsigned ink=(src[u>>1]>>((1-(u&1))*4))&15;
      if(ink)*dst=im->palette[ink];
      u+=dx;
      if(unsigned(u)>=unsigned(w))u=dx>0?0:w-1;
     }
    }
    if(++sy==h)sy=0;
   }
   continue;
  }
  if(o.type==10){powerSymbol(o,left,p,bg);continue;}
  if(o.type==9){opening::fabric(o,left,p,bg,fg);continue;}
  if(o.type==8){

   const int lo=max(left,x),hi=min(right,x+markSide);
   for(int j=max(0,-y);j<min(markSide,135-y);++j){
    for(int i=lo;i<hi;++i){
     const int idx=markSide*j+i-x;
     const int a=(bootAlpha4[idx>>1]>>((idx&1)*4))&15;
     if(!a)continue;
     auto& dst=p[(y+j)*15+i-left];
     Color ink=bootRGB565[idx];
     if(o.ay>0 && j<sleeveRows){

      const int step=(o.ay-1)/15;
      const int stride=markSide*sleeveRows;
      const int offset=step*stride+idx;
      const Color prev=step?sleeveMotion[offset-stride]:ink;
      ink=mix(prev,sleeveMotion[offset],o.ay-15*step);
     }
     if(o.ax){
      int distance=abs(2*(i-x)+j-2*(int(o.ax)-12));
      if(distance<24)ink=mix(ink,rgb(0xf1fbff),(24-distance)*(24-distance)/64);
     }
     dst=mix(dst,ink,(a*o.start+7)/15);
    }
   }
   continue;
  }
  if(o.type==7){
   constexpr Color gems[]={rgb(0x192438),rgb(0x33e7e5),rgb(0xfe69b4),rgb(0x6485ff),
    rgb(0xffc24a),rgb(0x6cea96),rgb(0xff7763),rgb(0xc693ff),rgb(0xe2f4ff)};
   const int side=o.rad;
   const int first=max(0,(left-x)/side),last=min(int(o.ax),(right-x+side-1)/side);
   for(int col=first;col<last;++col){
    int xx=x+col*side;
    const int a=max(0,left-xx),b=min(side-1,right-xx);
    for(int row=0;row<o.ay;++row){
     int yy=y+row*side;
     const uint8_t cell=cells[o.start+row*o.ax+col];
     const int ink=cell&127;
     const bool ghost=cell&128;
     if(!ink||ink>8){
      if(xx>=left&&xx<right&&yy>=0&&yy<135)p[yy*15+xx-left]=gems[0];
      continue;
     }
     const Color gem=gems[ink],mid=ghost?mix(bg,gem,2):gem;
     const Color top=ghost?mix(bg,gem,10):mix(gem,0xffff,7);
     const Color edge=ghost?top:mix(gem,bg,5);

     if(o.bx){
      for(int j=max(0,-yy);j<side&&j+yy<135;j++){
       auto* dest=p+(yy+j)*15;
       for(int i=a;i<b;i++){
        Color& dst=dest[xx+i-left];
        auto sample=[&](int r)->Color{
         if(r<0||r>=side-1)return dst;
         if(r==side-2||(r==0&&(i==0||i==side-2)))return edge;
         return r==0||i==0?top:i==side-2?edge:mid;
        };
        dst=mix(sample(j),sample(j-1),o.bx);
       }
      }
      continue;
     }
     for(int j=max(0,-yy);j<side-1&&j+yy<135;j++){
      auto* dest=p+(yy+j)*15;
      for(int i=a;i<b;i++){
       bool outer=i==0||i==side-2||j==0||j==side-2;
       Color v=outer?((j==0||i==0)?top:edge):mid;
       if((i==0||i==side-2)&&(j==0||j==side-2))v=edge;
       dest[xx+i-left]=v;
      }
     }
    }
   }
   continue;
  }
  if(o.type==6||o.type==11){
   const int lo=max(x,left),hi=min(x+o.w,right);
   if(lo>=hi)continue;
   const int r=o.rad;Color rim=uint16_t(o.ax);

   Color shades[17];
   const int loY=max(y0-y,0),hiY=min<int>(o.h,y1-y);
   const int hidden=max(0,min(hiY,hiddenEnd-y)-max(loY,hiddenStart-y));
   const bool ramp=hiY-loY-hidden>=16;
   if(ramp){
    shades[0]=o.c;shades[16]=shades[15]=o.start;
    for(int t=1;t<15;++t)shades[t]=mix(o.c,o.start,t);
   }
   for(int j=loY;j<hiY;++j){
    if(y+j>=hiddenStart&&y+j<hiddenEnd)continue;
    int edge=min(j,int(o.h)-1-j);
    int alpha=240*j/(o.h-1);
    const Color a=ramp?shades[alpha>>4]:mix(o.c,o.start,alpha>>4);
    const Color b=ramp?shades[(alpha>>4)+1]:mix(o.c,o.start,(alpha>>4)+1);
    auto colorAt=[&](int i){return threshold[4*(j&3)+((i-x)&3)]<(alpha&15)?b:a;};
    uint16_t* row=p+(j+y)*15;
    int dy=max(0,2*(r-edge)-1);
    if(!dy||(lo>=x+r&&hi<=x+o.w-r)){
     if(!edge||a==b)fill_n(row+lo-left,hi-lo,edge?a:rim);
     else for(int i=lo;i<hi;i++)row[i-left]=colorAt(i);
     if(lo==x)row[lo-left]=rim;
     if(hi==x+o.w)row[hi-left-1]=rim;
    }else for(int i=lo;i<hi;i++){
     int dx=max(0,2*(r-min(i-x,x+o.w-1-i))-1);
     auto &dest=row[i-left];
     const Color fill=colorAt(i);
     if(!dx){dest=edge?fill:rim;continue;}
     int sd=4*r*r-dx*dx-dy*dy;
     if(sd<=-4*r)continue;
     if(sd>=12*r){dest=fill;continue;}
     int t=(sd+4*r)*15/(8*r);
     dest=t<15?mix(dest,rim,t):mix(rim,fill,t-15);
    }
   }
   if(o.type==11)powerLabel(o,left,p,fg,alertInk(bg));
   continue;
  }
  if(o.type==5){

   uint16_t shades[64];
   for(int j=0;j<64;j++){
    auto tint=[&](int shift,int mask){
     int v=(bg>>shift)&mask;
     return (v+((((o.c>>shift)&mask)-v)*j+96)/192)<<shift;
    };
    shades[j]=tint(11,31)|tint(5,63)|tint(0,31);
   }
   for(int j=max(0,-y);j<72&&j+y<135;j++){
    const int dy=j-36,row=64*64-3*dy*dy;
    for(int i=max(x,left);i<min(x+116,right);i++){
     int dx=i-x-58, v=row-dx*dx;
     if(v>0){
      const int level=(v*v)>>18;
      int dither=(int(threshold[((j&3)<<2)+(i&3)])-7)*min(4,level)/8;
      p[(y+j)*15+i-left]=shades[clamp(level+dither,0,63)];
     }
    }
   }
   continue;
  }
  if(o.type==4){

   int side=o.w,src=side==18?18:side<=32?32:side<=38?38:56;
   const bool badge=o.rad>=16&&o.rad<27;
   int ix=o.rad>=38?18+o.rad-38:o.rad>=27?o.rad-11:o.rad;
   if(o.rad>=42){src=side<=38?38:56;ix=0;}else if(o.rad>=29&&o.rad<38){src=side<=38?38:56;ix=(o.rad-29)%2;}
   else if(!badge){
    int id=(src==18?map18:src==32?map32:src==56?map56:map38)[ix];
    if(id<0)src=38;else ix=id;
   }
   const IconImage* bank=src==18?icons18:src==32?icons32:src==38?icons38:icons56;
   if(o.rad>=48){bank=src==38?tools38:tools56;ix=o.rad-48;}
   else if(o.rad==47)bank=src==38?calc38:calc56;else if(o.rad>=44&&o.rad<=46){bank=src==38?music38:music56;ix=o.rad-44;}
   else if(o.rad==43)bank=src==38?&marbleArt::smallIcon:&marbleArt::largeIcon;
   else if(o.rad==42)bank=src==38?nimFace38:nimFace56;
   else if(o.rad>=33&&o.rad<38){bank=src==38?organizer38:organizer56;ix=o.rad-33;}
   else if(o.rad==31||o.rad==32){
    bank=src==38?folders38:folders56;
    ix=o.rad-31+(o.ax?2:0);
   }else if(o.rad==29||o.rad==30)bank=src==38?arcade38:arcade56;
   const auto& image=badge?badges[o.rad-16]:bank[ix];
   const int lo=max(left,x),hi=min(right,x+side);
   if(lo>=hi)continue;
   const int step=(src<<12)/side,count=hi-lo,start=(lo-x)*step+step/2;
   const unsigned margin=min(start>>12,src-1-((start+(count-1)*step)>>12));
   const unsigned strength=o.start;
   constexpr uint16_t literal=0xffff,nibble=0x8000;
   for(int j=max(0,y0-y);j<side&&j+y<y1;j++){
    if(y+j>=hiddenStart&&y+j<hiddenEnd)continue;
    const int row=(j*step+step/2)>>12;
    const auto r=image.rows[row];
    auto* dst=p+((y+j)*15+(lo-left));
    const unsigned meta=image.corners[row],inset=meta&255;

    if(inset>margin){
     const auto* edge=image.edge+(meta>>8);
     for(int i=0,u=start;i<count;i++,u+=step){
      const int px=u>>12;
      const unsigned d=min(px,src-1-px);
      const unsigned alpha=d<inset?(edge[d]*strength+7)/15:strength;
      if(!alpha)continue;
      unsigned k;
      if(r.palette==literal)k=r.offset+px;
      else if(r.palette&nibble)k=(r.palette&0x7fff)+
           ((image.indices[r.offset+(px>>1)]>>(4*(px&1)))&15);
      else k=r.palette+image.indices[r.offset+px];
      const Color color=image.colors[k];
      dst[i]=alpha==15?color:blendText(dst[i],lanes(color),alpha);
     }
     continue;
    }
    auto blit=[&](auto pixel) __attribute__((always_inline)){
     if(strength==15){
      for(int i=0,u=start;i<count;i++,u+=step)dst[i]=pixel(u>>12);
     }else{
      for(int i=0,u=start;i<count;i++,u+=step)
       dst[i]=blendText(dst[i],lanes(pixel(u>>12)),strength);
     }
    };
    if(r.palette==literal){
     const auto* raw=image.colors+r.offset;
     if(side==src&&strength==15)memcpy(dst,raw+(lo-x),count*sizeof(Color));
     else blit([&](int px){return raw[px];});
    }else{
     const auto* colors=image.colors+(r.palette&0x7fff);
     const auto* index=image.indices+r.offset;
     if(r.palette&nibble)blit([&](int px){return colors[(index[px>>1]>>(4*(px&1)))&15];});
     else blit([&](int px){return colors[index[px]];});
    }
   }
   continue;
  }
  if(o.type==0){
   int r=o.rad;
   for(int j=max(y0,y);j<min(y1,y+o.h);++j){
    int d=r-min(j-y,y+o.h-1-j),pad=0;
    if(d>0)while(pad<r&&(2*r-2*pad-1)*(2*r-2*pad-1)+(2*d-1)*(2*d-1)>4*r*r)pad++;
    int lo=max(left,x+pad),hi=min(right,x+o.w-pad);
    if(hi>lo)fill_n(p+j*15+lo-left,hi-lo,o.c);
   }continue;
  }
  if(o.ax)letters<true>(left,p,x,y,Mini,o.c,words+o.start,&o);
  else letters(left,p,x,y,Face(o.rad),o.c,words+o.start);
 }

 if(luminance!=255){
  uint16_t ramp[64];
  for(int i=0;i<64;++i)ramp[i]=uint16_t((i*int(luminance)*16+127)/255);
  for(int j=y0;j<y1;++j)for(int i=0;i<15;++i){
   auto& v=p[15*j+i];int d=threshold[(j&3)*4+((i+left)&3)];
   v=uint16_t((((ramp[v>>11]+d)>>4)<<11)|(((ramp[(v>>5)&63]+d)>>4)<<5)|((ramp[v&31]+d)>>4));
  }
 }
}
}
