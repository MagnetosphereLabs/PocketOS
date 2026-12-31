#pragma once
#define POCKET_MARBLE_SOUND
#include <cstdint>

namespace marble::sound {
enum Cue : uint8_t {
 Tap,Confirm,Back,Ready,Impact,Switch,Crystal,Gate,Lift,Fall,Land,
 Checkpoint,Finish,Unlock,Launch,Bounce,Water,Ice,Magnet,Silent
};
struct Request {
 uint8_t world=0, speed=0, strength=0;
 Cue effect=Silent;
 bool music=false;
};
inline Request request;
inline unsigned priority(Cue id){
 switch(id){
  case Silent:return 0;
  case Tap:case Impact:return 1;
  case Water:case Ice:case Magnet:case Land:case Lift:case Launch:return 2;
  case Fall:case Finish:case Unlock:return 5;
  case Crystal:case Switch:case Checkpoint:return 4;
  default:return 3;
 }
}
inline void cue(Cue id,int strength=100){
 if(id>=Silent||strength<=0||priority(id)<priority(request.effect))return;
 if(id==request.effect&&request.strength>strength)return;
 request.effect=id;request.strength=strength>100?100:strength;
}
inline void scene(int world,bool music,int speed){
 request.world=unsigned(world)<7?world:0;
 request.music=music;
 request.speed=speed>100?100:speed<0?0:speed;
}
inline void hush(){request={};}
}
