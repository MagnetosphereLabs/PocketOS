#pragma once
#include <stdint.h>

namespace storage {
void start();

bool quiesce();
void resume();

struct CardID {
    uint8_t cid[16];
    uint32_t sectors, first, count, serial, layout;
};
bool cardIdentity(uint8_t cid[16]);

bool sameCard();

bool recoverCard();

void usbSession(bool enabled);
bool usbSessionActive();

int usbClock(int normalHz);
void usbDerate();

const char* usbFailure();
bool formatTarget(CardID& id);
enum class FormatResult : uint8_t {Done,Unavailable,Changed,Failed};
bool bootMount();
FormatResult formatCard(const CardID& id,void (*progress)(unsigned)=nullptr);
bool ready();
bool mounted();
int speed();
unsigned long long size();
const char *date();
const char *diagnosis();

struct Usage {
    uint64_t total=0, used=0, free=0, apps=0, notes=0, games=0, workspace=0, other=0;
    bool scanning=false, valid=false, partial=false, failed=false;
    uint8_t progress=0;
};
Usage usage();
void refresh();
void cancel();
bool busy();
}
