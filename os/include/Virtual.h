#pragma once
#include <stdint.h>

namespace PocketVM {
struct Snapshot {
  char lines[5][40];
  bool busy;
  uint32_t faults, writes, hits, cacheKiB, usedKiB;
  int active;
  char status[40];
};
void begin(bool sdReady);
void serve();
void saveScores();
void wakeUSB();
int count();
int testIndex();
const char* name(int i);
void select(int i);
void key(char k);
void reset(int i);
bool running();
bool selected();
Snapshot snapshot();
}
