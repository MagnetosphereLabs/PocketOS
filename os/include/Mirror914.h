#pragma once
#include <stdint.h>

namespace mirror914 {

enum Profile : uint8_t { Auto=0, CapILI=1, CapST=2, DIY=3, Waveshare=4 };
constexpr bool controlsLight(uint8_t profile){return profile==Auto || profile==Waveshare;}
struct Settings {
 uint8_t mode=0;
 uint8_t brightness=0;
 uint8_t rotation=0;
 uint8_t scale=0;
 uint8_t controller=0;
 uint8_t slow=0;
};
struct Link;
struct Frame {
 Link* link=nullptr;
 uint16_t repair=0;
 uint8_t internal=0;
};
bool start(Settings,uint8_t profile=Auto);
void configure(Settings);
bool suspend(uint32_t timeoutMs=500);
void resume();

Frame frame(uint8_t light);
void copy(const Frame&,int col,int top,int bottom,const uint16_t* p);
void finish(const Frame&);
}
