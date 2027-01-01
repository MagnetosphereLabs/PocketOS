namespace music {
namespace library=::pmusic::lib;
enum View:uint8_t { Library, Songs, Lists, Player, Transport, Choices, Pick, Edit, Confirm, USB, Result };
struct ViewState {
 library::State data{};
 View view=Library, origin=Library, picker=Songs;
 int selected=0, list=0, track=0, first=0, choice=0;
 int destination=0,total=0, from=0, direction=1, rename=0, removeList=0;
 uint32_t id=0, entered=0, moved=0, checked=0, refreshed=0, changedAt=0, volumeAt=0;
 uint64_t lastByte=0;
 uint32_t lastFile=0, submitted=0, noteAt=0;
 int requestedNames=-1, jump=0;
 uint32_t digitAt=0;
 char input[33]{},note[60]{},target[65]{};
 bool connected=false,requested=false,alpha=false,adding=false,waiting=false,hadTransfer=false,retryVisible=false,usbDetected=false;
 uint8_t meter=0,drawnStep=0;
};
static native04::Block<ViewState> block(native04::Music);
static ViewState* uiState=nullptr;
static std::atomic<bool> output{false};
bool ready(){return output.load();}
bool pin(){return block.ready();}
void park(){block.park();}
bool active(){return uiState&&uiState->data.playing;}
bool exclusive(){return uiState&&uiState->view==USB;}
bool text(){return uiState&&uiState->view==Edit;}
bool moving(){
 if(!uiState||blank||!profile.full||access50::active())return false;
 auto& s=*uiState;

 if(s.data.playing)return now-s.refreshed>=33&&
   ((now-s.entered<225&&s.refreshed-s.entered<175)||
    (now-s.moved<175&&s.refreshed-s.moved<125));
 return now-s.entered<185||now-s.moved<130;
}
constexpr unsigned MeterMs=300;
static uint8_t progressStep(const library::State& d){
 const uint32_t end=d.current.duration;
 return end?uint8_t(212ULL*std::min(end,d.position)/end):0;
}
static int titleShift(int excess,uint32_t age){
 const unsigned leg=excess*39+1100,phase=age%(leg*2);
 return std::clamp((int(phase<leg?phase:2*leg-phase)-550)/39,0,excess);
}
static void note(const char* text){
 auto& s=*uiState;
 snprintf(s.note,sizeof s.note,"%s",text);s.noteAt=now;dirty=true;
}
static bool sent(bool ok){
 if(!ok)note("Please try again");
 else {uiState->checked=now-200;dirty=true;}
 return ok;
}

static const char* labelFor(int number){
 auto& d=uiState->data;
 if(!number)return "+ New playlist";
 const int row=number-1-d.listFirst;
 return number<=d.listCount&&row>=0&&row<library::Rows?d.lists[row]:nullptr;
}
static void requestNames(){
 auto& s=*uiState;
 if(s.view!=Lists&&s.view!=Pick)return;
 if(s.selected>s.data.listCount)return;
 const int first=std::clamp(s.selected-1-library::Rows/2,0,std::max(0,s.data.listCount-library::Rows));
 if(s.requestedNames==first)return;
 if(s.requestedNames<0&&labelFor(s.selected)&&(!s.data.listFirst||s.selected>0))return;
 if(library::names(first)){s.requestedNames=first;s.checked=now-200;}
}
static void show(View v,int index=0,bool reverse=false){
 auto& s=*uiState;
 s.view=v;s.selected=s.from=index;s.entered=s.moved=now;s.direction=reverse?-1:1;
 s.jump=0;s.note[0]=0;dirty=true;requestNames();
}
void open(){
 if(!pin())return;
 auto& s=*block.get();uiState=&s;
 s.data={};s.connected=library::open();s.requested=false;
 s.view=Library;s.selected=s.from=0;s.moved=s.entered=now;s.checked=now-250;
 s.destination=s.total=s.first=s.list=s.track=0;s.waiting=false;s.note[0]=0;s.requestedNames=-1;
 s.data.loading=true;
 native04::pressure(64*1024);
}
void close(){
 output.store(false);
 if(uiState&&uiState->connected)library::close();
 uiState=nullptr;
}
static bool pageTo(int list,int index,bool alpha){
 auto& s=*uiState;
 int top=std::max(0,index-2);
 if(!sent(library::page(list,top,alpha)))return false;
 s.track=index;s.list=list;s.first=top;s.alpha=alpha;s.waiting=true;s.submitted=now;
 return true;
}
static void tracks(int list,int row=0,bool reverse=false){
 auto& s=*uiState;
 if(pageTo(list,row,s.alpha))show(Songs,row,reverse);
}
static void homeView(int row){
 auto& s=*uiState;
 if(s.data.list||s.list)pageTo(0,0,s.alpha);
 show(Library,row,true);
}
static const library::Row* song(){
 auto& s=*uiState;const auto& d=s.data;
 int row=s.track-d.first;
 return !s.waiting&&!d.loading&&d.list==s.list&&row>=0&&row<library::Rows&&
     s.track<d.count&&d.rows[row].id?&d.rows[row]:nullptr;
}
static void start(uint32_t id,bool shuffle){
 auto& s=*uiState;
 native04::pressure(64*1024);
 if(sent(library::play(id,s.list,s.alpha,shuffle))){
  s.origin=Songs;show(Player);
 }
}
static void toggle(){
 auto& s=*uiState;
 if(s.data.playing){sent(library::pause());return;}
 if(s.data.current.id){native04::pressure(64*1024);sent(library::resume());}
}
static void connect(){
 auto& s=*uiState;
 if(!sent(library::connect()))return;
 output.store(false);s.hadTransfer=false;s.changedAt=now;s.lastByte=s.lastFile=0;
 show(USB);
}

static bool stalled(){return uiState->data.usb!=2&&now-uiState->changedAt>=60000;}
void tick(){
 if(!uiState){open();return;}
 auto& s=*uiState;auto& d=s.data;
 if(!s.connected){
  if(now-s.checked>=200){s.checked=now;s.connected=library::open();}
  return;
 }
 if(now-s.checked>=((s.waiting||s.requestedNames>=0)?16:exclusive()?100:d.playing?55:85)){
  s.checked=now;
  int was=d.usb,prog=d.progress,count=d.count,lists=d.listCount,mode=d.repeat+3*d.shuffle;
  auto id=d.current.id,sec=d.position/1000;
  int listFirst=d.listFirst,songFirst=d.first;
  bool load=d.loading,playing=d.playing;
  char previous[sizeof d.status];memcpy(previous,d.status,sizeof previous);
  const auto step=d.step;
  const bool oldHost=d.hostReady,oldRx=d.receiving;
  if(library::snapshot(d)){
   if(d.usb==3&&!exclusive()){s.changedAt=now;show(USB);}
   if(!d.list&&!d.loading)s.total=d.count;
   if(s.waiting&&!d.loading&&!d.pending&&d.list==s.list&&d.alpha==s.alpha&&
      (s.track>=d.count||(d.first<=s.track&&d.first+library::Rows>s.track))){
    s.waiting=false;s.first=d.first;dirty=true;
   }
   if(s.waiting&&now-s.submitted>4000&&!d.loading&&!d.pending){
    s.waiting=false;s.alpha=d.alpha;s.list=d.list;s.first=s.track=s.selected=d.first;dirty=true;
   }

   if(now-s.moved<130&&s.from!=s.selected){
    if(s.view==Songs&&songFirst!=d.first)s.from=d.first+std::clamp(s.from-songFirst,0,library::Rows-1);
    if((s.view==Lists||s.view==Pick)&&listFirst!=d.listFirst)
     s.from=d.listFirst+std::clamp(s.from-listFirst,1,library::Rows);
   }
   if(s.view==Songs&&!s.waiting&&!d.loading&&s.track>=d.count)
    s.track=s.selected=std::max(0,d.count-1);
   if(listFirst!=d.listFirst||s.requestedNames==d.listFirst)dirty=true;
   if(!d.pending&&(s.requestedNames==d.listFirst||s.requestedNames>std::max(0,d.listCount-library::Rows)))
    s.requestedNames=-1;
   if(s.view==Lists||s.view==Pick){
    if(!d.pending)s.selected=std::min(s.selected,d.listCount);
    requestNames();
   }
   if(exclusive()){
    lastKey=now;
    const bool ready=d.usb==2&&library::canRetry();
    const bool detected=ready&&!d.hostReady&&!d.received&&usbRecognized();
    if(ready!=s.retryVisible||detected!=s.usbDetected){s.retryVisible=ready;s.usbDetected=detected;dirty=true;}
    if(d.usb||d.loading)s.hadTransfer=true;
    if(step!=d.step||oldRx!=d.receiving||oldHost!=d.hostReady||was!=d.usb||prog!=d.progress||s.lastByte!=d.received||s.lastFile!=unsigned(d.added+d.skipped)){
     s.changedAt=now;s.lastByte=d.received;s.lastFile=d.added+d.skipped;dirty=true;
    }
    if(d.usb==4||(!d.usb&&!d.loading&&(s.hadTransfer||now-s.entered>1200)))show(Result);
   }else if(s.view!=Result&&d.status[0]&&strcmp(previous,d.status))note(d.status);
   const bool visiblePlayer=s.view==Player&&!blank&&!access50::active();
   if(mode!=d.repeat+3*d.shuffle||load!=d.loading||playing!=d.playing||count!=d.count||lists!=d.listCount||id!=d.current.id||
      (visiblePlayer&&sec!=d.position/1000))dirty=true;
   if(s.view==Player&&id!=d.current.id)s.entered=now;

   if(!dirty&&visiblePlayer&&d.playing&&profile.full&&now-s.refreshed>=100){
    if(now/MeterMs!=s.refreshed/MeterMs){

     if(progressStep(d)==s.drawnStep)s.meter=(s.meter+1)%5;
     dirty=true;
    }
    else{
     const int excess=width(d.current.title,profile.face?RoundBold:Bold)-156;
     if(excess>0&&titleShift(excess,now-s.entered)!=titleShift(excess,s.refreshed-s.entered))dirty=true;
    }
   }
  }
 }
 if(s.volumeAt&&now-s.volumeAt>=1500){s.volumeAt=0;if(s.view==Player)dirty=true;}
 if(s.note[0]&&now-s.noteAt>=2600){s.note[0]=0;dirty=true;}

 const bool interrupted=audio::alarming()||planner::ringing()||comm50::overlay()||
                        comm50::exclusive()||voice50::active()||M5.Mic.isRunning();
 if(interrupted||!d.playing||exclusive()){
  output.store(false);
  if(interrupted&&d.playing&&!s.requested)s.requested=library::pause();
  if(!d.playing)s.requested=false;
  return;
 }
 s.requested=false;
 if(!audio::powered||!M5.Speaker.isRunning()||audio::ramp.busy()){
  output.store(false);
  if(!audio::ramp.busy()){audio::prepare();audio::ramp.begin(audio::prime(true));}
  return;
 }
 if(!output.load()){
  M5.Speaker.setChannelVolume(library::PlaybackChannel,profile.volume*255/100);
  output.store(true);
 }
}
static void edit(int list,bool adding){
 auto& s=*uiState;s.rename=list;s.adding=adding;
 snprintf(s.input,sizeof s.input,"%s",list?s.data.listName:"");show(Edit);
}
static void choose(int i){
 auto& s=*uiState;
 s.from=s.selected;s.moved=now;s.selected=i;dirty=true;requestNames();
}
static int rows(){
 auto& s=*uiState;
 switch(s.view){
 case Library:return 4;
 case Lists:case Pick:return s.data.listCount+1;
 case Songs:return s.waiting&&(s.data.list!=s.list||s.data.alpha!=s.alpha)?0:s.data.count;
 case Choices:return s.list?(s.alpha?7:9):4;
 case Transport:return 5;
 default:return 0;
 }
}
static void focusRow(int i){
 auto& s=*uiState;
 if(s.view==Songs){
  if(s.waiting||i<s.data.first||i>=s.data.first+library::Rows){
   if(!pageTo(s.list,i,s.alpha))return;
  }else s.track=i;
 }
 choose(i);
}
static void scroll(int delta){
 auto& s=*uiState;
 int n=rows();if(!n)return;
 const int64_t next=int64_t(s.selected)+delta;
 focusRow(int(std::abs(delta)==1?(next+n)%n:std::clamp<int64_t>(next,0,n-1)));
}
bool back(){
 if(!uiState)return false;
 auto& s=*uiState;
 switch(s.view){
  case Library:return false;
  case Player:if(s.origin==Songs)show(Songs,s.track,true);else homeView(2);break;
  case Lists:homeView(1);break;
  case Songs:
   if(s.destination){
    int to=s.destination;
    if(pageTo(to,0,s.alpha)){s.destination=0;show(Songs,0,true);}
   }else if(s.list)show(Lists,s.list,true);
   else homeView(0);
   break;
  case Transport:show(Player,0,true);break;
  case Choices:show(Songs,s.track,true);break;
  case Edit:show(s.adding?Pick:s.rename?Choices:Lists,s.rename?4:0,true);break;
  case Pick:show(s.picker,s.picker==Transport?4:2,true);break;
  case Confirm:show(Choices,s.choice,true);break;
  case USB:if(stalled())library::cancel();break;
  case Result:if(s.data.usb==4)library::cancel();homeView(0);break;
 }
 return true;
}
static void volume(int direction){
 profile.volume=uint8_t(std::clamp(int(profile.volume)+5*direction,0,100));
 adaptive912::manual(1);modified();M5.Speaker.setChannelVolume(library::PlaybackChannel,profile.volume*255/100);
 uiState->volumeAt=now;dirty=true;
}
static void addTo(View parent,uint32_t id){
 if(!id){note("Choose a song first");return;}
 auto& s=*uiState;s.picker=parent;s.id=id;show(Pick);
}
static void ask(bool entire){
 auto& s=*uiState;auto* r=song();if(!entire&&!r)return;
 s.removeList=entire?s.list:0;
 s.id=entire?0:r->id;s.choice=s.selected;
 snprintf(s.target,sizeof s.target,"%s",entire?s.data.listName:r->title);show(Confirm);
}
static void addSongs(){
 auto& s=*uiState;
 int destination=s.list;
 if(destination&&pageTo(0,0,s.alpha)){s.destination=destination;show(Songs);}
}
static void options(){
 auto& s=*uiState;auto& d=s.data;const auto* r=song();
 switch(s.selected){
 case 0:if(r)start(0,true);break;
 case 1:if(pageTo(s.list,0,!s.alpha))show(Songs);break;
 case 2:if(r)addTo(Choices,r->id);break;
 case 3:ask(false);break;
 case 4:edit(s.list,false);break;
 case 5:ask(true);break;
 case 6:addSongs();break;
 case 7:case 8:{
  int by=s.selected==7?-1:1;
  if(r&&s.track+by>=0&&s.track+by<s.data.count&&sent(library::move(s.list,r->id,by))){
   s.track+=by;if(s.track<d.first||s.track>=d.first+library::Rows)pageTo(s.list,s.track,false);show(Songs,s.track,true);
  }
  break;
 }
 }
}
static void transport(int i){
 auto& s=*uiState;auto& d=s.data;
 if(i==4){addTo(Transport,d.current.id);return;}
 if(i==0)sent(library::shuffle(!d.shuffle));
 if(i==1)sent(library::repeat((d.repeat+1)%3));
 if(i==2||i==3){
  uint32_t t=i==2?(d.position>10000?d.position-10000:0):std::min(d.current.duration,d.position+10000);
  if(sent(library::seek(t)))show(Player,0,true);
 }
}
void key(int k){
 using namespace PShell;
 if(!uiState)return;
 auto& s=*uiState;auto& d=s.data;
 const int ch=k>='A'&&k<='Z'?k+32:k;
 const bool enter=k==Enter||k==RIGHT;
 if(exclusive()){
  if(ch=='e'&&d.usb==2&&!d.receiving){s.note[0]=0;library::eject();}
  if(ch=='r'&&d.usb==2&&library::canRetry()&&library::retry()){
   s.checked=now-200;s.changedAt=now;note("Reconnecting USB");
  }
  if(stalled()&&(k==Escape||ch=='x'))library::cancel();
  return;
 }
 if(s.view==Result){if(enter)back();return;}
 if(!s.connected||d.loading)return;

 if(s.view==Lists||s.view==Pick||s.view==Songs){
  int last=rows()-(s.view!=Songs);
  if(k>='0'&&k<='9'&&last>0){
   int64_t next=(now-s.digitAt<1400?int64_t(s.jump)*10:0)+k-'0';
   s.jump=next>last?k-'0':int(next);s.digitAt=now;
   if(s.jump<=last)focusRow(std::max(0,s.jump-int(s.view==Songs)));
   return;
  }
  s.jump=0;
  if(k==UP||k==DOWN||k==PGUP||k==PGDN){scroll(k==UP?-1:k==DOWN?1:k==PGUP?-5:5);return;}
 }
 if(s.waiting)return;
 if(s.view==Edit){
  int n=strlen(s.input);
  if(k==Enter){
   while(n&&s.input[n-1]==' ')s.input[--n]=0;
   if(!n){note("Enter a playlist name");return;}
   if(sent(s.rename?library::rename(s.rename,s.input):library::create(s.input))){
    if(s.rename)show(Songs,s.track,true);
    else show(s.adding?Pick:Lists,d.listCount+1,true);
   }
  }else if((k==8||k==DELKEY)&&n)s.input[n-1]=0;
  else if(k>=32&&k<127&&n<32&&(n||k!=' ')){s.input[n]=k;s.input[n+1]=0;}
  return;
 }
 if(s.view==Player){
  if(k==Enter||k==' ')toggle();
  else if(k==LEFT||k==RIGHT)sent(library::skip(k==LEFT?-1:1));
  else if(k==UP||k==DOWN)volume(k==UP?1:-1);
  else if(ch=='m'||k==Tab)show(Transport);
  else if(ch=='s')transport(0);
  else if(ch=='r')transport(1);
  else if(ch=='j'||ch=='l')transport(ch=='j'?2:3);
  return;
 }
 if(k==LEFT){if(!back())pocket::back();return;}
 if(k==UP||k==DOWN||k==PGUP||k==PGDN){scroll(k==UP?-1:k==DOWN?1:k==PGUP?-5:5);return;}
 if(k==' '&&d.current.id){toggle();return;}
 if(s.view==Library){
  if(!enter)return;
  if(s.selected==0)tracks(0);
  else if(s.selected==1)show(Lists);
  else if(s.selected==2){
   if(d.current.id){s.origin=Library;show(Player);}
   else if(s.total){s.origin=Library;if(sent(library::play(0,0,s.alpha,false)))show(Player);}
   else note("Add music with Connect to PC");
  }else connect();
 }else if(s.view==Songs){
  if(s.destination){
   if(enter)if(auto r=song()){
    s.note[0]=0;d.status[0]=0;
    sent(library::add(s.destination,r->id));
   }
   return;
  }
  if(ch=='m'||k==Tab)show(Choices);
  else if(ch=='s'&&d.count)start(0,true);
  else if(ch=='o'){if(pageTo(s.list,0,!s.alpha))choose(0);}
  else if(enter){if(auto r=song())start(r->id,false);else if(!d.count&&s.list)addSongs();}
 }else if(s.view==Lists||s.view==Pick){
  if(!enter||!labelFor(s.selected))return;
  if(!s.selected)edit(0,s.view==Pick);
  else if(s.view==Lists)tracks(s.selected);
  else if(sent(library::add(s.selected,s.id))){
   show(s.picker==Transport?Player:Songs,s.picker==Transport?0:s.track,true);
  }
 }else if(s.view==Choices&&enter)options();
 else if(s.view==Confirm&&k==Enter){
  if(s.removeList){if(sent(library::erase(s.removeList))){s.list=0;show(Lists);}}
  else if(sent(library::remove(s.list,s.id)))show(Songs,s.track,true);
 }else if(s.view==Transport&&enter)transport(s.selected);
}
static void duration(char* buf,size_t n,uint32_t ms){
 unsigned sec=ms/1000;
 snprintf(buf,n,"%u:%02u",sec/60,sec%60);
}
static void fit(int x,int y,const char* str,Face face,Color ink,int w,int align=0){
 char clipped[72];
 if(scene.round){if(face==Body)face=Round;if(face==Bold)face=RoundBold;}
 scene.text(x,y,ellipsize(clipped,str,face,w),face,ink,w,align);
}
static int offset(uint32_t at,int span,int distance){
 if(!profile.full||now-at>=unsigned(span))return 0;
 int t=span-(now-at);
 return distance*t*t/(span*span);
}
static void hint(const char* str){
 auto& s=*uiState;
 if(s.note[0])fit(120,125,s.note,Mini,scene.accent,226,1);
 else scene.keys(120,125,str,scene.fg,scene.muted);
}
static void heading(int x,const char* label,const char* value=nullptr){
 auto& c=scene;
 int w=value?std::min(94,width(value,Mini)):0;
 fit(x+11,12,label,Bold,c.fg,211-w);
 if(w)fit(x+229,12,value,Mini,c.accent,w,2);
}
static const char* repeatLabel(int i){return i==1?"All":i==2?"One":"Off";}
static void bars(int x,int y,Color ink,bool live){
 const unsigned step=uiState->view==Player?uiState->meter:now/150;
 for(int i=0;i<4;i++){
  int h=(live&&profile.full)?2+int((step+i*3)%5):i==1?5:i==3?2:3;
  scene.box(x+i*3,y-h,2,h*2+1,ink,1);
 }
}
static void rowIcon(int i,int x,int y,Color ink){
 auto& c=scene;
 if(i==0){
  c.box(x+3,y-4,2,8,ink);c.box(x+9,y-5,2,8,ink);
  c.line(x+3,y-4,x+10,y-5,ink);c.line(x+3,y-3,x+10,y-4,ink);
  c.dot(x+2,y+4,2,ink);c.dot(x+8,y+3,2,ink);
 }else if(i==1){
  for(int j=-4;j<=4;j+=4){c.box(x,y+j,2,2,ink);c.box(x+4,y+j,8,2,ink,1);}
 }else if(i==2)bars(x,y,ink,uiState->data.playing);
 else{
  c.box(x,y-4,12,8,ink,2);c.box(x+1,y-3,10,6,c.bg,1);
  c.box(x+3,y+5,6,1,ink);
 }
}
static void player(int x){
 auto& s=*uiState;auto& d=s.data;auto& t=d.current;auto& c=scene;
 if(!t.id){heading(x,"Now Playing");fit(120,65,"Choose a song",Bold,c.muted,215,1);hint("Esc = Library");return;}
 bars(x+12,12,c.accent,d.playing);
 c.text(x+31,12,d.playing?"Now Playing":"Paused",Nav,c.fg,103);
 char info[38];
 if(s.volumeAt&&now-s.volumeAt<1500)snprintf(info,sizeof info,"Volume %d%%",int(profile.volume));
 else snprintf(info,sizeof info,"%s%s%s",d.shuffle?"Shuffle":d.playingAlpha?"A-Z":"In order",
      d.repeat?"  /  ":"",d.repeat==1?"Repeat":d.repeat==2?"One":"");
 fit(x+228,12,info,Mini,c.accent,110,2);
 c.surface(x+9,25,54,54,9,mix(c.plate,c.accent,5),c.plate,mix(c.plate,c.accent,6));
 c.icon(x+12,28,53,48);
 if(t.art&&c.n<100)c.ops[c.n++]={int16_t(x+12),28,48,48,uint16_t(t.id>>16),uint16_t(t.id),23,0};

 Face font=c.round?RoundBold:Bold;
 int excess=width(t.title,font)-156;
 if(excess>0&&profile.full&&d.playing){
  int shift=titleShift(excess,now-s.entered);
  const char* first=t.title;
  while(*first&&shift){
   const char* end=first;
   char ch[]={displaytext::next(end),0};
   const int w=width(ch,font);
   if(w>shift)break;
   shift-=w;first=end;
  }
  shift=std::min(shift,9);
  c.text(x+73-shift,34,first,font,c.fg,156+shift);
 }else fit(x+73,34,t.title,font,c.fg,156);
 fit(x+73,53,*t.artist?t.artist:"Unknown artist",Body,c.muted,156);
 const char* formats[]={"Audio","MP3","MP2","MP1","WAV","AIFF","FLAC"};
 fit(x+73,70,*t.album?t.album:formats[t.format<7?t.format:0],Mini,c.accent,156);
 int step=s.drawnStep=progressStep(d);
 c.box(x+14,87,212,3,c.plate,1);c.box(x+14,87,step,3,c.accent,1);
 c.dot(x+14+step,88,3,c.accent);
 duration(info,sizeof info,d.position);c.text(x+12,102,info,Mini,c.muted,57);
 duration(info,sizeof info,t.duration);c.text(x+228,102,info,Mini,c.muted,57,2);
 c.dot(x+120,104,11,c.accent);
 if(d.playing){c.box(x+116,100,3,9,c.focus,1);c.box(x+121,100,3,9,c.focus,1);}
 else for(int i=0;i<8;i++)c.box(x+117+i,100+i/2,1,9-(i/2)*2,c.focus);
 for(int side:{-1,1}){
  int px=x+120+side*31;
  c.box(px+4*side,100,2,9,c.fg,1);
  for(int i=0;i<7;i++)c.box(px+(i-3)*side,100+i/2,1,9-(i/2)*2,c.fg);
 }
 hint("L/R = Skip    Up/Dn = Vol    M = More");
}
static void transfer(){
 auto& s=*uiState;auto& d=s.data;auto& c=scene;char text[64];
 const bool result=s.view==Result,failed=result&&d.usb==4;
 if(result){
  c.arc(120,25,14,2,0,360-offset(s.entered,175,340),failed?c.muted:c.accent);
  if(failed)c.text(120,25,"!",Bold,c.fg,16,1);
  else {c.line(113,25,118,30,c.accent);c.line(118,30,127,20,c.accent);}
  fit(120,56,failed?"Transfer stopped":"Import complete",Bold,c.fg,215,1);
  snprintf(text,sizeof text,"%d added   /   %d skipped",d.added,d.skipped);
  fit(120,78,text,Body,c.accent,220,1);
  if(*d.status)fit(120,99,d.status,Mini,c.muted,225,1);
  hint("Enter = Library");return;
 }
 if(d.usb==3||(!d.usb&&s.hadTransfer)){
  fit(120,22,"Importing music",Bold,c.fg,220,1);
  snprintf(text,sizeof text,"%d added    %d skipped",d.added,d.skipped);
  fit(120,46,text,Body,c.muted,218,1);
  c.box(20,65,200,5,c.plate,2);c.box(20,65,2*std::clamp(d.progress,0,100),5,c.accent,2);
  const char* step=d.step==1?"Reading song information":d.step==2?"Saving album artwork":
                   d.step==3?"Verifying music":d.step==4?"Converting audio":"Updating library";
  fit(120,88,step,Mini,c.accent,218,1);
  hint(stalled()?"X = Stop import":"Keep this app open");return;
 }

 c.box(100,12,40,25,c.accent,4);c.box(102,14,36,21,c.bg,2);
 c.box(111,39,18,2,c.accent,1);bars(115,24,c.accent,false);
 const bool waiting=d.usb==2&&!d.hostReady,copying=d.usb==2&&d.receiving;
 if(waiting&&!copying&&!d.received&&s.retryVisible&&library::canRetry()){
  usbWaitHelp(s.usbDetected);hint("E = Finish    R = Reconnect");return;
 }
 fit(120,56,copying?"Receiving music":waiting?"Waiting for computer":d.usb==2?"Connected to PC":"Preparing drive",Bold,c.fg,224,1);
 fit(120,77,copying?"Keep USB connected":waiting?"Connect a USB data cable":"Copy audio to POCKETMUSIC",Body,c.muted,220,1);
 if(d.received>=1000000000)snprintf(text,sizeof text,"%u.%02u GB received",unsigned(d.received/1000000000),unsigned(d.received/10000000%100));
 else if(d.received)snprintf(text,sizeof text,"%u.%u MB received",unsigned(d.received/1000000),unsigned(d.received/100000%10));
 else strcpy(text,waiting?"POCKETMUSIC":"Ready for audio");
 fit(120,97,text,Mini,c.accent,218,1);
 if(copying)hint("Eject on PC when done");
 else if(d.usb==2&&library::canRetry()){
  fit(120,110,"Eject on PC before finishing",Mini,c.muted,218,1);
  hint("E = Finish    R = Reconnect");
 }else hint(waiting?"E = Finish":d.usb==2?"Eject on PC, then press E":stalled()?"X = Cancel":"Please wait");
}
static void menu(int x){
 auto& s=*uiState;auto& d=s.data;auto& c=scene;
 int n=rows();char value[38]{};
 const char* title="Pocket Music";const char* help="Enter = Open    Esc = Back";
 switch(s.view){
 case Lists:case Pick:
  title=s.view==Pick?"Add to playlist":"Playlists";
  if(d.listCount>=library::Rows){
   snprintf(value,sizeof value,"%d/%d",s.selected,d.listCount);
   help="Type number to jump   Enter = Open";
   if(s.view==Pick)help="Type number to jump   Enter = Add";
  }
  break;
 case Songs:
  title=s.list>0&&s.list==d.list&&d.listName[0]?d.listName:"Songs";
  snprintf(value,sizeof value,"%s  %d/%d",s.alpha?"A-Z":s.list?"Custom":"Added",n?s.track+1:0,n);
  if(width(value,Mini)>94)snprintf(value,sizeof value,"%d/%d",n?s.track+1:0,n);
  if(s.destination){title="Add songs";help="Enter = Add    Esc = Done";}
  else help=n>library::Rows?"0-9 = Jump    O = Sort    M = More":"S = Shuffle    O = Sort    M = More";
  break;
 case Transport:title="Playback";break;
 case Choices:title="Song options";break;
 default:break;
 }
 if(s.view==Library){
  c.icon(x+10,3,53,19);fit(x+36,12,title,Bold,c.fg,160);
  if(d.playing)bars(x+217,12,c.accent,true);
 }else heading(x,title,value);
 if(s.view==Songs&&!n){
  if(s.waiting){fit(120,67,d.alpha!=s.alpha?"Sorting songs...":"Loading songs...",Body,c.muted,208,1);return;}
  c.icon(x+101,30,53,38);fit(x+120,81,s.list?"Empty playlist":"No songs yet",Bold,c.fg,212,1);
  fit(x+120,101,s.list?"Press Enter to choose songs":"Use Connect to PC to add music",Mini,c.muted,225,1);
  hint(s.list?"Enter = Add    M = More":"Esc = Back");return;
 }
 int step=n<=4?22:18;
 int first=s.view==Songs?d.first:std::clamp(s.selected-2,0,std::max(0,n-5));
 if(s.view==Lists||s.view==Pick){
  first=(d.listFirst||(s.selected>=library::Rows-1&&n>library::Rows))?d.listFirst+1:0;
 }
 int y=69-(std::min(n,5)-1)*step/2;

 const int visible=std::clamp(s.selected,first,first+std::min(n,5)-1);
 int travel=offset(s.moved,125,std::clamp(s.from-visible,-2,2)*step);
 int center=y+(visible-first)*step+travel;
 center=std::clamp(center,y,y+(std::min(n,5)-1)*step);
 c.surface(x+7,center-step/2,226,step,step/2,mix(c.plate,c.accent,5),mix(c.plate,c.accent,2),mix(c.plate,c.accent,6));
 for(int k=0;k<5&&first+k<n;k++){
  int i=first+k,cy=y+k*step;
  bool selected=i==visible;
  const char* label="";const char* sub="";char count[38]{};
  int left=x+17;
  if(s.view==Library){
   rowIcon(i,left,cy,selected?c.fg:c.accent);left+=20;
   const char* names[]={"Songs","Playlists","Now Playing","Connect to PC"};label=names[i];
   if(i<2){snprintf(count,sizeof count,"%d",i?d.listCount:s.total);sub=count;}
   else if(i==2)sub=d.current.id?d.current.title:"";
   else sub="USB";
  }else if(s.view==Songs){
   const auto& r=d.rows[k];label=r.title;duration(count,sizeof count,r.duration);sub=count;
   if(r.id==d.current.id){bars(left,cy,c.accent,d.playing);left+=17;}
  }else if(s.view==Lists||s.view==Pick)label=labelFor(i);
  else if(s.view==Choices){
   const char* labels[]={"Shuffle all","Sort songs","Add to playlist",s.list?"Remove from playlist":"Delete song",
    "Rename playlist","Delete playlist","Add songs here","Move song up","Move song down"};
   label=labels[i];if(i==1)sub=s.alpha?"A-Z":s.list?"Custom":"Added";
  }else{
   const char* labels[]={"Shuffle","Repeat","Back 10 seconds","Forward 10 seconds","Add to playlist"};
   label=labels[i];if(i==0)sub=d.shuffle?"On":"Off";if(i==1)sub=repeatLabel(d.repeat);
  }
  int w=std::min(width(sub,Mini),88);
  fit(left,cy,label,selected?Bold:Body,selected?c.fg:mix(c.fg,c.muted,4),x+221-left-(w?w+9:0));
  if(w)fit(x+221,cy,sub,Mini,selected?c.accent:c.muted,w,2);
 }
 if(n>5){int h=std::max(6,86*5/n);c.box(x+236,26+int(int64_t(86-h)*first/(n-5)),2,h,c.accent,1);}
 hint(help);
}
void draw(){
 auto& c=scene;
 if(!uiState||!uiState->connected||(!exclusive()&&uiState->data.loading&&uiState->view!=Result)){
  c.icon(101,33,53,38);fit(120,89,"Opening music...",Body,c.muted,221,1);return;
 }
 auto& s=*uiState;s.refreshed=now;
 int x=offset(s.entered,175,s.direction*20);
 if(exclusive()||s.view==Result){transfer();return;}
 if(s.view==Edit){
  heading(x,s.rename?"Rename playlist":"New playlist");
  c.surface(x+10,44,220,38,11,c.plate,c.plate,mix(c.plate,c.accent,9));
  auto t=fitSuffix(s.input,strlen(s.input),Body,193);
  if(!*s.input)c.text(x+23,63,"Playlist name",Body,c.muted,187);
  else c.text(x+22,63,t.first,Body,c.fg,193);
  c.box(x+20+t.pixels,55,2,16,c.accent,1);
  hint("Enter = Save    Esc = Cancel");return;
 }
 if(s.view==Confirm){
  heading(x,s.removeList?"Delete playlist?":s.list?"Remove song?":"Delete song?");
  fit(x+120,55,s.target,Bold,c.accent,215,1);
  fit(x+120,81,s.removeList||s.list?"Songs stay in your library":"Removes the stored audio file",Body,c.muted,224,1);
  hint("Enter = Confirm    Esc = Cancel");return;
 }
 if(s.view==Player)player(x);else menu(x);
}
}
