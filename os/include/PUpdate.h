#pragma once

#include <stdint.h>

namespace PUpdate {
enum State : uint8_t { Idle, Waiting, Receiving, Review, Failed, Restarting, Browser };
struct Snapshot {
    State state;
    uint8_t percent;
    char status[33], detail[33], code[21];
};

void prepareUsb();
void begin();
void confirmBoot();
void tick();
void cancel();
void approve();
Snapshot snapshot();
}
