#pragma once
#include "Paint.h"

namespace prism {
void defaults(int level,uint8_t* out);
void open(uint32_t now);
void leave();
void key(int k,uint32_t now);
void hold(int dir);
bool back(uint32_t now);
bool playing();
void freeze(bool on,uint32_t now);
bool tick(uint32_t now);
void draw(ui::Scene& scene,uint32_t now);
}

namespace prism {bool readyBricks();void parkBricks();}
