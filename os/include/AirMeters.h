#pragma once
#include <cstdint>

namespace airMeter {
enum Radio:uint8_t {Off,Wifi,Ble};
struct Counts {
 uint32_t mix[3]{},bytes=0;
 uint32_t total()const{return mix[0]+mix[1]+mix[2];}
};
bool start(Radio);
void stop();
Counts take();
uint8_t channel();
}
