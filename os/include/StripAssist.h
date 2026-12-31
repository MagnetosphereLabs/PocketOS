#pragma once
#include <atomic>
#include <stdint.h>

namespace screen {
struct StripAssist {
 static constexpr uint32_t Writing=1,Reading=2;
 std::atomic<uint32_t> slot{0};
 uint32_t serial=0;
 uint8_t misses=0,cooldown=0;
 uint32_t reserve(uint16_t mask){

  if(__builtin_popcount(unsigned(mask))<6)return 0;
  if(cooldown){--cooldown;return 0;}
  auto before=slot.load(std::memory_order_acquire);

  if(before>=16){
   if(++misses>=2){misses=0;cooldown=8;return 0;}
  }else misses=0;
  if(before==Reading||before==Writing||
     !slot.compare_exchange_strong(before,Writing,std::memory_order_acq_rel))return 0;
  serial=(serial+16u)&~15u;if(!serial)serial=16;
  return serial|uint32_t(31-__builtin_clz(unsigned(mask)));
 }
 void complete(uint32_t ticket){slot.store(ticket,std::memory_order_release);}
 bool take(uint32_t ticket,unsigned col){
  return ticket>=16&&(ticket&15u)==col&&
    slot.compare_exchange_strong(ticket,Reading,std::memory_order_acq_rel);
 }
 void finish(){slot.store(0,std::memory_order_release);}
};
}
