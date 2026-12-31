#pragma once

inline const uint8_t* pulseReference(const uint8_t*& p,const uint8_t* end){
 if(p>=end)return nullptr;
 const unsigned position=unsigned(p-pulses);
 const unsigned first=*p++;
 unsigned distance=first;
 if(first==255){
  if(end-p<3)return nullptr;
  const unsigned target=rd24(p);
  p+=3;
  return target<position?pulses+target:nullptr;
 }
 if(first>=128){
  if(p>=end)return nullptr;
  distance=((first-128)<<8)|*p++;
 }
 return distance&&distance<=position?pulses+position-distance:nullptr;
}

template<class Sink> inline int rawEach(uint32_t offset,int capacity,Sink emit){
 if(offset+2ull>sizeof(pulses))return 0;
 const uint8_t* p=pulses+offset;
 const uint8_t* const end=pulses+sizeof(pulses);
 const int n=1+*p++;
 const unsigned flags=*p++,colors=1+(flags&15);
 if(n>capacity||(flags&128))return 0;
 int period=n;
 if(flags&64){
  if(p==end)return 0;
  period=*p++;
  if(!period||period>=n)return 0;
 }
 const uint8_t* q=(flags&16)?pulseReference(p,end):p;
 if(!q)return 0;
 uint32_t times[16],value=0;
 for(unsigned i=0;i<colors;++i){
  if(q>=end)return 0;
  const unsigned code=*q++;
  if(code<128){
   if(code>=sizeof(pulseDelta)/sizeof(*pulseDelta))return 0;
   value+=pulseDelta[code];
  }else if(code<250){
   if(q>=end)return 0;
   value+=((code-128)<<8)|*q++;
  }else{
   if(end-q<2)return 0;
   value+=((code-250)<<16)|rd16(q);q+=2;
  }
  if(!value||value>350000)return 0;
  times[i]=value;
 }
 if(!(flags&16))p=q;
 const uint8_t* const start=(flags&32)?pulseReference(p,end):p;
 if(!start)return 0;
 int i=0;
 while(i<n){
  q=start;
  const int limit=i+period<n?i+period:n;
  while(i<limit){
   if(q>=end)return 0;
   const unsigned token=*q++;
   if(token+1>=sizeof(pulseStart)/sizeof(*pulseStart))return 0;
   unsigned j=pulseStart[token],stop=pulseStart[token+1];

   if(int(stop-j)>limit-i)stop=j+unsigned(limit-i);
   while(j<stop){
    const unsigned ix=pulseSymbols[j++];
    if(ix>=colors)return 0;
    emit(i++,n,times[ix]);
   }
  }
 }
 return n;
}

inline int raw(uint32_t offset,uint32_t* us,int capacity){
 if(!us)return 0;
 return rawEach(offset,capacity,[us](int i,int,uint32_t t){us[i]=t;});
}
