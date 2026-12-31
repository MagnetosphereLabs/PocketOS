#pragma once
#include <stdint.h>
#include "PocketHost.h"
namespace hosts915 {
constexpr unsigned Limit=127,Slots=4;
bool retireCard(uint8_t);
bool retiredCard(uint8_t);
void acknowledgeRetired();
bool begin();
uint8_t active();
const char* name(unsigned slot);
const char* domain();
bool custom();
uint32_t scope();
uint32_t scope(unsigned slot);
bool normalize(const char*,char*);
bool purge(unsigned slot);
bool commit(unsigned,const char*,bool);
}
