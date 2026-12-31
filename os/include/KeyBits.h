#pragma once
#include <cstdint>

struct KeyBits {
 uint32_t bits[4]{};
 bool operator[](unsigned u)const{return (bits[u>>5]>>(u&31))&1u;}
 void set(unsigned u,bool down=true){
  auto& word=bits[u>>5];
  const uint32_t bit=uint32_t(1)<<(u&31);
  if(down)word|=bit;else word&=~bit;
 }
 unsigned edge(const KeyBits& previous,unsigned start=1)const{
  uint32_t mask=~uint32_t(0)<<(start&31);
  for(unsigned i=start>>5;i<4;++i,mask=~uint32_t(0)){
   const uint32_t added=bits[i]&~previous.bits[i]&mask;
   if(added)return 32*i+__builtin_ctz(added);
  }
  return 0;
 }
};
static_assert(sizeof(KeyBits)==16);
