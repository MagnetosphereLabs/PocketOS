#pragma once
#include <stdint.h>
#include "Cable.h"

enum {CELL_MAGIC=0x4304e9da, CELL_CHECK=0x1b00};
typedef struct CellMail {
    volatile uint32_t magic,stop,busy,heartbeat;
    volatile int32_t outcome;
    volatile uint32_t bytes;
    uint32_t threshold,step,noise,minimum,previous,valid,skip,errors,history;
    uint32_t span;
    volatile uint32_t notice;
    CableHistory cable;
} CellMail;

static inline void cell_observe(CellMail *m,uint32_t raw){
    if(raw<200 || raw>=4095){
        m->valid=m->skip=0;
        m->cable.age=m->cable.up=m->cable.down=0;
        if(++m->errors>=3)m->outcome=-1;
        return;
    }
    m->errors=0;
    if(!m->minimum || raw<m->minimum)m->minimum=raw;
    uint32_t rose=raw>=m->minimum+m->step;
    if(raw<m->threshold || (m->previous && raw+m->noise<m->previous))m->valid=0;
    if(raw>=m->threshold && ++m->valid>=3)m->outcome=1;
    if(rose)m->history=1;
    m->skip=(raw>=m->threshold || (m->previous && raw>=m->previous+m->noise) ||
             raw+m->step>=m->threshold)?0:2;
    m->previous=raw;

    if(m->span>=32 && m->span<2048){
        int32_t mv=3600+((int32_t)raw-(int32_t)m->threshold)*400/(int32_t)m->span;
        if(cable_rest(&m->cable,(uint32_t)mv)&&raw<m->threshold)m->notice=1;
        if(m->cable.up||m->cable.down)m->skip=0;
    }
}
