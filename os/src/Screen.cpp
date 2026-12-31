#include "Screen.h"
#include "Mirror914.h"
#include "PocketScheduler.h"
#include "StripAssist.h"
#include "Transition.h"
#include <M5Unified.h>
#include <atomic>
#include <esp_timer.h>
namespace screen {
static ui::Scene latest,drawing;
static Transition effect;
static SemaphoreHandle_t lock;
static TaskHandle_t task;
static uint8_t value=0,last=0;
static StripAssist helper;

static uint32_t offered=0;
static constexpr uint32_t unknownMask=0x10000u;
static uint32_t hinted=unknownMask;

static dirty::Rows hintRows{},drawRows{};
static std::atomic<bool> scan{false}, asleep{false};
static std::atomic<unsigned> displayed{0};

constexpr int bands=dirty::bands;
static uint32_t previous[16][bands];
static bool fresh=true,zoomFrame=false;
alignas(4) static uint16_t tiles[2][15*135+1];

struct ScanTiming {
 static constexpr int lines=344;
 int period=16667,good=0;
 int64_t retry=0;
 bool readable=false;
 static bool valid(int l){return l>=0&&l<lines;}
 void reset(int64_t now){
  good=0;scan=false;retry=now+250000;
 }
 int sample(int64_t& start){
  if(!readable&&!scan)return -1;
  if(!scan&&esp_timer_get_time()<retry)return -1;
  int line=M5.Display.getScanLine();
  start=esp_timer_get_time();
  if(!valid(line)){reset(start);return -1;}
  return line;
 }
 void finish(int line,int64_t start){
  if(line<0)return;

  if(scan&&!drawing.scrolling&&(displayed.load()&31))return;
  int64_t elapsed=esp_timer_get_time()-start;
  if(elapsed<2500||elapsed>19000)return;
  int end=M5.Display.getScanLine();
  auto now=esp_timer_get_time();
  if(!valid(end)||line==end){reset(now);return;}
  elapsed=now-start;
  if(elapsed>19300)return;
  int delta=(end-line+lines)%lines;

  if(elapsed>=14000&&delta<lines/2)delta+=lines;
  int measured=int(elapsed)*lines/delta;
  if(measured<14000||measured>19300){
   reset(now);return;
  }
  if(!good)period=measured;
  else if(std::abs(period-measured)>1200){reset(now);return;}
  else period=(period*3+measured)/4;
  if(good<3&&++good==3)scan=true;
 }

 void pace(int line,int64_t start,int col)const{
  if(line<16||line>=280)return;

  int due=(40+15*(col+1)-line)*period/lines+1100;
  if(due<=0)return;
  int elapsed=int(esp_timer_get_time()-start);
  int ticks=(due-elapsed+999)/1000;
  if(ticks>0&&elapsed+ticks*1000+(16-col)*564<=15800)
   vTaskDelay(ticks);
 }
};
static ScanTiming timing;

static uint16_t stage(const ui::Scene& incoming){
 const bool was=effect.showing;
 const auto mask=effect.stage(drawing,incoming,fresh,&drawRows);
 zoomFrame=was||effect.showing;
 return mask;
}
static inline uint32_t prepareBand(uint16_t* p,int y,int end){
 uint32_t h=2166136261u;
 for(int at=y*15;at<end*15;at++){
  uint16_t v=p[at];h=(h^v)*16777619u;p[at]=__builtin_bswap16(v);
 }
 return h;
}

static void assist(const ui::Scene& s,uint32_t ticket,dirty::Range r){
 static_assert(sizeof effect.sx>=bands*sizeof(uint32_t));
 int y=dirty::boundary(r.first);
 s.tile(15*(ticket&15),effect.scratch,135,135,y,dirty::boundary(r.end));
 for(int j=r.first;j<r.end;++j){
  int end=dirty::boundary(j+1);
  auto h=prepareBand(effect.scratch,y,end);
  memcpy(effect.sx+j*sizeof h,&h,sizeof h);
  y=end;
 }
 helper.complete(ticket);
}

static std::atomic<bool> directRefresh{false};
void mirrorSignal(){
 if(task)xTaskNotifyGive(task);
 else directRefresh.store(true);
}
bool mirrorPending(){return !task&&directRefresh.exchange(false);}
static void paint(uint16_t mask,uint32_t ticket=0,mirror914::Frame tap={}){
 mask|=tap.repair;
 if(!mask){++displayed;return;}
 int64_t start=0;
 const int line=timing.sample(start);
 const bool scroll=scan&&!fresh&&!zoomFrame&&drawing.scrolling;
 if(scan&&!fresh&&!scroll){

  int wait=((75+timing.lines-line)%timing.lines)*timing.period/timing.lines;
  if(wait>1500&&wait<timing.period-2800&&(!zoomFrame||wait<2350))
   vTaskDelay((wait-350)/1000);
 }
 if(effect.showing)effect.prepare(drawing.transition);
 int bank=0;
 M5.Display.startWrite();
 for(int col=0;col<16;++col){
  if(!(mask&(1u<<col)))continue;
  auto p=tiles[bank];
  const bool repair=tap.repair&(1u<<col);
  const auto r=repair?dirty::whole:drawRows.window(col);
  const int begin=dirty::boundary(r.first),stop=dirty::boundary(r.end);
  const bool acquired=ticket&&helper.take(ticket,col);

  const bool ready=acquired&&!fresh&&!zoomFrame&&!repair;
  if(ready)memcpy(p+begin*15,effect.scratch+begin*15,(stop-begin)*15*sizeof(*p));
  else if(begin||stop!=135)drawing.tile(15*col,p,135,135,begin,stop);
  else effect.tile(drawing,15*col,p);
  int top=135,bottom=0;
  for(int j=r.first,y=begin;j<r.end;++j){
   const int end=dirty::boundary(j+1);
   uint32_t h;
   if(ready)memcpy(&h,effect.sx+j*sizeof h,sizeof h);
   else h=prepareBand(p,y,end);
   if(fresh||h!=previous[col][j]){previous[col][j]=h;top=std::min(y,top);bottom=end;}
   y=end;
  }
  if(acquired)helper.finish();
  if(bottom>top){
   M5.Display.waitDMA();
   if(scroll)timing.pace(line,start,col);
   M5.Display.pushImageDMA(15*col,top,15,bottom-top,p+top*15);
   bank^=1;
  }

  if(tap.link&&(repair||bottom>top))
   mirror914::copy(tap,col,repair?0:top,repair?135:bottom,p);
 }
 M5.Display.waitDMA();M5.Display.endWrite();
 if(tap.link)mirror914::finish(tap);
 timing.finish(line,start);
 fresh=false;displayed++;
}

struct PanelBudget {
 int64_t start=0;
 uint32_t lastPulse=0;
 uint16_t lastIdle=0;
 uint8_t relief=2;
 void release(unsigned ticks,uint32_t pulse){
  auto& progress=PocketScheduler::idleProgress;
  progress.offer(pulse);
  vTaskDelay(ticks);
  progress.offer(0);

  ulTaskNotifyTake(pdTRUE,0);
 }
 void wait(){
  const int64_t before=esp_timer_get_time();
  ulTaskNotifyTake(pdTRUE,portMAX_DELAY);
  const int64_t current=esp_timer_get_time();
  const auto pulse=PocketScheduler::idleProgress.read();
  if(pulse){
   if(lastPulse!=pulse){lastPulse=pulse;start=current;return;}

   const auto silence=current-start;
   if(silence<(PocketScheduler::linkBudget.remote()>=2?64000:160000))return;
   const unsigned ticks=silence<240000?3:silence<480000?5:silence<960000?9:14;
   release(ticks,pulse);
   return;
  }

  const auto& load=PocketScheduler::load;
  const bool watching=load.read()&PocketScheduler::Load::watch;
  const auto sample=load.ticks[0].load(PocketScheduler::Load::relaxed);
  const uint16_t idle=uint16_t(sample-(sample>>16));
  if(!start||idle!=lastIdle||(!watching&&current-before>=1000)){
   lastIdle=idle;start=current;relief=2;return;
  }
  if(current-start<200000)return;

  release(relief,0);
  if(watching&&relief<8)relief*=2;
  start=esp_timer_get_time();
 }
};
static void transfer(){
  xSemaphoreTake(lock,portMAX_DELAY);
  const uint8_t bl=value;
  const uint32_t ticket=offered;
  offered=0;
  uint16_t mask=0;
  if(bl){
   if(hinted!=unknownMask&&!fresh&&!effect.showing&&!latest.transition.direction){
    drawing=latest;zoomFrame=false;mask=hinted;drawRows=hintRows;
   }else mask=stage(latest);
  }else{

   latest.forgetPrivate();drawing.forgetPrivate();effect.source.forgetPrivate();
  }
  hinted=unknownMask;
  xSemaphoreGive(lock);
  auto tap=mirror914::frame(bl);
  if(!bl){if(last)M5.Display.setBrightness(0);last=0;fresh=true;asleep.store(true);return;}
  asleep.store(false);
  const uint32_t before=uint32_t(esp_timer_get_time());
  paint(mask,ticket,tap);
  if(mask)PocketScheduler::signals.panel(uint32_t(esp_timer_get_time())-before);
  if(last!=tap.internal){M5.Display.setBrightness(tap.internal);last=tap.internal;}
}
static void worker(void*){
 auto panel=M5.Display.panel();
 if(panel&&panel->getBus()){
  panel->getBus()->setReadClock(4000000);timing.readable=true;
 }
 PanelBudget budget;
 while(true){
  budget.wait();
  transfer();
 }
}
void begin(){
 M5.Display.setBrightness(0);
 if(M5.Display.width()!=240)M5.Display.setRotation(1);
 M5.Display.setColorDepth(16);M5.Display.setSwapBytes(false);M5.Display.initDMA();
 lock=xSemaphoreCreateMutex();
 if(lock)xTaskCreatePinnedToCore(worker,"Panel",5120,nullptr,4,&task,0);
}
void present(const ui::Scene&s,uint8_t light){
 if(!task){
  const auto tap=mirror914::frame(light);
  if(light)paint(stage(s),0,tap);else{
   drawing.forgetPrivate();effect.source.forgetPrivate();fresh=true;
  }
  M5.Display.setBrightness(tap.internal);asleep.store(!light);return;
 }
 uint32_t ticket=0;
 dirty::Range tail=dirty::whole;
 xSemaphoreTake(lock,portMAX_DELAY);
 latest=s;value=light;hinted=unknownMask;

 if(light&&!s.transition.direction&&!effect.showing&&!asleep.load()&&
    (PocketScheduler::load.read()&PocketScheduler::Load::assist)){
  hinted=dirty::columns(drawing,s,&hintRows);
  ticket=helper.reserve(hinted);
  if(ticket)tail=hintRows.window(ticket&15);
 }
 offered=ticket;
 xSemaphoreGive(lock);
 xTaskNotifyGive(task);
 if(ticket)assist(s,ticket,tail);
}
bool dark(){return asleep.load();}
bool scanned(){return scan.load();}
unsigned frames(){return displayed.load();}
bool available(){return M5.Display.width()==240&&M5.Display.height()==135&&displayed>0;}
}
