#pragma once
#include <stdint.h>

namespace liftwake {

void share(bool visibleMonitor);
bool finishing(uint32_t now);
void sample(uint32_t us,unsigned hz,float ax,float ay,float az,float gx,float gy,float gz);
void gap();
bool poll(uint32_t now, bool monitor, bool dark);
bool active();
void stop();
bool beginULP();
bool healthyULP();
int endULP(bool timeout=false);
const char* status();
uint32_t faults();
}
