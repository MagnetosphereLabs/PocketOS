#include "RaiseCore.h"

#define RTCIO(offset) (*(volatile uint32_t*)(0xa400u+(offset)))
#define SDA (1u<<18)
#define SCL (1u<<19)
static inline void low(uint32_t line){ RTCIO(0x10)=line; }
static inline void release(uint32_t line){ RTCIO(0x14)=line; }
static inline uint32_t pins(void){return RTCIO(0x24);}
static inline void half_period(void) {

    __asm__ volatile(".rept 28\n nop\n .endr" ::: "memory");
}
static int high_clock(void){
    release(SCL);
    unsigned left=192;
    while(!(pins()&SCL))if(!--left)return 0;
    half_period();
    return 1;
}
static int pulse(int bit) {
    if(bit)release(SDA);
    else low(SDA);
    half_period();
    if(!high_clock())return -1;
    int r=(pins()&SDA)!=0;
    low(SCL);
    return r;
}

static __attribute__((noinline)) void bus_pause(void){half_period();}
static int start_condition(void) {
    release(SDA);
    bus_pause();
    if(!high_clock() || !(pins()&SDA))return 0;
    low(SDA);
    bus_pause();
    low(SCL);
    return 1;
}
static int send_byte(unsigned val){
    for(unsigned mask=128;mask;mask>>=1){
        int r=pulse((val&mask)!=0);
        if(r<0 || (r && !(val&mask)))return 0;
    }
    return pulse(1)==0;
}
static int read_bytes(unsigned addr,unsigned reg,uint8_t *dst,unsigned count) {
    int ok=0;
    release(SCL|SDA);
    bus_pause();
    if(!(pins()&SDA)){
        for(int i=0;i<9 && !(pins()&SDA);i++){
            low(SCL);
            if(pulse(1)<0)goto done;
        }
    }
    if(!start_condition() || !send_byte(addr<<1) || !send_byte(reg) ||
       !start_condition() || !send_byte((addr<<1)|1u))goto done;
    while(count){
        unsigned byte=0;
        for(int b=0;b<8;++b) {
            int bit=pulse(1);
            if(bit<0)goto done;
            byte=(byte<<1)|(unsigned)bit;
        }
        *dst++=(uint8_t)byte;
        if(pulse(--count==0)<0)goto done;
    }
    ok=1;
done:
    low(SCL);
    low(SDA);
    bus_pause();
    if(!high_clock())ok=0;
    release(SCL|SDA);
    bus_pause();
    return ok && (pins()&(SDA|SCL))==(SDA|SCL);
}

int raise_poll(RaiseState *s) {

    uint8_t b[264];
    unsigned n;
    int result;
    if(s->address!=0x68 && s->address!=0x69)return -1;
    if(!read_bytes(s->address,0x24,b,2))goto error;
    n=b[0]|((b[1]&0x3fu)<<8);
    if(n<(s->paired?RAISE_PAIR_WATERMARK:RAISE_WATERMARK)) {
        if(++s->misses<3)return 0;
        raise_gap(s);
        return -1;
    }
    if(n>(s->paired?260u:112u)){raise_gap(s);return -1;}

    if(!read_bytes(s->address,0x26,b,n+4))goto error;
    result=raise_decode(s,b,n,1);
    if(result>=0){s->misses=0;return result;}
    return ++s->misses>=3 ? -1 : 0;
error:
    raise_gap(s);
    return ++s->misses>=3 ? -1 : 0;
}
