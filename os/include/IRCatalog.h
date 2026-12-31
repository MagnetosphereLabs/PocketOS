#pragma once
#include <stdint.h>

#define IR_CATALOG_091 1
namespace ir90 {
enum Protocol : uint8_t {NEC,NECext,NEC42,NEC42ext,Samsung32,RC5,RC5X,RC6,SIRC,SIRC15,SIRC20,Kaseikyo,RCA,Raw,Pioneer};
struct Signal {Protocol protocol; uint32_t address,command;};
}
#include "IRCatalogData.inc"
namespace ir90 {
using namespace irdetail90;
inline unsigned rd16(const uint8_t* b){return b[0]|(unsigned(b[1])<<8);}
inline unsigned rd24(const uint8_t* b){return rd16(b)|(unsigned(b[2])<<16);}
inline int categories(){return sizeof(groupstart)/sizeof(groupstart[0])-1;}
inline int count(){return groupstart[categories()];}
inline const char* category(int g){return groups[g];}
inline int first(int g){return groupstart[g];}
inline int end(int g){return groupstart[g+1];}
inline int group(int n){int j=0;while(j+1<categories()&&n>=end(j))++j;return j;}
inline bool candidate(int i,bool anyBrand){return i>=0&&i<count()&&(choices[i/4]&(1u<<(2*(i%4)+int(anyBrand))));}

inline const char* brand(int n){
 return reinterpret_cast<const char*>(brandText+(directory[n*3]&16383)+2);
}
inline bool brandEnd(int n){return directory[3*n+1]&0x4000;}
inline const uint8_t* block(int n){
 const auto* row=directory+3*n;
 return actions+(unsigned(row[0]>>14)<<16)+row[2];
}
#include "IRActions.h"
#include "IRPulses.h"

inline char* decimal(char* out,unsigned value){
 static constexpr char digits[]=
  "00010203040506070809101112131415161718192021222324"
  "25262728293031323334353637383940414243444546474849"
  "50515253545556575859606162636465666768697071727374"
  "75767778798081828384858687888990919293949596979899";
 if(value>=100){
  unsigned high=value/100;
  value-=high*100;
  if(high<10)*out++=char('0'+high);
  else{
   if(high>=100){*out++=char('0'+high/100);high%=100;}
   *out++=digits[2*high];*out++=digits[2*high+1];
  }
 }else if(value<10){*out++=char('0'+value);return out;}
 *out++=digits[2*value];*out++=digits[2*value+1];
 return out;
}

inline const char* model(int n,char* scratch){
 unsigned m=directory[3*n+1]&0xbfff;
 if(!(m&32768))return reinterpret_cast<const char*>(modelText+m);
 char* p=decimal(scratch,rd16(brandText+(directory[3*n]&16383)));
 *p++=' ';*p++='/';*p++=' ';
 *decimal(p,m&32767)=0;
 return scratch;
}
constexpr unsigned commonLabels=sizeof(labels)/sizeof(labels[0]);
inline bool repeats(unsigned id){
 return id<commonLabels ? (labels[id]>>15)!=0 : id>=repeatStart[0];
}
inline const char* label(int n,int k,char* scratch){
 unsigned id=labelID(n,k);
 if(id<commonLabels)return reinterpret_cast<const char*>(labelText+(labels[id]&32767));
 id-=commonLabels;
 unsigned group=id/32,width=textWidth[group];
 const uint8_t* p=textKeys+textStart[group]+(id%32)*width;
 char* q=scratch;

 for(unsigned j=0;j<width;++j){
  unsigned v=p[j];
  if(v==255)break;
  if(v<95)*q++=char(v+32);
  else{
   unsigned end=wordStart[v-94];
   for(unsigned a=wordStart[v-95];a<end;++a)*q++=char(words[a]);
  }
 }
 *q=0;
 return scratch;
}
}
