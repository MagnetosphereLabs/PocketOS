#include "MusicUSB.h"
#include <tusb.h>
#include <atomic>
#include <cstring>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include "USBStart.h"
#include "USBDetach.inc"
#if ARDUINO_USB_MSC_ON_BOOT || ARDUINO_USB_DFU_ON_BOOT || !ARDUINO_USB_CDC_ON_BOOT || !CFG_TUD_HID || !CFG_TUD_MSC
#error "Review the Pocket USB profile before changing the exposed interfaces"
#endif
extern "C" {
#if CFG_TUD_DFU

void dfu_moded_init(void) {}
void dfu_moded_reset(uint8_t) {}
uint16_t dfu_moded_open(uint8_t, tusb_desc_interface_t const*, uint16_t) { return 0; }
bool dfu_moded_control_xfer_cb(uint8_t, uint8_t, tusb_control_request_t const*) { return false; }
#endif
uint8_t const* __real_tud_descriptor_device_cb(void);
uint8_t const* __real_tud_descriptor_configuration_cb(uint8_t);
uint16_t const* __real_tud_descriptor_string_cb(uint8_t,uint16_t);
}

namespace pmusic::usb {
bool exchange(uint32_t lba,uint32_t offset,void* buffer,uint32_t n,bool write);
bool flushHost();
bool available();
void hostEject();
void hostReset();
namespace {
std::atomic<uint32_t> blocks{};

std::atomic<uint32_t> diskSense{};
void nextDiskCommand(){

 if(diskSense.load()){
  tud_msc_set_sense(0,0,0,0);
  diskSense.store(0);
 }
}
bool diskError(uint8_t lun,uint8_t key,uint8_t asc){
 tud_msc_set_sense(lun,key,asc,0);
 if(!lun)diskSense.store((uint32_t(key)<<8)|asc);
 return false;
}
bool diskIO(bool ok,uint8_t asc){
 if(ok){diskSense.store(0);return true;}
 if(!strcmp(error(),"microSD removed"))return diskError(0,SCSI_SENSE_NOT_READY,0x3a);
 return diskError(0,SCSI_SENSE_MEDIUM_ERROR,asc);
}

alignas(4) constexpr uint8_t config[]={
 9,TUSB_DESC_CONFIGURATION,32,0,1,1,0,0x80,250,
 TUD_MSC_DESCRIPTOR(0,0,1,0x81,64)
};
static_assert(sizeof(config)==32,"Review the storage descriptor");
alignas(4) uint8_t device[18];
bool prepare(){
 const auto orig=__real_tud_descriptor_device_cb();
 if(!orig||orig[0]!=sizeof device||orig[1]!=1||orig[7]!=64||orig[17]!=1)return false;
 memcpy(device,orig,sizeof device);

 device[2]=0;device[3]=2;
 device[4]=device[5]=device[6]=0;
 return true;
}
}
bool configured(){return blocks.load()&&tud_mounted();}
bool waitHostSense(){return diskSense.load()!=0;}
static usbstart::FirstAttach initial;
bool enumerationStalled(bool used){
 if(used)initial.stop();
 else initial.resume();
 return initial.stalled();
}
bool publish(uint32_t sectors,bool recovery){
 if(!tud_inited()||(sectors&&!blocks.load()&&!prepare()))return false;
 if(recovery){
  if(!initial.canRetry())return true;
  if(initial.silent()){initial.release();return true;}
 }else if(sectors&&blocks.load()&&initial.silent()){
  initial.replug();
  return true;
 }
 initial.cancel();
 if(!usbstart::detach()){
  if(!sectors)blocks.store(0);
  return false;
 }

 vTaskDelay(pdMS_TO_TICKS(sectors&&blocks.load()?800:420));
 if(!resetDetachedUSB()){blocks.store(0);usbstart::attach();return false;}
 diskSense.store(0);
 blocks.store(sectors);
 if(usbstart::attach(recovery)){
  if(sectors&&!recovery)initial.start();
  return true;
 }
 blocks.store(0);
 vTaskDelay(pdMS_TO_TICKS(100));
 tud_connect();
 return false;
}
}
#include "USBStall.inc"
extern "C" {
uint8_t const* __wrap_tud_descriptor_device_cb(){
 return pmusic::usb::blocks.load()?pmusic::usb::device:__real_tud_descriptor_device_cb();
}
uint8_t const* __wrap_tud_descriptor_configuration_cb(uint8_t index){
 if(!pmusic::usb::blocks.load())return __real_tud_descriptor_configuration_cb(index);
 if(index)return nullptr;

 if(!tud_mounted()){
  pmusic::usb::hostReset();
  pmusic::usb::diskSense.store(0);
  pmusic::usb::prepareDiskEndpoints();
 }
 return pmusic::usb::config;
}
uint16_t const* __wrap_tud_descriptor_string_cb(uint8_t index,uint16_t lang){
 if(pmusic::usb::blocks.load()&&(index==2||index==3)){

  static uint16_t reply[64];
  unsigned n=0;
  if(index==3){
   const auto id=__real_tud_descriptor_string_cb(index,lang);
   if(id&&(*id&255)>=2)for(unsigned i=1;i<(*id&255)/2&&n<54;i++){
    const auto c=id[i];
    if((c>='0'&&c<='9')||(c>='A'&&c<='Z')||(c>='a'&&c<='z'))reply[++n]=c;
   }
  }
  const bool drive=pmusic::usb::driveMode();
  const auto text=index==2?(drive?"Pocket Drive":"Pocket Music"):(drive?"DRIVE2":"MUSIC2");
  for(auto c=text;*c;c++)reply[++n]=*c;
  reply[0]=(TUSB_DESC_STRING<<8)|(2*n+2);return reply;
 }
 return __real_tud_descriptor_string_cb(index,lang);
}

void tud_msc_inquiry_cb(uint8_t,uint8_t vendor[8],uint8_t product[16],uint8_t rev[4]){
 pmusic::usb::nextDiskCommand();
 memcpy(vendor,"MG Labs ",8);memcpy(product,pmusic::usb::driveMode()?"Pocket Drive    ":"Pocket Music    ",16);memcpy(rev,"1.00",4);
}
int32_t tud_msc_request_sense_cb(uint8_t lun,void* dst,uint16_t cap){

 if(!dst||cap<18)return -1;
 auto* b=static_cast<uint8_t*>(dst);
 if(!lun){
  const auto code=pmusic::usb::diskSense.exchange(2);
  if(code>=256&&(b[0]&0x7f)==0x70&&(b[2]&15)==SCSI_SENSE_NOT_READY&&b[12]==0x3a&&!b[13]){
   b[2]=(b[2]&0xf0)|(code>>8);
   b[12]=uint8_t(code);
  }
 }
 return 18;
}
void tud_msc_scsi_complete_cb(uint8_t lun,const uint8_t cmd[16]){

 if(!lun){
  if(cmd[0]==0x03)pmusic::usb::diskSense.store(0);
  else if(cmd[0]==0x1a)pmusic::usb::nextDiskCommand();
 }
}
bool tud_msc_test_unit_ready_cb(uint8_t lun){
 if(!lun&&pmusic::usb::blocks.load()&&pmusic::usb::available()){
  pmusic::usb::nextDiskCommand();return true;
 }
 return pmusic::usb::diskError(lun,SCSI_SENSE_NOT_READY,0x3a);
}
void tud_msc_capacity_cb(uint8_t lun,uint32_t* count,uint16_t* bytes){
 *count=tud_msc_test_unit_ready_cb(lun)?pmusic::usb::blocks.load():0;*bytes=512;
}
bool tud_msc_start_stop_cb(uint8_t lun,uint8_t,bool start,bool load){
 if(lun)return false;
 pmusic::usb::nextDiskCommand();

 if(!start&&load&&pmusic::usb::available()){
  pmusic::usb::diskSense.store(1);
  if(!pmusic::usb::diskIO(pmusic::usb::flushHost(),0x0c))return false;
  pmusic::usb::hostEject();
 }
 return true;
}

static bool mscRange(uint8_t lun,uint32_t lba,uint32_t off,uint32_t n){
 if(!tud_msc_test_unit_ready_cb(lun))return false;
 const auto count=pmusic::usb::blocks.load();
 if(lba<count&&off<512&&n<=uint64_t(count-lba)*512-off)return true;
 return pmusic::usb::diskError(lun,SCSI_SENSE_ILLEGAL_REQUEST,0x21);
}
int32_t tud_msc_read10_cb(uint8_t lun,uint32_t lba,uint32_t off,void* p,uint32_t n){
 if(!mscRange(lun,lba,off,n))return -1;
 if(!n)return 0;
 pmusic::usb::diskSense.store(1);
 return pmusic::usb::diskIO(pmusic::usb::exchange(lba,off,p,n,false),0x11)?int32_t(n):-1;
}
int32_t tud_msc_write10_cb(uint8_t lun,uint32_t lba,uint32_t off,uint8_t* p,uint32_t n){
 if(!mscRange(lun,lba,off,n))return -1;
 if(!n)return 0;
 pmusic::usb::diskSense.store(1);
 return pmusic::usb::diskIO(pmusic::usb::exchange(lba,off,p,n,true),0x0c)?int32_t(n):-1;
}

int32_t tud_msc_scsi_cb(uint8_t lun,const uint8_t cmd[16],void* dst,uint16_t cap){
 if(!tud_msc_test_unit_ready_cb(lun))return -1;
 if(cmd[0]==0x1e)return 0;
 if(cmd[0]==0x35||cmd[0]==0x91){
  pmusic::usb::diskSense.store(1);
  return pmusic::usb::diskIO(pmusic::usb::flushHost(),0x0c)?0:-1;
 }
 uint8_t reply[32]{};
 uint32_t length=0,requested=0;
 if(cmd[0]==0x9e&&(cmd[1]&31)==0x10){
  const auto last=pmusic::usb::blocks.load()-1;
  for(unsigned i=0;i<4;i++){
   reply[7-i]=uint8_t(last>>(8*i));
   requested=(requested<<8)|cmd[10+i];
  }
  reply[10]=2;
  length=32;
 }else if(cmd[0]==0x5a&&(cmd[2]==8||cmd[2]==0x3f)&&!cmd[3]){

  length=28;requested=uint32_t(cmd[7])*256+cmd[8];
  reply[1]=length-2;reply[8]=8;reply[9]=18;reply[10]=4;
 }else{
  tud_msc_set_sense(lun,SCSI_SENSE_ILLEGAL_REQUEST,0x20,0);return -1;
 }
 if(length>requested)length=requested;
 if(length>cap)length=cap;
 if(length&&dst)memcpy(dst,reply,length);
 return length&&!dst?-1:int32_t(length);
}
}
