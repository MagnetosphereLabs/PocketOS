#pragma once
#include <stdint.h>

typedef struct CableHistory {
    uint32_t on,previous,anchor,high,up,down,age;
} CableHistory;

static inline void cable_set(CableHistory *h,uint32_t on,uint32_t mv){
    h->on=on;
    h->previous=h->anchor=h->high=mv;
    h->up=h->down=h->age=0;
}

static inline int cable_rest(CableHistory *h,uint32_t mv){
    if(mv<2300 || mv>4550){
        h->up=h->down=h->age=0;
        return 0;
    }
    if(!h->previous){
        cable_set(h,h->on,mv);
        return 0;
    }
    uint32_t lo=mv<h->previous?mv:h->previous;
    uint32_t hi=mv>h->previous?mv:h->previous;
    const uint32_t prior=h->previous;
    h->previous=mv;
    if(h->age<255)++h->age;
    if(h->on){

        if(lo>h->high)h->high=lo;
        if(mv+36<=h->high){
            if(++h->down>=((hi+54<=h->high)?2u:4u))
                cable_set(h,0,mv);
        }else h->down=0;
        return 0;
    }
    if(hi<h->anchor){h->anchor=hi;h->age=0;}

    if(mv>=h->anchor+44){
        ++h->up;
        if((lo>=h->anchor+54 && h->up>=2)||h->up>=4){
            cable_set(h,1,lo);return 1;
        }
    }else h->up=0;

    if(hi<h->high)h->high=hi;
    if(mv>prior+18 && mv>h->high)h->high=mv;
    if(h->age<=2 && lo>h->high)h->high=lo;
    if(h->age<=2 && lo>h->anchor && hi<h->anchor+44)h->anchor=lo;
    if(h->age>=5 && lo>=h->high+30){
        cable_set(h,1,lo);return 1;
    }
    return 0;
}
