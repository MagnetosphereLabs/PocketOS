#pragma once

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <cstddef>
#include <cstdio>

namespace wakeclock {
constexpr unsigned Capacity=24;
constexpr uint32_t Durations[]={5,10,15,30,60,120,300,600};
constexpr uint64_t MinuteUs=60000000ULL;
constexpr uint32_t Schema=0x414C4D31;
constexpr int MaxDelay=120;
struct Entry {
  uint16_t minute=420, day=0, last=0;
  uint8_t days=0, tone=2, length=5, enabled=1;
  char name[17]={};
  uint8_t reserved[5]={};
  bool valid() const {
    if(minute>=1440||days>127||tone>3||length>=sizeof(Durations)/sizeof(*Durations)||
       enabled>1||name[16]||day>32767||last>32767)return false;
    for(auto ch:name)if(ch && (ch<32||ch>126))return false;
    return true;
  }
};
static_assert(sizeof(Entry)==32,"Keep alarm data portable");
struct Saved {
  uint32_t schema=Schema, generation=0, count=0;
  Entry entries[Capacity]{};
  uint32_t sum=0;
  uint32_t check() const {
    uint32_t h=2166136261u;
    auto p=reinterpret_cast<const unsigned char*>(this);
    for(size_t i=0;i<offsetof(Saved,sum);++i)h=(h^p[i])*16777619u;
    return h;
  }
  bool valid() const {
    if(schema!=Schema||count>Capacity||check()!=sum)return false;
    for(unsigned i=0;i<count;i++)if(!entries[i].valid())return false;
    return true;
  }
};
static_assert(sizeof(Saved)==784,"Version alarm layout before modifying");
struct Alert {
  char label[17]={};
  uint8_t tone=0;
  uint32_t durationMs=0;
  uint32_t sources=0;
};
struct Book {
  Saved data;
  bool changed=false, trusted=false, fault=false, missed=false;
  int64_t wall=0;
  uint64_t monotonic=0;
  Alert queued{}, sounding{};

  uint64_t snoozeAt[Capacity]{};
  bool hasSnooze=false;
  static uint16_t today(int64_t local){return uint16_t(local/86400);}
  static uint16_t first(uint16_t minute,int64_t local){
    return uint16_t(today(local)+(minute*60<=local%86400));
  }
  static int64_t next(const Entry& e,int64_t local){
    if(!e.enabled)return 0;
    if(!e.days)return (e.day?e.day:first(e.minute,local))*86400LL+e.minute*60;

    for(int d=today(local),i=0;i<=7;++i,++d){
      int64_t when=d*86400LL+e.minute*60;
      if(e.last!=d&&when>=local&&(e.days&(1u<<((d+3)%7))))return when;
    }
    return 0;
  }
  bool store(unsigned index,Entry e){
    if(index>data.count||index>=Capacity||!e.valid())return false;
    const bool fresh=index==data.count;
    const auto& old=data.entries[index];
    const bool reset=fresh||old.minute!=e.minute||old.days!=e.days||old.enabled!=e.enabled;

    if(!reset){e.day=old.day;e.last=old.last;}
    else{
      e.day=(e.enabled&&!e.days&&trusted)?first(e.minute,wall):0;
      e.last=trusted&&e.minute==wall%86400/60?today(wall):0;
      snoozeAt[index]=0;
    }
    if(fresh)++data.count;
    data.entries[index]=e;
    changed=true;missed=false;
    return true;
  }
  void remove(unsigned i){
    if(i>=data.count)return;
    --data.count;
    for(unsigned j=i;j<data.count;++j){data.entries[j]=data.entries[j+1];snoozeAt[j]=snoozeAt[j+1];}
    data.entries[data.count]=Entry{};snoozeAt[data.count]=0;
    changed=true;
  }
  void enqueue(unsigned i){
    auto &e=data.entries[i];
    if(!queued.sources){
      std::snprintf(queued.label,sizeof queued.label,"%s",*e.name?e.name:"Alarm");
      queued.tone=e.tone;
    }else if(!(queued.sources&(1u<<i))){
      std::snprintf(queued.label,sizeof queued.label,"Alarms");
    }
    queued.sources|=1u<<i;
    queued.durationMs=std::max(queued.durationMs,Durations[e.length]*1000u);
  }
  void service(int64_t local,uint64_t elapsed){
    const bool synced=local>0;
    const bool advance=synced&&(local!=wall||changed);
    if(hasSnooze){
      hasSnooze=false;
      for(unsigned i=0;i<data.count;i++){
        if(!snoozeAt[i])continue;
        if(snoozeAt[i]<=elapsed){snoozeAt[i]=0;enqueue(i);}
        else hasSnooze=true;
      }
    }
    if(advance){

      bool running=trusted&&elapsed>=monotonic&&local>=wall;
      if(running){
        const int64_t skew=(local-wall)-int64_t((elapsed-monotonic)/1000000);
        running=skew>=-MaxDelay&&skew<=MaxDelay;
      }
      const int64_t from=running?std::max<int64_t>(wall,local-MaxDelay):local-local%60;
      for(unsigned i=0;i<data.count;++i){
        auto &e=data.entries[i];if(!e.enabled)continue;
        if(!e.days&&!e.day){e.day=first(e.minute,local);changed=true;continue;}
        const int64_t at=next(e,from);
        if(!at||at>local)continue;
        if(at>=from){
          enqueue(i);e.last=today(at);changed=true;
          snoozeAt[i]=0;
        }else missed=true;
        if(!e.days){e.enabled=0;changed=true;}
      }
    }

    if(local!=wall){wall=local;monotonic=elapsed;}
    trusted=synced;
  }
  bool pop(){
    if(!queued.sources)return false;
    sounding=queued;queued=Alert{};return true;
  }
  bool snooze(uint64_t elapsed){
    if(!sounding.sources)return false;
    for(unsigned i=0;i<data.count;++i)if(sounding.sources&(1u<<i))snoozeAt[i]=elapsed+5*MinuteUs;
    hasSnooze=true;sounding=Alert{};return true;
  }
  uint64_t until(int64_t local,uint32_t fraction,uint64_t elapsed) const {
    if(queued.sources)return 0;
    uint64_t result=UINT64_MAX;
    for(unsigned i=0;i<data.count;i++){
      if(snoozeAt[i])result=std::min(result,snoozeAt[i]>elapsed?snoozeAt[i]-elapsed:uint64_t(0));
      if(!local)continue;

      auto at=next(data.entries[i],trusted?std::min(local,wall):local);
      if(!at)continue;
      if(at<=local)return 0;
      result=std::min<uint64_t>(result,uint64_t(at-local)*1000000u-fraction);
    }
    return result;
  }
};
}
