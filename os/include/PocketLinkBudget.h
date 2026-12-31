#pragma once
#include <atomic>
#include <stdint.h>
#include <algorithm>

namespace PocketScheduler {

struct LinkBudget {
 std::atomic<uint32_t> front{0},back{0};
 void publish(unsigned pressure){front.store(pressure>3?3:pressure,std::memory_order_relaxed);}
 unsigned demand()const{return front.load(std::memory_order_relaxed);}
 void signal(unsigned activity){back.store(activity,std::memory_order_relaxed);}
 unsigned remote()const{return back.load(std::memory_order_relaxed);}
};
inline LinkBudget linkBudget;

class RadioHandoff {
 enum : uint32_t {Open,Hold,Request,Granted};
 std::atomic<uint32_t> stage{Open};
public:
 bool held()const{return stage.load()!=Open;}
 bool requested()const{return stage.load()==Request;}
 void start(){stage.store(Hold);}
 void release(){stage.store(Open);}
 void ask(){uint32_t state=Hold;stage.compare_exchange_strong(state,Request);}
 bool grant(uint32_t now,uint32_t last,bool interactive,bool transactions,bool queued){
  if(interactive||transactions||queued||uint32_t(now-last)<400)return false;
  uint32_t state=Request;
  return stage.compare_exchange_strong(state,Granted);
 }
};
inline RadioHandoff radioHandoff;

struct LinkInbox {
 unsigned count,us;
 LinkInbox(unsigned demand,unsigned remote,bool moving){
  auto load=std::max(demand,unsigned(moving));
  if(remote==3)count=4;
  else if(load>=2||(moving&&remote!=2))count=1;
  else count=load?2:4;
  us=remote==3?2000u:load?650u:remote==2?1800u:1400u;
 }
 bool next(unsigned n,uint32_t elapsed)const{return n<count&&(!n||elapsed<us);}
};

struct LinkFlow {
 uint32_t began=0,last=0;
 uint16_t gap8=0,jitter8=0;
 uint8_t burst=0;
 bool observed=false;
 void start(uint32_t now){last=now;gap8=jitter8=0;observed=false;}
 void reply(uint32_t now){

  int x=int(std::min(250u,now-last))*8;
  last=now;
  if(!observed){gap8=x;observed=true;return;}
  int delta=x-int(gap8);
  gap8+=delta/4;
  jitter8+=((delta<0?-delta:delta)-int(jitter8))/4;
 }

 unsigned window(unsigned ceiling,unsigned demand,bool call)const{
  if(call)return 1;
  if(!demand||!observed||gap8+jitter8>=64)return ceiling;
  return std::min(ceiling,demand==1?7u:demand==2?5u:3u);
 }
 unsigned refill(bool upload,unsigned demand,bool call)const{
  if(call)return 1;
  if(!demand)return upload?4u:10u;
  if(upload)return demand==1?2u:1u;
  return demand==1?6u:demand==2?4u:2u;
 }

 bool rest(uint32_t now,bool worked,bool immediate,unsigned pressure,unsigned pending){
  if(!worked||immediate){burst=0;return false;}
  if(!burst)began=now;
  ++burst;
  const unsigned frames=pending>=6?2u:pressure>=2?2u:pressure?4u:8u;
  const unsigned ms=pressure>=2?2u:pressure?4u:6u;
  if(burst<frames&&now-began<ms)return false;
  burst=0;
  return true;
 }
};
}
