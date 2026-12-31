namespace memos {
namespace io=voice50::memoIO;
enum View:uint8_t { Library,Capture,Player,Tools,Chapters,Trim,Rename,Remove };
enum Tool:uint8_t { Speed,Bookmarks,Crop,NameMemo,DeleteMemo };
constexpr int enter=13,tab=9,nBars=43;
struct State {
 io::Live live{};
 io::Request list{};
 io::Item item{};
 uint32_t at=0,from=0,to=0,moveAt=0,levelAt=0,seekAt=0,until=0;
 unsigned speed=4,volume=70,row=0,tool=0,chapter=0;
 View view=Library;
 io::Action cmd=io::List;
 bool waiting=false,sent=false,stream=false,dirtyMarks=false,restart=false,finish=false;
 bool noCard=false,unreadable=false,trimEnd=false;
 uint8_t bars[nBars]{};
 char edit[41]{},note[50]{};
};
static State *state=nullptr;
static bool active(){return state&&state->stream&&io::owns();}
static bool text(){return state&&state->view==Rename&&!state->waiting;}
static void show(State& s,View v){
 s.view=v;s.moveAt=now;s.restart=false;s.until=0;
}
static void note(State& s,const char* line){
 snprintf(s.note,sizeof s.note,"%s",line);s.until=(now+1700u)|1u;
}
static void request(State& s,io::Action cmd){
 s.cmd=cmd;s.waiting=true;s.moveAt=now;
 s.sent=io::submit(cmd,s.item);
}
static void browse(State& s){
 show(s,Library);s.noCard=!voice50::present();s.unreadable=false;s.dirtyMarks=false;
 s.list={};s.row=0;
 if(!s.noCard)request(s,io::List);
}
static void commit(State& s){
 s.dirtyMarks=false;request(s,io::Update);
}
static void open(){
 if(state)return;
 state=new(std::nothrow) State;
 if(!state)return;
 state->volume=profile.volume;
 browse(*state);
 if(!state->noCard)storage::refresh();
}
static void clearWave(State& s){memset(s.bars,0,sizeof s.bars);}
static bool startSound(State& s,bool capture){
 if(!voice50::present()){note(s,"Check the microSD card");return false;}
 if(!capture&&s.at>=s.item.end())s.at=s.item.first;
 s.live.seed=s.item;
 s.live.offset=capture?s.item.frames:s.at;
 s.live.quarters=s.speed;
 if(!io::start(s.live,capture,s.volume)){note(s,"Audio busy - try again");return false;}
 s.stream=true;s.levelAt=now;clearWave(s);
 return true;
}
static void record(State& s){
 if(!s.list.ok||s.list.ceiling==UINT32_MAX)return;
 s.item={};s.item.id=s.list.ceiling+1;s.at=0;
 s.speed=4;s.tool=0;s.dirtyMarks=false;
 const time_t ts=alarms::local(time(nullptr));struct tm tm{};
 if(ts>0&&gmtime_r(&ts,&tm)){
  char clock[9];clocktext::timeLabel(clock,tm.tm_hour,tm.tm_min,profile.clock24);
  snprintf(s.item.label,sizeof s.item.label,"%s %d  %s",
           clocktext::month(tm.tm_mon+1),tm.tm_mday,clock);
 }else snprintf(s.item.label,sizeof s.item.label,"Memo %lu",(unsigned long)s.item.id);
 storage::cancel();
 if(startSound(s,true))show(s,Capture);
}

static void halt(State& s){
 if(!s.stream)return;
 io::stop();
 s.stream=false;s.at=s.live.cursor.load();
 if(s.view==Capture){
  s.item.frames=s.at;
  s.item.revision=s.live.seed.revision;
  memcpy(s.item.salt,s.live.seed.salt,sizeof s.item.salt);
  while(s.item.nmark&&s.item.mark[s.item.nmark-1]>=s.at)--s.item.nmark;
 }
}
static void close(){
 if(!state)return;
 auto& s=*state;
 halt(s);
 if(s.dirtyMarks&&s.item.frames&&!s.waiting)io::submit(io::Update,s.item);
 io::dismiss();storage::cancel();
 delete state;state=nullptr;
}
static void review(State& s,bool save){
 halt(s);
 const bool fault=s.live.fault.load();
 if(!s.item.frames){
  browse(s);note(s,fault?"Check the microSD card":"No audio captured");return;
 }
 if(save||fault||s.item.frames==io::limit){
  show(s,Player);s.at=0;s.list.ceiling=s.item.id;
  note(s,fault?"Recording stopped - check card":"Recording saved");
 }else show(s,Capture);
 if(s.dirtyMarks&&!fault)commit(s);
}
static void toggleMark(State& s){
 const uint32_t at=s.stream?s.live.cursor.load():s.at;
 const uint32_t end=s.view==Capture?at:s.item.end();
 if(!end){note(s,"Waiting for audio");return;}
 auto& i=s.item;
 const uint32_t pos=std::min(end-1,at);
 unsigned j=0;
 while(j<i.nmark&&i.mark[j]+15u<pos)++j;
 if(j<i.nmark&&i.mark[j]<=pos+15u){
  for(unsigned k=j+1;k<i.nmark;++k)i.mark[k-1]=i.mark[k];
  --i.nmark;note(s,"Bookmark removed");
 }else{
  if(i.nmark>=io::marks){note(s,"12 bookmarks saved");return;}
  for(unsigned k=i.nmark;k>j;--k)i.mark[k]=i.mark[k-1];
  i.mark[j]=pos;++i.nmark;note(s,"Bookmark added");
 }
 s.dirtyMarks=true;
 if(!s.stream)commit(s);
}
static void error(State& s){
 show(s,Library);s.unreadable=true;s.waiting=s.sent=false;s.dirtyMarks=false;
 note(s,"Could not read or save memo");
}
static bool finishRequest(State& s){
 if(!s.sent){
  if(io::busy())return false;
  if(!(s.sent=io::submit(s.cmd,s.item)))error(s);
  return true;
 }
 io::Request reply{};
 if(!io::take(reply))return false;
 s.waiting=s.sent=false;s.moveAt=now;
 if(!reply.ok){error(s);return true;}
 if(s.cmd==io::Erase){browse(s);note(s,"Recording deleted");return true;}
 if(s.cmd==io::Update){
  s.item=reply.row[0];
  if(s.list.rows&&s.list.row[s.row].id==s.item.id)s.list.row[s.row]=s.item;
 }else{
  if(!reply.rows&&s.cmd!=io::List){browse(s);return true;}
  s.list=reply;s.row=s.cmd==io::Newer?reply.rows-1:0;
 }
 return true;
}
static bool tick(bool interrupted){
 if(!state)return false;
 auto& s=*state;
 bool update=false;
 if(s.until&&int32_t(now-s.until)>=0){s.until=0;update=true;}
 if(s.waiting)update|=finishRequest(s);
 if(interrupted)s.restart=false;
 if(s.stream&&(interrupted||!io::owns())){
  if(s.view==Capture)review(s,true);
  else{
   halt(s);s.moveAt=now;
   if(s.live.fault.load())note(s,"Playback interrupted");
   if(s.dirtyMarks)commit(s);
  }
  update=true;
 }
 if(s.restart&&!s.waiting&&now-s.seekAt>=180){
  s.restart=false;
  if(s.at<s.item.end())startSound(s,false);
  update=true;
 }
 if(s.stream&&now-s.levelAt>=35){
  s.levelAt=now;
  memmove(s.bars,s.bars+1,nBars-1);
  s.bars[nBars-1]=uint8_t(std::min(100u,unsigned(voice50::level())));
  update=true;
 }
 return update||(profile.full&&(now-s.moveAt<225||s.waiting));
}
static bool back(){
 if(!state)return false;
 auto& s=*state;
 if(s.waiting)return s.cmd==io::Update||s.cmd==io::Erase;
 switch(s.view){
  case Library:return false;
  case Capture:review(s,true);break;
  case Player:
   halt(s);
   if(s.dirtyMarks){commit(s);break;}
   if(s.list.rows&&s.list.row[s.row].id==s.item.id)show(s,Library);
   else browse(s);
   break;
  case Tools:show(s,Player);break;
  case Remove:show(s,s.item.frames?Tools:Library);break;
  default:show(s,Tools);break;
 }
 return true;
}
static uint32_t step(uint32_t x,int delta,uint32_t lo,uint32_t hi){
 return uint32_t(std::clamp(int(x)+delta,int(lo),int(hi)));
}
static void libraryKey(State& s,int k){
 if(!s.list.ok||s.noCard||s.unreadable){
  if(k==enter){browse(s);if(!s.noCard)storage::refresh();}
  return;
 }
 if(k=='n'||k=='N'||(k==enter&&!s.list.rows)){record(s);return;}
 if(!s.list.rows)return;
 auto& item=s.list.row[s.row];
 if(k==enter){
  if(!item.revision){note(s,"Unavailable - check card");return;}
  if(!item.frames){s.item=item;show(s,Remove);return;}
  s.item=item;s.at=item.first;s.speed=4;s.tool=0;clearWave(s);show(s,Player);return;
 }
 if(k==PShell::UP||k==PShell::LEFT){
  if(s.row&&k==PShell::UP)--s.row;
  else if(s.list.above){s.item=s.list.row[0];request(s,io::Newer);}
  else s.row=0;
 }else if(k==PShell::DOWN||k==PShell::RIGHT){
  if(s.row+1<s.list.rows&&k==PShell::DOWN)++s.row;
  else if(s.list.above+s.list.rows<s.list.count){s.item=s.list.row[s.list.rows-1];request(s,io::Older);}
  else s.row=s.list.rows-1;
 }else return;
 s.moveAt=now;
}
static void playKey(State& s,int k){
 if(k=='b'||k=='B'){toggleMark(s);return;}
 if(k==PShell::UP||k==PShell::DOWN){
  s.volume=step(s.volume,k==PShell::UP?5:-5,0,100);
  if(active())voice50::volume(s.volume);
  char b[28];snprintf(b,sizeof b,"Volume  %u%%",s.volume);note(s,b);return;
 }
 if(k!=enter&&k!=' '&&k!=tab&&k!='t'&&k!='T'&&k!=PShell::LEFT&&k!=PShell::RIGHT)return;
 const bool playing=s.stream||s.restart;
 halt(s);s.restart=false;s.moveAt=now;
 if(k==enter||k==' '){
  if(!playing)startSound(s,false);
 }else if(k==tab||k=='t'||k=='T')show(s,Tools);
 else if(k==PShell::LEFT||k==PShell::RIGHT){
  s.at=step(s.at,k==PShell::LEFT?-250:250,s.item.first,s.item.end());
  s.restart=playing;s.seekAt=now;
 }
 if(s.dirtyMarks&&!s.stream)commit(s);
}
static const char* speedText(unsigned n){
 return n==3?"0.75x":n==4?"1x":n==5?"1.25x":n==6?"1.5x":"2x";
}
static void toolKey(State& s,int k){
 if(k==PShell::UP||k==PShell::DOWN){
  s.tool=(s.tool+(k==PShell::UP?4:1))%5;s.moveAt=now;return;
 }
 if(k!=enter&&!(s.tool==Speed&&(k==PShell::LEFT||k==PShell::RIGHT)))return;
 switch(s.tool){
  case Speed:
   if(k==PShell::LEFT)s.speed=s.speed==3?8:s.speed==8?6:s.speed-1;
   else s.speed=s.speed==8?3:s.speed==6?8:s.speed+1;
   s.moveAt=now;break;
  case Bookmarks:
   if(!s.item.nmark){note(s,"Press B during playback");break;}
   s.chapter=0;show(s,Chapters);break;
  case Crop:
   s.from=s.item.first;s.to=s.item.end();s.trimEnd=false;show(s,Trim);break;
  case NameMemo:
   strcpy(s.edit,s.item.label);s.finish=true;show(s,Rename);break;
  case DeleteMemo:show(s,Remove);break;
 }
}
static void key(int k){
 if(!state||state->waiting)return;
 auto& s=*state;
 s.until=0;
 switch(s.view){
  case Library:libraryKey(s,k);break;
  case Capture:
   if(k==enter)review(s,true);
   else if(k==' '){
    if(s.stream)review(s,false);
    else if(startSound(s,true))s.moveAt=now;
   }else if(k=='b'||k=='B')toggleMark(s);
   break;
  case Player:playKey(s,k);break;
  case Tools:toolKey(s,k);break;
  case Chapters:
   if(k==PShell::UP||k==PShell::DOWN){
    s.chapter=(s.chapter+(k==PShell::UP?s.item.nmark-1:1))%s.item.nmark;
    s.moveAt=now;
   }else{
    const auto mark=s.item.mark[s.chapter];
    if(k==enter){
     if(mark<s.item.first||mark>=s.item.end()){note(s,"Outside trim - reset trim");break;}
     s.at=mark;show(s,Player);startSound(s,false);
    }else if(k==8||k=='b'||k=='B'){
     for(unsigned a=s.chapter+1;a<s.item.nmark;++a)s.item.mark[a-1]=s.item.mark[a];
     if(!--s.item.nmark)show(s,Tools);else s.chapter=std::min(s.chapter,unsigned(s.item.nmark-1));
     commit(s);
    }
   }
   break;
  case Trim:
   if(k==PShell::UP||k==PShell::DOWN||k==tab)s.trimEnd=!s.trimEnd;
   else if(k=='r'||k=='R'){s.from=0;s.to=s.item.frames;}
   else if(k==PShell::LEFT||k==PShell::RIGHT||k=='['||k==']'){
    int delta=k==PShell::LEFT?-50:k==PShell::RIGHT?50:k=='['?-1:1;
    if(s.trimEnd)s.to=step(s.to,delta,s.from+1,s.item.frames);
    else s.from=step(s.from,delta,0,s.to-1);
   }else if(k==enter){
    s.item.first=s.from;s.item.last=s.to==s.item.frames?0:s.to;
    s.at=s.from;show(s,Player);commit(s);note(s,"Trim saved");
   }
   s.moveAt=now;break;
  case Rename:{
   auto n=strlen(s.edit);
   if(k==enter){
    while(n&&s.edit[n-1]==' ')s.edit[--n]=0;
    if(!n){note(s,"Enter a name");break;}
    memset(s.item.label,0,sizeof s.item.label);strcpy(s.item.label,s.edit);
    show(s,Player);commit(s);break;
   }
   if(k==8||k==127){if(s.finish)n=0;else if(n)--n;s.edit[n]=0;}
   else if(k>=32&&k<=126){
    if(s.finish)n=0;
    if(n+1<sizeof s.edit){s.edit[n]=char(k);s.edit[n+1]=0;}
   }
   s.finish=false;break;
  }
  case Remove:if(k==enter)request(s,io::Erase);break;
 }
}

static void durationText(char (&b)[18],uint32_t ticks,bool fine=false){
 const unsigned t=ticks/50u;
 if(t>=3600)snprintf(b,sizeof b,"%u:%02u:%02u",t/3600,t/60%60,t%60);
 else if(fine)snprintf(b,sizeof b,"%u:%02u.%02u",t/60,t%60,ticks%50u*2u);
 else snprintf(b,sizeof b,"%u:%02u",t/60,t%60);
}
static int slide(const State& s){
 if(!profile.full||now-s.moveAt>=205)return 0;
 const unsigned left=205u-(now-s.moveAt);
 return int(left*left*10u/42025u);
}
static void title(const char* heading,const char* count){
 auto& c=scene;
 c.text(11,13,heading,Bold,c.fg,172);
 c.text(230,13,count,Mini,c.accent,72,2);
}
static void card(int y,const char* name,const char* value,bool hot,int shift){
 auto& c=scene;
 int x=hot?7+shift:7;
 if(hot){
  c.surface(x,y-13,226-shift,26,9,mix(c.plate,c.accent,4),mix(c.plate,c.accent,1),mix(c.plate,c.accent,9));
  c.box(x+6,y-6,3,12,c.accent,1);
 }else c.box(x,y-13,226,26,mix(c.bg,c.plate,9),9);
 char cut[48];
 const int room=226-x-24-ui::width(value,Mini);
 c.text(x+15,y,ui::ellipsize(cut,name,Body,room),Body,hot?c.fg:c.muted,room);
 c.text(223,y,value,Mini,hot?c.accent:c.muted,95,2);
}
static void tip(const State& s,const char* label){
 auto& c=scene;
 if(s.until)c.text(120,124,s.note,Mini,c.accent,230,1);
 else c.hint(label);
}
static void hero(const char* message,const char* action,int dy){
 auto& c=scene;
 const int y=37+dy;
 c.glow(120,y,mix(c.bg,c.accent,4));
 for(int j=0;j<7;++j){
  const int h=1+int((j*13u+8u)%9u);
  const auto tint=mix(c.bg,c.accent,14-j*2);
  c.box(140+j*6,y-h,3,h*2+1,tint,1);
  c.box(98-j*6,y-h,3,h*2+1,tint,1);
 }
 c.box(113,y-16,15,22,c.accent,7);
 c.box(115,y-10,4,2,c.bg,1);c.box(115,y-6,4,2,c.bg,1);
 c.arc(120,y-1,13,2,90,180,c.accent);
 c.box(119,y+10,3,6,c.accent,1);c.box(112,y+15,17,2,c.accent,1);
 c.text(120,y+34,"Voice Memos",Bold,c.fg,226,1);
 c.text(120,y+53,message,Body,c.muted,232,1);
 c.hint(action);
}
static void drawLibrary(const State& s){
 auto& c=scene;
 const int dy=slide(s);
 if(s.noCard||s.unreadable||!s.list.rows){
  hero(s.noCard?"Insert a microSD card":s.unreadable?"Check your microSD card":"Encrypted on microSD",
       s.noCard||s.unreadable?"Enter = Retry":"Enter = Record",dy);
  if(s.until)c.text(120,108,s.note,Mini,c.accent,231,1);
  return;
 }
 char count[25];snprintf(count,sizeof count,"%lu / %lu",(unsigned long)(s.list.above+s.row+1),(unsigned long)s.list.count);
 title("Voice Memos",count);
 for(unsigned j=0;j<s.list.rows;++j){
  const auto& i=s.list.row[j];char str[18];
  durationText(str,i.end()-i.first);
  card(40+j*29,i.revision?i.label:"Unavailable",i.revision?str:"--",j==s.row,dy);
 }
 tip(s,"Enter = Open    N = Record");
}
static void wave(const State& s,int y,Color col,int height){
 auto& c=scene;
 for(int j=0;j<nBars;++j){
  const int v=s.bars[j];
  const int h=1+height*v/100;
  const auto tint=mix(c.bg,col,(4+std::min(11,j/2))*(v?15:7)/15);
  c.box(14+j*5,y-h,3,h*2+1,tint,1);
 }
}
static int xTick(uint32_t x,uint32_t span){
 return 15+int(x*210u/std::max(1u,span));
}
static void drawProgress(const State& s,uint32_t at){
 auto& c=scene;
 const auto& i=s.item;
 int x=xTick(at-i.first,i.end()-i.first);
 c.box(15,88,211,4,c.plate,2);
 c.box(15,88,x-14,4,c.accent,2);
 for(unsigned j=0;j<i.nmark;++j)if(i.mark[j]>=i.first&&i.mark[j]<i.end()){
  c.box(xTick(i.mark[j]-i.first,i.end()-i.first)-1,84,2,11,c.muted,1);
 }
 c.dot(x,90,4,c.accent);c.dot(x,90,2,c.focus);
}
static void drawPlayer(const State& s){
 auto& c=scene;
 const int dy=slide(s);
 const uint32_t at=s.stream?s.live.cursor.load():s.at;
 char a[18],b[18],cut[48];
 durationText(a,at-s.item.first);durationText(b,s.item.end()-s.item.first);
 c.text(13,15,ui::ellipsize(cut,s.item.label,Bold,165),Bold,c.fg,165);
 c.text(226,15,speedText(s.speed),Body,c.accent,55,2);
 c.surface(9,29+dy,222,51,12,mix(c.plate,c.accent,2),mix(c.bg,c.plate,8),c.plate);
 if(s.stream)wave(s,54+dy,c.accent,19);
 else{
  c.dot(34,54+dy,15,c.accent);
  for(int j=0;j<6;++j)c.box(30+j*2,47+dy+j,2,15-2*j,c.focus);
  c.text(60,54+dy,a,Hero,c.fg,160);
 }
 drawProgress(s,at);
 c.text(14,104,a,Mini,c.muted,72);
 c.text(120,104,"B = Bookmark",Mini,c.muted,92,1);
 c.text(226,104,b,Mini,c.muted,72,2);
 tip(s,s.stream?"Enter = Pause    Tab = Tools":"Enter = Play    Tab = Tools");
}
static void drawCapture(const State& s){
 auto& c=scene;
 const int dy=slide(s);
 const auto hot=rgb(profile.theme==2?0xc72442:0xff607a);
 const auto col=s.stream?hot:c.accent;
 const uint32_t ticks=s.stream?s.live.cursor.load():s.at;
 char a[18],b[32];
 durationText(a,ticks,true);
 const int pulse=profile.full&&s.stream?abs(int(now%1300)-650)/89:3;
 c.dot(18,14,8,mix(c.bg,col,pulse+2));c.dot(18,14,4,col);
 c.text(32,14,s.stream?(ticks?"Recording":"Starting"):"Paused",Bold,c.fg,104);
 const auto sd=storage::usage();
 if(sd.valid&&sd.free/352u<io::limit){
  const auto left=sd.free/352u;
  snprintf(b,sizeof b,"~%lu min left",(unsigned long)((left>ticks?left-ticks:0)/3000));
 }else snprintf(b,sizeof b,"microSD");
 c.text(229,14,b,Mini,c.muted,93,2);
 c.text(120,42+dy,a,Hero,c.fg,210,1);
 wave(s,77,col,15);
 if(s.item.nmark)snprintf(b,sizeof b,"B = Bookmark    %u / 12",s.item.nmark);
 else snprintf(b,sizeof b,"B = Bookmark");
 c.text(120,104,b,Mini,c.muted,211,1);
 tip(s,s.stream?"Space = Pause    Enter = Save":"Space = Resume    Enter = Save");
}
static void drawTrim(const State& s){
 auto& c=scene;
 char a[18],b[18];
 title("Trim recording","R = Reset");
 durationText(a,s.from,true);durationText(b,s.to,true);
 card(42,"Start",a,!s.trimEnd,slide(s));card(71,"End",b,s.trimEnd,slide(s));
 const auto l=xTick(s.from,s.item.frames),r=xTick(s.to,s.item.frames);
 c.box(15,99,211,4,c.plate,2);c.box(l,99,r-l+1,4,c.accent,2);
 c.box(l-2,94,4,14,s.trimEnd?c.muted:c.accent,2);c.box(r-2,94,4,14,s.trimEnd?c.accent:c.muted,2);
 tip(s,"Left/Right = Set    Enter = Save");
}
static void draw(){
 auto& c=scene;
 c.begin(profile.theme,profile.accent,profile.face);
 if(!state){hero("Close and reopen Voice Memos","Esc = Back",0);return;}
 auto& s=*state;
 const int dy=slide(s);
 char b[48];
 if(s.waiting&&(now-s.moveAt>125u||(!s.list.ok&&s.view==Library))){
  c.arc(120,48,19,4,0,360,c.plate);
  c.arc(120,48,19,4,profile.full?int(now/2%360):270,103,c.accent);
  c.text(120,89,s.cmd==io::Erase?"Deleting":s.cmd==io::Update?"Saving":"Opening library",Bold,c.fg,214,1);
  return;
 }
 switch(s.view){
  case Library:drawLibrary(s);break;
  case Capture:drawCapture(s);break;
  case Player:drawPlayer(s);break;
  case Trim:drawTrim(s);break;
  case Tools:case Chapters:{
   const bool options=s.view==Tools;
   const auto index=options?s.tool:s.chapter;
   const unsigned n=options?5:s.item.nmark;
   const unsigned base=n<=3||!index?0:std::min(index-1,n-3);
   snprintf(b,sizeof b,"%u / %u",index+1,n);
   title(options?"Memo tools":"Bookmarks",b);
   for(unsigned j=base;j<std::min(n,base+3);++j){
    int y=40+(j-base)*29;
    if(options){
     static const char* const labels[]={"Playback speed","Bookmarks","Trim","Rename","Delete"};
     snprintf(b,sizeof b,"%u",s.item.nmark);
     card(y,labels[j],j==Speed?speedText(s.speed):j==Bookmarks?b:">",j==index,dy);
    }else{
     char a[18];durationText(a,s.item.mark[j],true);
     snprintf(b,sizeof b,"Bookmark %u",j+1);card(y,b,a,j==index,dy);
    }
   }
   tip(s,options?"Enter = Select    Esc = Back":"Enter = Play    B = Remove");break;
  }
  case Rename:{
   snprintf(b,sizeof b,"%u / 40",unsigned(strlen(s.edit)));title("Rename memo",b);
   const auto tail=ui::fitSuffix(s.edit,int(strlen(s.edit)),Body,193);
   c.surface(10,43+dy,220,40,12,c.plate,mix(c.plate,c.bg,4),c.accent);
   if(s.finish)c.box(19,52+dy,tail.pixels+3,22,c.accent,3);
   else c.box(21+tail.pixels,54+dy,2,18,c.accent,1);
   c.text(21,63+dy,tail.first,Body,s.finish?c.focus:c.fg,200);
   tip(s,"Enter = Save    Esc = Cancel");break;
  }
  case Remove:
   c.text(120,38+dy,"Delete recording?",Bold,c.fg,226,1);
   c.text(120,62+dy,ui::ellipsize(b,s.item.label,Body,211),Body,c.accent,214,1);
   c.text(120,89+dy,"This cannot be undone",Body,c.muted,224,1);
   tip(s,"Esc = Cancel    Enter = Delete");break;
 }
}
}
