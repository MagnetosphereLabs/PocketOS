namespace native04 {
namespace {
using PocketVM::store;
constexpr unsigned PageBytes=4096;

constexpr uint8_t BlockSpace=9,SpareSpace=10;
static_assert(PocketVM::MaxApps<BlockSpace&&BlockSpace<SpareSpace);
enum State:uint8_t{Empty,Active,Cold,Writing,Out,Reading};

Record *head=nullptr,*current=nullptr;
struct Queue {
 Record *first=nullptr,*last=nullptr;
 void push(Record& r){
  r.before=last;r.after=nullptr;
  if(last)last->after=&r;else first=&r;
  last=&r;
 }
 void erase(Record& r){
  if(r.before)r.before->after=r.after;else first=r.after;
  if(r.after)r.after->before=r.before;else last=r.before;
  r.after=r.before=nullptr;
 }
} parked,requested;
void transition(Record& r,State to){
 if(r.state==Cold)parked.erase(r);
 if(r.state==Out&&r.requested)requested.erase(r);
 if(current==&r)current=nullptr;
 r.state=to;
 if(to==Writing||to==Reading)current=&r;
 if(to==Cold)parked.push(r);
 if(to==Out&&r.requested)requested.push(r);
}
void want(Record& r,bool on){
 if(on==r.requested)return;
 if(r.state==Out){if(on)requested.push(r);else requested.erase(r);}
 r.requested=on;
}

void* staging=nullptr;
uint32_t deadline=0,need=0,contiguous=0;
uint32_t linkGoal=0,linkSpan=0,linkDeadline=0;
uint32_t radioGoal=0,radioSpan=0,radioDeadline=0;
bool online=false;
std::atomic<bool> persistentFault{false},inFlight{false},bad{false},driverClaim{false},sleepOnly{false};
std::atomic<unsigned> onDisk{0},backIn{0},faults{0},overhead{0},frameCap{1};
portMUX_TYPE gate=portMUX_INITIALIZER_UNLOCKED;
struct Guard{Guard(){portENTER_CRITICAL(&gate);}~Guard(){portEXIT_CRITICAL(&gate);}};
uint32_t nowMs04(){return millis();}
constexpr uint32_t caps=MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT;
uint32_t available(){return heap_caps_get_free_size(caps);}
uint32_t largest(){return heap_caps_get_largest_free_block(caps);}
void request(size_t n,size_t block,uint32_t at){
 if(int32_t(at-deadline)>=0)need=contiguous=0;
 need=std::max(need,uint32_t(n));contiguous=std::max(contiguous,uint32_t(block));
 deadline=at+1300;
}
uint32_t fingerprint(const uint8_t* p,size_t n){
 uint32_t v=2166136261u;
 while(n--)v=(v^*p++)*16777619u;
 return v;
}

constexpr uint64_t largeBase=64ull<<20;
constexpr uint32_t slotCount=(PocketVM::Limit-largeBase)/65536;
static_assert(uint64_t(slotCount)*512<=largeBase,"overlapping slots");
uint64_t position(const Record& r){
 return r.size<=512?uint64_t(r.slot)*512:largeBase+r.slot*65536ull;
}
bool io(uint16_t id,uint64_t at,void* data,size_t n,bool write,bool commit,bool mustExist){
 if(!store.sd||store.broken||store.detached||at>PocketVM::Limit||n>PocketVM::Limit-at||(!data&&n))return false;
 auto p=static_cast<uint8_t*>(data);
 while(n){
  uint32_t page=at/PageBytes;
  unsigned start=at%PageBytes;
  size_t count=std::min<size_t>(n,PageBytes-start);
  if(mustExist){
   if(!store.cardReady())return false;
   int s=store.segment(id,page,false);
   if(s<0)return store.invalidPage();
   if(!store.getMap(s,page))return false;
   if(!store.map[page%256])return store.invalidPage();
  }
  auto* frame=store.acquire(id,page);
  if(!frame)return false;
  if(write){
   if(memcmp(frame->bytes+start,p,count)){
    memcpy(frame->bytes+start,p,count);frame->dirty=true;
   }

   if(commit&&!frame->dirty){
    int s=store.segment(id,page,false);
    if(s>=0&&!store.getMap(s,page))return false;
    if(s<0||!store.map[page%256])frame->dirty=true;
   }
   if(commit&&!store.save(*frame)){

    frame->dirty=false;frame->owner=0;return false;
   }
  }else memcpy(p,frame->bytes+start,count);
  p+=count;at+=count;n-=count;
 }
 return true;
}
void scrub(void* p,uint32_t n){
 if(!p)return;
 auto b=(volatile uint8_t*)p;while(n--)*b++=0;
 free(p);
}
bool waiting(const Record& r,uint32_t now){
 return r.retries&&int32_t(now-r.retryAt)<0;
}
void postpone(Record& r,uint32_t now){
 if(r.retries<6)++r.retries;
 r.retryAt=now+(100u<<(r.retries-1));
}
void detach(Record& r){
 Record** at=&head;
 while(*at&&*at!=&r)at=&(*at)->next;
 if(*at)*at=r.next;
 r.next=nullptr;transition(r,Empty);r.ptr=nullptr;r.requested=r.drop=false;r.retries=r.part=0;r.revision=0;r.alternate=false;
}
}
void begin(bool mounted){
 if(mounted){
  frameCap=1;
  if(!pageseal::initialize()||!store.ensureFrames()){bad=true;faults++;}
  else overhead=PageBytes;
 }
 Guard lock;online=mounted;
}
unsigned cacheLimit(){return frameCap.load();}
bool busy(){return inFlight.load();}
bool driverPending(){return driverClaim.load();}
void reserveDriver(bool take){driverClaim=take;}
bool urgent(){
 const auto at=nowMs04();
 Guard lock;
 if(!online||bad.load())return false;
 return current||(requested.first&&!waiting(*requested.first,at));
}
void standbyHandoff(bool active){sleepOnly=active;}
bool sync(){
 if(inFlight)return false;

 if(store.fp&&!store.cardReady())return sleepOnly.load();
 if(!store.closeFile())return false;
 store.forgetClean();
 return store.repairFile<0||sleepOnly.load();
}
bool prepareRadio(size_t target,size_t block){

 bool ready=available()>=target&&largest()>=block;
 uint32_t at=nowMs04();Guard lock;
 radioGoal=ready?0:target;radioSpan=ready?0:block;radioDeadline=at+320;
 return ready;
}
bool prepareLink(size_t target,size_t block){

 bool ready=available()>=target&&largest()>=block;
 uint32_t at=nowMs04();
 Guard lock;
 linkGoal=ready?0:target;linkSpan=ready?0:block;
 linkDeadline=at+160;
 return ready;
}
void linkFragmented(){

 prepareLink(available()+PageBytes,0);
}
void pressure(size_t target){
 uint32_t at=nowMs04();Guard lock;request(target,0,at);
}
bool exists(const Record& r){Guard lock;return r.state!=Empty;}
void* acquire(Record& r,size_t n,bool& fresh){
 fresh=false;
 if(!n||n>65536||!r.owner||r.owner>65525)return nullptr;
 {
  Guard lock;
  if(r.state!=Empty&&r.size!=n)return nullptr;
  if(r.state==Active||r.state==Cold){transition(r,Active);r.requested=false;r.retries=0;return r.ptr;}
  if(r.state!=Empty){want(r,true);return nullptr;}
 }
 void* p=malloc(n);
 if(!p){pressure(uint32_t(n)+32768);return nullptr;}
 {
  Guard lock;
  Record** at=&head;uint32_t i=0;
  while(*at&&(*at)->slot==i){++i;at=&(*at)->next;}
  if(r.state==Empty&&i<slotCount){
   r.ptr=p;r.size=n;r.slot=i;r.state=Active;r.next=*at;*at=&r;fresh=true;return p;
  }
 }
 free(p);return nullptr;
}
void release(Record& r,bool discard){
 void* p=nullptr;uint32_t size=0;
 {
  Guard lock;
  if(r.state==Empty)return;
  want(r,false);
  if(discard){
   if(r.state==Writing||r.state==Reading){r.drop=true;return;}
   p=r.ptr;size=r.size;detach(r);
  }else if(r.state==Active)transition(r,Cold);
 }
 scrub(p,size);
}
bool transfer(Owner o,uint64_t at,void* bytes,size_t len,bool write){
 return o>0&&o<=65525&&io(uint16_t(10+o),at,bytes,len,write,false,false);
}
Metrics snapshot(){
 Metrics m{};
 m.pending=busy()||urgent();m.cache=overhead;m.written=onDisk;m.restored=backIn;m.failures=faults;
 m.recoveries=store.recoveries;m.skipped=store.skipped;
 m.unavailable=bad;
 bool check=m.unavailable&&persistentFault.load();
 Guard lock;
 for(auto* r=head;r;r=r->next){
  if(r->retries&&(r->requested||r->state==Cold||r==current)){
   m.unavailable=true;if(r->retries>=5)check=true;
  }
  if(r->state==Out||r->state==Reading){
   m.evicted+=r->size;if(r->owner<Owners)m.out[r->owner]+=r->size;
  }else{
   m.resident+=r->size;if(r->owner<Owners)m.bytes[r->owner]+=r->size;
   if(r->state==Cold)m.eligible+=r->size;
  }
 }
 m.retrying=m.unavailable&&!check;
 return m;
}

void service(bool allowBackground){
 const uint32_t at=nowMs04();
 uint32_t goal=36*1024,big=12*1024;bool surge=false;
 Record *reading=nullptr,*writing=nullptr,*victim=nullptr;
 {
  Guard lock;
  if(!online)return;
  if(int32_t(deadline-at)>0&&need){goal=std::max(goal,need);big=std::max(big,contiguous);surge=true;}
  else need=contiguous=0;
  if(radioGoal&&int32_t(radioDeadline-at)>0){
   goal=std::max(goal,radioGoal);big=std::max(big,radioSpan);surge=true;
  }else radioGoal=radioSpan=0;
  if(linkGoal&&int32_t(linkDeadline-at)>0){
   goal=std::max(goal,linkGoal);big=std::max(big,linkSpan);surge=true;
  }else linkGoal=linkSpan=0;
  if(current&&current->state==Writing)writing=current;
  else reading=current?current:requested.first;
  victim=parked.first;

  if(!current&&reading&&waiting(*reading,at)){
   transition(*reading,Out);reading=nullptr;
  }
  if(victim&&waiting(*victim,at)){transition(*victim,Cold);victim=nullptr;}
 }
 static uint32_t retryAt=0;
 static uint8_t attempts=0;
 if(store.broken||store.detached||!overhead){

  bad=true;
  if(current){
   void* drop=nullptr;uint32_t len=0;
   {
    Guard lock;
    Record& r=*current;len=r.size;r.part=0;
    if(r.state==Reading){drop=staging;staging=nullptr;}
    else if(r.drop)drop=r.ptr;
    if(r.drop)detach(r);
    else if(r.state==Reading)transition(r,Out);
    else transition(r,r.requested?Active:Cold);
   }
   scrub(drop,len);
  }
  if(!attempts){attempts=1;retryAt=at+(store.detached?1000u:100u);return;}
  if((!allowBackground&&!reading&&!writing&&!surge)||int32_t(at-retryAt)<0)return;
  inFlight=true;
  bool ok=store.cardReady(true)&&pageseal::initialize()&&store.ensureFrames();
  inFlight=false;
  if(!ok){
   if(attempts<5)++attempts;
   if(attempts>=5)persistentFault=true;
   retryAt=at+(store.detached?1000u:std::min(1000u,100u<<(attempts-1)));
   return;
  }
  ++store.recoveries;overhead=PageBytes;persistentFault=false;bad=false;attempts=0;
  return;
 }
 attempts=0;
 static uint32_t surplusAt=0;

 const bool canReclaim=!writing&&(victim||(!reading&&store.frames>1));
 const uint32_t freeBytes=surge&&!canReclaim?0:available();
 const bool limit=surge||freeBytes<goal+2*PageBytes;
 const bool low=(allowBackground||surge)&&(!limit||canReclaim)&&
                (freeBytes<goal||largest()<big);
 if(limit||low){
  frameCap=1;surplusAt=at;
 }else if(allowBackground&&at-surplusAt>=1000&&frameCap<PocketVM::MaxFrames){
  frameCap++;surplusAt=at;store.grow=true;
 }
 if(low&&!writing&&!reading&&store.frames>1){
  inFlight=true;
  store.reclaimOne(true);
  inFlight=false;return;
 }
 Record* r=nullptr;
 uint32_t off=0;bool load=false;
 {
  Guard lock;
  if(!writing&&reading&&(reading->state==Reading||(reading->state==Out&&reading->requested))){
   r=reading;load=true;transition(*r,Reading);
  }else if(writing&&writing->state==Writing){
   if(writing->requested&&!writing->drop){
    transition(*writing,Active);writing->requested=false;writing->part=writing->retries=0;return;
   }
   r=writing;
  }else if(low&&victim&&victim->state==Cold){
   r=victim;transition(*r,Writing);
  }
  if(!r)return;
  off=r->part*PageBytes;
 }
 inFlight=true;
 uint32_t len=r->size;
 if(load&&!staging){
  if(driverPending()){
   Guard lock;
   if(r->drop)detach(*r);else transition(*r,Out);
   inFlight=false;return;
  }
  staging=malloc(len);
  if(!staging){
   {Guard lock;if(r->drop)detach(*r);else transition(*r,Out);}
   pressure(len+32768);store.reclaimOne(true);inFlight=false;

   if(victim&&!writing){Guard lock;if(victim->state==Cold)transition(*victim,Writing);}
   return;
  }
 }
 auto* bytes=static_cast<uint8_t*>(load?staging:r->ptr);
 uint32_t take=std::min<uint32_t>(len-off,PageBytes);
 store.error=nullptr;
 bool ok=io(r->alternate?SpareSpace:BlockSpace,position(*r)+off,bytes+off,take,!load,!load,load);
 bool done=off+take==len;
 uint32_t hash=ok&&done?fingerprint(bytes,len):0;
 if(ok&&done){
  if(load&&hash!=r->revision)ok=store.invalidPage();
  else ok=store.cardReady();
 }
 void* dead=nullptr;
 {
  Guard lock;
  if(load&&(r->drop||!ok||done||!r->requested))staging=nullptr;
  if(r->drop){dead=bytes;detach(*r);}
  else if(!ok){
   ++faults;
   bad=store.broken||store.detached;

   if(!load&&!bad&&r->retries==1&&store.error==store.localError)
    r->alternate=!r->alternate;
   postpone(*r,at);
   if(load){dead=bytes;transition(*r,Out);}
   else transition(*r,r->requested?Active:Cold);
   r->part=0;
  }else if(load&&!r->requested){

   dead=bytes;r->part=0;transition(*r,Out);
  }else if(!done)++r->part;
  else{
   if(r->retries)++store.recoveries;
   r->part=r->retries=0;
   if(load||r->requested){
    if(load){r->ptr=bytes;++backIn;}
    transition(*r,Active);
   }else{
    dead=bytes;r->ptr=nullptr;r->revision=hash;transition(*r,Out);++onDisk;
   }
   r->requested=false;
  }
 }
 scrub(dead,len);inFlight=false;
}
}
