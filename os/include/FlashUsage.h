#pragma once
#include <cstdint>
#include <esp_ota_ops.h>
#include <esp_image_format.h>

namespace flashusage {

constexpr uint32_t updaterStart=0x7a0000u, updaterSize=0x50000u, osSize=0x6ed000u, filesStart=0x6fd000u, filesSize=0x0a3000u;
static_assert(0x10000u+osSize==filesStart);
static_assert(filesStart+filesSize==updaterStart);
static_assert(updaterStart+updaterSize==0x7f0000u);
struct Usage {
 uint32_t total=0,used=0,free=0,image=0,system=0,settings=0,reserve=0,files=0;
};
inline Usage layout(uint32_t start,uint32_t slot,uint32_t image,
                    uint32_t settingsStart,uint32_t settingsSize){
 constexpr uint32_t first=0x10000u, end=0x7f0000u;
 if(!image||image>slot||settingsStart!=end||settingsSize!=0x10000u)return {};
 const bool legacy=slot==0x3f0000u&&(start==first||start==first+slot);
 const bool withUpdater=start==first&&slot==osSize;
 const bool usb37=start==first&&slot==updaterStart-first;
 if(!withUpdater&&!usb37&&!legacy&&(start!=first||slot!=end-first))return {};
 const uint32_t total=end+settingsSize,free=slot-image;
 return {total,total-free,free,image,first,settingsSize,legacy?slot:(withUpdater||usb37)?updaterSize:0u,withUpdater?filesSize:0u};
}
inline Usage measure(){
 const auto* slot=esp_ota_get_running_partition();
 const auto* settings=esp_partition_find_first(ESP_PARTITION_TYPE_DATA,ESP_PARTITION_SUBTYPE_DATA_NVS,"settings");
 if(!slot||!settings)return {};
 const esp_partition_pos_t part{slot->address,slot->size};
 esp_image_metadata_t image{};

 if(esp_image_get_metadata(&part,&image)!=ESP_OK)return {};
 return layout(slot->address,slot->size,image.image_len,settings->address,settings->size);
}
inline const Usage& current(){

 static const Usage usage=measure();
 return usage;
}
}
