#pragma once
#include "Paint.h"
#include "NimPacked.h"
#include "NimEffects.h"
#include <cmath>
#include <cstdio>
#include "NimHomeState.h"
#include "NimPlayState.h"
#include "NimTrailState.h"
namespace nimori {
using namespace ui;
enum Mode:uint8_t {Loading,Title,Reset,Home,Play,Adventure};
enum Entry:int {Room,Select,Bar,Lesson,Outing,Meadow,Market,Train,Race,Orchard,Caves,Adopt};
enum Button:int {Left=256,Right,Up,Down,Ok,Back,Del};
enum Song:int {Quiet,Trail,Field,Battle};
enum Pose:int {Front,Angle,Side,Walk,Run,Sleep,Eat,Happy,Sad,Paw,Leap};
struct Save {
 uint32_t stamp,seed,coins,toys;
 uint64_t cleared,parity,wins[18];
 uint16_t age,record[4];
 uint8_t count,ids[5],focus,training[18],best[40],lastCourse;
 bool taught,unsealed,south,bonus;
 HomeSave home;

 alignas(uint64_t) uint8_t extraMeals[8];
};
struct State {
 Save d;
 HomeState home;
 PlayState play;
 TrailState trail;
 Mode mode;
 uint32_t t,ms;
 int hour,minute,phase,season,away;
 bool powered;
 int pet()const{return d.count?d.ids[d.focus]:0;}
 int other()const{return d.count>1?d.ids[(d.focus+1)%d.count]:-1;}
 int level(int k)const;
};
void change(State& s,Mode m,int entry=0);
void save(State& s);
void fx(Fx f);
void music(Song m);
void volume(int step);
int volume();
void notice(State& s,const char* text);
const char* name(int k);
const char* breed(int k);
void pet(Scene& c,int k,int x,int feet,Pose pose,int timeMs,bool flip=false,int wear=0,int age=30,int scale=1);
void toy(Scene& c,int id,int x,int base,int timeMs);
void room(Scene& c,const State& s);
void meadow(Scene& c,const State& s,bool lawn=false);
void cave(Scene& c,int region,int timeMs);
void monster(Scene& c,int id,int x,int feet,int timeMs,int pose=0);
void treasure(Scene& c,int x,int base,bool opened);
void atlas(Scene& c);
void pill(Scene& c,const char* text,int x,int y,bool active=false,int align=1);
void homeEnter(State&,int entry);
void homeKey(State&,int key);
void homeTick(State&,int dtMs);
void homeDraw(Scene&,const State&);
void playEnter(State&,int entry);
void playKey(State&,int key);
void playTick(State&,int dtMs);
void playDraw(Scene&,const State&);
void trailEnter(State&,int entry);
void trailKey(State&,int key);
void trailTick(State&,int dtMs);
void trailDraw(Scene&,const State&);
}
