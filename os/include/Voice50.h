#pragma once
#include <stdint.h>
#include <stddef.h>
namespace voice50 {

bool borrow(bool mic);
void giveBack();
bool borrowed();

constexpr size_t frameBytes=324, maxFrames=3000;

constexpr size_t notificationSamples=4352;
const int16_t* notification(unsigned sound);
enum class Mode : uint8_t { Idle, Call, Record, Play, Ring, Ringback, Chirp, MemoRecord, MemoPlay };

bool start(Mode mode,uint32_t id=0,unsigned volume=70,unsigned sound=0);
void stop();
bool active();
Mode mode();
void volume(unsigned percent);
void mute(bool muted);
uint16_t level();
uint32_t elapsed();
bool unstable();

bool pop(uint32_t& sequence,uint8_t* data);
bool push(uint32_t sequence,const uint8_t* data);

bool present();
bool read(uint32_t id,uint32_t offset,uint8_t* dst,size_t count);
bool write(uint32_t id,uint32_t offset,const uint8_t* src,size_t count);
uint32_t size(uint32_t id);
void remove(uint32_t id);

class DownloadWriter {
 public:
  DownloadWriter()=default;
  DownloadWriter(const DownloadWriter&)=delete;
  DownloadWriter& operator=(const DownloadWriter&)=delete;
  ~DownloadWriter();
  bool append(uint32_t id,uint32_t offset,const uint8_t* src,size_t bytes,bool final);
  void cancel();
 private:
  struct State;
  State* state=nullptr;
};
}
