#pragma once

#include <stdint.h>

typedef struct RaiseVec { int32_t x, y, z; } RaiseVec;
typedef struct RaiseState {
    uint32_t address, shift, paired;
    RaiseVec spin;
    int32_t sweep;
    uint32_t active, still, reversals;
    int8_t lobe;
    uint8_t press;
    uint16_t tip;
    uint32_t unload, rough;
    RaiseVec rest, prior, axis;
    uint32_t quiet, turn, strong, armed;
    int32_t velocity, travel, gravity, peak;
    uint32_t age, rising, braking, settled;
    uint32_t sensorTime, anchored, since, frames, errors, misses;
} RaiseState;

enum { RAISE_TIP=150 };
enum { RAISE_WATERMARK=21, RAISE_PAIR_WATERMARK=39, RAISE_HZ=25, RAISE_SETTLE=56, RAISE_PERIOD=200 };

static __attribute__((noinline)) void raise_disarm(RaiseState *s) {
    s->armed=s->quiet=s->turn=s->strong=s->age=0;
    s->active=s->still=s->reversals=s->unload=s->rough=0;
    s->spin.x=s->spin.y=s->spin.z=s->sweep=s->tip=s->lobe=s->press=0;
}
static inline void raise_gap(RaiseState *s) {
    raise_disarm(s);
    s->anchored=s->since=0;
    ++s->errors;
}
static inline int32_t raise_dot(RaiseVec a, RaiseVec b) {
    return a.x*b.x+a.y*b.y+a.z*b.z;
}
static inline RaiseVec raise_delta(RaiseVec a, RaiseVec b) {
    RaiseVec d={a.x-b.x,a.y-b.y,a.z-b.z};
    return d;
}
static inline int32_t raise_sq(RaiseVec d) { return raise_dot(d,d); }
static inline int32_t raise_abs(int32_t x) { return x<0?-x:x; }

static inline void raise_rest(RaiseState *s, RaiseVec d, int32_t g) {
    s->rest.x+=d.x/8; s->rest.y+=d.y/8; s->rest.z+=d.z/8;
    s->gravity+=(g*128-s->gravity)/16;
}
static __attribute__((noinline)) RaiseVec raise_cross(RaiseVec u, RaiseVec r, int32_t scale) {
    RaiseVec out={(u.y*r.z-u.z*r.y)/scale,(u.z*r.x-u.x*r.z)/scale,
                  (u.x*r.y-u.y*r.x)/scale};
    return out;
}

static __attribute__((noinline)) int raise_sample(RaiseState *s, RaiseVec a, RaiseVec w, int dark, int paired) {

    int32_t p=raise_sq(a);
    if(p>3100*3100){raise_disarm(s);return 0;}

    const int low=p<240*240;
    if(low){
        if(++s->unload>=3 || !s->age || s->peak<520){
            raise_disarm(s);return 0;
        }
    }else s->unload=0;
    int32_t g=0;
    for(int32_t b=2048;b;b>>=1){
        int32_t n=g+b;
        if(n*n<=p)g=n;
    }
    RaiseVec up=s->rest;
    if(!low){up.x=a.x*1024/g;up.y=a.y*1024/g;up.z=a.z*1024/g;}
    int32_t step=raise_sq(raise_delta(up,s->prior));
    s->prior=up;
    RaiseVec d=raise_delta(up,s->rest);
    int32_t tilt=raise_sq(d);
    int32_t dz=g-((s->gravity+64)/128);
    int32_t err=raise_abs(dz);

    RaiseVec rate={w.x/4,w.y/4,w.z/4};
    const int32_t speed=raise_sq(rate);

    if(!s->armed || (!dark && !paired)){

        s->age=s->turn=s->strong=0;
        if(raise_abs(g-1024)>115 || speed>236*236){raise_disarm(s);return 0;}

        int32_t jump=raise_abs(g-s->velocity);
        if(paired)s->velocity=g;

        if(paired && speed<=96*96 && tilt<=32*32 && err<=22 && step<=142*142 && step>=80*80)step=0;
        if(!s->quiet || tilt>122*122 || step>(paired?230*230:156*156) || err>90 ||
           raise_sq(raise_delta(up,s->axis))>128*128){
            raise_disarm(s);
            s->rest=s->axis=up; s->gravity=128*g; s->quiet=1;
            return 0;
        }
        if(tilt>68*68 || step>86*86 || err>46){

            if(paired && speed<=96*96 && err<=84 && tilt<=115*115 &&
               (step>=56*56 || jump>=40) && s->still>=2)
                s->still-=s->still==3?1:2;
            else{
                if(paired)s->still=0;
                s->quiet=s->quiet>4?s->quiet-4:0;
            }
        }else{
            if(paired){

                if(err>17 || step>42*42 || tilt>50*50 || speed>96*96)s->still=0;
                else if(s->still<4)++s->still;
            }
            raise_rest(s,d,g);
            if(s->quiet<RAISE_SETTLE)++s->quiet;
        }
        s->armed=s->quiet==RAISE_SETTLE;
        if(paired && s->armed)s->velocity=s->still=0;
        return 0;
    }

    const int32_t vertical=dz-(tilt/64)*g/32768;

    if((!s->age && dz < -745) || speed>3550*3550){raise_disarm(s);return 0;}
    if(tilt<32*32 && err<30 && speed<66*66){
        if(++s->still>=5){
            s->active=s->reversals=s->rough=0;
            s->spin.x=s->spin.y=s->spin.z=s->sweep=s->tip=s->lobe=0;
            if(!s->age)s->press=0;
            s->still=5;
        }
    }else s->still=0;
    if(s->still<5){

        if(err>89 && (dz>0?1:-1)!=s->lobe){
            s->lobe=dz>0?1:-1;
            ++s->reversals;
        }

        if(step>220*220 || speed>2000*2000 ||
           (err>220 && (!paired || s->active>=RAISE_HZ || raise_abs(vertical)>78)))
            ++s->rough;

        const int extended=paired && s->active<RAISE_HZ && s->reversals<4 &&
                           ((uint32_t)s->sweep+128u)>256u;
        if(s->rough>=(extended?19u:15u) || s->reversals>=5){raise_disarm(s);return 0;}

        if(++s->active>54 || (s->active>=30 && tilt<46*46 && err<40 && speed<162*162)){
            if(tilt>85*85 || err>55 || speed>220*220){raise_disarm(s);return 0;}
            s->spin.x=s->spin.y=s->spin.z=s->sweep=s->tip=s->lobe=0;
            if(!s->age)s->press=0;
            s->active=s->reversals=s->rough=0;
        }
        if(paired){

            RaiseVec v={4*s->rest.x+s->spin.x,4*s->rest.y+s->spin.y,4*s->rest.z+s->spin.z};
            RaiseVec half=raise_cross(v,rate,11734);
            v.x+=half.x;v.y+=half.y;v.z+=half.z;
            RaiseVec dv=raise_cross(v,rate,5867+speed/23468);
            s->spin.x+=dv.x;s->spin.y+=dv.y;s->spin.z+=dv.z;

            if(speed-rate.z*rate.z>4*4 && s->tip<RAISE_TIP)
                s->tip+=raise_abs(rate.x)+raise_abs(rate.y);
            s->sweep+=raise_dot(s->rest,rate)/1024;
        }
    }

    RaiseVec predicted={s->spin.x/4,s->spin.y/4,s->spin.z/4};
    const int32_t agreement=s->tip>=RAISE_TIP?raise_dot(predicted,d):0;

    const int swept=paired && raise_abs(s->sweep)>4200;

    const int residual=s->peak<100 || (s->peak<160 && s->settled>=5 && s->age>=20);
    if(s->age && residual && ((vertical>=30 && s->settled>=3) || (s->braking && vertical>=14)))s->age=0;

    if(!s->age && vertical < -18)s->press=1;
    if(!s->age && vertical>=10){
        s->velocity=s->travel=s->peak=0;
        s->braking=s->settled=s->rising=0;
        s->age=1;
    }
    if(s->age){
        s->velocity+=vertical;
        s->travel+=s->velocity;
        if(s->velocity>s->peak)s->peak=s->velocity;
        if(vertical>=8 && !s->braking)++s->rising;
        if(vertical<=-8 && s->peak>=35){
            if(!s->braking)s->settled=0;
            ++s->braking;
        }
        s->settled=(raise_abs(vertical)<24 && step<52*52 && speed<112*112)?s->settled+1:0;

        const int32_t margin=40+s->peak/2;

        const int32_t rise=s->travel-s->velocity*(int32_t)(s->age+1)/2;

        const int32_t noiseFloor=88*((int32_t)s->age-10);

        const int caught=paired && s->reversals<4 && tilt>140*140 &&
                         s->peak>=300 && s->braking>=3 && s->velocity*3<=s->peak;
        const int recoil=s->braking>=2 && vertical>=((swept||caught)?105:38);
        const int inverted=tilt>1270*1270 && (s->age>10 || s->peak<550);
        const int pushed=s->rising>=3 || (s->rising>=2 && s->peak>=340);

        const uint32_t settleNeeded=s->peak>170 && s->velocity*5>s->peak ? 4u:2u;

        const int inHand=swept && (!s->press || s->tip>=RAISE_TIP) && err<105 && speed<620*620 &&
                         tilt<105*105 && pushed && s->peak>=103 && rise>=1240 &&
                         s->braking>=2 && s->reversals<=3;

        if(inverted || ++s->age>40 || (recoil && !inHand)){
            s->age=0;
        }else if(s->velocity < -margin){
            if(!paired || s->age>9 || s->peak<850 || !pushed || speed<660*660)s->age=0;
        }else if(s->peak>=68 && pushed && s->braking>=2 &&
                 s->velocity<=margin && s->velocity<=s->peak/2 &&
                 (s->settled>=settleNeeded || inHand) && rise>=1240 && rise>=noiseFloor &&
                 (inHand || (tilt<49*49 ? !s->press : paired && agreement>tilt/3))){
            raise_disarm(s);return dark;
        }else if((s->settled>=10 && s->braking>=2) ||
                 (s->age>=5 && s->peak<31) ||
                 (s->age>=8 && (s->rising<2 || s->peak<50)) ||

                 (s->rough>=5 && s->settled>=3 && s->braking>=2 && s->velocity>s->peak/2) ||
                 (s->settled>=5 && s->braking>=2 &&
                  ((s->peak>=170 && s->rising<=3) ||
                   (s->velocity<=margin && rise<800 && s->rising<=4)))){
            s->age=0;
        }
    }

    if(tilt>(paired?53*53:69*69) && err<130){
        if(s->turn && raise_dot(d,s->axis)<0)s->turn=s->strong=0;
        if(!s->turn)s->axis=d;
        if(s->turn<32)++s->turn;

        int sliding=paired?agreement<tilt/2:(dz>=5 && raise_abs(vertical)<13 && s->turn<16);

        const int brief=s->active<RAISE_HZ && tilt<97*97 && !s->rough;
        if(sliding || err>=55 || speed>(brief?40*40:200*200) || (tilt<97*97 && (step>=34*34 || err>=25)))s->strong=0;

        else if(step>110*110)s->strong=1;
        else if(s->strong<(paired?4u:3u))++s->strong;
        if(s->strong>=(paired?4u:3u) && (tilt>275*275 || (tilt>151*151 && s->turn>=5) ||
            (s->turn>=(paired?(brief?10u:7u):11u) && step<34*34 && err<25))) {raise_disarm(s);return dark;}
    }else s->turn=s->strong=0;

    if(!s->age && !s->turn && err<23 && tilt<34*34)
        raise_rest(s,d,g);
    return 0;
}

static inline int raise_motion(RaiseState *s,RaiseVec a,RaiseVec gyro,int dark){
    return raise_sample(s,a,gyro,dark,1);
}
static inline int raise_observe(RaiseState *s,RaiseVec a,int dark){
    RaiseVec zero={0,0,0};
    return raise_sample(s,a,zero,dark,0);
}

static inline int32_t raise_axis(const uint8_t *p,uint32_t shift) {
    int32_t raw=(int16_t)((uint32_t)p[0]|((uint32_t)p[1]<<8));
    return raw/(1<<(shift&7u));
}

static inline int raise_decode_mixed(RaiseState *s,const uint8_t *data,uint32_t n,uint32_t fading) {
    uint32_t pos=0, first=0;
    const uint32_t stride=s->paired?13:7, tag=s->paired?0x8c:0x84;

    while(pos<n){
        unsigned h=data[pos]&0xfc;
        if(h==0x48 && n-pos>=5)pos+=5;
        else if(s->paired && (h==0x84||h==0x88) && n-pos>=7 && !s->anchored)pos+=7;
        else break;
    }
    if(pos){raise_disarm(s);s->anchored=s->since=0;}
    first=pos;
    while(n-pos>=stride && (data[pos]&0xfc)==tag)pos+=stride;
    if(pos!=n || pos==first){raise_gap(s);return -1;}
    const uint8_t *end=data+n;
    const uint32_t count=(pos-first)/stride;
    s->since+=count;
    if((end[0]&0xfc)==0x44) {
        uint32_t stamp=end[1]|((uint32_t)end[2]<<8)|((uint32_t)end[3]<<16);

        uint32_t span=(stamp-s->sensorTime)&0xffffffu;
        int invalid=s->anchored && (!span || raise_abs((int32_t)span-(int32_t)(1024u*s->since))>2048);
        s->sensorTime=stamp; s->anchored=1; s->since=0;
        if(invalid){ raise_gap(s); return -1; }
    } else if((end[0]&0xfc)!=tag || s->since>100) { raise_gap(s); return -1; }
    int lift=0;
    for(pos=first;pos<n;pos+=stride){
        const uint8_t *b=data+pos+1;
        RaiseVec w={0,0,0};
        if(s->paired){
            w.x=raise_axis(b,0);w.y=raise_axis(b+2,0);w.z=raise_axis(b+4,0);b+=6;
        }
        RaiseVec v={raise_axis(b,s->shift),raise_axis(b+2,s->shift),raise_axis(b+4,s->shift)};
        lift |= raise_sample(s,v,w,!fading,s->paired);
        if(fading)--fading;
    }
    s->frames+=count;
    return lift;
}
static inline int raise_decode(RaiseState *s,const uint8_t *data,uint32_t n,int dark) {
    return raise_decode_mixed(s,data,n,dark?0:n/(s->paired?13:7));
}
