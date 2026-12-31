#include <new>

#include "TaskMeter.h"
#include "Storage.h"
#include "Files.h"
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/semphr.h>
#include <freertos/task_snapshot.h>
#include <driver/timer.h>
#include <esp_intr_alloc.h>
#include <stdint.h>

namespace taskmeter {
namespace {
constexpr auto group=TIMER_GROUP_0;
static_assert(configMAX_TASK_NAME_LEN<=16 && sizeof(StackType_t)==1,"Check task metadata on SDK changes");
static portMUX_TYPE mux=portMUX_INITIALIZER_UNLOCKED;

struct Sampling { Window local,display; };
static Sampling* pool=nullptr;
#define samples (pool->local)
#define frame (pool->display)
bool armed=false,remoteOK=false;
TaskHandle_t remote=nullptr;
StaticSemaphore_t signalBuffer;
SemaphoreHandle_t signal=nullptr;

uint32_t stackOf(TaskHandle_t h){
 const uintptr_t lo=reinterpret_cast<uintptr_t>(pxTCBGetStartOfStack(h));
 const uintptr_t hi=reinterpret_cast<uintptr_t>(pxTCBGetEndOfStack(h));
 return hi>=lo && hi-lo<1024*1024 ? uint32_t(hi-lo+portBYTE_ALIGNMENT) : 0;
}

bool sample(void*){
 const unsigned cpu=xPortGetCoreID();
 TaskHandle_t h=xTaskGetCurrentTaskHandle();
 if(!h||cpu>=2)return false;
 const char* name=pcTaskGetName(h);
 const auto bytes=stackOf(h);
 portENTER_CRITICAL_ISR(&mux);
 samples.add(uintptr_t(h),name,bytes,cpu);
 portEXIT_CRITICAL_ISR(&mux);
 return false;
}
void release(timer_idx_t id){
 timer_pause(group,id);
 timer_disable_intr(group,id);
 timer_isr_callback_remove(group,id);
}
bool acquire(timer_idx_t id){

 timer_config_t cfg{};
 cfg.alarm_en=TIMER_ALARM_EN;
 cfg.counter_en=TIMER_PAUSE;
 cfg.intr_type=TIMER_INTR_LEVEL;
 cfg.counter_dir=TIMER_COUNT_UP;
 cfg.auto_reload=TIMER_AUTORELOAD_EN;
 cfg.divider=80;
 cfg.clk_src=TIMER_SRC_CLK_APB;

 static bool initialized[2]{};
 if(!initialized[id]){
  if(timer_init(group,id,&cfg)!=ESP_OK)return false;
  initialized[id]=true;
 }
 if(timer_set_alarm(group,id,TIMER_ALARM_EN)!=ESP_OK||
    timer_set_counter_value(group,id,0)!=ESP_OK||
    timer_set_alarm_value(group,id,id==TIMER_0?9473:9829)!=ESP_OK||
    timer_isr_callback_add(group,id,sample,nullptr,0)!=ESP_OK){
  timer_disable_intr(group,id);return false;
 }
 if(timer_enable_intr(group,id)!=ESP_OK||timer_start(group,id)!=ESP_OK){
  release(id);return false;
 }
 return true;
}

void core0(void*){
 const bool acquired=acquire(TIMER_0);
 remoteOK=acquired;
 xSemaphoreGive(signal);
 if(acquired){
  ulTaskNotifyTake(pdTRUE,portMAX_DELAY);
  release(TIMER_0);
  xSemaphoreGive(signal);
 }
 vTaskDelete(nullptr);
}
void reset(){
 portENTER_CRITICAL(&mux);
 samples.reset();
 portEXIT_CRITICAL(&mux);
 frame.reset();
}
void collect(){
 portENTER_CRITICAL(&mux);
 frame.n=samples.n;frame.partial=samples.partial;
 frame.total[0]=samples.total[0];frame.total[1]=samples.total[1];
 memcpy(frame.tasks,samples.tasks,samples.n*sizeof(Sample));
 samples.reset();
 portEXIT_CRITICAL(&mux);

 const char* permanent[]={"loopTask","Panel","PocketIO","esp_timer",
                          "Tmr Svc","ipc0","ipc1","IDLE0","IDLE1","Task meter"};
 for(auto name:permanent){
  TaskHandle_t h=xTaskGetHandle(name);
  if(h)frame.add(uintptr_t(h),name,stackOf(h),2);
 }
}
bool files(Table& t){
 const auto flash=pocketfiles::usage();
 const auto card=storage::usage();
 const bool sd=storage::mounted();
 if(sd&&!storage::busy())storage::refresh();
 if(!flash.scanning)pocketfiles::refresh();
 t.clear();
 if(!flash.valid&&(!sd||!card.valid)){
  t.partial=!(flash.scanning||card.scanning||!storage::ready());
  return false;
 }
 t.partial=(!flash.valid||(sd&&(!card.valid||card.partial)));
 auto sum=[&](uint64_t a,uint64_t b){return (flash.valid?a:0)+(sd&&card.valid?b:0);};
 t.add(AppsLabel,sum(flash.apps,card.apps));
 t.add("Notes",sum(flash.notes,card.notes));
 t.add("Game saves",sum(flash.games,card.games));
 if(!sd||card.valid)t.add("Virtual memory",sum(0,card.workspace));
 t.sort();
 return true;
}
}
bool start(){
 if(armed)return true;
 if(xPortGetCoreID()!=1)return false;
 if(!pool)pool=new(std::nothrow) Sampling{};
 if(!pool)return false;
 reset();
 if(!signal)signal=xSemaphoreCreateBinaryStatic(&signalBuffer);
 if(!signal||!acquire(TIMER_1)){delete pool;pool=nullptr;return false;}
 if(xTaskCreatePinnedToCore(core0,"Task meter",3072,nullptr,2,&remote,0)!=pdPASS){
  release(TIMER_1);delete pool;pool=nullptr;return false;
 }
 xSemaphoreTake(signal,portMAX_DELAY);
 if(!remoteOK){release(TIMER_1);remote=nullptr;delete pool;pool=nullptr;return false;}
 reset();
 armed=true;
 return true;
}
void stop(){
 if(!armed)return;
 armed=false;
 release(TIMER_1);
 xTaskNotifyGive(remote);
 xSemaphoreTake(signal,portMAX_DELAY);
 remote=nullptr;
 delete pool;pool=nullptr;
}
bool next(Sort mode,Table& table,bool due){

 if(due&&armed)collect();
 if(mode==Sort::Files)return files(table);
 if(!armed)return false;
 return frame.render(mode,table);
}
}
