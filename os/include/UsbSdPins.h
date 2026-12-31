#pragma once

#include <stdint.h>
#include <stdbool.h>
#define PK_GPIO(off) (*(volatile uint32_t *)(0x60004000u+(off)))
#define PK_MUX(pin) (*(volatile uint32_t *)(0x60009004u+4u*(pin)))
static inline uint32_t sdio_cycles(void) {
    uint32_t cycles;
    __asm__ volatile("rsr.ccount %0" : "=a"(cycles));
    return cycles;
}
static inline void sdio_wait_cycles(uint32_t n) {
    const uint32_t t = sdio_cycles();
    while ((uint32_t)(sdio_cycles()-t)<n) {}
}

static uint32_t sdio_mhz, sdio_half;
static void sdio_delay(unsigned us) { sdio_wait_cycles(sdio_mhz*us); }
#define PKSD_NOW() sdio_cycles()
#define PKSD_EXPIRED(start,us) ((uint32_t)(sdio_cycles()-(start))>=sdio_mhz*(us))
static inline void sdio_cs(bool selected) {
    PK_GPIO(selected?0x0c:0x08) = 1u<<12;
}
static void sdio_pin(int n, bool pullup) {
    PK_GPIO(0x554+4*n) = 256u;
    PK_MUX(n) = (1u<<12) | (2u<<10) | (1u<<9) | ((unsigned)pullup<<8);
}
static void sdio_start(void) {
    const unsigned source=(*(volatile uint32_t *)0x600c0060u>>10)&3;
    const unsigned pll=*(volatile uint32_t *)0x600c0010u&3;
    sdio_mhz=source==0?40u:source==1&&pll<3?80u*(pll+1u):240u;
    sdio_half=sdio_mhz+sdio_mhz/4;
    PK_GPIO(0x08) = (1u<<12)|(1u<<14);
    PK_GPIO(0x18) = 1u<<8;
    PK_GPIO(0x34) = 1u<<7;
    sdio_pin(12,true);
    sdio_pin(14,true);
    sdio_pin(39,true);
    sdio_pin(40,false);
    PK_GPIO(0x24) = (1u<<12)|(1u<<14);
    PK_GPIO(0x30) = 1u<<8;
}
static uint8_t sdio_transfer(uint8_t out, bool slow) {
    uint8_t in = 0;
    for (unsigned mask=128;mask;mask>>=1) {
        PK_GPIO((out & mask)?0x08:0x0c) = 1u<<14;
        if (slow) sdio_wait_cycles(sdio_half);
        PK_GPIO(0x14) = 1u<<8;
        if (slow) sdio_wait_cycles(sdio_half);
        in = (uint8_t)((in<<1) | ((PK_GPIO(0x40)>>7)&1u));
        PK_GPIO(0x18) = 1u<<8;
    }
    return in;
}
#undef PK_GPIO
#undef PK_MUX
