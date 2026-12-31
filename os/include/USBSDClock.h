#pragma once
#include <atomic>
#include <stdint.h>

namespace storage {

class USBSDClock {
    static constexpr int rates[]={4000000,5000000,10000000,16000000,20000000};
    static constexpr unsigned top=sizeof(rates)/sizeof(*rates)-1;
    std::atomic<int> limit{0};
    uint32_t since=0;
    uint8_t level=0,ceiling=0,clean=0;
    uint8_t failures[top+1]{};
    bool singles=false,readSingles=false;
    void enter(unsigned index,uint32_t now){
        level=index;clean=0;since=now;
        limit.store(rates[index]);
    }
    void penalize(unsigned index){
        if(failures[index]<5)++failures[index];
    }
public:
    void start(int mountedMHz,uint32_t now){
        ceiling=0;
        while(ceiling<top && rates[ceiling+1]<=mountedMHz*1000000)++ceiling;
        for(auto &n:failures)n=0;
        singles=readSingles=false;
        enter(ceiling>2?2:ceiling,now);
    }
    void stop(){limit.store(0);}
    int cap()const{return limit.load();}
    bool singleWrites()const{return singles;}
    void noBurst(){singles=true;}
    bool singleReads()const{return readSingles;}
    void noReadBurst(){readSingles=true;}
    void down(uint32_t now){
        if(!cap())return;
        penalize(level);
        enter(level?level-1:0,now);
    }

    int progress(uint32_t now){
        if(!cap())return 0;
        const uint32_t age=now-since;
        if(failures[level]&&age>=30000 && clean>=32)failures[level]=0;
        if(clean<32)++clean;
        if(clean<32||level>=ceiling)return 0;
        const unsigned strikes=failures[level+1];
        if(strikes && age<(2000u<<(strikes-1)))return 0;
        return rates[level+1];
    }

    void trial(int result,uint32_t now){
        if(level>=ceiling)return;
        if(result>0)enter(level+1,now);
        else if(!result)ceiling=level;
        else{penalize(level+1);clean=0;since=now;}
    }
};
}
