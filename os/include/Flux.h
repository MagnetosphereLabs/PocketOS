#pragma once
#include "Paint.h"
namespace flux {
void open(uint32_t now);
void leave();
void draw(ui::Scene&, uint32_t now);
void key(int k, uint32_t now);
bool playing();
void freeze(bool on,uint32_t now);
bool tick(uint32_t now);
bool back(uint32_t now);
}

namespace flux {bool readyTetroid();void parkTetroid();}
