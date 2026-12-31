#pragma once
#include <stdint.h>

namespace identityreset {
struct Hold {
 uint32_t keep;
 uint8_t stamp[16];
 uint8_t content[60];
};
bool prepare(Hold& out);
bool matches(const Hold& planned);
bool rotate(const Hold& planned);
}
