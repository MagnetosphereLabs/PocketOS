#include "MeshChannel914.h"
#include <cstring>
#include <mbedtls/aes.h>
#include <mbedtls/md.h>
#include <mbedtls/platform_util.h>
namespace mesh914 {
namespace {
using B=uint8_t;
using U=uint32_t;
constexpr unsigned MaxPlain=176, MaxPayload=184, Block=16, MaxText=160;
constexpr B Group=5;

constexpr B publicChannel[16]={0x8b,0x33,0x87,0xe9,0xc5,0xcd,0xea,0x6a,
                             0xc9,0xe5,0xed,0xba,0xa1,0x15,0xcd,0x72};
template<unsigned N> struct Work {
 alignas(4) B bytes[N]{};
 ~Work(){mbedtls_platform_zeroize(bytes,N);}
};
bool tag(const B* key,const B* ciphertext,unsigned n,B* result){
 return !mbedtls_md_hmac(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256),key,32,ciphertext,n,result);
}

bool blocks(const B* key,B* dst,const B* src,unsigned n,bool encrypt){
 mbedtls_aes_context aes;
 mbedtls_aes_init(&aes);
 Work<Block> in,out;
 memcpy(in.bytes,key,Block);
 int status=encrypt?mbedtls_aes_setkey_enc(&aes,in.bytes,128):
                    mbedtls_aes_setkey_dec(&aes,in.bytes,128);
 for(unsigned i=0;!status&&i<n;i+=Block){
  unsigned take=(n-i<Block?n-i:Block);
  memcpy(in.bytes,src+i,take);
  if(take<Block)memset(in.bytes+take,0,Block-take);
  status=mbedtls_aes_crypt_ecb(&aes,encrypt?MBEDTLS_AES_ENCRYPT:MBEDTLS_AES_DECRYPT,
                               in.bytes,out.bytes);
  if(!status)memcpy(dst+i,out.bytes,Block);
 }
 mbedtls_aes_free(&aes);
 if(status)mbedtls_platform_zeroize(dst,(n+15)&~15u);
 return status==0;
}
bool readable(const B* data,unsigned n,bool body){

 bool ink=false;
 for(unsigned i=0;i<n;){
  U c=data[i++];
  if(c<128){
   if(body&&(c=='\n'||c=='\r'||c=='\t'))continue;
   if(c<32||c==127)return false;
   ink|=c!=' ';continue;
  }
  if(c<0xc2||c>0xf4)return false;
  const unsigned remaining=c<0xe0?1:c<0xf0?2:3;
  if(n-i<remaining)return false;
  c&=0x3f>>remaining;
  for(unsigned j=0;j<remaining;++j){
   B b=data[i++];if((b&0xc0)!=0x80)return false;
   c=(c<<6)|(b&63);
  }
  if(c<160||(remaining==2&&c<0x800)||(remaining==3&&c<0x10000)||
     (c>=0xd800&&c<=0xdfff)||c>0x10ffff)return false;
  ink=true;
 }
 return ink;
}
bool addressable(const char* name,unsigned n){
 if(!n||n>32||!readable(reinterpret_cast<const B*>(name),n,false))return false;
 for(unsigned i=1;i<n;++i)if(name[i-1]==':'&&name[i]==' ')return false;
 return true;
}
}
bool parse(const B* wire,unsigned n,Frame& out){
 out={};
 if(!wire||n<3||n>255||(wire[0]&0xc0))return false;
 const B route=wire[0]&3;
 const unsigned offset=(route==0||route==3)?5:1;
 if(n<=offset)return false;
 const B encoding=wire[offset];
 const B width=1+(encoding>>6),hops=encoding&63;
 const unsigned bytes=width*hops,first=offset+1+bytes;
 if(width>3||bytes>64||n<=first||n-first>MaxPayload)return false;
 out={B((wire[0]>>2)&15),route,hops,width,wire+offset+1,wire+first,n-first};
 return true;
}
bool sha(const B* data,unsigned n,B out[32]){
 return out&&data&&!mbedtls_md(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256),data,n,out);
}
uint64_t signature(const Frame& f){
 if(f.type>15||!f.payload||!f.length||f.length>MaxPayload)return 0;
 B input[MaxPayload+2]={f.type},result[32];
 unsigned start=1;
 if(f.type==9)input[start++]=B((f.width-1)*64+f.hops);
 memcpy(input+start,f.payload,f.length);
 if(!sha(input,start+f.length,result))return 0;
 uint64_t id=0;
 for(unsigned i=0;i<8;++i)id=(id<<8)|result[i];
 return id?id:1;
}
unsigned seal(const B key[32],B* out,const B* plain,unsigned n){
 if(!key||!out||!plain||n==0||n>MaxPlain)return 0;
 Work<32> digest;
 const unsigned span=(n+15)&~15u;
 if(!blocks(key,out+2,plain,n,true)||!tag(key,out+2,span,digest.bytes))return 0;
 memcpy(out,digest.bytes,2);
 return span+2;
}
unsigned unseal(const B key[32],B* out,const B* mac,unsigned n){
 if(!key||!out||!mac||n<Block+2||n>MaxPlain+2||(n-2)%Block)return 0;
 Work<32> digest;
 if(!tag(key,mac+2,n-2,digest.bytes))return 0;
 unsigned diff=(digest.bytes[0]^mac[0])|(digest.bytes[1]^mac[1]);
 if(diff||!blocks(key,out,mac+2,n-2,false))return 0;
 return n-2;
}
Channel::~Channel(){mbedtls_platform_zeroize(this,sizeof *this);}
bool Channel::sameKey(const Channel& other)const{
 return active&&other.active&&!memcmp(secret,other.secret,16);
}
bool Channel::openShared(const B key[16]){
 *this={};
 if(!key||!memcmp(key,publicChannel,16))return false;
 unsigned any=0;for(unsigned i=0;i<16;i++)any|=key[i];
 Work<32> result;
 if(!any||!sha(key,16,result.bytes))return false;
 memcpy(secret,key,16);id=result.bytes[0];active=true;return true;
}
bool Channel::open(const char* label){
 *this={};
 if(!label)return false;
 const unsigned n=strnlen(label,32);
 B result[32];
 if(n==6&&!memcmp(label,"Public",6))memcpy(secret,publicChannel,16);
 else{
  if(n<2||n>31||label[0]!='#'||!readable(reinterpret_cast<const B*>(label),n,false))return false;
  for(unsigned i=1;i<n;++i)if(label[i]==' '||label[i]=='#')return false;
  if(!sha(reinterpret_cast<const B*>(label),n,result))return false;
  memcpy(secret,result,16);
 }
 if(!sha(secret,16,result))return false;
 id=result[0];active=true;
 return true;
}
bool Channel::seen(uint64_t s)const{
 for(auto v:recent)if(v==s)return true;
 return false;
}
void Channel::remember(uint64_t s){
 if(!s||seen(s))return;
 recent[slot]=s;slot=(slot+1)%8;
}
uint16_t Channel::limit(const char* name)const{
 if(!name)return 0;
 const unsigned n=strnlen(name,33);
 return addressable(name,n)?MaxText-2-n:0;
}
unsigned Channel::send(B* out,const char* name,const char* text,U stamp){
 if(!active||!out||!text)return 0;
 const unsigned max=limit(name);
 if(!max)return 0;
 const unsigned nick=MaxText-2-max,len=strnlen(text,max+1);
 if(len>max||!readable(reinterpret_cast<const B*>(text),len,true))return 0;
 Work<MaxPlain> plain;
 B* p=plain.bytes;
 for(unsigned i=0;i<4;++i)p[i]=B(stamp>>(8*i));
 p[4]=0;
 memcpy(p+5,name,nick);p[5+nick]=':';p[6+nick]=' ';memcpy(p+7+nick,text,len);
 out[0]=(Group<<2)|1;out[1]=0;out[2]=id;
 Work<32> material;B* key=material.bytes;memcpy(key,secret,16);
 const unsigned size=seal(key,out+3,p,7+nick+len);
 if(!size)return 0;
 const uint64_t sig=mesh914::signature({Group,1,0,1,nullptr,out+2,size+1});
 if(!sig)return 0;
 remember(sig);return size+3;
}
bool Channel::receive(const B* data,unsigned n,Message& out){
 Frame f;
 if(!active||!parse(data,n,f)||f.type!=Group||f.length<19||f.payload[0]!=id)return false;

 if((f.route==2||f.route==3)&&f.hops)return false;
 const uint64_t sig=mesh914::signature(f);
 if(!sig||seen(sig))return false;
 Work<MaxPlain> plain;
 Work<32> material;B* key=material.bytes;memcpy(key,secret,16);
 B* p=plain.bytes;
 unsigned end=unseal(key,p,f.payload+1,f.length-1);
 if(!end||(p[4]>>2))return false;
 while(end>5&&!p[end-1])--end;

 unsigned split=5;
 while(split+1<end&&(p[split]!=':'||p[split+1]!=' '))++split;
 if(split+2>=end||!addressable(reinterpret_cast<const char*>(p+5),split-5)||
    !readable(p+split+2,end-split-2,true))return false;
 out={};
 out.signature=sig;out.hops=f.hops;
 for(unsigned i=0;i<4;++i)out.stamp|=U(p[i])<<(8*i);
 memcpy(out.name,p+5,split-5);memcpy(out.text,p+split+2,end-split-2);
 remember(sig);return true;
}
static_assert(sizeof(Channel)<=96,"Bound each channel's protocol state");
}
