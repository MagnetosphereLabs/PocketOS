#pragma once

#include <cstdint>
#include <cstddef>
#include <cstring>
#include <cstdio>
#include <mbedtls/md.h>
namespace pwcore {
using Byte=uint8_t;
inline void clear(void* p,size_t n){
 auto dst=static_cast<volatile Byte*>(p);
 while(n--)*dst++=0;
}
template<class T> inline void clear(T& t){clear(&t,sizeof t);}
template<size_t N> struct Sensitive {
 Byte data[N]{};
 ~Sensitive(){clear(data);}
};
enum Hash:Byte {Sha1,Sha256,Sha512};
struct Factor {
 Byte key[64]{};
 Byte length=0,algorithm=Sha1,digits=6,period=30;
 bool valid()const{
  return length<=sizeof key&&algorithm<=Sha512&&(digits==6||digits==8)&&period>=1&&period<=120;
 }

 bool enroll(const char* input){
  Sensitive<64> packed;
  unsigned rem=0,acc=0,count=0,chars=0,pad=0;
  for(;*input;input++){
   Byte c=*input;
   if(c==' '||c=='-')continue;
   if(c=='='){if(++pad>6)return false;continue;}
   if(pad)return false;
   if(c>='a'&&c<='z')c-=32;
   if(c>='A'&&c<='Z')c-='A';
   else if(c>='2'&&c<='7')c=c-'2'+26;
   else return false;
   chars++;acc=(acc<<5)|c;rem+=5;
   if(rem>=8){
    if(count>=sizeof key)return false;
    rem-=8;packed.data[count++]=Byte(acc>>rem);
   }
  }
  if(!count||rem>=5||(acc&((1u<<rem)-1))||(pad&&(chars+pad)%8))return false;
  clear(key);memcpy(key,packed.data,count);length=Byte(count);
  return true;
 }
 bool code(uint64_t utc,char (&out)[9])const{
  clear(out);
  if(!valid()||!length)return false;
  const auto md=mbedtls_md_info_from_type(algorithm==Sha1?MBEDTLS_MD_SHA1:
                                            algorithm==Sha256?MBEDTLS_MD_SHA256:MBEDTLS_MD_SHA512);
  if(!md)return false;
  Byte counter[8];
  uint64_t t=utc/period;
  for(int i=7;i>=0;i--){counter[i]=Byte(t);t>>=8;}
  Sensitive<64> digest;
  if(mbedtls_md_hmac(md,key,length,counter,sizeof counter,digest.data))return false;
  const auto p=digest.data+(digest.data[mbedtls_md_get_size(md)-1]&15);
  uint32_t value=(uint32_t(p[0]&127)<<24)|(uint32_t(p[1])<<16)|(uint32_t(p[2])<<8)|p[3];
  for(int i=digits;i>0;--i){out[i-1]=char('0'+value%10);value/=10;}
  return true;
 }
};
struct Policy {
 Byte length=24,groups=15;
 bool avoid=false;

 template<class Fill> bool generate(char (&out)[129],Fill fill)const{
  clear(out);
  if(!groups||groups>15||length<8||length>128)return false;
  static constexpr const char* sets[]={"ABCDEFGHIJKLMNOPQRSTUVWXYZ","abcdefghijklmnopqrstuvwxyz",
       "0123456789","!\"#$%&'()*+,-./:;<=>?@[\\]^_`{|}~"};
  Byte choices[94],bits[94];unsigned n=0;
  for(int g=0;g<4;g++)if(groups&(1<<g))
   for(const char* p=sets[g];*p;p++){
    if(avoid&&strchr("0Oo1Il|!`'\",.:;",*p))continue;
    choices[n]=Byte(*p);bits[n++]=Byte(1<<g);
   }
  if(!n)return false;
  const unsigned limit=256/n*n;
  Sensitive<96> rnd;
  unsigned pos=0,met=0;
  for(unsigned batch=0;batch<64;batch++){
   if(!fill(rnd.data,sizeof rnd.data))break;
   for(Byte b:rnd.data)if(b<limit){
    unsigned index=b%n;
    out[pos++]=char(choices[index]);met|=bits[index];
    if(pos==length){
     if(met==groups)return true;
     pos=met=0;
    }
   }
  }
  clear(out);return false;
 }
};
template<size_t N> inline bool printable(const char (&s)[N]){
 for(unsigned n=0;n<N;n++)if(!s[n])return true;else if(s[n]<32||s[n]>126)return false;
 return false;
}
struct Entry {
 char label[33]{},user[81]{},password[129]{};
 Factor otp{};
 bool valid()const{
  return *label&&(*password||otp.length)&&printable(label)&&printable(user)&&
    printable(password)&&otp.valid();
 }
};
constexpr int PerPage=8,Pages=16,Capacity=PerPage*Pages;
struct Sheet {
 uint32_t version=1,id=0;
 Byte group=0,used=0;
 Entry item[PerPage]{};
 bool valid(int slot)const{
  if(version!=1||group!=slot)return false;
  for(int i=0;i<PerPage;i++)if((used&(1<<i))&&!item[i].valid())return false;
  return true;
 }
};
static_assert(sizeof(Sheet)<=3584,"Keep one encrypted page in a single internal FAT cluster");
}
