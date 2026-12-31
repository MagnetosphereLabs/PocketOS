// Register fields from Espressif ESP-IDF v4.4.7, adc_ll.h (Apache-2.0).
#include "ULPMail.h"
#include "CellMail.h"
#define WORD(addr) (*(volatile uint32_t*)(addr))
#define CTRL WORD(0x8104)
#define WAKE WORD(0x8018)
#define MEASURE WORD(0xc80c)
#define STATUS WORD(0xc840)
enum {DONE=1u<<25,RESET=1u<<22,CHANNEL=1u<<28,START=1u<<17,READY=1u<<16};
_Static_assert(sizeof(CellMail)<=256,"Cell mailbox too large");
#ifdef POCKET_MATRIX
#include "matrix.h"
#endif
static unsigned read_adc(void){
    unsigned limit=4096;
    while(STATUS & (255u<<22))if(!--limit)return 0;
    MEASURE=(MEASURE&~((0xfffu<<19)|START)) | CHANNEL;
    MEASURE|=START;
    limit=4096;
    while(!(MEASURE & READY))if(!--limit)return 0;
    return MEASURE & 0xffff;
}
static unsigned sample(void){

    if(!read_adc())return 0;
    unsigned high=0,low=4095,total=0;
    for(int i=0;i<7;++i){
        unsigned x=read_adc();
        if(!x || x>4095)return 0;
        if(x>high)high=x;
        if(x<low)low=x;
        total+=x;
    }
    return (total-high-low+2)/5;
}
void pocket_tick(void){
    CellMail *m=(CellMail*)CELL_CHECK;
    CTRL&=~(DONE|RESET);
    m->busy=1;
    __asm__ volatile("" ::: "memory");
    if(!m->stop){
#ifdef POCKET_MATRIX
        MatrixMail *keys=(MatrixMail*)MATRIX_MAIL;
        const int critical=m->magic==CELL_MAGIC;
        if((!critical&&m->magic!=MATRIX_MAGIC)||m->bytes!=sizeof(*m)||
           keys->magic!=MATRIX_MAGIC||WORD(ULP_GUARD)!=ULP_SENTINEL||
           (critical&&(keys->period<100000||keys->period>4000000||
                      m->threshold<200||m->threshold>4094)))m->outcome=-1;
        else if(!m->outcome&&!m->notice){
            scanMatrix(keys);
            if(critical&&!keys->pressed&&cellDue(keys)){
                if(m->skip)--m->skip;
                else cell_observe(m,sample());
            }
        }
#else
        if(m->magic!=CELL_MAGIC || m->bytes!=sizeof(*m) ||
           WORD(ULP_GUARD)!=ULP_SENTINEL || m->threshold<200 || m->threshold>4094)
            m->outcome=-1;
        else if(!m->outcome&&!m->notice){
            if(m->skip)--m->skip;
            else cell_observe(m,sample());
        }
#endif
        ++m->heartbeat;
    }
    __asm__ volatile("" ::: "memory");
    m->busy=0;
#ifdef POCKET_MATRIX
    if(!m->stop&&(m->outcome||m->notice||((MatrixMail*)MATRIX_MAIL)->pressed))WAKE|=1u;
#else
    if(!m->stop&&(m->outcome||m->notice))WAKE|=1u;
#endif
    CTRL=(CTRL&~(255u<<14))|(63u<<14);
    CTRL|=DONE|RESET;
    for(;;)__asm__ volatile("nop");
}
