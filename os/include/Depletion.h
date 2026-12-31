#pragma once
#include <stdint.h>
#include <stddef.h>

namespace critical {

constexpr int Empty=3400, Collapse=3200, Resume=3600;
constexpr int FinalWarning=(Empty+Resume)/2;
constexpr int ChargeRise=30, AllowedDip=12;
static_assert(Collapse<Empty && Empty<FinalWarning && FinalWarning<Resume);
constexpr uint32_t FreshMs=800, StaleMs=6200;
inline bool valid(int mv){return mv>=2300 && mv<=4550;}
struct Guard {
    unsigned count=0;
    uint32_t last=0;
    bool sample(uint32_t now,int mv){
        if(!valid(mv)||mv>Empty){count=0;return false;}
        if(mv<=Collapse){count=3;last=now;return true;}
        const uint32_t age=now-last;
        if(count&&age<FreshMs)return false;
        if(age>StaleMs)count=0;
        last=now;
        if(count<3)++count;
        return count==3;
    }
};

struct Journal {
    uint32_t magic;
    int64_t since,deadline;
    int64_t snooze[24];
    uint32_t failures;
    int32_t floorMv,priorMv;
    uint32_t high;
    uint8_t missed,armed,watchdog,pendingUpdate;
    uint32_t sum;
    uint32_t digest()const{
        auto p=reinterpret_cast<const uint8_t*>(this);
        uint32_t h=2166136261u;
        for(unsigned i=0;i<offsetof(Journal,sum);++i)h=(h^p[i])*16777619u;
        return h;
    }
    void seal(){magic=0x04424302;sum=digest();}
    bool intact()const{return magic==0x04424302 && digest()==sum;}

    bool measured(int mv,bool timed){
        if(!valid(mv)){high=0;return false;}
        if(!floorMv||mv<floorMv)floorMv=mv;
        if(mv<Resume||mv+AllowedDip<priorMv)high=0;
        if(timed&&mv>=Resume&&high<3)++high;
        priorMv=mv;
        return high>=3;
    }
};
static_assert(sizeof(Journal)<=256);
inline bool resume(bool three,bool host,bool rose,int floor,int a,int b,int c){
    if(!three||!valid(a)||!valid(b)||!valid(c)||a<Resume||b<Resume||c<Resume)return false;
    if(b+AllowedDip<a||c+AllowedDip<b||c+16<a)return false;

    return host||rose||(valid(floor)&&c>=floor+ChargeRise);
}
}
