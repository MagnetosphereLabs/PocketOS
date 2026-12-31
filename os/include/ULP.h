#pragma once
#include "ULPMail.h"
#include "Cable.h"

namespace pocketulp {
bool start(const RaiseState &state);
uint32_t beats();
int result();
int stop(RaiseState &state);
const char *status();

bool startKeys();
bool guardKeys();
bool keysHealthy();
bool keyPressed();
int stopKeys(bool fault);
}

namespace pocketulp {

struct ChargeCheck {
    bool healthy=false, confirmed=false, rise=false;
    uint32_t raw=0;
    bool notice=false,key=false;
    CableHistory cable{};
};
bool armBattery(uint32_t failedBoots,const CableHistory& cable,bool matrix=false);
ChargeCheck stopBattery(bool matrix=false);
int batteryMv();
}
