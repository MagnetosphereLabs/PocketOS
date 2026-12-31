#pragma once

#include "Vault50.h"
#include <Preferences.h>
#include <cstdint>
#include <cstring>
#include <memory>
#include <new>
#include <cstdio>
#include <esp_random.h>
#include <mbedtls/gcm.h>

namespace personal67 {
constexpr size_t overhead=28, limit=2048;
struct Record {
 std::unique_ptr<uint8_t[]> box;
 explicit Record(size_t n) : box(n&&n<=limit?new(std::nothrow) uint8_t[n+overhead]:nullptr){}
 Record(const Record&)=delete;
 bool transfer(const char* scope,const char* name,void* dest,const void* src,size_t n){
  auto key=vault50::key();
  if(!key||!name||!name[0]||strlen(name)>15||!box||!n||n>limit)return false;
  char aad[40];
  int a=snprintf(aad,sizeof aad,"Pocket67/%s/%s",scope,name);
  if(a<=0||a>=int(sizeof aad))return false;
  auto iv=box.get(),tag=iv+12,body=tag+16;
  mbedtls_gcm_context ctx;
  mbedtls_gcm_init(&ctx);
  int rc=mbedtls_gcm_setkey(&ctx,MBEDTLS_CIPHER_ID_AES,key,256);
  if(!rc&&src){
   esp_fill_random(iv,12);
   rc=mbedtls_gcm_crypt_and_tag(&ctx,MBEDTLS_GCM_ENCRYPT,n,iv,12,(const uint8_t*)aad,a,
                                (const uint8_t*)src,body,16,tag);
  }else if(!rc&&dest){
   rc=mbedtls_gcm_auth_decrypt(&ctx,n,iv,12,(const uint8_t*)aad,a,tag,16,body,(uint8_t*)dest);
  }else rc=-1;
  mbedtls_gcm_free(&ctx);
  if(rc&&dest)memset(dest,0,n);
  return !rc;
 }
};
class Settings {
 Preferences data;
public:
 bool begin(const char* space,bool ro,const char* part){return data.begin(space,ro,part);}

 static bool publicKey(const char* k){
  return !strcmp(k,"setup67")||!strcmp(k,"boot67")||!strcmp(k,"greet912");
 }
 size_t rawLength(const char* k){return data.getBytesLength(k);}
 uint32_t getUInt(const char* k,uint32_t fallback){
  return !strcmp(k,"utcSec")?data.getUInt(k,fallback):fallback;
 }
 size_t putUInt(const char* k,uint32_t v){return !strcmp(k,"utcSec")?data.putUInt(k,v):0;}
 size_t getBytesLength(const char* k){
  auto n=data.getBytesLength(k);
  if(publicKey(k)||!n)return n;

  return n>overhead&&n<=limit+overhead?n-overhead:SIZE_MAX;
 }
 size_t putBytes(const char* k,const void* src,size_t n){
  if(publicKey(k))return data.putBytes(k,src,n);
  Record r(n);
  if(!src||!r.transfer("prefs",k,nullptr,src,n))return 0;
  return data.putBytes(k,r.box.get(),n+overhead)==n+overhead?n:0;
 }
 size_t getBytes(const char* k,void* dst,size_t n){
  if(publicKey(k))return data.getBytes(k,dst,n);
  if(!dst||!n||n>limit||getBytesLength(k)!=n)return 0;
  Record r(n);
  if(!r.box||data.getBytes(k,r.box.get(),n+overhead)!=n+overhead)return 0;
  return r.transfer("prefs",k,dst,nullptr,n)?n:0;
 }
};
}
