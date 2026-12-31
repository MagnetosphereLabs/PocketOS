#include "Alternate.h"
#include <Arduino.h>
#include <esp_ota_ops.h>
#include <mbedtls/sha256.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>

namespace Alternate {
namespace {
enum Phase {Off, Inspect, Stage, Boot, Restart};
Phase phase;
const char *message = "Ready";
int fd = -1, progress;
const esp_partition_t* target;
esp_ota_handle_t handle;
bool openOTA, same;
uint32_t size, offset, restartAt;
constexpr size_t Block = 4096;
uint8_t* data;
mbedtls_sha256_context sha;
uint8_t expected[32];
unsigned matched;

constexpr char stem[] = "PocketOS.Cardputer-ADV/";
constexpr char ending[] = "TRIAL1";
constexpr unsigned tagSize = sizeof(stem)+sizeof(ending)-2;
void findTag(uint32_t n) {
    for (uint32_t i=0; matched<tagSize && i<n; ++i) {
        char c=matched<sizeof(stem)-1 ? stem[matched] : ending[matched-(sizeof(stem)-1)];
        if (data[i]==c) ++matched;
        else matched=data[i]==stem[0] ? 1u : 0u;
    }
}
void closeAll() {
    if (fd>=0) close(fd);
    fd=-1;
    if (openOTA) esp_ota_abort(handle);
    openOTA=false;
    free(data);
    data=nullptr;
    mbedtls_sha256_free(&sha);
}
void fail(const char* text) {
    closeAll();
    phase=Off;
    message=text;
}
bool safeLayout() {
#if CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE
    const auto* active=esp_ota_get_running_partition();
    const auto* selected=esp_ota_get_boot_partition();
    esp_ota_img_states_t state;
    if (!active || !selected || selected->address!=active->address ||
        esp_ota_get_state_partition(active,&state)!=ESP_OK ||
        (state!=ESP_OTA_IMG_VALID && state!=ESP_OTA_IMG_UNDEFINED)) return false;
    target=esp_ota_get_next_update_partition(active);
    return target && target->size==0x3f0000 && active->size==0x3f0000 &&
        ((active->address==0x10000 && target->address==0x400000) ||
         (active->address==0x400000 && target->address==0x10000));
#else
    return false;
#endif
}
bool digestStart() {
    mbedtls_sha256_init(&sha);
    return mbedtls_sha256_starts_ret(&sha,0)==0;
}
bool digestOK() {
    uint8_t result[32];
    return mbedtls_sha256_finish_ret(&sha,result)==0 && !memcmp(result,expected,32);
}
bool headerOK() {

    return data[0]==0xe9 && data[1]>0 && data[1]<=16 && (data[3]>>4)==3 &&
           data[12]==9 && data[13]==0 && data[23]==1 &&
           data[32]==0x32 && data[33]==0x54 && data[34]==0xcd && data[35]==0xab;
}
}

bool busy(){return phase!=Off;}
int percent(){return progress;}
const char* status(){return message;}
void cancel(){if(phase!=Restart) fail("Cancelled");}

void begin(){
    if(busy()) return;
    progress=0;
    if(!safeLayout()) return fail("Check boot slots");
    fd=open("/sd/Pocket/Data/Launch.bin",O_RDONLY);
    if(fd<0) return fail("Launch.bin missing");
    struct stat st{};
    if(fstat(fd,&st)!=0 || st.st_size<65536 || uint32_t(st.st_size)>target->size || st.st_size%16)
        return fail("Wrong image size");
    size=uint32_t(st.st_size);
    data=static_cast<uint8_t*>(malloc(Block+512));
    if(!data || !digestStart()) return fail("Low memory");
    same=true;
    offset=matched=0;
    phase=Inspect;
    message="Checking Launch.bin";
}

void tick(){
    if(phase==Off) return;
    if(phase==Restart){
        if(uint32_t(millis()-restartAt)>=350) ESP.restart();
        return;
    }
    if(phase==Boot){

        if(esp_ota_set_boot_partition(target)!=ESP_OK) return fail("Boot check failed");
        message="Starting trial";
        phase=Restart;
        progress=100;
        restartAt=millis();
        return;
    }

    uint32_t n=size-offset;
    if(n>Block) n=Block;
    if(read(fd,data,n)!=ssize_t(n)) return fail("Card read failed");
    const bool final=(offset+n==size);
    if(phase==Inspect){
        if(offset==0 && !headerOK()) return fail("Need ADV app image");
        findTag(n);
        for(uint32_t i=0; same && i<n; i+=512){
            uint32_t count=n-i>512 ? 512 : n-i;
            if(esp_partition_read(target,offset+i,data+Block,count)!=ESP_OK)
                return fail("Slot read failed");
            same=!memcmp(data+Block,data+i,count);
        }
    } else {
        if(esp_ota_write(handle,data,n)!=ESP_OK ||
           esp_partition_read(target,offset,data,n)!=ESP_OK)
            return fail("Flash write failed");
    }

    uint32_t body=offset<size-32 ? size-32-offset : 0;
    if(body>n) body=n;
    if(body && mbedtls_sha256_update_ret(&sha,data,body))return fail("Hash error");
    if(body<n){
        uint32_t pos=offset+body-(size-32);
        if(phase==Inspect) memcpy(expected+pos,data+body,n-body);
        else if(memcmp(expected+pos,data+body,n-body)) return fail("File changed");
    }
    offset+=n;
    progress=(phase==Inspect ? 0 : 49)+offset*49u/size;
    if(!final) return;
    if(!digestOK()) return fail("Bad SHA-256");
    if(phase==Inspect){
        if(matched!=tagSize) return fail("Not a trial app");
        if(!same){
            if(lseek(fd,0,SEEK_SET)!=0) return fail("Card seek failed");
            mbedtls_sha256_free(&sha);
            if(!digestStart()) return fail("Hash error");
            if(esp_ota_begin(target,OTA_WITH_SEQUENTIAL_WRITES,&handle)!=ESP_OK)
                return fail("Spare slot busy");
            openOTA=true;
            phase=Stage;
            message="Writing spare slot";
            offset=0;
            return;
        }
    } else {
        const esp_err_t ok=esp_ota_end(handle);
        openOTA=false;
        if(ok!=ESP_OK) return fail("Invalid trial image");
    }
    closeAll();
    phase=Boot;
    progress=99;
    message="Verifying slot";
}
}
