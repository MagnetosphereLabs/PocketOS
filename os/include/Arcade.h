#pragma once
#include <cstdint>
namespace arcade {

namespace trail {
 constexpr unsigned Released=42, Capacity=128;
 constexpr unsigned Open=0, Bell=1, Score=Bell+Capacity/32, Time=Score+Capacity;
 constexpr unsigned Collar=Time+Capacity, Keys=Collar+1;
 static_assert(Released>=18 && Released<=Capacity);
}
uint32_t best(int game);
uint32_t stat(unsigned game,unsigned key);
void save(unsigned game,unsigned key,uint32_t value);
void submit(int game,uint32_t score);
void sound(int effect);
void bricks(int levelZeroBased,uint8_t *out,unsigned count);
void begin(bool sd);
bool busy();

enum class Save:uint8_t {Idle,Staged,Writing,Saved,Failed};

void checkpoint(unsigned game);
Save status(unsigned game);
void retry(unsigned game);
bool staged();
void commit();
bool flushReady();
void flush();
}
