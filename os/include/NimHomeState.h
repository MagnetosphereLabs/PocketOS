#pragma once
#include <cstdint>
namespace nimori {

struct HomeSave {
 uint8_t supply,bonusPet,meds,pantry[4],closet,layout,wear[5],recovery;
 bool fed,settled;
 uint8_t tastes[5][20], bond[10], history[26], recent[4], visits[6];
 uint16_t visitsDay;
};
struct HomeState {
 int page,item,returnPage,lesson,count,pending,timer,selection,sceneAge,idle;
 uint32_t rng;
 int toy,actor,partner,variation,nextToy,previous,press,direction;
 int originX,originY,targetX,targetY;
 int impulse,passStart;
};
}
