#pragma once
#include <stdint.h>
#include <stddef.h>
namespace ui { struct Scene; }
namespace bearing {

using Reader = bool (*)(void*, size_t);
using Writer = bool (*)(const void*, size_t);
void connect(Reader load, Writer save);
void setTime(int64_t utc, int localOffsetMinutes, bool reliable);
void open();
void close();
void update(uint32_t now);
void key(int k);
bool editing();
bool back();
bool clockRequested();
void draw(ui::Scene& scene, uint32_t now);
}

namespace bearing {bool readyCompass();void parkCompass();}

namespace astro90 {
bool ready();
void park();
void open(uint32_t now,bool smooth,bool clock24);
void leave();
bool tick(uint32_t now,bool clock24);
void key(int k,uint32_t now);
bool text();
bool back(uint32_t now);
void draw(ui::Scene&,uint32_t now);
void focus(int dayOffset,int event,uint32_t now);
}
