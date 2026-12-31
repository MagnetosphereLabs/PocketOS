// Register sequence based on Espressif ESP-IDF v4.4.7, ulp_riscv_utils.c (Apache-2.0).
#include "ULPMail.h"

#define REG32(a) (*(volatile uint32_t *)(a))
#define CONTROL REG32(0x8104)
#define SW_IRQ  REG32(0x8018)
#define RELEASE REG32(0xa414)
enum { DONE=1u<<25, SHUT_RESET=1u<<22, SHUT_DELAY=14, BUS=(3u<<18) };
extern int raise_poll(RaiseState *);
static inline void barrier(void) { __asm__ volatile("" ::: "memory"); }

void pocket_tick(void) {
    CONTROL &= ~(DONE | SHUT_RESET);
    ULPMail *m=(ULPMail *)ULP_MAIL;
    m->busy=1;
    barrier();
    if(!m->stop) {
        int rc=m->outcome;
        if(m->magic!=ULP_MAGIC || m->bytes!=sizeof(*m) ||
           REG32(ULP_GUARD)!=ULP_SENTINEL) rc=-1;
        else if(!rc) rc=raise_poll(&m->motion);
        RELEASE=BUS;
        barrier();
        if(REG32(ULP_GUARD)!=ULP_SENTINEL) rc=-1;
        m->outcome=rc;
        m->heartbeat++;
    }
    barrier();
    m->busy=0;

    if(!m->stop && m->outcome) SW_IRQ |= 1u;
    CONTROL=(CONTROL&~(255u<<SHUT_DELAY)) | (63u<<SHUT_DELAY);
    CONTROL|=DONE | SHUT_RESET;
    for(;;) __asm__ volatile("nop");
}
