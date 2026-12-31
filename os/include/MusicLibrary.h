#pragma once
#include "MusicTypes.h"

namespace pmusic::lib {
constexpr int Rows=5, PlaybackChannel=6;
struct Row { uint32_t id,duration; char title[65]; };
struct State {
 Row rows[Rows];
 Track current;
 char lists[Rows][33],listName[33];
 int listFirst;
 int listCount,list,first,count,playingList;
 bool alpha,playingAlpha,shuffle,playing,loading,pending,hostReady,receiving;
 uint32_t position; uint64_t received;
 int usb,added,skipped,progress,repeat;
 char status[60];
 uint8_t step;
};

bool open();
void close();
bool snapshot(State&);
bool names(int first);
bool page(int list,int first,bool alpha);
bool play(uint32_t id,int list,bool alpha,bool shuffle);
bool pause();
bool resume();
bool skip(int direction);
bool seek(uint32_t ms);
bool shuffle(bool enabled);
bool repeat(int mode);
bool create(const char* name);
bool rename(int list,const char* name);
bool erase(int list);
bool add(int list,uint32_t id);
bool remove(int list,uint32_t id);
bool move(int list,uint32_t id,int direction);
bool connect();
void eject();

bool canRetry();
bool retry();
void cancel();

bool column(uint32_t id,int x,uint8_t* pixels,int n);

bool busy();
void service();
}
