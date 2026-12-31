#pragma once
#include <stdint.h>

namespace presence67 {
struct Typing {
 uint32_t mine=0,other=0,sentAt=0,editedAt=0,seenAt=0,frame=0;

 uint32_t bubble=0;
 static constexpr int span=160;
 uint8_t rise=0;
 bool showing=false;
 void dismiss(){bubble=0;rise=0;showing=false;}
 int reveal()const{

  constexpr int cube=span*span*span;
  return (rise*rise*(3*span-2*rise)*255+cube/2)/cube;
 }
 template<class Send> void stop(Send send){
  if(mine)send(mine,false);
  mine=0;
 }
 template<class Send> void edit(uint32_t peer,uint32_t now,bool nonempty,Send send){
  if(!nonempty||peer!=mine)stop(send);
  if(peer&&nonempty){
   editedAt=now;
   if((!mine||now-sentAt>=1800)&&send(peer,true)){sentAt=now;mine=peer;}
  }
 }
 template<class Send> bool tick(uint32_t visible,uint32_t now,bool motion,Send send,bool latest=true){
  if(mine&&(visible!=mine||now-editedAt>=2400))stop(send);
  if(other&&(visible!=other||now-seenAt>=4200))other=0;
  const bool clear=bubble&&bubble!=visible;
  if(clear)dismiss();
  const bool want=other&&latest;
  if(!motion){
   if(!want){bool changed=bubble||clear;dismiss();return changed;}
   bool changed=bubble!=other||rise!=span;
   showing=true;bubble=other;rise=span;frame=now;return changed;
  }
  if(showing!=want){
   if(want)bubble=other;
   showing=want;frame=now;
   if(!want&&!rise)dismiss();
   return true;
  }
  if(!bubble)return clear;
  const uint32_t dt=now-frame;
  if(dt<(want&&rise==span?40u:16u))return false;
  frame=now;
  if(want)rise=dt>=uint32_t(span-rise)?span:rise+dt;
  else if(dt>=rise)dismiss();
  else rise-=dt;
  return true;
 }
};
struct Nudge {
 bool waiting=false,visible=false;
 uint32_t since=0;
 static constexpr uint32_t duration=7000,ramp=210;
 void arm(uint32_t now){waiting=true;visible=false;since=now;}
 void clear(){visible=waiting=false;}
 bool update(uint32_t now,bool eligible,bool unread,bool loaded){
  if(visible&&(!eligible||!unread||now-since>=duration)){clear();return true;}
  if(!waiting)return false;
  if(now-since>=30000){clear();return false;}
  if(!eligible||!loaded)return false;
  waiting=false;
  if(!unread)return false;
  visible=true;since=now;return true;
 }
 bool motion(uint32_t now)const{return visible&&(now-since<ramp||now-since>=duration-ramp);}
};
}
