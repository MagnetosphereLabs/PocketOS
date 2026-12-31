#include "PocketLoad.h"
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <esp_freertos_hooks.h>
#include <esp_task_wdt.h>
#include <esp_attr.h>
namespace PocketScheduler {
static TaskHandle_t idle[2]{};
static_assert(std::atomic<uint32_t>::is_always_lock_free);
static bool IRAM_ATTR idlePulse(){
 const uint32_t next=idleProgress.epoch.load(std::memory_order_relaxed)+1u;
 idleProgress.epoch.store(next?next:1u,std::memory_order_relaxed);
 return true;
}
static void IRAM_ATTR sample(){
 if(!(load.hints.load(std::memory_order_relaxed)&Load::watch))return;
 const auto cpu=xPortGetCoreID();
 auto& ticks=load.ticks[cpu];
 const auto v=ticks.load(std::memory_order_relaxed);
 const bool busy=xTaskGetCurrentTaskHandleForCPU(cpu)!=idle[cpu];
 ticks.store(Load::advance(v,busy),std::memory_order_relaxed);
}
void startSampling(){

 static_assert(CONFIG_ESP_TASK_WDT_CHECK_IDLE_TASK_CPU0 && CONFIG_ESP_TASK_WDT_PANIC);
 esp_task_wdt_init(taskWatchdogSeconds,true);

 idleProgress.epoch.store(1,Load::relaxed);
 if(esp_register_freertos_idle_hook_for_cpu(idlePulse,0)!=ESP_OK)
  idleProgress.epoch.store(0,Load::relaxed);
 for(unsigned c=0;c<2;c++){
  idle[c]=xTaskGetIdleTaskHandleForCPU(c);
  if(!idle[c])return;
 }
 if(esp_register_freertos_tick_hook_for_cpu(sample,0)!=ESP_OK)return;
 if(esp_register_freertos_tick_hook_for_cpu(sample,1)!=ESP_OK)
  esp_deregister_freertos_tick_hook_for_cpu(sample,0);
}

void foregroundPriority(bool high){
 static bool raised=false;
 if(raised!=high){
  raised=high;
  vTaskPrioritySet(nullptr,high?2:1);
 }
}
}
