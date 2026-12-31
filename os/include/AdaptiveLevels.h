#pragma once
#include <algorithm>
#include <cstdint>
#include <cstdlib>

namespace levels912 {
constexpr int period=1440, settle=12, nearTime=40;
constexpr unsigned slots=24;
inline int offset(int a,int b){return (a-b+period+720)%period-720;}
inline int rounded(int delta,int n){return (delta+(delta<0?-n/2:n/2))/n;}
struct Point {
 uint16_t day,minute;
 uint8_t level,votes;
};
template<unsigned N>
struct Schedule {
 Point points[N]{};
 uint32_t last=0;
 uint8_t pending=0,choice=0;
 bool valid(int minimum)const{
  if(pending>1||choice>100||(pending&&(!last||choice<minimum))||last>36000000)return false;
  for(auto& p:points)if(p.votes&&(!p.day||p.day>25000||p.minute>=period||
      p.level<minimum||p.level>100||p.votes>8))return false;
  return true;
 }

 void fold(){
  if(!pending)return;
  pending=0;
  const int day=last/period,minute=last%period;
  int nearest=10000,weakest=10000;
  Point *match=nullptr,*replace=&points[0];
  for(auto& p:points){
   const int dt=offset(minute,p.minute);

   const int age=day-p.day+(minute-p.minute-dt)/period;
   const int dv=std::abs(int(choice)-p.level);
   if(p.votes&&((p.votes==1&&age>14)||age< -1))p.votes=0;
   const int strength=p.votes?int(p.votes)*32-std::clamp(age,0,180):-999;
   if(strength<weakest){weakest=strength;replace=&p;}
   if(!p.votes||std::abs(dt)>nearTime||dv>12||((p.level==0)!=(choice==0))||age<0)continue;
   int cost=std::abs(dt)+dv*2;
   if(cost<nearest){nearest=cost;match=&p;}
  }
  if(!match){*replace={uint16_t(day),uint16_t(minute),choice,1};return;}
  Point& p=*match;
  const int dt=offset(minute,p.minute);
  const int age=day-p.day+(minute-p.minute-dt)/period;
  if(!age)return;

  const int weight=std::min(3,int(p.votes)+1);
  const int centre=(int(p.minute)+rounded(dt,weight)+period)%period;
  p.day=uint16_t(day+(minute-centre-offset(minute,centre))/period);
  p.minute=uint16_t(centre);
  p.level=uint8_t(p.level+rounded(int(choice)-p.level,weight));
  if(p.votes<8)++p.votes;
  for(auto& old:points){
   if(&old==&p||!old.votes)continue;
   const int gap=std::abs(offset(centre,old.minute));

   if(gap<=nearTime||(gap<=110&&std::abs(int(old.level)-p.level)<=5&&
       ((old.level==0)==(p.level==0))&&day-old.day>=2))old.votes=0;
  }
 }
 void record(uint32_t at,uint8_t value){

  if(last&&at>last+nearTime)for(auto& p:points){
   if(p.votes!=2)continue;
   const uint32_t when=uint32_t(p.day)*period+p.minute;
   if(when>last+nearTime&&at>=when&&at-when<=nearTime)p.votes=0;
  }
  if(pending&&(at<last||at-last>settle))fold();
  last=at;choice=value;pending=1;
 }

 int target(uint32_t at,Point** proposal=nullptr){
  if(proposal)*proposal=nullptr;
  if(!at)return -1;
  if(last>at){
   if(last-at<=period)return -1;

   last=0;pending=0;
  }
  if(pending&&at-last>settle)fold();
  if(last&&at-last<30)return -1;
  const int minute=at%period,day=at/period;
  int elapsed=period,answer=-1,count=0;
  Point* trial=nullptr;
  int trialAge=nearTime+1;
  for(auto& p:points){

   if(!p.votes||day+1<p.day)continue;
   if(p.votes==1){

    const int dt=int(at)-int(p.day)*period-p.minute-period;
    if(p.level&&dt>=0&&dt<trialAge){trialAge=dt;trial=&p;}
    continue;
   }
   ++count;
   int lead=p.votes>=4?3:1;
   const int since=(minute-p.minute+period+lead)%period;
   if(since<elapsed){elapsed=since;answer=p.level;}
  }

  if(trial&&count)for(auto& p:points)
   if(p.votes>=2&&p.day<=day+1&&std::abs(offset(trial->minute,p.minute))<=nearTime){
    trial=nullptr;break;
   }
  const bool testing=trial&&elapsed>trialAge+nearTime;
  if(testing){
   elapsed=trialAge;answer=trial->level;
  }else if(!count||(count==1&&elapsed>=240))return -1;

  if(last&&at-last<=uint32_t(elapsed+nearTime))return -1;

  if(proposal&&testing)*proposal=trial;
  return answer;
 }
};
using Channel=Schedule<slots>;
struct Record {
 Channel channels[2]{};
 uint8_t version=1,on=1,muted=0,reserved=0;
 bool valid()const{return version==1&&on<=1&&muted<=1&&!reserved&&
                     channels[0].valid(1)&&channels[1].valid(0);}
};
static_assert(sizeof(Record)==308,"Private settings format");

struct Saved {
 Record core{};
 Schedule<8> alerts[2]{};
 uint8_t chosen[2]{70,70},version=2,muted=0;

 void split(uint8_t level){
  chosen[0]=chosen[1]=level;
  muted=core.muted?3:0;
  auto& initial=alerts[0];
  const Channel& old=core.channels[1];
  initial.last=old.last;initial.choice=old.choice;initial.pending=old.pending;
  auto weaker=[](const Point& a,const Point& b){
   return a.votes==b.votes?a.day<b.day:a.votes<b.votes;
  };
  for(auto& p:old.points)if(p.votes){
   Point* weakest=initial.points;
   for(auto& q:initial.points)if(weaker(q,*weakest))weakest=&q;
   if(weaker(*weakest,p))*weakest=p;
  }
  alerts[1]=initial;
 }
 bool valid()const{
  return version==2&&muted<=3&&chosen[0]<=100&&chosen[1]<=100&&core.valid()&&
         alerts[0].valid(0)&&alerts[1].valid(0);
 }
};
static_assert(sizeof(Saved)==424,"Private settings format");
}
