#pragma once

#include <atomic>
#include <stdint.h>
#define POCKET_SHARED_IO 1
namespace storage04 {
enum Kind { Note, Shell, FlashUsage, SDUsage, Contacts, Comms, Count };
using Job=void(*)(void*);
struct Queue {
    std::atomic<Job> slots[Count]{};
    enum Phase:uint32_t {Open,Requested,Closing,Closed};
    std::atomic<Phase> phase{Open};
    std::atomic<unsigned> producers{0};
    bool post(Kind k,Job job){
        if(!job || unsigned(k)>=Count)return false;
        ++producers;
        Job none=nullptr;
        bool accepted=phase.load()<Closing &&
                 (slots[k].compare_exchange_strong(none,job)||none==job);
        --producers;
        return accepted;
    }
    bool take(Kind k){
        auto job=slots[k].exchange(nullptr);
        if(!job)return false;
        job(nullptr);
        return true;
    }
    bool pending() const{
        for(const auto& item:slots)if(item.load())return true;
        return false;
    }
    bool quiesce(){
        Phase expected=Open;
        phase.compare_exchange_strong(expected,Requested);
        return phase.load()==Closed;
    }
    void resume(){phase.store(Open);}
    template<class Sync> bool barrier(Sync sync){
        if(phase.load()==Closed)return true;
        if(phase.load()!=Requested||pending())return false;
        Phase expected=Requested;
        if(!phase.compare_exchange_strong(expected,Closing))return false;

        const bool ok=producers.load()==0&&!pending()&&sync();
        expected=Closing;
        return phase.compare_exchange_strong(expected,ok?Closed:Requested)&&ok;
    }
};
inline Queue jobs;
}
