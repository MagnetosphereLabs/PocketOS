#pragma once
#include <stdint.h>
#include <stddef.h>

namespace cap914 {
struct MeshTune {
 uint32_t khz;
 uint8_t sf,bw,cr,reserved;
};
constexpr uint8_t MeshPresets=22;
constexpr uint32_t MeshWidths[]={62500,125000,250000,500000};
void early();
void identify(bool mounted,bool manualPanel=false);
bool display();
bool radio();

uint8_t regionHint();
uint8_t regionCount();
const char* regionName(uint8_t region);
uint8_t modemCount();
const char* modemName(uint8_t modem);
uint8_t defaultModem(uint8_t region);
uint16_t slots(uint8_t region,uint8_t modem);
uint16_t autoSlot(uint8_t region,uint8_t modem,const char* channel);
uint32_t freqHz(uint8_t region,uint8_t modem,uint16_t slot);
bool beginTastic(uint8_t region,uint8_t modem,uint16_t slot);

bool beginMesh(uint8_t preset);
MeshTune meshPreset(uint8_t preset);
bool meshRange(uint8_t preset,uint8_t bw,uint32_t& first,uint32_t& last);
bool validMesh(uint8_t preset,const MeshTune& tune);
bool beginMesh(uint8_t preset,const MeshTune& tune);
uint8_t meshHint();
uint8_t presetCount();
uint8_t meshPathWidth(uint8_t preset);
const char* presetName(uint8_t preset);
const char* presetFreq(uint8_t preset);
uint32_t holdMs();
uint32_t packetMs(unsigned bytes);
int txStatus();
void end();
void poll(uint32_t now);

bool ready();
bool send(const uint8_t*,size_t);
size_t receive(uint8_t*,size_t);
int rssi();
int snr();
bool healthy();
}
