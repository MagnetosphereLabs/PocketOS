#include "Files.h"
#include "FilePolicy.h"
#include "FlashUsage.h"
#include <Arduino.h>
#include "SharedJobs.h"
#include <atomic>
#include <algorithm>
#include <esp_vfs_fat.h>
#include <diskio_impl.h>
#include <diskio_wl.h>
#include <memory>
#include <new>

namespace pocketfiles {
namespace {
char volume[3]{};
bool haveCard=false;
std::atomic<bool> online{false};
portMUX_TYPE lock=portMUX_INITIALIZER_UNLOCKED;
Usage cached{};
uint32_t changes=0;
wl_handle_t wl=WL_INVALID_HANDLE;
constexpr uint32_t cluster=4096;
constexpr char Internal[]="/flash";
bool erased(const esp_partition_t* p){
 alignas(4) uint32_t data[256];
 for(size_t i=0;i<p->size;i+=sizeof data){
   if(esp_partition_read(p,i,data,sizeof data)!=ESP_OK)return false;
   for(auto v:data)if(v!=UINT32_MAX)return false;
   if((i&0x1ffff)==0)delay(1);
 }
 return true;
}
bool mount(){
 const auto *part=esp_partition_find_first(ESP_PARTITION_TYPE_DATA,ESP_PARTITION_SUBTYPE_DATA_FAT,"files");
 const auto *run=esp_ota_get_running_partition();
 if(!run || run->address!=0x10000 || run->size!=flashusage::osSize ||
    !part || part->address!=flashusage::filesStart || part->size!=flashusage::filesSize)return false;
 BYTE drv=0xff;
 if(ff_diskio_get_drive(&drv)!=ESP_OK || drv>1 || (haveCard && drv==0))return false;
 esp_vfs_fat_mount_config_t cfg{};

 cfg.format_if_mount_failed=erased(part);
 cfg.max_files=2;
 cfg.allocation_unit_size=cluster;
 if(esp_vfs_fat_spiflash_mount(Internal,"files",&cfg,&wl)!=ESP_OK)return false;
 if(ff_diskio_get_pdrv_wl(wl)!=drv||wl_sector_size(wl)!=cluster)return false;
 volume[0]=char('0'+drv);volume[1]=':';
 return true;
}
bool capacity(Usage& u){
 DWORD freeCount=0;FATFS* fs=nullptr;
 if(f_getfree(volume,&freeCount,&fs)!=FR_OK || !fs || fs->n_fatent<3 ||
   fs->pdrv!=volume[0]-'0'||fs->csize!=1||freeCount>fs->n_fatent-2)return false;
 u.total=uint64_t(fs->n_fatent-2)*cluster;
 u.free=uint64_t(freeCount)*cluster;u.used=u.total-u.free;
 return u.total<=flashusage::filesSize;
}
void formatPath(char* path,const char* dir){snprintf(path,120,"%s/Pocket%s",volume,dir);}
bool safeDir(const char* path,bool create){
 FILINFO info{};
 auto rc=f_stat(path,&info);
 if(rc==FR_NO_FILE && create && f_mkdir(path)==FR_OK)rc=f_stat(path,&info);
 return rc==FR_OK && (info.fattrib&AM_DIR) && !(info.fattrib&(AM_HID|AM_SYS|AM_RDO)) &&
   !strcasecmp(info.fname,strrchr(path,'/')+1);
}
bool directory(const char* dir){
 char path[120];formatPath(path,dir);return safeDir(path,true);
}

struct Counter {
 Usage u{};
 FF_DIR dir{};
 unsigned folder=0;
 bool open=false;
 bool close(){
   if(!open)return true;
   open=false;
   return f_closedir(&dir)==FR_OK;
 }
 ~Counter(){close();}
 bool next(){
   const char* names[]={"/apps","/Data/Notes","/Data/Arcade","/Data"};
   uint64_t* groups[]={&u.apps,&u.notes,&u.games,&u.games};
   unsigned left=20;
   FILINFO info{};
   while(folder<4&&left--){
     if(!open){
       char path[120];formatPath(path,names[folder]);
       dir={};
       auto result=f_opendir(&dir,path);
       if(result==FR_NO_PATH||result==FR_NO_FILE){++folder;continue;}
       if(result!=FR_OK)return false;
       open=true;
     }
     if(f_readdir(&dir,&info)!=FR_OK)return false;
     if(!info.fname[0]){
       if(!close())return false;
       ++folder;continue;
     }
     if(info.fattrib&AM_DIR)continue;
     if(folder!=3 || !strcasecmp(info.fname,"Bricks.txt")||!strcasecmp(info.fname,"Bricks.PKT"))
        *groups[folder]+=((uint64_t(info.fsize)+cluster-1)/cluster)*cluster;
   }
   if(folder<4)return true;
   if(!capacity(u)||u.apps+u.notes+u.games>u.used)return false;
   u.other=u.used-u.apps-u.notes-u.games;u.valid=true;return false;
 }
};
Usage measure(){
 Counter c;
 while(c.next())delay(1);
 return c.u.valid?c.u:Usage{};
}
void inspect(void*){
 static std::unique_ptr<Counter> scan;
 static uint32_t generation=0;
 for(;;){
   if(!scan){
     portENTER_CRITICAL(&lock);generation=changes;portEXIT_CRITICAL(&lock);
     scan.reset(new(std::nothrow) Counter{});
   }
   if(scan&&scan->next()){
#if POCKET_SHARED_IO
     if(storage04::jobs.post(storage04::FlashUsage,inspect))return;
#else
     continue;
#endif
   }
   const Usage next=scan&&scan->u.valid?scan->u:Usage{};
   scan.reset();
   portENTER_CRITICAL(&lock);
   bool again=changes!=generation;
   cached=next;cached.scanning=again;
   portEXIT_CRITICAL(&lock);
   if(!again)break;
 }
#if !POCKET_SHARED_IO
 vTaskDelete(nullptr);
#endif
}

struct Copy {
 FIL io{};
 uint8_t bytes[4096];
 bool read(const char* path,UINT n,bool compare){
   if(n>sizeof bytes || f_open(&io,path,FA_READ)!=FR_OK)return false;
   bool ok=f_size(&io)==n;
   uint8_t tmp[256];
   for(UINT off=0;ok&&off<n;){
     UINT want=std::min<UINT>(n-off,sizeof tmp),got=0;
     ok=f_read(&io,compare?tmp:bytes+off,want,&got)==FR_OK && got==want &&
       (!compare||!memcmp(tmp,bytes+off,got));
     off+=want;
   }
   return f_close(&io)==FR_OK&&ok;
 }
 void import(const char* dir,const FILINFO& info,int kind){
   const char* leaf=info.fname;
   const unsigned n=info.fsize;
   if(info.fattrib&(AM_DIR|AM_HID|AM_SYS|AM_RDO)||n>sizeof bytes)return;
   if(kind==0 && (!filepolicy::note(leaf)||n>2048))return;
   if(kind==1 && (!filepolicy::app(leaf)||!n))return;
   if(kind==2 && (!filepolicy::score(leaf)||n!=28))return;
   if(kind==3 && (strcasecmp(leaf,"Bricks.txt")||n<671||n>744))return;
   char dst[120],src[120],aux[132];
   snprintf(src,sizeof src,"0:/Pocket%s/%.64s",dir,leaf);
   strcpy(dst,src);dst[0]=volume[0];
   FILINFO probe{};
   if(f_stat(dst,&probe)!=FR_NO_FILE || !room(n))return;
   if(kind==0){
     snprintf(aux,sizeof aux,"%s.PBK",src);if(f_stat(aux,&probe)!=FR_NO_FILE)return;
     aux[0]=volume[0];if(f_stat(aux,&probe)!=FR_NO_FILE)return;
   }
   if(!read(src,n,false))return;
   if(kind==0&&!filepolicy::goodText(bytes,n))return;
   if(kind==1 && memchr(bytes,0,n))return;
   if(kind==2){
     uint32_t hash=2166136261u,check=0;memcpy(&check,bytes+24,4);
     for(int i=0;i<24;i++)hash=(hash^bytes[i])*16777619u;
     if(memcmp(bytes,"POCKREC1",8)||hash!=check)return;
   }
   snprintf(aux,sizeof aux,"%s/Pocket%s/I%07x.TMP",volume,dir,unsigned(esp_random()&0xfffffff));
   if(f_open(&io,aux,FA_WRITE|FA_CREATE_NEW)!=FR_OK)return;
   UINT put=0;
   bool ok=f_write(&io,bytes,n,&put)==FR_OK && put==n && f_sync(&io)==FR_OK;
   if(f_close(&io)!=FR_OK)ok=false;
   if(!ok||!read(aux,n,true)||f_rename(aux,dst)!=FR_OK){f_unlink(aux);return;}
   if(kind==0 && read(dst,n,true) && read(src,n,true))f_unlink(src);
 }
 void scan(const char* name,int kind){
   char path[120];snprintf(path,sizeof path,"0:/Pocket%s",name);
   FF_DIR d{};
   if(!safeDir(path,false)||f_opendir(&d,path)!=FR_OK)return;
   FILINFO f{};
   for(int i=0;i<1024 && f_readdir(&d,&f)==FR_OK && *f.fname;i++){
     import(name,f,kind);
     if(i%12==0)delay(1);
   }
   f_closedir(&d);
 }
};
}
bool ready(){return online.load();}
bool sd(){return haveCard;}
const char* drive(){return ready()?volume:"";}
bool room(size_t bytes){
 Usage u{};
 return ready()&&capacity(u)&&filepolicy::fits(u.total,u.free,bytes,cluster);
}
Usage usage(){
 portENTER_CRITICAL(&lock);Usage result=cached;portEXIT_CRITICAL(&lock);return result;
}
void refresh(){
 if(!ready())return;
 portENTER_CRITICAL(&lock);
 ++changes;
 bool run=!cached.scanning;
 cached.scanning=true;
 portEXIT_CRITICAL(&lock);
#if POCKET_SHARED_IO
 if(run && !storage04::jobs.post(storage04::FlashUsage,inspect)){
#else
 if(run && xTaskCreatePinnedToCore(inspect,"Flash usage",7168,nullptr,1,nullptr,1)!=pdPASS){
#endif
   portENTER_CRITICAL(&lock);cached.scanning=false;portEXIT_CRITICAL(&lock);
 }
}
void begin(bool mounted){
 haveCard=mounted;
 if(!mount()||!directory("")||!directory("/Data")||!directory("/Data/Notes")||
    !directory("/Data/Arcade")||!directory("/apps"))return;
 online.store(true);
 if(mounted && safeDir("0:/Pocket",false)){
   std::unique_ptr<Copy> op(new(std::nothrow) Copy);
   if(op){
#if !defined(ARDUINO_ARCH_ESP32)

     if(safeDir("0:/Pocket/Data",false)){
       op->scan("/Data/Notes",0);op->scan("/Data/Arcade",2);op->scan("/Data",3);
     }
#endif
     op->scan("/apps",1);
   }
 }
 const Usage u=measure();
 portENTER_CRITICAL(&lock);cached=u;portEXIT_CRITICAL(&lock);
}
}
