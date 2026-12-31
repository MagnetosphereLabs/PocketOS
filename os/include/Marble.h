#pragma once
#include <cstdint>
namespace ui {struct Scene;}
namespace marble {
bool ready();
void park();
void open(uint32_t);
void leave();
bool playing();
bool back(uint32_t);
bool tick(uint32_t);
void key(int,uint32_t);
void held(int,int);
void draw(ui::Scene&,uint32_t);
void freeze(bool,uint32_t);
bool interrupt(bool,uint32_t);
void context(int,bool);
bool motion();
void sample(uint32_t,float,float,float,float,float,float);
namespace disk {bool busy(); void service();}
}
