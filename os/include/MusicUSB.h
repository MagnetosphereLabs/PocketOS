#pragma once
#include <stdint.h>
#include <stddef.h>

namespace pmusic {
struct Reader;
namespace usb {
bool driveMode();

bool begin();
void service();
bool next(Reader& out,char* name,size_t capacity);
void end();

constexpr uint32_t PartBytes=1024*1024;
struct Span {uint32_t first,count,head;};
struct Frozen {uint32_t sectors,id;uint8_t seed[32];};
bool snapshotInbox(Frozen&);
bool resumeInbox(const Frozen&);
void keepInbox();
bool extent(Span&);
bool partKey(uint32_t index,uint8_t* key);
uint32_t verifyPages(uint32_t page);
void endVerification();
void partPath(char* name,uint32_t id,uint32_t part);
bool adopt(const Span&,uint32_t id,uint32_t i);
bool rollback(const Span&,uint32_t id);

void eject();

bool verifyCard();
bool hostReady();
bool receiving();

bool canRetry();
bool retry();
void cancel();
int state();
uint64_t received();
const char* error();
}
}
