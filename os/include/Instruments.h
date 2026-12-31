#pragma once
#include "Paint.h"
#include "AlarmBook.h"
namespace instruments {
void drawTimer(ui::Scene&, uint32_t now, bool clock24=true);
void drawTally(ui::Scene&, uint32_t now);
wakeclock::Book& alarms();
bool alarmText();
bool timerBack();
const char* quickClock(int seconds,bool watch,bool play,uint32_t now);
const char* quickAlarm(int minute,int days,bool tomorrow);
uint32_t countdownLeft(uint32_t now);
void resumeCountdown(uint32_t left,uint32_t now);
void timerKey(int k,uint32_t now,bool clock24=true);
void tallyKey(int k,uint32_t now);
bool tick(uint32_t now);
bool activeTimer();
bool running();
bool animating(uint32_t now);
void motion(bool full);
}

namespace instruments {bool readyTally();void parkTally();}

namespace instruments {bool readyClock();void parkClock();}
