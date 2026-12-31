#pragma once
#include <stdint.h>

namespace remote6 {class Pointer;}
namespace sensors {

void pointer(remote6::Pointer *active);

struct Snapshot {
  bool available = false;
  bool moving = false;
  bool zeroed = false;
  bool calibrating = false;
  bool calibrated = false;
  bool unreliable = true;
  bool impact = false;
  bool crtBusy = false, crtReady = false, crtSaved = false;
  uint16_t fifoHz = 0;
  uint32_t fifoDrops = 0;
  float upX = 0, upY = 0, upZ = 1;
  bool tempValid = false;
  bool hot = false;
  float roll = 0, pitch = 0, heading = 0;
  float ax = 0, ay = 0, az = 0;
  float gx = 0, gy = 0, gz = 0;
  float tempC = 0, trendCpm = 0;
  int progress = 0, quality = 0;
  const char *hint = "Hold still";
};
void begin();
void update(bool motionOpen, bool compass = false, bool idleOpportunity = false);
const Snapshot& snapshot();
bool zeroLevel();
void resetLevel();
void calibrate(float knownHeading = 0);
void cancelCalibration();
}

namespace sensors{bool readyLevel();void parkLevel();}
