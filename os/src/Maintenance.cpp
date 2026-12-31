#include "Maintenance.h"
#include "ResetPlan.h"
#include "FlashUsage.h"
#include <M5Cardputer.h>
#include <esp_ota_ops.h>
#include <esp_system.h>
#include <nvs_flash.h>
#include <ff.h>
#include <memory>
#include <new>
#include <strings.h>
#include <sys/time.h>
namespace maintenance {
namespace {
using namespace resetplan;
RTC_NOINIT_ATTR Request pending;
struct Targets {const esp_partition_t *files,*settings,*nvs;};
bool targets(Targets& t){
 const auto* running=esp_ota_get_running_partition();
 if(!running||running->address!=0x10000||running->size!=flashusage::osSize)return false;
 t.files=esp_partition_find_first(ESP_PARTITION_TYPE_DATA,ESP_PARTITION_SUBTYPE_DATA_FAT,"files");
 t.settings=esp_partition_find_first(ESP_PARTITION_TYPE_DATA,ESP_PARTITION_SUBTYPE_DATA_NVS,"settings");
 t.nvs=esp_partition_find_first(ESP_PARTITION_TYPE_DATA,ESP_PARTITION_SUBTYPE_DATA_NVS,"nvs");
 return t.files&&t.settings&&t.nvs&&t.files->address==flashusage::filesStart&&
   t.files->size==flashusage::filesSize && t.settings->address==0x7f0000&&
   t.settings->size==0x10000 && t.nvs->address==0x9000 && t.nvs->size==0x5000;
}
void notice(const char* title,const char* detail){
 auto& d=M5.Display;
 d.fillScreen(0);d.setTextDatum(middle_center);
 d.setFont(&fonts::Font2);
 d.setTextColor(0x75ff,0);d.drawString(title,120,36);
 d.setTextColor(0xffff,0);d.drawString(detail,120,65);
 d.setBrightness(105);
}
void progress(unsigned pct){
 static unsigned last=101;
 if(pct>100||pct==last)return;
 last=pct;
 M5.Display.fillRoundRect(25,91,190,6,3,0x2126);
 if(pct)M5.Display.fillRoundRect(25,91,(190*pct+50)/100,6,3,0x75ff);
}
[[noreturn]] void finish(const char* label,bool good){
 notice(label,good?"Restarting PocketOS":"Check Storage after restart");
 delay(good?1350:4500);
 esp_restart();
}

struct Tree {
 struct Level{FF_DIR dir;size_t end;};
 Level stack[12]{};
 char path[300]{};
 FILINFO file{};
 unsigned depth=0;
 bool isDir(const char* name){
   return (file.fattrib&AM_DIR) && !(file.fattrib&(AM_RDO|AM_SYS|AM_HID)) &&
     !strcasecmp(file.fname,name);
 }
 bool openDir(){
   if(depth>=12 || f_opendir(&stack[depth].dir,path)!=FR_OK)return false;
   stack[depth++].end=strlen(path);
   return true;
 }
 ~Tree(){while(depth)f_closedir(&stack[--depth].dir);}
 bool walk(const char* sub,bool erase){
   snprintf(path,sizeof path,"0:/Pocket/%s",sub);
   auto rc=f_stat(path,&file);
   if(rc==FR_NO_FILE||rc==FR_NO_PATH)return true;
   if(rc!=FR_OK||!isDir(sub)||!openDir())return false;
   unsigned steps=0;
   while(depth){
     auto& slot=stack[depth-1];
     path[slot.end]=0;
     if(++steps>32768 || f_readdir(&slot.dir,&file)!=FR_OK)return false;
     if(!*file.fname){
       --depth;
       if(f_closedir(&slot.dir)!=FR_OK || (erase&&f_unlink(path)!=FR_OK))return false;
     }else{
       if((file.fattrib&(AM_RDO|AM_HID|AM_SYS))||!component(file.fname)||
          slot.end+strlen(file.fname)+2>sizeof path)return false;
       path[slot.end]='/';strcpy(path+slot.end+1,file.fname);
       if(file.fattrib&AM_DIR){if(!openDir())return false;}
       else if(erase && f_unlink(path)!=FR_OK)return false;
     }
     if(steps%12==0)delay(1);
   }
   return true;
 }
 bool clean(){
   auto rc=f_stat("0:/Pocket",&file);
   if(rc==FR_NO_FILE||rc==FR_NO_PATH)return true;
   if(rc!=FR_OK||!isDir("Pocket"))return false;
   for(bool erase:{false,true})
     for(auto name:{"Data","apps","Swap","Private","Voice","Home"})if(!walk(name,erase))return false;
   return true;
 }
};

struct Namespace {
 nvs_handle_t handle=0;
 bool open=false;
 bool begin(const char* name,nvs_open_mode_t mode){
  open=nvs_open_from_partition("settings",name,mode,&handle)==ESP_OK;
  return open;
 }
 ~Namespace(){if(open)nvs_close(handle);}
};
bool verified(const identityreset::Hold& h){
 if(h.keep)return identityreset::matches(h);
 Namespace ns;size_t n=0;
 if(nvs_flash_init_partition("settings")!=ESP_OK||!ns.begin("lock50",NVS_READONLY))return false;

 for(auto key:{"netid","hosts915","n9151","n9152","n9153"})
  if(nvs_get_blob(ns.handle,key,nullptr,&n)!=ESP_ERR_NVS_NOT_FOUND)return false;
 return true;
}
bool clearNamespace(const char* name){
 Namespace ns;
 return ns.begin(name,NVS_READWRITE)&&nvs_erase_all(ns.handle)==ESP_OK&&nvs_commit(ns.handle)==ESP_OK;
}
bool clearSettings(const identityreset::Hold& h){
 if(!h.keep)return verified(h)&&nvs_flash_erase_partition("settings")==ESP_OK;
 if(!identityreset::matches(h))return false;
 {
  Namespace ns;
  if(!ns.begin("lock50",NVS_READWRITE))return false;
  for(const char* record:{"wire","pwBook1"}){
   auto result=nvs_erase_key(ns.handle,record);
   if(result!=ESP_OK&&result!=ESP_ERR_NVS_NOT_FOUND)return false;
  }
  if(nvs_commit(ns.handle)!=ESP_OK)return false;
 }
 return clearNamespace("pocket")&&clearNamespace("cell-guard")&&
    identityreset::rotate(h)&&identityreset::matches(h);
}
void reset(const Request& r){
 Targets t{};
 if(!targets(t))finish("Reset unavailable",false);
 if(!verified(r.identity))finish("Check identity backup",false);
 notice("Factory reset","Do not turn off");
 if(r.withCard){
   uint8_t current[16];
   if(!storage::bootMount() || !storage::cardIdentity(current)||
      memcmp(current,r.id.cid,16))finish("Card changed. Cancelled",false);
   std::unique_ptr<Tree> tree(new(std::nothrow) Tree);
   if(!tree || !tree->clean())finish("SD reset incomplete",false);
 }
 progress(10);

 constexpr size_t batch=65536;
 for(size_t offset=0;offset<t.files->size;){

   const size_t left=t.files->size-offset,n=left<batch?left:batch;
   if(esp_partition_erase_range(t.files,offset,n)!=ESP_OK)finish("File reset incomplete",false);
   offset+=n;
   progress(10+offset*80/t.files->size);delay(1);
 }
 if(!clearSettings(r.identity) ||
    nvs_flash_erase()!=ESP_OK)finish("Settings reset incomplete",false);
 timeval zero{};settimeofday(&zero,nullptr);
 progress(100);finish("Factory reset complete",true);
}
}
bool available(bool format){
 if(!storage::ready())return false;
 if(format){storage::CardID id{};return storage::formatTarget(id);}
 uint8_t cid[16];
 return !storage::mounted() || storage::cardIdentity(cid);
}
const char* request(bool format){
 if(!available(format))return "Storage unavailable";
 Targets t{};if(!targets(t))return "Check system layout";
 Request next{};
 next.action=format?Format:Factory;
 next.withCard=storage::mounted()?1:0;
 if(format){
   if(!storage::formatTarget(next.id))return "Check microSD card";
 }else if(next.withCard && !storage::cardIdentity(next.id.cid))return "Check card identity";
 if(!format&&!identityreset::prepare(next.identity))return "Check identity backup";
 next.magic=Cookie;next.check=checksum(next);
 pending=next;__sync_synchronize();
 return nullptr;
}
void boot(){
 Request r{};
 if(!consume(pending,esp_reset_reason()==ESP_RST_SW,r))return;
 if(r.action==Factory)reset(r);
 Targets t{};
 if(!targets(t))finish("Format unavailable",false);
 notice("Formatting microSD","Do not turn off");
 auto result=storage::formatCard(r.id,progress);
 using R=storage::FormatResult;
 if(result==R::Done)finish("Card formatted",true);
 if(result==R::Changed)finish("Card changed. Cancelled",false);
 if(result==R::Unavailable)finish("Card unavailable",false);
 finish("Format incomplete",false);
}
}
