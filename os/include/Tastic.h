#pragma once
#include <cstdint>
#include <cstddef>

namespace tastic {
constexpr uint32_t Broadcast=0xffffffffu;
constexpr unsigned MaxText=150;
struct Identity { uint32_t id; uint8_t secret[32]; };
struct Node { uint32_t id; uint8_t key[32]; char name[40]; };
struct Channel { char name[13]; uint8_t key[32]; uint8_t len; bool aead; };
bool create(Identity& out,uint32_t id=0);
bool channel(Channel& out,const char* name,const char* base64Key=nullptr,bool aead=false);
uint8_t selector(const Channel&);
bool hasKey(const Node&);
bool fingerprint(const Node&,char out[18]);
enum class Status:uint8_t { Sent, Delivered, Failed };
using Lookup=bool(*)(uint32_t,Node&);
using Learn=bool(*)(const Node&);
using Incoming=bool(*)(uint32_t from,bool direct,const char* text,uint32_t packet);
using Notify=void(*)(uint32_t to,uint32_t packet,Status);
class Session {
 using U=uint32_t;
 using B=uint8_t;
 struct Frame { B bytes[255]; B len; };
 struct Pending { Frame frame; U at; B tries,index; bool transmitted; };
 struct Seen { U id,peer; };
 Identity me{};
 Channel channels[6]{};
 Node self{};
 Lookup lookup=nullptr;
 Learn learn=nullptr;
 Incoming incoming=nullptr;
 Notify status=nullptr;
 Pending queue[3]{};
 Frame reply[2]{},waitingKey{};
 U keyUntil=0;
 U replyAt[2]{},lastInfo=0,requestAt=0,sequence=0,remaining=0;
 B replyTries[2]{};
 Seen history[24]{};
 B cursor=0,prepared=0,hash[6]{},announced=0,replyIndex=0,event=0;
 bool valid=false,autoAdvert=false;
 U packetID();
 bool info(U now,U to,bool ask,U request,unsigned index=0);
 U enqueue(U to,const char* text,U now,unsigned index);
 bool known(U from,U id)const;
 void remember(U from,U id);
 bool ack(U from,U id,U now,const Node& peer);
 public:
 Session()=default;
 Session(const Session&)=delete;
 Session& operator=(const Session&)=delete;
 ~Session();
 bool begin(const Identity&,const Channel&,const char* user,Lookup,Learn,Incoming,Notify);

 bool secondary(unsigned index,const Channel&);
 U sendChannel(unsigned index,const char* text,U now);
 unsigned receivedChannel()const{return event;}
 void cancel();

 U send(U to,const char* text,U now);
 bool advertise(U now,U to=Broadcast,bool ask=false,unsigned index=0);
 bool receive(const B*,size_t,U now);

 unsigned prepare(B out[255],U now);
 void sent(U now);
 void failed(U now);
 void drop(U packet);
 const Node& owner() const {return self;}
 bool replyPending() const;
 bool busy() const;
 bool hasPending() const;
};
}
