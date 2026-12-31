#pragma once
#include "Voice50.h"
#include <atomic>
#include <stdint.h>

namespace voice50::memoIO {
constexpr uint32_t limit=30u*3600u*50u;
constexpr unsigned marks=12,visible=3;
struct Item {
 uint32_t id=0,frames=0,first=0,last=0,revision=0;
 uint32_t mark[marks]{};
 char label[41]{};
 uint8_t nmark=0;
 uint8_t salt[16]{};
 uint32_t end()const{return last?last:frames;}
};
struct Live {
 Item seed{};
 uint32_t offset=0;
 unsigned quarters=4;
 std::atomic<uint32_t> cursor{0};
 std::atomic<bool> fault{false};
};
enum Action:uint8_t {List,Older,Newer,Update,Erase};
struct Request {
 Item row[visible]{};
 Action action=List;
 uint32_t count=0,above=0,ceiling=0;
 unsigned rows=0;
 bool ok=false;
};
bool submit(Action,const Item&);
bool take(Request&);
void dismiss();
bool start(Live&,bool capture,unsigned volume);
bool busy();
void service();
inline bool owns(){
 const auto m=voice50::mode();
 return m==Mode::MemoRecord||m==Mode::MemoPlay;
}
inline void stop(){if(owns())voice50::stop();}
}
