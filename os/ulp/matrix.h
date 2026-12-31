#include "MatrixMail.h"
_Static_assert(CELL_CHECK+sizeof(CellMail)<=MATRIX_MAIL,"overlap with CellMail");
_Static_assert(MATRIX_MAIL+sizeof(MatrixMail)<=ULP_RESERVED,"RTC overflow");

static uint32_t firstKey(void){

    for(unsigned bank=0;bank<8;bank++){
        const uint32_t bits=((bank&3u)<<18)|((bank&4u)<<19);
        WORD(0xa408)=((uint32_t)MATRIX_SELECT<<10)&~bits;
        WORD(0xa404)=bits;

        __asm__ volatile(".rept 56\n nop\n .endr" ::: "memory");
        uint32_t low=~(WORD(0xa424)>>10)&MATRIX_READ;
        if(low)return (bank<<16)|(low&(0u-low));
    }
    return 0;
}

static void scanMatrix(MatrixMail *keys){
    if(keys->pressed)return;
    uint32_t key=firstKey();
    if(keys->waitRelease){

        if(!key && !keys->previous)keys->waitRelease=0;
    }else if(key && key==keys->previous){
        keys->pressed=1;
    }
    keys->previous=key;
}

static int cellDue(MatrixMail *keys){
    WORD(0x800c)|=1u<<31;
    uint32_t now=WORD(0x8010);
    if(now-keys->last<keys->period)return 0;
    keys->last=now;
    return 1;
}
