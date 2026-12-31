constexpr const char* Woods[]={"Morning Meadow","Whispering Woods","Willow Creek",
                              "Autumn Ridge","Moonlit Forest","Snowfall Summit",
 "Sunlit Village","Windmill Valley","Mistwater Marsh","Crystal Hollow",
 "Blossom Highlands","Tidepool Coast","Lantern Harbor","Lighthouse Point"};
enum Encounter:uint8_t {Plain,Crumbs,Silver,Secret,Briars,Curl,Scout,Kit,Toad,Hive,Nuts,High,Under,Loft,Straw,Chime,Tailwind,Updraft,Headwind,Crab};
enum Surface:uint8_t {Earth,Branch,Float,Lift,Ice,Awning,Wheel,Lily,Shard,Reef,Boat,Sling};
struct Step {
 uint8_t tiles,y,gap;
 Encounter mark=Plain;
 Surface kind=Earth;
};
struct Trail {const char* name;Step land[25];};
constexpr Trail trails[]={
 {"First light",{
  {5,109,0},{3,100,16,Crumbs},{3,109,24,Silver},{4,111,18,Secret},
  {2,93,24,Crumbs,Branch},{4,105,24,Scout},{3,115,24},{3,100,23,Crumbs},{4,101,16}}},
 {"Clover crossing",{
  {4,110,0},{2,95,20},{3,83,22,Crumbs},{3,101,24,Briars},{4,109,16,Silver},
  {2,91,21,Plain,Branch},{2,75,24,High,Branch},{3,98,23},{3,110,18,Secret},
  {4,102,22,Scout},{3,94,28,Briars},{4,107,25}}},
 {"Dandelion hill",{
  {4,116,0},{3,100,28,Kit},{2,82,26,Crumbs},{4,101,31,Curl},{3,109,20,Secret},
  {2,91,26,Plain,Branch},{3,81,24,Scout},{2,96,33,Crumbs,Branch},{3,111,33,Briars},
  {3,96,21,Silver},{2,78,25,Plain,Branch},{3,90,31,Curl},{4,101,30}}},
 {"Hazel steps",{
  {4,111,0},{2,89,20,Crumbs,Branch},{2,73,27,High,Branch},{3,85,31},
  {3,110,35,Secret},{3,96,25,Curl},{2,76,27,Silver,Branch},{2,84,30,Crumbs,Branch},
  {2,95,34,Plain,Branch},{4,110,24,Under},{3,101,22,Scout},{2,86,24},
  {2,71,31,High,Branch},{4,91,24}}},
 {"Bramble tunnel",{
  {4,102,0},{4,110,27,Under},{3,98,27,Briars},{3,111,33,Silver},{2,95,26,Plain,Branch},
  {2,78,30,Crumbs,Branch},{4,98,32,Curl},{4,113,28,Secret},{4,101,31,Kit},
  {2,87,40},{3,104,39,Briars},{3,84,20,Scout},{2,68,20,High,Branch},
  {3,89,34,Curl},{4,109,28}}},
 {"Oakheart",{
  {4,114,0},{3,100,30,Nuts},{2,85,28,Crumbs,Branch},{2,70,28,Plain,Branch},
  {3,89,31,Nuts},{3,111,20,Kit},{3,105,37,Secret},{2,86,34,Crumbs,Branch},
  {2,72,29,Silver,Branch},{4,95,35,Hive},{3,112,32,Under},{3,95,24,Curl},
  {2,78,30,Plain,Branch},{3,87,32,Scout},{3,109,33,Nuts},{4,99,28}}},
 {"Lily lane",{
  {4,105,0},{3,114,18,Scout},{2,108,26,Plain,Float},{3,99,28,Toad},
  {2,111,26,Silver,Float},{2,96,26,Crumbs,Branch},{4,111,25,Secret},
  {2,104,28,Plain,Float},{2,106,30,Plain,Float},{3,99,24,Toad},{3,85,26,Kit},
  {2,100,32,Crumbs,Float},{2,110,34,Silver,Float},{4,104,30}}},
 {"Driftwood",{
  {4,109,0},{2,97,27,Crumbs,Float},{2,81,28,High,Branch},{3,98,34,Toad},
  {2,111,31,Plain,Float},{4,110,22,Under},{2,100,29,Plain,Lift},{3,85,29,Scout},
  {3,110,24,Secret},{2,104,29,Silver,Float},{3,94,30,Hive},{2,108,33,Plain,Float},
  {3,99,29,Toad},{2,91,29,Crumbs,Lift},{3,84,29,High},{4,101,36}}},
 {"Otter falls",{
  {4,112,0},{2,97,28,Plain,Lift},{3,81,26,Hive},{2,93,34,Crumbs,Branch},
  {2,109,33,Plain,Float},{3,100,24,Kit},{2,93,41,Silver,Float},{3,111,32,Secret},
  {2,96,31,Plain,Lift},{2,80,29,Crumbs,Branch},{3,101,35,Toad},
  {2,111,34,Plain,Float},{2,105,32,Plain,Float},{2,94,29,Plain,Lift},
  {4,81,28,Scout},{3,101,36,Curl},{2,109,35,Crumbs,Float},{4,96,30}}},
 {"Maple arch",{
  {4,106,0},{3,96,30,Nuts},{2,81,34,Plain,Branch},{3,88,31,Briars},
  {4,106,32,Scout},{2,94,31,High,Branch},{3,112,29,Secret},{3,92,26,Nuts},
  {2,76,34,Silver,Branch},{3,87,33,Hive},{3,103,34,Briars},{3,88,31,Kit},
  {2,76,43,Plain,Branch},{3,94,37,Nuts},{3,109,29,Curl},{4,102,29}}},
 {"Orchard rush",{
  {4,115,0},{3,94,29,Kit},{3,88,42,Nuts},{3,105,42,Under},
  {2,87,33,Plain,Lift},{2,72,30,Crumbs,Branch},{3,87,37,Nuts},{3,109,32,Silver},
  {3,100,33,Curl},{2,80,28,Plain,Branch},{3,96,36,Scout},{3,113,35,Secret},
  {3,94,31,Briars},{2,84,32,Plain,Lift},{2,74,29,High,Branch},
  {3,89,33,Hive},{3,109,37,Nuts},{4,99,32}}},
 {"Copper cliffs",{
  {4,113,0},{2,94,29,Plain,Lift},{2,77,30,High,Branch},{3,92,35,Hive},
  {3,110,34,Secret},{3,102,30,Nuts},{2,83,28,Plain,Branch},{3,73,37,Kit},
  {2,85,44,Crumbs,Float},{2,100,46,Silver,Branch},{3,110,34,Under},
  {2,96,32,Plain,Lift},{2,84,32,Plain,Lift},{3,76,31,Scout},
  {3,96,37,Curl},{3,108,33,Nuts},{2,89,34,Crumbs,Branch},{2,72,32,High,Branch},
  {4,91,35}}},
 {"Firefly path",{
  {4,108,0},{3,92,28,Hive},{2,79,35,Plain,Branch},{3,95,34,Scout},
  {3,111,30,Under},{2,91,33,Crumbs,Branch},{3,103,38,Secret},{3,96,30,Curl},
  {2,82,32,Silver,Lift},{3,93,35,Hive},{2,107,39,Plain,Float},{3,100,30,Toad},
  {3,83,31,Kit},{2,72,46,High,Branch},{2,88,43,Crumbs,Branch},{3,109,39,Hive},
  {3,97,35,Briars},{4,87,32}}},
 {"Hush hollow",{
  {4,101,0},{2,83,32,Plain,Branch},{2,71,34,High,Branch},{3,90,39,Curl},
  {4,108,29,Under},{3,97,30,Nuts},{2,81,34,Silver,Lift},{3,96,35,Hive},
  {2,110,41,Crumbs,Float},{2,105,31,Plain,Float},{3,93,32,Toad},
  {3,111,32,Secret},{2,97,31,Plain,Lift},{3,82,33,Scout},{3,99,37,Curl},
  {4,108,36,Under},{2,89,32,Plain,Branch},{2,71,34,High,Branch},{3,85,38,Nuts},
  {4,101,39}}},
 {"Starlight canopy",{
  {4,112,0},{3,96,31,Scout},{2,80,34,Plain,Branch},{2,72,33,High,Branch},
  {3,90,36,Hive},{2,100,34,Crumbs,Lift},{3,110,32,Secret},{3,92,34,Curl},
  {2,73,32,Plain,Branch},{2,87,41,Silver,Float},{3,105,35,Nuts},
  {2,92,31,Plain,Lift},{3,77,29,Kit},{2,86,46,Crumbs,Branch},{3,106,47,Under},
  {3,94,34,Hive},{2,80,31,Plain,Lift},{2,72,32,Plain,Branch},{3,92,41,Curl},
  {3,108,35,Hive},{4,99,36}}},
 {"Frost ferns",{
  {4,108,0},{3,103,31,Plain,Ice},{3,94,34,Crumbs,Ice},{2,76,34,High,Branch},
  {3,88,38,Scout},{3,108,36,Secret},{2,90,34,Plain,Branch},{3,78,34,Silver,Ice},
  {3,96,43,Curl},{3,110,32,Plain,Ice},{2,94,31,Plain,Lift},{3,81,30,Nuts},
  {3,96,41,Briars},{3,110,34,Kit},{3,93,40,Plain,Ice},{2,79,38,High,Branch},
  {3,95,36,Nuts},{4,109,33}}},
 {"Cloudline",{
  {4,115,0},{2,99,31,Plain,Lift},{3,82,32,Hive},{2,74,36,High,Branch},
  {3,91,42,Plain,Ice},{3,108,41,Briars},{2,92,32,Silver,Branch},{2,77,36,Plain,Branch},
  {3,91,41,Nuts},{3,111,34,Secret},{3,98,34,Kit},{2,84,45,Plain,Branch},
  {3,75,44,Plain,Ice},{3,93,37,Hive},{2,110,39,Crumbs,Float},{3,100,31,Scout},
  {3,84,33,Curl},{3,75,37,Silver,Ice},{2,89,43,Plain,Lift},{3,100,35,Nuts},
  {4,91,35}}},
 {"Home at last",{
  {4,112,0},{3,94,34,Scout},{2,78,35,Plain,Branch},{3,89,40,Hive},
  {3,107,39,Under},{3,91,33,Plain,Ice},{3,103,41,Curl},{2,94,31,Silver,Lift},
  {2,80,34,Crumbs,Branch},{3,92,43,Nuts},{2,109,40,Plain,Float},{3,100,33,Toad},
  {3,112,33,Secret},{3,94,34,Kit},{2,82,45,High,Branch},{3,96,48,Briars},
  {3,108,39,Silver,Ice},{3,93,40,Hive},{2,79,32,Plain,Lift},{2,70,32,High,Branch},
  {3,89,42,Nuts},{3,104,40,Plain,Ice},{3,91,36,Crumbs},{5,106,32}}},

 {"Open Window",{
  {5,108,0},{3,105,19,Crumbs},{2,113,22,High,Awning},{4,94,22,Scout},
  {3,88,22,Crumbs,Branch},{3,104,24,Secret},{3,112,23,Silver},
  {2,115,21,Crumbs,Awning},{3,94,26,High},{4,101,25,Curl},{4,103,24}}},
 {"Rooftop Ramble",{
  {5,112,0},{3,94,27,Crumbs},{3,102,23,Under},{2,111,26,High,Awning},
  {3,105,28,Loft},{3,104,22,Loft},{3,110,22,Secret},{3,102,23,Scout},
  {3,90,22,Silver,Branch},{3,100,24,Curl},{2,107,26,High,Awning},
  {3,86,30,Crumbs},{4,104,27}}},
 {"Chimney Chase",{
  {4,110,0},{3,94,28,Curl},{3,80,22,High,Branch},{3,98,27,Scout},
  {3,112,29,Kit},{2,114,23,High,Awning},{3,91,34,Crumbs},{3,99,29,Briars},
  {2,89,23,Silver,Branch},{3,104,26,Secret},{3,112,22,Under},
  {2,110,28,Crumbs,Awning},{3,90,29,Curl},{3,82,25,High,Branch},{4,101,32}}},

 {"Golden Fields",{
  {5,112,0},{3,104,24,Scout},{2,99,26,Crumbs,Wheel},{3,99,24,Straw},
  {3,106,27,Secret},{3,99,23,Silver},{3,103,25,Curl},{2,95,26,Plain,Wheel},
  {3,94,27,High},{3,108,27,Straw},{4,101,31}}},
 {"Turning Sails",{
  {5,108,0},{3,101,27,Crumbs},{2,94,28,Plain,Wheel},{3,92,27,Scout},
  {2,104,24,High,Wheel},{3,106,29,Loft},{3,108,21,Secret},{3,106,22,Loft},
  {3,100,26,Under},{3,93,23,Straw},{2,94,25,Silver,Wheel},{3,99,28,Hive},
  {3,87,26,Crumbs,Branch},{4,102,29}}},
 {"The Old Mill",{
  {4,110,0},{2,95,24,High,Branch},{3,89,27,Hive},{3,105,25,Scout},
  {2,100,27,Plain,Wheel},{2,97,29,Crumbs,Wheel},{3,98,27,Straw},
  {3,108,27,Secret},{3,93,26,Curl},{3,106,27,Silver},{2,105,30,Plain,Wheel},
  {3,96,25,Crumbs},{3,108,28,Under},{2,103,28,High,Wheel},{4,98,29}}},

 {"Stillwater",{
  {5,102,0},{3,98,24,Scout},{2,111,24,Crumbs,Lily},{3,103,23,Plain},
  {3,107,28,Secret},{2,111,21,Silver,Lily},{3,100,24,Toad},
  {3,94,26,Crumbs,Branch},{2,110,26,High,Lily},{3,101,27,Plain},{4,96,30}}},
 {"Lily Crossing",{
  {4,98,0},{2,108,22,High,Lily},{2,111,23,Plain,Lily},{3,103,25,Scout},
  {3,90,27,Under},{3,107,29,Loft},{3,106,20,Secret},{3,103,22,Loft},
  {2,109,26,Crumbs,Lily},{3,101,26,Silver},{3,89,27,Toad},
  {2,104,26,Plain,Float},{2,111,26,High,Lily},{4,99,23}}},
 {"Willow Bend",{
  {5,104,0},{3,90,23,Under},{3,105,27,Kit},{2,109,24,Crumbs,Lily},
  {2,107,27,Plain,Lily},{3,91,23,High,Branch},{3,105,27,Scout},{3,106,29,Toad},
  {2,110,25,Silver,Lily},{3,106,28,Secret},{3,93,30,Under},{3,104,21,Crumbs},
  {2,110,29,High,Lily},{2,108,28,Plain,Lily},{3,101,25,Toad},{4,95,31}}},

 {"Beneath the Roots",{
  {5,111,0},{3,98,22,Crumbs},{2,95,24,Plain,Shard},{3,102,25,Scout},
  {3,108,26,Secret},{3,99,23,Silver},{2,96,26,High,Shard},
  {3,89,26,Crumbs,Branch},{3,104,30,Briars},{3,109,25,Chime},{4,101,28}}},
 {"Echo Chamber",{
  {4,108,0},{3,104,25,Chime},{3,103,20,Chime},{3,104,22,Secret},
  {3,96,28,Crumbs},{2,87,24,High,Shard},{2,94,25,Plain,Shard},
  {3,103,26,Scout},{3,97,30,Curl},{3,91,28,Silver,Branch},{2,99,24,Plain,Lift},
  {2,105,30,Crumbs,Shard},{3,97,28,Briars},{4,94,24}}},
 {"Heart of Quartz",{
  {4,108,0},{3,98,24,Scout},{2,85,26,Crumbs,Shard},{3,99,28,Hive},
  {3,110,26,Kit},{3,112,30,Chime},{3,111,22,Secret},{3,110,25,Loft},
  {2,103,25,Plain,Shard},{2,94,26,High,Shard},{3,90,29,Silver},
  {3,105,30,Under},{2,101,31,Plain,Lift},{2,96,28,Crumbs,Shard},
  {3,101,26,Curl},{4,106,33}}},

 {"Petal Path",{
  {5,109,0},{3,106,23,Tailwind},{3,99,42,Scout},{3,93,23,Crumbs},
  {3,105,24,Secret},{3,109,23,Updraft},{3,85,27,High,Branch},
  {3,98,26,Hive},{3,101,28,Silver},{3,105,27,Tailwind},{4,93,44}}},
 {"Mountain Breeze",{
  {4,107,0},{3,96,24,Crumbs},{3,93,24,Headwind},{3,100,24,Scout},
  {3,111,26,Updraft},{3,106,25,Loft},{3,107,21,Secret},{3,108,20,Loft},
  {3,96,25,Curl},{3,106,29,Silver},{3,110,27,Tailwind},
  {2,98,46,Crumbs,Lift},{3,90,29,High,Branch},{4,102,32}}},
 {"Above the Clouds",{
  {5,110,0},{3,109,24,Updraft},{3,83,27,High,Branch},{3,93,28,Scout},
  {3,100,29,Headwind},{3,96,23,Briars},{3,109,27,Secret},
  {3,112,27,Tailwind},{3,99,48,Kit},{2,93,32,Plain,Lift},
  {3,103,26,Silver},{3,91,27,Hive},{3,105,26,Updraft},
  {2,84,29,Crumbs,Branch},{3,92,26,Tailwind},{4,109,48}}},

 {"Shell Beach",{
  {5,99,0},{3,92,22,Scout},{3,98,24,Crab},{3,106,24,Secret},
  {3,103,24,Silver},{3,110,23,High,Reef},{3,99,24,Crumbs},
  {3,93,26,Crab},{3,106,24,Loft},{3,110,23,Crumbs,Reef},{4,97,28}}},
 {"Low Tide",{
  {5,94,0},{3,99,27,Crab},{3,109,25,Crumbs,Reef},{3,103,25,Scout},
  {3,101,26,Loft},{3,110,23,Secret,Reef},{3,108,21,Loft},
  {2,100,25,Silver,Boat},{3,95,29,Crab},{3,104,25,Under},
  {3,109,24,High,Reef},{3,95,26,Crumbs},{4,90,27}}},
 {"Breakwater",{
  {4,98,0},{3,92,28,High},{2,106,26,Crumbs,Boat},{3,98,27,Crab},
  {3,108,26,Kit},{3,111,26,Crumbs,Reef},{3,108,24,Secret},
  {3,97,27,Scout},{3,90,29,Briars},{3,98,28,Silver},
  {2,105,25,Plain,Boat},{3,110,28,High,Reef},{3,103,27,Crab},
  {3,107,27,Tailwind},{4,97,43}}},

 {"Fisherman's Walk",{
  {5,107,0},{3,100,25,Crab},{2,106,23,Plain,Boat},{3,99,27,Scout},
  {2,94,26,Crumbs,Sling},{3,95,26,Silver},{3,107,25,Secret},
  {3,102,26,Under},{2,100,27,Plain,Sling},{3,101,28,Crumbs},{4,96,26}}},
 {"Cargo Crossing",{
  {4,101,0},{2,106,26,Crumbs,Boat},{3,98,29,Scout},{2,90,28,High,Sling},
  {3,100,27,Crab},{3,106,27,Loft},{3,104,22,Secret},{3,102,23,Loft},
  {3,90,27,Silver},{2,103,27,Plain,Sling},{2,106,28,Crumbs,Boat},
  {3,100,26,Under},{3,94,30,High,Branch},{4,101,32}}},
 {"Lights on the Bay",{
  {5,104,0},{3,97,29,Hive},{3,103,29,Scout},{2,99,29,Plain,Sling},
  {2,105,27,Crumbs,Boat},{3,99,26,Kit},{3,105,27,Secret},
  {3,94,29,Crab},{2,96,30,High,Sling},{3,101,28,Silver},
  {3,96,25,Curl},{2,95,28,Crumbs,Sling},{2,104,29,Plain,Boat},
  {3,94,30,High,Branch},{3,103,27,Under},{4,98,30}}},

 {"Moonrise",{
  {5,107,0},{3,99,28,Scout},{2,105,29,Plain,Boat},{3,94,27,Crumbs},
  {2,100,27,High,Sling},{3,96,28,Under},{3,108,27,Secret},
  {3,108,29,Updraft},{3,83,28,Silver,Branch},{3,98,27,Crab},
  {2,91,28,Crumbs,Wheel},{3,101,29,High},{4,95,31}}},
 {"The Keeper's Path",{
  {4,106,0},{3,96,27,Curl},{3,106,25,Kit},{2,108,28,High,Awning},
  {3,89,33,Crumbs},{3,99,28,Scout},{2,93,28,Plain,Wheel},
  {3,99,28,Silver},{3,108,28,Loft},{3,108,22,Secret},
  {3,106,22,Loft},{2,95,27,High,Sling},{3,93,29,Hive},
  {3,106,30,Tailwind},{3,96,46,Briars},{4,102,30}}},
 {"Where the Light Leads",{
  {5,109,0},{3,100,29,Scout},{2,106,28,Plain,Boat},{2,99,29,High,Sling},
  {3,95,29,Crab},{3,107,28,Kit},{2,108,26,Crumbs,Awning},{3,91,31,High},
  {3,105,29,Under},{3,107,28,Loft},{3,107,22,Secret},{3,108,21,Loft},
  {3,96,28,Silver},{2,94,28,Plain,Wheel},{3,95,29,Hive},{3,109,27,Updraft},
  {3,83,28,High,Branch},{3,94,28,Tailwind},{3,92,47,Crumbs},{5,101,27}}},
};
constexpr int Count=sizeof(trails)/sizeof(*trails);
static_assert(Count==42 && Count==3*int(sizeof(Woods)/sizeof(*Woods)));

struct Midpoint {uint8_t pad,inset;};
constexpr Midpoint midway[]={
 {4,18}, {6,14}, {6,32},
 {7,14}, {7,52}, {8,16},
 {6,48}, {8,16}, {9,16},
 {8,14}, {9,14}, {9,16},
 {9,16}, {10,16},{10,20},
 {9,14}, {10,24},{12,24},
 {5,37}, {6,34}, {7,16},
 {5,28}, {7,16}, {7,60},
 {6,13}, {6,60}, {7,16},
 {5,28}, {7,16}, {7,60},
 {5,40}, {7,16}, {7,55},
 {5,35}, {6,20}, {7,52},
 {5,26}, {7,14}, {7,13},
 {6,34}, {8,16}, {10,24},
};
static_assert(sizeof(midway)/sizeof(*midway)==Count);
