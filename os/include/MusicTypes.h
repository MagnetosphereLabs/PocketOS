#pragma once
#include <stdint.h>
#include <stddef.h>

namespace pmusic {

struct Reader {
  uint32_t size;
  void* ctx;
  bool (*read)(void* ctx, uint32_t offset, void* dst, size_t n);
};
struct Track {
  uint32_t id, duration;
  char title[65], artist[49], album[49];
  uint8_t format;
  bool art;
};
constexpr int ArtSide = 48;
using Art = uint8_t[ArtSide * ArtSide];
}
