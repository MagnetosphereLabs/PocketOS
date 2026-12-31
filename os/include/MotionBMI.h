#pragma once

namespace activeBMI {
constexpr uint8_t Status=0x03, Accel=0x0c, Internal=0x21, Length=0x24,
  Data=0x26, FeaturePage=0x2f, AccConf=0x40, GyroConf=0x42, Filter=0x45,
  Config0=0x48, Config1=0x49, Init=0x59, InitAddress=0x5b, InitData=0x5e,
  CrtControl=0x69, Offset6=0x77, Gains=0x78, Power=0x7c, Enable=0x7d, Cmd=0x7e;
constexpr uint8_t Empty=0x80, Pair=0x8c, Time=0x44, Config=0x48, Skip=0x40;
constexpr uint32_t TickMask=0xffffffu;
constexpr float AccG=8.f/32768.f, GyroDps=2000.f/32768.f;

inline uint32_t u24(const uint8_t* p) {
  return uint32_t(p[0])|(uint32_t(p[1])<<8)|(uint32_t(p[2])<<16);
}
inline int16_t i16(const uint8_t* p) {
  return int16_t(uint16_t(p[0])|(uint16_t(p[1])<<8));
}
inline V3 vec(const uint8_t* p,float factor) {
  return {factor*i16(p),factor*i16(p+2),factor*i16(p+4)};
}
inline float crossFactor(uint8_t n) {
  return float(int(n&63)-int(n&64))/512.f;
}

struct Timebase {
  uint32_t hz=100, logical=0, lastTicks=0, baseTicks=0, baseHost=0;
  uint32_t periodQ16=0, fraction=0, frames=0;
  bool anchored=false, disciplined=false;
  void reset(unsigned rate,uint32_t host) {
    *this={};
    hz=rate;
    logical=host;
    periodQ16=uint32_t(1000000u/rate)<<16;
  }
  uint32_t advance() {
    fraction+=periodQ16;
    logical+=fraction>>16;
    fraction&=65535u;
    ++frames;
    return logical;
  }
  bool anchor(uint32_t ticks,uint32_t host) {
    const uint32_t step=25600u/hz;
    if (anchored) {
      const uint32_t span=(ticks-lastTicks)&TickMask;
      const uint32_t expected=frames*step;

      if (span>expected+2*step || expected>span+2*step) return false;
      const uint32_t run=(ticks-baseTicks)&TickMask, elapsed=host-baseHost;
      if (run>=25600 || elapsed>2000000) {

        if(run>=25600 && run<59000 && elapsed<2400000) {
          const uint32_t measured=uint32_t(((uint64_t(elapsed)*step)<<16)/run);
          const uint32_t nominal=(1000000u/hz)<<16;
          if(measured>=nominal-nominal/20 && measured<=nominal+nominal/20) {
            periodQ16=disciplined ? uint32_t((uint64_t(periodQ16)*3+measured+2)/4) : measured;
            disciplined=true;
          }
        }
        baseTicks=ticks;
        baseHost=host;
      }
    } else {
      baseTicks=ticks;
      baseHost=host;
      anchored=true;
    }
    lastTicks=ticks;
    frames=0;
    return true;
  }
};

struct Stream {
  Timebase clock;
  float zx=0;
  uint32_t count=0;
  bool contiguous=false;
  void reset(unsigned hz,uint32_t now,float factor) {
    clock.reset(hz,now);
    count=0;
    contiguous=false;
    zx=factor;
  }
  void discontinuity(const char* hint) {
    if (s.fifoDrops!=0xffffffffu) ++s.fifoDrops;
    contiguous=false;
    motion.fresh=false;
    motion.stillReset();
    s.moving=true;
    if (s.calibrated||s.calibrating) motion.lost(hint);
  }
  void pair(const uint8_t* gyro,const uint8_t* acc) {
    V3 w=vec(gyro,GyroDps);

    const bool clipped=fabsf(w.x)>=1995.f||fabsf(w.y)>=1995.f||fabsf(w.z)>=1995.f;
    if (clipped && s.calibrated) motion.lost("Gyro limit. Re-zero");
    w.x-=w.z*zx;
    motion.sample(clock.advance(),vec(acc,AccG),w);
    ++count;
    contiguous=true;
  }

  bool consume(const uint8_t* p,unsigned bytes,uint32_t host) {
    while(bytes) {
      const uint8_t h=*p++ & 0xfc;
      --bytes;
      if (h==Empty) return true;
      if (h==Pair) {
        if(bytes<12) return true;
        pair(p,p+6);
        bytes-=12; p+=12;
      } else if(h==Time) {
        if (bytes<3 || !contiguous) return true;
        return clock.anchor(u24(p),host);
      } else if(h==Skip) {
        return false;
      } else if(h==Config || h==0x84 || h==0x88) {

        const unsigned len=h==Config?4u:6u;
        if(bytes<len) return true;
        if(contiguous) return false;
        p+=len; bytes-=len;
      } else return false;
    }
    return true;
  }
};
Stream fifo;

#define M5UNIFIED_IMPLEMENTATION
#include <utility/imu/BMI270_config.inl>
#undef M5UNIFIED_IMPLEMENTATION
static_assert(sizeof(bmi270_config_file)==8192,"Standard BMI270 firmware required");
m5::IMU_Base* ic=nullptr;
bool connect() {
  ic=M5.Imu.getType()==m5::imu_bmi270 ? M5.Imu.getImuInstancePtr(0) : nullptr;
  return ic!=nullptr;
}
bool read(uint8_t reg,uint8_t* data,unsigned n=1) {
  if (!ic || !ic->readRegister(reg,data,n)) return false;
  delayMicroseconds(3);
  return true;
}
bool write(uint8_t reg,const uint8_t* data,unsigned n) {
  if (!ic) return false;
  const bool ok=ic->writeRegister(reg,data,n);

  delayMicroseconds(470);
  return ok;
}
bool put(uint8_t reg,uint8_t value) { return write(reg,&value,1); }
bool checked(uint8_t reg,uint8_t value,uint8_t mask=0xff) {
  uint8_t v;
  return put(reg,value) && read(reg,&v) && !((v^value)&mask);
}
void off() {
  if (!ic) return;

  if (!checked(Power,0,1)) put(Power,0);
  if (!checked(Config1,0x10)) put(Config1,0x10);
  if (!checked(Enable,0,15)) put(Enable,0);
  s.fifoHz=0;
}
bool page(uint8_t index) { return checked(FeaturePage,index,7); }
bool gainOn() {
  uint8_t control;
  return read(Offset6,&control) && checked(Offset6,control|0x80);
}
float factor() {
  uint8_t v[2];
  return page(0)&&read(0x3c,v,2) ? crossFactor(v[0]) : 0.f;
}
struct Saved {
  uint8_t tag[4]={'C','R','T',1};
  uint8_t unit[6]={};
  uint8_t gain[3]={};
  uint8_t check=0;
  uint8_t crc() const {
    uint8_t c=0;
    const auto* p=reinterpret_cast<const uint8_t*>(this);
    for(unsigned i=0;i<sizeof(*this)-1;++i) {
      c^=p[i];
      for(int b=0;b<8;b++) c=uint8_t((c<<1)^((c&128)?7:0));
    }
    return c;
  }
  Saved() {
    const uint64_t mac=ESP.getEfuseMac();
    memcpy(unit,&mac,6);
  }
  bool valid() const {
    Saved current;
    return !memcmp(this,&current,10) && check==crc();
  }
};
static_assert(sizeof(Saved)==14,"Trim record layout");

bool restore() {
  Preferences nvs;
  Saved record;
  if(!nvs.begin("pocket",true,"settings") ||
     nvs.getBytesLength("gyroCrt")!=sizeof(record) ||
     nvs.getBytes("gyroCrt",&record,sizeof(record))!=sizeof(record) || !record.valid())
    return false;
  uint8_t readback[3];

  uint8_t old;
  if(!read(Offset6,&old)||!checked(Offset6,old&0x7f)) return false;
  if(write(Gains,record.gain,3) && read(Gains,readback,3) &&
     !memcmp(record.gain,readback,3) && gainOn()) return true;
  put(Offset6,old&0x7f);
  return false;
}
bool saveTrim() {
  uint8_t status[2], verify[3];
  Saved record;
  if(!page(0) || !read(0x38,status,2) || (status[0]&0x3f) ||
     !read(Gains,record.gain,3) || !read(Gains,verify,3) ||
     memcmp(record.gain,verify,3) || !gainOn()) return false;
  s.crtReady=true;
  record.check=record.crc();
  Preferences nvs;
  Saved saved;
  s.crtSaved=nvs.begin("pocket",false,"settings") &&
             nvs.putBytes("gyroCrt",&record,sizeof(record))==sizeof(record) &&
             nvs.getBytes("gyroCrt",&saved,sizeof(saved))==sizeof(saved) &&
             saved.valid() && !memcmp(&record,&saved,sizeof(record));
  return true;
}

struct Trim {
  enum Stage:uint8_t {Idle,Check,Reset,Upload,Boot,Acc,Run,Abort} stage=Idle;
  uint32_t start=0,last=0,quiet=0,cool=0;
  uint16_t pos=0;
  uint8_t stuck=0;
  V3 rest;
  bool cancelled=false,recover=false;
  void finish(uint32_t now,bool usable=true) {
    off();
    s.available=usable;
    stage=Idle;
    s.crtBusy=false;
    cool=now;
    quiet=0;
  }
  void reset(uint32_t now,bool recovery=false) {
    if(!put(Cmd,0xb6)) { finish(now,false);return; }
    recover=recovery;
    start=now;
    stage=Reset;
  }
  void fault(uint32_t now) {

    if (!recover) reset(now,true);
    else finish(now,false);
  }
  void tick(bool eligible,uint32_t now) {
    if(stage==Idle) {
      if(s.crtReady || !eligible || !ic || (cool && now-cool<60000)) return;
      s.crtBusy=true;
      cancelled=false;
      recover=false;
      start=last=now;
      if(!s.available) {reset(now,true);return;}
      if(!put(Power,0)||!put(AccConf,0xa8)||!put(GyroConf,0xa8)||
         !put(Enable,6)) {finish(now);return;}
      stage=Check;
      return;
    }
    cancelled|=!eligible;
    uint8_t val=0;
    switch(stage) {
    case Check: {
      if(cancelled || now-start>6000) {finish(now);return;}
      if(now-last<40 || now-start<100) return;
      if(now-last>130) quiet=0;
      last=now;
      uint8_t data[12];
      if(!read(Status,&val) || (val&0xc0)!=0xc0 || !read(Accel,data,sizeof(data))) {
        quiet=0;return;
      }
      const V3 a=vec(data,AccG), w=vec(data+6,GyroDps);
      if(fabsf(a.norm()-1.f)>.04f || w.norm()>1.4f) {quiet=0;return;}
      if(!quiet || (a-rest).norm()>.022f) {
        rest=a;quiet=now;return;
      }
      if(now-quiet>=1500) reset(now);
      return;
    }
    case Reset:
      if(now-start<4) return;
      if(!put(Power,0) || !put(Init,0)) { fault(now);return; }
      pos=0;
      stage=Upload;
      return;
    case Upload: {
      constexpr unsigned Chunk=128;
      const uint8_t addr[2]={uint8_t((pos>>1)&15),uint8_t(pos>>5)};
      if(!write(InitAddress,addr,2) ||
         !write(InitData,bmi270_config_file+pos,Chunk)) { fault(now);return; }
      pos+=Chunk;
      if(pos==sizeof(bmi270_config_file)) {
        if(!put(Init,1)) { fault(now);return; }
        start=now;
        stage=Boot;
      }
      return;
    }
    case Boot:
      if(now-start<5) return;
      if(!read(Internal,&val) || (val&15)!=1) {
        if(now-start>50) fault(now);
        return;
      }
      if(!put(0x58,0xff)) {fault(now);return;}
      if(cancelled||recover) {finish(now);return;}
      if(!gainOn() || !put(Enable,4)) {fault(now);return;}
      start=now;
      stage=Acc;
      return;
    case Acc: {
      if(cancelled) {finish(now);return;}
      if(now-start<35) return;
      uint8_t select[2]={0,1};
      if(!checked(CrtControl,4,4) || !page(1) || !write(0x32,select,2) ||
         !read(0x32,select,2) || select[0] || (select[1]&3)!=1 ||
         !put(Cmd,0x02)) { fault(now);return; }
      stage=Run;
      start=last=now;
      stuck=0;
      return;
    }
    case Run:
    case Abort:
      if(now-last<10) return;
      last=now;
      if(!read(CrtControl,&val)) {
        if(++stuck>=3) fault(now);
        return;
      }
      stuck=0;
      if(!(val&4)) {

        if(stage==Run && !cancelled && saveTrim()) finish(now);
        else fault(now);
      } else if(stage==Run && (cancelled || now-start>2300)) {
        const uint8_t block[2]={0,3};
        if(!page(1) || !write(0x32,block,2) || !put(Cmd,0x02)) {
          fault(now); return;
        }
        stage=Abort;
        start=now;
      } else if(stage==Abort && now-start>100) fault(now);
      return;
    case Idle: return;
    }
  }
};
Trim trim;

struct Driver {
  uint32_t lastPair=0;
  uint8_t failures=0;
  bool backlog=false;
  unsigned rate=0;
  void direct(uint32_t t) {
    uint8_t status, data[12];
    if (!read(Status,&status) || (status&0xc0)!=0xc0 || !read(Accel,data,sizeof(data))) {
      motion.stale(t);
      return;
    }
    V3 gyro=vec(data+6,GyroDps);
    gyro.x-=gyro.z*fifo.zx;
    motion.sample(t,vec(data,AccG),gyro);
  }
  void fallback(uint32_t t) {

    put(Config1,0x10);
    put(Enable,0x0e);
    s.fifoHz=0;
    backlog=false;
    motion.enter(t);
  }
  void start(unsigned hz,uint32_t t) {
    rate=hz;
    motion.enter(t);
    lastPair=t;
    failures=0;backlog=false;
    const uint8_t odr=hz==200 ? 9 : 8;
    uint8_t status;
    if(!connect() || !read(Internal,&status) || (status&15)!=1) {
      s.fifoHz=0;
      s.available=false;
      s.hint="IMU unavailable";
      return;
    }
    fifo.reset(hz,t,factor());
    const bool ok=checked(Power,0,1) && checked(Enable,0,15) &&
      checked(Config1,0x10) && checked(AccConf,0xa0|odr) &&
      checked(GyroConf,0xe0|odr) && checked(0x41,2,3) && checked(0x43,0,7) &&
      checked(Filter,0x88) && checked(Config0,2,3) &&
      checked(Enable,0x0e,15) && put(Cmd,0xb0) && checked(Config1,0xd0);
    if(!ok) {
      fifo.discontinuity("IMU direct mode");
      fallback(t);
      return;
    }
    s.fifoHz=hz;
    motion.poll=t;
  }
  void fault(uint32_t t) {
    fifo.discontinuity("Data gap. Re-zero");
    if(++failures>=3 || !put(Cmd,0xb0)) {fallback(t);return;}
    fifo.reset(rate,t,fifo.zx);
    lastPair=t;
    backlog=false;
  }
  void service(uint32_t t) {
    if(!s.fifoHz) {
      if(t-motion.poll>=SamplePeriod) {motion.poll=t;direct(t);}
      return;
    }
    if(!backlog && t-motion.poll<10000) return;
    motion.poll=t;
    uint8_t len[2], bytes[13*8+4];
    if(!read(Length,len,sizeof len)) {fault(t);return;}
    const unsigned n=len[0]|((len[1]&0x3fu)<<8);
    if(n>2048) {fault(t);return;}
    backlog=n>sizeof(bytes)-4;
    if(n) {
      const unsigned size=backlog?sizeof(bytes):n+4;
      const uint32_t prev=fifo.count;
      if(!read(Data,bytes,size) || !fifo.consume(bytes,size,micros())) {
        fault(t);return;
      }
      if(fifo.count!=prev) {
        lastPair=t;
        failures=0;
      }
    }
    if(t-lastPair>300000) fault(t);
  }
};
Driver driver;
}
