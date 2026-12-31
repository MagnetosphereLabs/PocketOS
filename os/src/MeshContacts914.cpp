#include "MeshContacts914.h"
#include "MeshChannel914.h"
#include <sodium/crypto_sign_ed25519.h>
#include <sodium/crypto_scalarmult_curve25519.h>
#include <mbedtls/platform_util.h>
#include <cstring>
#include <ctime>
#include "Vault50.h"
#include <esp_random.h>
namespace mesh914 {
namespace {
using U=uint32_t;
using B=uint8_t;
constexpr U Version=0x31434d50;
constexpr const char File[]="mesh914-id";
constexpr unsigned Text=2,Ack=3,Advert=4,Return=8;
struct Secret{
 B v[32]{};
 ~Secret(){mbedtls_platform_zeroize(v,sizeof v);}
};
U le32(const B* p){return U(p[0])|U(p[1])<<8|U(p[2])<<16|U(p[3])<<24;}
void put32(B* p,U v){for(int i=0;i<4;i++)p[i]=B(v>>(8*i));}
bool randomBytes(B* p,unsigned n){
 esp_fill_random(p,n);return true;
}
bool makeSeed(B* seed){
 const B* key=vault50::key();
 if(!key)return false;
 B data[80]={};memcpy(data,"MeshCore identity",16);
 memcpy(data+16,key,32);
 bool ok=randomBytes(data+48,32)&&sha(data,sizeof(data),seed);
 mbedtls_platform_zeroize(data,sizeof data);
 return ok;
}

bool digest(const B* sender,const B* plaintext,unsigned size,B* hash){
 if(size>176)return false;
 B bytes[208];
 memcpy(bytes,plaintext,size);memcpy(bytes+size,sender,32);
 return sha(bytes,size+32,hash);
}
void flood(uint8_t* wire,unsigned type){wire[0]=uint8_t((type<<2)|1);wire[1]=0;}
bool same(const B* a,const B* b){return memcmp(a,b,32)==0;}
bool print(const B* s,unsigned len,bool lines){
 bool ink=false;
 for(unsigned i=0;i<len;i++){
  if((s[i]<32&&!(lines&&s[i]==10))||s[i]==127)return false;
  if(s[i]>32)ink=true;
 }
 return ink;
}
}
Contacts::~Contacts(){mbedtls_platform_zeroize(this,sizeof(*this));}
bool Contacts::store(){
 return vault50::writeFile(File,&b,sizeof b);
}
bool Contacts::begin(const char* name){
 if(!name)return false;
 const size_t len=strnlen(name,32);
 if(!len||len>31||!print(reinterpret_cast<const B*>(name),len,false))return false;
 memcpy(own,name,len+1);
 if(b.magic==Version&&b.n<=Capacity)return true;
 if(vault50::exists(File)){
  const bool old=!vault50::readFile(File,&b,sizeof b);
  if((old&&!vault50::readFile(File,&b,40+6*sizeof(Peer)))||b.magic!=Version||b.n>(old?6:Capacity)){b={};return false;}
  for(unsigned i=0;i<b.n;i++){
   if(!b.peers[i].nick[0]||b.peers[i].nick[31]||!id(i)){b={};return false;}
   for(unsigned j=0;j<i;j++)if(id(i)==id(j)){b={};return false;}
  }
  if(crypto_sign_ed25519_seed_keypair(pub,sk,b.seed)){b={};return false;}
  return true;
 }
 b={};
 for(int n=0;n<8;n++){
  if(!makeSeed(b.seed)||crypto_sign_ed25519_seed_keypair(pub,sk,b.seed))return false;
  if(pub[0]!=0&&pub[0]!=255){
   b.magic=Version;
   if(store())return true;
   b={};return false;
  }
 }
 return false;
}
uint32_t Contacts::id(unsigned i)const{
 if(i>=b.n)return 0;
 const auto p=b.peers[i].pub;
 return (U(p[0])<<24)|(U(p[1])<<16)|(U(p[2])<<8)|p[3];
}
bool Contacts::remove(unsigned i){
 if(i>=b.n)return false;
 const auto old=b.peers[i];const auto peer=id(i);
 for(unsigned j=i+1;j<b.n;j++)b.peers[j-1]=b.peers[j];
 b.peers[--b.n]={};
 if(!store()){
  for(unsigned j=b.n;j>i;j--)b.peers[j]=b.peers[j-1];
  b.peers[i]=old;++b.n;return false;
 }
 for(auto& w:wait)if(w.peer==peer)w={};
 if(receipt==peer)receipt=0;
 return true;
}
bool Contacts::secret(unsigned i,B* shared)const{
 Secret seed;B point[32];
 return i<b.n&&!crypto_sign_ed25519_sk_to_curve25519(seed.v,sk)&&
   !crypto_sign_ed25519_pk_to_curve25519(point,b.peers[i].pub)&&
   !crypto_scalarmult_curve25519(shared,seed.v,point);
}
unsigned Contacts::advertise(B* out){
 const auto t=time(nullptr);
 if(!out||b.magic!=Version||t<1577836800)return 0;
 const unsigned n=strlen(own);
 B signedData[68];
 memcpy(signedData,pub,32);put32(signedData+32,U(t));
 signedData[36]=0x81;
 memcpy(signedData+37,own,n);
 flood(out,Advert);memcpy(out+2,signedData,36);
 if(crypto_sign_ed25519_detached(out+38,nullptr,signedData,37+n,sk))return 0;
 memcpy(out+102,signedData+36,n+1);
 return 103+n;
}
bool Contacts::learn(const B* p,unsigned n){
 if(n<102||n>132||same(p,pub)||(p[100]&0x8f)!=0x81)return false;
 const unsigned offset=101+((p[100]&16)?8:0)+((p[100]&32)?2:0)+((p[100]&64)?2:0);
 if(offset>=n||!print(p+offset,n-offset,false))return false;
 const U stamp=le32(p+32);
 unsigned i=0;
 for(;i<b.n;i++)if(!memcmp(p,b.peers[i].pub,4))break;
 const bool fresh=i==b.n;
 if(fresh?(i>=Capacity||!le32(p)):(!same(p,b.peers[i].pub)||stamp<=b.peers[i].stamp))return false;
 B signedData[68];memcpy(signedData,p,36);memcpy(signedData+36,p+100,n-100);
 if(crypto_sign_ed25519_verify_detached(p+36,signedData,n-64,p))return false;
 auto old=b.peers[i];auto& entry=b.peers[i];
 memcpy(entry.pub,p,32);
 entry.stamp=stamp;memset(entry.nick,0,sizeof entry.nick);memcpy(entry.nick,p+offset,n-offset);
 if(fresh)++b.n;

 if(!fresh&&!strcmp(entry.nick,old.nick))return true;
 if(store())return true;
 if(fresh)--b.n;
 entry=old;return false;
}
unsigned Contacts::send(unsigned i,const char* text,U utc,B* out){
 if(i>=b.n||!text||!utc||!out)return 0;
 unsigned n=strnlen(text,151);
 if(!n||n>limit(i)||!print(reinterpret_cast<const B*>(text),n,true))return 0;
 Secret shared;B plain[155],hash[32];
 put32(plain,utc);plain[4]=0;memcpy(plain+5,text,n);
 if(!secret(i,shared.v)||!digest(pub,plain,n+5,hash))return 0;
 flood(out,Text);out[2]=b.peers[i].pub[0];out[3]=pub[0];
 auto len=seal(shared.v,out+4,plain,n+5);
 if(!len)return 0;
 auto& w=wait[cursor++%8];w.peer=id(i);w.stamp=utc;memcpy(w.hash,hash,4);
 return len+4;
}
void Contacts::match(const B* hash,U from){
 for(auto& w:wait)if(w.peer&&(!from||w.peer==from)&&!memcmp(w.hash,hash,4)){
  receipt=w.peer;stamp=w.stamp;w={};return;
 }
}
bool Contacts::receive(const B* data,unsigned len,DirectMessage& message){
 Frame f;
 if(b.magic!=Version||!parse(data,len,f))return false;
 const auto* p=f.payload;
 if(f.type==10&&f.length>=5&&f.length<=7&&(p[0]&15)==Ack){match(p+1);return false;}
 if(f.type==Advert){learn(p,f.length);return false;}
 if(f.type==Ack){
  if(f.length>=4&&f.length<=6)match(p);
  return false;
 }
 if(f.route>=2&&f.hops)return false;
 if((f.type!=Text&&f.type!=Return)||f.length<20||p[0]!=pub[0])return false;
 for(unsigned i=0;i<b.n;i++){
  const B* key=b.peers[i].pub;
  if(key[0]!=p[1])continue;
  Secret shared;
  if(!secret(i,shared.v))continue;
  B plain[177]{};
  const auto n=unseal(shared.v,plain,p+2,f.length-2);
  if(!n)continue;
  if(f.type==Return){
   const unsigned width=(plain[0]>>6)+1,off=1+width*(plain[0]&63);
   if(width<=3&&off<=65&&off+5<=n&&plain[off]==Ack)match(plain+off+1,id(i));
   return false;
  }
  if(n<=5||(plain[4]>>2))return false;
  const unsigned count=strnlen(reinterpret_cast<const char*>(plain+5),n-5);
  if(!count||count>171||!print(plain+5,count,true))return false;
  B hash[32];if(!digest(key,plain,5+count,hash))return false;
  B ack[6]{};memcpy(ack,hash,4);if(n>6+count)ack[4]=plain[count+6];
  randomBytes(ack+5,1);
  if(!pending&&nReplies<3){
   auto& next=replies[(head+nReplies)%3];auto reply=next.data;
   if(f.route<2){
    const unsigned route=f.hops*f.width;
    B path[72]{};path[0]=B(((f.width-1)<<6)|f.hops);
    memcpy(path+1,f.path,route);path[route+1]=Ack;
    memcpy(path+route+2,ack,sizeof ack);
    flood(reply,Return);reply[2]=key[0];reply[3]=pub[0];
    const auto size=seal(shared.v,reply+4,path,route+8);
    if(!size)return false;
    next.len=size+4;
   }else{
    flood(reply,Ack);memcpy(reply+2,ack,sizeof ack);next.len=8;
   }
   pending=true;next.due=0;
  }
  message.stamp=le32(plain);message.id=id(i);
  memcpy(message.text,plain+5,count);message.text[count]=0;

  plain[4]=0;
  if(!digest(key,plain,5+count,hash))return false;
  message.signature=0;
  for(int k=0;k<8;k++)message.signature=(message.signature<<8)|hash[k];
  return true;
 }
 return false;
}
void Contacts::accept(bool saved){
 if(pending&&saved)++nReplies;
 pending=false;
}
unsigned Contacts::prepareReceipt(B* out,U now,bool ready){
 if(!nReplies||!out)return 0;
 auto& current=replies[head];auto& due=current.due;
 if(!due)due=now+260;
 if(!ready||int32_t(now-due)<0)return 0;
 memcpy(out,current.data,current.len);
 return current.len;
}
static_assert(sizeof(Contacts)<2100,"Bound the MeshCore contact set");
}
