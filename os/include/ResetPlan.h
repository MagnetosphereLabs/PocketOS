#pragma once
#include "Storage.h"
#include "IdentityReset.h"
#include <stddef.h>
#include <cstring>
namespace resetplan {

constexpr uint32_t Cookie=0xb792dc2au;
enum Action:uint32_t {Factory=0x52535438,Format=0x53444638};
struct Request {
 uint32_t magic,action,withCard;
 storage::CardID id;
 identityreset::Hold identity;
 uint32_t check;
};
inline uint32_t checksum(const Request& r){
 uint32_t h=2166136261u;
 const auto* p=reinterpret_cast<const uint8_t*>(&r);
 for(size_t i=0;i<offsetof(Request,check);++i)h=(h^p[i])*16777619u;
 return h;
}
inline bool consume(Request& retained,bool softwareReset, Request& out){
 out=retained;
 memset(&retained,0,sizeof retained);
 __sync_synchronize();
 return softwareReset && out.magic==Cookie && out.withCard<=1 && out.identity.keep<=1 &&
    ((out.action==Format && out.withCard==1)||out.action==Factory) && out.check==checksum(out);
}
inline bool component(const char* s){
 const size_t len=strlen(s);
 if(!len||s[0]=='.'||s[len-1]==' '||s[len-1]=='.'||strpbrk(s,"/\\:"))return false;
 for(;*s;s++)if((unsigned char)*s<32)return false;
 return true;
}
}
