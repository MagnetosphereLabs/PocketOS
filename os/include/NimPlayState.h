#pragma once
#include <cstdint>

namespace nimori {

struct PlayState {
 int32_t px, rx, velocity, rivalSpeed, energy;
 int32_t age, coast, burst, warn, step, seed;
 int16_t aim, target, distance, lane;
 int8_t order[5], tab, page, pace, points, nudges, hits, wave;
 bool active, finished, won, scored, pressed;
};
static_assert(sizeof(PlayState)<=80,"Contest state budget");
}
