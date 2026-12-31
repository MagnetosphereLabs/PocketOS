#pragma once
#include <cstdint>
namespace ui {struct Scene;}
namespace studio {
bool ready();
void park();
void open(uint32_t now);
void leave();
void freeze(bool on,uint32_t now);
bool tick(uint32_t now);
void key(int k,uint32_t now);
void held(uint32_t letters,bool shift,bool ctrl,uint32_t now);
bool back(uint32_t now);
bool active();
bool text();
void draw(ui::Scene&,uint32_t now);

void render(int16_t* block,unsigned n);
namespace disk {bool busy();void service();}
}
