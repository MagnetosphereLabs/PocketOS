#pragma once
#include <stdint.h>
#include <stddef.h>
namespace vault50 {
void prepareBoot();
inline constexpr char passwordBook[]="pwBook1";
bool passwordRandom(uint8_t*,size_t);
bool passwordLockRequired();
bool begin(bool setup=false);
bool usable();
bool protectedBoot();
bool afterIdentityReset();

bool nextPeer(uint32_t after,uint32_t& id);
enum class Check:uint8_t{Accepted,Rejected,Unavailable};
Check checkAccess(const char* pass,bool standby);
bool verify(const char* pass);
bool resume(const char* pass);
bool set(const char* pass);
const uint8_t* key();

bool historyKey67(uint8_t* out);
bool exists(const char* name);
bool readFile(const char* name,void* data,size_t n);
bool writeFile(const char* name,const void* data,size_t n);
}
namespace secret50 {
bool present(const char*);
bool get(const char*,void*,size_t);
bool put(const char*,const void*,size_t);
bool erase(const char*);
}
