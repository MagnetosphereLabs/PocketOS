#pragma once
#include <stdint.h>

namespace zipdb {
namespace detail {
#include "ZipData.inc"
static_assert(sizeof(coverage) == 3125*4 && sizeof(offset) == 3125*2, "bad ZIP index");
constexpr unsigned count = 33791;
static_assert(sizeof(blocks) == ((count+63)/64)*8 && sizeof(points) == 26167*4,
              "bad ZIP points");

inline uint32_t residual(unsigned slot, unsigned base, unsigned width) {
  const unsigned bit = slot * width;
  const uint32_t* p = points + base + (bit >> 5);
  const uint64_t pair = p[0] | (uint64_t(p[1]) << 32);
  return uint32_t(pair >> (bit & 31)) & ((1u << width) - 1u);
}
}

inline bool lookup(const char* zip, double& lat, double& lon) {
  if (!zip) return false;
  uint32_t code = 0;
  for (int i = 0; i < 5; ++i) {
    if (zip[i] < '0' || zip[i] > '9') return false;
    code = code*10u + uint32_t(zip[i]-'0');
  }
  if (zip[5]) return false;
  const uint32_t group = code >> 5, bit = 1u << (code & 31);
  const uint32_t mask = detail::coverage[group];
  if (!(mask & bit)) return false;
  const unsigned index = detail::offset[group] + __builtin_popcount(mask & (bit-1u));
  if (index >= detail::count) return false;
  const unsigned block = 2u * (index >> 6), slot = index & 63u;
  const uint32_t a = detail::blocks[block], b = detail::blocks[block+1];
  const unsigned latBits = 5 + ((a >> 20) & 15), lonBits = 5 + ((a >> 24) & 15);
  const unsigned base = b >> 16;

  const uint32_t y = (a & 0xfffff) + detail::residual(slot, base, latBits);
  const uint32_t x = ((b & 65535) | ((a >> 28) << 16)) +
                     detail::residual(slot, base + 2*latBits, lonBits);
  lat = (int32_t(y) - 180000) / 2000.0;
  lon = (int32_t(x) - 360000) / 2000.0;
  return true;
}
inline bool lookup(const char* zip, float& lat, float& lon) {
  double a, b;
  if (!lookup(zip, a, b)) return false;
  lat = float(a); lon = float(b);
  return true;
}
}
