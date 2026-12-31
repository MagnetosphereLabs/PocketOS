#pragma once
#include <cstdint>
#include <cstring>
#include <algorithm>

namespace ui {
using Color=uint16_t;
constexpr int redBatteryPercent=20;
constexpr Color rgb(uint32_t t){return ((t>>8)&0xf800)|((t>>5)&0x7e0)|((t>>3)&31);}
Color mix(Color a,Color b,int t);
enum Face:uint8_t {Nav,Body,Bold,Mini,Hero,Word,Mono,Round,RoundBold};
int width(const char* text,Face face);

struct TextTail {const char* first;int pixels;};
TextTail fitSuffix(const char* text,int caret,Face face,int room);
int fitPrefix(const char* text,Face face,int room,int reserve=0);

const char* ellipsize(char* out,int capacity,const char* text,Face face,int room);
template<size_t N> inline const char* ellipsize(char (&out)[N],const char* text,Face face,int room){
 static_assert(N>=4,"Ellipsis needs three dots and a terminator");
 return ellipsize(out,N,text,face,room);
}

struct Sprite{uint16_t w,h; const uint8_t* pixels; const Color* palette;};
struct Op{
 int16_t x,y,w,h;
 Color c;
 uint16_t start;
 uint8_t type,rad;
 int16_t ax,ay,bx,by;
};

void textBounds(const Op& op,int& first,int& stop);
struct TransitionSpec {
 uint32_t serial=0;
 int8_t direction=0;
 uint8_t progress=0,previous=0,page=0,x=120,y=65;
 bool app=false,icon=false;
};
struct Scene {
 TransitionSpec transition{};

 Op ops[101];char words[990];
 uint8_t cells[240]; int filled; uint8_t luminance=255;
 int n,used;
 Color bg,fg,muted,plate,accent,focus;
 bool round,hasStatus,scrolling=false,fixedHeader=false,privateFrame=false;

 void forgetPrivate(){
  if(!privateFrame)return;
  std::memset(words,0,sizeof words);std::memset(ops,0,sizeof ops);
  n=used=0;privateFrame=false;
 }
 void begin(int theme,int tint,bool alt);
 void sprite(int x,int y,const Sprite& image,bool flipX=false,int nx=1,int ny=1,bool flipY=false);
 void qr(int x,int y,const uint8_t* bits,int side,int scale);
 void grid(int x,int y,const uint8_t* data,int cols,int rows,int cellSize);
 void box(int x,int y,int w,int h,Color c,int r=0);
 void line(int x,int y,int x2,int y2,Color c);
 void arc(int cx,int cy,int radius,int thickness,int startDegrees,int sweepDegrees,Color color);
 void icon(int x,int y,int id,int size=32,int opacity=15);
 void folderShell(int x,int y,bool games,int opacity);
 void surface(int x,int y,int w,int h,int radius,Color top,Color bottom,Color rim);
 void glow(int x,int y,Color color);
 void dot(int x,int y,int radius,Color c){box(x-radius,y-radius,2*radius+1,2*radius+1,c,radius);}
 void text(int x,int middle,const char* t,Face face,Color c,int room=240,int align=0);
 void status(const char* title,const char* clock,int battery,int wifi,int bt,bool hot,uint8_t supply=0);
 void lowBattery(int percent,uint32_t ageMs,bool animate);
 void menu(int idx,float highlight,const char* title,const char* value,int x=0);

 void keys(int x,int middle,const char* label,Color key,Color action,int room=229,int align=1);
 void hint(const char* label);
 void brand(int x,int y,int opacity=15);
 static constexpr unsigned introMs=4500;
 void intro(const char* name,unsigned elapsed);
 void boot(const char* name,float t);

 void tile(int x,uint16_t* pixels,int hiddenStart=135,int hiddenEnd=135,
           int y0=0,int y1=135)const;
};
}
