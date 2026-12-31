#pragma once
#include <cstdint>
namespace ui {struct Scene;}

namespace metro {
bool ready();
void park();
void open(uint32_t now);
void leave();
bool tick(uint32_t now);
void key(int k,uint32_t now);
bool back(uint32_t now);
void draw(ui::Scene&,uint32_t now);
void freeze(bool on,uint32_t now);
bool active();
bool audible();
void render(int16_t* block,unsigned n);
}
namespace tuner {
bool ready();
void park();
void open(uint32_t now);
void leave();
bool tick(uint32_t now);
void key(int k,uint32_t now);
bool back(uint32_t now);
void draw(ui::Scene&,uint32_t now);
void freeze(bool on,uint32_t now);
bool active();
void sample(const int16_t* block,unsigned n);
void available(bool on);
}

namespace lab90 {
bool ready();
void park();
void open(uint32_t now,bool smooth);
void leave();
bool tick(uint32_t now);
void select(int mode,uint32_t now);
void key(int k,uint32_t now);
bool back(uint32_t now);
void draw(ui::Scene&,uint32_t now);
void freeze(bool on,uint32_t now);
bool active();
bool input();
void sample(const int16_t*,unsigned n);
void render(int16_t*,unsigned n);
void available(bool on);
}
