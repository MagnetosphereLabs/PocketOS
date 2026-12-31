#pragma once
#include "Paint.h"
#include <cstdio>

namespace arcade_menu {
using namespace ui;
constexpr Color text=rgb(0xf6faff),soft=rgb(0xacc1df),ink=rgb(0x071121);
constexpr Color line=rgb(0x293b56);
inline void backdrop(Scene& c){
 c.bg=ink;
 c.surface(-1,-1,242,137,1,rgb(0x12223d),rgb(0x040c19),ink);
}
inline void action(Scene& c,int x,int y,int w,const char* label,Color accent){
 c.surface(x,y,w,24,8,mix(accent,text,6),mix(accent,ink,2),accent);
 c.text(x+w/2,y+12,label,Nav,ink,w-4,1);
}
inline void keycap(Scene& c,int x,int y,int w,const char* key){
 c.box(x,y-7,w,15,rgb(0x273f59),4);
 c.text(x+w/2,y,key,Mini,text,w-2,1);
}
inline void results(Scene& c,const char* heading,uint32_t score,uint32_t best,Color accent){
 char buffer[20];
 c.text(164,17,heading,width(heading,Hero)>139?Bold:Hero,text,139,1);
 c.box(100,34,128,1,line);
 c.text(100,46,"Score",Mini,soft,39);
 std::snprintf(buffer,sizeof buffer,"%u",unsigned(score));
 c.text(228,46,buffer,Bold,text,87,2);
 c.text(100,64,"Best",Mini,soft,39);
 std::snprintf(buffer,sizeof buffer,"%u",unsigned(std::max(score,best)));
 c.text(228,64,buffer,Nav,accent,87,2);
}
}
