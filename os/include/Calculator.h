#pragma once
#include "Paint.h"
namespace calc86 {
bool fromFind(const char*,bool,uint32_t);
bool ready();void park();void open(uint32_t,bool);void close();
void draw(ui::Scene&,uint32_t,bool);
void key(int,uint32_t);bool back(uint32_t);bool text();bool tick(uint32_t);bool moving(uint32_t);
namespace disk {bool busy();void service();}
}
