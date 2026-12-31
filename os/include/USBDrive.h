#pragma once
#include <stdint.h>
namespace pdrive {
struct Row {char name[72]; uint64_t size;};
struct State {
 int mode;
 uint64_t capacity,received;
 uint32_t first,count;
 bool card,more,pending,hostReady,receiving;
 char status[54];
 Row rows[4];
};
bool open();
void close();
bool snapshot(State&);
bool connect();
void eject();

bool canRetry();
bool retry();
bool browse(uint32_t first);
bool erase(uint32_t index);
bool busy();
void service();
}
