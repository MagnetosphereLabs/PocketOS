#include "Station.h"
#include <atomic>
#include <cstdio>
#include <cstring>
#include <algorithm>
#include <esp_event.h>
#include <esp_netif.h>
#include <esp_wifi.h>
#include <esp_wifi_default.h>
#if !CONFIG_ESP32_WIFI_SW_COEXIST_ENABLE
#error "Pocket requires Wi-Fi / Bluetooth LE coexistence"
#endif

namespace station04 {
namespace {
esp_netif_t *netif=nullptr;
bool eventReady=false, driver=false, running=false, active=false;
std::atomic<int> result{0};
uint32_t channelSince=0;
unsigned channel=0,last=0;
int seen=0;
void scanDone(void*,esp_event_base_t,int32_t,void* payload){
    auto* event=static_cast<const wifi_event_sta_scan_done_t*>(payload);

    int expected=-2;
    result.compare_exchange_strong(expected,event && event->status==0 ? 1 : -1);
}
bool initNet(){
    if(!eventReady){
        if(esp_netif_init()!=ESP_OK)return false;
        auto rc=esp_event_loop_create_default();
        if(rc!=ESP_OK && rc!=ESP_ERR_INVALID_STATE)return false;
        if(esp_event_handler_register(WIFI_EVENT,WIFI_EVENT_SCAN_DONE,scanDone,nullptr)!=ESP_OK)return false;
        eventReady=true;
    }
    if(netif)return true;

    esp_netif_config_t cfg=ESP_NETIF_DEFAULT_WIFI_STA();
    netif=esp_netif_new(&cfg);
    if(!netif)return false;
    if(esp_netif_attach_wifi_station(netif)!=ESP_OK){

        esp_netif_destroy_default_wifi(netif);
        netif=nullptr;
        return false;
    }
    if(esp_wifi_set_default_wifi_sta_handlers()!=ESP_OK){
        esp_netif_destroy_default_wifi(netif);
        netif=nullptr;
        return false;
    }
    return true;
}
bool startChannel(uint32_t now){
    wifi_scan_config_t config{};
    config.channel=channel;
    config.scan_type=WIFI_SCAN_TYPE_ACTIVE;
    config.scan_time.active.min=70;
    config.scan_time.active.max=125;
    channelSince=now;
    result.store(-2);
    if(esp_wifi_scan_start(&config,false)==ESP_OK)return true;
    result.store(0);
    esp_wifi_clear_ap_list();
    return false;
}

void merge(AP (&rows)[maxAP],const wifi_ap_record_t& ap){
    if(!ap.ssid[0])return;
    AP next{};
    std::memcpy(next.label,ap.ssid,32);
    next.db=ap.rssi;
    next.open=ap.authmode==WIFI_AUTH_OPEN;
    int slot=0;
    while(slot<seen && std::strcmp(rows[slot].label,next.label))++slot;
    if(slot<seen){
        if(rows[slot].db>=next.db)return;
    }else if(seen==int(maxAP)){
        if(rows[seen-1].db>=next.db)return;
        slot=seen-1;
    }else ++seen;
    while(slot>0 && rows[slot-1].db<next.db){
        rows[slot]=rows[slot-1];
        --slot;
    }
    rows[slot]=next;
}
}
bool start(){
    if(running)return true;
    if(driver && !stop())return false;
    if(!initNet())return false;
    wifi_init_config_t cfg=WIFI_INIT_CONFIG_DEFAULT();

    cfg.static_tx_buf_num=0;
    cfg.dynamic_tx_buf_num=12;
    cfg.tx_buf_type=1;
    cfg.cache_tx_buf_num=4;
    cfg.static_rx_buf_num=4;
    cfg.dynamic_rx_buf_num=12;
    cfg.rx_ba_win=6;
    cfg.mgmt_sbuf_num=16;

    cfg.csi_enable=WIFI_CSI_ENABLED;
    cfg.nvs_enable=0;
    driver=esp_wifi_init(&cfg)==ESP_OK;
    if(!driver || esp_wifi_set_storage(WIFI_STORAGE_RAM)!=ESP_OK ||
       esp_wifi_set_mode(WIFI_MODE_STA)!=ESP_OK || !resume()){
        stop();
        return false;
    }
    return true;
}
bool started(){return running;}
bool stop(){
    if(!pause())return false;
    if(driver && esp_wifi_deinit()!=ESP_OK)return false;
    driver=false;
    if(netif){esp_netif_destroy_default_wifi(netif);netif=nullptr;}
    return true;
}
bool pause(){
    if(!running)return true;
    scanCancel();
    if(esp_wifi_stop()!=ESP_OK)return false;
    running=false;
    return true;
}
bool resume(){
    if(running)return true;
    if(!driver || esp_wifi_start()!=ESP_OK)return false;
    running=true;
    return true;
}
void disconnect(){
    if(!running)return;
    esp_wifi_disconnect();
    wifi_config_t blank{};
    esp_wifi_set_config(WIFI_IF_STA,&blank);
}
static uint8_t preferred=0;
void hint(uint8_t channel,const uint8_t*){preferred=channel<=14?channel:0;}
bool connect(const char* name,const char* password){
    if(!running || !name || !name[0] || !password ||
       std::strlen(name)>32 || std::strlen(password)>64)return false;
    scanCancel();
    esp_wifi_disconnect();
    wifi_config_t cfg{};
    std::memcpy(cfg.sta.ssid,name,std::strlen(name));
    std::memcpy(cfg.sta.password,password,std::strlen(password));

    cfg.sta.channel=preferred;preferred=0;
    cfg.sta.scan_method=WIFI_FAST_SCAN;
    cfg.sta.threshold.rssi=-127;
    cfg.sta.threshold.authmode=password[0]?WIFI_AUTH_WPA2_PSK:WIFI_AUTH_OPEN;
    cfg.sta.sort_method=WIFI_CONNECT_AP_BY_SIGNAL;
    cfg.sta.pmf_cfg.capable=true;
    bool ok=esp_wifi_set_config(WIFI_IF_STA,&cfg)==ESP_OK;
    for(volatile auto& b:cfg.sta.password)b=0;
    return ok && reconnect();
}
bool reconnect(){return running && esp_wifi_connect()==ESP_OK;}
bool online(int& strength,char (&name)[33],char (&ip)[17]){
    if(!running || !netif)return false;
    wifi_ap_record_t info{};
    esp_netif_ip_info_t address{};
    if(esp_wifi_sta_get_ap_info(&info)!=ESP_OK || esp_netif_get_ip_info(netif,&address)!=ESP_OK ||
       !address.ip.addr)return false;
    strength=info.rssi>=-58?3:info.rssi>=-72?2:1;
    std::memcpy(name,info.ssid,32);name[32]=0;
    std::snprintf(ip,sizeof(ip),IPSTR,IP2STR(&address.ip));
    return true;
}
void scanCancel(){
    if(!active)return;
    active=false;
    result.store(0);
    esp_wifi_scan_stop();
    esp_wifi_clear_ap_list();
}
bool scanStart(uint32_t now){
    if(!running||active)return false;
    wifi_country_t country{};
    if(esp_wifi_get_country(&country)!=ESP_OK || !country.schan || !country.nchan ||
       unsigned(country.schan)+country.nchan>15)return false;
    channel=country.schan;last=channel+country.nchan-1;
    seen=0;
    active=startChannel(now);
    return active;
}
int scanPoll(uint32_t now,AP (&rows)[maxAP],int& count){
    if(!active)return -1;
    int event=result.load();
    if(event==-2 && uint32_t(now-channelSince)<1800)return 0;
    if(event!=1){scanCancel();return -1;}

    wifi_ap_record_t batch[maxAP]{};
    uint16_t n=maxAP;
    if(esp_wifi_scan_get_ap_records(&n,batch)!=ESP_OK || n>maxAP){
        scanCancel();
        return -1;
    }
    for(unsigned i=0;i<n;++i)merge(rows,batch[i]);
    if(++channel<=last){
        if(startChannel(now))return 0;
        scanCancel();
        return -1;
    }
    result.store(0);
    active=false;
    count=seen;
    return 1;
}
}
