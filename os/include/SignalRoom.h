#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace signal94::room {
constexpr int sides=16, samples=48, bands=13, zones=3;
constexpr float deg=.0174532925199433f;
inline float turn(float a){return a-360.f*floorf((a+180.f)/360.f);}
struct Point {int16_t x=0,y=0;};
inline Point point(float x,float y){return {int16_t(lroundf(x)),int16_t(lroundf(y))};}
inline float range2(Point p,Point q){
 const float x=p.x-q.x,y=p.y-q.y;return x*x+y*y;
}
inline int64_t cross(Point a,Point b,Point p){
 return int64_t(b.x-a.x)*(p.y-a.y)-int64_t(b.y-a.y)*(p.x-a.x);
}
inline bool between(Point a,Point b,Point p){
 return !cross(a,b,p)&&p.x>=std::min(a.x,b.x)&&p.x<=std::max(a.x,b.x)
  &&p.y>=std::min(a.y,b.y)&&p.y<=std::max(a.y,b.y);
}
inline bool intersects(Point a,Point b,Point c,Point d,bool strict=false){
 auto opp=[](int64_t x,int64_t y){return (x>0&&y<0)||(x<0&&y>0);};
 return (opp(cross(a,b,c),cross(a,b,d))&&opp(cross(c,d,a),cross(c,d,b)))||
        (!strict&&(between(a,b,c)||between(a,b,d)||between(c,d,a)||between(c,d,b)));
}
struct Edge {
 int16_t yaw=0;
 uint16_t length=0;
 uint8_t steps=0;
 float cm(int stride)const{return length?length:steps*stride;}
};
enum Fit:uint8_t {Good, MoreSides, Range, LargeGap, Conflict, Crossed};
struct Outline {
 Point p[sides+1]{};
 Edge leg[sides]{};
 uint8_t n=0,stride=72;
 bool square=true,convex=false;
 uint16_t error=0;
 float area=0,perimeter=0;
 bool measured()const{
  for(int i=0;i<n;i++)if(!leg[i].length)return false;
  return n>0;
 }
 bool inside(Point a)const{
  bool yes=false;
  for(int i=0;i<n;i++){
   auto u=p[i],v=p[i+1];
   auto d=cross(u,v,a);
   if(!d&&between(u,v,a))return true;
   if((u.y>a.y)!=(v.y>a.y)&&(d>0)==(v.y>u.y))yes=!yes;
  }
  return yes;
 }
 bool visible(Point a,Point b)const{

  for(int i=0;i<n;i++)
   if(intersects(a,b,p[i],p[i+1],true))return false;
  Point last=a;
  for(int j=0;j<=n;j++){
   Point next=b;float d=range2(last,b);
   for(int i=0;i<n;i++){
    if(!between(last,b,p[i]))continue;
    auto q=range2(last,p[i]);
    if(q>0&&q<d){d=q;next=p[i];}
   }
   if(!inside(point((last.x+next.x)*.5f,(last.y+next.y)*.5f)))return false;
   if(next.x==b.x&&next.y==b.y)return true;
   last=next;
  }
  return false;
 }

 float distance(Point a,Point b)const{
  if(visible(a,b))return sqrtf(range2(a,b));
  float best[sides+2];bool done[sides+2]{};
  auto vertex=[&](int i){return i<n?p[i]:i==n?a:b;};
  std::fill_n(best,n+2,1.e8f);best[n]=0;
  for(int j=0;j<n+2;j++){
   int k=-1;
   for(int i=0;i<n+2;i++)if(!done[i]&&(k<0||best[i]<best[k]))k=i;
   if(k<0||k==n+1||best[k]>=1.e8f)break;
   done[k]=true;
   for(int i=0;i<n+2;i++)if(!done[i]){
    auto u=vertex(k),v=vertex(i);float d=best[k]+sqrtf(range2(u,v));
    bool adjacent=k<n&&i<n&&(std::abs(k-i)==1||std::abs(k-i)==n-1);
    if(d<best[i]&&(adjacent||visible(u,v)))best[i]=d;
   }
  }
  return best[n+1];
 }
 Fit trace(bool close){
  if(n>sides||stride<30||stride>140)return Range;
  if(close&&n<3)return MoreSides;
  struct Axis {float x,y,w,t;};
  Axis a[sides];
  float dx=0,dy=0,xx=0,yy=0,xy=0,sum=0;
  int weak[2]={},turnSum=0,signs=0;
  for(int i=0;i<n;i++){
   auto e=leg[i];float len=e.cm(stride);
   if(len<20||len>6000||sum+len>24000)return Range;
   if(square&&e.yaw%900)return Conflict;
   if(i||close){
    float diff=turn((e.yaw-leg[(i+n-1)%n].yaw)*.1f);

    if((diff!=0.f&&fabsf(diff)<15)||fabsf(diff)>165)return Conflict;
    turnSum+=int(lroundf(10*diff));signs|=diff<0?1:2;
   }
   float x=cosf(e.yaw*(.1f*deg)),y=sinf(e.yaw*(.1f*deg));
   if(!e.length)weak[fabsf(x)<.5f]++;

   float w=e.length?1.f:std::max(225.f,len*20.f);
   float t=(square||i==0)?0.f:len*len*.0025f;
   a[i]={x,y,w,t};
   xx+=w*x*x+t*y*y;yy+=w*y*y+t*x*x;xy+=(w-t)*x*y;
   dx+=len*x;dy+=len*y;sum+=len;
  }
  if(close&&std::abs(turnSum)!=3600)return Crossed;
  error=sum?uint16_t(lroundf(hypotf(dx,dy)*1000/sum)):0;
  const bool solve=square&&weak[0]==1&&weak[1]==1&&n>=4;
  if(close&&error>(solve?220:125))return LargeGap;
  float det=xx*yy-xy*xy;
  if(close&&det<.0001f)return Conflict;
  float u=close?(dx*yy-dy*xy)/det:0,v=close?(dy*xx-dx*xy)/det:0;
  float x=0,y=0;
  p[0]={};perimeter=0;
  for(int i=0;i<n;i++){
   const Axis& b=a[i];
   float l=leg[i].cm(stride),along=b.w*(b.x*u+b.y*v),across=b.t*(b.x*v-b.y*u);
   if(l-along<20||fabsf(along)>(leg[i].length?std::max(2.f,l*.008f):
       std::max(85.f,l*(solve?.65f:.38f)))||fabsf(across)>l*.17f)return Conflict;
   x+=(l-along)*b.x+across*b.y;y+=(l-along)*b.y-across*b.x;
   if(fabsf(x)>28000||fabsf(y)>28000)return Range;
   p[i+1]=point(x,y);perimeter+=hypotf(l-along,across);
  }
  if(!close)return Good;
  if(range2(p[0],p[n])>4)return Conflict;
  p[n]=p[0];
  int64_t twice=0;
  for(int i=0;i<n;i++){
   twice+=cross({},p[i],p[i+1]);
   for(int j=i+2;j<n;j++){
    if(!i&&j==n-1)continue;
    if(intersects(p[i],p[i+1],p[j],p[j+1]))return Crossed;
   }
  }
  convex=signs!=3;area=fabsf(float(twice))*.00005f;
  return area<.2f?Conflict:Good;
 }
};

struct Profile {
 uint8_t bytes[7]{};
 int quality()const{return bytes[6]>>4;}
 float band(int i)const{
  const int q=(bytes[i/2]>>(4*(i&1)))&15;
  return q*q*(1.f/16);
 }
 float level()const{
  float e=0;for(int k=0;k<bands;k++){float a=band(k);e+=a*a;}
  return sqrtf(e/bands);
 }
 void encode(int k,float db){
  int q=std::min(15,int(4*sqrtf(db)+.5f));
  bytes[k/2]|=uint8_t(q<<(4*(k&1)));
 }
};
struct Observation {
 Point position{};
 int8_t rssi=-128;
 uint8_t mad=0,count=0,edge=255,step=0;
 Profile csi{};
};
static_assert(sizeof(Observation)==16,"Room observation layout");
struct Anchor {Point p{};char name[12]{};};
struct Map {
 uint32_t version=0x534c0102,link=0;
 Outline path{};
 Observation sample[samples]{};
 Anchor zone[zones]{};
 Point receiver{};
 uint8_t count=0,labels=0;
 bool feet=false;
 uint8_t csiFmt=0;
 int profiles()const{
  int n=0;for(int j=0;j<count;j++)n+=sample[j].csi.quality()!=0;
  return n;
 }
 bool matches(uint32_t id,uint8_t fmt)const{return id&&link==id&&fmt&&csiFmt==fmt;}
 void project(){
  for(int i=0;i<count;i++){
   auto& q=sample[i];auto j=q.edge;
   if(j>=path.n)continue;
   float f=path.leg[j].steps?std::min(1.f,q.step/float(path.leg[j].steps)):1.f;
   auto a=path.p[j],b=path.p[j+1];
   q.position=point(a.x+f*(b.x-a.x),a.y+f*(b.y-a.y));
  }
 }
 bool valid(){
  if(version==0x534c0101){

   for(auto& q:sample){
    uint8_t old[16];std::memcpy(old,&q,sizeof old);
    q={q.position,int8_t(old[8]),old[9],old[10],old[11],old[12]};
   }
   version=0x534c0102;csiFmt=0;
  }
  if(version!=0x534c0102||csiFmt>7||csiFmt==4||csiFmt==5||count>samples||labels>zones||labels==1||
     path.trace(true)!=Good||(count&&!link))return false;
  for(int i=0;i<count;i++){
   auto& q=sample[i];
   if(q.csi.quality()&&(!csiFmt||q.csi.quality()<5))return false;
   if(q.rssi>=0||q.rssi==-128||!q.count||q.count>15)return false;
   if(q.edge==255){if(!path.inside(q.position))return false;}
   else if(q.edge>=path.n||q.step>path.leg[q.edge].steps)return false;
  }
  for(int j=0;j<labels;j++){
   auto& a=zone[j];if(!a.name[0]||a.name[11]||!path.inside(a.p))return false;
   for(char c:a.name)if(c&&(c<32||c>126))return false;
  }
  project();return !labels||path.inside(receiver);
 }

 uint8_t heat(Point p,bool variation,bool csi=false)const{
  if(!path.inside(p))return 0;
  float weights=0,sum=0;
  for(int j=0;j<count;j++){
   auto& m=sample[j];
   if(csi?!m.csi.quality():(variation&&m.count<7))continue;
   float d=range2(p,m.position);
   float r=m.edge==255?210.f:(path.leg[m.edge].length?148.f:105.f);
   if(d>=r*r||(!path.convex&&!path.visible(p,m.position)))continue;
   float k=1.f-d/(r*r);
   float w=k*k*std::min(3.f,sqrtf(float(csi?m.csi.quality():m.count)))/(d+225.f);
   sum+=w*(csi?m.csi.level():variation?int(m.mad):int(m.rssi));weights+=w;
  }
  if(!weights)return 0;
  float v=sum/weights;
  return 1+uint8_t(std::clamp((variation||csi)?42.f*v:4.23f*(v+90.f),0.f,254.f));
 }
};
static_assert(sizeof(Map)==1012,"Saved room size");

struct Window {
 uint32_t id=0,after=0,last=0,first=0,shape=0;
 uint32_t squares[bands]{};
 int16_t sums[bands]{};
 uint8_t n=0,fmt=0;
 void cut(uint32_t now){
  n=0;after=now;
  std::fill_n(squares,bands,0u);std::fill_n(sums,bands,0);
 }
 void feed(uint32_t ms,uint32_t link,uint8_t mode,const int8_t* input){
  if(!link||!mode||!input||(after&&int32_t(ms-after)<0))return;
  if(n&&(link!=id||mode!=fmt||ms-last>135))cut(ms);
  if(n&&ms==last)return;
  if(!n)first=ms;
  if(n==64){

   for(int k=0;k<bands;k++){sums[k]/=2;squares[k]/=2;}
   n=32;
  }
  last=after=ms;id=link;fmt=mode;++n;
  for(int k=0;k<bands;k++){
   int v=input[k];sums[k]+=v;squares[k]+=v*v;
  }
 }

 static unsigned code(float v){return v<-14?0:v<0?1:v<=14?2:3;}
 Profile take(uint32_t now,Map& m){
  Profile a{};shape=0;
  if(n>=5&&last-first>=140&&int32_t(now-last)>=-40&&int32_t(now-last)<=145&&id==m.link&&(!m.csiFmt||m.csiFmt==fmt)){
   m.csiFmt=fmt;
   a.bytes[6]=uint8_t(std::min(15,int(n))<<4);
   shape=1u<<31;
   for(int k=0;k<bands;k++){
    float mean=float(sums[k])/n;
    float var=std::max(0.f,float(squares[k])/n-mean*mean);
    a.encode(k,sqrtf(var)*.125f);
    shape|=code(mean)<<(k*2);
   }
  }
  cut(now);return a;
 }
};
template<typename T> inline T median(T* data,int n){

 std::sort(data,data+n);return data[n/2];
}
struct Dwell {
 int8_t data[9]{};
 int n=0;
 Observation finish(Point p){
  auto v=median(data,n);
  for(int i=0;i<n;i++)data[i]=int8_t(std::abs(int(data[i])-v));
  return {p,v,uint8_t(median(data,n)),uint8_t(n),255,0};
 }
};
struct Walker {
 uint32_t peak=0,last=0,start=0;
 float heading=0,high=0,base=1.f;
 uint8_t steps=0;

 void gap(){peak=0;base=1.f;}
 bool step(uint32_t now,float norm){
  if(!std::isfinite(norm)||norm<.42f||norm>1.7f){gap();return false;}
  const float a=norm-base;
  base+=.035f*std::clamp(a,-.07f,.07f);
  if(now-start<145||(last&&now-last<245)){peak=0;return false;}
  if(peak&&now-peak>410)peak=0;
  if(a>.052f&&(!peak||a>high)){high=a;peak=now;}
  if(!peak||a>-.033f||high-a<.113f||now-peak<45)return false;
  peak=0;
  if(steps>=80)return false;
  ++steps;last=now;return true;
 }
};
constexpr int passes=3, windows=6;
struct Vector {
 float v[bands]{};

 bool encode(const float* z){
  float sum=0;
  for(int i=0;i<bands;i++){
   if(!std::isfinite(z[i]))return false;

   v[i]=std::max(0.f,z[i]);sum+=v[i]*v[i];
  }
  if(!std::isfinite(sum)||sum<1.f)return false;
  float scale=sqrtf(bands/sum);
  for(auto& a:v)a*=scale;
  return true;
 }
};
struct Trial {
 uint8_t correct=0,wrong=0,missed=0,unclear=0;
};
struct Recognition {
 Vector learned[zones][passes*windows]{},center[zones]{},spread[zones]{};
 uint8_t learnedCount[zones]{},scores[zones]{};
 Trial result[zones+2]{};
 int votes[zones]{},activity=0,confirmed=-1,prior=-1,hits=0;

 void fit(int n){
  for(int j=0;j<n;j++)for(int k=0;k<bands;k++){
   float buf[passes*windows];
   int count=learnedCount[j];
   for(int i=0;i<count;i++)buf[i]=learned[j][i].v[k];
   float c=median(buf,count);
   center[j].v[k]=c;
   for(int i=0;i<count;i++)buf[i]=fabsf(buf[i]-c);
   spread[j].v[k]=std::clamp(1.4826f*median(buf,count),.19f,.5f);
  }
 }
 int predict(const Vector& sample,int n){
  float best=1e6f,second=1e6f;int winner=-1;
  for(int j=0;j<n;j++){
   float sum=0;
   for(int k=0;k<bands;k++){
    float a=(sample.v[k]-center[j].v[k])/spread[j].v[k];
    sum+=a*a;
   }
   float d=sqrtf(sum/bands);
   scores[j]=uint8_t(255.f/(1+.45f*d*d));
   if(d<best){second=best;best=d;winner=j;}
   else second=std::min(second,d);
  }
  return n>=2&&best<1.68f&&second-best>.65f&&second>1.32f*best?winner:-1;
 }
 void clear(){
  prior=confirmed=-1;hits=activity=0;
  for(int j=0;j<zones;j++)votes[j]=scores[j]=0;
 }
 int verdict(int n)const{
  if(activity<3)return -2;
  for(int i=0;i<n;i++)if(votes[i]>=4&&votes[i]*3>=activity*2)return i;
  return -1;
 }
 void score(int expected,int prediction,int n){
  auto& r=result[expected];
  if(expected==n){
   if(!activity)r.correct++;else r.wrong++;
  }else if(expected==n+1){
   if(prediction==-1)r.correct++;else if(prediction==-2)r.missed++;else r.wrong++;
  }else if(expected==prediction)r.correct++;
  else if(prediction==-2)r.missed++;
  else if(prediction==-1)r.unclear++;
  else r.wrong++;
 }
 bool passed(int n)const{
  for(int i=0;i<n+2;i++){
   auto& r=result[i];
   if(r.correct<(i<n?2:1)||r.missed||r.unclear||r.wrong)return false;
  }
  return true;
 }
};

struct History {
 enum : int8_t {Gap=-3,Silent=-2,Uncertain=-1};
 struct Reading {uint32_t ms;int8_t zone;uint8_t score[zones];};
 Reading ring[60]{};
 int count=0,next=0,offset=0;
 const Reading& ago(int back)const{return ring[(next+59-back)%60];}
 void add(uint32_t now,int label,const Recognition& m){
  auto& x=ring[next];x.ms=now;x.zone=int8_t(label);
  std::memcpy(x.score,m.scores,zones);
  if(offset)offset=std::min(offset+1,59);
  if(count<60)++count;
  next=(next+1)%60;
 }
 float metres[zones][zones]{};
 void layout(const Map& m){

  for(int j=0;j<m.labels;j++)for(int k=0;k<j;k++){
   float cm=m.path.distance(m.zone[j].p,m.zone[k].p);
   metres[j][k]=metres[k][j]=cm<1.e8f?cm*.01f:0;
  }
 }
 int track(Recognition& c,int candidate,const Map& m,uint32_t now)const{

  int needed=2;
  if(candidate>=0)for(int i=0;i<count;i++){
   auto& v=ago(i);
   if(v.zone==Gap||now-v.ms>8000)break;
   if(v.zone<0)continue;
   if(candidate!=v.zone){
    float path=metres[candidate][v.zone];
    float tolerance=(m.path.measured()?.04f:.20f)+.001f*m.path.error;
    float lower=path*(1.f-tolerance)-1.6f;
    float t=(now-v.ms)*.001f;
    if(lower>2.4f*t)needed=3;
    if(lower>4.f*t)needed=4;
   }
   break;
  }
  if(c.prior!=candidate||candidate<0)c.hits=0;
  c.prior=candidate;if(candidate>=0)c.hits=std::min(3,c.hits+1);
  return c.confirmed=c.hits>=needed?candidate:-1;
 }
};
#include "SignalField.h"
enum Page:uint8_t {
 Start, WalkGuide, Setup, Length, Width, Walk, Pivot, Count, Tape, Review, Cancel,
 MapMenu, Coverage, Variation, Pick, Sample, Inspect, ZoneGuide, LabelCount, Place, Name,
 Park, Timing, Wait, Quiet, Prompt, Record, Results, Live, Paused, Replay, Save, Load, Replace, Findings,
 RoomHome, QuickWalk, Summary, Resting, Listening, Watching, CsiField, Traverse
};
struct State {
 Map map{};
 Atlas atlas{};
 Field98 field{};
 Route98 route{};
 Monitor911 monitor{};
 Areas99 areas{};
 bool readyPending=false,canSave=false;
 bool archiving=false,queueSave=false,autoJob=false,partialLog=false;
 int8_t disk=0;
 Window window{};
 uint32_t times[samples-8]{},fingerprint[samples-8]{};
 bool autoWatch=false,pattern=false,resuming=false;
 int8_t receiverEdge=-1;
 Walker walk{};
 Dwell dwell{};
 Recognition model{};
 History history{};
 Point cursor{},tip{};
 Anchor draft[zones]{};
 uint8_t cache[18][29]{};
 int row=0,leg=0,slot=0,pass=0,index=0,total=0,separate=0,seen=0;
 int dbm=-128,selected=0,level=0;
 float turnPreview=0,prevYaw=0,manualTurn=0;
 uint32_t rotationAt=0;
 bool useYaw=false,hasTurn=false;
 uint8_t countEdit=1;
 uint32_t since=0,last=0,stable=0,link=0,serial=0,stamp=0,drops=0,press=0,
   started=0,display=0,paused=0,notice=0,drift=0;
 int8_t order[zones*2+2]{};
 uint8_t format=0,cacheLayer=0,quiet=0,check=0,received=0;
 bool walking=false,settled=false,ownZero=false,
    fitted=false,modified=false,csi=false,active=false,test=false,pending=false,
    hinted=false,havePose=false,verified=false;
 float poseX=0,poseY=0,poseZ=0,poseYaw=0;
 Page page=RoomHome,previous=Start;
 bool relative=false,fromSummary=false,quickMap=false;
 uint32_t disturbed=0;
 uint8_t retries=0;
 Fit fit=Good;
 char edit[12]{};
 const char* reason=nullptr;
 const char* toast=nullptr;
};
static_assert(sizeof(State)<=13600,"Room survey workspace");
}
