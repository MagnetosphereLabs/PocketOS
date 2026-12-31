#include "Tune.h"
#include "Native.h"
#include "Paint.h"
#include "PShell.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace tuneUI {
struct Scroll {
 uint32_t changed=0;
 int direction=0;
 void start(int d,uint32_t now){direction=d;changed=now;}
 int offset(uint32_t now)const{
  if(!direction||now-changed>=155)return 0;
  int t=int(155-(now-changed));
  return direction*((27*t*t+12012)/24025);
 }
 bool tick(uint32_t now,uint32_t frame){
  if(!direction||now-frame<16)return false;
  if(now-changed>=155)direction=0;
  return true;
 }
};
}

#include "TunePitch.inc"
#include "TuneTempo.inc"

namespace tuner {
namespace pitch {
struct Instrument {const char* name;uint8_t count,target[6];};
constexpr Instrument instruments[]={
 {"Chromatic",0,{}},{"Guitar",6,{40,45,50,55,59,64}},
 {"Bass",4,{28,33,38,43}},{"5-string bass",5,{23,28,33,38,43}},
 {"Ukulele",4,{67,60,64,69}},{"Violin",4,{55,62,69,76}}
};
constexpr int instrumentCount=sizeof(instruments)/sizeof(instruments[0]);
struct Options {
 int16_t ref=440;
 uint8_t instrument=0,string=0;
 bool flat=false;
};
struct State {
 Analyzer analyzer;
 Options pref;
 tuneUI::Scroll scroll;
 bool frozen=false,connected=false,setup=false,dirty=true,received=false;
 uint32_t frame=0,opened=0,last=0,slide=0;
 int8_t row=0,direction=0;
 int losses=0,target=-1;
 float cents=0,reading=0,needle=0,candidate=0;
 int good=0;
 bool signal=false;
 int nearest(float note)const{
  const Instrument& preset=instruments[pref.instrument];
  if(!preset.count){
   if(target>=0&&fabsf(note-target)<.52f)return target;
   return int(roundf(note));
  }
  if(pref.string)return preset.target[pref.string-1];
  int best=preset.target[0];
  for(int i=1;i<preset.count;i++)
   if(fabsf(preset.target[i]-note)<fabsf(best-note))best=preset.target[i];
  return best;
 }
 float hz()const{return pref.ref*exp2f((reading-69)/12.f);}
 void clear(){
  losses=good=0;target=-1;cents=reading=0;dirty=true;signal=false;
 }
 void restart(){
  clear();analyzer.reset();
 }
 void observe(float hz){
  dirty=true;
  if(!hz){
   good=0;
   if(++losses>5)clear();
   return;
  }
  float note=69+12*log2f(hz/pref.ref);

  if(!signal||fabsf(reading-note)>.8f){
   if(!good||fabsf(note-candidate)>.45f){

    if(signal&&++losses>5)clear();
    candidate=note;good=1;return;
   }
   reading=note;good=0;signal=true;
  }else{
   good=0;
   float delta=fabsf(note-reading);
   reading+=(note-reading)*(delta>.18f?.82f:delta>.035f?.6f:.31f);
  }
  losses=0;target=nearest(reading);
  cents=(reading-target)*100;
 }
 void name(int note,char* out,size_t n)const{
  constexpr const char* sharp[]={"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};
  constexpr const char* flat[]={"C","Db","D","Eb","E","F","Gb","G","Ab","A","Bb","B"};
  if(note<0||note>127){std::snprintf(out,n,"--");return;}
  const char* name=pref.flat?flat[note%12]:sharp[note%12];
  std::snprintf(out,n,"%s%d",name,note/12-1);
 }
 void change(int d,uint32_t now,int item){
  auto& opt=pref;
  switch(item){
   case 0:
    opt.instrument=uint8_t((opt.instrument+instrumentCount+d)%instrumentCount);
    opt.string=0;slide=now;direction=d;break;
   case 1:{
    int size=1+instruments[opt.instrument].count;
    opt.string=uint8_t((opt.string+size+d)%size);break;
   }
   case 2:opt.ref=int16_t(std::clamp(opt.ref+d,415,466));break;
   case 3:opt.flat=!opt.flat;break;
  }
  target=-1;
  if(signal){target=nearest(reading);cents=(reading-target)*100;}
  dirty=true;
 }
};
static_assert(sizeof(State)<=9728,"Tuner foreground budget");
static native04::Block<State> memory(native04::Tuner);
static State* view=nullptr;
static Options prefs;
}
bool ready(){return pitch::memory.ready();}
void park(){if(!pitch::view)pitch::memory.reset();}
void open(uint32_t now){
 using namespace pitch;
 if(!ready())return;
 view=memory.get();view->pref=prefs;view->opened=view->frame=view->last=now;
 view->setup=view->frozen=view->connected=view->received=false;view->restart();
}
void leave(){

 if(auto s=pitch::view){
  pitch::prefs=s->pref;
  std::memset(s->analyzer.y,0,sizeof(s->analyzer.y));
  pitch::view=nullptr;
 }
 park();
}
void freeze(bool on,uint32_t now){
 if(auto s=pitch::view;s&&s->frozen!=on){
  s->opened=s->last=now;s->frozen=on;s->connected=s->received=false;
  s->restart();
 }
}
bool active(){
 auto s=pitch::view;return s&&!s->frozen&&!s->setup;
}
void available(bool on){
 if(auto s=pitch::view)if(on!=s->connected){
  s->connected=on;s->restart();
 }
}
void sample(const int16_t* block,unsigned n){
 if(!active()||!block||!n)return;
 auto& s=*pitch::view;
 if(!s.connected)available(true);
 s.received=true;
 float hz=0;
 for(unsigned j=0;j<n;j++)if(s.analyzer.add(block[j],hz))s.observe(hz);
}
bool tick(uint32_t now){
 auto s=pitch::view;
 if(!s||s->frozen)return false;
 if(s->setup){
  if(!s->scroll.tick(now,s->frame))return false;
  s->frame=now;return true;
 }
 if(s->received){s->received=false;s->last=now;}
 else if(s->connected&&now-s->last>480)available(false);
 unsigned dt=now-s->frame;
 float ideal=s->signal?std::clamp(s->cents,-50.f,50.f):0.f;
 float d=ideal-s->needle;
 if(!s->dirty&&fabsf(d)<.02f&&dt<(s->signal?(now-s->slide<180?16u:100u):42u))return false;
 if(dt<16&&!s->dirty)return false;
 s->needle+=fabsf(d)<.08f?d:d*float(dt)/(dt+38.f);
 s->dirty=false;s->frame=now;
 return true;
}
bool back(uint32_t now){
 auto s=pitch::view;
 if(!s||!s->setup)return false;
 s->setup=false;s->opened=s->last=now;s->restart();return true;
}
void key(int k,uint32_t now){
 using namespace pitch;
 auto s=view;if(!s||s->frozen)return;
 if(k==13||k=='a'||k=='A'||k==9){
  if(!s->setup){s->setup=true;s->connected=s->received=false;s->row=0;s->scroll={};s->restart();}
  else back(now);
  return;
 }
 int d=k==PShell::LEFT?-1:k==PShell::RIGHT?1:0;
 int dy=k==PShell::UP?-1:k==PShell::DOWN?1:0;
 if(s->setup){
  if(dy){
   s->scroll.start(dy,now);
   do s->row=int8_t((s->row+4+dy)%4);while(!s->pref.instrument&&s->row==1);
  }
  if(d)s->change(d,now,s->row);
  if(k==8&&s->row==2)s->pref.ref=440;
 }else if(d)s->change(d,now,0);
 else if(dy&&s->pref.instrument)s->change(dy,now,1);
}
}
#include "TuneViews.inc"
#include "SoundLab.inc"
