#pragma once
#include <cstdint>

namespace airMeter {
enum Radio:uint8_t {Off,Wifi,Ble};
struct Counts {
 uint32_t mix[3]{},bytes=0;
 int32_t dbSum=0;
 uint32_t levels=0;
 int8_t high=-128,low=127;
 int mean()const{return levels?int(dbSum/int32_t(levels)):-128;}
 uint32_t total()const{return mix[0]+mix[1]+mix[2];}
};
bool start(Radio);
void stop();
Counts take();
uint8_t channel();
bool range(uint8_t& first,uint8_t& last);
bool tune(uint8_t ch);
}
