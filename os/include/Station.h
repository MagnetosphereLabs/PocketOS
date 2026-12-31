#pragma once
#include <stdint.h>

namespace station04 {
struct AP { char label[33]; bool open; int db; };
constexpr unsigned maxAP=12;
bool start();
bool stop();
bool started();
bool pause();
bool resume();
void hint(uint8_t,const uint8_t*);
bool connect(const char* name, const char* password);
bool reconnect();
void disconnect();
bool online(int& strength, char (&name)[33], char (&ip)[17]);
bool scanStart(uint32_t now);

int scanPoll(uint32_t now, AP (&rows)[maxAP], int& count);
void scanCancel();
}
