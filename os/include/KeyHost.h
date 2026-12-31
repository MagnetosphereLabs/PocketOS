#pragma once
#include <stddef.h>
#include <stdint.h>

namespace keyhost {
void begin();
void update();
bool setBLE(bool enabled);
bool bleOn();
bool memoryShort();
bool bleConnected();
bool bleReady();
bool usbConnected();

bool pair(bool mouse = false);
void cancelPair();
bool pairing();

bool consentPending();
uint32_t consentID();
bool peerAddress(char *out18);
bool bondsFull();
void consent(uint32_t token, bool accept);

constexpr int maxDevices = 3;
struct Device { char address[18]; uint8_t type; bool connected; };
int savedDevices(Device *out);
bool forget(const Device &device);
void battery(uint8_t percent);

bool focus(bool usb);
bool active();
void leave();
void pauseTyping();
void pointer(int dx, int dy, uint8_t buttons, int8_t wheel = 0);
void report(uint8_t modifiers, const uint8_t *usages, size_t count);
void tap(uint8_t ascii, uint8_t modifiers = 0);
void tapUsage(uint8_t usage, uint8_t modifiers = 0);
}
