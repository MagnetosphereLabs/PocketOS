#pragma once
#include <atomic>
#include <cstddef>
#include <cstdint>

namespace PocketAudio {
struct Monitor {

 std::atomic<uint32_t> until{0},urgent{0},voice{0};
 static constexpr auto relaxed=std::memory_order_relaxed;
 static constexpr uint32_t stamp(uint32_t t){return t?t:1u;}
 void lease(bool speech){
  until.store(0,relaxed);
  urgent.store(0,relaxed);
  voice.store(speech,relaxed);
 }

 void accepted(uint32_t us,size_t bytes){
  if(!bytes)return;
  const bool speech=voice.load(relaxed);
  const uint32_t cap=speech?10000u:28000u;
  const uint32_t end=until.load(relaxed);
  const int32_t left=int32_t(end-us);
  const uint32_t lead=end&&left>0&&left<=int32_t(cap)?uint32_t(left):0;
  uint32_t n=bytes>4096?4096u:uint32_t(bytes);
  const uint32_t span=speech?(n*125u)/16u:(n*125u)/12u;
  const uint32_t next=lead+span;
  until.store(stamp(us+(next<cap?next:cap)),relaxed);
 }

 void low(uint32_t us){urgent.store(stamp(us+32000),relaxed);}
 static bool mediaLow(bool capture,unsigned queued,bool eof){
  return capture?queued>=8:(!eof&&queued<=1);
 }
 static bool linkLow(bool seen,unsigned rx,unsigned tx){
  return (seen&&!rx)||tx>=2;
 }
 unsigned risk(uint32_t us){
  auto hold=urgent.load(relaxed);
  if(hold){
   int32_t left=int32_t(hold-us);
   if(left>0&&left<=32000)return 2;
   if(left<=0)urgent.compare_exchange_strong(hold,0,relaxed);
  }
  auto end=until.load(relaxed);
  if(!end)return 0;
  const int32_t left=int32_t(end-us);

  if(left<=-8000){
   until.compare_exchange_strong(end,0,relaxed);return 0;
  }
  if(left>28000)return 0;
  return left<=(voice.load(relaxed)?2500:8000)?2:1;
 }
};
inline Monitor monitor;
inline unsigned risk(uint32_t us){return monitor.risk(us);}
}
