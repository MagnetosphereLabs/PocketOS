#pragma once
#include "Paint.h"
#include "Dirty.h"

namespace screen {
struct Transition {
 ui::Scene source{};
 alignas(4) ui::Color scratch[15*135];
 uint8_t sx[240], sy[135], cut[135];
 int cached=-1, left=0, right=0, top=0, bottom=0, alpha=0, edge=0, cover=0, dim=0;
 bool showing=false,header=false;
 static constexpr int bar=23;

 static inline ui::Color blend(ui::Color a,ui::Color b,int t){
  const uint32_t mask=0x07e0f81fu;
  const uint32_t x=(uint32_t(a)*65537u)&mask, y=(uint32_t(b)*65537u)&mask;
  const uint32_t z=((x*(32-t)+y*t)>>5)&mask;
  return ui::Color(z|(z>>16));
 }
 struct Bounds{int l,t,r,b;};
 static Bounds bounds(const ui::TransitionSpec& t){

  const int q=255-t.progress;
  const int halfW=t.app?28:t.icon?9:90,halfH=t.app?28:t.icon?9:50;
  const int x=std::clamp<int>(t.x,halfW,240-halfW);
  const int y=std::clamp<int>(t.y,halfH,135-halfH);
  auto scale=[q](int d){return (q*d+127)/255;};
  return {scale(x-halfW),scale(y-halfH),240-scale(240-x-halfW),135-scale(135-y-halfH)};
 }
 static int tint(int p){return std::min(18,(p+3)/5);}
 void prepare(const ui::TransitionSpec& t){
  const auto area=bounds(t);
  left=area.l;right=area.r;top=area.t;bottom=area.b;
  if(header){
   top=bar+(top*(135-bar)+67)/135;
   bottom=bar+(bottom*(135-bar)+67)/135;
  }
  int p=t.progress,q=255-p,w=right-left,h=bottom-top;
  int r=std::min({14,(q+4)/9,w/2,h/2});
  for(int x=0;x<w;++x)sx[x]=(2*x+1)*120/w;
  for(int y=0;y<h;++y){
   sy[y]=header?bar+(2*y+1)*(135-bar)/(2*h):(2*y+1)*135/(2*h);
   const int dy=std::max(0,2*(r-std::min(y,h-1-y))-1);
   int pad=0;
   while(pad<r&&dy*dy+(2*r-2*pad-1)*(2*r-2*pad-1)>4*r*r)++pad;
   cut[y]=pad;
  }

  if(t.app||t.icon){
   cover=std::min(32,(32*p+52)/104);
   alpha=std::clamp((p-12)/3,0,32);
  }else{
   cover=std::min(32,p);
   alpha=std::clamp((p-26)/3,0,32);
  }
  dim=tint(p);
  edge=std::min({12,p/5,q/4});
  cached=-1;
 }
 uint16_t stage(ui::Scene& drawing,const ui::Scene& next,bool fresh,dirty::Rows* rows=nullptr){
  const bool was=showing;
  const auto& t=next.transition;
  if(t.direction&&(!was||drawing.transition.serial!=t.serial)){

   showing=!fresh&&!drawing.privateFrame&&drawing.transition.page==t.previous;
   if(showing)source=drawing;
  }else if(!t.direction)showing=false;
  if(was&&!showing)std::memset(source.words,0,sizeof source.words);
  header=showing&&next.fixedHeader&&source.hasStatus&&next.hasStatus;

  if(rows&&(fresh||was||showing||t.direction)){*rows={};rows=nullptr;}
  uint16_t mask=(fresh||was||showing)?dirty::all:dirty::columns(drawing,next,rows);
  if(showing&&!was&&((t.direction>0&&t.progress==0)||(t.direction<0&&t.progress==255))){

   mask=0;
  }else if(showing&&was&&!fresh&&!header&&drawing.transition.serial==t.serial&&
           tint(drawing.transition.progress)==tint(t.progress)){

   const auto before=bounds(drawing.transition),after=bounds(t);
   mask=dirty::span(std::min(before.l,after.l),std::max(before.r,after.r)-1);
   if(t.direction<0)mask|=dirty::columns(drawing,next);
  }
  drawing=next;
  return mask;
 }

 void tile(const ui::Scene& drawing,int x0,ui::Color* dst){
  if(!showing){drawing.tile(x0,dst);return;}
  const bool opening=drawing.transition.direction>0;
  const auto& base=opening?source:drawing;
  const auto& app=opening?drawing:source;
  if(!cover){base.tile(x0,dst);return;}
  if(top==(header?bar:0)&&bottom==135&&!left&&right==240){app.tile(x0,dst);return;}

  const int clip=(x0>=left+14&&x0+15<=right-14&&cover==32)?top:135;
  base.tile(x0,dst,clip,clip==135?135:bottom);

  const ui::Color shade=base.bg==ui::rgb(0xf5f8fa)?ui::rgb(0xa6b6c9):base.bg;
  auto shadeRows=[&](int a,int b){
   for(int i=a*15;i<b*15;++i)if(dst[i]!=shade)dst[i]=blend(dst[i],shade,dim);
  };
  if(header){

   int p=drawing.transition.progress;
   if(p>=128){
    app.tile(x0,scratch,bar,135);
    std::memcpy(dst,scratch,15*bar*sizeof(ui::Color));
    cached=-1;
   }
   if(x0<105 && p>63 && p<192){
    const int fade=std::abs(p-128)/2;
    for(int i=0;i<15*(bar-1);++i)dst[i]=blend(base.bg,dst[i],fade);
   }
  }
  shadeRows(header?bar:0,clip);
  if(clip<135)shadeRows(bottom,135);
  if(x0>=right||x0+15<=left)return;
  const auto rim=blend(app.bg,app.accent,edge);
  const int last=std::min(x0+15,right);
  for(int x=std::max(left,x0);x<last;++x){
   int u=sx[x-left],col=u/15;
   if(alpha&&col!=cached){app.tile(15*col,scratch);cached=col;}
   const int dx=std::min(x-left,right-x-1);
   ui::Color *p=dst+top*15+(x-x0);
   const auto* from=scratch+(u%15);

   if(dx>=14&&alpha==32){
    const int h=bottom-top;
    for(int j=0;j<h;++j)p[j*15]=from[15*sy[j]];
    if(edge)p[0]=p[(h-1)*15]=rim;
    continue;
   }
   for(int j=0;j<bottom-top;++j){
    if(dx<cut[j])continue;
    auto& v=p[j*15];
    ui::Color val=alpha?from[15*sy[j]]:app.bg;
    if(alpha<32&&val!=app.bg)val=blend(app.bg,val,alpha);
    if(edge&&(dx==cut[j]||j==0||j==bottom-top-1))val=rim;
    v=cover==32?val:blend(v,val,cover);
   }
  }
 }
};
}
