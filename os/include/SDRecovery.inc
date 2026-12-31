#include "CardFormat.h"

namespace storage {
bool usbRetryLocked();
bool usbProgress();
bool usbSingleReads();
bool usbSingleWrites();
void usbNoBurst();
void usbFault(const char* detail);
}
static bool pocketUnavailable(uint8_t drive){
    return drive>=FF_VOLUMES || !s_cards[drive] || s_cards[drive]->pocketBlocked ||
        (!drive && storage::usbSessionActive() && storage::usbFailure());
}

static bool usbInterlocked=false;
extern "C" int pocket_preserve_mount(uint8_t drive){
    return drive==0 && (storage::usbSessionActive() || usbInterlocked);
}

namespace {
struct SDOperation {
    uint32_t started;
    const char* detail;
    unsigned verify;
    bool retry=false,probe=false;
    explicit SDOperation(const char* why):started(millis()),detail(why),verify(0){}
    bool left(unsigned limit=3800)const{return uint32_t(millis()-started)<(probe?500:limit);}
};
SDOperation* operation=nullptr;
struct ScopedSD {
    SDOperation state;
    explicit ScopedSD(const char* why):state(why){operation=&state;}
    ~ScopedSD(){operation=nullptr;}
};
}
[[maybe_unused]] static bool pocketSingle(int frequency){
    return (operation && operation->retry) || storage::usbClock(frequency)<=4000000;
}

[[maybe_unused]] static bool pocketRetrySector(uint8_t drive){
    if(drive||!storage::usbSessionActive())return true;
    if((operation&&operation->probe)||storage::usbClock(s_cards[drive]->frequency)>4000000)return false;
    if(operation)operation->retry=true;
    storage::usbDerate();
    return true;
}
[[maybe_unused]] static bool pocketTimeLeft(){return !operation || operation->left();}
static void pocketFail(uint8_t drive,const char* why){
    usbInterlocked=s_cards[drive]->pocketBlocked=true;
    storage::usbFault(why);
}
static bool pocketRetryLink(uint8_t drive){

    return !pocketUnavailable(drive) && operation->left(2400) &&
           storage::usbRetryLocked() && operation->left(3200);
}
static bool pocketUncertain(unsigned token,unsigned status){
    return token==0xff || token==8 || (!token && status==0xff);
}

template<class Transfer>
static DRESULT pocketSDTransfer(uint8_t drive,Transfer transfer,const char* why="SD transfer failed",bool data=true){
    if(drive || !storage::usbSessionActive())return transfer();
    if(pocketUnavailable(drive))return RES_NOTRDY;
    {
        ScopedSD scope(why);
        auto result=transfer();

        const unsigned retries=storage::usbClock(s_cards[drive]->frequency)>=20000000?4:3;
        for(unsigned n=0;n<retries && (result==RES_ERROR || result==RES_NOTRDY);++n){
            operation->retry=true;
            if(!pocketRetryLink(drive))break;
            result=transfer();
        }
        if(result==RES_ERROR || result==RES_NOTRDY)pocketFail(drive,operation->detail);
        if(!data || result!=RES_OK || operation->retry || !operation->left(500))return result;
    }

    if(storage::usbProgress())return RES_OK;
    pocketFail(drive,"SD link check failed");
    return RES_ERROR;
}

static DSTATUS pocketUSBStatus(uint8_t drive){
    if(pocketUnavailable(drive))return STA_NOINIT;
    auto* card=s_cards[drive];
    ScopedSD scope("SD status failed");
    unsigned int response=~0u;
    unsigned token;
    {
        AcquireSPI lock(card);
        token=uint8_t(sdTransaction(drive,SEND_STATUS,0,&response));
    }
    if(!token && !response && !card->status)return 0;
    if((pocketUncertain(token,response) || (!token && !response)) && pocketRetryLink(drive))
        return 0;
    pocketFail(drive,(!token && response && response!=0xff)?"SD status error":"SD not responding");
    return STA_NOINIT;
}

static void pocketReadBlock(SPIClass* spi,uint8_t* dst){
    if(!(uintptr_t(dst)&3)){spi->transferBytes(nullptr,dst,512);return;}
    alignas(4) uint8_t fifo[64];
    for(unsigned i=0;i<512;i+=sizeof fifo){
        spi->transferBytes(nullptr,fifo,sizeof fifo);
        memcpy(dst+i,fifo,sizeof fifo);
    }
}
static void pocketWriteBlock(SPIClass* spi,const uint8_t* src){
    if(!(uintptr_t(src)&3)){spi->writeBytes(src,512);return;}
    alignas(4) uint8_t fifo[64];
    for(unsigned i=0;i<512;i+=sizeof fifo){
        memcpy(fifo,src+i,sizeof fifo);
        spi->writeBytes(fifo,sizeof fifo);
    }
}

static bool pocketWait(SPIClass* spi){
    const uint32_t began=millis();
    uint32_t yielded=began;
    do{
        if(spi->transfer(0xff)==0xff)return true;
        const uint32_t now=millis();
        if(now-yielded>=8){delay(1);yielded=now;}
    }while(operation ? operation->left() : uint32_t(millis()-began)<500);
    if(operation)operation->detail="SD busy timeout";
    return false;
}
static bool pocketProgrammed(SPIClass* spi){
    spi->transfer(0xff);
    return pocketWait(spi);
}

static bool pocketReadback(uint8_t drive,const uint8_t* data,DWORD sector,unsigned count){
    alignas(4) char block[512];
    for(unsigned i=0;i<count;i++){
        if(!pocketTimeLeft() || !sdReadSector(drive,block,sector+i)){
            operation->detail="SD verify failed";
            return false;
        }
        if(memcmp(block,data+i*512,512)){
            operation->detail="SD verify failed";
            s_cards[drive]->pocketBlocked=true;
            return false;
        }
    }
    return true;
}

static DRESULT pocketUSBWrite(uint8_t drive,const uint8_t* data,DWORD sector,UINT count){
    auto* card=s_cards[drive];
    auto* spi=card->spi;
    if(!count || !data)return RES_PARERR;

    UINT done=operation->verify;
    if(done && !pocketReadback(drive,data,sector,done))return RES_ERROR;
    while(done<count){
        const bool multi=count-done>1 && !pocketSingle(card->frequency) && !storage::usbSingleWrites();
        if(!pocketTimeLeft() || !sdSelectCard(drive)){
            operation->detail="SD busy timeout";
            return RES_ERROR;
        }
        const DWORD base=sector+done;
        const uint8_t cmd=multi?WRITE_BLOCK_MULTIPLE:WRITE_BLOCK_SINGLE;
        const uint8_t r1=sdCommand(drive,cmd,card->type==CARD_SDHC?base:base<<9,nullptr);
        if(r1){
            sdDeselectCard(drive);
            operation->detail=multi?"SD burst command":"SD write command";
            if(multi&&r1==4)storage::usbNoBurst();
            if(r1!=0xff && r1!=8 && !(multi && r1==4))card->pocketBlocked=true;
            return RES_ERROR;
        }

        spi->transfer(0xff);
        bool ready=true,accepted=true;
        do{
            const auto* src=data+done*512;
            const uint16_t crc=card->supports_crc?CRC16(reinterpret_cast<const char*>(src),512):0xffff;
            spi->write(multi?0xfc:0xfe);
            pocketWriteBlock(spi,src);
            spi->write16(crc);
            uint8_t response=0xff;
            for(int i=0;i<8 && response==0xff;i++)response=spi->transfer(0xff);
            response&=0x1f;
            accepted=response==5;
            if(accepted)++done;
            else{
                if(response==0x0d)card->pocketBlocked=true;
                operation->detail=response==0x0b?"SD data CRC":
                                  response==0x0d?"SD write rejected":"SD data response";
            }
            ready=pocketProgrammed(spi);
        }while(ready && accepted && multi && done<count && pocketTimeLeft());
        if(multi && ready){

            if(accepted)sdStop(drive);
            else if(sdCommand(drive,STOP_TRANSMISSION,0,nullptr))ready=false;
            if(ready)ready=pocketProgrammed(spi);
        }
        sdDeselectCard(drive);
        if(!ready || !accepted || !pocketTimeLeft()){

            operation->verify=done;
            return RES_ERROR;
        }
        unsigned status=~0u;
        const uint8_t token=sdTransaction(drive,SEND_STATUS,0,&status);
        if(token || status){
            operation->detail="SD write status";
            if(pocketUncertain(token,status))operation->verify=done;
            else card->pocketBlocked=true;
            return RES_ERROR;
        }
        operation->verify=done;
    }
    return RES_OK;
}

namespace storage {

int usbTrial(uint8_t drive,uint32_t sector,uint32_t expected,int hz){
    if(drive||operation||!usbSessionActive()||pocketUnavailable(drive))return 0;
    auto* card=s_cards[drive];
    if((!card->supports_crc&&hz>10000000)||card->frequency<hz||card->status||
       (card->type!=CARD_SDHC&&card->type!=CARD_SD))return 0;
    alignas(4) uint8_t boot[512];
    ScopedSD scope("SD clock check");
    operation->probe=true;
    AcquireSPI lock(card,hz);
    for(unsigned pass=0;pass<2;++pass){
        if(!operation->left(500)||!sdReadSector(drive,reinterpret_cast<char*>(boot),sector)||
           card->status||cardformat::fingerprint(boot)!=expected)return -1;
    }
    return 1;
}
bool checkLink(uint8_t drive,bool same,bool retry,uint32_t sector,uint32_t expected,int& speed,bool hold){
    if(drive>=FF_VOLUMES || !s_cards[drive])return false;

    if(!drive && usbSessionActive() && usbFailure())return false;
    auto* card=s_cards[drive];

    if(same && !retry && !card->pocketBlocked && !card->status)return true;

    card->pocketBlocked=true;
    if(!drive && usbSessionActive())usbInterlocked=true;
    if(!same || (card->status & ~STA_NOINIT) ||
       (card->type!=CARD_SD && card->type!=CARD_SDHC) ||
       card->frequency<4000000)return false;
    const bool usb=usbSessionActive();
    if(!usb){
        card->frequency=card->frequency>10000000?10000000:4000000;
        speed=card->frequency/1000000;
    }

    const uint32_t began=usb?millis():0;
    for(unsigned attempt=0;;++attempt){
        if(usb&&!hold)usbDerate();
        hold=false;
        const int rate=usbClock(card->frequency);
        AcquireSPI lock(card);
        unsigned int status=~0u;
        uint8_t token=sdTransaction(drive,SEND_STATUS,0,&status);
        if(usb && pocketUncertain(token,status) && pocketTimeLeft()){
            status=~0u;
            token=sdTransaction(drive,SEND_STATUS,0,&status);
        }
        if(!token && !status){
            alignas(4) uint8_t boot[512];
            if(sdReadSector(drive,reinterpret_cast<char*>(boot),sector)){
                if(cardformat::fingerprint(boot)==expected)break;
                if(usb)usbFault("SD volume changed");
                return false;
            }
        }else if(!pocketUncertain(token,status)){
            if(usb)usbFault("SD recovery status");
            return false;
        }
        if(!usb || rate<=4000000 || !pocketTimeLeft() || !usbSessionActive() ||
           attempt>=4 || uint32_t(millis()-began)>=1400)return false;
    }

    card->status&=~STA_NOINIT;
    card->pocketBlocked=false;
    if(!drive)usbInterlocked=false;
    return true;
}
}
