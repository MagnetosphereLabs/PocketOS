#pragma once
#include <stdint.h>
namespace mesh914 {
constexpr unsigned Capacity=20;
struct DirectMessage {
 uint32_t stamp,id;
 char text[172];
 uint64_t signature;
};
class Contacts {
 using B=uint8_t;
 using U=uint32_t;
 struct Peer {B pub[32];char nick[32];U stamp;};
 struct Book {U magic;B seed[32];U n;Peer peers[Capacity];};
 Book b{};
 B pub[32]{},sk[64]{};
 char own[32]{};
 struct Waiting { U peer,stamp; B hash[4]; } wait[8]{};
 struct Reply { B data[98],len; U due; } replies[3]{};
 U receipt=0,stamp=0;
 B cursor=0,head=0,nReplies=0;
 bool pending=false;
 void match(const B* hash,U from=0);
 bool store();
 bool secret(unsigned,B*)const;
 bool learn(const B*,unsigned);
 public:
 Contacts()=default;
 ~Contacts();
 bool begin(const char* name);
 unsigned count()const{return b.n;}
 const char* name(unsigned i)const{return i<b.n?b.peers[i].nick:"";}
 uint32_t id(unsigned i)const;
 bool remove(unsigned i);
 unsigned advertise(uint8_t out[255]);
 unsigned limit(unsigned)const{return 150;}
 unsigned send(unsigned i,const char* text,uint32_t utc,uint8_t out[255]);
 bool receive(const uint8_t* data,unsigned len,DirectMessage&);
 void accept(bool saved);
 void cancel(U peer,U when){for(auto& w:wait)if(w.peer==peer&&w.stamp==when)w={};}

 unsigned prepareReceipt(uint8_t out[255],uint32_t now,bool ready);
 bool replyPending()const{return nReplies!=0;}
 void receiptSent(){if(nReplies){--nReplies;head=(head+1)%3;}}
 unsigned poll(uint8_t out[255],uint32_t now,bool ready){
  unsigned n=prepareReceipt(out,now,ready);
  if(n)receiptSent();
  return n;
 }
 const uint8_t* publicKey(unsigned i)const{return i<b.n?b.peers[i].pub:pub;}
 uint32_t delivered(uint32_t *when=nullptr){if(when)*when=stamp;auto v=receipt;receipt=0;return v;}
};
}
