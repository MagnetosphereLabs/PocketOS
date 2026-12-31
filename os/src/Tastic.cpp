#include "Tastic.h"
#include <sodium/crypto_sign_ed25519.h>
#include <sodium/crypto_scalarmult_curve25519.h>
#include <mbedtls/aes.h>
#include <mbedtls/base64.h>
#include <mbedtls/bignum.h>
#include <mbedtls/ccm.h>
#include <mbedtls/md.h>
#include <mbedtls/platform_util.h>
#include <cstring>
#include <cstdio>
#include "Vault50.h"
#include <esp_random.h>
namespace tastic {
namespace {
using B=uint8_t;
using U=uint32_t;
constexpr U Text=1,User=4,Routing=5,Header=16,Capacity=255-Header;
constexpr B PublicKey[]={0xd4,0xf1,0xbb,0x3a,0x20,0x29,0x07,0x59,0xf0,0xbc,0xff,0xab,0xcf,0x4e,0x69,0x01};
template<unsigned N> struct Secret {
 alignas(4) B v[N]{};
 ~Secret(){mbedtls_platform_zeroize(v,N);}
};
U read32(const B* p){return U(p[0])|(U(p[1])<<8)|(U(p[2])<<16)|(U(p[3])<<24);}
void put(B* p,U v){for(unsigned i=0;i<4;i++)p[i]=B(v>>(8*i));}
bool usable(U id){return id>=10&&id!=Broadcast;}
bool due(U now,U at){return int32_t(now-at)>=0;}
bool nonzero(const B* p,size_t len){
 B a=0;
 while(len--)a|=*p++;
 return a;
}
bool randomBytes(B* p,unsigned len){
 esp_fill_random(p,len);
 return true;
}
U jitter(){
 B b[4]{};
 randomBytes(b,4);
 return read32(b);
}
bool sha(const B* p,size_t n,B* out,const B* key=nullptr){
 const auto* md=mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
 return md&&!(key?mbedtls_md_hmac(md,key,32,p,n,out):mbedtls_md(md,p,n,out));
}
bool seed(B* out){
 const B* k=vault50::key();
 Secret<48> material;
 memcpy(material.v,"Meshtastic seed",15);
 return k&&randomBytes(material.v+16,32)&&sha(material.v,48,out,k);
}

U nodeID(const B* p){
 U x=~U(0);
 for(unsigned i=0;i<32;i++){
  x^=p[i];
  for(int j=0;j<8;j++)x=(x>>1)^((x&1)?0xedb88320u:0u);
 }
 return ~x;
}
bool identity(const B* seedBytes,B* key){
 Secret<64> secret;
 B pub[32];
 return !crypto_sign_ed25519_seed_keypair(pub,secret.v,seedBytes)&&!(pub[31]&0x80)&&
        !crypto_sign_ed25519_pk_to_curve25519(key,pub);
}
bool pairKey(const Identity& me,const Node& peer,B* key){
 Secret<64> signing;
 Secret<32> x,shared;

 memcpy(signing.v,me.secret,32);
 return hasKey(peer)&&!(peer.key[31]&0x80)&&
        !crypto_sign_ed25519_sk_to_curve25519(x.v,signing.v)&&
        !crypto_scalarmult_curve25519(shared.v,x.v,peer.key)&&sha(shared.v,32,key);
}
bool utf8(const B* p,size_t n,bool multiline){
 if(!n)return false;
 const B* end=p+n;
 while(p<end){
  unsigned c=*p++;
  if(c<128){
   if((c<32&&(!multiline||(c!=10&&c!=13&&c!=9)))||c==127)return false;
  }else{
   if(c<0xc2||c>0xf4)return false;
   unsigned more=c<0xe0?1:c<0xf0?2:3;
   if(size_t(end-p)<more||(c==0xe0&&*p<0xa0)||(c==0xed&&*p>=0xa0)||
      (c==0xf0&&*p<0x90)||(c==0xf4&&*p>=0x90))return false;
   while(more--)if((*p++&0xc0)!=0x80)return false;
  }
 }
 return true;
}
bool channelValid(const Channel& c){
 size_t n=strnlen(c.name,sizeof c.name);
 if(n>11||!utf8((const B*)c.name,n,false)||(c.len!=16&&c.len!=32))return false;
 if(!memcmp(c.key,PublicKey,15))return c.len==16&&c.key[15]==PublicKey[15]&&!c.aead;

 return memcmp(c.key,c.key+1,c.len-1)!=0;
}
B channelHash(const Channel& c){
 B h=c.aead?0xae:0;
 for(const char* p=c.name;*p;p++)h^=B(*p);
 for(unsigned i=0;i<c.len;i++)h^=c.key[i];
 return h;
}

struct Field { U tag=0,type=0,value=0;const B* ptr=nullptr; };
struct Reader {
 const B* p;
 const B* end;
 bool ok=true;
 Reader(const B* bytes,size_t n):p(bytes),end(bytes+n){}
 bool number(U& value){
  value=0;
  for(unsigned shift=0;shift<=28&&p<end;shift+=7){
   B v=*p++;
   if(shift==28&&v>15)return false;
   value|=U(v&127)<<shift;
   if(!(v&128))return true;
  }
  return false;
 }
 bool next(Field& f){
  if(p==end)return false;
  ok=false;
  U key;
  if(!number(key)||!(f.tag=key>>3))return false;
  f.type=key&7;
  switch(f.type){
   case 0:if(!number(f.value))return false;break;
   case 1:if(end-p<8)return false;p+=8;break;
   case 2:
    if(!number(f.value)||f.value>size_t(end-p))return false;
    f.ptr=p;p+=f.value;break;
   case 5:if(end-p<4)return false;f.value=read32(p);p+=4;break;
   default:return false;
  }
  return ok=true;
 }
};
struct Writer {
 B* p;
 size_t cap,n=0;
 bool ok=true;
 void raw(const B* bytes,size_t count){
  if(count>cap-n){ok=false;return;}
  memcpy(p+n,bytes,count);n+=count;
 }
 void byte(B b){raw(&b,1);}
 void number(U x){
  while(x>127){byte(B(x|128));x>>=7;}
  byte(B(x));
 }
 void value(B field,U x){byte(B(field<<3));number(x);}
 void fixed(B field,U x){B b[4];put(b,x);byte(B((field<<3)|5));raw(b,4);}
 void bytes(B field,const void* data,U count){byte(B((field<<3)|2));number(count);raw((const B*)data,count);}
};
struct Message {
 U to,from,id,port=0,request=0,reply=0,emoji=0,bits=0;
 bool ask=false,hasBits=false;
 const B* payload=nullptr;
 U len=0;
 const B* signature=nullptr;
 bool parse(const B* bytes,U n){
  Field f;
  Reader reader(bytes,n);
  U seen=0;
  while(reader.next(f)){
   if(f.tag<=10){
    if(seen&(1u<<f.tag))return false;
    seen|=1u<<f.tag;
   }
   switch(f.tag){
    case 1:if(f.type)return false;port=f.value;break;
    case 2:if(f.type!=2||f.value>233)return false;payload=f.ptr;len=f.value;break;
    case 3:if(f.type||f.value>1)return false;ask=f.value;break;
    case 6:if(f.type!=5)return false;request=f.value;break;
    case 7:if(f.type!=5)return false;reply=f.value;break;
    case 8:if(f.type!=5)return false;emoji=f.value;break;
    case 9:if(f.type)return false;bits=f.value;hasBits=true;break;
    case 10:if(f.type!=2||f.value!=64)return false;signature=f.ptr;break;
   }
  }
  return reader.ok&&port&&payload&&len;
 }
 size_t canonical(B* out)const{
  out[0]=1;put(out+1,from);put(out+5,id);put(out+9,to);put(out+13,port);
  put(out+17,request);put(out+21,reply);put(out+25,emoji);put(out+29,bits);
  out[33]=B((ask?1:0)|(hasBits?2:0));
  memcpy(out+34,payload,len);
  return 34+len;
 }
};

bool edwards(const B* key,B* ed){
 mbedtls_mpi p,u,y,inv;
 mbedtls_mpi_init(&p);mbedtls_mpi_init(&u);mbedtls_mpi_init(&y);mbedtls_mpi_init(&inv);
 bool ok=!mbedtls_mpi_lset(&p,1)&&!mbedtls_mpi_shift_l(&p,255)&&!mbedtls_mpi_sub_int(&p,&p,19)&&
         !mbedtls_mpi_read_binary_le(&u,key,32)&&mbedtls_mpi_cmp_mpi(&u,&p)<0&&
         !mbedtls_mpi_add_int(&y,&u,1)&&!mbedtls_mpi_inv_mod(&inv,&y,&p)&&
         !mbedtls_mpi_sub_int(&y,&u,1)&&!mbedtls_mpi_mul_mpi(&y,&y,&inv)&&
         !mbedtls_mpi_mod_mpi(&y,&y,&p)&&!mbedtls_mpi_write_binary_le(&y,ed,32);
 mbedtls_mpi_free(&p);mbedtls_mpi_free(&u);mbedtls_mpi_free(&y);mbedtls_mpi_free(&inv);
 return ok;
}
bool verify(const Message& m,const Node& peer){
 B ed[32];
 Secret<34+233> buffer;
 return m.signature&&hasKey(peer)&&edwards(peer.key,ed)&&
        !crypto_sign_ed25519_verify_detached(m.signature,buffer.v,m.canonical(buffer.v),ed);
}
bool signData(const Identity& me,const Message& m,B* out){
 B pub[32];
 Secret<64> sk;
 Secret<34+233> buffer;
 return !crypto_sign_ed25519_seed_keypair(pub,sk.v,me.secret)&&!(pub[31]&128)&&
        !crypto_sign_ed25519_detached(out,nullptr,buffer.v,m.canonical(buffer.v),sk.v);
}

bool transform(const Message& m,const Channel& group,const B* dm,const B* input,B* output,U n,bool write){
 alignas(4) B nonce[16]{},aad[8];
 put(nonce,m.id);put(nonce+8,m.from);
 if(!dm&&!group.aead){
  mbedtls_aes_context aes;
  mbedtls_aes_init(&aes);
  size_t off=0;
  Secret<16> stream;
  bool ok=!mbedtls_aes_setkey_enc(&aes,group.key,group.len*8)&&
          !mbedtls_aes_crypt_ctr(&aes,n,&off,nonce,stream.v,input,output);
  mbedtls_aes_free(&aes);
  return ok;
 }
 if(dm){
  if(write){
   if(!randomBytes(nonce+4,4))return false;
   memcpy(output+n+8,nonce+4,4);
  }else memcpy(nonce+4,input+n+8,4);
 }else{
  put(aad,m.from);put(aad+4,m.to);
 }
 mbedtls_ccm_context ctx;
 mbedtls_ccm_init(&ctx);
 const unsigned aadLen=dm?0:8,tagLen=dm?8:12;
 bool ok=!mbedtls_ccm_setkey(&ctx,MBEDTLS_CIPHER_ID_AES,dm?dm:group.key,dm?256:group.len*8);
 if(ok&&write)ok=!mbedtls_ccm_encrypt_and_tag(&ctx,n,nonce,13,aad,aadLen,input,output,output+n,tagLen);
 else if(ok)ok=!mbedtls_ccm_auth_decrypt(&ctx,n,nonce,13,aad,aadLen,input,output,input+n,tagLen);
 mbedtls_ccm_free(&ctx);
 return ok;
}
B encode(B* frame,const Identity& me,const Channel& group,B hash,Message m,const B* dm,bool sign){
 if(!m.id||!m.len||m.len>233)return 0;
 const U overhead=dm||group.aead?12:0;
 Secret<Capacity> plain;
 Writer w{plain.v,Capacity-overhead};
 w.value(1,m.port);
 w.bytes(2,m.payload,m.len);
 if(m.ask)w.value(3,1);
 if(m.request)w.fixed(6,m.request);
 m.hasBits=true;
 m.bits=m.ask?2:0;
 w.value(9,m.bits);
 if(!w.ok)return 0;
 if(sign&&!dm&&!group.aead&&m.port!=Routing){
  B signature[64];
  if(!signData(me,m,signature))return 0;
  w.bytes(10,signature,64);
 }
 if(!w.ok||!transform(m,group,dm,plain.v,frame+Header,w.n,true))return 0;
 put(frame,m.to);put(frame+4,m.from);put(frame+8,m.id);
 frame[12]=B(3|(3<<5)|(dm?8:0));
 frame[13]=dm?0:hash;frame[14]=0;frame[15]=B(m.from)?B(m.from):0xff;
 return B(Header+w.n+overhead);
}
bool parseUser(const Message& m,Node& node){
 Reader r(m.payload,m.len);
 Field f;
 char id[10],shortName[8]{};
 snprintf(id,sizeof id,"!%08x",unsigned(m.from));
 node.id=m.from;
 bool present=false;
 U seen=0;
 while(r.next(f)){
  if(f.tag<=8){
   if(seen&(1u<<f.tag))return false;
   seen|=1u<<f.tag;
  }
  if(f.tag==1){
   if(f.type!=2||f.value!=9||memcmp(f.ptr,id,9))return false;
   present=true;
  }else if(f.tag==2||f.tag==3){
   char* out=f.tag==2?node.name:shortName;
   if(f.type!=2||f.value>=(f.tag==2?sizeof node.name:sizeof shortName))return false;
   if(f.value&&!utf8(f.ptr,f.value,false))return false;
   memcpy(out,f.ptr,f.value);
  }else if(f.tag==8){
   if(f.type!=2||(f.value&&f.value!=32))return false;
   if(f.value)memcpy(node.key,f.ptr,32);
  }
 }
 if(!r.ok||!present)return false;
 if(!*node.name)strcpy(node.name,*shortName?shortName:id);
 return true;
}
bool receipt(const B* key,U from,U to,U request,const B* payload,U n,B* out){
 if(n>233)return false;
 Secret<32> digest;
 B bytes[15+233]={'a','c','k'};
 put(bytes+3,from);put(bytes+7,to);put(bytes+11,request);
 memcpy(bytes+15,payload,n);
 if(!sha(bytes,15+n,digest.v,key))return false;
 memcpy(out,digest.v,8);
 return true;
}
bool parseReceipt(const Message& m,const B* key,U& reason,bool& proven){
 Reader r(m.payload,m.len);
 Field f;
 bool found=false;
 const B* proof=nullptr;
 const B* start=nullptr;
 const B* tail=nullptr;
 while(r.p<r.end){
  const B* at=r.p;
  if(!r.next(f))return false;
  if(f.tag==3){
   if(found||f.type)return false;
   found=true;reason=f.value;
  }else if(f.tag==4){
   if(proof||f.type!=2||f.value!=8)return false;
   proof=f.ptr;start=at;tail=r.p;
  }else if(f.tag==1||f.tag==2)return false;
 }
 if(!found)return false;
 if(proof){
  B test[8],data[233];
  size_t n=start-m.payload;
  memcpy(data,m.payload,n);
  memcpy(data+n,tail,r.end-tail);
  if(!key||!receipt(key,m.from,m.to,m.request,data,n+(r.end-tail),test)||memcmp(test,proof,8))return false;
  proven=true;
 }
 return true;
}
}

bool create(Identity& out,U id){
 mbedtls_platform_zeroize(&out,sizeof out);
 if(id&&!usable(id))return false;
 B pub[32];
 Secret<32> original;

 for(unsigned i=0;i<32;i++){
  if(!seed(original.v))return false;
  if(!identity(original.v,pub))continue;
  U number=id?id:nodeID(pub);
  if(!usable(number))continue;
  out.id=number;memcpy(out.secret,original.v,32);
  return true;
 }
 return false;
}
bool channel(Channel& out,const char* name,const char* key,bool aead){
 mbedtls_platform_zeroize(&out,sizeof out);
 if(!name||strnlen(name,sizeof out.name)>=sizeof out.name)return false;
 strcpy(out.name,name);
 out.aead=aead;
 if(key){
  size_t n=0,len=strnlen(key,45);
  Secret<32> raw;
  if((len!=24&&len!=44)||mbedtls_base64_decode(raw.v,32,&n,(const B*)key,len)||
     (n!=16&&n!=32)||!nonzero(raw.v,n)||!memcmp(raw.v,PublicKey,15))return false;
  Secret<45> canonical;
  size_t have=0;
  if(mbedtls_base64_encode(canonical.v,sizeof canonical.v,&have,raw.v,n)||len!=have||memcmp(canonical.v,key,len))return false;
  out.len=B(n);memcpy(out.key,raw.v,n);
 }else{
  out.len=16;memcpy(out.key,PublicKey,16);
 }
 if(channelValid(out))return true;
 mbedtls_platform_zeroize(&out,sizeof out);
 return false;
}
B selector(const Channel& c){return channelValid(c)?channelHash(c):0;}
bool hasKey(const Node& peer){return nonzero(peer.key,sizeof peer.key);}
bool fingerprint(const Node& peer,char out[18]){
 if(!out)return false;
 *out=0;
 B digest[32];
 if(!hasKey(peer)||!sha(peer.key,32,digest))return false;
 constexpr char digits[]="0123456789ABCDEF";
 for(unsigned i=0;i<8;i++){out[2*i]=digits[digest[i]>>4];out[2*i+1]=digits[digest[i]&15];}
 out[16]=0;
 return true;
}
Session::~Session(){cancel();}
void Session::cancel(){mbedtls_platform_zeroize(this,sizeof(*this));}
bool Session::begin(const Identity& id,const Channel& c,const char* user,Lookup find,Learn save,Incoming receiveText,Notify notify){
 cancel();
 if(!usable(id.id)||!nonzero(id.secret,32)||!channelValid(c)||!user||!find||!save||!receiveText)return false;
 size_t n=strnlen(user,25);
 if(n>24||!utf8((const B*)user,n,false)||!identity(id.secret,self.key))return false;
 me=id;channels[0]=c;self.id=me.id;
 strcpy(self.name,user);
 lookup=find;learn=save;incoming=receiveText;status=notify;
 hash[0]=channelHash(c);
 valid=true;
 return true;
}
bool Session::secondary(unsigned index,const Channel& c){
 if(!valid||!index||index>=6||channels[index].len||!channelValid(c))return false;
 B h=channelHash(c);
 for(unsigned i=0;i<6;i++)if(channels[i].len&&hash[i]==h)return false;
 channels[index]=c;hash[index]=h;
 return true;
}
U Session::packetID(){
 if(!remaining){

  constexpr U Range=2048;
  struct Cursor { U owner,next; };
  Cursor slot{};
  char Name[12];snprintf(Name,sizeof Name,"tas%08x",unsigned(me.id));
  if(secret50::present(Name)&&!secret50::get(Name,&slot,sizeof slot))return 0;
  if(slot.owner&&slot.owner!=me.id)return 0;
  if(!slot.owner){
   slot.owner=me.id;
   slot.next=1+(jitter()&0x3fffffffu);
  }
  if(!slot.next||slot.next>0xffffffffu-Range)return 0;
  sequence=slot.next;slot.next+=Range;
  if(!secret50::put(Name,&slot,sizeof slot))return 0;
  remaining=Range;
 }
 remaining--;
 return sequence++;
}
bool Session::known(U from,U id)const{
 for(const auto& seen:history)if(seen.id==id&&seen.peer==from)return true;
 return false;
}
void Session::remember(U from,U id){
 history[cursor]={id,from};
 cursor=B((cursor+1)%24);
}
bool Session::info(U now,U to,bool ask,U request,unsigned index){

 if(!valid||index>=6||!channels[index].len||reply[1].len||(!usable(to)&&to!=Broadcast)||to==me.id)return false;
 char id[10];
 snprintf(id,sizeof id,"!%08x",unsigned(me.id));
 B bytes[96];
 Writer w{bytes,sizeof bytes};
 w.bytes(1,id,9);w.bytes(2,self.name,strlen(self.name));w.bytes(3,id+5,4);
 w.value(5,112);w.value(7,1);w.bytes(8,self.key,32);
 if(!w.ok)return false;
 Message m{to,me.id,packetID(),User,request};
 m.ask=ask;m.payload=bytes;m.len=w.n;
 auto& f=reply[1];
 f.len=encode(f.bytes,me,channels[index],hash[index],m,nullptr,nodeID(self.key)==self.id);
 if(!f.len)return false;
 replyIndex=B(index);replyAt[1]=now+(request?300+jitter()%1701:0);replyTries[1]=0;
 return true;
}
bool Session::advertise(U now,U to,bool ask,unsigned index){return info(now,to,ask,0,index);}
bool Session::ack(U from,U id,U now,const Node& peer){
 if(reply[0].len)return false;
 Secret<32> key;
 B payload[12]={0x18,0x00,0x22,8};
 if(!pairKey(me,peer,key.v)||!receipt(key.v,me.id,from,id,payload,2,payload+4))return false;
 Message m{from,me.id,packetID(),Routing,id};
 m.payload=payload;m.len=sizeof payload;
 auto& f=reply[0];
 f.len=encode(f.bytes,me,channels[0],hash[0],m,nullptr,false);
 if(!f.len)return false;
 replyAt[0]=now;replyTries[0]=0;
 return true;
}
U Session::send(U to,const char* text,U now){return enqueue(to,text,now,0);}
U Session::sendChannel(unsigned index,const char* text,U now){return enqueue(Broadcast,text,now,index);}
U Session::enqueue(U to,const char* text,U now,unsigned index){
 if(!valid||index>=6||!channels[index].len||!text||to==me.id||(!usable(to)&&to!=Broadcast))return 0;
 size_t n=strnlen(text,MaxText+1);
 if(n>MaxText||!utf8((const B*)text,n,true))return 0;
 for(auto& item:queue)if(!item.frame.len){
  Secret<32> key;
  bool direct=to!=Broadcast;
  if(direct){
   Node peer{};
   if(!lookup(to,peer)||peer.id!=to||!pairKey(me,peer,key.v))return 0;
  }
  if(!(announced&(1u<<index))&&reply[1].len&&replyIndex!=index)return 0;
  const bool first=!(announced&(1u<<index))&&!reply[1].len;
  if(first&&!info(now,Broadcast,false,0,index))return 0;
  Message m{to,me.id,packetID(),Text};
  m.payload=(const B*)text;m.len=n;
  item.frame.len=encode(item.frame.bytes,me,channels[index],hash[index],m,direct?key.v:nullptr,nodeID(self.key)==me.id);
  if(!item.frame.len){
   if(first)reply[1].len=0;
   return 0;
  }
  if(first)autoAdvert=true;
  item.tries=0;item.at=now;item.transmitted=false;item.index=B(index);
  return m.id;
 }
 return 0;
}
bool Session::receive(const B* frame,size_t len,U now){
 if(!valid||!frame||len<=Header||len>255)return false;
 Message m{read32(frame),read32(frame+4),read32(frame+8)};
 if((m.to!=me.id&&m.to!=Broadcast)||!usable(m.from)||m.from==me.id||!m.id)return false;
 bool direct=m.to==me.id;
 B ch=frame[13];
 B index=0;
 while(index<6&&(!channels[index].len||ch!=hash[index]))++index;
 if(index==6&&(!direct||ch))return false;
 bool duplicate=known(m.from,m.id);
 if(duplicate&&!direct)return false;
 Node peer{};
 bool found=lookup(m.from,peer)&&peer.id==m.from;
 bool pinned=found&&hasKey(peer);
 U size=len-Header;
 Secret<Capacity> plain;
 Secret<32> key;
 bool pki=false;
 if(direct&&ch==0&&size>12&&pinned&&pairKey(me,peer,key.v)){
  pki=transform(m,channels[0],key.v,frame+Header,plain.v,size-12,false);
  if(pki)size-=12;
 }
 if(pki)index=0;
 if(!pki){

  if(direct&&!ch&&!pinned&&index==6&&size>12&&(announced&1)&&
     (!waitingKey.len||due(now,keyUntil))&&(!requestAt||due(now,requestAt))&&info(now,m.from,true,0)){
   memcpy(waitingKey.bytes,frame,len);waitingKey.len=B(len);
   keyUntil=now+120000;requestAt=now+60000;
  }
  if(index==6)return false;
  const auto& group=channels[index];
  if(group.aead){
   if(size<=12)return false;
   size-=12;
  }
  if(!transform(m,group,nullptr,frame+Header,plain.v,size,false))return false;
 }
 if(!m.parse(plain.v,size))return false;
 if(m.port==User){
  if(duplicate||pki)return false;
  Node fresh{};
  if(!parseUser(m,fresh))return false;
  if(pinned&&memcmp(peer.key,fresh.key,32))return false;
  if(m.signature&&(nodeID(fresh.key)!=m.from||!verify(m,fresh)))return false;
  if(!m.signature&&!channels[index].aead&&pinned&&nodeID(peer.key)==m.from&&strcmp(peer.name,fresh.name))return false;
  if(!learn(fresh))return false;
  remember(m.from,m.id);
  if(waitingKey.len&&read32(waitingKey.bytes+4)==m.from&&hasKey(fresh)){
   unsigned held=waitingKey.len;
   waitingKey.len=0;
   if(!due(now,keyUntil))receive(waitingKey.bytes,held,now);
  }

  if((announced&(1u<<index))&&(m.ask||(m.bits&2))&&U(now-lastInfo)>=30000)info(now,m.from,false,m.id,index);
  return true;
 }
 if(m.signature&&pinned&&!verify(m,peer))return false;
 if(m.port==Routing){
  if(!direct||!m.request||duplicate||!pinned)return false;
  for(auto& item:queue){
   auto& f=item.frame;
   if(!f.len||!item.transmitted||read32(f.bytes)!=m.from||read32(f.bytes+8)!=m.request)continue;
   if(!pki&&!pairKey(me,peer,key.v))return false;
   U reason=0;
   bool proven=pki||m.signature;
   if(!parseReceipt(m,key.v,reason,proven))return false;

   if(reason==35){
    if((announced&1)&&(!requestAt||due(now,requestAt))&&info(now,m.from,false,m.request))
     requestAt=now+60000;
    remember(m.from,m.id);
    return true;
   }
   if(reason&&!proven)return false;
   remember(m.from,m.id);
   f.len=0;event=0;
   if(status)status(m.from,m.request,reason?Status::Failed:proven?Status::Delivered:Status::Sent);
   return true;
  }
  return false;
 }

 if(m.port!=Text||direct!=pki)return false;
 if(!duplicate){
  if(!utf8(m.payload,m.len,true))return false;
  Secret<234> text;
  memcpy(text.v,m.payload,m.len);
  event=index;
  if(!incoming(m.from,direct,(const char*)text.v,m.id))return false;
  remember(m.from,m.id);
  if(!pinned&&(announced&(1u<<index))&&(!requestAt||due(now,requestAt))&&info(now,m.from,true,0,index))
   requestAt=now+60000;
 }
 if(direct&&(frame[12]&8))ack(m.from,m.id,now,peer);
 return !duplicate;
}
bool Session::replyPending()const{return reply[0].len||reply[1].len;}
bool Session::busy()const{
 for(const auto& p:queue)if(!p.frame.len)return false;
 return true;
}
bool Session::hasPending()const{
 for(const auto& p:queue)if(p.frame.len)return true;
 return replyPending();
}
void Session::drop(U id){
 bool queued=false;
 for(auto& item:queue){
  if(item.frame.len&&!item.tries&&read32(item.frame.bytes+8)==id)item.frame.len=0;
  if(item.frame.len&&item.index==replyIndex)queued=true;
 }
 if(autoAdvert&&!queued){reply[1].len=0;autoAdvert=false;}
}
unsigned Session::prepare(B* out,U now){
 prepared=0;
 if(!valid||!out)return 0;
 auto take=[&](const Frame& f,B slot){
  memcpy(out,f.bytes,f.len);
  prepared=slot;
  return f.len;
 };
 for(B i=0;i<2;i++)if(reply[i].len&&due(now,replyAt[i]))return take(reply[i],i+1);
 if(autoAdvert&&reply[1].len)return 0;
 for(B i=0;i<3;i++){
  auto& item=queue[i];
  auto& f=item.frame;
  if(!f.len||!due(now,item.at))continue;
  if(item.tries>=3){
   f.len=0;event=item.index;
   if(status)status(read32(f.bytes),read32(f.bytes+8),Status::Failed);
  }else return take(f,i+3);
 }
 return 0;
}
void Session::sent(U now){
 B slot=prepared;
 prepared=0;
 if(!slot)return;
 if(slot<=2){
  reply[slot-1].len=0;
  if(slot==2){announced|=B(1<<replyIndex);lastInfo=now;autoAdvert=false;}
  return;
 }
 auto& item=queue[slot-3];
 if(!item.frame.len)return;
 U to=read32(item.frame.bytes),id=read32(item.frame.bytes+8);
 if(to==Broadcast)item.frame.len=0;
 item.tries++;
 item.at=now+18000+(item.tries-1)*6000+jitter()%5001;
 event=item.index;
 if(status&&!item.transmitted)status(to,id,Status::Sent);
 item.transmitted=true;
}
void Session::failed(U now){
 B slot=prepared;
 prepared=0;
 if(!slot)return;
 if(slot<=2){
  B i=slot-1;
  if(++replyTries[i]>=2){
   reply[i].len=0;
   if(i)autoAdvert=false;
  }else replyAt[i]=now+900+jitter()%600;
  return;
 }
 auto& item=queue[slot-3];
 if(!item.frame.len)return;
 if(++item.tries>=3){
  item.frame.len=0;event=item.index;
  if(status)status(read32(item.frame.bytes),read32(item.frame.bytes+8),Status::Failed);
 }else item.at=now+1400+jitter()%801;
}
}
