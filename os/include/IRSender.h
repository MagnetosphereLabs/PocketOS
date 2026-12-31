#pragma once

#include "IRCatalog.h"
#include <stdint.h>
#include <initializer_list>
#include <driver/rmt.h>
#include <driver/gpio.h>

namespace ir90tx {

struct Train {
 static constexpr unsigned slots=136;
 rmt_item32_t word[slots];
 unsigned halves=0,hz=38000,time=0;
 bool good=true;
 void pulse(bool high,unsigned us){
  if(!good||!us||us>350000-time){good=false;return;}
  time+=us;
  do{
   if(halves>=2*slots-2){good=false;return;}
   const unsigned n=us>32767?32767:us;
   unsigned v=n+(high?32768u:0u);
   if(halves&1)word[halves>>1].val|=v<<16;
   else word[halves>>1].val=v;
   halves++;us-=n;
  }while(us);
 }
 void pair(unsigned mark,unsigned space){pulse(true,mark);pulse(false,space);}
 void distance(unsigned bits,uint32_t v,unsigned mark,unsigned zero,unsigned one){
  for(unsigned i=0;i<bits;++i,v>>=1)pair(mark,v&1?one:zero);
 }

 void biphase(bool first,unsigned us){pulse(first,us);pulse(!first,us);}
 void serial(uint32_t v,int n,bool highOne,unsigned us){
  for(int i=n-1;i>=0;--i)biphase(bool((v>>i)&1)==highOne,us);
 }

 __attribute__((noinline)) void capture(uint32_t offset){

  if(!ir90::rawEach(offset,256,[this](int i,int n,uint32_t us){
   if(i+1<n||!(i&1))pulse(!(i&1),us);
  }))good=false;
 }
 bool prepare(ir90::Signal s,bool toggle,bool held=false){
  using namespace ir90;
  halves=time=0;hz=38000;good=true;
  const auto p=s.protocol;
  const uint32_t a=s.address,k=s.command;
  switch(p){
   case NEC:case NECext:case NEC42:case NEC42ext:{
    if(held){pair(9000,2250);pulse(true,562);break;}
    const bool ext=p==NECext||p==NEC42ext;
    const unsigned width=p==NEC42||p==NEC42ext?13:8;
    pair(9000,4500);
    distance(ext?2*width:width,a,562,563,1688);
    if(!ext)distance(width,~a,562,563,1688);
    distance(ext?16:8,k,562,563,1688);
    if(!ext)distance(8,~k,562,563,1688);
    pulse(true,562);break;
   }
   case Pioneer:
    hz=40000;
    for(int j=0;j<2;j++){
     if(j)pulse(false,26000);
     pair(8500,4225);
     for(uint32_t value:{a,~a,k,~k})distance(8,value,500,500,1500);
     pulse(true,500);
    }
    break;
   case Samsung32:
    pair(4500,4500);
    distance(16,a*257u,550,550,1650);
    distance(8,k,550,550,1650);distance(8,~k,550,550,1650);pulse(true,550);break;
   case SIRC:case SIRC15:case SIRC20:{
    hz=40000;
    const int length=p==SIRC?12:p==SIRC15?15:20;
    for(int j=0;j<3;j++){
     const unsigned start=time;
     pair(2400,600);
     unsigned data=(a<<7)|(k&127u);
     for(int i=0;i<length;++i,data>>=1)pair(data&1?1200:600,600);
     if(j!=2)pulse(false,45000-(time-start));
    }
    break;
   }
   case RC5:case RC5X:
    hz=36000;
    biphase(false,889);biphase(p==RC5X,889);biphase(!toggle,889);
    serial(a,5,false,889);serial(k,6,false,889);break;
   case RC6:
    hz=36000;pair(2666,889);serial(8,4,true,444);biphase(toggle,888);
    serial(a,8,true,444);serial(k,8,true,444);break;
   case RCA:
    pair(4000,4000);
    distance(4,a,500,1000,2000);distance(8,k,500,1000,2000);
    distance(4,~a,500,1000,2000);distance(8,~k,500,1000,2000);pulse(true,500);break;
   case Kaseikyo:{
    const unsigned vendor=(a>>8)&65535;
    unsigned parity=vendor^(vendor>>8);
    parity=(parity^(parity>>4))&15;
    const uint8_t x=uint8_t(a&240)|parity,y=uint8_t((k<<4)|(a&15)),z=uint8_t((k>>4)|((a>>24)<<6));
    pair(3456,1728);
    distance(16,vendor,432,432,1296);
    for(unsigned b:{int(x),int(y),int(z),int(x^y^z)})distance(8,b,432,432,1296);
    pulse(true,432);break;
   }
   case Raw:hz=a;if(hz<20000||hz>60000)return false;capture(k);break;
   default:return false;
  }
  if(!good||!halves)return false;
  word[(halves+1)/2].val=0;
  return true;
 }
};

struct Sender {
 Train train;
 bool active=false,flip=false;
 uint32_t start=0,span=0;
 static constexpr auto channel=RMT_CHANNEL_0;
 static constexpr auto pin=GPIO_NUM_44;
 void close(){
  if(!active)return;
  rmt_tx_stop(channel);
  rmt_driver_uninstall(channel);
  gpio_reset_pin(pin);
  gpio_set_level(pin,0);gpio_set_direction(pin,GPIO_MODE_OUTPUT);
  active=false;span=0;
 }
 bool busy(uint32_t now)const{
  return span&&now-start<span;
 }
 enum Result:uint8_t{Sent,Wait,Unavailable,Invalid};
 Result send(uint32_t now,ir90::Signal s,bool held=false){
  if(busy(now))return Wait;
  if(active&&rmt_wait_tx_done(channel,0)!=ESP_OK){
   if(now-start<span+240)return Wait;
   close();return Unavailable;
  }
  const bool phase=held?flip:!flip;
  if(!train.prepare(s,phase,held))return Invalid;

  static_assert(3*RMT_MEM_ITEM_NUM>=Train::slots+1);
  if(!active){
   rmt_config_t cfg=RMT_DEFAULT_CONFIG_TX(pin,channel);
   cfg.mem_block_num=3;cfg.tx_config.carrier_en=true;cfg.tx_config.carrier_freq_hz=train.hz;
   if(rmt_config(&cfg)!=ESP_OK||rmt_driver_install(channel,0,0)!=ESP_OK)return Unavailable;
   active=true;
  }

  const unsigned period=(80000000u+train.hz/2)/train.hz;
  if(rmt_set_tx_carrier(channel,true,period/3,period-period/3,RMT_CARRIER_LEVEL_HIGH)!=ESP_OK||
     rmt_write_items(channel,train.word,(train.halves+1)/2,false)!=ESP_OK){
   close();return Unavailable;
  }
  start=now;span=(train.time+999)/1000+12;flip=phase;
  return Sent;
 }
};
}
