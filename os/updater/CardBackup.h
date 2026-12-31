#pragma once

namespace card {
namespace gpio {
#include "../include/UsbSdPins.h"
}
#undef PKSD_NOW
#undef PKSD_EXPIRED

static bool peripheral, fault;
static uint32_t started, serviced;
static unsigned ticks;
static inline void window(){
    started=serviced=millis();ticks=0;fault=false;
}
static inline bool service(){
    if(fault)return false;
    uint32_t now=millis();
    if(now-started>=9000){fault=true;return false;}
    if(now-serviced>=40){delay(1);serviced=millis();}
    return true;
}
static inline void sdio_delay(unsigned us){
    if(!service())return;

    delay((us+999)/1000);
}
static bool clocked, programmed, wasSlow;
static inline void sdio_cs(bool selected){gpio::sdio_cs(selected);}
static void sdio_start(){

    gpio::sdio_start();
    if(!peripheral){
        if(clocked){periph_module_disable(PERIPH_SPI2_MODULE);clocked=false;}
        return;
    }
    if(!clocked){periph_module_enable(PERIPH_SPI2_MODULE);clocked=true;}
    periph_module_reset(PERIPH_SPI2_MODULE);
    auto &spi=GPSPI2;
    spi.slave.val=0;spi.misc.val=0;spi.ctrl.val=0;
    spi.user.val=0;spi.user1.val=0;
    spi.clk_gate.val=0;
    spi.clk_gate.clk_en=1;
    spi.clk_gate.mst_clk_sel=1;
    spi.clk_gate.mst_clk_active=1;
    spi.dma_conf.val=0;
    spi.dma_conf.rx_afifo_rst=1;spi.dma_conf.rx_afifo_rst=0;
    spi.dma_conf.buf_afifo_rst=1;spi.dma_conf.buf_afifo_rst=0;
    spi.dma_conf.tx_seg_trans_clr_en=1;
    spi.dma_conf.rx_seg_trans_clr_en=1;
    spi.user.usr_mosi=1;spi.user.usr_miso=1;spi.user.doutdin=1;
    spi.ms_dlen.ms_data_bitlen=7;
    programmed=false;
    esp_rom_gpio_connect_in_signal(39,FSPIQ_IN_IDX,false);
    esp_rom_gpio_connect_out_signal(14,FSPID_OUT_IDX,false,false);
    esp_rom_gpio_connect_out_signal(40,FSPICLK_OUT_IDX,false,false);
}
static uint8_t transfer(uint8_t out,bool slow){
    if(!peripheral)return gpio::sdio_transfer(out,slow);
    auto &spi=GPSPI2;
    if(!programmed || wasSlow!=slow){

        spi.clock.val=0;
        spi.clock.clkdiv_pre=slow?15:0;
        spi.clock.clkcnt_n=19;
        spi.clock.clkcnt_h=9;
        spi.clock.clkcnt_l=19;
        wasSlow=slow;programmed=true;
    }
    spi.data_buf[0]=out;
    unsigned limit=100000;
    spi.cmd.update=1;
    while(spi.cmd.update)if(!--limit){fault=true;return 0;}
    spi.cmd.usr=1;
    while(spi.cmd.usr)if(!--limit){fault=true;return 0;}
    return uint8_t(spi.data_buf[0]);
}
static uint8_t sdio_transfer(uint8_t out,bool slow){
    if(fault || (!(ticks++ & 63u) && !service()))return 0;
    return transfer(out,slow);
}

static uint8_t pinned[16];
static bool identified, changed;

static uint8_t slowBatches, retryAfter, fastBatches;
static void observe(const uint8_t *id){
    if(identified && memcmp(id,pinned,sizeof pinned))changed=true;
}
#define PKSD_OBSERVE_CID(id) observe(id)
#define PKSD_READ_ONLY 1
#define PKSD_NOW() millis()
#define PKSD_EXPIRED(start,us) (fault || (uint32_t)(millis()-(start))>=((us)/1000u))
#include "../include/UsbSdSpi.h"
#undef PKSD_NOW
#undef PKSD_EXPIRED
#undef PKSD_READ_ONLY
#undef PKSD_OBSERVE_CID

static void clear(){
    identified=changed=false;
    slowBatches=fastBatches=0;retryAfter=2;
    memset(pinned,0,sizeof pinned);
}
static void pin(){
    memcpy(pinned,pksd_id,sizeof pinned);
    identified=true;
}
static bool identity(){
    return identified && !changed && pksd_same() && !fault && !changed;
}
static bool dataPath(uint8_t *boot){
    return pksd_read(0,boot) && identity();
}

static uint32_t probe(uint8_t *boot){
    clear();
    window();
    peripheral=true;
    const uint32_t count=pksd_begin();
    const bool seen=pksd_seen || fault;
    if(count && count!=UINT32_MAX){
        pin();
        if(dataPath(boot))return count;
        if(changed)return UINT32_MAX;
    }
    peripheral=false;
    fault=false;
    if(!service())return UINT32_MAX;
    const uint32_t second=pksd_begin();
    if(fault || changed || second==UINT32_MAX || (seen && !second))return UINT32_MAX;
    if(!second)return 0;
    if(identified && (count!=second || !pksd_equal(pinned,pksd_id)))return UINT32_MAX;
    pin();
    return dataPath(boot)?second:UINT32_MAX;
}

static bool recover(uint32_t sectors,const uint8_t *boot,uint8_t *out){
    if(!identified || changed || !sectors || sectors==UINT32_MAX)return false;
    peripheral=false;
    fault=false;
    if(!service() || pksd_begin()!=sectors || fault || changed ||
       !pksd_equal(pinned,pksd_id))return false;
    pksd_slow=true;
    return dataPath(out) && !memcmp(boot,out,512);
}
static bool present(uint32_t sectors,const uint8_t *boot,uint8_t *out){
    window();
    return identity() || recover(sectors,boot,out);
}
static bool batch(uint32_t lba,unsigned count,const uint8_t *boot,uint8_t *out){
    if(!identity())return false;
    for(unsigned i=0;i<count;i++){
        if(lba+i==0)memcpy(out,boot,512);
        else if(!pksd_read(lba+i,out) || fault || changed)return false;
        out+=512;
    }
    return identity();
}
static bool read(uint32_t lba,unsigned count,uint32_t sectors,const uint8_t *boot,uint8_t *out){
    window();
    const bool beganSlow=pksd_slow;
    if(!batch(lba,count,boot,out)){
        if(!recover(sectors,boot,out) || !batch(lba,count,boot,out))return false;
        slowBatches=0;
    }else if(!pksd_slow){
        if(++fastBatches>=32){retryAfter=2;fastBatches=0;}
    }else if(beganSlow && ++slowBatches>=retryAfter){

        pksd_slow=false;
        slowBatches=0;
        if(retryAfter<128)retryAfter*=2;
    }
    if(pksd_slow || beganSlow)fastBatches=0;
    return true;
}
}
