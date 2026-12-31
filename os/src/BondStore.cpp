#include "BondStore.h"
#include "PersonalSettings.h"
namespace ps = personal67;
extern "C" esp_err_t pocket_bond_write(nvs_handle_t h,const char* name,const void* value,size_t n){
 if(!value||n>256||!n)return ESP_ERR_INVALID_ARG;
 ps::Record r(n);
 if(!r.box)return ESP_ERR_NO_MEM;
 if(!r.transfer("bond",name,nullptr,value,n))return ESP_FAIL;
 return nvs_set_blob(h,name,r.box.get(),n+ps::overhead);
}
extern "C" esp_err_t pocket_bond_read(nvs_handle_t h,const char* name,void* value,size_t* size){
 if(!size)return ESP_ERR_INVALID_ARG;
 size_t bytes=0;
 auto rc=nvs_get_blob(h,name,nullptr,&bytes);
 if(rc!=ESP_OK)return rc;
 if(bytes<=ps::overhead||bytes>256+ps::overhead)return ESP_ERR_NVS_INVALID_LENGTH;
 const size_t n=bytes-ps::overhead;
 if(!value){*size=n;return ESP_OK;}
 if(*size<n)return ESP_ERR_NVS_INVALID_LENGTH;
 ps::Record r(n);
 if(!r.box)return ESP_ERR_NO_MEM;
 size_t retrieved=bytes;
 rc=nvs_get_blob(h,name,r.box.get(),&retrieved);
 if(rc!=ESP_OK)return rc;
 if(retrieved!=bytes||!r.transfer("bond",name,value,nullptr,n))return ESP_FAIL;
 *size=n;return ESP_OK;
}
