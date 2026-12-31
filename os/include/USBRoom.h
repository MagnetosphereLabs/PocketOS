#pragma once
#include <stdint.h>

namespace usbroom {
bool fits(uint64_t encryptedBytes);

uint64_t available(uint64_t freeBytes,uint32_t clusterBytes);
}
