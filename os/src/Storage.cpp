#include <Arduino.h>
#include "SharedJobs.h"
#include <SPI.h>
#include <sd_diskio.h>
#include <esp_vfs_fat.h>
#include <diskio.h>
#include <driver/gpio.h>
#include <dirent.h>
#include <atomic>
#include <memory>
#include <new>
#include <cstring>
#include <strings.h>
#include "Storage.h"
#include "USBSDClock.h"
#include "CardFormat.h"
#ifdef ARDUINO
#include "Files.h"
#endif
#include <cstdlib>
#include "Virtual.h"
#include "PShell.h"

extern "C" char CRC7(const char*, int);
extern "C" unsigned short CRC16(const char*, int);

namespace storage {

bool checkLink(uint8_t drive,bool same,bool retry,uint32_t sector,uint32_t expected,int& speed,bool hold);
int usbTrial(uint8_t drive,uint32_t sector,uint32_t expected,int hz);
namespace {
constexpr int SckPin=40, MisoPin=39, MosiPin=14, CsPin=12;
constexpr const char* Volume="0:";
constexpr const char* Mount="/sd";
constexpr uint8_t Drive=0;
std::atomic<bool> done{false},ok{false},started{false};
std::atomic<bool> noWorker{false};
USBSDClock usbRate;
std::atomic<const char*> usbError{nullptr};
uint8_t identity[16]={};
cardformat::Layout layout;
struct VolumeIO {
    void (*pulse)(unsigned);
    uint32_t last;
    bool read(uint32_t at,uint8_t* data,unsigned n){
        return disk_read(Drive,data,at,n)==RES_OK;
    }
    bool write(uint32_t at,const uint8_t* data,unsigned n){
        return disk_write(Drive,data,at,n)==RES_OK;
    }
    bool sync(){return disk_ioctl(Drive,CTRL_SYNC,nullptr)==RES_OK;}
    void progress(unsigned n){if(pulse)pulse(n);}
    void yieldIfDue(){
        if(millis()-last>=24){delay(1);last=millis();}
    }
};
std::atomic<int> mhz{0};
uint32_t bootHash=0;
uint16_t mountId=0;
uint64_t bytes=0;
char mdate[13]="Not reported";
char diagnostic[26]="Starting";

FATFS* card=nullptr;
portMUX_TYPE usageMux=portMUX_INITIALIZER_UNLOCKED;
Usage report;
std::atomic<uint32_t> ticket{0};
bool wanted=false;

struct Geometry {
    uint32_t id, clusters, cached, bits, first, sectors, unit;
};
bool geometry(Geometry& v){
    if(!card || !ff_req_grant(card->sobj))return false;
    const auto type=card->fs_type;
    const uint32_t bits=type==FS_FAT32?32u:type==FS_FAT16?16u:type==FS_FAT12?12u:0u;
    v={card->id,card->n_fatent-2,card->free_clst,bits,card->fatbase,card->fsize,512u*card->csize};
    ff_rel_grant(card->sobj);
    return bits && v.unit && v.clusters && v.clusters<=0xffffff5u;
}

bool countFree(const Geometry& v,uint32_t job,uint32_t& freeCount,uint32_t& cursor){
    constexpr uint32_t Chunk=6;
    alignas(4) uint8_t data[Chunk*512];
    const uint32_t entries=v.clusters+2, batch=sizeof(data)*8/v.bits;
    const uint64_t need=(uint64_t(entries)*v.bits+4095)/4096;
    if(!v.first || need>v.sectors || uint64_t(v.first)+need>UINT32_MAX)return false;
    uint32_t yielded=millis();
    unsigned remaining=8;
    for(uint32_t base=cursor,lba=v.first+cursor/batch*Chunk;base<entries;base+=batch,lba+=Chunk){
        if(ticket.load()!=job)return false;
        const uint32_t n=entries-base<batch?entries-base:batch;
        const uint32_t sectors=(n*v.bits+4095)/4096;
        if(!ff_req_grant(card->sobj))return false;
        bool valid=card->id==v.id && card->fs_type && ticket.load()==job &&
                   disk_read(Drive,data,lba,sectors)==RES_OK;

        if(valid && card->wflag && card->winsect-lba<sectors)
            memcpy(data+(card->winsect-lba)*512,card->win,512);
        ff_rel_grant(card->sobj);
        if(!valid)return false;

        for(uint32_t i=base?0:2;i<n;++i){
            const uint8_t *p=data+i*v.bits/8;
            const unsigned lo=p[0]|(unsigned(p[1])<<8);
            if(v.bits==32)freeCount+=!(lo|p[2]|(p[3]&15u));
            else if(v.bits==16)freeCount+=!lo;
            else freeCount+=!((lo>>(i&1?4:0))&4095u);
        }
        cursor=base+n;
        if(!--remaining||millis()-yielded>=8){
            portENTER_CRITICAL(&usageMux);
            if(ticket.load()==job)report.progress=uint8_t(uint64_t(cursor)*99/entries);
            portEXIT_CRITICAL(&usageMux);
            break;
        }
    }
    return true;
}

struct Inspection {
    Usage u{};
    Geometry v{};
    FF_DIR dir{};
    const uint32_t job;
    unsigned folder=0,index=0;
    bool open=false,raw=false;
    uint32_t cursor=0,available=0;
    explicit Inspection(uint32_t id):job(id){
        if(!geometry(v))u.failed=true;
        else u.total=uint64_t(v.clusters)*v.unit;
    }
    void close(){
        if(open&&f_closedir(&dir)!=FR_OK)u.partial=true;
        open=false;
    }
    ~Inspection(){close();}
    void advance(){close();++folder;index=0;}

    bool next(){
        if(u.failed||ticket.load()!=job)return false;
        constexpr const char* paths[]={"0:/Pocket/apps","0:/Pocket/Data/Notes",
            "0:/Pocket/Data/Arcade","0:/Pocket/Swap","0:/Pocket/Data"};
        uint64_t* group[]={&u.apps,&u.notes,&u.games,&u.workspace,nullptr};
        FILINFO file{};
        for(int left=20;folder<5&&left--;){
            if(ticket.load()!=job)return false;
            if(!open){
                dir={};auto result=f_opendir(&dir,paths[folder]);
                if(result!=FR_OK){
                    if(result!=FR_NO_PATH&&result!=FR_NO_FILE)u.partial=true;
                    advance();continue;
                }
                open=true;
            }
            if(f_readdir(&dir,&file)!=FR_OK){u.partial=true;advance();continue;}
            if(!file.fname[0]){advance();continue;}
            if(index++==1024){u.partial=true;advance();continue;}
            if(file.fattrib&AM_DIR)continue;
            const auto amount=(uint64_t(file.fsize)+v.unit-1)/v.unit*v.unit;
            if(group[folder])*group[folder]+=amount;
            else if(!strcasecmp(file.fname,"Launch.bin"))u.apps+=amount;
            else if(!strcasecmp(file.fname,"Bricks.txt")||!strcasecmp(file.fname,"Bricks.PKT"))u.games+=amount;
        }
        if(folder<5)return true;
        const uint64_t classified=u.apps+u.notes+u.games+u.workspace;
        if(!raw){
            Geometry now{};
            if(ticket.load()!=job||!geometry(now)||v.id!=now.id)return false;
            available=now.cached;
            raw=available>v.clusters||(v.bits==32&&available==v.clusters)||
                classified>u.total-uint64_t(available)*v.unit;
            if(raw)available=0;
        }
        if(raw){
            if(!countFree(v,job,available,cursor))return false;
            if(cursor<v.clusters+2)return true;
        }
        u.free=uint64_t(available)*v.unit;
        u.used=u.total-u.free;
        if(classified>u.used){
            u.partial=true;
            u.apps=u.notes=u.games=u.workspace=0;
            u.other=u.used;
        }else u.other=u.used-classified;
        u.valid=true;
        return false;
    }
};
void inspect(void*){
    static std::unique_ptr<Inspection> scan;
    for(;;){
        const uint32_t job=ticket.load();
        portENTER_CRITICAL(&usageMux);
        bool run=wanted;
        portEXIT_CRITICAL(&usageMux);
        if(scan&&scan->job!=job)scan.reset();
        if(run&&!scan)scan.reset(new(std::nothrow) Inspection(job));
        if(run&&scan&&scan->next()){
#if POCKET_SHARED_IO
            if(storage04::jobs.post(storage04::SDUsage,inspect))return;
#else
            continue;
#endif
        }
        Usage u=scan?scan->u:Usage{};
        scan.reset();
        u.failed=!u.valid;
        portENTER_CRITICAL(&usageMux);
        const bool retry=wanted&&ticket.load()!=job;
        if(!retry){
            if(wanted)report=u;
            wanted=report.scanning=false;
        }
        portEXIT_CRITICAL(&usageMux);
        if(!retry)break;
    }
#if !POCKET_SHARED_IO
    vTaskDelete(nullptr);
#endif
}

bool fail(const char* stage, unsigned code){
    snprintf(diagnostic,sizeof diagnostic,"%s %u",stage,code);
    return false;
}

bool readCid(uint8_t (&cid)[16],uint32_t hz){
    char command[6]={0x4a,0,0,0,0,0};
    command[5]=char((uint8_t(CRC7(command,5))<<1)|1);
    SPI.beginTransaction(SPISettings(hz,MSBFIRST,SPI_MODE0));
    SPI.transfer(0xff);
    digitalWrite(CsPin,LOW);
    bool valid=false;

    uint32_t entered=millis();
    uint8_t ready;

    const bool usb=usbSessionActive();
    const unsigned wait=usb?(hz==4000000?500:150):200;
    do ready=SPI.transfer(0xff);
    while((usb?ready!=0xff:ready==0)&&millis()-entered<wait);
    if(ready==0xff){
        for(char b:command) SPI.transfer(uint8_t(b));
        uint8_t token=0xff;
        for(int i=0;i<10 && (token&0x80);++i) token=SPI.transfer(0xff);
        if(!token){
            uint32_t start=millis();
            do token=SPI.transfer(0xff); while(token==0xff && millis()-start<100);
            if(token==0xfe){
                for(auto& b:cid) b=SPI.transfer(0xff);
                uint16_t check=uint16_t(SPI.transfer(0xff))<<8;
                check|=SPI.transfer(0xff);
                valid=check==CRC16(reinterpret_cast<const char*>(cid),16);
            }
        }
    }
    digitalWrite(CsPin,HIGH);
    SPI.transfer(0xff);
    SPI.endTransaction();
    return valid&&cardformat::validCid(cid);
}
void readDate(){
    uint8_t cid[16]{};
    const bool valid=readCid(cid,400000);
    const unsigned year=2000u+((cid[13]&15u)<<4)+(cid[14]>>4), month=cid[14]&15u;
    if(valid)memcpy(identity,cid,16);
    if(valid && month>=1 && month<=12 && year<=2099)
        snprintf(mdate,sizeof mdate,"%04u-%02u",year,month);
}

bool mountVolume(FATFS *fs){
    FRESULT rc=f_mount(fs,Volume,1);
    if(rc!=FR_OK) return fail("FAT mount",unsigned(rc));

    if(fs->pdrv!=Drive || !fs->csize || fs->n_fatent<=2)
        return fail("FAT geometry",fs->fs_type);

    FF_DIR root{};
    rc=f_opendir(&root,"0:/");
    if(rc!=FR_OK) return fail("FAT root",unsigned(rc));
    FILINFO entry{};
    rc=f_readdir(&root,&entry);
    const FRESULT closed=f_closedir(&root);
    if(rc!=FR_OK || closed!=FR_OK)
        return fail("FAT read",unsigned(rc!=FR_OK?rc:closed));
    DIR* dir=opendir("/sd/");
    if(!dir) return fail("VFS root",errno);
    if(closedir(dir)) return fail("VFS close",errno);

    uint8_t a[512],b[512];
    DRESULT io=disk_read(Drive,a,fs->volbase,1);
    if(io==RES_OK) io=disk_read(Drive,b,fs->volbase,1);
    if(io!=RES_OK) return fail("SD read",unsigned(io));
    if(memcmp(a,b,sizeof a)!=0) return fail("Read mismatch",1);
    bootHash=cardformat::fingerprint(a);
    mountId=fs->id;
    return true;
}

bool tryCard(uint32_t hz, bool& retry){

    const uint8_t drive=sdcard_init(CsPin,&SPI,hz);
    if(drive==0xff){retry=false;return fail("SD driver",drive);}
    if(drive!=Drive){
        sdcard_uninit(drive);
        retry=false;
        return fail("Drive busy",drive);
    }
    const DSTATUS status=disk_initialize(Drive);
    FATFS *fs=nullptr;
    bool registered=false;
    bool mounted=false;
    if(status & (STA_NOINIT | STA_NODISK)){
        fail("Card init",status);
    }else{
        esp_err_t result=esp_vfs_fat_register(Mount,Volume,2,&fs);
        if(result!=ESP_OK){
            retry=false;
            fail("VFS setup",unsigned(result));
        }else{
            registered=true;
            mounted=mountVolume(fs);
        }
    }
    if(mounted){
        card=fs;

        bytes=uint64_t(sdcard_num_sectors(Drive))*sdcard_sector_size(Drive);
        if(!bytes) bytes=uint64_t(fs->n_fatent-2)*fs->csize*512u;
        mhz=int(spiClockDivToFrequency(SPI.getClockDivider())/1000000u);
        if(sdcard_type(Drive)==CARD_SDHC || sdcard_type(Drive)==CARD_SD){
            readDate();

            if(fs->fs_type==FS_FAT32 && sdcard_sector_size(Drive)==512){
                VolumeIO disk{};
                const cardformat::Mounted geometry{fs->volbase,fs->fatbase,fs->fsize,
                    fs->n_fatent-2,fs->database,fs->dirbase,fs->n_fats,fs->csize};
                cardformat::identify(disk,identity,sdcard_num_sectors(Drive),geometry,layout);
            }
        }
        snprintf(diagnostic,sizeof diagnostic,"Ready at %d MHz",mhz.load());
        return true;
    }

    if(registered){
        const FRESULT rc=f_mount(nullptr,Volume,0);
        if(rc!=FR_OK){retry=false;return fail("FAT release",unsigned(rc));}
        const esp_err_t release=esp_vfs_fat_unregister_path(Mount);
        if(release!=ESP_OK){retry=false;return fail("VFS release",unsigned(release));}
    }

    sdcard_uninit(Drive);
    digitalWrite(CsPin,HIGH);
    return false;
}

bool mountCard(){

    pinMode(CsPin,OUTPUT);
    digitalWrite(CsPin,HIGH);
    SPI.begin(SckPin,MisoPin,MosiPin,CsPin);
    if(!SPI.bus())return fail("SPI bus",1);
    gpio_pullup_en(gpio_num_t(MisoPin));
    gpio_pullup_en(gpio_num_t(CsPin));
    delay(45);
    bool retry=true;
    for(uint32_t hz:{25000000u,10000000u,4000000u}){
        if(tryCard(hz,retry))return true;
        if(!retry)break;
        delay(100);
    }
    SPI.end();
    return false;
}

void init(void*){
    const bool mounted=mountCard();
    ok.store(mounted);
#ifdef ARDUINO
    pocketfiles::begin(mounted);
#endif
    PShell::begin(mounted);
    PocketVM::begin(mounted);
    done.store(true);
#if POCKET_SHARED_IO
    PocketVM::serve();
#endif
    vTaskDelete(nullptr);
}
}
Usage usage(){
    portENTER_CRITICAL(&usageMux);
    const Usage u=report;
    portEXIT_CRITICAL(&usageMux);
    return u;
}
bool busy(){
    portENTER_CRITICAL(&usageMux);
    const bool running=report.scanning;
    portEXIT_CRITICAL(&usageMux);
    return running;
}
void cancel(){
    portENTER_CRITICAL(&usageMux);
    if(wanted){wanted=false;ticket.fetch_add(1);}
    portEXIT_CRITICAL(&usageMux);
}
void refresh(){
    if(!ready() || !mounted())return;
    portENTER_CRITICAL(&usageMux);
    const bool start=!report.scanning;
    if(!wanted){
        ticket.fetch_add(1);
        wanted=report.scanning=true;
        report.failed=false;
        report.progress=0;
    }
    portEXIT_CRITICAL(&usageMux);
#if POCKET_SHARED_IO
    if(start && !storage04::jobs.post(storage04::SDUsage,inspect)){
#else
    if(start && xTaskCreatePinnedToCore(inspect,"Usage",9216,nullptr,1,nullptr,1)!=pdPASS){
#endif
        portENTER_CRITICAL(&usageMux);
        wanted=false;
        report={};
        report.failed=true;
        portEXIT_CRITICAL(&usageMux);
    }
}
bool mounted(){return ok.load();}
bool ready(){return done.load();}
int speed(){return mounted()?mhz.load():0;}
unsigned long long size(){return mounted()?bytes:0;}
const char* date(){return mounted()?mdate:"--";}
const char* diagnosis(){
    if(!ready())return "Starting";

    switch(speed()){
        case 10:return "Ready at 10 MHz";
        case 4:return "Ready at 4 MHz";
        default:return diagnostic;
    }
}
void usbFault(const char* detail);
static bool validateLocked(bool retry,bool hold=false){
    if(usbSessionActive() && usbFailure())return false;
    uint8_t current[16]{};

    const bool original=card->fs_type && card->pdrv==Drive && card->id==mountId;
    const bool identified=original && (readCid(current,4000000)||readCid(current,400000));
    const bool same=identified && !memcmp(identity,current,16);
    int rate=mhz.load();
    const bool valid=checkLink(Drive,same,retry,card->volbase,bootHash,rate,hold);
    if(!original || (identified && !same))usbFault("SD card changed");
    if(rate!=mhz.load())mhz.store(rate);
    return same&&valid;
}
bool usbRetryLocked(){
    return usbSessionActive() && mounted() && card && cardformat::validCid(identity) &&
           validateLocked(true);
}
static bool validateCard(bool retry){
    if(!mounted()||!card||!cardformat::validCid(identity)||!ff_req_grant(card->sobj))return false;
    const bool result=validateLocked(retry);
    ff_rel_grant(card->sobj);
    return result;
}

bool usbProgress(){
    const int hz=usbRate.progress(millis());
    if(!hz)return true;
    const int previous=usbRate.cap();
    if(!mounted()||!card)return false;
    if(!validateLocked(false)){

        usbRate.trial(-1,millis());
        return !usbFailure() && validateLocked(true,true);
    }
    if(usbRate.cap()!=previous)return true;
    const int trial=usbTrial(Drive,card->volbase,bootHash,hz);
    usbRate.trial(trial,millis());

    if(trial>=0 || validateLocked(true,true))return true;
    return !usbFailure() && validateLocked(true,true);
}
bool usbSingleReads(){return usbRate.singleReads();}
void usbNoReadBurst(){usbRate.noReadBurst();}
bool usbSingleWrites(){return usbRate.singleWrites();}
void usbNoBurst(){usbRate.noBurst();}
void usbSession(bool enabled){
    if(enabled){usbError.store(nullptr);usbRate.start(mhz.load(),millis());}
    else usbRate.stop();
}
const char* usbFailure(){return usbError.load();}

void usbFault(const char* detail){
    const char* empty=nullptr;
    if(usbSessionActive())usbError.compare_exchange_strong(empty,detail);
}
bool usbSessionActive(){return usbRate.cap()!=0;}
int usbClock(int normalHz){
    const int limit=usbRate.cap();
    return limit && normalHz>limit ? limit : normalHz;
}
void usbDerate(){usbRate.down(millis());}
bool sameCard(){return validateCard(false);}
bool recoverCard(){return validateCard(true);}
bool cardIdentity(uint8_t cid[16]){
    if(!mounted() || !cid || !cardformat::validCid(identity))return false;
    memcpy(cid,identity,16);
    return true;
}
bool formatTarget(CardID& id){
    if(!mounted() || !cardformat::validCid(layout.id.cid))return false;
    id=layout.id;
    return true;
}
bool bootMount(){
    if(started.exchange(true))return false;
    const bool mounted=mountCard();
    ok.store(mounted);
    return mounted;
}
FormatResult formatCard(const CardID& expected,void (*progress)(unsigned)){
    if(!cardformat::validCid(expected.cid) || !bootMount())return FormatResult::Unavailable;
    if(!cardformat::same(expected,layout.id))return FormatResult::Changed;

    ok.store(false);
    if((disk_status(Drive)&(STA_NOINIT|STA_NODISK|STA_PROTECT)) ||
       f_mount(nullptr,Volume,0)!=FR_OK)return FormatResult::Unavailable;
    auto* buffer=static_cast<uint8_t*>(std::malloc(cardformat::Chunk*512));
    if(!buffer)return FormatResult::Unavailable;
    VolumeIO disk{progress,millis()};
    const bool valid=cardformat::quick(disk,layout,expected,buffer);
    std::free(buffer);
    if(!valid || !mountVolume(card) || card->fs_type!=FS_FAT32 ||
       card->volbase!=layout.id.first || card->n_fatent!=layout.clusters+2 ||
       card->csize!=layout.unit || card->free_clst!=layout.clusters-1)
        return FormatResult::Failed;
    FF_DIR dir{};
    if(f_opendir(&dir,"0:/")!=FR_OK)return FormatResult::Failed;
    FILINFO item{};
    const bool empty=f_readdir(&dir,&item)==FR_OK && !item.fname[0];
    if(f_closedir(&dir)!=FR_OK || !empty)return FormatResult::Failed;
    disk.progress(100);
    return FormatResult::Done;
}
bool quiesce(){return noWorker.load()||storage04::jobs.quiesce();}
void resume(){if(!noWorker.load())storage04::jobs.resume();}
void start(){
    if(started.exchange(true))return;
    if(xTaskCreatePinnedToCore(init,"PocketIO",10240,nullptr,1,nullptr,1)!=pdPASS){
        fail("SD worker",1);
#if POCKET_SHARED_IO

        noWorker.store(true);
        storage04::jobs.phase.store(storage04::Queue::Closed);
#else
        PShell::begin(false);PocketVM::begin(false);
#endif
        done.store(true);
    }
}
}
