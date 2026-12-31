namespace nimAudio {
struct Track {const int8_t* data;uint32_t length;};
#include "NimScore.inc"
static_assert(sizeof(effects)/sizeof(effects[0])==nimori::FxCount,"Nimori sound table");
static int cue=-1,live=0;
static bool effectsLive=false;
static uint8_t lastMedia=0;
void request(int index){
 if(index<0||index>=nimori::FxCount||!profile.volume||alertPending)return;

 if(index==nimori::Tap&&cue>=0)return;
 cue=index;
}
bool pending(){return (cue>=0||nimori::song())&&profile.volume;}
void pump(bool allow){
 if(voice50::active()||M5.Mic.isRunning()||!M5.Speaker.isRunning()){
  live=0;effectsLive=false;
  if(!allow||voice50::active())cue=-1;
  return;
 }
 if(!allow||!profile.volume||alertPending){
  if(live)M5.Speaker.stop(2);
  if(effectsLive)M5.Speaker.stop(3);
  cue=-1;live=0;effectsLive=false;return;
 }
 if(!audio::powered||audio::ramp.busy())return;
 int song=nimori::song();
 if(!song&&live){M5.Speaker.stop(2);live=0;}
 if(!song&&cue<0)return;
 const int media=profile.volume*255/100;
 if(live&&lastMedia!=media)M5.Speaker.setChannelVolume(2,(180*media+127)/255);
 lastMedia=uint8_t(media);
 if(song&&(song!=live||!M5.Speaker.isPlaying(2))){
  const Track& clip=themes[song-1];
  M5.Speaker.setChannelVolume(2,(180*media+127)/255);
  live=M5.Speaker.playRaw(clip.data,clip.length,8000,false,0,2,true)?song:0;
 }
 if(cue>=0){
  const Track& clip=effects[cue];
  M5.Speaker.setChannelVolume(3,(235*media+127)/255);
  if(cue!=nimori::Tap||!M5.Speaker.isPlaying(3)){
   M5.Speaker.playRaw(clip.data,clip.length,8000,false,1,3,true);
   effectsLive=true;
  }
  cue=-1;
 }
}
}
#ifdef POCKET_MARBLE_SOUND
#include "MarbleSound.inc"
#endif
