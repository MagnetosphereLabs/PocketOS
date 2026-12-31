#include "Studio.h"
#include "PShell.h"
#include "Native.h"
#include "Paint.h"
#include <atomic>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <utility>
#include "UserFiles.h"

namespace studio {
namespace {
constexpr int Hz=24000,PPQ=96,Bar=4*PPQ,Step=PPQ/4,MaxBars=8,Steps=16*MaxBars;
constexpr int Tracks=4,Parts=9,Projects=12,Voices=8,Hits=6,Capacity=256;
constexpr char whites[]="asdfghjkl",blacks[]="wertyuiop";
constexpr int8_t keyNotes[18]={0,2,4,5,7,9,11,12,14,1,3,-1,6,8,10,-1,13,15};
constexpr const char* names[]={"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};
constexpr const char* pieces[]={"Kick","Snare","Clap","Rim","Low tom","High tom","Hi-hat","Open hat","Crash"};
constexpr const char* kits[]={"Acoustic","Warehouse","Pocket 8","Jazz Club","Hand drums"};
constexpr const char* grids[]={"Off","1/16","1/8","1/4"};
constexpr int gridTicks[]={0,24,48,96};
enum Shape:uint8_t {Pure,Felt,Ivory,Hammer,Bell,Reed,Pipe,Pick,Pluck,Strings,Bow,Air,Brass,Saw,Square,Pulse,Triangle,Chime,Glass,Shapes};
enum Param:uint8_t {Attack,Decay,Sustain,Release,Color,Blend,Resonance,Width,Vibrato,Tremolo,Drive,Params};
constexpr const char* params[]={"Attack","Decay","Sustain","Release","Brightness","Oscillator B","Resonance","Detune","Vibrato","Tremolo","Drive"};
struct Patch {uint8_t knob[Params];};
struct Preset {const char* name;Shape a,b;Patch patch;uint8_t life;};

constexpr Preset presets[]={
 {"Concert Grand",Ivory,Hammer,{{ 2,48,45,24,83,43,12,11, 0, 0, 0}},16},
 {"Felt Piano",Felt,Ivory,     {{ 4,52,29,29,63,36, 3, 7, 0, 0, 0}},13},
 {"Bright Upright",Ivory,Pick,{{ 1,37,38,20,94,56,14,15, 0, 0, 9}},12},
 {"Saloon Piano",Ivory,Hammer,{{ 2,43,39,25,83,59, 7,39, 0, 0, 8}},11},
 {"Velvet EP",Pure,Reed,      {{ 2,43,50,33,61,41, 9, 4, 6,21, 4}},22},
 {"Tine Electric",Felt,Bell,  {{ 1,59,34,29,94,40, 2, 2, 0,18, 0}},15},
 {"Music Box",Pure,Chime,     {{ 1,55,16,50,94,65, 4, 5, 0, 0, 0}}, 9},
 {"Celesta",Felt,Glass,       {{ 1,62,26,55,92,53, 4,11, 0, 0, 0}},13},
 {"Pipe Organ",Pipe,Reed,     {{ 7,47,97,31,80,41,11, 9, 0, 0, 0}}, 0},
 {"Jazz Organ",Pipe,Brass,    {{ 2,20,85,13,79,42, 5,14,21,28,17}}, 0},
 {"Nylon Guitar",Pluck,Pick,  {{ 3,29,41,26,71,42, 9,10, 0, 0, 0}}, 9},
 {"Steel Strings",Pick,Hammer,{{ 2,40,43,38,94,55,19,12, 0, 0, 0}},13},
 {"Harp",Pluck,Chime,         {{ 2,58,13,58,78,34, 4,12, 0, 0, 0}},11},
 {"Electric Bass",Pluck,Reed, {{ 2,32,36,14,52,39,20, 0, 0, 0,13}}, 8},
 {"Sub Bass",Pure,Triangle,   {{ 3,22,86,17,58,39, 0, 0, 0, 0, 6}}, 0},
 {"Bow Ensemble",Strings,Bow, {{28,63,83,49,80,56,14,30,19, 3, 0}}, 0},
 {"Warm Cello",Bow,Strings,   {{16,29,81,28,72,34,18,18,21, 9, 4}}, 0},
 {"Silver Flute",Air,Pure,    {{11,26,84,27,85,28, 4,13,24,11, 0}}, 0},
 {"Clarinet",Reed,Pulse,      {{ 8,22,87,18,79,24,10, 4,10, 3, 0}}, 0},
 {"Brass Section",Brass,Saw,  {{10,29,63,20,85,60,15,14,11, 0,10}}, 0},
 {"Analog Lead",Saw,Square,   {{ 2,24,77,16,88,46,13,16,14, 0,19}}, 0},
 {"Copper Keys",Square,Saw,   {{ 2,34,22,23,64,38,48,21, 2, 0,22}}, 0},
 {"Crystal Synth",Pure,Glass, {{ 4,61,47,61,91,72, 9,16, 4,12, 0}}, 0},
 {"Arcade Pulse",Pulse,Square,{{ 1,18,56,10,97,14, 1, 0, 0, 0, 3}}, 0},
 {"Pixel Triangle",Triangle,Square,{{1,18,88,8,90,12,0,0,0,0,0}}, 0},
 {"Dream Pad",Felt,Strings,   {{44,69,91,72,79,62,12,31,17,16, 0}}, 0},
 {"Aurora",Reed,Chime,        {{52,72,76,87,76,54, 7,43,12,19, 0}}, 0},
 {"Slow Tide",Triangle,Saw,   {{32,66,80,63,47,58,21,24,22,32, 0}}, 0},
 {"Glass Bells",Chime,Bell,   {{ 1,82,15,73,95,52, 4,25, 0, 2, 0}},21},
 {"Signal",Square,Glass,      {{ 3,32,70,17,79,23,10, 5,21,47, 3}}, 0},
 {"Dusty Tape",Ivory,Triangle,{{ 7,52,58,36,61,37,12,32,29,10,22}},16},
 {"Deep Space",Pipe,Saw,      {{46,80,83,90,62,37,41,33,13,34, 0}}, 0}
};
constexpr int Presets=sizeof(presets)/sizeof(presets[0]);
struct Track {
 Patch patch=presets[0].patch;
 uint8_t sound=0,octave=4,volume=86,mute=0;
 void select(int id){sound=id;patch=presets[id].patch;}
};
struct Note {uint16_t at,len;uint8_t pitch,part;};
constexpr uint8_t Accent=0x40,Snap=0x80;
struct Song {
 uint32_t magic=0x314d5453;
 char name[17]{};
 uint16_t bpm=108,count=0;
 uint8_t bars=2,swing=50,quant=1,click=0,kit=0,volume=85;
 Track channels[Tracks];
 uint8_t mix[Parts]{90,82,78,80,80,80,68,67,63};
 uint8_t beat[Parts][Steps]{};
 Note notes[Capacity]{};
 void init(){
  channels[1].select(4);channels[2].select(13);channels[2].octave=2;channels[3].select(25);
 }
 bool valid()const{
  if(magic!=0x314d5453||name[16]||bpm<30||bpm>300||count>Capacity||bars<1||bars>MaxBars||
     swing<50||swing>72||quant>3||click>1||kit>4||volume>100)return false;
  for(auto ch:name)if(ch&&(ch<32||ch>126))return false;
  for(const auto& t:channels){
   if(t.sound>=Presets||t.octave<1||t.octave>6||t.mute>1||t.volume>100)return false;
   for(auto knob:t.patch.knob)if(knob>100)return false;
  }
  for(auto v:mix)if(v>100)return false;
  for(auto& part:beat)for(auto v:part)if(v&&v!=Snap&&v!=(Snap|Accent)&&((v&0x3f)<1||(v&0x3f)>24||(v&Snap)))return false;
  for(int i=0;i<count;i++){
   auto& e=notes[i];
   if(e.part>=Tracks||e.at>=Bar*MaxBars||e.pitch<24||e.pitch>99||!e.len||e.len>Bar*MaxBars)return false;
  }
  return true;
 }
};
static_assert(sizeof(Song)<2900&&std::is_trivially_copyable<Song>::value);
constexpr int limit(int x,int l,int h){return x<l?l:x>h?h:x;}
constexpr int wrap(int x,int n){return (x%n+n)%n;}
#include "StudioDSP.inc"
enum Page:uint8_t {Keys,Drums,Pattern,Menu,TracksMenu,PatchMenu,DrumMix,BeatMenu,Grooves,Transport,ProjectsMenu,Slots,Name,Help,Confirm,Writing,LoopPreview};
enum Scope:uint8_t {FullLoop,KeyTrack,AllDrums,DrumBar};
struct Recipe {
 uint8_t style=0,phrase=0,sound=0,route=0,root=0,beat=0,kit=0,fill=0,bars=4,swing=50;
 uint16_t bpm=108;
};
struct Audition {
 Recipe draft,kept,lastPick,held[4];
 Scope scope=FullLoop;
 Page from=Keys;
 bool previousPlay=false,asking=false,saveToo=false,valid=false,custom=false;
 uint8_t fromRow=0,visited=0;
 bool hasPrevious=false,rewound=false,prevCustom=false;
 uint16_t ramp=0;
 int16_t tail=0,last=0;
 uint32_t random=0;
};
enum Action:uint8_t {None,New,Load,Save,SaveAs,Clear,ClearBeat,Overwrite};
struct State {
 Song song,undo;
 Engine engine;
 Audition preview;
 uint8_t barslot=0,track=0,row=0,column=0,pattern=0;
 uint8_t cursor=0,pick=0;
 Page page=Keys,face=Keys;
 Action action=None;
 uint32_t epoch=0,lastFrame=0,lastInput=0,messageAt=0,pressed=0;
 uint32_t lastHit[Parts]{},lastNote[18]{};
 uint8_t noteDown[18]{};
 uint16_t recording[18]{},when[18]{},original=0;
 uint16_t hitMask[Parts][MaxBars]{};
 uint32_t subtick=0;
 int16_t tick=-1;
 int8_t slot=-1,slide=0;
 bool undoable=false,undone=false,changed=false,undoChanges=false;
 bool playing=false,record=false,counting=false,waitKeys=true;
 bool init=false,blocked=false,takeEdited=false;
 bool paint=true,edited=false;
 char message[36]{},title[17]{},library[Projects][17]{};
 uint8_t menuPos=0,projectPos=0;
 bool busy=false;
 int length()const{return song.bars*Bar;}
 int position()const{return std::max(0,int(tick));}
 int bar()const{return position()/Bar;}
 int step()const{return position()/Step;}
 void toast(const char* label,uint32_t t){snprintf(message,sizeof message,"%s",label);messageAt=t;paint=true;}
 void snapshot(){undo=song;undoable=true;undone=false;undoChanges=changed;changed=true;}
 void capture(){if(!record||!takeEdited){snapshot();takeEdited=record;}}
 void edit(){if(!edited){snapshot();edited=true;}}
 void modified(){changed=true;paint=true;}
 void shift(int d,uint32_t t){slide=d;epoch=t;paint=true;edited=false;}
 void move(Page dest,uint32_t t,int select=0);
 void silence();
 void release(int k);
 void halt();
 void punch(bool on,uint32_t t);
 void play();
 void advance();
 void roll(int16_t* out,unsigned count);
 void perform(int k,uint32_t t);
 void save(Action what,uint32_t t);
 void confirm(uint32_t t);
 void read(uint32_t t);
 void post(int operation,int index,uint32_t t);
 void command(int k,uint32_t t);
};
static_assert(sizeof(State)<=8192&&std::is_trivially_copyable<State>::value);
native04::Block<State> game{native04::Studio};
State* live=nullptr;
}
#include "StudioFiles.inc"
namespace {
#include "StudioFlow.inc"
#include "StudioViews.inc"
}
bool ready(){return game.ready();}
void park(){if(!live)game.park();}
void open(uint32_t now){
 if(!game.ready())return;
 live=game.get();auto& s=*live;
 if(!s.init){s.song.init();s.init=true;}
 if(s.page==LoopPreview)cancelPreview(s,now,false);
 s.blocked=false;s.halt();
 s.move(s.face,now);s.lastFrame=now;
 *s.message=0;
}
void leave(){
 if(live){
  auto& s=*live;
  if(s.busy){disk::dismiss();s.busy=false;}
  if(s.page==LoopPreview)cancelPreview(s,0,false);
  s.halt();s.blocked=true;
  live=nullptr;
 }
 game.park();
}
void freeze(bool on,uint32_t now){
 if(!live||live->blocked==on)return;
 auto& s=*live;s.blocked=on;
 if(on){
  if(s.record)s.punch(false,now);
  s.silence();
 }else{s.waitKeys=true;s.paint=true;}
}
bool active(){return live&&!live->blocked&&(live->playing||live->engine.active());}
bool text(){return live&&live->page==Name;}
bool tick(uint32_t now){
 if(!live||live->blocked)return false;
 auto& s=*live;
 s.read(now);
 if(*s.message&&now-s.messageAt>=1320){*s.message=0;s.paint=true;}
 if(s.page==PatchMenu&&now-s.lastInput>660)
  for(auto& v:s.engine.voices)if(v.active()&&v.owner==-3)v.lift();
 bool moving=now-s.lastInput<=150||now-s.epoch<150||s.playing||s.busy;
 if(!s.paint&&(!moving||now-s.lastFrame<20))return false;
 s.paint=false;s.lastFrame=now;return true;
}
void key(int k,uint32_t now){
 if(live&&!live->blocked)live->command(k,now);
}
bool back(uint32_t t){
 if(!live)return false;
 auto& s=*live;if(s.busy||s.blocked)return true;
 *s.message=0;
 if(s.page==Keys||s.page==Drums){
  if(s.record||s.playing){s.halt();s.toast("Stopped",t);return true;}
  return false;
 }
 if(s.page==PatchMenu)for(auto& v:s.engine.voices)if(v.active()&&v.owner==-3)v.lift();
 switch(s.page){
 case LoopPreview:
  if(s.preview.asking){s.preview.asking=s.preview.saveToo=false;s.paint=true;}
  else cancelPreview(s,t,true);
  break;
 case Menu:case Pattern:s.move(s.face,t);break;
 case Slots:if(s.action!=Load){s.move(Name,t);break;}
 case Name:s.move(ProjectsMenu,t,s.projectPos);break;
 case Grooves:s.move(BeatMenu,t);break;
 case Confirm:
  if(s.action==Overwrite||s.action==Load){
   if(s.action==Overwrite)s.action=SaveAs;
   s.move(Slots,t,s.pick);
  }
  else if(s.action==New)s.move(ProjectsMenu,t,3);
  else s.move(Menu,t,s.menuPos);
  break;
 default:s.move(Menu,t,s.menuPos);
 }
 return true;
}
void held(uint32_t letters,bool,bool ctrl,uint32_t t){
 if(!live||live->blocked)return;
 auto& s=*live;
 if(ctrl){s.waitKeys=true;letters=0;}
 else if(!letters)s.waitKeys=false;
 if(!s.pressed)return;
 for(int k=0;k<18;k++)if(s.pressed&(1u<<k)){
  int i=(k<9?whites[k]:blacks[k-9])-'a';
  if(!(letters&(1u<<i))){
   s.pressed&=~(1u<<k);s.release(k);s.paint=true;s.lastInput=t;
  }
 }
}
void render(int16_t* data,unsigned n){
 if(!live||live->blocked){memset(data,0,sizeof(*data)*n);return;}
 auto& s=*live;
 s.roll(data,n);

 auto& a=s.preview;
 if(a.ramp){
  for(unsigned i=0;i<n&&a.ramp;i++,--a.ramp)
   data[i]=int16_t((a.tail*a.ramp+int(data[i])*(72-a.ramp))/72);
 }
 if(n)a.last=data[n-1];
}
void draw(ui::Scene& c,uint32_t t){
 if(live)present(c,*live,t);
}
}
