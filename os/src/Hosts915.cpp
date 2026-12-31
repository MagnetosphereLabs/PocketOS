#include "Hosts915.h"
#include "Vault50.h"
#include <cstring>
#include <new>
#include <esp_random.h>
namespace hosts915 {
namespace {
constexpr char Key[]="hosts915";
constexpr uint32_t Version=0x31534850;
struct Directory {
 uint32_t version=Version,space[3]{};
 uint8_t selected=0,pending=0,reserved[2]{};
 char domain[3][Limit+1]{};

 uint8_t retired[Slots][24]{};
};
static_assert(sizeof(Directory)<=512,"Store all addresses and selection as one vault commit");
Directory* live=nullptr;
bool loaded=false;
bool letter(char c){return c>='a'&&c<='z';}
bool valid(const Directory& b){
 if(b.version!=Version||b.selected>=Slots||(b.pending&~7u))return false;
 if(b.selected&&!b.space[b.selected-1])return false;
 for(unsigned i=0;i<3;i++){
  if(!b.space[i]){
   if(b.domain[i][0])return false;
   continue;
  }
  char buf[Limit+1];
  if((b.pending&(1u<<i))||b.domain[i][Limit]||!normalize(b.domain[i],buf)||
     strcmp(buf,b.domain[i])||!strcmp(buf,POCKET_SERVER_HOST))return false;
  for(unsigned j=0;j<i;j++)if(b.space[j]==b.space[i]||!strcmp(b.domain[j],buf))return false;
 }
 return true;
}
void finishRemoval(){
 if(!live||!live->pending)return;
 auto was=live->pending;
 for(unsigned i=0;i<3;i++)if((was&(1u<<i))&&!live->space[i]&&purge(i+1))live->pending&=~(1u<<i);

 if(live->pending!=was)secret50::put(Key,live,sizeof *live);
}
}
uint8_t active(){return live?live->selected:0;}
bool custom(){return active()!=0;}
uint32_t scope(unsigned i){return live&&i&&i<Slots?live->space[i-1]:0;}
uint32_t scope(){return scope(active());}
const char* name(unsigned i){return !i?POCKET_SERVER_HOST:live&&i<Slots?live->domain[i-1]:"";}
const char* domain(){return name(active());}

bool normalize(const char* input,char* out){

 if(!input||!out)return false;
 auto lower=[](char c){return c>='A'&&c<='Z'?char(c+32):c;};
 while(*input==' ')++input;
 constexpr char scheme[]="https://";
 unsigned skip=0;
 while(scheme[skip]&&lower(input[skip])==scheme[skip])++skip;
 if(!scheme[skip])input+=skip;
 size_t n=strnlen(input,Limit+5);
 if(n>=Limit+5)return false;
 while(n&&input[n-1]==' ')--n;
 if(n&&input[n-1]=='/')--n;
 if(n&&input[n-1]=='.')--n;
 if(!n||n>Limit)return false;
 unsigned label=0,dots=0;bool alpha=false;
 for(unsigned i=0;i<n;i++){
  const char c=lower(input[i]);
  if(c=='.'){
   if(!label||out[i-1]=='-')return false;
   ++dots;label=0;alpha=false;
  }else{
   if(!letter(c)&&!(c>='0'&&c<='9')&&!(c=='-'&&label))return false;
   if(++label>63)return false;
   if(letter(c))alpha=true;
  }
  out[i]=c;
 }
 out[n]=0;
 return dots&&alpha&&label&&out[n-1]!='-';
}

bool begin(){
 if(loaded)return true;
 if(!vault50::usable())return false;
 if(secret50::present(Key)){
  auto b=new(std::nothrow) Directory;
  if(!b)return false;
  if(!secret50::get(Key,b,sizeof *b)||!valid(*b)){delete b;return false;}
  live=b;
 }
 loaded=true;
 finishRemoval();
 return true;
}
static unsigned cardIndex(uint8_t slot){
 unsigned n=slot&127;
 return n&&n<=96?n-1+(slot&128?96:0):192;
}
bool retireCard(uint8_t slot){
 if(!begin())return false;
 const auto bit=cardIndex(slot);
 if(!live||bit>=192)return true;
 bool changed=false;
 for(unsigned i=0;i<Slots;++i)if(i!=active()&&(!i||scope(i))){
  auto& byte=live->retired[i][bit/8];
  uint8_t mark=1u<<(bit%8);
  if(!(byte&mark)){byte|=mark;changed=true;}
 }
 return !changed||secret50::put(Key,live,sizeof *live);
}
bool retiredCard(uint8_t slot){
 const auto bit=cardIndex(slot);
 return live&&bit<192&&(live->retired[active()][bit/8]&(1u<<(bit%8)));
}
void acknowledgeRetired(){
 if(!live)return;
 auto& row=live->retired[active()];
 for(auto byte:row)if(byte){

  memset(row,0,sizeof row);
  secret50::put(Key,live,sizeof *live);
  break;
 }
}
bool commit(unsigned slot,const char* requested,bool activate){
 if(!begin()||slot>=Slots||!requested)return false;
 if(!slot&&(!activate||strcmp(requested,POCKET_SERVER_HOST)))return false;
 if(!slot&&!active())return true;
 Directory next=live?*live:Directory{};
 if(!slot)next.selected=0;
 else if(!*requested){
  if(!scope(slot)||activate)return false;
  if(next.selected==slot)next.selected=0;
  next.space[slot-1]=0;
  memset(next.retired[slot],0,sizeof next.retired[slot]);
  memset(next.domain[slot-1],0,Limit+1);
  next.pending|=1u<<(slot-1);
 }else{
  auto& address=next.domain[slot-1];
  memset(address,0,sizeof address);
  if(!normalize(requested,address))return false;
  for(unsigned i=0;i<Slots;i++)if(i!=slot&&!strcmp(name(i),address))return false;
  if(!scope(slot)){

   if(!purge(slot))return false;
   next.pending&=~(1u<<(slot-1));
   uint32_t fresh=0;
   for(unsigned attempt=0;attempt<8;attempt++){
    fresh=esp_random();
    if(fresh&&fresh!=scope(1)&&fresh!=scope(2)&&fresh!=scope(3))break;
    fresh=0;
   }
   if(!fresh)return false;
   next.space[slot-1]=fresh;
  }
  if(activate)next.selected=slot;
 }
 if(!valid(next))return false;
 Directory* first=live?nullptr:new(std::nothrow) Directory;
 if(!live&&!first)return false;
 if(!secret50::put(Key,&next,sizeof next)){delete first;return false;}
 if(!live)live=first;
 if(slot){
  live->space[slot-1]=next.space[slot-1];
  memcpy(live->retired[slot],next.retired[slot],sizeof next.retired[slot]);
  memcpy(live->domain[slot-1],next.domain[slot-1],Limit+1);
 }
 if(next.selected!=live->selected)live->selected=next.selected;
 live->pending=next.pending;
 finishRemoval();
 return true;
}
}
