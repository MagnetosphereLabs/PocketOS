#pragma once
#include <stdint.h>
#include <stddef.h>
namespace pocketfiles {
struct Usage {
 uint64_t total=0,used=0,free=0,apps=0,notes=0,games=0,other=0;
 bool valid=false,scanning=false;
};
void begin(bool mounted);
bool ready();
bool sd();
const char *drive();
bool room(size_t bytes);
Usage usage();
void refresh();
}
