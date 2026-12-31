#include "StudioArt.inc"
namespace panel {
using ui::Scene;
using ui::rgb;
constexpr auto ground=rgb(0x0c121e),ink=rgb(0xebf4fe),sub=rgb(0xa4b9cd),mute=rgb(0x8098b0);
constexpr auto edge=rgb(0x263447),mint=rgb(0x67f2cd),peach=rgb(0xffcf81),rose=rgb(0xff7987);
constexpr auto base=rgb(0x172338),shade=rgb(0x080e18),sky=rgb(0x88cbff);
constexpr auto dot=rgb(0x315a63),deep=rgb(0x152335);
int entrance(const State& s,uint32_t t,int amount){
 int remain=std::max(0,120-int(std::min<uint32_t>(t-s.epoch,120)));
 return amount*remain*remain/14400;
}
void foot(Scene& c,const State& s,const char* prompt){
 if(*s.message)c.keys(120,124,s.message,ink,peach,232);
 else c.keys(120,124,prompt,ink,sub,232);
}
void playLine(Scene& c,const State& s,int y){
 c.box(7,y,226,2,edge,1);
 if(!s.playing)return;
 int progress=s.counting?s.tick+Bar:s.position();
 int total=s.counting?Bar:s.length();
 if(soloBar(s)){total=Bar;progress%=Bar;}
 auto color=s.record?rose:mint;
 int x=225*progress/total;
 c.box(7,y,1+x,2,color,1);
 c.box(6+x,y-1,4,4,color,2);
}
void instrumentTop(Scene& c,const State& s,uint32_t t,bool kit){
 auto& lane=s.song.channels[s.track];
 const char* label=kit?kits[s.song.kit]:presets[lane.sound].name;
 uint16_t tint=kit?peach:mint;
 c.surface(6,3,21,16,5,ui::mix(base,tint,5),base,dot);
 char tmp[24];
 snprintf(tmp,sizeof tmp,"%d",1+s.track);
 if(!kit)c.text(16,11,tmp,ui::Mini,tint,18,1);
 else{
  c.box(11,10,10,5,tint,1);
  c.line(12,6,15,9,tint);c.line(17,9,20,6,tint);
 }
 int lift=entrance(s,t,3)*s.slide;
 c.line(32,9,35,6,mute);c.line(35,6,38,9,mute);
 c.line(32,13,35,16,mute);c.line(35,16,38,13,mute);
 c.text(43,11+lift,label,ui::width(label,ui::Bold)>110?ui::Nav:ui::Bold,ink,110);
 if(s.counting){
  c.dot(172,11,3,rose);
  snprintf(tmp,sizeof tmp,"In %d",(-s.tick+PPQ-1)/PPQ);
  c.text(231,11,tmp,ui::Nav,rose,50,2);
 }else{
  if(s.playing){
   snprintf(tmp,sizeof tmp,"%d/%d",s.bar()+1,s.song.bars);
   c.dot(158,11,2,s.record?rose:mint);
  }else if(!kit){
   if(lane.mute||!lane.volume)snprintf(tmp,sizeof tmp,"Mute");
   else{
    snprintf(tmp,sizeof tmp,"C%d",lane.octave);
    c.line(162,8,159,11,mute);c.line(159,11,162,14,mute);
    c.line(187,8,190,11,mute);c.line(190,11,187,14,mute);
   }
  }else snprintf(tmp,sizeof tmp,"Kit %d",s.song.kit+1);
  if(!kit&&!s.playing&&!lane.mute&&lane.volume)c.text(175,11,tmp,ui::Mini,tint,20,1);
  else c.text(189,11,tmp,ui::Mini,s.record?rose:tint,38,2);
  c.box(196,6,1,10,edge);c.dot(204,13,2,sub);c.line(206,13,206,6,sub);c.line(206,6,209,7,sub);
  snprintf(tmp,sizeof tmp,"%u",unsigned(s.song.bpm));
  c.text(233,11,tmp,ui::Mini,sub,24,2);
 }
 playLine(c,s,21);
}
void keyboard(Scene& c,const State& s,uint32_t t){
 instrumentTop(c,s,t,false);
 int octave=s.song.channels[s.track].octave;
 int lit=0;
 if(s.playing)for(auto& v:s.engine.voices)
  if(v.active()&&v.channel==s.track&&!v.releasing&&v.owner==-1){
   int ix=v.note-(octave+1)*12;
   if(ix>=0&&ix<16)lit|=1<<ix;
  }
 c.box(2,25,236,88,shade,4);
 c.box(4,25,232,2,dot);
 c.sprite(229,27,art::endCap);
 for(int k=0;k<18;k++){
  int q=keyNotes[k];
  if(q<0)continue;
  bool sharp=k>=9;
  bool down=s.noteDown[k]||(lit&(1<<q))||(s.lastNote[k]&&t-s.lastNote[k]<66);
  int x=4+(k%9)*25,dy=down?2:0;
  char cap[2]={char((sharp?blacks[k-9]:whites[k])-'a'+'A'),0};
  if(!sharp){
   c.sprite(x,27+dy,art::whiteKey[down]);
   c.text(x+12,83+dy,cap,ui::Bold,ground,22,1);
   char note[6];
   if(q%12==0)snprintf(note,sizeof note,"C%d",octave+q/12);
   else snprintf(note,sizeof note,"%s",names[q%12]);
   c.text(x+12,98+dy,note,ui::Mini,down?dot:rgb(0x576272),22,1);
  }else{
   c.sprite(x+17,27+dy,art::blackKey[down]);
   c.text(x+24,58+dy,cap,ui::Mini,ink,14,1);
  }
 }
 foot(c,s,s.record?"0 = End take   Space = Stop":s.playing?"V = Presets   Space = Stop   Enter = Menu":
           "Tab = Drums   V = Presets   Enter = Menu");
}
template<int R,bool metal=false>void head(Scene& c,const State& s,uint32_t t,int i,int x,int y){
 int tap=0;
 if(s.lastHit[i]&&t-s.lastHit[i]<110)tap=1;
 if(s.playing&&!s.counting)for(auto& hit:s.engine.hits)
  if(hit.id==i&&hit.age<1900)tap=1;
 y+=tap;
 c.sprite(x-R,y-R,art::Drum<R,metal>::sprites[tap]);
 char cap[2]={char(whites[i]-'a'+'A'),0};
 c.dot(x,y,8,ground);
 c.text(x,y,cap,ui::Mini,tap?mint:ink,15,1);
}
void drums(Scene& c,const State& s,uint32_t t){
 instrumentTop(c,s,t,true);
 for(int d:{-1,1}){
  c.line(120+d*25,44,120+d*77,44,mute);
  c.line(120+d*25,45,120+d*77,45,edge);
  c.line(120+d*77,45,120+d*92,87,mute);
  c.line(120+d*77,45,120+d*50,87,mute);
  c.line(120+d*88,87,120+d*14,87,edge);
  c.line(120+d*24,44,120,83,mute);
  c.line(120+d*14,87,120+d*26,105,mute);
  c.box(120+d*26-3,105,7,3,edge,1);
 }
 head<16>(c,s,t,4,98,43);head<16>(c,s,t,5,142,43);
 head<20>(c,s,t,3,45,46);head<20,true>(c,s,t,8,195,46);
 head<16>(c,s,t,2,25,88);head<16,true>(c,s,t,7,215,88);
 head<19>(c,s,t,1,68,86);head<19,true>(c,s,t,6,172,86);
 head<24>(c,s,t,0,120,84);
 foot(c,s,s.record?"0 = End take   Space = Stop":s.playing?"V = Presets   Space = Stop   B = Beat":
           "Tab = Keys   V = Presets   B = Beat");
}
void editor(Scene& c,const State& s,uint32_t){
 char tmp[36];
 snprintf(tmp,sizeof tmp,"Bar %d/%d",s.barslot+1,s.song.bars);
 c.text(7,10,"Beat editor",ui::Bold,ink,93);
 c.text(120,11,tmp,ui::Mini,mint,60,1);
 snprintf(tmp,sizeof tmp,"%u BPM",unsigned(s.song.bpm));
 c.text(233,11,tmp,ui::Mini,sub,58,2);
 playLine(c,s,20);
 constexpr int left=55;
 auto coord=[](int col){return left+11*col+(col/4)*2;};
 c.box(0,26+s.row*9,52,10,edge,2);
 for(int row=0;row<Parts;row++){
  int y=28+9*row;
  c.text(3,y+3,pieces[row],ui::Mini,row==s.row?mint:sub,49);
  for(int block=0;block<4;block++){
   int id=0;
   for(int i=3;i>=0;i--){
    int which=s.song.beat[row][16*s.barslot+4*block+i];
    id=id*3+(which?(which&Accent)?2:1:0);
   }
   c.sprite(coord(4*block),y,art::cells.sprites[id]);
  }
 }
 if(s.playing&&s.bar()==s.barslot){
  int x=coord(s.step()%16);
  c.box(x,24,9,2,mint);c.box(x,109,9,2,mint);
 }
 int x=coord(s.column)-1,y=27+9*s.row;
 c.box(x,y,11,1,ink);c.box(x,y+8,11,1,ink);
 c.box(x,y,1,9,ink);c.box(x+10,y,1,9,ink);
 foot(c,s,"A = Hit   S = Accent   V = Presets   M = Menu");
}
const char* rowText(const State& s,int i,char (&value)[24],char (&label)[32]){
 auto& song=s.song;
 auto& lane=song.channels[s.track];
 auto number=[&](int n,const char* suffix=""){snprintf(value,sizeof value,"%d%s",n,suffix);};
 switch(s.page){
 case Menu:{
  constexpr const char* rows[]={"Presets & shuffle","Record a take","Edit sound","Beat editor","Tempo & loop","Tracks","Drums","Projects","Undo","Clear track","Quick guide"};
  constexpr const char* keys[]={"V","0","","B","9","1 - 4","","Ctrl+S","Z","",""};
  if(i==2&&s.face==Drums)return "Drum mixer";
  if(i==9&&s.face==Drums)return "Clear drums";
  if(i==8&&s.undone){strcpy(value,"X");return "Redo";}
  strcpy(value,keys[i]);return rows[i];
 }
 case TracksMenu:{
  if(!i){number(s.track+1);return "Active track";}
  const auto& line=song.channels[(i-1)/2];
  if(i%2){
   snprintf(label,sizeof label,"%d   %s",1+i/2,presets[line.sound].name);
   number(line.volume,"%");
  }else{
   snprintf(label,sizeof label,"     Mute track %d",i/2);
   strcpy(value,line.mute?"Yes":"No");
  }
  return label;
 }
 case PatchMenu:{
  if(!i){strcpy(value,presets[lane.sound].name);return "Preset";}
  if(i>Params)return "Reset to preset";
  int n=lane.patch.knob[i-1];
  if(i-1==Attack)number(dsp::attackMs(n)," ms");
  else if(i-1==Decay)number(dsp::decayMs(n)," ms");
  else if(i-1==Release)number(dsp::releaseMs(n)," ms");
  else number(n,"%");
  return params[i-1];
 }
 case DrumMix:{
  if(!i){strcpy(value,kits[song.kit]);return "Kit";}
  number(i==1?song.volume:song.mix[i-2],"%");
  return i==1?"Kit volume":pieces[i-2];
 }
 case Transport:
  switch(i){
   case 0:number(song.bpm," BPM");return "Tempo";
   case 1:number(song.bars,song.bars==1?" bar":" bars");return "Loop";
   case 2:strcpy(value,grids[song.quant]);return "Quantize";
   case 3:number(song.swing,"%");return "Swing";
   default:strcpy(value,song.click?"On":"Off");return "Click";
  }
 case BeatMenu:{
  constexpr const char* titles[]={"Beat presets","Beat editor","Drum mixer","Clear drums","Edit bar"};
  if(i==4)number(s.barslot+1);
  return titles[i];
 }
 case ProjectsMenu:{
  constexpr const char* titles[]={"Save","Save as","Open project","New project"};
  if(!i)strcpy(value,"Ctrl+S");
  return titles[i];
 }
 case Grooves:
  return grooves[i].name;
 case Slots:{
  const char* name=s.library[i];
  snprintf(label,sizeof label,"%02d   %s",i+1,*name==1?"Unavailable":*name?name:"Empty");return label;
 }
 default:return "";
 }
}
void list(Scene& c,const State& s,uint32_t t){
 const char* label="";
 char tmp[36];
 const int items=countFor(s.page);
 bool levels=false;
 switch(s.page){
 case Menu:label="Music Studio";break;
 case Transport:label="Tempo & loop";levels=true;break;
 case PatchMenu:label=presets[s.song.channels[s.track].sound].name;levels=s.cursor!=Params+1;break;
 case DrumMix:label="Drum mixer";levels=true;break;
 case TracksMenu:label="Tracks";levels=true;break;
 case ProjectsMenu:label="Projects";break;
 case Grooves:snprintf(tmp,sizeof tmp,"Beats for bar %d",s.barslot+1);label=tmp;break;
 case BeatMenu:label="Drums";levels=s.cursor==4;break;
 case Slots:label=s.action==Load?"Open project":"Save in slot";break;
 default:break;
 }
 c.text(9,12,label,ui::Bold,ink,145);
 char status[32];
 snprintf(status,sizeof status,"%d / %d",s.cursor+1,items);
 c.text(230,12,status,ui::Mini,sub,49,2);
 if(s.playing)c.dot(177,12,3,mint);
 c.box(8,23,224,1,edge);
 const int top=limit(s.cursor-1,0,items-4);
 int lift=entrance(s,t,5)*s.slide;
 for(int i=top;i<top+4;i++){
  const bool selected=i==s.cursor;
  int y=36+(i-top)*22;
  if(selected)c.surface(6,y-10,219,21,7,rgb(0x204547),rgb(0x173739),rgb(0x29625d));
  char value[24]{},buf[32]{};
  const char* item=rowText(s,i,value,buf);
  if(selected)y+=lift/2;
  int space=*value?200-ui::width(value,ui::Nav)-8:193;
  const char* shown=ui::ellipsize(buf,item,ui::Nav,space);
  c.text(14,y,shown,ui::Nav,selected?mint:ink,space);
  if(*value)c.text(215,y,value,ui::Nav,selected?ink:sub,130,2);
  else if(s.page!=Slots&&s.page!=Grooves){
   c.line(211,y-3,214,y,selected?mint:mute);c.line(214,y,211,y+3,selected?mint:mute);
  }
 }
 c.box(231,28,2,80,edge,1);
 c.box(231,28+top*80/items,2,320/items,mint,1);
 if(s.page==Grooves)foot(c,s,"V = Preview   Enter = Apply   Esc = Back");
 else if(s.page==ProjectsMenu){
  const char* name=*s.song.name?s.song.name:"Untitled";
  snprintf(status,sizeof status,"%s%s",name,s.changed?"   (edited)":"");
  c.text(120,124,status,ui::Mini,peach,230,1);
 }else if(levels)foot(c,s,"Up/Down = Select   Left/Right = Adjust   Esc = Back");
 else foot(c,s,"Up/Down = Select    Enter = Choose    Esc = Back");
}
void dialog(Scene& c,const State& s,uint32_t t){
 const bool writing=s.page==Writing,naming=s.page==Name;
 const char* title="";const char* line="";
 if(writing)title=s.action==Load?"Opening project":"Saving project";
 else if(naming)title="Name this project";
 else if(s.action==ClearBeat){title="Clear all drums?";line="Every bar in this loop";}
 else if(s.action==Clear){title="Clear this track?";line=presets[s.song.channels[s.track].sound].name;}
 else if(s.action==Overwrite){title="Replace project?";line=s.library[s.pick];}
 else{title="Discard changes?";line=s.action==Load?s.library[s.pick]:"Start a new project";}
 int y=42+entrance(s,t,5);
 c.surface(7,18,226,90,13,base,deep,edge);
 c.text(120,y,title,ui::Bold,ink,210,1);
 if(naming){
  c.surface(18,y+14,204,31,7,ground,shade,dot);
  c.text(27,y+30,s.title,ui::Nav,ink,184);
  c.box(27+ui::width(s.title,ui::Nav),y+24,1,13,mint);
  foot(c,s,"Enter = Pick slot    Esc = Cancel");
 }else if(writing){
  c.arc(120,y+31,11,2,0,360,edge);
  c.arc(120,y+31,11,2,(t/3)%360,110,mint);
 }else{
  c.text(120,y+29,line,ui::Nav,peach,200,1);
  foot(c,s,"Enter = Confirm    Esc = Cancel");
 }
}
void preview(Scene& c,const State& s,uint32_t t){
 using namespace loops;
 auto& a=s.preview;
 if(a.asking){
  const char* question=a.scope==FullLoop?"Replace entire loop?":a.scope==KeyTrack?"Replace track notes?":
                       a.scope==AllDrums?"Replace drum loop?":"Replace drum bar?";
  char detail[40];
  if(a.scope==FullLoop)strcpy(detail,"All tracks and drum bars");
  else if(a.scope==KeyTrack)snprintf(detail,sizeof detail,"Track %d   /   %s",1+s.track,presets[s.undo.channels[s.track].sound].name);
  else if(a.scope==AllDrums)strcpy(detail,"All drum bars in this loop");
  else snprintf(detail,sizeof detail,"Bar %d only",s.barslot+1);
  int slide=entrance(s,t,5);
  c.surface(7,18+slide,226,88,13,base,deep,edge);
  c.text(120,46+slide,question,ui::Bold,ink,212,1);
  c.text(120,74+slide,detail,ui::Nav,peach,212,1);
  foot(c,s,a.saveToo?"Enter = Apply & save   Esc = Back":"Enter = Replace   Esc = Back");
  return;
 }
 const auto& r=a.draft;
 char header[26];
 if(a.valid){
  if(s.playing){
   c.dot(12,11,3,mint);
   snprintf(header,sizeof header,"%d/%d    %d BPM",s.bar()+1,s.song.bars,s.song.bpm);
  }else{
   c.box(9,7,2,8,peach);c.box(13,7,2,8,peach);
   snprintf(header,sizeof header,"Paused    %d BPM",s.song.bpm);
  }
 }else{
  c.dot(12,11,3,rose);strcpy(header,"Note limit");
 }
 c.text(22,11,"Presets",ui::Bold,ink,69);
 int index=0,count=0;
 switch(field(a.scope,s.cursor)){
  case Target:index=a.scope;count=4;break;
  case Style:index=r.style;count=Styles;break;
  case Phrase:index=r.phrase;count=Phrases;break;
  case Sound:index=r.sound;count=Presets;break;
  case Harmony:index=r.route;count=Routes;break;
  case Beat:index=r.beat;count=Beats;break;
  case Detail:index=r.fill;count=Details;break;
  case Kit:index=r.kit;count=5;break;
  default:break;
 }
 if(count){
  char selection[13];snprintf(selection,sizeof selection,"%d / %d",index+1,count);
  c.text(103,11,selection,ui::Mini,mint,47,1);
 }
 c.text(232,11,header,ui::Mini,a.valid?sub:rose,104,2);
 playLine(c,s,22);
 int items=fields(a.scope);
 int first=limit(s.cursor-1,0,std::max(0,items-4));
 for(int row=0;row<4&&first+row<items;row++){
  int id=first+row,y=37+22*row;
  bool active=id==s.cursor;
  if(active)c.surface(6,y-10,219,21,7,rgb(0x204547),rgb(0x173739),rgb(0x29625d));
  Field part=field(a.scope,id);
  char value[34];
  const char* text=value;
  switch(part){
   case Target:
    if(a.scope==FullLoop)text="Full loop";
    else if(a.scope==KeyTrack)snprintf(value,sizeof value,"Keys   Track %d",s.track+1);
    else if(a.scope==AllDrums)text="All drums";
    else snprintf(value,sizeof value,"Drums   Bar %d",1+s.barslot);
    break;
   case Style:text=styles[r.style].name;break;
   case Phrase:text=phrases[r.phrase].name;break;
   case Sound:text=presets[r.sound].name;break;
   case Beat:text=grooves[r.beat].name;break;
   case Detail:text=loops::detail[r.fill];break;
   case Kit:text=kits[r.kit];break;
   case Speed:snprintf(value,sizeof value,"%d BPM",r.bpm);break;
   case Span:snprintf(value,sizeof value,"%d %s",r.bars,r.bars==1?"bar":"bars");break;
   case Swing:snprintf(value,sizeof value,"%d%%",r.swing);break;
   case Transpose:snprintf(value,sizeof value,"%s %s",spelling(r,tonic(r,0)),minor(routes[r.route][0])?"minor":"major");break;
   case Harmony:{
    int n=0;
    for(int i=0;i<std::min(int(s.song.bars),4);i++){
     n+=snprintf(value+n,sizeof value-n,"%s%s%s",i?"  ":"",spelling(r,tonic(r,i)),minor(routes[r.route][i])?"m":"");
    }
   }break;
  }
  auto hue=active?mint:ink;
  c.text(14,y,labels[part],ui::Nav,active?mint:sub,81);
  int shift=active?s.slide*entrance(s,t,2):0;
  c.text(157,y+shift,text,ui::width(text,ui::Nav)>102?ui::Mini:ui::Nav,hue,104,1);
  if(active){
   c.line(102,y-3,99,y,mint);c.line(99,y,102,y+3,mint);
   c.line(214,y-3,217,y,mint);c.line(217,y,214,y+3,mint);
  }
 }
 if(items>4){
  c.box(231,28,2,84,edge,1);
  c.box(231,28+first*84/items,2,336/items,mint,1);
 }
 if(items==3)c.text(120,103,"Other bars stay unchanged",ui::Mini,mute,212,1);
 foot(c,s,"V = Shuffle    Enter = Keep    Esc = Cancel");
}
void guide(Scene& c,const State& s){
 constexpr const char* pages[HelpCount][5]={
  {"Play keys","A to L play the white keys.","Use the letters on black keys.","Left / right changes octave.","Up / down changes sound."},
  {"Try presets","V opens a live preview.","Up / down selects a setting.","Left / right changes the sound.","V shuffles. Space pauses."},
  {"Keep a loop","Apply to picks keys, drums,","one drum bar or a full loop.","Enter keeps it. Esc cancels.","Z undoes the change."},
  {"Shuffle again","V tries another combination.","Z goes back one shuffle.","X brings it back.","Your project stays untouched."},
  {"Play drums","Tab switches keys and drums.","A to L play the kit.","W to P play louder accents.","Use the arrows to switch kits."},
  {"Record a loop","9 sets tempo and loop length.","Press 0 and count four clicks.","Play a take. It loops back.","Space starts or stops playback."},
  {"Layer tracks","1 to 4 select a keys track.","Record over the loop to add","more notes or drums.","Z undoes. X redoes."},
  {"Edit a beat","B opens the beat editor.","Arrows move. A toggles a hit.","S adds an accent.","Q / E changes bar. D copies."},
  {"Timing","Quantize snaps new notes to","the beat as you record.","Swing delays every other 16th.","50% gives straight timing."},
  {"Projects","Ctrl+S saves your project.","Use Projects to open or copy.","8 bars, 256 notes, 12 projects.","Save before a restart."}
 };
 char count[16];snprintf(count,sizeof count,"%d / %d",1+s.cursor,HelpCount);
 auto page=pages[s.cursor];
 c.text(11,14,page[0],ui::Bold,mint,160);
 c.text(229,14,count,ui::Mini,sub,55,2);
 c.box(10,27,220,1,edge);
 for(int i=1;i<=4;i++)c.text(11,24+19*i,page[i],ui::Nav,ink,220);
 foot(c,s,"Left/Right = Page    Esc = Back");
}
}
void present(ui::Scene& c,const State& s,uint32_t t){
 c.bg=panel::ground;c.hasStatus=false;c.round=false;
 switch(s.page){
 case Keys:panel::keyboard(c,s,t);break;
 case Drums:panel::drums(c,s,t);break;
 case Pattern:panel::editor(c,s,t);break;
 case Name:case Writing:case Confirm:panel::dialog(c,s,t);break;
 case Help:panel::guide(c,s);break;
 case LoopPreview:panel::preview(c,s,t);break;
 default:panel::list(c,s,t);break;
 }
}
