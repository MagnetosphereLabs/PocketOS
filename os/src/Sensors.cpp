#include "Native.h"
#include "Sensors.h"
#include "HardwareProfile.h"
#include "RemoteMotion.h"
#include "Raise.h"
#include <math.h>
#include <string.h>

#include <Arduino.h>
#include "Marble.h"
#include <M5Unified.h>
#include <driver/temp_sensor.h>
#include <Preferences.h>

namespace sensors {
namespace {
constexpr float ToDeg = 57.2957795131f;
constexpr uint32_t SamplePeriod = 16667;
constexpr uint32_t GapLimit = 100000;
constexpr uint32_t BearingGap = 300000;

struct V3 {
  float x = 0, y = 0, z = 0;
  V3 operator-(V3 v) const { return {x-v.x,y-v.y,z-v.z}; }
  V3 operator+(V3 v) const { return {x+v.x,y+v.y,z+v.z}; }
  V3 operator*(float n) const { return {x*n,y*n,z*n}; }
  float dot(V3 v) const { return x*v.x+y*v.y+z*v.z; }
  V3 cross(V3 v) const { return {y*v.z-z*v.y,z*v.x-x*v.z,x*v.y-y*v.x}; }
  V3 unit() const {
    const float n=norm();
    return n>.001f ? (*this)*(1.f/n) : V3{0,0,1};
  }
  float norm() const { return sqrtf(dot(*this)); }
  bool valid() const { return isfinite(x) && isfinite(y) && isfinite(z); }
};
float wrapHeading(float a) {
  float wrapped = fmodf(a,360.0f);
  if (wrapped < 0) wrapped += 360.0f;
  return wrapped >= 360 ? 0 : wrapped;
}
Snapshot s;
remote6::Pointer* remotePointer=nullptr;
struct Motion {
  bool open = false;
  bool fresh = false;
  uint32_t poll = 0, last = 0, stableSince = 0;
  V3 gravity, gyroMean, bias;
  float rawRoll = 0, rawPitch = 0, zeroRoll = 0, zeroPitch = 0;
  float anchor = 0, varianceSum = 0, drift = 0;

  V3 vertical, lastOmega, upMean;
  float turn = 0;

  uint32_t settleUs=0, validUs=0, pauseUs=0, skippedUs=0;
  uint32_t shakeUs=0;
  bool shakeWarning=false;
  uint32_t quietUs=0, erraticUs=0, freeUs=0;
  V3 quietMean;
  unsigned quietCount=0;
  float quietSpread=0;
  void stillReset() {
    quietUs=quietCount=0;
    quietMean={};
    quietSpread=0;
  }
  void publishUp() {
    s.upX=vertical.x; s.upY=vertical.y; s.upZ=vertical.z;
  }

  void stationaryBias(V3 gyro, V3& rate, float shake, float accelErr, uint32_t elapsed) {
    if(s.moving || elapsed>50000 || !elapsed || shake>.012f || accelErr>.035f ||
       rate.dot(rate)>.50f*.50f) {
      stillReset();
    } else {
      const V3 delta=gyro-quietMean;
      quietMean=quietMean+delta*(1.f/float(++quietCount));
      quietSpread+=delta.dot(gyro-quietMean);
      quietUs+=elapsed;
      if (quietUs>=2400000) {
        const V3 residual=quietMean-bias;
        if (quietCount>=96 && quietSpread/(quietCount-1)<.038f &&
            residual.dot(residual)<.24f*.24f) {
          bias=bias+residual*.25f;
          rate=gyro-bias;
        }
        stillReset();
      }
    }
    if (!s.moving && rate.dot(rate)<.0144f) rate={};
  }
  unsigned samples = 0;

  void restart(const char* hint) {
    samples = 0;
    settleUs=validUs=pauseUs=skippedUs=shakeUs=0;
    shakeWarning=false;
    erraticUs=freeUs=0;
    stillReset();
    s.impact=false;
    varianceSum = 0;
    gyroMean = upMean = {};
    s.progress = 0;
    s.hint = hint;
  }
  void lost(const char* reason) {
    s.quality = 0;
    s.calibrated = false;
    s.unreliable = true;
    restart(reason);
  }
  void enter(uint32_t now) {
    open = true;
    fresh = false;
    poll = now - SamplePeriod;
    stableSince = last = now;
    s.moving = true;
    s.hint = "Hold still";
  }
  void leave() {
    open = fresh = false;
    s.calibrating = false;
    lost("Hold still");
  }
  void stale(uint32_t now) {
    if (uint32_t(now-last) > (s.calibrated ? BearingGap : GapLimit)) {
      s.moving = true;
      fresh = false;
      if (s.calibrated || s.calibrating) lost("Signal lost. Re-zero");
      if (uint32_t(now-last) > 500000) {
        s.available = false;
        s.hint = "IMU not responding";
      }
    }
  }

  void sample(uint32_t now,V3 acc,V3 gyro) {
    const float mag = acc.norm();
    const bool valid=acc.valid() && gyro.valid();
    if(marble::motion())marble::sample(now,acc.x,acc.y,acc.z,gyro.x,gyro.y,gyro.z);
    if(remotePointer)remotePointer->sample(now,acc.x,acc.y,acc.z,gyro.x,gyro.y,gyro.z);

    if(valid)
      liftwake::sample(now,s.fifoHz,acc.x,acc.y,acc.z,gyro.x,gyro.y,gyro.z);
    else liftwake::gap();
    if (!valid || (mag<.01f && !s.calibrated)) {
      stale(now);
      return;
    }
    stale(now);
    const uint32_t elapsed = fresh ? uint32_t(now-last) : 0;
    const float dt = float(elapsed)*1e-6f;
    s.available = true;
    last = now;
    s.ax=acc.x; s.ay=acc.y; s.az=acc.z;
    s.gx=gyro.x; s.gy=gyro.y; s.gz=gyro.z;
    const V3 up = mag>.01f ? acc*(1.0f/mag) : vertical;
    const float accelErr = fabsf(mag-1);
    const float rate = gyro.norm();
    if (!fresh) {
      gravity = up;
      fresh = true;
      stableSince = now;
      if (!s.calibrating && !s.calibrated) s.hint = "Hold still";
    }
    const float shake = (up-gravity).norm();

    if (accelErr < .12f) {

      const float tau = rate>5.f ? .037f : .071f;
      const float gain = dt/(tau+dt);
      gravity = gravity+(up-gravity)*gain;
      const float n = gravity.norm();
      if (n > .1f) gravity = gravity*(1/n);
      else gravity = up;
      rawRoll = atan2f(gravity.x, sqrtf(gravity.z*gravity.z+gravity.y*gravity.y))*ToDeg;
      rawPitch = atan2f(gravity.y,sqrtf(gravity.x*gravity.x+gravity.z*gravity.z))*ToDeg;
      s.roll = rawRoll-zeroRoll;
      s.pitch = rawPitch-zeroPitch;
    }
    if (rate > 1.9f || accelErr > .045f || shake > .02f) stableSince=now;
    s.moving = uint32_t(now-stableSince) < 220000;
    if (s.calibrating) {
      if (rate > 1.9f || accelErr > .065f || shake > .04f) {

        pauseUs+=elapsed;
        skippedUs+=elapsed;
        if (!samples || rate>8.f || accelErr>.16f || shake>.15f ||
            pauseUs>100000 || skippedUs>300000) restart("Keep still");
        return;
      }
      if (settleUs<220000) {
        settleUs+=elapsed;
        if (settleUs<220000) return;
      }
      if (samples && !pauseUs) validUs+=elapsed;
      pauseUs=0;

      const V3 delta = gyro-gyroMean;
      const float gain=1.f/float(++samples);
      gyroMean = gyroMean + delta * gain;
      upMean = upMean + (up-upMean)*gain;
      varianceSum += delta.dot(gyro-gyroMean);
      s.progress = validUs >= 2000000 ? 99 : int(validUs/20000);
      s.hint = "Keep still";
      if (validUs < 2000000 || samples < 40) return;
      if (varianceSum > .16f*float(samples-1)) {
        restart("Vibration. Retrying");
        return;
      }
      bias = gyroMean;
      s.heading = anchor;
      s.calibrating = false;
      s.calibrated = true;
      s.unreliable = false;
      s.progress = s.quality = 100;
      vertical = upMean.unit();
      publishUp();
      lastOmega = {};
      turn = anchor;
      drift = 0;
      s.hint = "Turn measured";
      return;
    }
    if (!s.calibrated) return;

    if (fabsf(gyro.x)>=1995.f || fabsf(gyro.y)>=1995.f || fabsf(gyro.z)>=1995.f) {
      lost("Gyro limit. Re-zero");
      return;
    }
    V3 omega=gyro-bias;
    stationaryBias(gyro,omega,shake,accelErr,elapsed);

    const V3 mean=(lastOmega+omega)*.5f;
    lastOmega=omega;
    const float speed=mean.norm();
    const float half=dt*(.5f/ToDeg);
    const float angle=speed*half;
    const float w=cosf(angle);
    const V3 d=mean*(speed>.001f ? sinf(angle)/speed : half);
    const V3 cross=vertical.cross(d);
    V3 predicted=vertical+(cross*w+cross.cross(d))*2.f;

    const float h=1.f+vertical.z;
    float deltaTurn;
    if (h<.18f || predicted.z<-.82f)
      deltaTurn=-mean.dot(vertical)*dt;
    else {
      const float z=h*d.z+vertical.x*d.x+vertical.y*d.y;
      const float scalar=h*w+cross.z;
      deltaTurn=-2.f*ToDeg*atan2f(z,scalar);
    }
    turn=wrapHeading(turn+deltaTurn);

    const V3 error=up-predicted;
    const float err2=error.dot(error);
    if (!s.moving && err2>=.04f) {

      predicted=up;
      drift+=2.f;
    } else if (accelErr<.10f && err2<.04f) {
      const float trust=(1.f-10.f*accelErr)*(1.f-25.f*err2);
      const float tau=s.moving ? 1.6f : .35f;
      predicted=predicted+error*(trust*dt/(tau+dt));
    }
    vertical=predicted.unit();
    publishUp();

    float lag=turn-s.heading;
    if (lag>180.f) lag-=360.f;
    if (lag<-180.f) lag+=360.f;
    const float smooth=.012f+.046f/(1.f+.07f*fabsf(lag));
    s.heading=fabsf(lag)<.002f ? turn :
              wrapHeading(s.heading+lag*dt/(smooth+dt));

    if (accelErr>.32f || err2>.16f || speed>650.f) {
      shakeUs+=elapsed;
      if (shakeUs>650000) shakeUs=650000;
    } else shakeUs=shakeUs>2*elapsed ? shakeUs-2*elapsed : 0;
    if (shakeUs>=350000) shakeWarning=true;
    else if (!shakeUs) shakeWarning=false;

    if (mag<.25f) freeUs+=elapsed; else freeUs=0;
    if (speed>1250.f || (shakeWarning && (accelErr>.28f || speed>500.f)))
      erraticUs=erraticUs>1200000u ? 1200000u : erraticUs+elapsed;
    else erraticUs=erraticUs>elapsed ? erraticUs-elapsed : 0;
    if (mag>3.25f || freeUs>=100000u || erraticUs>=850000u) s.impact=true;

    drift+=dt*((s.moving ? .095f : .055f)+(shakeWarning ? 1.f : 0.f))
           +.006f*fabsf(deltaTurn)+(elapsed>GapLimit ? 2.f : 0.f);
    s.quality=drift>=100.f ? 0 : int(100.5f-drift);
    if (s.impact && s.quality>49) s.quality=49;
    s.unreliable=s.impact || s.quality<40 || shakeWarning;
    s.hint=s.quality<40 ? "Drift. Re-zero" :
           shakeWarning ? "Hold still" : s.impact ? "Check your zero" : "Turn measured";
  }
};
Motion motion;

struct Thermal {
  uint32_t poll=0, last=0, highSince=0, coolSince=0;
  float values[5] = {};
  float baseline=0;
  unsigned count=0, next=0;
  bool warming=false, cooling=false;
  void sample(uint32_t ms,float t) {
    const uint32_t elapsed = ms-last;
    if (elapsed>4000 || !isfinite(t)) {
      s.tempValid=false;
      count=next=0;
      warming=cooling=false;
      s.trendCpm=0;
      if (!isfinite(t)) return;
    }
    last=ms;
    values[next]=t;
    next=(next+1)%5;
    if (count<5) ++count;
    float sorted[5];
    for (unsigned i=0;i<count;i++) {
      unsigned j=i;
      while (j && sorted[j-1]>values[i]) { sorted[j]=sorted[j-1]; --j; }
      sorted[j]=values[i];
    }
    const float temp=.5f*(sorted[count/2]+sorted[(count-1)/2]);
    if (!s.tempValid) baseline=temp;
    s.tempValid=true;
    s.tempC=temp;

    s.trendCpm=(temp-baseline)*2;
    baseline += (temp-baseline)*float(elapsed)/(30000.f+float(elapsed));

    if (temp>=78.f) {
      if (!warming) highSince=ms;
      warming=true;
    } else warming=false;
    if (t>=85.f || (warming && ms-highSince>=10000)) s.hot=true;
    if (s.hot && temp<73.f && t<73.f) {
      if (!cooling) coolSince=ms;
      cooling=true;
      if (ms-coolSince>=30000) s.hot=false;
    } else cooling=false;
  }
};
Thermal thermal;
bool temperatureReady=false;
temp_sensor_dac_offset_t range=TSENS_DAC_L2;
bool setRange(temp_sensor_dac_offset_t r) {
  if (temperatureReady && temp_sensor_stop()!=ESP_OK) return false;
  range=r;
  const temp_sensor_config_t config{range,6};
  temperatureReady=temp_sensor_set_config(config)==ESP_OK && temp_sensor_start()==ESP_OK;
  return temperatureReady;
}
float readTemperature() {
  if (!temperatureReady && !setRange(TSENS_DAC_L2)) return NAN;
  float t=NAN;
  esp_err_t result=temp_sensor_read_celsius(&t);
  if (!isfinite(t)) return NAN;
  temp_sensor_dac_offset_t wanted = range;
  if (t>95.f) wanted=TSENS_DAC_L0;
  else if (t>74.f) wanted=TSENS_DAC_L1;
  else if (t<68.f) wanted=TSENS_DAC_L2;

  if (range==TSENS_DAC_L0 && t>=90.f) wanted=range;
  if (wanted!=range && setRange(wanted)) result=temp_sensor_read_celsius(&t);
  return result==ESP_OK ? t : NAN;
}
#include "MotionBMI.h"
}

void pointer(remote6::Pointer *active){remotePointer=active;}
const Snapshot& snapshot() { return s; }
#ifdef POCKET_NATIVE_PAGING
struct ZeroPoint { float roll=0,pitch=0; bool valid=false; };
static native04::Block<ZeroPoint> levelRef{native04::Level};
bool readyLevel(){
 if(!levelRef.ready())return false;
 auto &v=*levelRef.get();
 motion.zeroRoll=v.roll;motion.zeroPitch=v.pitch;s.zeroed=v.valid;
 return true;
}
void parkLevel(){levelRef.park();}
#endif
bool zeroLevel() {
  if (!motion.fresh || !s.available || s.moving || motion.gravity.z<.94f) return false;
  motion.zeroRoll=motion.rawRoll;
  motion.zeroPitch=motion.rawPitch;
  s.zeroed=true;
#ifdef POCKET_NATIVE_PAGING
  if(levelRef.get())*levelRef.get()={motion.zeroRoll,motion.zeroPitch,true};
#endif
  s.roll=s.pitch=0;
  return true;
}
void resetLevel() {
#ifdef POCKET_NATIVE_PAGING
  if(levelRef.get())*levelRef.get()={};
#endif
  motion.zeroRoll=motion.zeroPitch=0;
  s.zeroed=false;
  s.roll=motion.rawRoll;
  s.pitch=motion.rawPitch;
}
void calibrate(float knownHeading) {
  motion.anchor=isfinite(knownHeading) ? wrapHeading(knownHeading) : 0;
  s.calibrating=true;
  motion.lost("Keep still");
}
void cancelCalibration() {
  if (!s.calibrating) return;
  s.calibrating=false;
  motion.lost("Hold still");
}

void begin() {
  s.available=pocketboard::adv()&&M5.Imu.isEnabled();
  if(pocketboard::adv()&&activeBMI::connect()) {
    activeBMI::off();
    s.crtReady=s.crtSaved=activeBMI::restore();
  }
  thermal.poll=millis()-1000;
}
void update(bool motionOpen,bool compass,bool idleOpportunity) {
  const uint32_t ms=millis();
  if (ms-thermal.poll>=1000) {
    thermal.poll=ms;
    thermal.sample(ms,readTemperature());
  }
  if(!pocketboard::adv())return;
  if (!motionOpen && motion.open) {
    motion.leave();
    activeBMI::off();
  }
  activeBMI::trim.tick(idleOpportunity&&!motionOpen,ms);
  if (!motionOpen || s.crtBusy) return;
  const unsigned hz=compass?200:100;
  if (!motion.open || activeBMI::driver.rate!=hz) {
    if(!M5.Imu.isEnabled()) M5.Imu.begin(&M5.In_I2C,M5.getBoard());
    s.available=M5.Imu.isEnabled();
    activeBMI::driver.start(hz,micros());
  }

  const uint32_t drops=s.fifoDrops;
  activeBMI::driver.service(micros());
  if(s.fifoDrops!=drops){
    liftwake::gap();
    if(remotePointer)remotePointer->gap();
  }
}
#include "MotionBMI.h"
}
