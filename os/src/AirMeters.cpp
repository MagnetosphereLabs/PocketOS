#include "AirMeters.h"
#include "KeyHost.h"
#include <esp_wifi.h>
#include <NimBLEDevice.h>

namespace airMeter {
static portMUX_TYPE mux=portMUX_INITIALIZER_UNLOCKED;
static Radio listening=Off;
static Counts counts;
static wifi_promiscuous_filter_t filter,control;
static uint8_t listeningChannel=0;
static void count(Radio owner,int bin,unsigned length,int db,uint8_t ch=0){
 portENTER_CRITICAL(&mux);
 if(listening==owner&&(!listeningChannel||ch==listeningChannel)){
  ++counts.mix[bin];counts.bytes+=length;
  if(db>=-127&&db<=20&&counts.levels<10000000u){
   ++counts.levels;counts.dbSum+=db;
   if(db>counts.high)counts.high=db;
   if(db<counts.low)counts.low=db;
  }
 }
 portEXIT_CRITICAL(&mux);
}
static void wifiEvent(void* buffer,wifi_promiscuous_pkt_type_t type){
 if(!buffer||type==WIFI_PKT_MISC)return;
 const auto& meta=static_cast<const wifi_promiscuous_pkt_t*>(buffer)->rx_ctrl;
 if(!meta.rx_state)count(Wifi,type==WIFI_PKT_DATA?0:type==WIFI_PKT_MGMT?1:2,meta.sig_len,meta.rssi,meta.channel);
}
static int bleEvent(ble_gap_event* e,void*){
 if(e->type==BLE_GAP_EVENT_DISC){
  const int db=e->disc.rssi;
  if(db>=-127&&db<=20)count(Ble,db>=-60?0:db>=-80?1:2,e->disc.length_data,db);
 }
 return 0;
}
static Radio set(Radio r){
 portENTER_CRITICAL(&mux);
 Radio old=listening;listening=r;listeningChannel=0;counts={};
 portEXIT_CRITICAL(&mux);
 return old;
}
Counts take(){
 portENTER_CRITICAL(&mux);
 Counts v=counts;counts={};
 portEXIT_CRITICAL(&mux);
 return v;
}
uint8_t channel(){
 uint8_t primary=0;wifi_second_chan_t secondary;
 return esp_wifi_get_channel(&primary,&secondary)==ESP_OK?primary:0;
}
bool range(uint8_t& first,uint8_t& last){
 wifi_country_t country{};
 if(esp_wifi_get_country(&country)!=ESP_OK||!country.schan||!country.nchan||
    unsigned(country.schan)+country.nchan>15)return false;
 first=country.schan;last=first+country.nchan-1;return true;
}
bool tune(uint8_t ch){
 uint8_t first,last;
 wifi_ap_record_t ap{};
 if(!range(first,last)||ch<first||ch>last||esp_wifi_sta_get_ap_info(&ap)==ESP_OK)return false;
 if(esp_wifi_set_channel(ch,WIFI_SECOND_CHAN_NONE)!=ESP_OK||channel()!=ch)return false;
 portENTER_CRITICAL(&mux);
 if(listening==Wifi){listeningChannel=ch;counts={};}
 portEXIT_CRITICAL(&mux);
 return true;
}
void stop(){
 const auto old=set(Off);
 if(old==Ble&&keyhost::bleOn())ble_gap_disc_cancel();
 if(old==Wifi){
  esp_wifi_set_promiscuous(false);
  esp_wifi_set_promiscuous_rx_cb(nullptr);
  esp_wifi_set_promiscuous_ctrl_filter(&control);
  esp_wifi_set_promiscuous_filter(&filter);
 }
}
bool start(Radio r){
 if(r==Wifi){
  bool busy=false;
  if(esp_wifi_get_promiscuous(&busy)!=ESP_OK||busy||
     esp_wifi_get_promiscuous_filter(&filter)!=ESP_OK||
     esp_wifi_get_promiscuous_ctrl_filter(&control)!=ESP_OK)return false;
  const wifi_promiscuous_filter_t mask{WIFI_PROMIS_FILTER_MASK_MGMT|
                  WIFI_PROMIS_FILTER_MASK_DATA|WIFI_PROMIS_FILTER_MASK_CTRL};
  if(esp_wifi_set_promiscuous_filter(&mask)!=ESP_OK)return false;
  const wifi_promiscuous_filter_t allControl{WIFI_PROMIS_CTRL_FILTER_MASK_ALL};
  if(esp_wifi_set_promiscuous_ctrl_filter(&allControl)!=ESP_OK){
   esp_wifi_set_promiscuous_filter(&filter);return false;
  }
  set(Wifi);
  if(esp_wifi_set_promiscuous_rx_cb(wifiEvent)==ESP_OK&&esp_wifi_set_promiscuous(true)==ESP_OK)return true;
  stop();
 }else if(r==Ble&&keyhost::bleOn()&&!ble_gap_disc_active()){

  ble_gap_disc_params params{};
  params.passive=1;params.itvl=96;params.window=48;
  set(Ble);
  if(!ble_gap_disc(BLE_OWN_ADDR_PUBLIC,BLE_HS_FOREVER,&params,bleEvent,nullptr))return true;
  set(Off);
 }
 return false;
}
}
