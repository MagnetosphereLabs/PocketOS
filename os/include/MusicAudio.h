#pragma once
#include "MusicTypes.h"

namespace pmusic::audio {
enum Format:uint8_t { MP3=1, MP2=2, MP1=3, WAV=4, AIFF=5, FLAC=6 };

bool inspect(const Reader&,Track&,Art* art);

bool beginConversion(const Reader&);
uint32_t convertedSize();

int convertChunk(void* dst,int capacity);
bool begin(const Reader&,uint32_t ms);
struct alignas(4) MpegFrame {int16_t pcm[2*1152];};
bool begin(const Reader&,uint32_t ms,MpegFrame&);
bool memoryShort();

int decode(int16_t* mono,int samples);
int decodePlayback(int16_t* mono,int samples);
void end();
}
