namespace loops {
enum Field {Target,Style,Phrase,Sound,Harmony,Transpose,Beat,Detail,Kit,Speed,Span,Swing};
constexpr Field fullPage[]={Target,Style,Phrase,Sound,Harmony,Transpose,Beat,Detail,Kit,Speed,Span,Swing};
constexpr Field keysPage[]={Target,Phrase,Sound,Harmony,Transpose};
constexpr Field drumsPage[]={Target,Beat,Detail,Kit};
constexpr Field barPage[]={Target,Beat,Detail};
constexpr int fields(Scope p){
 return int(p==FullLoop?sizeof fullPage:p==KeyTrack?sizeof keysPage:p==AllDrums?sizeof drumsPage:sizeof barPage)/sizeof(Field);
}
constexpr Field field(Scope p,int row){
 return (p==FullLoop?fullPage:p==KeyTrack?keysPage:p==AllDrums?drumsPage:barPage)[row];
}
constexpr const char* labels[]={"Apply to","Style","Phrase","Sound","Chords","Key","Beat","Drum detail","Kit","Tempo","Loop","Swing"};
constexpr const char* detail[]={"Original","Airy","Offbeat","Backbeat","Hat rolls","Rim taps","Tom fill","Turnaround"};
constexpr int Details=sizeof(detail)/sizeof(*detail);
constexpr uint8_t scale[]={0,2,4,5,7,9,11};

constexpr uint8_t routes[][4]={
 {0,3,5,4},{5,3,0,4},{0,1,3,4},{5,2,3,4},
 {0,2,5,3},{5,4,1,3},{0,5,1,4},{5,1,3,2},
 {0,4,3,4},{5,0,4,3},{0,3,1,4},{5,3,4,2}
};
constexpr int Routes=sizeof(routes)/sizeof(*routes);
constexpr bool minor(int degree){return degree==1||degree==2||degree==5;}
const char* spelling(const Recipe& r,int pitch){

 constexpr const char* flats[]={"C","Db","D","Eb","E","F","Gb","G","Ab","A","Bb","B"};
 switch(r.root){
  case 1:case 3:case 5:case 6:case 8:case 10:return flats[pitch];
  default:return names[pitch];
 }
}
int tonic(const Recipe& r,int bar){return (r.root+scale[routes[r.route][bar%4]])%12;}
int triad(const Recipe& r,int bar,int voice){
 const int degree=routes[r.route][bar%4],index=degree+2*voice;
 return (r.root+scale[index%7])%12;
}

struct PhraseMap {const char* name;char pulses[17];};
constexpr PhraseMap phrases[]={
 {"Open chords",   "C-------C-------"},
 {"Rolling keys",  "0-1-2-3-2-1-2-1-"},
 {"Late accents",  "C-----P---C---P-"},
 {"Up & over",     "0-1-2---3-2-1---"},
 {"Low & high",    "0---P---0---P---"},
 {"Split steps",   "P--1--2-P--2--1-"},
 {"Echo chords",   "C--P----C---P---"},
 {"Slow bloom",    "C---------------"},
 {"Winding",       "0-2-1-2-0-2-1-3-"},
 {"Offbeats",      "--C---C---C---C-"},
 {"Wide arcs",     "0--2--3-4--2--1-"},
 {"Two hands",     "P---2-1-P---3-2-"},
 {"Pulse chords",  "C---C---C---C---"},
 {"Skipping",      "0-12--3-2-10--2-"},
 {"Cascade",       "3-2-1-0-2-1-0---"},
 {"Suspended",     "P-------1---2---"}
};
constexpr int Phrases=sizeof phrases/sizeof(*phrases);
struct StyleMap {
 const char* name;
 uint8_t bpm,swing,kit,root,route;
 uint8_t sounds[3],patterns[3],beats[4];
};
constexpr StyleMap styles[]={
 {"Sunroom",     96,50,0,0,0,{0,1,10},{1,3,4},{0,20,2,26}},
 {"Night train", 89,59,3,5,1,{4,5,9},{5,2,6},{21,6,11,22}},
 {"Warehouse",  123,52,1,0,3,{21,9,20},{9,12,2},{3,23,29,1}},
 {"Moon paper",  74,53,3,7,4,{1,30,12},{11,8,15},{20,28,30,16}},
 {"8-bit sky",  137,50,2,2,5,{24,23,21},{13,1,14},{18,10,7,29}},
 {"Lakeshore",   80,54,0,0,2,{10,12,1},{8,3,10},{20,22,0,28}},
 {"Velvet room",102,58,3,3,6,{4,9,5},{2,4,11},{6,21,4,24}},
 {"Sandstone",   98,54,4,5,9,{10,11,18},{10,5,8},{13,25,12,31}},
 {"Blue hour",   72,50,1,0,7,{25,27,15},{7,0,15},{30,16,27,8}},
 {"Boardwalk",  117,54,0,7,8,{2,3,9},{4,9,5},{2,26,25,1}},
 {"Glass lake",  93,51,1,2,3,{7,12,22},{14,8,3},{30,28,11,20}},
 {"Signal run", 132,50,2,3,11,{23,20,24},{1,13,10},{10,29,18,15}},
 {"Sundown",     83,57,3,7,1,{30,4,1},{6,2,3},{5,20,21,22}},
 {"Desert sun", 109,52,4,2,2,{11,10,2},{5,4,9},{13,12,25,31}},
 {"After dark", 126,51,1,5,9,{5,21,9},{9,5,12},{23,1,3,29}},
 {"Lighthouse",  81,50,0,5,10,{0,15,25},{0,7,15},{27,26,20,16}},
 {"Star ferry", 106,50,2,0,4,{22,7,6},{3,14,8},{18,7,10,27}},
 {"Soft focus",  77,61,3,10,7,{5,30,4},{11,6,0},{28,21,5,6}},
 {"High tide",  152,50,1,2,11,{20,23,21},{10,14,1},{15,24,31,7}},
 {"Ember",      115,53,0,9,5,{2,11,0},{2,12,6},{4,24,2,26}}
};
constexpr int Styles=sizeof styles/sizeof(*styles);
constexpr bool checked(){
 for(auto& s:styles){
  if(s.kit>=5||s.route>=Routes||s.root>=12)return false;
  for(int i:s.beats)if(i>=Beats)return false;
  for(int i:s.patterns)if(i>=Phrases)return false;
  for(int i:s.sounds)if(i>=Presets)return false;
 }
 for(auto& p:phrases)for(int i=0;i<16;i++)
  if(!p.pulses[i])return false;
 return true;
}
static_assert(checked());
void select(Recipe& r,int i){
 auto& a=styles[i];r.style=i;
 r.bpm=a.bpm;r.swing=a.swing;r.kit=a.kit;r.root=a.root;r.route=a.route;
 r.phrase=a.patterns[0];r.sound=a.sounds[0];r.beat=a.beats[0];r.fill=0;
}
int pick(Audition& a,int n){
 auto& x=a.random;
 x^=x<<13;x^=x>>17;x^=x<<5;return int(x%unsigned(n));
}
void shuffle(Audition& a){
 auto& r=a.draft;
 if(a.scope==FullLoop){
  select(r,wrap(r.style+1+pick(a,Styles-1),Styles));
  auto& s=styles[r.style];
  r.phrase=s.patterns[pick(a,3)];r.sound=s.sounds[pick(a,3)];r.beat=s.beats[pick(a,4)];
  r.fill=pick(a,Details);r.route=(r.route+2*pick(a,Routes/2))%Routes;

  r.bpm=r.bpm+pick(a,11)-5;
 }else if(a.scope==KeyTrack){

  int old=r.phrase;
  auto& s=styles[pick(a,Styles)];
  int index=pick(a,3);
  r.phrase=s.patterns[index];
  if(r.phrase==old)r.phrase=s.patterns[(index+1)%3];
  r.sound=s.sounds[pick(a,3)];a.custom=false;
 }else{
  r.beat=wrap(r.beat+1+pick(a,Beats-1),Beats);
  if(a.scope==AllDrums){
   for(auto& s:styles)if(s.beats[0]==r.beat||s.beats[1]==r.beat){r.kit=s.kit;break;}
  }
  r.fill=pick(a,Details);
 }
}
void fitHarmony(Recipe& r,const Song& song,int track){

 int weight[4][12]{};
 bool backing=false;
 for(int i=0;i<song.count;i++){
  const auto& n=song.notes[i];
  if(n.at<song.bars*Bar&&n.part!=track&&!song.channels[n.part].mute)backing=true;
 }
 for(int i=0;i<song.count;i++){
  auto& n=song.notes[i];
  if(n.at>=song.bars*Bar||(backing&&(n.part==track||song.channels[n.part].mute)))continue;
  weight[n.at/Bar%4][n.pitch%12]+=std::min(int(n.len),Bar)*(n.at%Bar==0?2:1)*(n.pitch<54?3:1);
 }
 int best=-1;Recipe test=r;

 for(int i=-1;i<Routes*12;i++){
  if(i>=0){test.root=i%12;test.route=i/12;}
  int score=0;
  for(int b=0;b<4;b++)for(int k=0;k<3;k++)
   score+=weight[b][triad(test,b,k)]*(k==0?5:4);
  if(score>best){r=test;best=score;}
 }
}
void rhythm(Song& song,const Recipe& r,int b,bool single){
 uint16_t mask[Parts];
 memcpy(mask,grooves[r.beat].part,sizeof mask);
 switch(r.fill){
  case 1:mask[6]&=0x5555;mask[7]=mask[3]=0;mask[6]|=0x0101;break;
  case 2:mask[6]|=0x4444;mask[0]|=0x0040;break;
  case 3:mask[2]|=0x1010;mask[6]|=0x1111;break;
  case 4:mask[6]|=0xc0c0;break;
  case 5:mask[3]|=(b%2?0x0820:0x2080);break;
  case 6:case 7:
   if(single||b==song.bars-1||b%4==3){
    mask[4]|=r.fill==6?0x8000:0xc000;
    mask[5]|=r.fill==6?0x2000:0x0800;
    mask[6]&=0x1fff;mask[7]&=0x1fff;
   }break;
 }
 mask[6]&=~mask[7];
 for(int j=0;j<Parts;j++)for(int x=0;x<16;x++){
  bool accent=r.fill&&((x==0&&j==0)||(j==1&&(x==4||x==12)));
  song.beat[j][b*16+x]=(mask[j]&(1<<x))?uint8_t(Snap|(accent?Accent:0)):0;
 }
}
bool keys(Song& song,const Recipe& r,int lane,int b,bool bass){
 int tones[3]={triad(r,b,0),triad(r,b,1),triad(r,b,2)};
 if(tones[0]>tones[1])std::swap(tones[0],tones[1]);
 if(tones[1]>tones[2])std::swap(tones[1],tones[2]);
 if(tones[0]>tones[1])std::swap(tones[0],tones[1]);
 auto point=[&](int step){return step*Step+delayTicks(song,step);};
 auto add=[&](int start,int end,int key,int part){
  if(song.count==Capacity)return false;
  int len=point(end)-point(start);
  song.notes[song.count++]={uint16_t(b*Bar+point(start)),uint16_t(len-std::min(10,len/6)),uint8_t(key),uint8_t(part)};
  return true;
 };
 auto& map=phrases[r.phrase].pulses;
 for(int step=0;step<16;step++){
  char symbol=map[step];if(symbol=='-')continue;
  int next=step+1;
  while(next<16&&map[next]=='-')next++;
  if(symbol=='C'||symbol=='P'){
   if(!add(step,next,60+tones[0],lane)||!add(step,next,60+tones[2],lane))return false;
   if(symbol=='C'&&!add(step,next,60+tones[1],lane))return false;
  }else{
   int k=symbol-'0';
   if(!add(step,next,60+tones[k%3]+12*(k/3),lane))return false;
  }
 }
 if(bass){

  int root=36+tonic(r,b);
  int n=0;
  for(int step=1;step<=16;step++){
   if(step==16||step==8||(!(step%4)&&song.beat[0][16*b+step])){
    int pitch=root;
    if(n==12&&(b&1))pitch+=7;
    if(!add(n,step,pitch,1))return false;
    n=step;
   }
  }
 }
 return true;
}

Song* previousUndo=nullptr;
void forgetPrevious(){
 if(!previousUndo)return;
 auto data=reinterpret_cast<volatile uint8_t*>(previousUndo);
 for(size_t i=0;i<sizeof(Song);i++)data[i]=0;
 delete previousUndo;previousUndo=nullptr;
}
bool occupied(const Song& s,int track,Scope mode,int bar){
 if(mode==FullLoop||mode==KeyTrack)for(int i=0;i<s.count;i++){
  const auto& n=s.notes[i];
  if(mode==FullLoop||(n.part==track&&n.at<s.bars*Bar))return true;
 }
 if(mode==KeyTrack)return false;
 int first=mode==DrumBar?bar*16:0;
 int last=mode==FullLoop?Steps:mode==DrumBar?first+16:s.bars*16;
 for(auto& lane:s.beat)for(int i=first;i<last;i++)if(lane[i])return true;
 return false;
}
bool expand(State& s){
 auto& a=s.preview;auto& r=a.draft;
 auto& song=s.song;
 if(a.scope==FullLoop){
  new(&song)Song{};song.init();
  memcpy(song.name,s.undo.name,sizeof song.name);
  song.quant=s.undo.quant;song.bpm=r.bpm;song.swing=r.swing;song.bars=r.bars;
  song.channels[1].select(r.kit==1?14:13);
  song.channels[1].octave=2;song.channels[1].volume=70;
 }else song=s.undo;
 if(a.scope!=KeyTrack){
  if(a.scope!=DrumBar)song.kit=r.kit;
  if(a.scope==DrumBar)rhythm(song,r,s.barslot,true);
  else for(int b=0;b<song.bars;b++)rhythm(song,r,b,false);
 }
 if(a.scope==KeyTrack||a.scope==FullLoop){
  int lane=a.scope==FullLoop?0:s.track;
  auto& ch=song.channels[lane];
  if(a.scope==FullLoop||!a.custom)ch.select(r.sound);
  if(!ch.volume)ch.volume=86;
  ch.mute=0;ch.octave=4;
  int out=0;
  for(int i=0;i<song.count;i++){
   const auto& n=song.notes[i];
   if(n.part!=lane||n.at>=song.bars*Bar)song.notes[out++]=n;
  }
  song.count=out;
  for(int b=0;b<song.bars;b++)if(!keys(song,r,lane,b,a.scope==FullLoop))return false;
 }
 return true;
}
void audition(State& s,uint32_t t){
 auto& a=s.preview;
 a.tail=s.playing?a.last:0;a.ramp=a.tail?72:0;
 s.halt();
 a.valid=expand(s);
 if(!a.valid){
  s.song=s.undo;s.toast("Track full   Try fewer notes",t);return;
 }
 s.play();
}
void setScope(State& s,Scope next){
 auto& a=s.preview;auto& r=a.draft;auto& original=s.undo;
 if(a.visited){
  a.held[a.scope]=r;
 }
 a.scope=next;a.hasPrevious=a.rewound=false;
 if(a.visited&(1u<<next)){
  r=a.held[next];
  return;
 }
 a.visited|=1u<<next;
 if(next==KeyTrack){
  const auto& ch=original.channels[s.track];
  a.custom=true;r.sound=ch.sound;
  fitHarmony(r,original,s.track);
 }else if(next==AllDrums||next==DrumBar)r.kit=original.kit;
 else select(r,r.style);
}
void adjust(State& s,Field item,int by){
 auto& a=s.preview;auto& r=a.draft;
 switch(item){
  case Target:setScope(s,Scope(wrap(a.scope+by,4)));break;
  case Style:select(r,wrap(r.style+by,Styles));break;
  case Phrase:r.phrase=wrap(r.phrase+by,Phrases);break;
  case Sound:r.sound=wrap(r.sound+by,Presets);a.custom=false;break;
  case Harmony:r.route=wrap(r.route+by,Routes);break;
  case Transpose:r.root=wrap(r.root+by,12);break;
  case Beat:r.beat=wrap(r.beat+by,Beats);break;
  case Detail:r.fill=wrap(r.fill+by,Details);break;
  case Kit:r.kit=wrap(r.kit+by,5);break;
  case Speed:r.bpm=limit(r.bpm+by,30,300);break;
  case Span:r.bars=1+wrap(r.bars-1+by,MaxBars);break;
  case Swing:r.swing=limit(r.swing+by,50,72);break;
 }
}
}
bool soloBar(const State& s){return s.page==LoopPreview&&s.preview.scope==DrumBar;}
void startPreview(State& s,uint32_t t){
 using namespace loops;
 if(s.record)s.punch(false,t);
 if(s.undoable){
  previousUndo=new(std::nothrow)Song(s.undo);
  if(!previousUndo){s.toast("Presets busy   Try again",t);return;}
 }
 auto& a=s.preview;
 a.from=s.page;a.fromRow=s.cursor;a.previousPlay=s.playing;
 a.asking=a.saveToo=false;a.visited=0;
 a.random^=t+0x5293410du;if(!a.random)a.random=1;
 s.undo=s.song;
 a.draft=a.kept;
 auto target=(s.page==Pattern||s.page==Grooves)?DrumBar:s.face==Drums?AllDrums:
             occupied(s.song,s.track,FullLoop,s.barslot)?KeyTrack:FullLoop;
 setScope(s,target);
 if(s.page==Grooves){a.draft.beat=s.cursor;a.draft.fill=0;}
 s.move(LoopPreview,t,1);
 audition(s,t);
}
void cancelPreview(State& s,uint32_t t,bool resume){
 auto& a=s.preview;
 s.halt();s.song=s.undo;
 if(loops::previousUndo){
  s.undo=*loops::previousUndo;
  loops::forgetPrevious();
 }
 a.asking=a.saveToo=false;a.ramp=0;
 s.move(a.from,t,a.fromRow);
 if(resume&&a.previousPlay)s.play();
}
void keepPreview(State& s,uint32_t t){
 auto& a=s.preview;
 loops::forgetPrevious();
 s.undoable=true;s.undone=false;s.undoChanges=s.changed;s.changed=true;
 a.kept=a.draft;
 if(a.scope==FullLoop)s.track=s.barslot=0;
 if(a.scope!=KeyTrack)s.pattern=a.draft.beat;
 if(a.scope==DrumBar||a.scope==AllDrums){
  s.face=Drums;s.move(a.scope==DrumBar?Pattern:Drums,t);
 }else s.move(Keys,t);
 a.asking=false;
 if(a.saveToo){a.saveToo=false;s.save(Save,t);}
 else s.toast("Applied   Z = Undo",t);
}
void previewCommand(State& s,int k,int h,int v,uint32_t t){
 using namespace loops;
 auto& a=s.preview;
 const bool accept=k==13||k=='a'||k==19;
 if(a.asking){
  if(accept){a.saveToo|=k==19;keepPreview(s,t);}
  return;
 }
 if(accept){
  if(!a.valid){s.toast("Track full   Try fewer notes",t);return;}
  a.saveToo=k==19;
  if(occupied(s.undo,s.track,a.scope,s.barslot)||(a.scope==FullLoop&&s.changed)){
   a.asking=true;s.shift(0,t);
  }else keepPreview(s,t);
  return;
 }
 if(k==' '){if(a.valid)s.play();return;}
 if(v){s.cursor=wrap(s.cursor+v,fields(a.scope));s.shift(v,t);return;}
 if(k=='v'){
  a.lastPick=a.draft;a.prevCustom=a.custom;a.rewound=false;a.hasPrevious=true;
  shuffle(a);
 }else if(k=='z'||k=='x'){
  if(!a.hasPrevious||a.rewound!=(k=='x')){
   s.toast(k=='z'?"No earlier shuffle":"No later shuffle",t);return;
  }
  std::swap(a.draft,a.lastPick);std::swap(a.custom,a.prevCustom);
  a.rewound=!a.rewound;
 }
 else if(h){
  Field selected=field(a.scope,s.cursor);
  adjust(s,selected,h);

  if(selected==Speed){s.song.bpm=a.draft.bpm;s.shift(h,t);return;}
 }
 else return;
 s.shift(h,t);audition(s,t);
}
