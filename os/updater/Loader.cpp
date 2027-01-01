#include <Arduino.h>
#include <USB.h>
#include <esp_random.h>
#include <esp_ota_ops.h>
#include <esp_image_format.h>
#include <esp_partition.h>
#include <esp_flash.h>
#include <esp_system.h>
#include <mbedtls/md.h>
#include <mbedtls/sha256.h>
#include <mbedtls/platform_util.h>
#include "Panel.h"
#include "USBStart.h"

extern "C" void __real_app_main();
extern "C" void __wrap_app_main(){
    Serial.enableReboot(false);
    __real_app_main();
}
#include "CardBackup.h"

namespace loader {
static usbstart::FirstAttach initial;
constexpr char Role[]="PocketOS.Cardputer-ADV/UPDATER4";
constexpr char MainTag[]="PocketOS.Cardputer-ADV/";
constexpr char Ask[]="POCKET-UPDATE/5 KEY?\n";
constexpr char Ready[]="POCKET-UPDATE/5 READY FULL SD2\n";
constexpr uint32_t Main=0x10000, Capacity=0x6ed000, Files=0x6fd000, Storage=0x0a3000, Self=0x7a0000, Reserve=0x50000;
constexpr uint32_t Sector=4096, Packet=2048, Flash=0x800000;
static_assert(Main+Capacity==Files && Files+Storage==Self && Self+Reserve==0x7f0000,"Flash bounds");
enum Phase { Idle, Offer, Session, Upload, Restart, Error };
Phase phase=Idle;
const esp_partition_t *app;
uint32_t currentSize, start, last, lastOffer, total, done, have, matched, filesMatched, lastPct;
bool issued, dumped, fullSent, canReturn, dirty, probed;
uint32_t sectors;
uint8_t secret[8], mac[6], wanted[32], installed[32];
alignas(4) uint8_t packet[Sector], head[Sector], scratch[Sector];
mbedtls_sha256_context sha;

bool layout(){
    const auto *run=esp_ota_get_running_partition(),*boot=esp_ota_get_boot_partition();
    app=esp_partition_find_first(ESP_PARTITION_TYPE_APP,ESP_PARTITION_SUBTYPE_APP_OTA_0,"app0");
    const auto *files=esp_partition_find_first(ESP_PARTITION_TYPE_DATA,ESP_PARTITION_SUBTYPE_DATA_FAT,"files");
    return files && files->address==Files && files->size==Storage &&
        run && boot && app && run->address==Self && run->size==Reserve &&
        run->subtype==ESP_PARTITION_SUBTYPE_APP_OTA_1 && !strcmp(run->label,"updater") &&
        boot->address==Self && boot->size==Reserve &&
        app->address==Main && app->size==Capacity;
}
bool sendBytes(const uint8_t *p,size_t n){
    uint32_t t=millis();
    while(n){
        if(!Serial || millis()-t>3500)return false;
        int avail=Serial.availableForWrite();
        if(avail<=0){delay(1);continue;}
        size_t part=size_t(avail)<n?size_t(avail):n;
        if(Serial.write(p,part)!=part)return false;
        p+=part;n-=part;t=millis();
    }
    return true;
}
bool sendChar(uint8_t b){return sendBytes(&b,1);}
void resetKey(){mbedtls_platform_zeroize(secret,sizeof secret);}

void forgetCard(){
    card::clear();
    mbedtls_platform_zeroize(head,512);
}
void fail(const char *reason,bool signal=true){
    if(phase==Restart)return;
    if(signal)sendChar('!');
    forgetCard();
    mbedtls_platform_zeroize(scratch,sizeof scratch);
    resetKey();mbedtls_sha256_free(&sha);
    phase=Error;last=millis();
    panel::render(reason,"Reconnect and retry",canReturn?-1:-2);
}
void offer(){
    forgetCard();resetKey();
    sectors=0;probed=issued=dumped=fullSent=false;have=matched=filesMatched=total=done=0;lastPct=101;
    phase=Offer;start=last=millis();lastOffer=start-350;
    panel::render(canReturn?"mglabs.dev/pocket":"Resume update",
                  "Press \"Connect & update\"",canReturn?-1:-2);
}

template<size_t N>
void match(const uint8_t *b,unsigned n,uint32_t &progress,const char (&suffix)[N]){
    constexpr size_t prefix=sizeof(MainTag)-1;
    for(unsigned i=0;i<n && progress<prefix+N-1;i++){
        const char c=progress<prefix?MainTag[progress]:suffix[progress-prefix];
        progress=b[i]==uint8_t(c)?progress+1:unsigned(b[i]=='P');
    }
}
void matchApp(const uint8_t *b,unsigned n){
    match(b,n,matched,"OTA1");
    match(b,n,filesMatched,"FILES4");
}
bool hasTags(){
    return matched==sizeof(MainTag)-1+4 && filesMatched==sizeof(MainTag)-1+6;
}
bool validMain(uint32_t expected=0){
    esp_image_metadata_t m{};
    const esp_partition_pos_t slot{Main,Capacity};
    if(esp_image_verify(ESP_IMAGE_VERIFY_SILENT,&slot,&m)!=ESP_OK ||
       m.image_len<65536 || m.image_len>Capacity || (expected&&m.image_len!=expected))return false;
    currentSize=m.image_len;return true;
}
bool inventory(){
    if(!validMain())return false;
    matched=filesMatched=0;
    mbedtls_sha256_init(&sha);
    if(mbedtls_sha256_starts_ret(&sha,0))return false;
    for(uint32_t pos=0;pos<currentSize;pos+=Sector){
        const auto n=currentSize-pos<Sector?currentSize-pos:Sector;
        if(esp_partition_read(app,pos,scratch,n)!=ESP_OK ||
           mbedtls_sha256_update_ret(&sha,scratch,n))return false;
        matchApp(scratch,n);
        if(!(pos%131072))delay(1);
    }
    return hasTags() && !mbedtls_sha256_finish_ret(&sha,installed);
}
void hex(char *out,const uint8_t *p,size_t n){
    constexpr char table[]="0123456789abcdef";
    while(n--){*out++=table[*p>>4];*out++=table[*p++&15];}*out=0;
}
void paired(){
    if(memcmp(packet,Ask,sizeof Ask-1)){fail("Reopen the installer");return;}
    char key[17],id[13],sum[65],line[152];
    esp_fill_random(secret,sizeof secret);
    hex(key,secret,sizeof secret);hex(id,mac,sizeof mac);hex(sum,installed,sizeof installed);
    int n=snprintf(line,sizeof line,"POCKET-UPDATE/5 KEY %s %s %u %s\n",key,id,currentSize,sum);
    bool ok=n>0 && n<int(sizeof line) && sendBytes((const uint8_t*)line,n);
    mbedtls_platform_zeroize(key,sizeof key);mbedtls_platform_zeroize(line,sizeof line);
    if(!ok){fail("Connection lost");return;}
    phase=Session;last=millis();have=0;issued=true;
}
void backup(){
    if(!canReturn || dumped || !currentSize){fail("Backup unavailable");return;}
    dumped=true;have=0;
    panel::render("Saving PocketOS","Keep USB-C connected",0);
    for(uint32_t pos=0;pos<currentSize;pos+=Sector){
        const auto n=currentSize-pos<Sector?currentSize-pos:Sector;
        if(esp_partition_read(app,pos,scratch,n)!=ESP_OK || !sendBytes(scratch,n)){
            fail("Backup interrupted");return;
        }
        if(!(pos%131072))panel::render("Saving PocketOS","Keep USB-C connected",int((pos+n)*100/currentSize));
    }
    panel::render("Checking backup","Keep USB-C connected",100);
    start=last=millis();
}

void fullBackup(){
    if(!issued || fullSent || !layout()){fail("Backup unavailable");return;}
    have=0;
    panel::render("Saving backup","Keep USB-C connected",0);
    mbedtls_sha256_init(&sha);
    bool ok=!mbedtls_sha256_starts_ret(&sha,0);
    for(uint32_t pos=0;ok && pos<Flash;pos+=Sector){
        ok=esp_flash_read(nullptr,scratch,pos,Sector)==ESP_OK &&
            !mbedtls_sha256_update_ret(&sha,scratch,Sector) && sendBytes(scratch,Sector);
        if(ok && !((pos+Sector)%131072)){
            panel::render("Saving backup","Keep USB-C connected",int((pos+Sector)*100/Flash));
            delay(1);
        }
    }
    uint8_t digest[32];
    ok=ok && !mbedtls_sha256_finish_ret(&sha,digest) && sendBytes(digest,sizeof digest);
    mbedtls_platform_zeroize(scratch,sizeof scratch);
    if(!ok){fail("Backup interrupted");return;}
    mbedtls_sha256_free(&sha);
    fullSent=true;
    panel::render("Checking backup","Keep USB-C connected",100);
    start=last=millis();
}

void reply(unsigned n){
    uint8_t digest[32];
    mbedtls_sha256_init(&sha);
    bool ok=!mbedtls_sha256_starts_ret(&sha,0) &&
       !mbedtls_sha256_update_ret(&sha,scratch,n) &&
       !mbedtls_sha256_finish_ret(&sha,digest);
    mbedtls_sha256_free(&sha);
    ok=ok && sendBytes(scratch,n) && sendBytes(digest,sizeof digest);
    mbedtls_platform_zeroize(scratch,n);
    if(!ok){fail("Backup interrupted");return;}
    have=0;start=last=millis();
}
void probeCard(){
    if(!issued || !fullSent || probed){fail("Check backup");return;}
    panel::render("Checking microSD","Keep USB-C connected",0);
    sectors=card::probe(head);
    memcpy(scratch,&sectors,4);
    reply(4);
    if(phase!=Session)return;
    if(sectors==UINT32_MAX){fail("Check microSD",false);return;}
    probed=true;
    panel::render(sectors?"Saving microSD":"Checking backup","Keep USB-C connected",sectors?0:100);
}

void cardError(const char *reason,uint32_t count){
    mbedtls_platform_zeroize(scratch,sizeof scratch);
    memcpy(scratch,packet+5,4);
    reply(5+512*count);
    if(phase==Session)fail(reason,false);
}
void readCard(){
    uint32_t lba;
    memcpy(&lba,packet+5,4);
    const uint32_t count=packet[9];
    if(!count || count>7){fail("Check card range");return;}
    if(!probed || lba>=sectors || count>sectors-lba){
        cardError("Check card range",count);return;
    }
    if(!card::read(lba,count,sectors,head,scratch+5)){
        cardError(card::changed?"Card changed":"Card read failed",count);return;
    }
    memcpy(scratch,packet+5,5);
    reply(5+512*count);
}
void header(){
    uint8_t tag[32];
    const auto *md=mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);

    if(!fullSent || !probed){fail("Backup required");return;}
    if(sectors ? !card::present(sectors,head,scratch) : card::probe(scratch)!=0){
        fail("Card changed");return;
    }
    forgetCard();
    mbedtls_platform_zeroize(scratch,512);
    if(!issued || !md || mbedtls_md_hmac(md,secret,8,packet,44,tag) ||
       memcmp(tag,packet+44,sizeof tag) || memcmp(packet,"POCKOTA5",8)){
        fail("Session changed");return;
    }
    issued=false;resetKey();
    memcpy(&total,packet+8,4);memcpy(wanted,packet+12,32);
    if(total<65536 || total>Capacity || !layout()){fail("Check PocketOS file");return;}
    mbedtls_sha256_init(&sha);
    if(mbedtls_sha256_starts_ret(&sha,0)){fail("Check failed");return;}
    phase=Upload;done=have=matched=filesMatched=0;last=millis();
    panel::render("Updating PocketOS","Keep USB-C connected",0);
    if(!sendChar('R'))fail("Connection lost");
}

bool put(uint32_t pos,const uint8_t *p,uint32_t n){
    if(pos>Capacity-Sector || pos%Sector || !n || n>Sector ||
       esp_partition_read(app,pos,scratch,n)!=ESP_OK)return false;
    if(!memcmp(p,scratch,n))return true;
    canReturn=false;dirty=true;
    return esp_partition_erase_range(app,pos,Sector)==ESP_OK &&
           esp_partition_write(app,pos,p,n)==ESP_OK &&
           esp_partition_read(app,pos,scratch,n)==ESP_OK && !memcmp(p,scratch,n);
}
void startMain(bool updated){
    if(!layout() || esp_ota_set_boot_partition(app)!=ESP_OK){
        fail("Boot check failed");return;
    }
    phase=Restart;last=millis();
    if(updated)sendChar('V');
    panel::render(updated?"Update complete":"Returning to PocketOS","Restarting",100);
}
void chunk(){
    const uint32_t base=done;
    if(!base && (packet[0]!=0xe9 || packet[12]!=9 || packet[13] || packet[23]!=1)){
        fail("Invalid PocketOS file");return;
    }
    if(!base)memcpy(head,packet,Sector);
    else if(!put(base,packet,have)){fail("Write check failed");return;}
    const auto *checked=base?scratch:head;
    matchApp(checked,have);
    if(mbedtls_sha256_update_ret(&sha,checked,have)){fail("Check failed");return;}
    done+=have;have=0;
    uint32_t pct=100*done/total;
    if(lastPct!=pct){lastPct=pct;panel::render("Updating PocketOS","Keep USB-C connected",pct);}
    if(done<total){if(!sendChar('+'))fail("Connection lost");return;}
    uint8_t digest[32];
    bool ok=!mbedtls_sha256_finish_ret(&sha,digest)&&!memcmp(wanted,digest,32);
    mbedtls_sha256_free(&sha);
    if(!ok || !hasTags()){fail("Check failed");return;}
    if(!put(0,head,Sector) || !validMain(total)){fail("Image check failed");return;}
    canReturn=true;dirty=false;memcpy(installed,digest,32);
    startMain(true);
}
void step(){
    uint32_t now=millis();
    if(phase==Idle)return;
    if(phase==Restart){if(now-last>650)esp_restart();return;}
    if(phase!=Upload && canReturn && (panel::back() || now-start>=300000)){
        initial.stop();
        startMain(false);return;
    }
    if(phase==Error){
        if(now-last>=1800){
            for(int i=0;i<4096&&Serial.available();++i)Serial.read();
            if(dirty){currentSize=0;memset(installed,0,32);}
            offer();
        }
        return;
    }
    if(phase!=Offer && (!Serial || now-last>(phase==Session?(fullSent?300000u:60000u):15000u))){
        fail("Transfer paused");return;
    }
    int n=Serial.available();
    if(phase!=Offer||have||n||Serial)initial.stop();
    else{
        initial.resume();
        if(initial.stalled()&&!Serial&&!Serial.available()&&!tud_mounted()&&initial.canRetry()){
            if(initial.silent())initial.release();
            else if(usbstart::detach()){
                initial.cancel();
                delay(800);
                if(!usbstart::attach(true))usbstart::attach();
            }
            return;
        }
    }
    if(n<=0){
        if(phase==Offer && Serial && now-lastOffer>=350){
            lastOffer=now;sendBytes((const uint8_t*)Ready,sizeof Ready-1);
        }
        return;
    }
    uint32_t need=phase==Offer?sizeof Ask-1:phase==Session?(have<5?5:!memcmp(packet,"DISK\n",5)?10:76):
          (total-done<Sector?total-done:Sector);
    if(phase==Upload && have<Packet && need>Packet)need=Packet;
    int got=Serial.read(packet+have,(unsigned(n)>need-have)?need-have:n);
    if(got<=0)return;
    have+=got;last=now;
    if(have!=need)return;
    if(phase==Offer)paired();
    else if(phase==Session){
        if(have==5){
            if(!memcmp(packet,"READ\n",5))backup();
            else if(!memcmp(packet,"FULL\n",5))fullBackup();
            else if(!memcmp(packet,"CARD\n",5))probeCard();
        }
        else if(have==10)readCard();
        else header();
    }else if(have==Packet && total-done>Packet){
        if(!sendChar('+'))fail("Connection lost");
    }else chunk();
}
}
void setup(){
    using namespace loader;
    panel::begin();

    if(!layout() || (*(const volatile char*)Role)!='P' || esp_efuse_mac_get_default(mac)!=ESP_OK){
        panel::render("Check system layout","Back up & install via G0",-2);return;
    }
    Serial.enableReboot(false);
    if(Serial.setRxBufferSize(4096)<Packet){panel::render("USB unavailable","Use G0 recovery",-2);return;}
    panel::render("PocketOS update","Checking your device",0);

    const bool held=tud_inited()&&!tud_connected()&&!tud_mounted()&&!tud_suspended()&&
                    !tud_task_event_ready()&&!Serial&&!Serial.available()&&usbstart::detach();
    const uint32_t offAt=millis();
    canReturn=inventory();
    mbedtls_sha256_free(&sha);
    if(!canReturn){currentSize=0;memset(installed,0,32);}
    if(held){
        const uint32_t elapsed=millis()-offAt;
        if(elapsed<420)delay(420-elapsed);
        if(!usbstart::attach())usbstart::attach();
    }
    initial.start();
    offer();
}
void loop(){
    loader::step();
    if(!Serial.available())delay(1);
}
