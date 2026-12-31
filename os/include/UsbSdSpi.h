#pragma once

#include <stdint.h>
#include <stdbool.h>

#ifndef PKSD_NOW
#define PKSD_NOW() 0u
#define PKSD_EXPIRED(start,us) ((void)(start),false)
#endif
enum { PK_RESET=0x5301,PK_CRC_MODE,PK_VOLTAGE,PK_POWER,PK_READY,PK_OCR,
       PK_BLOCKLEN,PK_CSD,PK_CID,PK_CAPACITY,PK_CHANGED,PK_READ,PK_WRITE,PK_COMPARE };
static unsigned pksd_error;
static uint32_t pksd_blocks;
static bool pksd_seen;
static bool pksd_slow, pksd_hc;
static uint8_t pksd_id[16];

static inline uint8_t pksd_x(uint8_t tx) { return sdio_transfer(tx,pksd_slow); }
static inline uint8_t pksd_poll(void) { return pksd_x(255); }
static uint8_t pksd_crc7(const uint8_t *p, unsigned n) {
    uint8_t v=0;
    while(n--) {
        v^=*p++;
        for(int b=0;b<8;++b) v=(uint8_t)((v<<1)^((v&128)?0x12:0));
    }
    return (uint8_t)(v|1u);
}
static uint16_t pksd_crc16(const uint8_t *p, unsigned n) {
    uint16_t crc=0;
    while(n--) {
        uint8_t x=(uint8_t)((crc>>8)^*p++);
        x^=x>>4;
        crc=(uint16_t)((crc<<8) ^ ((unsigned)x<<12) ^ ((unsigned)x<<5) ^ x);
    }
    return crc;
}
static void pksd_deselect(void) {
    sdio_cs(false);
    pksd_poll();
}
static bool pksd_idle(unsigned count) {
    const uint32_t start=PKSD_NOW();
    while(count--) {
        if(pksd_poll()==255) return true;
        pksd_seen=true;
        if(!(count&63) && PKSD_EXPIRED(start,600000u)) break;
    }
    return false;
}
static uint8_t pksd_cmd(uint8_t cmd, uint32_t a) {
    pksd_deselect();
    sdio_cs(true);

    if(!pksd_idle(cmd==0?64:(pksd_slow?4096:32768))) {
        pksd_seen=true;
        if(cmd!=0) return 0x80;
    }
    uint8_t packet[5]={(uint8_t)(64u|cmd),(uint8_t)(a>>24),
                       (uint8_t)(a>>16),(uint8_t)(a>>8),(uint8_t)a};
    for(unsigned i=0;i<5;++i) pksd_x(packet[i]);
    pksd_x(pksd_crc7(packet,5));
    bool quiet=true;
    for(int i=0;i<16;++i) {
        uint8_t v=pksd_poll();
        if(!(v&128)) return v;
        if(v!=255) quiet=false;
    }
    return quiet?255:0x80;
}
static uint32_t pksd_word(void) {
    uint32_t v=0;
    for(int i=0;i<4;++i) v=(v<<8)|pksd_poll();
    return v;
}
static bool pksd_fetch(uint8_t cmd, uint32_t arg, uint8_t *dest, unsigned n) {
    bool ok=false;
    if(!pksd_cmd(cmd,arg)) {
        const uint32_t start=PKSD_NOW();
        for(unsigned i=0;i<131072;++i) {
            if(!(i&63) && PKSD_EXPIRED(start,320000u)) break;
            uint8_t t=pksd_poll();
            if(t==255) continue;
            if(t==0xfe) {
                for(unsigned j=0;j<n;++j) dest[j]=pksd_poll();
                uint16_t crc=(uint16_t)(pksd_poll()<<8);
                crc|=pksd_poll();
                ok=(crc==pksd_crc16(dest,n));
#ifdef PKSD_OBSERVE_CID

                if(ok && cmd==10 && n==16)PKSD_OBSERVE_CID(dest);
#endif
            }
            break;
        }
    }
    pksd_deselect();
    return ok;
}
static bool pksd_equal(const uint8_t *a,const uint8_t *b) {
    for(unsigned i=0;i<16;++i) if(a[i]!=b[i])return false;
    return true;
}

static bool pksd_register(uint8_t cmd,uint8_t *out) {
    uint8_t again[16];
    bool have=false;
    for(unsigned i=0;i<4;++i) {
        uint8_t *dst=have?again:out;
        if(!pksd_fetch(cmd,0,dst,16)) {sdio_delay(1500);continue;}
        if(!(dst[15]&1u))return false;
        if(have)return pksd_equal(out,again);
        have=true;
    }
    return false;
}
static uint32_t pksd_try(bool alternate) {
    pksd_slow=true;
    sdio_cs(false);
    sdio_delay(45000);
    for(int i=0;i<20;++i) pksd_poll();
    uint8_t r=255;
    pksd_error=PK_RESET;
    for(unsigned i=0;i<8;++i) {
        r=pksd_cmd(0,0);
        pksd_deselect();
        if(r!=255)pksd_seen=true;
        if(r==1)break;
        sdio_delay(8000);
    }
    if(r!=1)return UINT32_MAX;

    bool v2=false;
    for(unsigned i=0;i<2;++i) {
        if((i==0)!=alternate) {
            r=pksd_cmd(59,1);
            pksd_deselect();
            if(r!=1 && r!=5) {pksd_error=PK_CRC_MODE;return UINT32_MAX;}
        } else {
            r=pksd_cmd(8,0x1aa);
            v2=r==1;
            const bool valid=v2?((pksd_word()&0xfffu)==0x1aau):r==5;
            pksd_deselect();
            if(!valid) {pksd_error=PK_VOLTAGE;return UINT32_MAX;}
        }
    }

    const uint32_t voltage=1u<<20;
    r=pksd_cmd(58,0);
    uint32_t ocr=(r==1)?pksd_word():0;
    pksd_deselect();
    if(r==1?!(ocr&voltage):(!alternate || r!=5)) {
        pksd_error=PK_POWER;return UINT32_MAX;
    }
    const uint32_t start=PKSD_NOW();
    for(unsigned i=0;i<175;++i) {
        r=pksd_cmd(55,0);
        if(r<=1)r=pksd_cmd(41,(v2?0x40000000u:0u)|(alternate?0u:voltage));
        pksd_deselect();
        if(!r)break;
        if((r!=1 && r!=255 && r!=9) || PKSD_EXPIRED(start,1600000u))break;
        sdio_delay(8500);
    }
    if(r){pksd_error=PK_READY;return UINT32_MAX;}
    r=pksd_cmd(58,0);
    ocr=pksd_word();
    pksd_deselect();
    if(r || !(ocr&0x80000000u) || !(ocr&voltage)) {
        pksd_error=PK_OCR;return UINT32_MAX;
    }
    pksd_hc=v2 && (ocr&0x40000000u);
    if(!pksd_hc) {
        r=pksd_cmd(16,512);
        pksd_deselect();
        if(r){pksd_error=PK_BLOCKLEN;return UINT32_MAX;}
    }
    uint8_t csd[16];
    if(!pksd_register(9,csd)){pksd_error=PK_CSD;return UINT32_MAX;}
    pksd_error=PK_CID;
    if(!pksd_register(10,pksd_id)||!pksd_id[0]||pksd_id[0]==255)return UINT32_MAX;
    unsigned identity=0;
    for(unsigned i=1;i<14;++i)identity|=pksd_id[i];
    if(!identity)return UINT32_MAX;
    pksd_slow=false;
    uint32_t sectors=0;
    if((csd[0]>>6)==1 && pksd_hc) {
        uint32_t size=((csd[7]&63)<<16)|(csd[8]<<8)|csd[9];
        sectors=(size+1u)<<10;
    } else if((csd[0]>>6)==0 && !pksd_hc) {
        unsigned size=((csd[6]&3)<<10)|(csd[7]<<2)|(csd[8]>>6);
        unsigned n=(csd[5]&15)+(((csd[9]&3)<<1)|(csd[10]>>7))+2;
        if(n>=9 && n<=20) sectors=(size+1u)<<(n-9);
    }
    if(!sectors){pksd_error=PK_CAPACITY;return UINT32_MAX;}
    pksd_error=0;
    return sectors;
}

static uint32_t pksd_begin(void) {
    pksd_blocks=0;
    pksd_seen=false;
    sdio_start();
    const uint32_t started=PKSD_NOW();
    unsigned first=0;
    for(unsigned i=0;i<3;++i) {
        if(i)sdio_delay(100000);
        uint32_t sectors=pksd_try(i==2);
        if(sectors!=UINT32_MAX) {
            pksd_blocks=sectors;
            return sectors;
        }
        if(!first||first==PK_RESET)first=pksd_error;
        if(i==1 && !pksd_seen)return 0;
        if(PKSD_EXPIRED(started,3800000u))break;
    }
    pksd_error=first;
    return UINT32_MAX;
}
static inline bool pksd_same(void) {
    uint8_t cid[16];
    if(!pksd_blocks)return false;
    for(int i=0;i<3;++i) {
        if(pksd_fetch(10,0,cid,16))return pksd_equal(cid,pksd_id);

        pksd_slow=true;
        sdio_delay(1500);
    }
    return false;
}
static bool pksd_read(uint32_t lba, uint8_t *dest) {
    if(lba>=pksd_blocks) return false;
    for(int retry=0;retry<3;++retry) {
        if(pksd_fetch(17,pksd_hc?lba:lba<<9,dest,512)) return true;
        pksd_slow=true;
        sdio_delay(1500);
        if(!pksd_same())break;
    }
    return false;
}
#ifndef PKSD_READ_ONLY
static bool pksd_write(uint32_t lba, const uint8_t *src) {
    if(lba>=pksd_blocks || !pksd_same()) return false;
    bool ok=false;
    if(!pksd_cmd(24,pksd_hc?lba:lba<<9)) {
        pksd_poll();
        pksd_x(0xfe);
        for(unsigned i=0;i<512;++i) pksd_x(src[i]);
        uint16_t crc=pksd_crc16(src,512);
        pksd_x((uint8_t)(crc>>8));
        pksd_x((uint8_t)crc);
        uint8_t token=255;
        for(unsigned i=0;i<16 && token==255;++i) token=pksd_poll();
        ok=(token&31)==5 && pksd_idle(524288);
    }
    pksd_deselect();
    if(!ok) return false;
    uint8_t status=pksd_cmd(13,0);
    uint8_t status2=pksd_poll();
    pksd_deselect();
    return !status && !status2;
}
#endif
