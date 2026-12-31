#include "Raise.h"
#include "RaiseCore.h"
#include "ULP.h"
#include <cstring>
#include <math.h>
#include <Arduino.h>
#include <M5Unified.h>

namespace liftwake {
namespace {
constexpr uint8_t AccConf=0x40, GyrConf=0x42, GyrRange=0x43;
constexpr uint8_t FifoDown=0x45, WaterLo=0x46, WaterHi=0x47;
constexpr uint8_t Fifo0=0x48, Fifo1=0x49, MapData=0x58;
constexpr uint8_t FifoLength=0x24, FifoData=0x26, Command=0x7e;
constexpr uint8_t PwrConf=0x7c, PwrCtrl=0x7d, Flush=0xb0;

constexpr uint8_t LowAccel=0x26, LowGyro=0x26;
uint32_t events=0;
const char *last="Ready";

struct Session {
    m5::IMU_Base *imu=nullptr;
    uint8_t power[2]{}, acc[2]{}, gyro[2]{}, fifo[5]{}, mapping=0;
    bool borrowed=false, blocked=false, hostOnly=false, plain=false;
    bool fullyDark=false, gyroSaved=false, bridge=false;
    uint32_t retryMs=0;
    uint32_t previous=0, beat=0;
    RaiseState detector{};

    bool write(uint8_t reg,uint8_t val) const {
        for(int i=0;i<2;++i){
            const bool ok=imu->writeRegister8(reg,val);

            delayMicroseconds(500);
            if(ok)return true;
        }
        return false;
    }
    void release() {
        if(!imu)return;

        bool ok=write(PwrConf,0);
        ok&=write(PwrCtrl,0);
        ok&=write(Fifo1,0x10);
        ok&=write(AccConf,acc[0]);
        if(gyroSaved) {
            ok&=write(GyrConf,gyro[0]);
            ok&=write(GyrRange,gyro[1]);
        }
        for(unsigned j=0;j<5;++j)ok&=write(FifoDown+j,fifo[j]);
        ok&=write(MapData,mapping);
        ok&=write(Command,Flush);
        if(power[0])ok&=write(PwrConf,power[0]);
        if(!ok){++events;last="IMU restore error";}
        imu=nullptr;
    }
    bool configure(bool pair) {

        const uint8_t watermark=pair?RAISE_PAIR_WATERMARK:RAISE_WATERMARK;
        const uint8_t layout=pair?0xd0:0x50, enable=pair?6:4;
        if(!write(PwrConf,0) || !write(PwrCtrl,0) || !write(Fifo1,0x10) ||
           !write(AccConf,LowAccel))return false;

        if(pair && (!gyroSaved || !write(GyrConf,LowGyro) ||
                    !write(GyrRange,gyro[1]&0xf8)))return false;

        if(!write(FifoDown,0x88) || !write(WaterLo,watermark) ||
           !write(WaterHi,0) || !write(Fifo0,2) || !write(MapData,0x03) ||
           !write(Fifo1,layout) || !write(PwrCtrl,enable) ||
           !write(Command,Flush) || !write(PwrConf,3))return false;
        uint8_t p[2],f[5],v[2],mappingRead;
        if(!imu->readRegister(PwrConf,p,2) || p[0]!=3 || p[1]!=enable ||
           !imu->readRegister(FifoDown,f,5) || f[0]!=0x88 || f[1]!=watermark ||
           f[2] || (f[3]&3)!=2 || f[4]!=layout ||
           !imu->readRegister(MapData,&mappingRead,1) || mappingRead!=0x03 ||
           !imu->readRegister(AccConf,v,2) || v[0]!=LowAccel || v[1]!=acc[1])return false;
        if(pair && (!imu->readRegister(GyrConf,v,2) || v[0]!=LowGyro ||
                    (v[1]&7)))return false;

        detector={};
        detector.shift=4u-(acc[1]&3u);
        detector.address=imu->getAddress();
        detector.paired=pair;
        bridge=false;
        return true;
    }
    bool accelOnly() {
        if(!configure(false))return false;
        ++events;
        last="Accel only";
        return true;
    }
    bool setup(uint32_t now) {
        if(M5.Imu.getType()!=m5::imu_bmi270)return false;
        auto *m=M5.Imu.getImuInstancePtr(0);
        if(!m || !m->readRegister(PwrConf,power,2) || power[1]!=0 || (power[0]&1) ||
           !m->readRegister(AccConf,acc,2) || !m->readRegister(FifoDown,fifo,5) ||
           !m->readRegister(MapData,&mapping,1))return false;

        imu=m;
        previous=now;
        gyroSaved=m->readRegister(GyrConf,gyro,2);
        return (gyroSaved&&configure(true)) || accelOnly();
    }
    bool resetStream(bool nonAps) {

        raise_disarm(&detector);
        bridge=false;
        detector.anchored=detector.since=detector.misses=0;
        plain|=nonAps;
        return write(PwrConf,0) && write(Command,Flush) && (plain || write(PwrConf,3));
    }
    int read() {

        constexpr unsigned limit=56;
        uint8_t b[13*limit+4];
        if(!imu->readRegister(FifoLength,b,2))return -1;
        const unsigned n=b[0]|((b[1]&0x3fu)<<8);
        if(n<(detector.paired?RAISE_PAIR_WATERMARK:RAISE_WATERMARK))return 2;
        const unsigned stride=detector.paired?13:7;
        if(n>stride*limit || !imu->readRegister(FifoData,b,n+4))return -1;

        unsigned first=0;
        if(bridge){
            bridge=false;
            if(n>=5 && (b[0]&0xfc)==0x48)first=5;
            for(int i=0;i<2 && first+7<=n;++i){
                unsigned tag=b[first]&0xfc;
                if(tag!=0x84 && tag!=0x88)break;
                first+=7;
            }
        }

        const uint32_t before=detector.frames;
        int result=raise_decode(&detector,b+first,n-first,1);
        if(!result && detector.paired && detector.frames==before)return 2;
        return result;
    }
};
Session session;

struct Feed {
    bool open=false, carry=false, hit=false, seen=false, updated=false;
    uint32_t stamp=0, lastMs=0, darkAt=0, filled=0, hz=0;
    float sum[6]{};
};
Feed feed;
constexpr uint32_t WindowUs=1000000/RAISE_HZ;
int32_t quantize(float v,float scale) {
    const float counts=v*(scale/WindowUs);
    return counts<=-32768.f ? -32768 : counts>=32767.f ? 32767 : int32_t(lroundf(counts));
}
void disable(const char *why,uint32_t now) {
    ++events; last=why;
    session.release();

    uint32_t retry=session.retryMs;
    session={};
    session.blocked=true;
    session.previous=now;
    session.retryMs=retry==0 ? 5000 : retry<15000 ? 15000 : 60000;
}
}

bool active(){return session.imu!=nullptr || session.blocked || feed.open;}
uint32_t faults(){return events;}
const char *status(){return last;}
bool beginULP(){
    auto &s=session;
    if(!s.imu || !s.fullyDark || s.hostOnly || s.borrowed)return false;
    s.detector.misses=0;
    if(!pocketulp::start(s.detector)){
        s.hostOnly=true;
        ++events;
        const char *reason=pocketulp::status();
        last=!std::strcmp(reason,"ULP bus")?"CPU (ULP bus)":
             !std::strcmp(reason,"ULP clock")?"CPU (ULP clock)":
             !std::strcmp(reason,"ULP load")?"CPU (ULP image)":"CPU fallback";

        if(!s.resetStream(false))disable("IMU unavailable",s.previous);
        return false;
    }
    s.borrowed=true;
    s.beat=pocketulp::beats();
    return true;
}
bool healthyULP(){
    auto &s=session;
    if(!s.borrowed)return false;
    const auto beat=pocketulp::beats();
    const bool changed=s.beat!=beat;
    s.beat=beat;
    return changed && pocketulp::result()==0;
}
int endULP(bool timeout){
    auto &s=session;
    if(!s.borrowed)return 0;
    const uint32_t errors=s.detector.errors;
    const uint32_t frames=s.detector.frames;
    int result=pocketulp::stop(s.detector);
    s.borrowed=false;
    const uint32_t count=s.detector.errors-errors;
    if(timeout && !result)result=-1;
    if(result<0){
        ++events;
        s.hostOnly=true;
        last=timeout?"CPU (ULP timeout)":"CPU (ULP fault)";

        const bool ok=s.detector.paired?s.configure(false):s.resetStream(false);
        if(!ok)disable("IMU unavailable",s.previous);
    } else {
        events+=count;

        last=count?"ULP recovered":s.detector.frames!=frames?"ULP verified":"Ready";
    }
    return result;
}
void stop() {
    if(session.borrowed)endULP();
    if(active() || feed.carry) {
        session.release();
        session={};
        feed={};
    }
}

void share(bool visibleMonitor) {
    if(visibleMonitor==feed.open)return;
    if(visibleMonitor){
        stop();
        feed.open=true;
        session.detector.paired=1;
    }else{

        const bool carry=feed.seen && session.fullyDark;
        feed={};
        feed.carry=carry;
        if(!carry)session={};
    }
}

bool finishing(uint32_t now) {
    const auto &d=session.detector;
    if(!feed.open || !session.fullyDark || !d.armed)return false;
    const uint32_t age=now-feed.darkAt;

    return age<1600 && (d.active || d.age || d.turn || (age<80 && feed.filled));
}

void gap() {
    if(!feed.open)return;
    const uint32_t darkAt=feed.darkAt;
    feed={};
    feed.open=true;
    feed.darkAt=darkAt;
    raise_disarm(&session.detector);
}

void sample(uint32_t us,unsigned hz,float ax,float ay,float az,float gx,float gy,float gz) {
    if(!feed.open)return;
    const uint32_t period=hz==200?5000:hz==100?10000:16667;
    const uint32_t elapsed=us-feed.stamp;
    if(feed.seen && (feed.hz!=hz || !elapsed || elapsed>(hz?period*2:60000u)))gap();
    uint32_t span=hz || !feed.seen ? period : elapsed;
    feed.stamp=us;
    feed.hz=hz;
    feed.seen=feed.updated=true;
    const float input[6]={ax,ay,az,gx,gy,gz};
    while(span){
        const uint32_t left=WindowUs-feed.filled;
        const uint32_t count=span<left?span:left;
        for(int i=0;i<6;++i)feed.sum[i]+=input[i]*count;
        span-=count;
        feed.filled+=count;
        if(feed.filled==WindowUs){
            const auto *v=feed.sum;

            RaiseVec a={quantize(v[0],1024.f),quantize(v[1],1024.f),quantize(v[2],1024.f)};
            RaiseVec w={quantize(v[3],16.384f),quantize(v[4],16.384f),quantize(v[5],16.384f)};
            feed.hit|=raise_motion(&session.detector,a,w,1)!=0;
            feed.filled=0;
            for(float &part:feed.sum)part=0;
        }
    }
}

bool poll(uint32_t now,bool monitor,bool dark) {
    auto &s=session;
    if(!monitor){ stop();return false; }
    if(s.borrowed)return false;
    if(feed.open){
        if(dark && !s.fullyDark)feed.darkAt=now;
        s.fullyDark=dark;
        if(feed.updated){feed.lastMs=now;feed.updated=false;}
        else if(feed.seen && now-feed.lastMs>100)gap();
        const bool hit=feed.hit;
        feed.hit=false;
        return hit;
    }
    if(s.blocked){
        if(now-s.previous<s.retryMs)return false;
        s.blocked=false;
    }
    if(!active()){
        const bool carry=feed.carry;
        feed.carry=false;
        const auto prior=s.detector;
        if(!s.setup(now)){disable("IMU unavailable",now);return false;}
        if(carry && s.detector.paired){

            auto &d=s.detector;
            const auto address=d.address, shift=d.shift;
            d=prior;
            d.address=address;
            d.shift=shift;
            d.anchored=d.sensorTime=d.since=d.frames=d.misses=0;
            s.bridge=true;
        }
        s.fullyDark=dark;
        return false;
    }
    s.fullyDark=dark;
    if(now-s.previous<RAISE_PERIOD)return false;
    s.previous=now;
    int r=s.read();
    if(r==0 || r==1){
        s.detector.misses=0;
        if(s.retryMs){s.retryMs=0;last="IMU recovered";}
        return r==1;
    }
    if(r<0){++events; last="IMU retry"; raise_gap(&s.detector);}
    if(++s.detector.misses<3)return false;

    if(s.detector.paired){
        if(!s.accelOnly())disable("IMU unavailable",now);
        return false;
    }

    if(!s.plain && s.resetStream(true)){
        ++events;last="CPU fallback";s.hostOnly=true;
    } else disable("IMU unavailable",now);
    return false;
}
}
