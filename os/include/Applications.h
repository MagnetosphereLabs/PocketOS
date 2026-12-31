#pragma once
#include <stdint.h>
#include <cstring>
#include <algorithm>

namespace apps {
enum class Mode:uint8_t { Awake, Wake, Network };
struct Job {
 using Callback=void(*)(Job&,uint64_t,bool);
 uint16_t owner;
 Callback run;
 Job* next=nullptr;
 uint64_t due=0,period=0;
 Mode mode=Mode::Awake;
 bool armed=false;
};
class Scheduler {
 Job* queue[3]{};
 void insert(Job& job){
  Job** it=&queue[unsigned(job.mode)];
  while(*it&&(*it)->due<=job.due)it=&(*it)->next;
  job.next=*it;*it=&job;job.armed=true;
 }
 public:
 void cancel(Job& job){
  if(!job.armed)return;
  Job** it=&queue[unsigned(job.mode)];
  while(*it&&*it!=&job)it=&(*it)->next;
  if(*it)*it=job.next;
  job.next=nullptr;job.armed=false;
 }

 bool schedule(Job& j,uint64_t due,Mode mode=Mode::Awake,uint64_t repeat=0){
  if(!j.owner||!j.run||due==UINT64_MAX||unsigned(mode)>2)return false;
  if(repeat&&repeat<(mode==Mode::Network?60000000ull:mode==Mode::Wake?1000000ull:10000ull))return false;
  cancel(j);j.mode=mode;j.period=repeat;j.due=due;insert(j);return true;
 }
 uint64_t until(uint64_t now)const{
  uint64_t target=UINT64_MAX;
  for(unsigned i=1;i<=2;++i)if(queue[i])target=std::min(target,queue[i]->due);
  return target==UINT64_MAX?target:target>now?target-now:0;
 }
 bool any()const{return queue[0]||queue[1]||queue[2];}
 bool backgroundDue(uint64_t at)const{return until(at)==0;}

 bool dispatch(uint64_t now,bool awake,bool connected,bool reconnecting=false){
  Job* j=queue[1];

  Job* network=queue[2];
  if(network&&now>=network->due&&(!reconnecting||connected||now-network->due>=20000000)&&
     (!j||network->due<j->due))j=network;
  if(awake&&queue[0]&&(!j||queue[0]->due<j->due))j=queue[0];
  if(!j||j->due>now)return false;
  cancel(*j);
  if(j->period){
   uint64_t delta=j->period-(now-j->due)%j->period;
   if(delta<UINT64_MAX-now){j->due=now+delta;insert(*j);}
  }
  j->run(*j,now,connected);return true;
 }
};
enum class Priority:uint8_t { Info, Action, LowBattery, Alarm, Depletion };
inline Priority priority(bool reserve,bool alarm,bool low){
 return reserve?Priority::Depletion:alarm?Priority::Alarm:low?Priority::LowBattery:Priority::Info;
}

class Notices {
 struct Entry {char text[42];uint32_t at;uint16_t owner;Priority priority;};
 Entry items[6]{};
 unsigned count=0;
 public:
 static constexpr unsigned span=2340,ramp=180;
 void send(uint16_t id,Priority p,const char* s,uint32_t now){
  if(!s||!*s||p>Priority::Action)return;
  for(unsigned i=0;i<count;++i)if(items[i].owner==id&&items[i].priority==p){
   items[i].at=now;copy(items[i],s);return;
  }
  if(count==6){if(items[5].priority>p)return;--count;}
  unsigned i=count++;
  while(i&&items[i-1].priority<p){items[i]=items[i-1];--i;}
  auto& e=items[i];e.owner=id;e.priority=p;e.at=now;copy(e,s);
 }
 static void copy(Entry& e,const char* s){std::strncpy(e.text,s,41);e.text[41]=0;}
 static constexpr uint16_t communications=1024;
 bool pop(uint32_t now,char (&text)[42],bool game=false,bool* social=nullptr){
  for(unsigned i=0;i<count;){
   Entry e=items[i];
   bool visible=e.owner==communications;
   if(game&&!visible&&now-e.at<6000){++i;continue;}
   --count;
   for(unsigned j=i;j<count;++j)items[j]=items[j+1];
   if(now-e.at<6000){
    if(social)*social=visible;
    std::memcpy(text,e.text,sizeof text);return true;
   }
  }
  return false;
 }
};
}
