#pragma once
#include <stdint.h>
#include <math.h>
#include <string.h>

namespace signal94 {
struct DSP {

 int8_t tone[52], reference[52];
 uint32_t frames, serial;
 uint8_t progress, checked, checkHits, checkScores, slots, holes;
 bool valid, ready, qualified, unstable, active, missingPlusOne;
 float fast, slow, score;
 float feature[13], normalized[13];

 static constexpr uint8_t quickLearn=8, quickCheck=4;
 static constexpr uint8_t roomLearn=18, roomCheck=8;
 void reset(bool quick=false){ memset(this,0,sizeof *this); mode=quick?Quick:Full; }
 void resetRoom(){ reset(); mode=Room; }
 void calibrate(){ reset(); }

 void gap(){
  started=false;
  clearWindow();
  clearResult();
  slots=0;
  holes=25;
 }

 void tick(uint32_t now){
  if(!started)return;
  const uint32_t elapsed=now-origin;
  if(elapsed<1000 || elapsed>=0x80000000u)return;
  const uint32_t seconds=elapsed/1000;
  origin+=1000*seconds;
  serial+=seconds;
  if(seconds==1)finish();
  else{
   clearResult();
   slots=0;
   holes=25;
  }
  clearWindow();
 }

 bool push(uint32_t ms,const int8_t* iq,bool firstWordInvalid=false,bool secondaryChannelPresent=false){
  tick(ms);
  if(!iq)return false;
  if(!started){ started=true; origin=ms; }
  const uint32_t dt=ms-origin;
  if(dt>=1000 || (occupied && dt<last))return false;
  const unsigned slot=dt/40;
  const uint32_t bit=uint32_t(1)<<slot;
  if(occupied&bit)return false;
  const bool omit=firstWordInvalid && !secondaryChannelPresent;
  if(!capture(iq,secondaryChannelPresent,omit,slot))return false;
  missingPlusOne=omit;
  occupied|=bit;
  last=uint16_t(dt);
  ++frames;
  if(!progress && frames==1)memcpy(reference,tone,sizeof tone);
  return true;
 }

 const int8_t* latestBands()const{
  return occupied?work[last/40]:nullptr;
 }

 float baselineDb(int k)const{return center[k+2];}
 float noiseDb(int k)const{return spread[k+2];}

 float fastLimit()const{return center[0]+3.5f*spread[0];}
 float slowLimit()const{return center[1]+2.f*spread[1];}
 float excessDb(int k)const{return larger(0.f,feature[k]-center[k+2]);}
private:
 uint32_t origin, occupied;
 uint16_t last;
 uint8_t votes;
 bool started;
 int8_t work[25][13];
 enum Reference : uint8_t {Full,Quick,Room};
 Reference mode;
 int16_t toneSum[52];
 uint8_t plusOneCount;

 int8_t quietTone[52][30];
 uint8_t quietBand[13][30];
 float quietFast[30], quietSlow[30];
 float center[15], spread[15];

 static int8_t quantize(float db){
  const float scaled=db*8;
  return scaled>=127 ? 127 : scaled<=-127 ? -127 : int8_t(lrintf(scaled));
 }
 static float larger(float a,float b){ return a>b?a:b; }
 static void insert(float *x,int n,float v){
  while(n && x[n-1]>v){ x[n]=x[n-1]; --n; }
  x[n]=v;
 }
 static float median(const float *x,int n){
  return 0.5f*(x[(n-1)/2]+x[n/2]);
 }
 static void statistics(const float *x,int count,float &m,float &scale){
  float temp[30];
  for(int j=0;j<count;++j)insert(temp,j,x[j]);
  m=median(temp,count);
  for(int j=0;j<count;++j)insert(temp,j,fabsf(x[j]-m));
  scale=larger(0.04f,larger(0.12f*m,1.4826f*median(temp,count)));
 }
 void clearWindow(){
  occupied=0;
  plusOneCount=0;
  memset(toneSum,0,sizeof toneSum);
 }
 void clearResult(){
  valid=active=false;
  votes=0;
  fast=slow=score=0;
  memset(feature,0,sizeof feature);
  memset(normalized,0,sizeof normalized);
 }

 bool capture(const int8_t *iq,bool shifted,bool omit,unsigned slot){
  float power[52], band[13];
  int populated=0;
  for(int i=0;i<52;++i){
   if(i==26 && omit){ power[i]=0; continue; }
   const int k=i<26?i-26:i-25;
   const int p=((k+(shifted?32:64))&63)*2;
   const int a=iq[p], b=iq[p+1];
   const int q=a*a+b*b;
   populated+=q!=0;
   power[i]=10.0f*log10f(1.0f+q);
  }
  if(populated<13)return false;
  float mean=0;
  for(int j=0;j<13;++j){
   const float *p=power+j*4;
   band[j]=(p[0]+p[1]+p[2]+p[3])/(j==6 && omit?3.0f:4.0f);
   mean+=band[j];
  }
  mean/=13;
  for(int j=0;j<13;++j)work[slot][j]=quantize(band[j]-mean);

  if(omit)power[26]=band[6]; else ++plusOneCount;
  for(int i=0;i<52;++i){
   tone[i]=quantize(power[i]-mean);
   if((!ready || (mode==Room && checked<roomCheck)) && !(i==26 && omit))toneSum[i]+=tone[i];
  }
  return true;
 }

 void measures(){
  float diffs[20];
  int count=0;
  for(int i=5;i<25;++i){
   if(!(occupied&(1u<<i)) || !(occupied&(1u<<(i-5))))continue;
   int total=0;
   for(int j=0;j<13;++j){
    const int d=work[i][j]-work[i-5][j];
    total+=d<0?-d:d;
   }
   insert(diffs,count++,float(total));
  }

  fast=median(diffs,count)/(13*8);
  float sum=0;
  for(int j=0;j<13;++j){
   float avg[5],mean=0;
   for(int chunk=0;chunk<5;++chunk){
    int x=0,n=0;
    for(int i=5*chunk;i<5*chunk+5;++i){
     if(occupied&(1u<<i)){ x+=work[i][j]; ++n; }
    }

    avg[chunk]=float(x)/(n*8);
    mean+=avg[chunk];
   }
   mean*=0.2f;
   float variance=0;
   for(const float v:avg)variance+=(v-mean)*(v-mean);
   variance*=0.2f;
   sum+=variance;
   feature[j]=sqrtf(variance);
  }
  slow=sqrtf(sum/13);
 }

 void learn(){
  for(int i=0;i<52;++i){
   const int n=i==26?plusOneCount:slots;
   const int8_t v=n?quantize(float(toneSum[i])/(8*n)):tone[i];
   int8_t *row=quietTone[i];
   int at=progress;
   while(at && row[at-1]>v){ row[at]=row[at-1]; --at; }
   row[at]=v;
   reference[i]=int8_t((int(row[progress/2])+row[(progress+1)/2])/2);
  }
  quietFast[progress]=fast;
  quietSlow[progress]=slow;
  for(int j=0;j<13;++j){
   const float q=feature[j]*32;
   quietBand[j][progress]=q>=255?255:uint8_t(q+0.5f);
  }
  if(++progress!=(mode==Quick?quickLearn:mode==Room?roomLearn:30))return;
  statistics(quietFast,progress,center[0],spread[0]);
  statistics(quietSlow,progress,center[1],spread[1]);
  for(int j=0;j<13;++j){
   float v[30];
   for(int i=0;i<progress;++i)v[i]=quietBand[j][i]/32.0f;
   statistics(v,progress,center[j+2],spread[j+2]);
  }

  if(mode==Quick){spread[0]*=1.25f;spread[1]*=1.25f;}
  ready=true;
 }

 bool roomShift()const{
  unsigned moved=0;
  for(int i=0;i<52;++i){
   const int n=i==26?plusOneCount:slots;
   if(n<10)continue;
   const auto* q=quietTone[i];
   const int iqr=q[roomLearn-1-roomLearn/4]-q[roomLearn/4];

   const int limit=n*(5*iqr>20?5*iqr:20);
   const int delta=2*(toneSum[i]-n*reference[i]);
   if((delta>limit || delta< -limit) && ++moved>=10)return true;
  }
  return false;
 }

 void finish(){
  slots=holes=0;
  uint8_t gapLength=0;
  for(int i=0;i<25;++i){
   if(occupied&(1u<<i)){ ++slots; gapLength=0; }
   else if(++gapLength>holes)holes=gapLength;
  }
  if(slots<20 || holes>3){ clearResult(); return; }
  valid=true;
  measures();
  if(!ready){ learn(); return; }
  for(int j=0;j<13;++j)normalized[j]=(feature[j]-center[j+2])/spread[j+2];
  score=larger((fast-center[0])/(3.5f*spread[0]),(slow-center[1])/(2*spread[1]));
  votes=((votes<<1)|(score>1))&7;
  active=(votes&(votes-1))!=0;
  const uint8_t required=mode==Quick?quickCheck:mode==Room?roomCheck:30;
  if(checked<required){
   ++checked;

   checkScores+=score>1 || (mode!=Full &&
    (center[0]-fast>3.5f*spread[0] || center[1]-slow>2.f*spread[1])) ||
    (mode==Room && roomShift());
   checkHits+=active;
   if(checked==required){

    unstable=mode==Room ? checkScores>=3 : mode==Quick ? checkScores>=2 :
                     checkHits>=2 || (checkHits && checkScores>=4) || checkScores>=6;
    qualified=!unstable;
   }
  }
 }
};
static_assert(sizeof(DSP)<=3200,"Signal Lab DSP RAM budget");
}
