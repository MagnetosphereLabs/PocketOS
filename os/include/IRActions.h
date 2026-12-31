#pragma once

inline int keys(int n){return block(n)[0];}
inline int testKey(int n){return int(block(n)[1])-1;}

namespace actionDetail {
constexpr unsigned firstRun=8192-sizeof(actionRuns)/sizeof(actionRuns[0]);
inline int labelAt(const uint8_t* p,unsigned k){
 p+=5;
 for(;;){
  unsigned code=*p++;
  if(code<224)code=actionShort[code];
  else{
   code=((code-224)<<8)|*p++;
   if(code<firstRun){
    if(!k)return int(code);
    --k;continue;
   }
   code=actionRuns[code-firstRun];
  }
  unsigned size=(code>>11)+1;
  if(k<size)return size==1?int(code):actionFlat[(code&2047)+k];
  k-=size;
 }
}

__attribute__((always_inline)) inline unsigned field(const uint8_t* p,unsigned k,unsigned width){
 const unsigned bit=k*width;
 const unsigned word=p[bit>>3]|(unsigned(p[(bit+width-1)>>3])<<8);
 return (word>>(bit&7))&((1u<<width)-1);
}
inline Signal signalAt(const uint8_t* p,unsigned k){
 const unsigned n=p[0],flags=rd16(p+2);
 unsigned addr=flags&1023;
 const unsigned format=flags>>11;
 p+=5+p[4]+((flags>>10&1)<<8);
 unsigned cmd;
 if(format==8)cmd=p[k];
 else if(!format)cmd=rd16(p+2*k);
 else if(format<8)cmd=field(p,k,format);
 else if(format<=10){
  unsigned v=field(p,k,6);
  cmd=(v&31)|((v&32)<<1)|((format-9)<<7);
 }else if(format<=14){
  cmd=(*p+field(p+1,k,format-7))&255;
 }else if(format>=19&&format<=27){
  unsigned residual=format==19?0:field(p+3,k,format-19);
  cmd=(rd16(p)+k*p[2]+residual)&65535;
 }else if(format==31){

  const unsigned desc=*p++,cbits=1+(desc&15);
  unsigned w=cbits+1+(desc>>5);
  if(w>17)w=24;
  unsigned low=(desc&16)?*p++:0;
  const unsigned bit=k*w;
  const uint8_t* q=p+(bit>>3);
  unsigned packed=rd16(q)|(unsigned(q[2])<<16);
  unsigned v=(packed>>(bit&7))&((1u<<w)-1);
  unsigned slot=v>>cbits;
  cmd=v&((1u<<cbits)-1);
  if(desc&16)cmd=(cmd<<4)|low;
  if(slot)addr=rd16(p+((n*w+7)>>3)+2*(slot-1));
 }else{

  const unsigned cut=*p++,w=format<19?format-11:format-22;
  cmd=field(p,k,w);
  if(cmd>=cut){
   p+=(n*w+7)>>3;
   if(format<19)cmd=p[cmd-cut];
   else{p+=4*(cmd-cut);addr=rd16(p);cmd=rd16(p+2);}
  }
 }

 const uint8_t* ac=addressBook+5*addr;
 Protocol protocol=Protocol(ac[0]&127);
 if(ac[0]&128)cmd|=(cmd^255)<<8;
 uint32_t a=rd24(ac+1)|(uint32_t(ac[4])<<24);
 if(protocol==Raw)return {Raw,a&65535,cmd|(a&0xffff0000u)};
 return {protocol,a,cmd};
}
}
inline int labelID(int n,int k){
 const auto p=block(n);
 return unsigned(k)<p[0]?actionDetail::labelAt(p,k):0;
}
inline Signal signal(int n,int k){
 const auto p=block(n);
 if(unsigned(k)>=p[0])return {NEC,0,0};
 return actionDetail::signalAt(p,k);
}
inline Signal readKey(int n,int k,int& labelid){
 const auto p=block(n);
 if(unsigned(k)>=p[0]){labelid=0;return {NEC,0,0};}
 labelid=actionDetail::labelAt(p,k);
 return actionDetail::signalAt(p,k);
}
