#pragma once
#include <cstdint>
#include "Paint.h"
#include "NimEffects.h"
namespace nimori {
bool ready();
void park();
void open(uint32_t);
void leave();
bool playing();
bool back(uint32_t);
bool tick(uint32_t);
void key(int,uint32_t);
void draw(ui::Scene&,uint32_t);
void freeze(bool,uint32_t);

void context(int zone,bool powered,unsigned volume,bool full);
int takeVolume();
int song();
void interrupt(bool,uint32_t);
bool waiting();
namespace disk {
bool busy();
void service();
}
}
