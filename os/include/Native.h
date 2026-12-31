#pragma once
#include <stddef.h>
#include <stdint.h>
#include <type_traits>
#include <new>
#include <stdlib.h>

namespace native04 {
enum Owner:uint16_t { Notes=1, Terminal, Nano, Bricks, Tetroid, Tally, Clock, Compass,
 Level, Keyboard, Settings, Guest, Home, Miso, Pip, Calendar, Reminders, Contacts, Comms, Nimori, Marble, Studio, Metronome, Tuner, Calculator, SoundLab, Astronomy, SignalLab, Music, Owners };
struct Metrics {
 uint32_t resident=0,evicted=0,eligible=0,written=0,restored=0,failures=0,cache=0;
 uint32_t recoveries=0,skipped=0;
 uint32_t bytes[Owners]{}, out[Owners]{};
 bool pending=false, unavailable=false, retrying=false;
};
#define POCKET_NATIVE_PAGING 1
struct Record {
 Owner owner;
 uint8_t state=0,part=0;
 uint32_t slot=0;
 Record *next=nullptr,*before=nullptr,*after=nullptr;
 uint32_t size=0,retryAt=0;
 void* ptr=nullptr;
 bool requested=false,drop=false;
 uint8_t retries=0;
 bool alternate=false;
 uint32_t revision=0;
 explicit constexpr Record(Owner o):owner(o){}
};
void begin(bool mounted);
void service(bool allowBackground=true);
void reserveDriver(bool take);
bool driverPending();
unsigned cacheLimit();
bool sync();

void standbyHandoff(bool active);
bool busy();
bool urgent();
bool prepareRadio(size_t freeTarget,size_t largest);

bool prepareLink(size_t freeTarget,size_t largest);
void linkFragmented();
Metrics snapshot();
void* acquire(Record&,size_t,bool& fresh);
bool exists(const Record&);
void release(Record&,bool discard);
void pressure(size_t target);

bool transfer(Owner,uint64_t offset,void* buffer,size_t length,bool write);
template<class T> class Block {
 static_assert(std::is_trivially_copyable<T>::value && sizeof(T)<=65536,"Page POD records only");
#ifdef POCKET_NATIVE_PAGING
 Record rec;
public:
 constexpr explicit Block(Owner o):rec(o){}
 bool ready(){
  bool fresh=false;
  void* p=acquire(rec,sizeof(T),fresh);
  if(fresh)new(p) T{};
  return p!=nullptr;
 }
 T* get() const {return static_cast<T*>(rec.ptr);}
 bool exists()const{return native04::exists(rec);}
 void park(){release(rec,false);}
 void reset(){release(rec,true);}
#else
 T* ptr=nullptr;
public:
 constexpr explicit Block(Owner){}
 bool ready(){if(!ptr)ptr=new(std::nothrow) T{};return ptr!=nullptr;}
 bool exists() const{return ptr;}
 T* get() const{return ptr;}
 void park(){}
 void reset(){delete ptr;ptr=nullptr;}
#endif
 Block(const Block&)=delete;
 Block& operator=(const Block&)=delete;
};
}
