#pragma once
#include <cstdint>
#include <cstring>
#include <algorithm>

namespace cardqr {
constexpr int limit=271;
struct Code {
 uint8_t side;
 uint8_t modules[(57*57+7)/8];
};
struct Encoder {
 uint8_t reserved[sizeof(Code::modules)], data[274], stream[346];
 uint8_t divisor[30], parity[4][30];
 int side;
 static uint8_t times(uint8_t a,uint8_t b){
  uint8_t product=0;
  while(b){
   if(b&1)product^=a;
   a=uint8_t((a<<1)^((a&128)?0x11d:0));b>>=1;
  }
  return product;
 }
 void encode(const char* msg,int n,int ver,int total,int ecc,int blocks){

  int p=0;
  data[p++]=uint8_t(0x40|(ver<10?n>>4:0));
  if(ver==10)data[p++]=uint8_t(n>>4);
  uint8_t lo=uint8_t(n<<4);
  for(int i=0;i<n;i++){
   uint8_t c=uint8_t(msg[i]);
   data[p++]=lo|(c>>4);lo=uint8_t(c<<4);
  }
  data[p++]=lo;
  const int words=total-ecc*blocks;
  for(uint8_t pad=236;p<words;pad^=253)data[p++]=pad;

  memset(divisor,0,ecc);
  divisor[ecc-1]=1;
  uint8_t root=1;
  for(int k=0;k<ecc;k++){
   for(int i=0;i<ecc;i++)
    divisor[i]=times(divisor[i],root)^(i+1<ecc?divisor[i+1]:0);
   root=times(root,2);
  }
  const int small=words/blocks,split=blocks-words%blocks;
  memset(parity,0,sizeof parity);
  p=0;
  for(int b=0;b<blocks;b++){
   uint8_t* out=parity[b];
   for(int j=0;j<small+int(b>=split);j++){
    const uint8_t d=data[p++],f=d^out[0];
    stream[j*blocks+b-(j==small?split:0)]=d;
    for(int k=0;k<ecc;k++)out[k]=times(divisor[k],f)^(k+1<ecc?out[k+1]:0);
   }
   for(int i=0;i<ecc;i++)stream[words+i*blocks+b]=out[i];
  }
 }
 static bool moduleBit(const uint8_t* a,int pos){return (a[pos>>3]>>(pos&7))&1;}
 static void set(uint8_t* a,int pos,bool val){
  const uint8_t mask=uint8_t(1u<<(pos&7));
  if(val)a[pos>>3]|=mask;
  else a[pos>>3]&=uint8_t(~mask);
 }
 void fixed(Code& out,int x,int y,bool ink){
  if(x<0||x>=side||y<0||y>=side)return;
  set(reserved,x+y*side,true);set(out.modules,x+y*side,ink);
 }
 void bullseye(Code& out,int x,int y,bool finder){
  const int r=finder?4:2;
  for(int b=-r;b<=r;b++)for(int a=-r;a<=r;a++){
   const int d=std::max(a<0?-a:a,b<0?-b:b);
   fixed(out,x+a,y+b,finder?(d!=2&&d!=4):d!=1);
  }
 }
 void format(Code& out,int mask){
  const int info=8+mask;
  int check=info;
  for(int i=0;i<10;i++)check=(check<<1)^((check&512)?0x537:0);
  const int code=((info<<10)|check)^0x5412;
  for(int k=0;k<15;k++){
   const bool ink=(code>>k)&1;
   if(k<8)fixed(out,8,k<6?k:k+1,ink);
   else fixed(out,k==8?7:14-k,8,ink);
   if(k<8)fixed(out,side-1-k,8,ink);
   else fixed(out,8,side+k-15,ink);
  }
  fixed(out,8,side-8,true);
 }
 void markers(Code& out,int v){
  memset(reserved,0,sizeof reserved);
  for(int i=0;i<side;i++){
   fixed(out,6,i,!(i&1));fixed(out,i,6,!(i&1));
  }
  bullseye(out,3,3,true);bullseye(out,3,side-4,true);bullseye(out,side-4,3,true);
  if(v>=2){
   const int centers[]={6,side/2,side-7};
   for(int row=0;row<3;row++)for(int col=0;col<3;col++){
    if(v<7&&(row==1||col==1))continue;
    if((row==0&&col!=1)||(col==0&&row==2))continue;
    bullseye(out,centers[col],centers[row],false);
   }
  }
  if(v>=7){
   int code=v;
   for(int i=0;i<12;i++)code=(code<<1)^((code&2048)?0x1f25:0);
   code|=v<<12;
   for(int i=0;i<18;i++){
    int a=side-11+i%3,b=i/3;
    fixed(out,a,b,(code>>i)&1);fixed(out,b,a,(code>>i)&1);
   }
  }
  format(out,0);
 }
 static bool invert(int mask,int x,int y){
  int p=x*y;
  switch(mask){
   case 0:return !((x+y)&1);
   case 1:return !(y&1);
   case 2:return x%3==0;
   case 3:return (x+y)%3==0;
   case 4:return !((x/3+y/2)&1);
   case 5:return (p&1)+p%3==0;
   case 6:return !(((p&1)+p%3)&1);
   default:return !(((x+y)+p%3)&1);
  }
 }
 void apply(Code& out,int mask){
  for(int j=0,y=0;y<side;y++)for(int x=0;x<side;x++,j++)
    if(!moduleBit(reserved,j)&&invert(mask,x,y))out.modules[j>>3]^=uint8_t(1u<<(j&7));
 }
 int cost(const Code& out) const{
  int score=0,dark=0;
  const auto a=out.modules;
  for(int i=0;i<side;i++)for(int trans=0;trans<2;trans++){
   int run=0,prev=-1,window=0;
   for(int k=0;k<side;k++){
    int p=trans?k*side+i:i*side+k;
    int ink=moduleBit(a,p);
    if(!trans){
     dark+=ink;
     if(i&&k&&ink==moduleBit(a,p-1)&&ink==moduleBit(a,p-side)&&ink==moduleBit(a,p-side-1))score+=3;
    }
    run=ink==prev?run+1:1;prev=ink;
    score+=run==5?3:run>5;
    window=((window<<1)|ink)&2047;
    if(k>=10&&(window==0x5d0||window==0x05d))score+=40;
   }
  }
  int skew=dark*20-side*side*10;
  return score+10*((skew<0?-skew:skew)/(side*side));
 }
 bool make(Code& out,const char* msg,int n){
  if(!msg||n<0||n>limit)return false;
  constexpr int total[]={0,26,44,70,100,134,172,196,242,292,346};
  constexpr int ecc[]={0,7,10,15,20,26,18,20,24,30,18};
  constexpr int blocks[]={0,1,1,1,1,1,2,2,2,2,4};
  int v=1;
  while(v<10&&n+2>total[v]-ecc[v]*blocks[v])v++;
  encode(msg,n,v,total[v],ecc[v],blocks[v]);
  side=out.side=17+4*v;
  memset(out.modules,0,sizeof out.modules);markers(out,v);
  int p=0;
  bool up=true;
  for(int right=side-1;right>0;right-=2,up=!up){
   if(right==6)--right;
   for(int i=0;i<side;i++){
    int y=up?side-1-i:i;
    for(int x=right;x>=right-1;x--){
     int j=y*side+x;
     if(moduleBit(reserved,j))continue;
     if(p<total[v]*8)set(out.modules,j,(stream[p>>3]>>(7-(p&7)))&1);
     p++;
    }
   }
  }
  if(p<total[v]*8||p>=total[v]*8+8)return false;
  int best=0,lowest=100000;
  for(int mask=0;mask<8;mask++){
   apply(out,mask);format(out,mask);
   int rating=cost(out);
   if(rating<lowest){lowest=rating;best=mask;}
   apply(out,mask);
  }
  apply(out,best);format(out,best);
  return true;
 }
};
}
