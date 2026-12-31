#pragma once
#include "Paint.h"

namespace pip {
bool ready();
void park();
void open(uint32_t now);
void leave();
bool back(uint32_t now);
bool playing();
bool saving();
bool tick(uint32_t now);
void key(int k,uint32_t now);
void draw(ui::Scene&,uint32_t now);
void freeze(bool on,uint32_t now);
}
