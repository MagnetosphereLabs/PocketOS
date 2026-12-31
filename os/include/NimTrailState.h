#pragma once
#include <cstdint>

namespace nimori {

struct TrailState {
  uint32_t age;
  uint16_t flips,move,beat,flash;
  uint8_t screen,stage,key,pipe[15],rhythm;
  bool solved,help,hit;
  uint8_t hp,foe,turn,step,choice,deal,take,heal;
  bool second,charged,bonus,stun,won,lost,record;
};
static_assert(sizeof(TrailState)<=64,"keep the trail below one cache line pair");
}
