#pragma once
#include <stdbool.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

bool vault510_derive(const char *pass, const uint8_t salt[16], uint32_t rounds,
                     uint8_t out[32]);

#ifdef __cplusplus
}
#endif
