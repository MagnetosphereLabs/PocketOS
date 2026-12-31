#pragma once
#include <stdint.h>

namespace PShell {

bool ready();
void park();

bool emergencySave();
enum Key : int { UP = 256, DOWN, LEFT, RIGHT, PGUP, PGDN, HOMEKEY, ENDKEY, DELKEY };
struct Snapshot {
  char lines[7][29];
  int cursorX, cursorY;
  bool busy;
  uint32_t revision;
  bool editor=false;
};

void begin(bool sdReady);
void key(int k);
Snapshot snapshot();
bool working();
bool editing();
}
