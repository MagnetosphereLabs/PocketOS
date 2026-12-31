#pragma once
#include <stdint.h>

namespace mesh914 {
struct Frame {
 uint8_t type,route,hops,width;
 const uint8_t* path;
 const uint8_t* payload;
 unsigned length;
};
bool parse(const uint8_t* wire,unsigned n,Frame& out);
bool sha(const uint8_t* data,unsigned n,uint8_t out[32]);
uint64_t signature(const Frame& frame);

unsigned seal(const uint8_t key[32],uint8_t* out,const uint8_t* plain,unsigned len);
unsigned unseal(const uint8_t key[32],uint8_t* out,const uint8_t* mac,unsigned len);

struct Message {
 uint64_t signature;
 uint32_t stamp;
 char name[33];
 char text[172];
 uint8_t hops;
};
class Channel {
 uint64_t recent[8]{};
 uint8_t secret[16]{};
 uint8_t id=0,slot=0;
 bool active=false;
 bool seen(uint64_t s)const;
 public:

 ~Channel();
 bool open(const char* label);
 bool openShared(const uint8_t key[16]);
 bool sameKey(const Channel& other)const;
 void remember(uint64_t s);
 uint64_t signature()const{return recent[(slot+7)%8];}
 uint16_t limit(const char* name)const;

 unsigned send(uint8_t* out,const char* name,const char* text,uint32_t timestamp);
 bool receive(const uint8_t* data,unsigned len,Message& out);
};
}
