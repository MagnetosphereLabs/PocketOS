#pragma once
#include <algorithm>
#include <atomic>
#include <stdint.h>

namespace PocketScheduler {
struct Load {
 static constexpr uint32_t watch=4,assist=8,media=16,raised=32;
 std::atomic<uint32_t> hints{0},ticks[2]{{0},{0}};
 static constexpr auto relaxed=std::memory_order_relaxed;
 unsigned read()const{return hints.load(relaxed);}
 void publish(unsigned v){if(v!=read())hints.store(v,relaxed);}

 static constexpr uint32_t advance(uint32_t v,bool busy){
  return ((v+1u)&65535u)|((v+(unsigned(busy)<<16))&0xffff0000u);
 }
};
inline Load load;

struct IdleProgress {
 std::atomic<uint32_t> epoch{0},offered{0};
 uint32_t read()const{return epoch.load(Load::relaxed);}
 void offer(uint32_t observed){offered.store(observed,Load::relaxed);}

 unsigned linkTicks()const{
  const auto token=offered.load(Load::relaxed);
  return token&&token==read()?2u:1u;
 }
};
inline IdleProgress idleProgress;
constexpr unsigned taskWatchdogSeconds=10;
struct CoreWindow {
 uint32_t last[2]{},sampled=0;
 uint8_t busy[2]{},windows=0;
 bool enabled=false;

 void update(uint32_t now,Load& bus,bool active){
  if(!active){enabled=false;windows=0;busy[0]=busy[1]=0;return;}
  const auto gap=now-sampled;
  if(enabled&&gap<32)return;
  bool valid=enabled&&gap<180;
  sampled=now;enabled=true;
  unsigned current[2];
  for(unsigned i=0;i<2;i++){
   auto v=bus.ticks[i].load(Load::relaxed);
   unsigned n=uint16_t(v-last[i]),used=uint16_t((v>>16)-(last[i]>>16));
   last[i]=v;
   if(n<12||used>n)valid=false;
   current[i]=n?used*100u/n:0;
  }
  if(!valid){windows=0;busy[0]=busy[1]=0;return;}
  for(unsigned i=0;i<2;i++){
   unsigned a=busy[i],b=current[i];
   busy[i]=!windows?b:b>a?(a+b+1)/2:(3*a+b)/4;
  }
  if(windows<3)++windows;
 }
};
void startSampling();
void foregroundPriority(bool high);
}
