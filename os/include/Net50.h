#pragma once
#include <stdint.h>
#include "PocketLinkBudget.h"
#ifndef POCKET_ANONYMOUS_COUNT
#define POCKET_ANONYMOUS_COUNT 1
#endif
namespace net50 {
constexpr unsigned InviteMax=128;
enum Op:uint8_t {Register,Rename,Search,Request,Accept,Deny,Remove,Text,Voice,Voicemail,Read,Call,Ring,Answer,End,Download,History,Typing,
                 Block=18,Unblock,Blocks};
constexpr unsigned BlockPageSize=6;
struct Command { Op op; uint32_t peer,id,local; char name[21],text[481]; };
enum Kind:uint8_t {Success,Error,Profile,Friend,Found,Incoming,Outgoing,Removed,Message,Delivered,Seen,Calling,Offer,Ringing,Active,Ended,Missed,Quality,Downloaded,
                  Restored,Archived,TypingPulse};
struct Event { Kind kind; Op op; uint32_t peer,id,local,time,retry; char name[21],text[481]; };

enum class Phase:uint8_t { Idle, Preparing, Connecting, Securing, Checking, Signing, Joining, Saving, Reclaiming };
Phase phase();
int transferPercent(uint32_t local);
void cancelJoin();
bool pending();
bool hintsOnly();
bool supportsBlocks();
bool send(const Command&);
void receipt(bool accepted);
bool poll(Event&);

bool registered();
bool connected();
uint32_t self();
void begin();

bool stopService();
void resumeService();
#if POCKET_ANONYMOUS_COUNT

void setCounting(bool enabled);
#endif
void tick(bool online,bool standbyWindow);
void sleep();
bool idle();
void check();
bool checked();
}
