#pragma once
#include "Paint.h"
namespace screen {
void begin();
void present(const ui::Scene&,uint8_t light);
bool scanned();
unsigned frames();
bool available();
bool dark();
bool mirrorPending();
}
