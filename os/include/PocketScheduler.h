#pragma once
#include <algorithm>
#include <cstdlib>
#include <atomic>
#include <stdint.h>
#include "SharedJobs.h"
#include "PocketLoad.h"
#include "PocketAudio.h"
#include "PocketLinkBudget.h"

namespace PocketScheduler {
constexpr uint32_t frameUs=16667;
struct Cost {
 uint16_t typical=0, deviation=0;
 void observe(uint32_t elapsed){

  int x=int(std::min(elapsed,60000u));
  if(!typical){typical=uint16_t(std::max(1,x));return;}
  int delta=x-typical;
  typical+=delta/(delta>0?4:8);
  deviation+=(std::abs(delta)-deviation)/8;
 }
 uint32_t estimate(uint32_t initial)const{
  return typical?uint32_t(typical)+deviation:initial;
 }
};
struct Signals {
 std::atomic<uint32_t> panelUs{0},drawAt{0},soundEnd{0},writing{0};
 void panel(uint32_t elapsed){panelUs.store(std::min(elapsed,60000u),std::memory_order_relaxed);}

 void frame(uint32_t target,bool active){drawAt.store(active?target:0);}
 int32_t slack(uint32_t at)const{
  auto t=drawAt.load();
  int32_t left=int32_t(t-at);
  return t&&left>=-6000&&left<=int32_t(frameUs)?std::max(0,left):int32_t(frameUs*2);
 }
 void guard(uint32_t now,uint32_t duration){
  const auto prior=soundEnd.load();
  auto remaining=int32_t(prior-now);
  if(!prior||remaining>1500||remaining<int32_t(duration)){
   auto end=now+duration;soundEnd.store(end?end:1u);
  }
 }
 bool audio(uint32_t now){
  auto end=soundEnd.load();
  if(!end)return false;
  const auto left=int32_t(end-now);
  if(left>0&&left<=1500)return true;
  soundEnd.compare_exchange_strong(end,0);
  return false;
 }
};
inline Signals signals;
struct Foreground {
 Cost ui,panel,prepare;
 CoreWindow cores;
 uint32_t lastFrame=0,lastInput=0;
 uint16_t miss=0;
 uint8_t cadence=0;
 bool previous=false;

 void submitted(uint32_t at,uint32_t spent){
  const auto gap=at-lastFrame;
  if(!previous||gap>50000u){
   cadence=0;miss=0;prepare={};panel={};
  }else{

   const bool heavy=spent>=3700||panel.estimate(0)>=14600||ui.estimate(0)>=3900||
                     (cores.windows&&std::max(cores.busy[0],cores.busy[1])>=82);
   cadence=(gap<=23500||(gap<=36000&&heavy))?
     uint8_t(std::min(6,int(cadence)+2)):uint8_t(cadence/2);
   const unsigned late=gap>frameUs+800?std::min(gap-frameUs-800,6000u):0;
   miss=uint16_t(std::max(late,unsigned(miss)*3/4));
  }
  previous=true;lastFrame=at;prepare.observe(spent);
 }
 bool continuous(uint32_t us)const{return previous&&cadence>=2&&us-lastFrame<36000u;}

 unsigned decide(Load& state,uint32_t ms,uint32_t us,bool visible,bool input,
                 unsigned audio,unsigned remote,bool cue){
  const bool flowing=visible&&continuous(us);
  const bool watching=flowing||input||audio||remote>=2||cue||waiting;
  cores.update(ms,state,watching);
  const bool measured=cores.windows>=2;
  const unsigned left=cores.busy[0],right=cores.busy[1];
  const bool congested=flowing&&(overloaded||miss>=1300||prepare.estimate(0)>3900);
  const bool busy=congested||(measured&&(left>=86||right>=82))||
                  (watching&&ui.estimate(0)>4500);
  unsigned pressure=audio>=2||cue?3:busy?2:(input||flowing||audio)?1:0;
  unsigned flags=pressure|(watching?Load::watch:0u);

  if(flowing&&measured&&!audio&&!cue&&remote<3&&right<=55&&ui.estimate(0)<3100&&
     left>=right+20&&panel.estimate(0)>=7800&&prepare.estimate(0)<3500)
    flags|=Load::assist;

  if(measured&&right>=70&&left<=35&&remote<2&&!cue&&audio<2)
    flags|=Load::media;
  if(flowing&&(right>=72||congested)&&remote<3&&audio<2)flags|=Load::raised;
  state.publish(flags);
  return flags;
 }
 uint32_t burst=0,alert=0;
 bool warmed=false,waiting=false,overloaded=false;
 void sample(uint32_t spent,Signals& bus){
  ui.observe(spent);
  auto time=bus.panelUs.exchange(0,std::memory_order_relaxed);
  if(time)panel.observe(time);

  const auto cost=std::max(ui.estimate(0)*3u,panel.estimate(0));
  overloaded=cost>(overloaded?11900u:14800u);
 }
 void touch(uint32_t now){burst=now;warmed=true;}
 bool warm(uint32_t now){
  if(warmed&&now-burst>=480)warmed=false;
  return warmed;
 }
 void arrived(uint32_t now){
  if(!waiting)alert=now;
  waiting=true;touch(now);
 }

 uint32_t reserve()const{

  unsigned reserve=overloaded?700u+ui.deviation+panel.deviation/2u:0u;
  if(cadence>=2){
   const auto projected=prepare.estimate(0);
   reserve+=miss/2+std::min(1500u,projected/3);
   if(cores.busy[1]>75)reserve+=450;
  }
  return std::min(3800u,reserve);
 }

 bool nearDraw(uint32_t us,const Signals& bus)const{
  if(!waiting||!continuous(us))return false;
  const auto needed=std::min(4100u,950u+prepare.estimate(0)/2u+miss/4u);
  return bus.slack(us)<int32_t(needed);
 }
 bool holdBanner(uint32_t now,bool moving)const{
  return waiting&&now-alert<(moving?270u:overloaded?65u:0u);
 }
 bool holdSound(uint32_t now,bool moving,bool sliding,bool writing)const{
  if(!waiting||now-alert>=480)return false;
  return moving||sliding||writing||(overloaded&&now-alert<160);
 }
};
inline Foreground focus;

struct Work {
 using Kind=storage04::Kind;
 static constexpr unsigned arcade=storage04::Count, count=arcade+1;
 static constexpr uint32_t slotMask(unsigned i){return 1u<<i;}
 static constexpr uint16_t targetMs[count]={42,5,200,230,50,35,65};
 static constexpr uint16_t initialUs[count]={4600,380,1750,2200,4800,4200,6200};
 static constexpr bool scan(unsigned k){return k==storage04::FlashUsage||k==storage04::SDUsage;}
 Cost cost[count];
 uint32_t since[count]{};
 uint32_t delayed[count]{};
 unsigned held=0,pending=0;
 uint32_t debt=0;
 void observe(unsigned mask,uint32_t now){
  for(unsigned i=0;i<count;++i)if((mask&slotMask(i))&&!(pending&slotMask(i)))since[i]=now;
  held&=mask;pending=mask;
 }

 uint32_t budget(int32_t slack){
  const uint32_t limit=slack>int32_t(frameUs)?8500u:
                       uint32_t(std::clamp(slack-1400,0,6800));
  const uint32_t paid=std::min(debt,limit);
  debt-=paid;
  return limit-paid;
 }
 void settle(unsigned kind,uint32_t elapsed,uint32_t remaining){
  held&=~slotMask(kind);pending&=~slotMask(kind);
  cost[kind].observe(elapsed);
  if(elapsed>remaining)debt=std::min(8500u,debt+std::min(8500u,elapsed-remaining));
 }
 unsigned choose(uint32_t now,uint32_t remaining,bool mixing,bool first,bool drain,unsigned remote=0){
  int best=INT32_MIN;unsigned chosen=count;
  for(unsigned k=0;k<count;++k){
   if(!(pending&slotMask(k)))continue;
   if(drain)return k;
   const uint32_t age=std::min(now-since[k],60000u);
   const auto estimate=cost[k].estimate(initialUs[k]);

   const bool key=k==storage04::Shell;
   const bool guarded=mixing&&(!key||estimate>1200u);

   const uint32_t goal=(k==storage04::Comms&&remote>=2)?14u:targetMs[k];
   const uint32_t bound=guarded?(key?22u:scan(k)?620u:410u):goal;
   const bool overdue=age>=bound;
   if(overdue?!first:guarded||estimate>remaining)continue;

   if(overdue&&!key&&!guarded&&estimate>remaining&&estimate<=6800u){
    if(!(held&slotMask(k))){held|=slotMask(k);delayed[k]=now;}
    if(now-delayed[k]<16)continue;
   }

   const int score=overdue?1000000+int(age-bound):
                    (int(age)-int(bound))*1000+int(std::min(estimate,10000u));
   if(score>best){chosen=k;best=score;}
  }
  return chosen;
 }

 template<class T,class Run> unsigned dispatch(Signals& bus,unsigned mask,uint32_t now,
     uint32_t start,bool drain,T time,Run run){
  observe(mask,now);
  if(!mask)return 0;
  const unsigned pressure=load.read()&3u;
  const auto remote=linkBudget.remote();
  const auto normal=budget(bus.slack(start));
  const unsigned allowance=pressure==3?std::min(normal,1250u):normal;
  unsigned steps=0;
  while(pending){
   const uint32_t begin=time(),spent=begin-start;
   auto left=spent<allowance?allowance-spent:0;
   if(!drain&&(!left||steps>=(pressure>=2?1u:3u))&&steps)break;
   const uint32_t at=now+spent/1000;
   const bool protect=bus.audio(at)||PocketAudio::risk(begin)>=2;
   const auto k=choose(at,left,protect,steps==0,drain,remote);
   if(k==count)break;
   bus.writing.store(1);

   if(!drain&&!protect&&(bus.audio(at)||PocketAudio::risk(time())>=2)&&
      (k!=storage04::Shell||cost[k].estimate(initialUs[k])>1200u)){
    bus.writing.store(0);break;
   }
   run(k);
   bus.writing.store(0);
   settle(k,time()-begin,left);++steps;
  }
  return steps;
 }
};
}
