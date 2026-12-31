#pragma once
namespace maintenance {
void boot();
bool available(bool format);
const char* request(bool format);
}
