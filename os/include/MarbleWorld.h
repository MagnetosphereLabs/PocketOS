#pragma once
#include <cstdint>

namespace marble {
constexpr int Cols=19, Rows=10, Count=Cols*Rows, Cell=12;
enum Mode:uint8_t {Adventure, Endless, Daily, TimeTrial, Zen};
enum Tile:uint8_t {
 Floor,Start,Exit,Crystal,Hole,Pad,Gate,Flag,Ice,Snow,Crack,Belt,Bumper,Magnet,Bridge,Ramp
};
enum Event:uint16_t {
 Hit=1, Pickup=2, Switch=4, Crash=8, Finish=16, Checkpoint=32, Bounce=64, Ascend=128, Respawn=256, Launch=512, Land=1024
};
struct World {

 uint8_t cells[Count]{};
 uint8_t world=0,level=0,stage=0,stages=1;
 uint8_t checkpoint=0,diamonds=0,total=0,fall=0;
 bool locked=false,finished=false;
 uint32_t seed=0,ticks=0,par=0,crashes=0;
 float x=0,y=0,z=0,vx=0,vy=0,impact=0;

 uint8_t detail[Count]{};
 float vz=0;
 uint8_t last=0,crackAge=0,lift=0;
 uint8_t fallen[2]{},broken=0;
 uint8_t magnet[3]{},poles=0;
 bool deck=false;
 uint8_t path[Count]{};
 uint8_t length=0;
};
inline int cx(int cell){return 12+cell%Cols*Cell;}
inline int cy(int cell){return 18+cell/Cols*Cell;}
inline Tile tile(const World& w,int i){return Tile(w.cells[i]>>4);}
inline int direction(const World& w,int i){return w.detail[i]&3;}
inline bool timed(const World& w,int i){return w.detail[i]&4;}
bool open(const World& w,int i);
bool generate(World& w,Mode mode,unsigned level,uint32_t seed=0,unsigned stage=0);
uint16_t step(World& w,float x,float y);
const char* courseName(unsigned level);
const char* hint(unsigned level);
}
