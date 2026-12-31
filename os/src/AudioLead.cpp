#include "PocketAudio.h"
#include <driver/i2s.h>
#include <esp_timer.h>
extern "C" esp_err_t __real_i2s_write(i2s_port_t,const void*,size_t,size_t*,TickType_t);
extern "C" esp_err_t __wrap_i2s_write(i2s_port_t port,const void* src,size_t len,
                                       size_t* wrote,TickType_t wait){
 const auto result=__real_i2s_write(port,src,len,wrote,wait);
 if(port==I2S_NUM_1&&result==ESP_OK&&wrote&&*wrote)
  PocketAudio::monitor.accepted(uint32_t(esp_timer_get_time()),*wrote);
 return result;
}
