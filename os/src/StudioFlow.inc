struct Groove {const char* name;uint16_t part[Parts];};
constexpr Groove grooves[]={
 {"Straight Eight", {0x0101,0x1010,0,0,0,0,0x5555}},
 {"Disco Floor",    {0x1111,0x1010,0x1010,0,0,0,0x1111,0x4444}},
 {"Backbeat",       {0x0441,0x1010,0,0,0,0,0x5155,0x0400}},
 {"Deep House",     {0x1111,0,0x1010,0x4080,0,0,0xaaaa,0x4444}},
 {"Funk Pocket",    {0x0585,0x1810,0,0x8400,0,0,0x5d57,0x2000}},
 {"Dusty Break",    {0x0149,0x1090,0,0,0,0,0x55d5,0x2000}},
 {"Brush Swing",    {0x0101,0x1010,0,0x4040,0,0,0x5959,0x0404}},
 {"Two Step",       {0x0401,0x1010,0x1000,0x0400,0,0,0x5755,0x4000}},
 {"Half Time",      {0x0105,0x1000,0x1000,0x0040,0,0,0x5575,0x8000}},
 {"Stadium",        {0x4141,0x1010,0x1010,0,0xc000,0x0800,0x1555,0,0x0001}},
 {"Electro",        {0x1511,0x1010,0,0x0400,0,0,0xbbbb,0x4444}},
 {"Midnight",       {0x0241,0x1010,0,0x0820,0,0,0x5555,0x2000}},
 {"Syncopation",    {0x0921,0x4048,0x1000,0x2082,0,0,0x4555,0x1000}},
 {"Island Kit",     {0x0101,0,0x1010,0x4891,0x0410,0x2004,0x5555}},
 {"Parade",         {0x1111,0x72d2,0,0x0404,0x2000,0x0200,0x5555,0,1}},
 {"Fast Break",     {0x0441,0x1290,0x1010,0x4800,0,0,0xdf77,0x2080}},
 {"Open Space",     {0x0401,0,0x0100,0x1010,0x2000,0,0x5155}},
 {"Tom Cascade",    {0x0101,0x1010,0,0,0xc000,0x0c00,0x0555,0,1}},
 {"Neon Pulse",     {0x1111,0x1010,0,0x8844,0x0202,0,0x5555,0x8080}},
 {"Final Fill",     {0x0411,0x0910,0,0,0xc000,0x3000,0x0055,0,1}},
 {"Quiet Steps",   {0x0401,0,0,0x1010,0,0,0x1144}},
 {"Loft Swing",    {0x0141,0x1010,0,0x0400,0,0,0x5555,0x8000}},
 {"After Hours",   {0x4141,0x1010,0,0x0020,0,0,0x5155,0x0400}},
 {"Glass House",   {0x1111,0,0x1010,0,0x0200,0,0x1111,0x4444}},
 {"Side Street",   {0x4481,0x1010,0x1000,0,0,0,0x1555,0x4000}},
 {"Roundabout",    {0x1121,0x1010,0,0x0200,0x4000,0x0400,0x5555}},
 {"Footlights",    {0x1101,0x1010,0,0,0,0,0x5555,0,0x0001}},
 {"Skylight",      {0x1011,0x0100,0x0100,0,0,0,0x5555,0x8000}},
 {"Soft Landing",  {0x0821,0,0x1010,0x0004,0,0,0x5111,0x0400}},
 {"Tunnel Neon",   {0x1111,0x1010,0x1000,0,0,0,0x3333,0x4444}},
 {"Slow Motion",   {0x0401,0x0100,0,0x4800,0,0,0x0555,0x1000}},
 {"Crosscurrent",  {0x4121,0x1810,0,0x0080,0,0,0x5d55,0x2000}}
};
constexpr int Beats=sizeof(grooves)/sizeof(grooves[0]);
constexpr int MenuCount=11;
constexpr int TransportCount=5;
constexpr int SongActions=4;
constexpr int HelpCount=10;
namespace loops {constexpr int fields(Scope p);}
int countFor(Page page){
 switch(page){
 case LoopPreview:return loops::fields(live?live->preview.scope:FullLoop);
 case Menu:return MenuCount;
 case TracksMenu:return 1+Tracks*2;
 case PatchMenu:return Params+2;
 case DrumMix:return Parts+2;
 case BeatMenu:return 5;
 case Grooves:return Beats;
 case Transport:return TransportCount;
 case ProjectsMenu:return SongActions;
 case Slots:return Projects;
 case Help:return HelpCount;
 default:return 1;
 }
}
static int delayTicks(const Song& song,int step){return (step&1)?((song.swing-50)*48+50)/100:0;}
#include "StudioLoops.inc"
void State::release(int k){
 engine.lift(k);
 int event=recording[k];
 if(event&&event<=song.count){
  int length=std::max(2,position()-int(when[k]));
  song.notes[event-1].len=std::min(length,this->length());
  recording[k]=0;
 }
 noteDown[k]=0;
}
void State::silence(){
 for(int i=0;i<18;i++)release(i);
 new(&engine) Engine{};pressed=0;waitKeys=true;
}
void State::halt(){
 silence();playing=record=counting=false;tick=-1;subtick=0;paint=true;
}
void State::move(Page dest,uint32_t t,int select){
 if(dest!=page){
  if(page==PatchMenu)for(auto& v:engine.voices)if(v.active()&&v.owner==-3)v.lift();
  for(int i=0;i<18;i++)if(noteDown[i])release(i);
  pressed=0;waitKeys=true;
 }
 page=dest;cursor=select;edited=false;epoch=t;slide=0;paint=true;
 if(dest==Keys||dest==Drums)face=page;
}
void State::play(){
 if(playing){halt();return;}
 playing=true;tick=soloBar(*this)?int(barslot)*Bar-1:-1;subtick=0;advance();paint=true;
}
void State::punch(bool on,uint32_t t){
 if(!on){
  if(counting){halt();toast("Recording canceled",t);return;}
  for(int k=0;k<18;k++)if(recording[k])release(k);
  record=false;paint=true;return;
 }
 if(face==Keys&&song.count>=Capacity){toast("Note limit   Clear a track",t);return;}
 halt();takeEdited=false;original=song.count;memset(hitMask,0,sizeof hitMask);
 playing=record=counting=true;
 tick=-Bar;engine.pulse(true);
 move(face,t);*message=0;
}
void State::advance(){
 engine.beat();++tick;
 if(soloBar(*this)&&tick>=(barslot+1)*Bar)tick=barslot*Bar;
 if(tick<0){if(tick%PPQ==0){engine.pulse(false);paint=true;}return;}
 if(counting){counting=false;paint=true;}
 if(tick>=length()){
  if(record){

   for(int k=0;k<18;k++)if(recording[k])release(k);
   record=false;
  }
  tick=0;
 }
 if(song.click&&tick%PPQ==0)engine.pulse(tick==0);
 const int slot=step(),whichBar=bar(),stepTick=tick%Step;
 if(!stepTick)paint=true;
 int swing=delayTicks(song,slot);
 for(int i=0;i<Parts;i++){
  uint8_t data=song.beat[i][slot];
  if(!data||((data&Snap)?swing:(data&63)-1)!=stepTick)continue;
  if(record&&(hitMask[i][whichBar]&(1u<<(slot%16))))continue;
  engine.drum(song,i,data&Accent);
 }
 const int played=record?original:song.count;
 for(int i=0;i<played;i++){
  auto& e=song.notes[i];
  if(e.at==tick)engine.note(song,e.part,e.pitch,-1,e.len);
 }
}

void State::roll(int16_t* out,unsigned count){
 constexpr uint32_t scale=Hz*60;
 if(!playing){engine.stream(out,count);return;}
 unsigned perSample=song.bpm*PPQ;
 while(count){
  unsigned take=std::min(count,(scale-subtick+perSample-1)/perSample);
  engine.stream(out,take);out+=take;count-=take;
  subtick+=perSample*take;
  if(subtick>=scale){subtick-=scale;advance();}
 }
}
void State::perform(int k,uint32_t t){
 if(waitKeys||noteDown[k])return;
 if(face==Keys&&keyNotes[k]<0)return;
 const int column=k%9;
 noteDown[k]=1;pressed|=1u<<k;
 if(face==Keys){
  lastNote[k]=t;
  const int midi=12*(song.channels[track].octave+1)+keyNotes[k];
  engine.note(song,track,midi,k,0);
  if(record&&!counting){
   if(song.count>=Capacity){punch(false,t);toast("Note limit reached",t);return;}
   int at=position(),grid=gridTicks[song.quant];
   if(grid){
    at=((at+grid/2)/grid)*grid%length();
    if(grid==Step)at+=delayTicks(song,at/Step);
   }
   capture();when[k]=position();
   song.notes[song.count++]={uint16_t(at),1,uint8_t(midi),track};
   recording[k]=song.count;modified();
  }
 }else{
  lastHit[column]=t;engine.drum(song,column,k>=9);
  if(record&&!counting){
   int at=position(),grid=gridTicks[song.quant];
   if(grid)at=((at+grid/2)/grid)*grid%length();
   int slot=at/Step;
   capture();hitMask[column][slot/16]|=1u<<(slot%16);
   song.beat[column][slot]=(grid?Snap:(at%Step)+1)|(k>=9?Accent:0);
   modified();
  }
 }
 paint=true;
}
void State::post(int op,int index,uint32_t t){
 if(record)punch(false,t);
 if(!disk::request(disk::Cmd(op),song,index,title)){
  toast("Storage busy   Retry",t);return;
 }
 busy=true;
 if(op==disk::Write)pick=index;
 move(Writing,t);
}
void State::save(Action what,uint32_t t){
 action=what;
 if(what==Save&&slot>=0){
  snprintf(title,sizeof title,"%s",song.name);
  post(disk::Write,slot,t);
 }else if(what==Save||what==SaveAs){
  if(what==SaveAs)*title=0;else snprintf(title,sizeof title,"%s",song.name);
  move(Name,t);
 }else if(what==Load)post(disk::List,0,t);
}
void State::read(uint32_t t){
 if(!busy)return;
 auto* j=disk::reply.exchange(nullptr);if(!j)return;
 busy=false;
 if(!j->ok){
  move(face,t);toast(action==Load?"Could not open project":"Save failed   Ctrl+S to retry",t);
 }else switch(j->op){
 case disk::List:{
  memcpy(library,j->labels,sizeof library);
  int selected=0;
  for(int n=0;n<Projects;n++){
   if(action==Load?*library[n]>1:!library[n][0]){selected=n;break;}
  }
  move(Slots,t,selected);break;}
 case disk::Read:
  halt();preview=Audition{};song=j->song;changed=undoable=undone=false;
  slot=j->index;track=row=barslot=column=0;move(Keys,t);toast("Project opened",t);break;
 case disk::Write:
  slot=j->index;memcpy(song.name,j->song.name,sizeof song.name);
  memcpy(undo.name,song.name,sizeof song.name);
  changed=false;undoChanges=true;
  move(face,t);toast("Project saved",t);break;
 }
 disk::dispose(j);
}
void State::confirm(uint32_t t){
 switch(action){
 case New:
  halt();preview=Audition{};new(&song) Song{};song.init();undoable=undone=changed=false;
  slot=-1;track=barslot=column=row=0;move(Keys,t);toast("New project",t);break;
 case Load:post(disk::Read,pick,t);break;
 case SaveAs:case Overwrite:post(disk::Write,pick,t);break;
 case Clear:{
  snapshot();halt();int w=0;
  for(int i=0;i<song.count;i++)if(song.notes[i].part!=track)song.notes[w++]=song.notes[i];
  song.count=w;move(Keys,t);toast("Track cleared   Z = Undo",t);break;}
 case ClearBeat:
  snapshot();memset(song.beat,0,sizeof song.beat);
  move(Pattern,t);toast("Drums cleared   Z = Undo",t);break;
 default:break;
 }
}
static void restore(State& s,bool redo,uint32_t t){
 if(!s.undoable||s.undone!=redo){
  s.toast(redo?"Nothing to redo":"Nothing to undo",t);return;
 }
 s.halt();
 auto* a=reinterpret_cast<uint8_t*>(&s.song);auto* b=reinterpret_cast<uint8_t*>(&s.undo);
 for(size_t i=0;i<sizeof(s.song);i++)std::swap(a[i],b[i]);
 std::swap(s.changed,s.undoChanges);s.undone=!redo;s.edited=false;
 s.barslot=std::min(int(s.barslot),s.song.bars-1);
 s.toast(redo?"Redone":"Undone",t);
}
void State::command(int k,uint32_t t){
 if(busy)return;
 paint=true;lastInput=t;*message=0;
 const bool accept=k==13;
 if(page==Name){
  unsigned n=strlen(title);
  if(accept){
   while(n&&title[n-1]==' ')title[--n]=0;
   if(n)post(disk::List,0,t);else toast("Enter a name",t);
  }else if(k==8&&n)title[n-1]=0;
  else if(k>=32&&k<=126&&n<16&&(k!=' '||n)){title[n]=k;title[n+1]=0;}
  return;
 }
 bool l=k==PShell::LEFT,r=k==PShell::RIGHT,u=k==PShell::UP,d=k==PShell::DOWN;
 int h=int(r)-int(l),v=int(d)-int(u);
 if(k>='A'&&k<='Z')k+=32;
 if(page==LoopPreview){previewCommand(*this,k,h,v,t);return;}
 if(k==19){if(record)punch(false,t);save(Save,t);return;}
 if(k=='v'&&(page==Keys||page==Drums||page==Menu||page==Pattern||page==Grooves)){
  startPreview(*this,t);return;
 }
 const bool main=page==Keys||page==Drums||page==Pattern;
 if(k==' '&&page!=Confirm&&page!=Slots&&page!=Help){play();return;}
 if(main){
  if(k=='0'&&page!=Pattern){punch(!record,t);return;}
  if(k=='z'||k=='x'){restore(*this,k=='x',t);return;}
  if(k==9){if(record)punch(false,t);move(page==Keys?Drums:Keys,t);return;}
  if(k=='b'){
   if(record)punch(false,t);
   if(page==Pattern)move(Drums,t);
   else{face=Drums;barslot=bar();move(Pattern,t);}
   return;
  }
 }
 auto& ch=song.channels[track];
 if(page==Keys||page==Drums){
  if(accept||k=='9'){
   if(record)punch(false,t);
   if(k=='9'){menuPos=4;move(Transport,t);}
   else move(Menu,t);
   return;
  }
  if(k>='1'&&k<='4'){
   if(record)punch(false,t);
   track=k-'1';move(Keys,t);return;
  }
  if(k>='a'&&k<='z'){
   const char* a=strchr(whites,k);
   if(a)perform(a-whites,t);
   else if((a=strchr(blacks,k)))perform(9+(a-blacks),t);
   return;
  }
  if(page==Drums&&(v||h)){
   capture();song.kit=wrap(song.kit+(v?v:h),5);shift(v?v:h,t);
  }
  if(page==Keys&&v){
   capture();ch.select(wrap(ch.sound+v,Presets));shift(v,t);
  }
  if(page==Keys&&h){
   int oct=limit(ch.octave+h,1,6);
   if(oct!=ch.octave){capture();ch.octave=oct;shift(h,t);}
  }
  return;
 }
 if(page==Pattern){
  int cell=16*barslot+column;
  auto& hit=song.beat[row][cell];
  if(h){column=wrap(column+h,16);shift(h,t);}
  if(v){row=wrap(row+v,Parts);shift(v,t);}
  if(k=='q'||k=='e'){
   barslot=wrap(barslot+(k=='q'?-1:1),song.bars);
  }
  if(accept||k=='a'||k=='s'||k==8){
   snapshot();
   hit=k==8?0:k=='s'?(hit?hit^Accent:Snap|Accent):hit?0:Snap;
   if(hit&&!playing){lastHit[row]=t;engine.drum(song,row,hit&Accent);}
  }
  if(k=='d'){
   if(barslot+1>=MaxBars){toast("Last bar",t);return;}
   snapshot();
   for(auto& part:song.beat)memcpy(&part[16*(barslot+1)],&part[16*barslot],16);
   if(barslot+1>=song.bars)song.bars++;
   ++barslot;toast("Copied to next bar",t);
  }
  if(k=='m'){menuPos=0;move(Menu,t);}
  return;
 }
 const bool select=accept||k=='a';
 if(page==Help){if(v||h)cursor=wrap(cursor+(v?v:h),HelpCount);else if(select)move(Menu,t,10);return;}
 if(page==Confirm){if(select)confirm(t);return;}
 if(v||(h&&(page==Slots||page==Grooves||page==Menu||page==ProjectsMenu))){
  int delta=v?v:h;cursor=wrap(cursor+delta,countFor(page));
  shift(delta,t);return;
 }
 if(page==Slots){
  if(select){
   if(library[cursor][0]==1){toast("Project unavailable",t);return;}
   if(action==Load&&!*library[cursor]){toast("Empty slot",t);return;}
   pick=cursor;
   if(action==Load){
    if(changed)move(Confirm,t);else post(disk::Read,pick,t);
   }else if(!*library[cursor])post(disk::Write,pick,t);
   else {action=Overwrite;move(Confirm,t);}
  }
  return;
 }
 if(page==ProjectsMenu&&select){
  projectPos=cursor;
  switch(cursor){
   case 0:save(Save,t);break;
   case 1:save(SaveAs,t);break;
   case 2:save(Load,t);break;
   case 3:action=New;if(changed)move(Confirm,t);else confirm(t);break;
  }return;
 }
 if(page==Menu&&select){
  menuPos=cursor;
  switch(cursor){
   case 0:startPreview(*this,t);break;
   case 1:punch(true,t);break;
   case 2:move(face==Keys?PatchMenu:DrumMix,t);break;
   case 3:face=Drums;barslot=bar();move(Pattern,t);break;
   case 4:move(Transport,t);break;
   case 5:move(TracksMenu,t);break;
   case 6:move(BeatMenu,t);break;
   case 7:move(ProjectsMenu,t);break;
   case 8:restore(*this,undone,t);break;
   case 9:action=face==Keys?Clear:ClearBeat;move(Confirm,t);break;
   case 10:move(Help,t);break;
  }return;
 }
 if(page==Grooves&&select){
  snapshot();pattern=cursor;
  for(int i=0;i<Parts;i++)for(int n=0;n<16;n++){
   int step=barslot*16+n;
   song.beat[i][step]=grooves[cursor].part[i]&(1u<<n)?Snap:0;
  }
  face=Drums;move(Pattern,t);toast("Beat applied   Z = Undo",t);return;
 }
 if(!h&&!select)return;
 int delta=h?h:1;
 auto adjust=[&](uint8_t& value,int lo,int hi,int amount=1,bool cycle=false){
  edit();
  value=cycle?lo+wrap(value-lo+delta*amount,hi-lo+1):limit(value+delta*amount,lo,hi);
 };
 if(page==Transport){
  switch(cursor){
   case 0:edit();song.bpm=limit(song.bpm+delta*(select?5:1),30,300);break;
   case 1:edit();adjust(song.bars,1,8);barslot=std::min<int>(barslot,song.bars-1);
    if(tick>=length())halt();
    break;
   case 2:adjust(song.quant,0,3,1,true);break;
   case 3:adjust(song.swing,50,72);break;
   case 4:adjust(song.click,0,1,1,true);break;
  }
 }else if(page==DrumMix){
  if(cursor==0)adjust(song.kit,0,4,1,true);
  else if(cursor==1)adjust(song.volume,0,100,5);
  else{adjust(song.mix[cursor-2],0,100,5);if(!playing)engine.drum(song,cursor-2,false);}
 }else if(page==PatchMenu){
  if(cursor==0){edit();ch.select(wrap(ch.sound+delta,Presets));}
  else if(cursor==Params+1){edit();ch.select(ch.sound);toast("Original sound restored",t);}
  else adjust(ch.patch.knob[cursor-1],0,100,select?5:1);

  if(!playing){
   for(auto& v:engine.voices)if(v.active()&&v.owner==-3)v.lift();
   engine.note(song,track,(ch.octave+1)*12,-3,0);
  }
 }else if(page==TracksMenu){
  if(cursor==0)track=wrap(track+delta,Tracks);
  else{
   auto& lane=song.channels[(cursor-1)/2];
   if(cursor%2)adjust(lane.volume,0,100,5);
   else adjust(lane.mute,0,1,1,true);
   if(lane.mute||!lane.volume)for(auto& a:engine.voices)if(a.active()&&a.channel==(cursor-1)/2)a.lift();
  }
 }else if(page==BeatMenu){
  if(cursor==0)move(Grooves,t,pattern);
  else if(cursor==1){face=Drums;move(Pattern,t);}
  else if(cursor==2)move(DrumMix,t);
  else if(cursor==3){action=ClearBeat;move(Confirm,t);}
  else barslot=wrap(barslot+delta,song.bars);
 }
}
