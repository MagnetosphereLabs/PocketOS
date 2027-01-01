#include <M5Cardputer.h>
#include <Preferences.h>
#include "PersonalSettings.h"
#include <sys/time.h>
#include <esp_system.h>
#include <esp_random.h>
#include <esp_timer.h>
#include <esp_heap_caps.h>
#include <esp_ota_ops.h>
#include <esp_sntp.h>
#include <esp_sleep.h>
#include "SleepClock.h"
#include "ULP.h"
#include "Depletion.h"
#include <esp_wifi.h>
#include <driver/rtc_io.h>
#include <driver/gpio.h>
#include <tusb.h>
#include <soc/usb_dwc_struct.h>
#include <algorithm>
#include <cmath>
#include <ctime>
#include <atomic>
#include "HardwareProfile.h"
#include "AirMeters.h"
#include "Cap914.h"
#include "Mirror914.h"
#include "Net50.h"
#include "Hosts915.h"
#include "Presence67.h"
#include "Vault50.h"
#include "PasswordCore.h"
#include "Voice50.h"
#include "Notes.h"
#include "ContactBook.h"
#include "Planner.h"
#include "Native.h"
#include "MusicLibrary.h"
#include "USBDrive.h"
#include "Applications.h"
#include "PocketScheduler.h"
#include "Miso.h"
#include "Pip.h"
#include "Nimori.h"
#include "Marble.h"
#include "MarbleSound.h"
#include "Studio.h"
#include "Calculator.h"
#include "Tune.h"
#include <driver/i2s.h>
#include "Idle.h"
#include "Arcade.h"
#include "Prism.h"
#include "Flux.h"
#include "Bearing.h"
#include "ClockText.h"
#include "Instruments.h"
#include "DisplayText.h"
#include "Paint.h"
#include "Screen.h"
#include "Calendar.h"
#include "Battery.h"
#include "AdaptiveLevels.h"
#include "Storage.h"
#include "TaskMeter.h"
#include <variant>
#include "KeyBits.h"
#include "Files.h"
#include "Maintenance.h"
#include "FlashUsage.h"
#include "Virtual.h"
#include "Sensors.h"
#include "PShell.h"
#include "PUpdate.h"
#include "Raise.h"
#include "KeyHost.h"
#include "RemoteMotion.h"
#include "IRCatalog.h"
#include "IRSender.h"
#include "Memos.h"
#include "QuickFind.h"
#include "Tastic.h"
#include <mbedtls/base64.h>
#include "MeshChannel914.h"
#include "MeshContacts914.h"
#include "Station.h"
#include "SignalRoom.h"
#include "SignalRaster.h"
#include "SignalDSP.h"
#include <cctype>
#include <new>
#include "UserFiles.h"
#include <esp_netif.h>
#include <lwip/sockets.h>
namespace pocket {
using namespace ui;
enum Page:uint8_t {Welcome,Home,Control,Settings=4,Appearance,Sound,Energy,Network,Networks,Input,Bluetooth,Keyboard,Typing,Pairing,ForgetBLE,ForgetConfirm,Timer,Tally,Notes,Level,Compass,Terminal,Restart,Guest,ResetGuest,Memory,Media,Processes,System,Clock,Receive,Search,Clear,SetLevel,Bricks,Tetroid,Miso,Pip,Utilities,Games,Calendar,Reminders,Contacts,Messages,Phone,Inbox,Transport,Nimori,Marble,MusicStudio,Metronome,Tuner,Calculator,VoiceMemos,SoundLab,Astronomy,Infrared,SignalLab,ExtDisplay,Passwords,PocketMusic,USBDrive,PageCount};
constexpr bool musicPage(Page p){return (p>=MusicStudio&&p<=Tuner)||p==SoundLab;}
constexpr Page homeTiles[]={Settings,Utilities,Games,Messages,Phone,Contacts};
constexpr int homeCount=sizeof(homeTiles)/sizeof(homeTiles[0]);
constexpr int defaultHome=1;
static_assert(homeTiles[defaultHome]==Utilities);
static uint16_t homeReturnMs=0;
bool folder(Page p){return p==Utilities||p==Games;}
bool launcher(Page p){return p==Home||folder(p);}
enum Edit:uint8_t {Name,SSID,Password,Time};
enum SoundEvent{Move,Select,Back,Click,Chime};
struct Clip { const int16_t* data; size_t n; };
#include "Sounds.inc"
#include "Scores.inc"
static_assert(scores[0].n*1000==ui::Scene::introMs*16000,"Keep score and intro in sync");
struct Profile{
 uint32_t seq=0;
 char name[20]={};
 uint8_t bright=50,volume=70,accent=1,theme=1,face=0,full=1,boot=1,nav=1,typing=1,chime=1,timbre=1,timeout=0,clock24=0,design=2;
 int16_t zone=0;
 uint32_t sum=0;
} profile;
static_assert(sizeof(Profile)==44 && offsetof(Profile,zone)==38,"Preserve the 0.1.x settings layout");
personal67::Settings prefs;

struct StartStyle {
 uint8_t bright,volume,accent,theme,face,full,boot,chime,timbre;
};
static bool personalReady=false,resetRequired=false;
bool persistent=false,changed=false,baseReady=false;
bool bootAudioPending=false;
uint32_t changedAt=0;
uint32_t checksum(const Profile& p){uint32_t h=2166136261u;for(size_t i=0;i<offsetof(Profile,sum);i++)h=(h^reinterpret_cast<const uint8_t*>(&p)[i])*16777619u;return h;}

constexpr uint8_t noLift=0x80,dndBit=0x40;
bool quietMode(){return profile.design&dndBit;}
bool liftEnabled(){return pocketboard::adv()&&!(profile.design&noLift);}
void readProfile(){
 if(!persistent)return;
 for(auto key:{"a","b"}){
  Profile p;
  if(prefs.getBytesLength(key)!=sizeof(p)||prefs.getBytes(key,&p,sizeof(p))!=sizeof(p))continue;
  if(p.sum!=checksum(p)||p.seq<profile.seq||!p.bright||p.bright>100||p.volume>100||p.timbre>2||p.timeout>4||p.theme>2||p.accent>5||p.zone>840||p.zone< -720||p.name[19])continue;
  profile=p;
 }
 if((profile.design&~(noLift|dndBit))!=2){
  if(!profile.accent)profile.accent=1;
  if(!profile.theme)profile.theme=1;
  profile.design=2;changed=true;changedAt=millis();
 }
}

static char bootName[sizeof profile.name]{};
static const char* greetingText(const char* text){
 bool visible=false;
 for(size_t i=0;i<sizeof bootName;++i){
  const unsigned char c=text[i];
  if(!c)return visible?text:"";
  if(c<32||c>126)return "";
  visible|=c!=' ';
 }
 return "";
}
static void readBootName(){
 memset(bootName,0,sizeof bootName);
 if(!persistent)return;
 size_t n=prefs.getBytesLength("greet912");
 if(n<2||n>sizeof bootName)return;
 char value[sizeof bootName]{};
 if(prefs.getBytes("greet912",value,n)==n&&!value[n-1]&&
    strlen(value)==n-1&&*greetingText(value))memcpy(bootName,value,n);
}
static void syncBootName(){

 if(!personalReady||!persistent||!profile.seq||bootAudioPending||changed||resetRequired)return;
 const char* text=profile.boot?greetingText(profile.name):"";
 if(!strcmp(text,bootName))return;
 const size_t n=strlen(text)+1;
 if(prefs.putBytes("greet912",text,n)==n)memcpy(bootName,text,n);
}
void load(){
 persistent=prefs.begin("pocket",false,"settings");
 readBootName();
 if(!persistent)return;
 StartStyle x{};
 if(prefs.getBytesLength("boot67")==sizeof x&&prefs.getBytes("boot67",&x,sizeof x)==sizeof x&&
    x.bright&&x.bright<=100&&x.volume<=100&&x.timbre<=2&&x.theme<=2&&x.accent<=5&&
    x.face<2&&x.full<2&&x.boot<2&&x.chime<2){
  profile.bright=x.bright;profile.volume=x.volume;profile.accent=x.accent;profile.theme=x.theme;
  profile.face=x.face;profile.full=x.full;profile.boot=x.boot;profile.chime=x.chime;profile.timbre=x.timbre;
 }
}
void modified(){changed=true;changedAt=millis();}
namespace adaptive912 { static void commit(); static bool pendingSave(); static void beforeOutput(); }
void save(){
 if(!persistent||bootAudioPending||(!changed&&!adaptive912::pendingSave()))return;
 if(!personalReady||!vault50::usable()||resetRequired)return;

 if(!changed){adaptive912::commit();return;}
 Profile p=profile;p.seq++;p.sum=checksum(p);
 if(prefs.putBytes((p.seq&1)?"a":"b",&p,sizeof p)==sizeof p)profile=p;else persistent=false;
 if(persistent){
  StartStyle x{p.bright,p.volume,p.accent,p.theme,p.face,p.full,p.boot,p.chime,p.timbre},prior{};
  if(prefs.getBytes("boot67",&prior,sizeof prior)!=sizeof prior||memcmp(&x,&prior,sizeof x))
   prefs.putBytes("boot67",&x,sizeof x);
 }
 changed=false;
 syncBootName();
 adaptive912::commit();
}
const char* const yes[]={"Off","On"};
const char* const colors[]={"Mint","Sky","Lilac","Apricot","Rose","Honey"};
const char* const themes[]={"Night","Black","Paper"};
const char* const sounds[]={"Glass","Wood","Bloom"};
const char* const timeoutText[]={"30 s","1 min","2 min","5 min","Never"};
uint32_t timeouts[]={30000,60000,120000,300000,0};
#include "Audio.inc"
#include "SpeakerPower.inc"
#include "NimMixer.inc"

static void audioTick(bool allowGameSound=false){
 using namespace audio;
 auto& bus=PocketScheduler::signals;
 static bool released=false;
 if(voice50::active()){
  if(!released){cancelScore();queued=-1;samplePending=false;ramp={};powered=started=false;}
  released=true;return;
 }
 if(released){released=false;powered=started=false;ramp={};}
 if(M5.Mic.isRunning())return;

 if(notice(queued))bus.guard(millis(),80);
 if(ramp.busy()){
  ramp.tick();
  if(ramp.busy())return;
  if(!powered){
   if(alertPending)alarmRetry();
   else{queued=-1;samplePending=false;}
   return;
  }
 }
 if((!powered||!M5.Speaker.isRunning())&&(alertPending||samplePending||queued>=0||(allowGameSound&&(nimAudio::pending()||marbleAudio::pending())))){
  if(alertPending&&bell.failures&&int32_t(millis()-bell.retryAt)<0)return;
  if(levelFor(queued)||alertPending){
   prepare();ramp.begin(prime(alertPending||!profile.volume));
   if(!ramp.busy()){
    if(alertPending)alarmRetry();
    else{queued=-1;samplePending=false;}
   }
   return;
  }
 }
 const int planned=queued;

 if(notice(planned))adaptive912::beforeOutput();
 sendAudio();
 if(started&&notice(planned)&&
    millis()-startTime<minGap)bus.guard(startTime,std::min(1400u,minGap+drainMs));
}
namespace external914 {static void saveOnExit();}
struct Place{Page p;int selected;int top;};
Place page={Welcome,0,0},history[12];
int inspectFrom=0,inspectDirection=0;
int depth=0,vmID=0;
uint32_t now,started,lastKey,lastTransition=0,lastSlide=0,toastAt=0,lastNetwork=0,nextBattery=0;
bool dirty=true,blank=false;
idle::Rise sunrise;
uint32_t displayedDim=0;
bool mediaRequested=false;
void refreshMedia(){
 if(!mediaRequested&&storage::ready()){
  mediaRequested=true;
  pocketfiles::refresh();
  if(storage::mounted())storage::refresh();
 }
}
struct BondRows{keyhost::Device rows[keyhost::maxDevices];};
native04::Block<BondRows> bondLabels(native04::Keyboard);
keyhost::Device *bonds=nullptr;
int bondCount=0;
keyhost::Device toForget{};
float oldRow=0;
char message[42]{},edit[67]{},ssid[33]{};
bool reveal=false;
Edit field=Name;
cell::Gauge fuel;
cell::Warnings lowBattery;
cell::RestCheck restBattery;
bool pendingPowerCue=false;
int battery=-1,mv=0;float shiftFrom=0;int homeIndex=defaultHome;
bool wifiOn=false,linked=false,joining=false,scanning=false;
int strength=0,found=0;uint32_t joinStart=0;
char connected[33]{},ip[17]{};
ui::Scene scene{};
apps::Scheduler background;
apps::Notices notices;
void notify(uint16_t id,const char* text,apps::Priority kind=apps::Priority::Info){
 if(id==apps::Notices::communications)PocketScheduler::focus.arrived(now);
 notices.send(id,kind,text,now);dirty=true;
}
void toast(const char*t){notify(uint16_t(page.p)+1,t);}
#include "Clock.inc"
#include "Compass.inc"
#include "Alarms.inc"
enum TabID{SummaryTab,StorageTab,MemoryTab,TasksTab};
enum StorageID{SummarySheet,InternalSheet,FilesSheet,CardSheet,DetailsSheet,FormatSheet,FactorySheet,StorageCount};
constexpr int MemoryCount=5;

int leavingSheet[TasksTab+1]{};
#include "Processes.inc"
bool showingStorage(){return page.p==System&&page.selected==StorageTab;}
bool showingTasks(){return page.p==System&&page.selected==TasksTab;}
char verifyText[10]{};
bool formatCard=false;
const char* approvalWord(){return formatCard?"FORMAT":"RESET";}
namespace afterIO {
 Page action=Welcome;
 bool closing=false;
 uint32_t since=0,checked=0;
 bool waiting(){return action!=Welcome;}

 static constexpr uint32_t reveal=80;
 bool showing(){return waiting()&&now-since>=reveal;}
 void cancel(){
  if(closing)storage::resume();
  closing=false;action=Welcome;dirty=true;lastKey=now;
 }
}
namespace driveUI {
 void open();void close();void draw();void key(int);void tick();
 bool back();bool moving();bool exclusive();
}
static bool driveLocked(){return page.p==USBDrive&&driveUI::exclusive();}
bool busyPage(){return driveLocked()||page.p==Receive||page.p==Clear||afterIO::closing;}
void drawIndex();void drawConnection();void drawMotion();void push(Page);
void terminalView();void guestView();void guestInput(int);
void levelInput(int k){
 if(k==13)push(SetLevel);
 if(k==8){sensors::resetLevel();toast("Zero cleared");}
}
void compassInput(int k){bearing::key(k);if(bearing::clockRequested())push(Clock);}
#include "Contacts.inc"

bool wake(bool);
struct DeskNotice {
 enum Kind:uint8_t { None, Friend, Text, Mail, Charging } kind=None;
 bool plateau=false,visibleRequest=false;
 char sender[21]{};
 uint32_t began=0;

 uint32_t peer=0,ordinal=0,visiblePeer=0,visibleOrdinal=0;
 static constexpr uint32_t span=14000,enter=265,exit=350;
 static constexpr uint32_t requestSpan=30000;
 uint32_t duration()const{return kind==Charging?4200:kind==Friend?requestSpan:span;}
 void show(Kind k,const char* name,bool locked,uint32_t who=0,uint32_t mark=0){
  if(k==Charging&&kind&&kind!=Charging)return;
  peer=who;ordinal=mark;
  if(!kind||now-began>=duration())began=now;
  else if(now-began>enter)began=now-enter;
  if(k!=Charging)PocketScheduler::focus.arrived(now);
  plateau=false;kind=k;memset(sender,0,sizeof sender);
  if(!locked)snprintf(sender,sizeof sender,"%.20s",name);
  dirty=true;
 }
 bool tick(bool blocked){
  if(kind&&(!blank||blocked||now-began>=duration())){
   visiblePeer=visibleOrdinal=peer=ordinal=0;
   kind=None;memset(sender,0,sizeof sender);dirty=true;
  }
  return kind!=None;
 }
 bool animating()const{
  uint32_t age=now-began;
  return kind&&profile.full&&(age<=enter||!plateau||age>=duration()-exit||(kind==Charging&&age<1080));
 }
 void draw();
} deskNotice;
static presence67::Nudge unreadNotice;

static uint32_t bannerRequest=0;
static bool requestOnHome=false;
static void armNotices(){requestOnHome=true;unreadNotice.arm(now);}

static struct MessageTrip {
 uint32_t peer=0,ordinal=0,at=0;
 int tile=0,delta=0;
 unsigned span=0;
 bool pending=false,sliding=false,request=false;
 void select(uint32_t who,uint32_t mark,bool invitation=false){
  *this={};peer=who;ordinal=mark;pending=true;request=invitation;
  if(request)requestOnHome=false;
  unreadNotice.clear();dirty=true;
 }
 float offset()const{
  if(!span)return 0;
  const float t=std::min(1.f,float(now-at)/span);
  return delta*(1.f-t*t*(3.f-2.f*t));
 }
} messageTrip;
namespace planner{static bool ringing();}
#include "Comm50.inc"
#include "Planner.inc"
#include "Memos.inc"
namespace signalLab {
 bool ready(); void park(); void open(); void leave(); bool text(); bool back();
 void draw(); void key(int);
}
namespace passwords {
 void draw();void key(int);bool text();bool back();void open();void close();
 void authenticated();namespace disk {bool busy();}
}
namespace music {
 bool pin();void park();void draw();void key(int);bool text();bool back();void open();void close();
 bool exclusive();bool active();void tick();bool moving();
}
#include "Sessions.inc"
namespace musicDesk{void close();static bool restoring=false;}
bool gameSaving(){return (page.p==Miso&&miso::saving())||(page.p==Pip&&pip::saving());}
bool gameStory(){return page.p==Miso&&miso::storyActive();}
bool gameLive(){auto g=sessions::game(page.p);return g&&(sessions::frozen==page.p||g->playing());}

struct GameWindow {
 bool draining=false;
 uint32_t last=0;
 bool protect(){
  const bool here=page.p==Miso||page.p==Pip;
  const bool pending=arcade::staged();
  if(!here&&!pending&&!draining)return false;
  const uint32_t t=millis();
  if(gameLive()||gameStory()||audio::queued>=0||audio::alarming()||audio::samplePending||
     audio::ramp.busy()||M5.Speaker.isPlaying(0)||
     (audio::started&&uint32_t(t-audio::startTime)<audio::minGap)){
   draining=true;last=t;return true;
  }

  if(draining&&uint32_t(t-last)<audio::drainMs+48u)return true;
  draining=false;
  if(pending)arcade::commit();

  return pending||(here&&arcade::busy());
 }
} gameWindow;
bool fromIntro=false;
bool unlockReveal=false;
bool feedback(bool hold=false){
 using N=apps::Notices;
 if(afterIO::waiting())return false;
 if(message[0]&&now-toastAt>=N::span){message[0]=0;dirty=true;}
 static bool social=false;
 const bool playing=gameLive();
 const bool allow=!blank&&page.p!=Welcome&&!fromIntro&&
  apps::priority(false,audio::alarming(),lowBattery.visible)==apps::Priority::Info;
 if(allow&&!hold&&!message[0]&&notices.pop(now,message,playing,&social)){toastAt=now;dirty=true;}
 return allow&&*message&&(!playing||social);
}

bool interactive(){return music::exclusive()||busyPage()||afterIO::waiting()||page.p==Typing||page.p==Pairing;}
namespace radios {void leaving(Page);void trimViews();}
namespace remote {static void release();}
void leave(){
 if(musicPage(page.p))musicDesk::close();
 radios::leaving(page.p);
 if(page.p==Sound||(page.p==Welcome&&now-started<ui::Scene::introMs))audio::cancelScore();
 if(page.p==Welcome&&audio::queued==Chime)audio::queued=-1;
 sessions::pauseForNotice(false);
 if(auto g=sessions::game(page.p)){
  if(audio::transitionCue(audio::queued))audio::queued=-1;
  g->leave();
  if(page.p==Nimori)nimAudio::pump(false);
  if(page.p==Marble)marbleAudio::pump(false);
 }
 remote::release();
 if(page.p==System){storage::cancel();mediaRequested=false;processes::leave();}
 if(page.p==Clear)verifyText[0]=0;
 if(page.p==ExtDisplay)external914::saveOnExit();
 if(page.p==Receive){
  PUpdate::cancel();
  mirror914::resume();
  storage::resume();
 }
 if(page.p==Input||page.p==Search){memset(edit,0,sizeof(edit));reveal=false;}
 if(auto a=sessions::find(page.p);a&&a->close)a->close();
 if(page.p==Clock&&wall::explicitRequest)wall::stop();
}

struct Pager {
 uint32_t start=0;
 float from=0;
 int target=0;
 bool moving=false;
 void reset(int index=0){moving=false;target=index;from=index;}
 float value(int index)const{
  if(!moving||index!=target||!profile.full)return index;
  const float x=std::min(1.f,(now-start)/212.f);
  return from+(target-from)*x*x*(3-2*x);
 }
 void move(int prior,int next){
  from=value(prior);target=next;start=now;moving=profile.full&&from!=next;
 }
} pager,detail;
float travel();
float returnDistance(Page group,int selection,float shift);
struct Navigation {
 TransitionSpec spec{};
 uint32_t duration=0,started=0;
 float originSheet=0;
 Place tray{Welcome,0,0};
 uint32_t coast=0;
 float offset=0,carry=0;
 bool recenter=false;

 float sliding()const{
  if(!coast||now-started>=coast)return 0;
  const float q=1.f-float(now-started)/coast;
  return recenter?offset*q*q*(3-2*q):offset*q*q*q;
 }
 bool unfolding()const{return duration&&folder(tray.p);}
 float expansion()const{return spec.progress/255.f;}
 static uint8_t iconX(Place tile,float sheet){
  const int offset=240*(tile.selected/4)-int(lroundf(240*sheet));
  return std::clamp(24+116*(tile.selected&1)+offset,9,231);
 }
 void begin(Place dest,int dir){
  const bool app=launcher(page.p)||launcher(dest.p);
  const auto parent=dir>0?page:dest;

  const bool reverse=duration&&now-started<duration&&spec.previous==dest.p&&
                     spec.page==page.p&&dir==-spec.direction;
  const uint32_t remain=reverse?duration-(now-started):0;

  const bool icon=!app&&parent.p==Settings;
  tray=(page.p==Home&&folder(dest.p))?dest:
       (dest.p==Home&&folder(page.p))?page:Place{Welcome,0,0};
  carry=reverse?sliding():0;
  offset=folder(tray.p)&&!reverse?travel():0.f;
  coast=std::abs(offset)>.005f?uint32_t(48+40*std::min(1.f,fabsf(offset))):0;
  recenter=false;
  if(folder(page.p)&&dest.p==Home&&!reverse&&profile.full){
   const float delta=returnDistance(page.p,page.selected,offset);
   if(delta!=0){

    offset=delta;tray.selected=0;recenter=true;
    coast=uint32_t(120+75*std::min(5.f,fabsf(delta)));
   }
  }
  duration=folder(tray.p)?300+coast:app?266:icon?234:200;
  started=now-std::min(remain,duration);
  spec.serial++;spec.previous=page.p;spec.page=dest.p;spec.direction=dir;
  spec.app=app;spec.icon=icon;
  if(icon&&dir>0)originSheet=parent.p==Settings?pager.value(parent.selected/4):0;
  pager.reset();
  if(icon&&dir<0&&reverse&&parent.p==Settings){

   pager.target=parent.selected/4;pager.start=now;pager.from=originSheet;
   pager.moving=pager.from!=pager.target;
  }
  spec.x=icon?iconX(parent,dir>0?originSheet:pager.value(parent.selected/4)):120;
  spec.y=app?62:icon?40+54*((parent.selected%4)/2):68;

  if(page.p==Welcome||dest.p==Welcome||page.p==dest.p||page.p==Input||
     !profile.full||blank||audio::alarming()||!dir)duration=0;
 }
 void stamp(Scene& c,bool skip){
  c.transition.page=page.p;
  if(!duration)return;
  if(skip||now-started>=duration||!profile.full){duration=0;return;}
  float x=float(std::max(now-started,coast)-coast)/(duration-coast);
  if(spec.direction<0)x=1.f-x;
  spec.progress=uint8_t(lroundf(255*x*x*(3-2*x)));
  if(spec.icon&&spec.direction<0&&page.p==Settings)
   spec.x=iconX(page,pager.value(page.selected/4));

  if(!unfolding()){
   c.transition=spec;

   auto mode=[](int p){return p==Keyboard||p==Transport||p==Pairing||p==Typing||p==Infrared;};
   const bool src=mode(spec.previous),dst=mode(spec.page);
   c.fixedHeader=(src&&dst)||(src&&(spec.page==Utilities||spec.page==Bluetooth))||
                 (dst&&(spec.previous==Utilities||spec.previous==Bluetooth));
  }
 }
} navigation;
static bool availableOnBoard(Page p){
 return pocketboard::adv()||(p!=Compass&&p!=Level&&p!=SetLevel&&p!=Marble&&p!=ExtDisplay);
}

static int lookAction(int row){
 return !pocketboard::adv()||row<4?row:row==4?-1:row-1;
}

static int powerAction(int row){return row+(row>0&&!pocketboard::adv());}
void change(Place next,int direction){
 if(driveLocked()||!availableOnBoard(next.p))return;
 if(afterIO::waiting())afterIO::cancel();
 navigation.begin(next,direction);
 fromIntro=false;unlockReveal=false;
 leave();page=next;lastTransition=now;radios::trimViews();
 if(showingStorage())refreshMedia();
 if(showingTasks()){processes::enter();processes::tick(now);}
 detail.reset(page.top);
 oldRow=page.selected-page.top;lastSlide=now;dirty=true;message[0]=0;
 homeReturnMs=0;shiftFrom=navigation.carry;inspectDirection=0;
 if(page.p==Marble)marble::context(profile.zone,profile.full);
 if(page.p==Nimori)nimori::context(profile.zone,fuel.supply,profile.volume,profile.full);
 if(auto g=sessions::game(page.p))g->open(now);
 if(page.p==Home)homeIndex=page.selected;

 musicDesk::restoring=musicPage(page.p)&&!sessions::pin(page.p);
 if(!musicDesk::restoring)if(auto a=sessions::find(page.p);a&&a->open)a->open();
}
void push(Page p){
 if(driveLocked()||depth>=12||!availableOnBoard(p))return;
 history[depth++]=page;change({p,0,0},1);
}
void back(){
 if(driveLocked())return;
 if(depth>0)change(history[--depth],-1);
 else change({Home,defaultHome,0},-1);
}
void home(){if(driveLocked())return;depth=0;change({Home,page.p==Home?defaultHome:homeIndex,0},-1);}
void inputs(Edit e,const char*initial=""){push(Input);field=e;snprintf(edit,sizeof edit,"%s",initial);reveal=false;}
#include "Radio.inc"
#include "SignalLab.inc"
#include "Access50.inc"
#include "Passwords.inc"
#include "MusicDesk.inc"
#include "Windows50.inc"
constexpr int Escape=27,Enter=13,Tab=9;
float ease(uint32_t,uint32_t);
#include "Adaptive912.inc"
static bool usbRecognized(){
 return tud_inited()&&(tud_mounted()||tud_connected()||tud_suspended());
}
static void usbWaitHelp(bool detected){
 auto& c=scene;
 c.text(120,56,detected?"USB detected":"No USB response",Bold,c.fg,224,1);
 c.text(120,76,detected?"Waiting for disk access":"Retrying automatically",Body,c.muted,224,1);
 if(detected)c.text(120,99,"Eject on PC before finishing",Mini,c.accent,224,1);
 else {
  c.text(120,95,"To reconnect, unplug and press R",Mini,c.muted,224,1);
  c.text(120,109,"Then plug USB-C back in",Mini,c.accent,224,1);
 }
}
#include "PocketMusic.inc"
#include "DriveUI.inc"
#include "Remote.inc"
const char* title(Page p){
 if(auto app=sessions::find(p);app&&app->label)return app->label;
 switch(p){
 case SetLevel:return "Level";case Clear:return formatCard?"Format card":"Factory reset";case Home:return "Home";case Utilities:return "Utilities";case Games:return "Games";case Control:return "Control Center";
 case ExtDisplay:return "External Display";case Appearance:return "Appearance";case Sound:return "Sound";case Energy:return "Power";case Network:return "Wi-Fi";case Networks:return "Join Wi-Fi";
 case Input:return field==Name?"Display name":field==SSID?"Network name":field==Password?"Wi-Fi password":"Set clock";
 case Bluetooth:return "Bluetooth";case Pairing:return remote::mouse?"Mouse":remote::present?"Presentation":"Keyboard";case Typing:case Transport:return remote::present?"Presentation":"Keyboard";case Infrared:return "Infrared";
 case ForgetBLE:case ForgetConfirm:return "Forget device";
 case Restart:return "Restart";case Guest:return PocketVM::name(vmID);case ResetGuest:return "Reset app";case Memory:return "Memory";
 case Media:return "Storage";case Processes:return "Processes";case System:return "System";case Clock:return "Date & time";case Receive:return "Updates";case Search:return "Search";default:return "Pocket";
 }
}
constexpr Page locations[]={Appearance,Sound,Energy,Network,Bluetooth,Media,Memory,Processes,System,Clock,Receive};

struct Item{const char* label;const char* value;Page p;int16_t id;};
char menuText[512];unsigned menuUsed=0;

constexpr unsigned rowLimit=std::max(36u,sessions::count-1u+23u);
Item rows[rowLimit];int num=0;
void item(const char*label,const char*value=nullptr,Page p=Welcome,int id=0){
 if(unsigned(num)>=rowLimit)return;auto& r=rows[num++];r.p=p;r.id=id;
 r.label=label;r.value="";
 if(value&&*value){
  unsigned len=strlen(value)+1;
  if(len<=sizeof menuText-menuUsed){memcpy(menuText+menuUsed,value,len);r.value=menuText+menuUsed;menuUsed+=len;}
 }
}
void location(Page p,const char*value=nullptr){if(availableOnBoard(p))item(title(p),value,p);}
void percent(const char*label,int n){char s[12];snprintf(s,sizeof s,"%d%%",n);item(label,s);}
#include "Display914.inc"
void folderMenu(Page p){

 if(p==Utilities){location(Terminal);location(Timer);location(Compass);}
 for(const auto& a:sessions::catalog){
  if(a.p==Messages||a.p==Phone||a.p==Contacts||a.p==Inbox||a.p==Settings||a.p==Guest||a.p==Terminal||a.p==Timer||a.p==Compass||a.p==Notes)continue;
  if(a.p!=Pip&&a.p!=Nimori&&a.p!=Marble&&bool(a.game)==(p==Games))location(a.p);
 }
 if(p==Utilities){
  for(int i=0;i<PocketVM::count();i++)
   if(i!=PocketVM::testIndex())item(PocketVM::name(i),nullptr,Guest,i);
  location(Notes);
 }else {location(Pip); location(Nimori); location(Marble);}
}
float returnDistance(Page group,int selection,float shift){
 num=0;folderMenu(group);
 if(selection<3||selection>=num-1)return 0;

 float distance=shift-selection;
 if(distance<-.5f*num)distance+=num;
 return distance;
}
void homeMenu(){for(auto tile:homeTiles)location(tile);}
namespace find90 { bool makeList();void suggestions();void apply();void draw();bool moving(); }
void menus(){
 num=menuUsed=0;char tmp[48];
 switch(page.p){
 case Home:
  homeMenu();
  break;
 case Utilities:case Games:folderMenu(page.p);break;
 case Search:
  find90::suggestions();

  for(int pass=0;pass<2;++pass){
   auto match=[&](const char* name,bool game=false){
    auto hit=strcasestr(name,edit);
    return !pass?hit==name:hit!=name&&(hit||(game&&*edit&&strcasestr("game",edit)));
   };
   for(auto& a:sessions::catalog)if(a.p!=SoundLab&&a.label&&match(a.label,a.game))location(a.p);
   for(Page p:locations)if(match(title(p)))location(p);
   if(match(title(SoundLab)))location(SoundLab);
   for(int i=0;i<PocketVM::count();i++)if(i!=PocketVM::testIndex()&&match(PocketVM::name(i)))item(PocketVM::name(i),nullptr,Guest,i);
  }
  if(*edit&&!strcasestr(title(Keyboard),edit)&&(strcasestr("keyboard",edit)||(pocketboard::adv()&&strcasestr("mouse",edit))))location(Keyboard);
  if(*edit&&!strcasestr(title(Timer),edit)&&(strcasestr("timer",edit)||strcasestr("stopwatch",edit)||strcasestr("alarms",edit)))location(Timer);
  if(*edit&&!strcasestr(title(Compass),edit)&&(strcasestr("bearing",edit)||strcasestr("solar",edit)))location(Compass);
  if(strcasestr("brightness",edit))item("Brightness",nullptr,Appearance);
  if(strcasestr("volume",edit))item("Volume",nullptr,Sound);
  if(!num)item("No results","Esc");break;
 case Settings:
  location(Appearance);location(Sound);location(Network,yes[wifiOn]);location(Bluetooth,yes[keyhost::bleOn()]);
  location(Clock);location(Energy);location(System);location(Receive);break;
 case Control:
  percent("Brightness",profile.bright);percent("Media Volume",profile.volume);item("Wi-Fi",linked?"Connected":yes[wifiOn]);item("Bluetooth",keyhost::bleConnected()?"Linked":yes[keyhost::bleOn()]);break;
 case Appearance:
  percent("Brightness",profile.bright);item("Name",profile.name);item("Accent",colors[profile.accent]);item("Theme",themes[profile.theme]);
  location(ExtDisplay);
  item("Typeface",profile.face?"DM Sans":"Inter");item("Auto Brightness and Volume",yes[adaptive912::enabled()]);item("Motion",profile.full?"Smooth":"Reduced");item("Welcome",yes[profile.boot]);
  break;
 case ExtDisplay:external914::options();break;
 case Sound:
  percent("Media Volume",profile.volume);percent("Notification Volume",audio::noticeVolume);
  percent("Call Volume",audio::callVolume);item("Sound set",sounds[profile.timbre]);item("Navigation",yes[profile.nav]);item("Key clicks",yes[profile.typing]);item("Startup chime",yes[profile.chime]);item("Play sample");break;
 case Energy:item("Screen timeout",timeoutText[profile.timeout]);if(pocketboard::adv())item("Raise to wake",yes[liftEnabled()]);item("Passcode");location(Restart);break;
 case Network:
  item("Wi-Fi",yes[wifiOn]);item("Find networks",scanning?"Scanning":"");item("Other network");
  if(linked){item("Connected",connected);item("IP address",ip);item("Forget network");}
  else if(joining)item("Joining","Cancel");break;
 case Networks:
  if(!found)item(scanning?"Scanning...":"Scan again");
  for(int i=0;i<found;i++){snprintf(tmp,sizeof tmp,"%d dBm",radios::networks.get()->rows[i].db);item(radios::networks.get()->rows[i].label,tmp);}break;
 case Keyboard:item("Keyboard");item("Presentation");item("Infrared");if(pocketboard::adv())item("Mouse");break;
 case Transport:item("USB-C");item("Bluetooth");break;
 case Bluetooth:item("Bluetooth",yes[keyhost::bleOn()]);item("Remote");item("Forget device");break;
 case Clock:
  item("Time format",profile.clock24?"24 hour":"12 hour");
  snprintf(tmp,sizeof tmp,"UTC%c%02d:%02d",profile.zone<0?'-':'+',abs(profile.zone)/60,abs(profile.zone)%60);item("Time zone",tmp);
  item("Set manually",wall::approximate?"Estimated":nullptr);item("Sync via USB",wall::invited?"Waiting":"");item("Sync over Wi-Fi");break;
 case ForgetBLE:
  for(int i=0;i<bondCount;++i)item(bonds[i].address,bonds[i].connected?"Connected":"Saved");
  break;
 default:break;
 }
 if(num){
  page.selected=std::min(num-1,std::max(0,page.selected));page.top=std::max(0,std::min(page.top,page.selected));
  if(launcher(page.p)){page.top=0;if(page.p==Home)homeIndex=page.selected;}
  else if(page.p==Settings)page.top=page.selected/4*4;
  else if(page.selected>page.top+3)page.top=page.selected-3;
 }
}
using namespace PShell;
bool working(){
 return comm50::busy()||voice50::active()||access50::writing()||storage::busy()||arcade::busy()||notes::busy()||contacts::busy()||PShell::working()||PocketVM::selected()||!storage::ready();
}
void radios::trimViews(){

 if(bonds&&!sessions::kept(ForgetBLE)&&!sessions::kept(ForgetConfirm)){
  bonds=nullptr;bondCount=0;toForget={};bondLabels.reset();
 }
 if(networks.get()&&!sessions::kept(Networks)&&page.p!=SignalLab){
  if(scanning)station04::scanCancel();
  scanning=false;found=0;networks.reset();
 }
}
bool storageHandoff(){
#ifdef POCKET_NATIVE_PAGING

 const uint32_t at=millis();
 while(!storage::quiesce()){
  if(millis()-at>=120){storage::resume();toast("Storage still busy");return false;}
  delay(1);
 }
#endif
 return true;
}
namespace afterIO {
 bool powered(){
  auto& power=M5.Power;
  const int a=power.getBatteryVoltage(),b=power.getBatteryVoltage(),c=power.getBatteryVoltage();
  return cell::median(a,b,c)>critical::Empty;
 }

 void poll(bool first=false){
  if(!waiting()||(!first&&now-checked<8))return;
  checked=now;
  if(audio::alarming()||planner::ringing()||comm50::overlay()||
     lowBattery.visible||access50::active()||!baseReady)return;
  if(!closing){
   if(working()||pocketfiles::usage().scanning)return;
   if(action==Receive&&(notes::unsaved()||PShell::editing())){
    cancel();toast("Save and close the editor");return;
   }

   closing=true;
  }
  if(!storage::quiesce())return;

  if(action==Receive&&!first&&!powered()){
   cancel();toast("Recharge before updating");return;
  }
  if(!mirror914::suspend()){
   mirror914::resume();cancel();toast("Display busy");return;
  }
  const Page requested=action;
  action=Welcome;closing=false;dirty=true;lastKey=now;
  save();
  if(requested==Restart){wall::prepareRestart();ESP.restart();return;}
  push(Receive);PUpdate::begin();
  if(PUpdate::snapshot().state==PUpdate::Restarting)wall::checkpoint();
 }
 void request(Page p){
  if(waiting())return;
  action=p;since=now;message[0]=0;dirty=true;
  poll(true);
 }
}
void openPage(Page p,bool resume=false){
 if(driveLocked()||!availableOnBoard(p))return;
 if(p==Receive){
  if(!afterIO::powered()){toast("Recharge before updating");return;}

  if(page.p!=Settings){
   if(depth>10)return;
   push(Settings);menus();
   for(int j=0;j<num;++j)if(rows[j].p==Receive){page.selected=j;page.top=j/4*4;break;}
  }
  if(depth>=12)return;
  afterIO::request(Receive);
  return;
 }

 if(p==Media||p==Memory||p==Processes){

  if(depth>=12)return;
  history[depth++]=page;
  change({System,p==Media?StorageTab:p==Memory?MemoryTab:TasksTab,0},1);return;
 }
 if(!sessions::request(p,resume))return;
 if(p==Notes&&planner::creatingNote()&&!find90::makeList()){
  bool checklist=planner::route.link==planner::CheckLink;
  planner::route={};notes::create(checklist);
 }else if(auto a=sessions::find(p);a&&a->admit&&!(p==Notes&&find90::makeList()))a->admit(resume);
 if(p==Terminal&&!storage::ready()){toast("Starting storage...");return;}
 push(p);
}

static void routeDay(){
 auto& r=planner::route;
 if(!r.phase||audio::alarming()||planner::ringing())return;
 Page dest=r.link==planner::ReminderLink?Reminders:Notes;
 if(r.phase==1){
  if(page.p!=Calendar){r={};return;}
  num=0;folderMenu(Utilities);int src=0;
  while(src<num&&rows[src].p!=Calendar)++src;
  history[0]={Home,defaultHome,0};depth=1;homeIndex=defaultHome;
  change({Utilities,src,0},-1);r.phase=2;r.at=now;
 }
 if(page.p!=Utilities){r={};return;}
 if(r.phase==2&&(!profile.full||now-r.at>=navigation.duration)){
  num=0;folderMenu(Utilities);int index=0;
  while(index<num&&rows[index].p!=dest)++index;
  if(index>=num){r={};return;}
  int step=index-page.selected;
  if(step>num/2)step-=num;if(step< -num/2)step+=num;
  page.selected=index;shiftFrom=step;lastSlide=now;dirty=true;
  r.phase=3;r.at=now;r.span=std::min(470,185+62*std::max(0,abs(step)-1));
 }
 if(r.phase==3&&(!profile.full||now-r.at>=r.span)){
  r.phase=4;openPage(dest);
 }else if(r.phase==4&&sessions::next==Welcome)r={};
}

static void routeMessage(){
 auto& trip=messageTrip;
 if(!trip.pending||blank||access50::active()||comm50::overlay()||busyPage()||
    audio::alarming()||planner::ringing()||lowBattery.visible||resetRequired)return;
 if(!trip.sliding){
  sessions::cancel();
  planner::route={};
  for(int i=0;i<homeCount;++i)if(homeTiles[i]==Messages)trip.tile=i;
  trip.delta=trip.tile-(page.p==Home?page.selected:homeIndex);
  if(trip.delta>homeCount/2)trip.delta-=homeCount;
  if(trip.delta< -homeCount/2)trip.delta+=homeCount;
  trip.at=now;trip.span=profile.full?225+70*abs(trip.delta):0;
  trip.sliding=true;dirty=true;message[0]=0;
  navigation.duration=0;fromIntro=unlockReveal=false;
 }
 if(now-trip.at<trip.span)return;

 if(!sessions::pin(Messages)){
  if(now-trip.at>5000){trip={};dirty=true;toast("Cannot open Messages");}
  return;
 }
 const auto target=trip;dirty=true;
 if(depth>=12&&page.p!=Messages)home();
 if(page.p==Home){
  page.selected=homeIndex=target.tile;
  shiftFrom=0;homeReturnMs=0;
 }
 auto* contact=target.peer?comm50::person(target.peer):nullptr;
 const bool request=target.request&&contact&&contact->relation==comm50::Pending;
 const bool valid=!target.request&&contact&&contact->relation==comm50::Approved;
 const bool reached=comm50::dispatch(Messages,request?comm50::RequestView:valid?comm50::Conversation:comm50::List,
                  (valid||request)?target.peer:0);
 trip={};
 if(!reached)return;
 if(request&&comm50::app(page.p)&&comm50::root->ui&&comm50::view().screen==comm50::RequestView){
  if(auto p=comm50::person(target.peer)){p->request=0;comm50::changed(p);}
 }else if(target.request&&!request)toast("Request no longer available");
 if(page.p!=Messages)return;
 if(valid&&comm50::inThread()){
  auto& v=comm50::view();
  auto* p=comm50::person(target.peer);

  if(p&&target.ordinal&&p->next>=target.ordinal&&p->next-target.ordinal<100)
   v.scroll=int(p->next-target.ordinal)+comm50::queued(*p);
  v.firstRead=now+320;
 }
 if(profile.full){
  auto& n=navigation;
  ++n.spec.serial;n.spec.previous=Home;n.spec.page=Messages;n.spec.direction=1;
  n.spec.app=true;n.spec.icon=false;n.spec.x=120;n.spec.y=62;
  n.tray={Welcome,0,0};n.duration=266;n.started=now;n.coast=0;
 }
}
void guestInput(int k){
  using namespace PShell;
  if(k==8)push(ResetGuest);
  else PocketVM::key(k==Enter?'E':k==UP?'U':k==DOWN?'D':k==LEFT?'L':k==RIGHT?'R':char(k));return;
 }
void commit(){
 if(!edit[0]&&field!=Password&&field!=Name){toast("Enter a value");return;}
 if(field==Password){
  if(*edit&&strlen(edit)<8){toast("Check password length");return;}
  char secret[65];snprintf(secret,sizeof secret,"%s",edit);
  back();if(page.p==Networks)back();join(secret);memset(secret,0,sizeof secret);return;
 }
 if(field==Name){
  const char* name=edit;while(*name==' ')++name;
  int n=strlen(name);while(n&&name[n-1]==' ')--n;
  memset(profile.name,0,sizeof profile.name);
  memcpy(profile.name,name,std::min(n,19));modified();back();return;
 }
 if(field==SSID){snprintf(ssid,sizeof ssid,"%.32s",edit);back();inputs(Password);return;}
 if(field==Time){
  time_t before=time(nullptr),utc{};
  bool known=wall::valid(before)&&!wall::approximate;
  if(!calendar::parse(edit,before,known,profile.zone,utc)){toast("Check date and 24-hour time");return;}
  timeval tv={utc,0};if(settimeofday(&tv,nullptr)){toast("Clock error");return;}wall::stop();wall::fresh();back();
 }
}
void setting(int d,bool activate=false){
 int i=page.selected;
 if(page.p==ExtDisplay){external914::adjust(i,d);return;}
 auto cycle=[d](uint8_t&a,int n){a=(int(a)+d+n)%n;};
 auto changeBy=[d](uint8_t&a,int lo){
  int v=(a==1&&d>0)?5:int(a)+d*5;a=std::clamp(v,lo,100);
 };
 if((page.p==Appearance||page.p==Control)&&i==0){changeBy(profile.bright,1);adaptive912::manual(0);}
 else if((page.p==Sound&&i<=2)||(page.p==Control&&i==1)){
  const unsigned channel=page.p==Control?1:i+1;
  changeBy(adaptive912::level(channel),0);adaptive912::manual(channel);gain();
  if(channel==1)play(Move,true);
  else if(!audio::notice(audio::queued)){

   audio::queued=!adaptive912::level(channel)?-1:channel==2?audio::noticePreview:audio::callPreview;
  }
 }else if(page.p==Appearance){
  i=lookAction(i);
  if(i<0|| (i>=5&&!activate))return;
  if(i==2)cycle(profile.accent,6);else if(i==3)cycle(profile.theme,3);else if(i==4)profile.face^=1;
  else if(i==5)adaptive912::toggle();else if(i==6)profile.full^=1;else if(i==7)profile.boot^=1;else return;
 }else if(page.p==Sound){
  if(i>=4&&i<=6&&!activate)return;
  if(i==3){cycle(profile.timbre,3);play(Select,true);}
  else if(i==4)profile.nav^=1;else if(i==5){profile.typing^=1;play(Click);}
  else if(i==6){profile.chime^=1;play(Chime);}else return;
 }else if(page.p==Clock){
  if(i==0)profile.clock24^=1;
  else if(i==1)profile.zone=std::clamp(int(profile.zone)+15*d,-720,840);
  else return;
 }else if(page.p==Energy&&i==0)cycle(profile.timeout,5);
 else if(page.p==Energy&&powerAction(i)==1&&activate)profile.design^=noLift;
 else return;
 modified();dirty=true;
}
#include "QuickFind.inc"

bool comm50::air914::socialSearch(){return find90::pending.kind==quick90::Chat;}
void choose(){
 if(!num)return;int i=page.selected;
 if(page.p==Search&&rows[i].id==find90::actionID&&rows[i].p==Welcome){find90::activate();return;}
 if(rows[i].p!=Welcome){
  auto p=rows[i].p;
  if(p==Guest)vmID=rows[i].id;
  if(page.p==Search)back();
  openPage(p);return;
 }
 switch(page.p){
 case Control:push(i==0?Appearance:i==1?Sound:i==2?Network:Bluetooth);break;
 case ExtDisplay:external914::adjust(i,1,true);break;
 case Appearance:if(i==1)inputs(Name,profile.name);else setting(1,true);break;
 case Sound:if(i==7)play(Chime,true);else setting(1,true);break;
 case Energy:if(powerAction(i)==2){access50::configure();}else setting(1,true);break;
 case Network:
  if(i==0)toggleWifi();
  else if(i==1)scan();
  else if(i==2)radios::otherNetwork();
  else if(i==5||joining)windows50::forget();
  else toast(i==3?connected:ip);break;
 case Networks:
  if(!found){scan();break;}
  snprintf(ssid,sizeof ssid,"%s",radios::networks.get()->rows[i].label);if(radios::networks.get()->rows[i].open){back();join("");}else inputs(Password);break;
 case Keyboard:remote::mode(i);break;
 case Transport:remote::begin(i==0,false);break;
 case Bluetooth:
  if(!i)toggleBLE();
  else if(i==1)openPage(Keyboard);
  else{
   if(!bondLabels.ready()){toast("Try again in a moment");break;}
   bonds=bondLabels.get()->rows;
   bondCount=keyhost::savedDevices(bonds);
   push(ForgetBLE);
  }
  break;
 case ForgetBLE:
  if(i<bondCount){toForget=bonds[i];push(ForgetConfirm);}
  break;
 case Clock:
  if(i==2)inputs(Time);
  else if(i==3){if(wall::explicitRequest){wall::stop();toast("USB sync stopped");}else{wall::beginSync(true);toast("Clock in Pocket Installer");}}
  else if(i==4){if(!linked)toast("Connect Wi-Fi first");else{wall::requestedNetwork=true;configTime(0,0,"pool.ntp.org","time.cloudflare.com");toast("Requesting network time");}}
  else setting(1,true);break;
 case Search:back();break;
 default:break;
 }
}
int details(int tab){
 if(tab==SummaryTab)return 1;
 if(tab==StorageTab)return StorageCount;
 if(tab==MemoryTab){
  auto m=native04::snapshot();
  int used=0;
  for(unsigned i=1;i<native04::Owners;++i)if(m.bytes[i]||m.out[i])++used;
  return MemoryCount+(used+2)/3;
 }
 if(tab==TasksTab)return std::max(1,int(processes::count()));
 return 1;
}
void moveSystem(int k){
 const int tab=page.selected;
 if(k==LEFT||k==RIGHT){
  const int next=std::clamp(tab+(k==LEFT?-1:1),0,int(TasksTab));
  if(next==tab)return;
  leavingSheet[tab]=page.top;leavingSheet[next]=0;
  if(tab==TasksTab)processes::leave();
  if(tab==StorageTab){storage::cancel();mediaRequested=false;}
  pager.move(tab,next);detail.reset();page.selected=next;page.top=0;
  if(next==StorageTab)refreshMedia();
  if(next==TasksTab){processes::enter();processes::tick(now);}
 }else if(k==UP||k==DOWN){

  const int next=std::clamp(page.top+(k==UP?-1:1),0,details(tab)-1);
  if(next==page.top)return;
  pager.reset(tab);detail.move(page.top,next);page.top=next;
 }
}

enum class Supply { External, Battery, Uncertain, Critical };
Supply resetPower(){
 const bool fresh=fuel.credible&&uint32_t(now-fuel.last)<3000;
 const bool uncertain=!fresh||fuel.checkCable||fuel.absent||fuel.dip||fuel.rising||
    (fuel.host&&!keyhost::usbConnected());
 if(!uncertain&&fuel.indicator())return Supply::External;
 if((fuel.percent>=0&&fuel.percent<=5)||fuel.criticalCount>=3)return Supply::Critical;
 if(uncertain||fuel.samples<3)return Supply::Uncertain;
 return Supply::Battery;
}
const char* resetHint(Supply state){
 switch(state){
  case Supply::External:return "Keep USB-C connected";
  case Supply::Battery:return "Connect USB-C for power";
  case Supply::Critical:return "Low battery. Connect USB-C";
  default:return "Keep the device powered on";
 }
}
bool maintenanceReady(){
 if(mv>0 && mv<=critical::FinalWarning){toast("Recharge before erasing");return false;}
 if(working()||pocketfiles::usage().scanning||!baseReady){toast("Wait for tasks to finish");return false;}
 if(PShell::editing()){toast("Close Nano first");return false;}
 if(notes::unsaved()){toast("Save your note first");return false;}
 if(!maintenance::available(formatCard)){
  toast(formatCard?"Check the microSD card":"Reset unavailable");return false;
 }
 return true;
}
void systemKey(int k){
 if(k>=UP&&k<=RIGHT){moveSystem(k);return;}
 if(k!=Enter)return;
 if(showingTasks()){processes::cycle();processes::tick(now);page.top=0;detail.reset();return;}
 if(!showingStorage())return;
 if(page.top==FormatSheet||page.top==FactorySheet){
  formatCard=page.top==FormatSheet;
  if(!maintenanceReady())return;
  verifyText[0]=0;push(Clear);
 }else if(!storage::mounted()&&storage::ready()&&
          (page.top==SummarySheet||page.top==CardSheet||page.top==DetailsSheet))openPage(Restart);
}
void clearKey(int k){

 dirty=true;message[0]=0;
 if(k==Escape){back();play(Back);return;}
 if(k==Enter){
  if(strcmp(verifyText,approvalWord())){toast(formatCard?"Type FORMAT to confirm":"Type RESET to confirm");return;}
  verifyText[0]=0;
  if(!maintenanceReady())return;

  if(resetPower()==Supply::Critical){toast("Connect USB-C and try again");return;}
  if(!storageHandoff())return;
  if(formatCard){save();wall::checkpoint();}
  if(const auto* error=maintenance::request(formatCard)){
#ifdef POCKET_NATIVE_PAGING
   storage::resume();
#endif
   toast(error);return;
  }
  ESP.restart();return;
 }
 auto n=strlen(verifyText);
 if(k==8&&n){verifyText[n-1]=0;play(Click);}
 else if(k>=32&&k<=126&&n<sizeof verifyText-1){
  verifyText[n]=char(k>='a'&&k<='z'?k-32:k);
  verifyText[n+1]=0;play(Click);
 }
}
float travel();
void onKey(int k){
 using namespace PShell;
 if(audio::alarming()){
  if(k=='a'||k=='A'){audio::dismissAlarm();dirty=true;lastKey=now;}
  else if((k=='s'||k=='S')&&alarms::durationMs){
   if(alarms::snooze()){audio::dismissAlarm();toast("Snoozed for 5 min");lastKey=now;}
  }
  return;
 }
 if(planner::ringing()){
  if(k=='a'||k=='A'||k=='s'||k=='S')planner::finish(k=='s'||k=='S');
  return;
 }
 if(comm50::overlay()){comm50::overlayKey(k);dirty=true;lastKey=now;return;}
 if(access50::active()){
  if(k==Escape&&!access50::writing())messageTrip={};
  access50::key(k);return;
 }
 if(driveLocked()){driveUI::key(k);dirty=true;return;}
 if(music::exclusive()){music::key(k);dirty=true;return;}
 if(comm50::hostBusy())return;
 if(messageTrip.pending){
  if(k==Escape){messageTrip={};dirty=true;}
  return;
 }
 if(resetRequired&&page.p!=Clear&&page.p!=Welcome){
  if(k==13||k=='a'||k=='A'){
   formatCard=false;
   if(maintenanceReady()){verifyText[0]=0;push(Clear);}
  }
  return;
 }
 if(unreadNotice.visible){
  const bool open=k==13&&now-unreadNotice.since<presence67::Nudge::duration;
  unreadNotice.clear();dirty=true;
  if(open){messageTrip.select(bannerRequest,0,bannerRequest!=0);play(Select);return;}
 }
 if(afterIO::waiting()){
  if(k==Escape){afterIO::cancel();play(Back);}
  return;
 }
 if(planner::route.phase){if(k==Escape){planner::route={};sessions::cancel();}return;}
 if(sessions::frozen!=Welcome)return;
 if(sessions::next!=Welcome){sessions::cancel();find90::drain();if(k==Escape)return;}
 if(page.p==Clear){clearKey(k);return;}
 if(page.p==Infrared){dirty=true;remote::irKey(k);return;}
 if(remote::screen()){dirty=true;remote::choose(k);return;}
 const auto app=sessions::find(page.p);
 bool textMode=page.p==Input||page.p==Search||(app&&app->text&&app->text());

 if((k=='a'||k=='A')&&!textMode&&(!sessions::game(page.p)||page.p==Tetroid)&&
    page.p!=Typing&&page.p!=Receive&&page.p!=MusicStudio&&
    !(page.p==Messages&&comm50::air914::advertKey()))k=Enter;
 bool arrow=k>=UP&&k<=RIGHT;
 dirty=true;message[0]=0;
 if(page.p==Welcome){home();return;}
 if(page.p==ExtDisplay&&external914::choosing()){
  if(k==Escape&&external914::editing){external914::cancel();play(Back);return;}
  if(k!=Escape){
   if(arrow){external914::step(k==LEFT||k==UP?-1:1);play(Move);}
   if(k==Enter){external914::commit();play(Select);}
   return;
  }
 }
 if(auto g=sessions::game(page.p)){
  if(k==Escape){if(!g->back(now))back();}
  else g->key(k,now);
  return;
 }
 if(page.p==Terminal&&k==Escape&&PShell::editing()){PShell::key(k);return;}
 if(k==Escape){
  if(app&&app->back&&app->back()){play(Back);return;}
  if(page.p!=Home)back();
  else if(page.selected!=defaultHome){

   float offset=defaultHome-page.selected+travel();
   if(offset>homeCount*.5f)offset-=homeCount;
   if(offset< -homeCount*.5f)offset+=homeCount;
   page.selected=homeIndex=defaultHome;
   homeReturnMs=profile.full?uint16_t(172+70*fabsf(offset)):0;
   lastSlide=now;shiftFrom=profile.full?offset:0;
  }
  play(Back);return;
 }
 if(!musicPage(page.p)&&page.p!=PocketMusic&&page.p!=USBDrive){if(textMode&&k>=32&&k<127)play(Click);else if(k==Enter)play(Select);else if(arrow)play(Move);}
 if(app&&app->key){
  const bool communication=comm50::app(page.p);
  app->key(k);
  if(communication&&comm50::root)comm50::root->cue.navigation();
  return;
 }
 if(page.p==Restart){
  if(k==Enter&&now-lastTransition>350)afterIO::request(Restart);
  return;
 }
 if(page.p==Input){
  int length=strlen(edit);
  if(k==Tab&&field==Password)reveal=!reveal;
  else if(k==Enter)commit();else if(k==8&&length)edit[length-1]=0;
  else if(field==Time){
   if(k>='0'&&k<='9'&&length<12){edit[length]=char(k);edit[length+1]=0;}
  }else if(k>=32&&k<127&&length<(field==Password?63:field==SSID?32:19)){
   edit[length]=k;edit[length+1]=0;
  }return;
 }
 if(launcher(page.p)&&k==' '){edit[0]=0;find90::typed=now;push(Search);play(Select);return;}
 if(page.p==Search&&(k==8||(k>=32&&k<127))){
  int len=strlen(edit);if(k==8&&len)edit[len-1]=0;
  if(k!=8&&len<int(sizeof edit)-1){edit[len]=k;edit[len+1]=0;}else if(k!=8)toast("Query full");find90::typed=now;
  page.selected=page.top=0;return;
 }
 if(page.p==SetLevel){
  if(k==Enter&&now-lastTransition>=400){
   bool done=sensors::zeroLevel();back();toast(done?"Zero set until restart":"Hold flat and still");
  }
  return;
 }
 if(page.p==System){systemKey(k);return;}
 if(page.p==ResetGuest&&k==Enter){PocketVM::reset(vmID);back();return;}
 if(page.p==ForgetConfirm){
  if(k==Enter&&now-lastTransition>=350){
   const bool ok=keyhost::forget(toForget);
   bondCount=keyhost::savedDevices(bonds);
   back();
   if(ok&&bondCount==0)back();
   else if(page.p==ForgetBLE){page.selected=std::clamp(page.selected,0,std::max(0,bondCount-1));oldRow=page.selected;page.top=0;}
   toast(ok?"Device forgotten":"Could not forget device");
  }
  return;
 }
 if(page.p==Receive){if(k==Enter)PUpdate::approve();return;}

 menus();
 if(!num)return;
 if(page.p==Control&&arrow){
  if(k==LEFT||k==RIGHT){
   oldRow=page.selected;page.selected=(page.selected+(k==RIGHT?1:num-1))%num;lastSlide=now;
  }else if(page.selected<2)setting(k==UP?1:-1);
  else if(page.selected==2){radios::manualWifi(k==UP);}
  else radios::setBle(k==UP);
  return;
 }
 if((launcher(page.p))&&arrow){
  int step=(k==RIGHT||k==DOWN)?1:-1;
  float delta=travel()+step;

  if(page.p==Home&&homeReturnMs&&now-lastSlide<homeReturnMs){
   if(delta>homeCount*.5f)delta-=homeCount;
   if(delta< -homeCount*.5f)delta+=homeCount;
   homeReturnMs=uint16_t(150+60*fabsf(delta));
   shiftFrom=delta;
  }else{shiftFrom=std::clamp(delta,-1.45f,1.45f);homeReturnMs=0;}
  page.selected=(page.selected+step+num)%num;
  if(page.p==Home)homeIndex=page.selected;
  lastSlide=now;return;
 }
 if((page.p==Settings)&&arrow){
  const int from=page.selected;
  const int step=(k==RIGHT||k==DOWN)?1:-1;
  const int stride=(k==UP||k==DOWN)?2:1;
  const int next=(from+stride*step+num)%num;
  if(from/4!=next/4)pager.move(from/4,next/4);
  oldRow=(from/4==next/4?from:next)%4;
  page.selected=next;page.top=next/4*4;lastSlide=now;return;
 }
 if((page.p==Keyboard||page.p==Transport)&&arrow){
  remote::move(k);return;
 }
 if((page.p==Network||page.p==Bluetooth)&&(k==LEFT||k==RIGHT)){

  int last=page.p==Network?(linked?5:joining?3:2):2;
  oldRow=page.selected;
  if(k==RIGHT)page.selected=page.selected==last?0:page.selected>=2?last:page.selected+1;
  else page.selected=!page.selected?last:page.selected>2?2:page.selected-1;
  lastSlide=now;return;
 }
 if(k==DOWN||k==UP){
  if(page.p==Sound&&page.selected==7)audio::cancelScore();
  inspectFrom=page.selected;inspectDirection=k==UP?-1:1;
  int next=(page.selected+num+(k==UP?-1:1))%num;
  oldRow=page.selected-page.top;page.selected=next;
  if(next<page.top)page.top=next;
  if(next>page.top+3)page.top=next-3;
  lastSlide=now;
 }else if(k==LEFT||k==RIGHT)setting(k==LEFT?-1:1);
 else if(k==Enter)choose();
}
float ease(uint32_t elapsed,uint32_t duration){
 if(elapsed>=duration||!profile.full)return 1.f;float a=1-elapsed/float(duration);return 1-a*a*a;
}
void statline(int n,const char* title,const char* data){
 scene.text(10,40+n*20,title,Nav,scene.muted,100);
 scene.text(230,40+n*20,data,Nav,scene.fg,120,2);
}
void gauge(int x,int y,int w,int percent){
 scene.box(x,y,w,5,scene.plate,2);scene.box(x,y,w*std::clamp(percent,0,100)/100,5,scene.accent,2);
}
void drawMotion(){
 if(page.p==Compass){bearing::draw(scene,now);return;}
 auto&s=sensors::snapshot();auto&c=scene;
 char t[48];
 if(!s.available){c.text(120,73,"IMU unavailable",Body,c.fg,220,1);return;}
 if(page.p==Level){
  int x=57,y=80;
  c.arc(x,y,45,2,0,360,c.plate);c.box(x-42,y,85,1,c.plate);c.box(x,y-42,1,85,c.plate);
  c.arc(x,y,13,1,0,360,c.muted);
  float r=std::max(1.f,std::hypot(s.roll,s.pitch)/9.f);
  c.dot(x+int(4*s.roll/r),y-int(4*s.pitch/r),7,s.moving?c.muted:c.accent);
  snprintf(t,sizeof t,"%+.1f deg",s.roll);c.text(116,50,t,Bold,c.fg,119);
  snprintf(t,sizeof t,"%+.1f deg",s.pitch);c.text(116,74,t,Bold,c.fg,119);
  c.text(116,96,s.moving?"Moving":s.zeroed?"Zero set":"Level",Mini,c.accent,118);
  c.text(116,117,s.zeroed?"Del = Clear":"Enter = Calibrate",Mini,c.muted);return;
 }
}

static const char* statusClock(){
 const time_t stamp=time(nullptr);
 if(stamp<=1609459200)return "--:--";
 const unsigned minute=unsigned((int64_t(stamp)/60+profile.zone)%1440);
 const unsigned key=minute|(profile.clock24?2048u:0u)|(wall::approximate?4096u:0u);
 static uint16_t prior=0xffff;
 static char text[12];
 if(key!=prior){
  prior=key;
  unsigned hour=minute/60,offset=wall::approximate?1:0;
  if(offset)*text='~';
  clocktext::timeLabel(text+offset,hour,minute%60,profile.clock24);
 }
 return text;
}

#include "Launcher.inc"
#include "Panels.inc"
#include "Connections.inc"
#include "Device.inc"
#include "Preferences.inc"
void terminalView(){
  auto& c=scene;
  auto s=PShell::snapshot();
  if(s.editor){
   c.box(4,25,232,16,c.plate,4);
   c.box(4,116,232,16,mix(c.bg,c.accent,3),4);
  }
  for(int i=0;i<7;++i)c.text(8,33+i*15,s.lines[i],Mono,(s.editor&&i==0)||i==6?c.accent:c.fg,224);
  if(s.cursorX>=0&&s.cursorY>=0&&now%960<620)c.box(8+8*s.cursorX,27+15*s.cursorY,1,13,c.accent);
  }
void guestView(){
  auto& c=scene;
  auto s=PocketVM::snapshot();if(s.active!=vmID){c.text(120,78,native04::snapshot().unavailable?"Check microSD card":"Opening...",Body,c.muted,219,1);return;}
  for(int i=0;i<5;i++)c.text(12,42+17*i,s.lines[i],i==0?Bold:Body,i?c.fg:c.accent,218);
  c.hint(s.status[0]?s.status:"Del = Reset");return;}
void paint(){
 auto &c=scene;
 c.begin(profile.theme,profile.accent,profile.face);
 navigation.stamp(c,fromIntro||sunrise.remaining||audio::alarming()||gameLive());
 if(pager.moving&&(!profile.full||now-pager.start>=212))pager.moving=false;
 if(detail.moving&&(!profile.full||now-detail.start>=212))detail.moving=false;
 c.scrolling=page.p==System&&detail.moving&&!audio::alarming();
 if(audio::alarming()){

  if(page.p!=Receive){
   c.surface(8,8,224,119,19,mix(c.plate,c.accent,3),mix(c.plate,c.bg,6),mix(c.plate,c.accent,6));
   c.icon(24,36,2,45);
   if(alarms::durationMs){
    c.text(83,37,"Alarm",Nav,c.accent,135);
    const char *name=alarms::label[0]?alarms::label:"Wake up";
    c.text(82,60,name,width(name,Bold)>141?Nav:Bold,c.fg,142);
    const uint32_t elapsed=std::min(uint32_t(now-audio::bell.began),alarms::durationMs);
    c.box(83,81,130,4,mix(c.plate,c.muted,6),2);
    const int remaining=130-(elapsed*130)/alarms::durationMs;
    if(remaining)c.box(83,81,remaining,4,c.accent,2);
    c.text(120,106,"A = Dismiss    S = Snooze 5m",Nav,c.fg,207,1);
    return;
   }
   c.text(83,38,"Clock",Nav,c.accent,135);
   c.text(82,62,"Time is up",Hero,c.fg,142);
   for(int j=0;j<4;j++)c.box(84+32*j,82,27,4,j*25<audio::alarmPercent()?c.accent:mix(c.plate,c.muted,5),2);
   c.text(120,106,"A = Dismiss",Nav,c.fg,190,1);
   return;
  }
 }
 if(!messageTrip.sliding&&page.p==Search){find90::draw();return;}
 if(!messageTrip.sliding&&page.p==USBDrive){driveUI::draw();return;}
 if(!messageTrip.sliding&&page.p==PocketMusic){music::draw();return;}
 if(!messageTrip.sliding&&page.p==Passwords){passwords::draw();return;}
 if(!messageTrip.sliding&&page.p==SignalLab){signalLab::draw();return;}
 if(!messageTrip.sliding&&page.p==Astronomy){astro90::draw(c,now);return;}
 if(!messageTrip.sliding&&page.p==VoiceMemos){memos::draw();return;}
 if(!messageTrip.sliding&&page.p==Calculator){calc86::draw(c,now,profile.full);return;}
 if(!messageTrip.sliding&&musicPage(page.p)){
  if(musicDesk::restoring){
   c.arc(120,66,12,2,0,360,c.plate);
   c.arc(120,66,12,2,(now/3)%360,100,c.accent);
  }else sessions::find(page.p)->draw();
  return;
 }
 if(!messageTrip.sliding)if(auto g=sessions::game(page.p)){g->draw(c,now);return;}
 if(page.p==Welcome){
  const char* name=personalReady?greetingText(profile.name):bootName;
  if(profile.full)c.intro(name,now-started);
  else c.boot(name,1.f);
  return;
 }
 char t[64];
 if(messageTrip.sliding){
  c.status("Home",statusClock(),battery,wifiOn?(linked?strength:0):-1,keyhost::bleOn()?1+int(keyhost::bleConnected()):0,sensors::snapshot().hot,fuel.indicator());
  num=menuUsed=0;homeMenu();
  drawStrip({Home,messageTrip.tile,0},messageTrip.offset());
  c.scrolling=true;

  if(profile.full)c.luminance=uint8_t(lroundf(255*ease(now-messageTrip.at,115)));
  return;
 }
 const char* heading=afterIO::showing()?title(afterIO::action):
     (page.p==Terminal&&PShell::editing())?"Nano":comm50::air914::foreground()?"LoRa":title(page.p);
 if(page.p==Search){snprintf(t,sizeof t,"Find  %s",edit);heading=t;}

 if(page.p==System){drawSystem();c.box(0,0,240,23,c.bg);}
 const bool openingFolder=navigation.unfolding();
 if(!comm50::inThread())c.status(openingFolder?"":heading,statusClock(),battery,wifiOn?(linked?strength:0):-1,keyhost::bleOn()?1+int(keyhost::bleConnected()):0,sensors::snapshot().hot,fuel.indicator());
 if(afterIO::showing()){

  const uint32_t age=now-afterIO::since-afterIO::reveal;
  const int y=profile.full?41-int(lroundf(12*(1-ease(age,150)))):41;
  c.surface(8,y,224,52,12,mix(c.plate,c.accent,2),c.plate,mix(c.plate,c.accent,7));
  if(profile.full){
   c.arc(31,y+26,10,3,0,360,mix(c.plate,c.accent,4));
   c.arc(31,y+26,10,3,(age/3)%360,235,c.accent);
  }
  const int center=profile.full?136:120;
  c.text(center,y+17,"Waiting for storage",Nav,c.fg,178,1);
  c.text(center,y+35,"operation to complete...",Nav,c.fg,178,1);
  c.hint("Esc = Cancel");return;
 }
 menus();
 if(openingFolder)drawFolder();
 else if(launcher(page.p))drawHome();
 else if(auto app=sessions::find(page.p);app&&app->draw)app->draw();
 else if(page.p==Control)drawControls();
 else if(page.p==Bluetooth||page.p==Transport||page.p==Infrared||remote::screen())drawConnection();
 else if(page.p==Network)drawWifi();
 else if(page.p==ForgetBLE||page.p==ForgetConfirm)drawSavedDevices();
 else if(page.p==ExtDisplay&&external914::choosing())external914::draw();
 else if(page.p==Appearance||page.p==Sound)drawInspector();
 else if(page.p==Clock||page.p==Energy)drawDevice();
 else if(num){
  float p=ease(now-lastSlide,125);
  float bar=oldRow+(page.selected-page.top-oldRow)*p;
  constexpr int dx=0;
  c.box(6+dx,28+lroundf(bar*26),227,25,c.accent,6);
  for(int j=0;j<4&&j+page.top<num;j++){
   auto&r=rows[j+page.top];
   c.menu(j,bar,r.label,r.value[0]?r.value:nullptr,dx);
  }
  if(num>4){int h=104*4/num;c.box(236,28+page.top*(104-h)/(num-4),2,h,c.muted,1);}
 }else switch(page.p){
 case SetLevel:drawSetLevel();break;
 case Clear:drawClear();break;
 case Restart:
  c.text(120,50,"Restart Pocket?",Bold,c.fg,223,1);
  c.text(120,77,"Unsaved work will be lost",Nav,c.muted,227,1);
  c.hint("Enter = Restart    Esc = Cancel");break;
 case System:break;
 case Input:{
  if(field==Time){
   const bool trusted=wall::valid(time(nullptr))&&!wall::approximate;
   c.text(120,43,"Year   Month   Day        Hour   Min",Mini,c.muted,214,1);
   c.box(10,56,220,35,c.plate,9);
   char pattern[]="____-__-__   __:__"; int n=0;
   for(int j=0;pattern[j]&&edit[n];j++)if(pattern[j]=='_')pattern[j]=edit[n++];
   c.text(120,73,pattern,Mono,c.fg,205,1);
   if(trusted)c.text(120,102,"Time only? Enter four digits",Mini,c.muted,216,1);
   else c.text(120,102,"Local date and 24-hour time",Mini,c.muted,216,1);
   c.hint("Enter = Save    Del = Correct");break;
  }
  c.text(12,46,field==Password?ssid:field==Name?"Welcome screen":"Hidden network",Body,c.muted,212);
  c.box(9,63,222,31,c.plate,6);
  int n=strlen(edit),count=std::min(24,n);
  if(field==Password&&!reveal){memset(t,'*',count);t[count]=0;}
  else snprintf(t,sizeof t,"%s",edit+n-count);
  c.text(16,78,t,Mono,c.fg);c.box(17+count*8,71,1,14,c.accent);
  c.hint(field==Password?"Tab = Reveal    Enter = Join":"Enter = Save    Esc = Cancel");break;}
 case Receive:drawUpdate();break;
 case ResetGuest:
  c.text(120,58,"Reset this app?",Bold,c.fg,222,1);
  c.text(120,85,"Unsaved state will be lost",Body,c.muted,220,1);c.hint("Enter = Confirm    Esc = Cancel");break;
 default:break;
 }

 if(fromIntro&&page.p==Home){
  const uint32_t elapsed=now-lastTransition;
  const uint32_t revealMs=unlockReveal?165u:240u;
  if(elapsed>=revealMs){fromIntro=false;unlockReveal=false;}
  else{
   const float t=float(elapsed)/revealMs;
   const int alpha=lroundf(15*t*t*(3.f-2.f*t));
   for(int i=0;i<c.n;++i){
    auto &o=c.ops[i];
    if(o.type==4)o.start=(o.start*alpha+7)/15;
    else o.c=mix(c.bg,o.c,alpha);
   }
  }
 }
 if(audio::alarming()){
  c.box(4,113,232,22,c.plate,6);c.text(120,124,"Time is up    A = Dismiss",Nav,c.accent,224,1);
 }
}
void DeskNotice::draw(){
 auto& c=scene;
 c.begin(1,profile.accent,profile.face);
 const auto span=duration(),age=std::min(span,now-began);
 plateau=age>=enter;
 const float in=profile.full?ease(age,enter):1.f;
 const float out=profile.full?ease(span-age,exit):1.f;
 const float amount=std::min(in,out);
 if(kind==Charging){

  const int y=45+int(lroundf((1-in)*10-(1-out)*6));
  const int level=std::clamp(battery,0,100);
  const Color green=rgb(0x51e6a7);
  const float sweep=profile.full?ease(age,1020):1.f;
  const int arc=int(lroundf(3.6f*level*sweep));
  c.arc(120,y,27,4,0,360,rgb(0x21433e));
  c.arc(120,y,27,4,0,arc,green);

  for(int j=0;j<13;++j){
   int w=3+j*8/12;
   c.box(125-w-j/3,y-12+j,w,1,green);
   c.box(115+j/3,y+12-j,w,1,green);
  }
  c.text(120,y+45,"Charging started",Bold,c.fg,222,1);
  char pct[6];snprintf(pct,sizeof pct,"%d%%",level);
  c.text(120,y+65,pct,Body,green,100,1);
  c.luminance=uint8_t(lroundf(amount*255));
  return;
 }
 int y=41-int(lroundf(27*(1-in)+9*(1-out)));
 c.surface(10,y,220,53,13,mix(c.plate,c.accent,2),c.plate,mix(c.plate,c.accent,6));
 c.icon(21,y+10,iconFor(kind==Mail?Phone:Messages,0),33);
 const char* heading=kind==Friend?"New friend request":kind==Mail?"New voicemail":"New message";
 c.text(65,y+18,heading,kind==Friend?Nav:Bold,c.fg,156);
 const bool hidden=access50::locked()||!sender[0];
 char subtitle[28];
 if(hidden)snprintf(subtitle,sizeof subtitle,"Unlock to view");
 else snprintf(subtitle,sizeof subtitle,"From %s",sender);
 contacts::fit(65,y+36,subtitle,Nav,c.muted,155);
 if((kind==Text||kind==Friend)&&peer)c.text(120,y+71,hidden?"Enter = Unlock":"Enter = Open",Mini,c.muted,200,1);
 c.luminance=uint8_t(lroundf(amount*255));
}

static void drawDeskBattery(){
 auto& c=scene;
 c.begin(1,profile.accent,profile.face);
 const uint32_t age=std::min(lowBattery.duration(),now-lowBattery.shown);
 const float in=ease(age,cell::Warnings::deskRamp);
 const float out=ease(lowBattery.duration()-age,cell::Warnings::deskRamp);
 const int y=40+int(lroundf((1-in)*10-(1-out)*6));
 const Color red=rgb(0xff615f);

 c.box(80,y-20,74,40,red,10);
 c.box(83,y-17,68,34,c.bg,7);
 c.box(156,y-7,4,14,red,2);
 c.box(86,y-14,std::max(4,(62*lowBattery.level+50)/100),28,red,2);
 char label[6];snprintf(label,sizeof label,"%u%%",unsigned(lowBattery.level));
 c.text(119,y,label,Bold,c.fg,50,1);
 c.text(120,y+43,"Low battery",Bold,c.fg,222,1);
 c.text(120,y+65,"Please charge soon",Body,c.muted,222,1);
 c.luminance=uint8_t(lroundf(std::min(in,out)*255));
}
static void drawUnread(){
 auto& c=scene;
 if(c.n>94||c.used+42>=sizeof c.words)return;
 const uint32_t elapsed=now-unreadNotice.since;
 const auto t=std::min(elapsed,presence67::Nudge::duration-elapsed);
 const int y=profile.full?4-int(lroundf(39*(1-ease(t,presence67::Nudge::ramp)))):4;
 c.surface(5,y,230,32,11,mix(c.plate,c.accent,2),c.plate,mix(c.plate,c.accent,7));
 c.text(15,y+16,bannerRequest?"New friend request":"You have unread messages",Mini,c.fg,151);
 c.box(175,y+6,50,20,c.accent,6);
 c.text(200,y+16,"Enter",Mini,c.focus,45,1);
}
void drawFeedback(){
 auto& c=scene;
 if(c.n>97||c.used+strlen(message)+1>sizeof c.words)return;
 const unsigned elapsed=now-toastAt;
 const unsigned t=std::min(elapsed,apps::Notices::span-elapsed);
 int y=profile.full?int(lroundf(34*ease(t,apps::Notices::ramp)))-30:4;
 c.surface(4,y,232,29,10,mix(c.plate,c.accent,2),c.plate,mix(c.plate,c.accent,7));
 c.text(120,y+14,message,width(message,Nav)>215?Mini:Nav,c.fg,216,1);
}
int translate(uint8_t u,const Keyboard_Class::KeysState&s){
 bool editor=access50::text()||(!access50::active()&&!comm50::overlay()&&(((page.p==Messages||page.p==Phone||page.p==Inbox)&&comm50::text())||((page.p==Calendar||page.p==Contacts||page.p==Reminders)&&sessions::find(page.p)->text())||(page.p==SignalLab&&signalLab::text())||(page.p==Passwords&&passwords::text())||(page.p==PocketMusic&&music::text())||(page.p==Calculator&&calc86::text())||page.p==Search||(page.p==Astronomy&&astro90::text())||(page.p==VoiceMemos&&memos::text())||(page.p==MusicStudio&&studio::text())||(page.p==Notes&&notes::editing())||(page.p==Terminal&&PShell::editing())));
 bool text=!comm50::overlay()&&(access50::text()||editor||page.p==Terminal||page.p==Input||page.p==Clear||(page.p==Compass&&bearing::editing())||(page.p==Timer&&instruments::alarmText()));

 if(editor){

  const bool invite=!access50::active()&&comm50::text()&&comm50::view().screen==comm50::Invite;
  if(!access50::active()&&comm50::text()&&comm50::view().screen==comm50::Servers&&(u==55||u==81))return '.';
  if(invite||s.fn||s.opt||s.shift){
   if(u==82||u==51)return s.shift?':':';';
   if(u==81||u==55)return s.shift?'>':'.';
   if(u==80||u==54)return s.shift?'<':',';
   if(u==79||u==56)return s.shift?'?':'/';
  }
  if(u==51)return s.ctrl?int(PShell::PGUP):int(PShell::UP);
  if(u==55)return s.ctrl?int(PShell::PGDN):int(PShell::DOWN);
  if(u==54)return PShell::LEFT;
  if(u==56)return PShell::RIGHT;
  if(s.ctrl&&u>=4&&u<=29&&page.p==Terminal){
   switch(u-3){
    case 1:case 3:case 5:case 11:case 15:case 19:case 21:case 23:case 24:return u-3;
    case 16:return PShell::PGUP;case 14:return PShell::PGDN;
    default:return 0;
   }
  }
 }
 if(u==41||(!text&&u==53)||(u==53&&!s.shift&&!s.opt))return Escape;
 if(u==40)return Enter;if(u==43)return Tab;if(u==42)return 8;
 if(u==76)return PShell::DELKEY;
 if(u==82||(!text&&u==51))return s.ctrl?int(PShell::PGUP):int(PShell::UP);
 if(u==81||(!text&&u==55))return s.ctrl?int(PShell::PGDN):int(PShell::DOWN);
 if(u==80||(!text&&u==54))return PShell::LEFT;
 if(u==79||(!text&&u==56))return PShell::RIGHT;
 if(s.ctrl&&u==29&&page.p==Calculator)return 26;
 if(s.ctrl&&u==22&&(page.p==Calculator||page.p==MusicStudio||page.p==Notes||page.p==Calendar||page.p==Reminders||page.p==Contacts))return 19;
 if(s.ctrl&&u==6)return 3;
 if(s.ctrl&&u==4)return 1;
 if(s.ctrl&&u==8)return 5;
 if(s.ctrl&&u==24)return 21;
 if(s.ctrl&&u==19)return PShell::PGUP;
 if(s.ctrl&&u==17)return PShell::PGDN;
 for(auto pt:M5Cardputer.Keyboard.keyList()){
  KeyValue_t a=M5Cardputer.Keyboard.getKeyValue(pt);uint8_t p=a.value_first;
  if(p>=32&&p<127&&p!=KEY_ENTER&&p!=KEY_BACKSPACE&&p!=KEY_TAB&&(_kb_asciimap[p]&127)==u)return s.shift?a.value_second:p;
 }
 return 0;
}
void boost(){
 int mhz=sensors::snapshot().hot?160:240;
 if(getCpuFrequencyMhz()!=mhz)setCpuFrequencyMhz(mhz);
}
bool wake(bool retake=false){
 const uint32_t limit=timeouts[profile.timeout],elapsed=now-lastKey;
 liftwake::stop();
 if(blank){
  adaptive912::beforeOutput();
  if(!resetRequired&&!comm50::overlay()&&!access50::active())armNotices();
  sunrise.begin(now,(deskNotice.kind||lowBattery.glance())?idle::FadeMs/2:idle::FadeMs);
  if(lowBattery.glance())lowBattery.visible=false;
 }
 else if(!sunrise.remaining&&limit&&!interactive()&&elapsed>limit)
  sunrise.begin(now,retake?displayedDim:elapsed-limit);
 lastKey=now;boost();dirty=true;
 if(blank){blank=false;return true;}return false;
}
#include "Depletion.inc"
#include "Standby.inc"
void input(){

 auto keyWake=[](){access50::pendingLock=false;return wake();};
 static bool held=false,longPress=false,ignoreLaunchA=false;
 static uint32_t began=0;
 static KeyBits prev;static uint32_t across=0,soft=0;static int axis=0;static bool falling=false;static int repeat=0;static uint32_t due=0,repeatStart=0;
 auto&s=M5Cardputer.Keyboard.keysState();
 bool pressed=digitalRead(0)==LOW;

 if(standby::keyLatched&&standby::draining){
  held=longPress=false;repeat=axis=0;falling=false;prev={};
  if(!pressed&&M5Cardputer.Keyboard.keyList().empty()&&s.hid_keys.empty()&&now-standby::resumed>=35)
   standby::keyLatched=standby::draining=false;
  return;
 }
 if(audio::alarming()||planner::ringing()){

  bool down=false,snooze=false;
  for(auto u:s.hid_keys){if(u==4)down=true;if(u==22)snooze=true;}
  if(down&&!prev[4])onKey('a');
  else if(snooze&&!prev[22])onKey('s');
  prev.set(4,down);prev.set(22,snooze);
  held=false;repeat=axis=0;falling=false;
  standby::draining=true;standby::resumed=now;
  return;
 }
 if(lowBattery.finalAlert()||lowBattery.glance()){

  if(pressed||!s.hid_keys.empty()||!M5Cardputer.Keyboard.keyList().empty()){
   keyWake();standby::draining=true;standby::resumed=now;
  }
  held=false;repeat=axis=0;falling=false;
  return;
 }
 if(sessions::frozen!=Welcome&&!comm50::overlay()){

  prev={};
  for(auto u:s.hid_keys)if(u<128)prev.set(u);
  held=pressed;longPress=pressed;repeat=axis=0;falling=false;
  return;
 }
 if(standby::draining){

  held=longPress=false;repeat=axis=0;falling=false;prev={};
  if(!pressed&&(pocketboard::classic()||digitalRead(11)!=LOW)&&M5Cardputer.Keyboard.keyList().empty()&&
     s.hid_keys.empty()&&now-standby::resumed>=35)standby::draining=false;
  return;
 }
 if(afterIO::waiting()&&!comm50::overlay()&&!access50::active()){

  bool cancel=false;
  for(auto u:s.hid_keys)if(u<128&&!prev[u]&&translate(u,s)==Escape)cancel=true;
  prev={};
  for(auto u:s.hid_keys)if(u<128)prev.set(u);
  held=longPress=pressed;repeat=axis=0;falling=false;
  if(cancel){afterIO::cancel();play(Back);standby::draining=true;standby::resumed=now;}
  return;
 }

 if(page.p==Welcome&&(pressed||!s.hid_keys.empty()||!M5Cardputer.Keyboard.keyList().empty())){
  home();lastKey=now;standby::draining=true;standby::resumed=now;return;
 }
 if(blank&&deskNotice.visiblePeer&&!comm50::overlay()&&
    now-deskNotice.began<deskNotice.duration()&&!resetRequired){
  for(auto u:s.hid_keys)if(u==40&&!prev[40]){
   keyWake();messageTrip.select(deskNotice.visiblePeer,deskNotice.visibleOrdinal,deskNotice.visibleRequest);
   sunrise.begin(now,2900);routeMessage();
   standby::draining=true;standby::resumed=now;return;
  }
 }
 if(blank&&!pressed&&!M5Cardputer.Keyboard.keyList().empty()){
  keyWake();standby::draining=true;standby::resumed=now;return;
 }
 const bool capture=driveLocked()||music::exclusive()||messageTrip.pending||resetRequired||comm50::hostBusy()||comm50::overlay()||access50::active()||comm50::exclusive();
 if(capture){
  if(pressed&&blank&&!held)keyWake();
  held=pressed;longPress=true;
  pressed=false;
 }
 if(pressed&&!held){
  held=true;began=now;longPress=keyWake();repeat=0;
  if(!longPress&&(remote::screen()||page.p==Transport||page.p==Infrared)){
   remote::menu();longPress=true;axis=0;falling=false;
   standby::draining=true;standby::resumed=now;return;
  }
  if(busyPage()){home();longPress=true;}
 }
 if(!capture&&pressed&&held&&!longPress&&now-began>=350){
  longPress=true;
  if(page.p==Control)back();else if(page.p!=Welcome&&page.p!=Pairing&&page.p!=Input&&page.p!=ResetGuest)push(Control);
  else home();play(Select);
 }
 if(!capture&&!pressed&&held){
  if(!longPress&&now-began>=18){
   if(page.p==Inbox)back();else openPage(Inbox,false);
   play(Select);
  }
  held=false;
 }
 KeyBits curr;
 bool editor=access50::text()||(!access50::active()&&!comm50::overlay()&&(((page.p==Messages||page.p==Phone||page.p==Inbox)&&comm50::text())||((page.p==Calendar||page.p==Contacts||page.p==Reminders)&&sessions::find(page.p)->text())||(page.p==SignalLab&&signalLab::text())||(page.p==Passwords&&passwords::text())||(page.p==PocketMusic&&music::text())||(page.p==Calculator&&calc86::text())||page.p==Search||(page.p==Astronomy&&astro90::text())||(page.p==VoiceMemos&&memos::text())||(page.p==MusicStudio&&studio::text())||(page.p==Notes&&notes::editing())||(page.p==Terminal&&PShell::editing())));
 for(auto u:s.hid_keys)if(u<128){

  if(editor){if(u==82)u=51;else if(u==81)u=55;else if(u==80)u=54;else if(u==79)u=56;}
  curr.set(u);
 }
 if(capture){
  repeat=0;axis=0;falling=false;
  if(comm50::overlay())comm50::spaceHeld(curr[44]);
  if(int u=curr.edge(prev)){
   int k=translate(u,s);
   if(k&&!keyWake())onKey(k);
  }
  prev=curr;
  return;
 }
 if(remote::live()){
  if(remote::waitRelease){
   if(s.hid_keys.empty()&&!s.modifiers&&!s.ctrl&&!s.fn&&!s.opt&&M5Cardputer.Keyboard.keyList().empty())
    remote::waitRelease=false;
  }
  if(!remote::waitRelease&&remote::present){remote::slides(s);}else if(!remote::waitRelease&&!remote::mouse){
   keyhost::report(s.modifiers|(s.opt?8:0),s.hid_keys.data(),s.hid_keys.size());
   if(!s.hid_keys.empty())lastKey=now;
  }
  repeat=axis=0;prev=curr;return;
 }
 const bool actionBefore=page.p==Bricks||page.p==Miso;
 for(int u=curr.edge(prev);u;u=curr.edge(prev,u+1)){
  int k=translate(u,s);if(!k)continue;
  repeat=0;if(keyWake())break;
  onKey(k);
  if(blank){

   standby::draining=true;standby::resumed=now;
   return;
  }
  if(!sessions::game(page.p)&&((k>=PShell::UP&&k<=PShell::RIGHT)||k==8)){
   repeat=u;repeatStart=now;due=now+395;
  }
 }
 if(!curr[4])ignoreLaunchA=false;
 else if(!actionBefore)ignoreLaunchA=true;
 if(page.p==MusicStudio){
  uint32_t letters=0;
  for(int i=0;i<26;++i)if(curr[4+i])letters|=1u<<i;
  studio::held(letters,s.shift,s.ctrl,now);
 }
 if(page.p==Marble)marble::held(int(curr[56]||curr[79])-int(curr[54]||curr[80]),int(curr[55]||curr[81])-int(curr[51]||curr[82]));
 if(page.p==Miso)miso::held(curr[54]||curr[80],curr[56]||curr[79],curr[55]||curr[81],curr[4]&&!ignoreLaunchA,curr[22]);
 if(page.p==Bricks)prism::hold(int(curr[22]||curr[56]||curr[79])-int((curr[4]&&!ignoreLaunchA)||curr[54]||curr[80]));

 if(page.p==Tetroid&&flux::playing()){
  int move=int(curr[56]||curr[79])-int(curr[54]||curr[80]);
  if(axis!=move){axis=move;across=now+145;}
  else if(axis&&int32_t(now-across)>=0){
   flux::key(axis<0?PShell::LEFT:PShell::RIGHT,now);across=now+46;dirty=true;
  }
  bool down=curr[55]||curr[81];
  if(falling!=down){falling=down;soft=now+47;}
  else if(falling&&int32_t(now-soft)>=0){flux::key(PShell::DOWN,now);soft=now+46;dirty=true;}
 }else{axis=0;falling=false;}
 if(repeat&&!curr[repeat])repeat=0;
 if(repeat&&int32_t(now-due)>=0){
  int k=translate(repeat,s);
  if((k>=PShell::UP&&k<=PShell::RIGHT)||k==8){keyWake();if(k!=PShell::DOWN||!comm50::repeatDown(now-repeatStart))onKey(k);}
  else repeat=0;
  due=now+85;
 }
 prev=curr;
}

static uint32_t bootQuietSince=0;
static bool drainingBoot=false;
void startFilesWhenQuiet(){
 if(!bootAudioPending)return;
 const uint32_t t=millis();
 const bool queued=audio::queued==Chime||audio::samplePending||audio::ramp.busy();
 const bool playing=!audio::alarming()&&M5.Speaker.isPlaying(0);
 if(uint32_t(t-started)<ui::Scene::introMs+1000u){
  if(queued||playing){drainingBoot=false;return;}
  if(!drainingBoot){drainingBoot=true;bootQuietSince=t;}
  if(uint32_t(t-bootQuietSince)<audio::drainMs||page.p==Welcome)return;
 }
 bootAudioPending=false;
 syncBootName();
 access50::startFiles();
}

static void personalStart(){
 if(personalReady||!vault50::usable()||access50::writing()||resetRequired)return;
 personalReady=true;
 const int synced=profile.zone;
 readProfile();
 if(wall::received&&profile.zone!=synced){profile.zone=synced;modified();}
 gain();
 adaptive912::load();
 syncBootName();
 alarms::begin();
 depletion::resumeTimers();
}
void start(){
 depletion::early();
 vault50::prepareBoot();
 PUpdate::prepareUsb();
 Serial.begin(115200);Serial.enableReboot(false);
 auto cfg=M5.config();

 cfg.fallback_board=m5::board_t::board_unknown;
 cfg.internal_mic=false;cfg.internal_spk=false;
 cfg.internal_imu=true;cfg.external_display_value=0;cfg.output_power=false;cfg.internal_rtc=false;
 M5.Display.setBrightness(0);
 if(!pocketboard::probeDisplay()){delay(500);esp_restart();}
 M5.begin(cfg);
 pocketboard::detect();
 if(depletion::keyWake)depletion::filterEdge();
 M5Cardputer.begin(cfg,true);
 if(pocketboard::adv())cap914::early();
 pinMode(0,INPUT_PULLUP);
 depletion::postBoot();
 sleepclock::onPower=depletion::standbySample;
 maintenance::boot();
 audio::noticeVolume=audio::callVolume=0;
 unreadNotice.clear();messageTrip={};personalReady=resetRequired=false;load();access50::begin();gain();const auto startup=audio::prime();
 sensors::begin();screen::begin();keyhost::begin();PocketScheduler::startSampling();
 audio::settle(startup);
 now=started=lastKey=millis();wall::restore();
 sleepclock::onMaintenance=adaptive912::maintenance;
 personalStart();
 bootAudioPending=profile.boot&&profile.chime&&profile.volume;
 drainingBoot=false;
 if(!profile.boot)home();else if(bootAudioPending)play(Chime,profile.full);
 access50::startFiles();
}
int brightness(int p){
 p=std::clamp(p,1,100);

 return std::max(10+3*p/10,3+(p*p*252)/10000);
}

struct AttachSound {
 bool pending=false;
 uint32_t since=0;
 void observe(bool known,uint8_t before,uint8_t after){
  if(!after){
   pending=false;
   if(audio::queued==audio::chargeCue)audio::queued=-1;
   if(deskNotice.kind==DeskNotice::Charging){deskNotice.kind=DeskNotice::None;dirty=true;}
  }else if(known&&!before&&after==1&&page.p!=Welcome&&
           !audio::alarming()&&!bootAudioPending){
   adaptive912::beforeOutput();
   if(blank&&!deskNotice.kind&&!comm50::overlay()&&!planner::ringing())
    deskNotice.show(DeskNotice::Charging,"",true);
   pending=audio::noticeVolume!=0;since=now;
  }
 }
 void tick(){
  if(!pending)return;
  if(!audio::noticeVolume||now-since>=1400||audio::alarming()||page.p==Welcome||
     page.p==Receive||page.p==Clear||page.p==Restart||!fuel.supply){
   pending=false;return;
  }

  if((blank&&(now-since<100||storage::busy()))||audio::queued>=0||audio::samplePending||audio::ramp.busy()||
     M5.Mic.isRunning()||M5.Speaker.isPlaying(0)||lowBattery.visible||
     gameSaving()||(arcade::busy()&&!arcade::staged())||
     (audio::started&&uint32_t(millis()-audio::startTime)<audio::minGap))return;
  audio::queued=audio::chargeCue;
  pending=false;
 }
} attachSound;
void powerTick(bool fading,bool rising){
 static bool wasHost=false,wasBlank=false;
 static cell::HostResume link;
 static unsigned confirm=0;
 const bool checking=blank&&restBattery.checking;
 const bool waking=wasBlank&&!blank;
 const bool recheck=checking&&restBattery.first;
 restBattery.first=false;
 wasBlank=blank;
 const bool usb=link.live(now,waking||recheck,keyhost::usbConnected(),[](){
  return uint16_t(USB_DWC.dsts_reg.soffn);
 });
 if(waking||usb!=wasHost||int32_t(now-nextBattery)>=0){
  wasHost=usb;

  if(waking)confirm=2;
  if(blank)confirm=0;
  nextBattery=now+(checking?180:blank?(lowBattery.visible?1000:5000):confirm?180:1000);
  if(confirm)--confirm;
  auto &power=M5.Power;
  int a=power.getBatteryVoltage(),b=power.getBatteryVoltage(),c=power.getBatteryVoltage();
  int old=battery,oldV=mv;
  const bool known=fuel.samples!=0;
  uint8_t state=fuel.indicator(),supply=fuel.supply;
  bool settled=blank?(standby::policy.black&&now-standby::policy.since>=15000):!fading&&!rising;
  depletion::sample(cell::median(a,b,c));
  const int reading=cell::median(a,b,c);
  fuel.sample(now,reading,usb,settled&&page.p!=Welcome,waking||recheck,audio::alarming());
  if(checking)restBattery.corroborate(now,reading,fuel);

  if(blank&&settled&&!checking&&!fuel.host&&!fuel.supply&&critical::valid(reading)&&
     (fuel.rising||reading>=fuel.baseline+44))nextBattery=now+180;
  attachSound.observe(known,supply,fuel.supply);
  battery=fuel.percent;mv=fuel.voltage;
  if(battery>=0&&battery!=old)keyhost::battery(battery);
  if(!known&&depletion::recovering&&depletion::cable.rest.on&&fuel.samples&&
     cell::median(a,b,c)>=critical::Resume-100&&!usb){
   int recovered=cell::median(a,b,c);

   fuel.source(true,now,recovered,recovered-60);fuel.credible=true;
   supply=fuel.supply;
  }
  if(page.p==Clear||state!=fuel.indicator()||old!=battery||((page.p==System||page.p==Energy)&&mv!=oldV))dirty=true;
 }
 const bool wasVisible=lowBattery.visible;
 const bool available=(blank||(!fading&&!rising)||lowBattery.visible)&&
                      !audio::alarming()&&!planner::ringing()&&page.p!=Welcome&&
                      page.p!=Receive&&page.p!=Clear&&page.p!=Restart&&!fromIntro;
 if(lowBattery.update(now,fuel,available,blank)){
  adaptive912::beforeOutput();
  dirty=true;
  pendingPowerCue=audio::noticeVolume!=0;
  if(blank)nextBattery=now+1000;
 }
 restBattery.finish(blank,lowBattery.visible,now);
 if(!lowBattery.visible||!audio::noticeVolume){
  pendingPowerCue=false;
  if(audio::batteryCue(audio::queued))audio::queued=-1;
 }
 if(wasVisible&&!lowBattery.visible)dirty=true;
 if(pendingPowerCue&&!M5.Mic.isRunning()&&!audio::samplePending&&audio::queued<0&&
    !M5.Speaker.isPlaying(0)&&(!audio::started||now-audio::startTime>=audio::minGap)){
  audio::queued=lowBattery.finalAlert()?audio::lastCue:audio::powerCue;
  pendingPowerCue=false;
 }
 attachSound.tick();
}
static bool movingScene(){
 return !blank&&(navigation.duration||pager.moving||detail.moving||fromIntro||
    messageTrip.sliding||planner::route.phase||now-lastSlide<180||now-lastTransition<180);
}
void iteration(){
 const uint32_t turnStart=uint32_t(esp_timer_get_time());
 auto& sched=PocketScheduler::focus;
 auto& bus=PocketScheduler::signals;
 now=millis();M5Cardputer.update();
 static bool sawCard=false;
 if(!sawCard&&storage::ready()){
  sawCard=true;external914::detect();now=millis();dirty=true;
  comm50::air914::detected();
 }
 keyhost::update();
 if(page.p==Receive){
  PUpdate::tick();
  if(PUpdate::snapshot().state==PUpdate::Idle){
   back();lastKey=now;
  }
 }
 if(page.p==Clear&&(now-lastKey>=30000||audio::alarming()))back();

 const bool unlocking=access50::locked()&&access50::writing();
 access50::tick();

 access50::checkLock();
 personalStart();
 if(unlocking&&!access50::active()&&!resetRequired&&!messageTrip.pending)armNotices();
 if(unlocking&&!access50::active()&&page.p==Home&&profile.full&&!blank&&
    !comm50::overlay()&&!audio::alarming()){
  lastTransition=now;
  fromIntro=unlockReveal=true;
 }

 const bool authenticating=access50::writing()&&!comm50::overlay()&&
                           !audio::alarming()&&!lowBattery.visible&&!blank;

 auto& capacity=PocketScheduler::load;
 auto& traffic=PocketScheduler::linkBudget;
 const unsigned audioRisk=PocketAudio::risk(turnStart);
 const bool protecting=bus.audio(now);

 if(!blank&&(!M5Cardputer.Keyboard.keyList().empty()||digitalRead(0)==LOW))
  sched.lastInput=now;

 const bool playback=music::active();
 const auto plan=sched.decide(capacity,now,turnStart,!blank,!blank&&now-sched.lastInput<110,
                             playback?std::max(1u,audioRisk):audioRisk,traffic.remote(),protecting);
 const auto demand=plan&3u;
 traffic.publish(demand);
 PocketScheduler::foregroundPriority(!playback&&!authenticating&&(plan&PocketScheduler::Load::raised)!=0);
 if(personalReady&&vault50::usable()&&!bootAudioPending&&storage::ready()&&!busyPage()){
  const bool over=comm50::overlay();

  if(net50::pending()){
   if(!sched.warm(now))boost();
   sched.touch(now);
  }
  const bool moving=movingScene();
  const bool slidingIn=(displayedDim&&deskNotice.kind&&now-deskNotice.began<DeskNotice::enter)||
                       (message[0]&&profile.full&&now-toastAt<apps::Notices::ramp);
  const bool wait=sched.holdSound(now,moving||audioRisk>=2||sched.nearDraw(turnStart,bus),slidingIn,bus.writing.load()!=0);
  comm50::tick(access50::locked(),!comm50::exclusive()&&
    (moving||demand>=1),wait);
  if(over!=comm50::overlay()){
   standby::draining=true;standby::resumed=now;
   remote::pause();
   dirty=true;
  }
  if(comm50::ringing()&&blank)wake();
  if(comm50::exclusive())lastKey=now;
 }
 if(page.p==Nimori){
  nimori::context(profile.zone,fuel.supply,profile.volume,profile.full);
  const bool blocked=comm50::overlay()||comm50::exclusive()||voice50::active();
  const bool wasParked=nimori::waiting();
  nimori::interrupt(blocked,now);
  if(wasParked&&!nimori::waiting())dirty=true;
 }
 if(page.p==Marble){
  bool stopped=blank||comm50::overlay()||comm50::exclusive()||voice50::active()||access50::active()||
               audio::alarming();
  if(marble::interrupt(stopped,now))dirty=true;
 }
 routeMessage();
 contacts::tick();
 notes::tick(now,page.p!=Restart&&page.p!=Receive&&page.p!=Clear);
 if(sessions::next!=Welcome){
  if(page.p!=sessions::from||blank)sessions::cancel();
  else if(now-sessions::since>=5000){
   sessions::cancel();toast(native04::snapshot().unavailable?"Check microSD card":"Waiting for memory");
  }else if(!audio::alarming()&&sessions::pin(sessions::next)){
   Page dest=sessions::next;bool warm=sessions::resume;sessions::next=Welcome;
   openPage(dest,warm);find90::apply();
  }
 }
 find90::drain();
 routeDay();
 sessions::park();
 remote::tick();
 if(audio::alarming()||!(page.p==Receive&&PUpdate::snapshot().state==PUpdate::Restarting))input();
 if(afterIO::waiting())afterIO::poll();
 if(page.p==Calculator)dirty|=calc86::tick(now);
 if(musicPage(page.p)){musicDesk::step();musicDesk::refill();}
 if(musicDesk::engaged())lastKey=now;
 if(!blank&&!comm50::overlay()&&!access50::active()&&sessions::frozen==Welcome&&
    ((page.p!=Nimori&&page.p!=Marble)||(!audio::alarming()&&!lowBattery.visible&&!planner::ringing()))&&
    !((audio::alarming()||lowBattery.visible)&&gameSaving())&&
    !(gameStory()&&(audio::alarming()||lowBattery.visible||planner::ringing()))){
  if(auto g=sessions::game(page.p);g&&g->tick(now))dirty=true;
 }
 if(gameLive()||gameStory())lastKey=now;
 bool motion=page.p==Level||page.p==SetLevel||page.p==Compass;
 const bool visibleMotion=motion&&(!blank||liftwake::finishing(now));
 const uint32_t inactivity=now-lastKey;
 const uint32_t timeout=timeouts[profile.timeout];

 const bool scheduledLift=timeout&&!interactive()&&inactivity>=timeout-std::min(3000u,timeout);
 liftwake::share(visibleMotion&&liftEnabled()&&(blank||scheduledLift));
 const bool commission=launcher(page.p)&&!blank&&inactivity>=6000&&inactivity<15000&&
    !liftwake::active()&&!audio::alarming()&&!wall::invited&&!scanning&&!joining;
 const bool tracking=remote::motionActive();
 sensors::pointer(tracking?remote::motion():nullptr);
 const bool rolling=page.p==Marble&&marble::motion();
 const bool labVisible=page.p==SignalLab&&!blank&&!access50::active()&&!comm50::overlay()&&
     !comm50::exclusive()&&!planner::ringing()&&!audio::alarming()&&!lowBattery.visible;
 const bool survey=labVisible&&signalLab::survey();
 sensors::update(visibleMotion||tracking||rolling||survey,page.p==Compass||tracking||rolling||survey,commission);
 if(page.p==SignalLab){
  dirty|=signalLab::tick(labVisible);
  if(labVisible&&signalLab::awake())lastKey=now;
 }
 if(tracking)remote::sendMotion();
 if(page.p==Compass&&!blank)updateCompass();
 if(page.p==Astronomy&&!blank){compassTime();dirty|=astro90::tick(now,profile.clock24);}
 serviceNetwork();if(personalReady)windows50::tick();
 if(background.any()&&!busyPage()&&!audio::alarming())
  background.dispatch(esp_timer_get_time(),!blank,linked,joining||radios::wifi.active||radios::joinReq.active);

 const bool protectGame=gameWindow.protect()||bus.audio(now)||audioRisk>=2;
 if(!bootAudioPending&&(!wall::invited||wall::explicitRequest||baseReady))
  wall::update(busyPage()||page.p==Typing||gameLive(),protectGame);
 instruments::motion(profile.full);
 if(personalReady&&alarms::tick(bootAudioPending,driveLocked())){
  if(voice50::active()){comm50::hangup();voice50::stop();}
  if(gameLive()&&page.p!=Nimori){
   sessions::pauseForNotice(false);sessions::game(page.p)->back(now);
  }
  remote::pause();
  wake();audio::startAlarm(alarms::tone,alarms::durationMs);
 }
 if(personalReady&&planner::service((!access50::active()||planner::ringing())&&!comm50::exclusive()&&!audio::alarming()&&!bootAudioPending&&page.p!=Welcome&&
   !busyPage()&&!gameSaving()&&!lowBattery.visible)){
  remote::pause();
  wake();
 }
 if(planner::ringing())lastKey=now;
 const int levelBefore=audio::alarmPercent();
 if(page.p==Nimori){
  int v=nimori::takeVolume();
  if(v>=0&&v!=profile.volume){profile.volume=v;adaptive912::manual(1);gain();modified();}
 }
 const bool audible=(page.p==Nimori||page.p==Marble)&&!blank&&!access50::active()&&!comm50::exclusive()&&
    !comm50::overlay()&&!planner::ringing()&&!lowBattery.visible&&(page.p!=Nimori||!nimori::waiting())&&!audio::alarming();
 musicDesk::mix();
 if(page.p==Marble&&!audible)marbleAudio::pump(false);
 if(page.p==VoiceMemos){
  dirty|=memos::tick(blank||comm50::overlay()||access50::active()||audio::alarming()||planner::ringing()||lowBattery.visible);
  if(memos::active())lastKey=now;
 }
 if(page.p==PocketMusic)music::tick();
 if(page.p==USBDrive)driveUI::tick();
 if(!musicDesk::owner())audioTick(audible);
 if(page.p==Nimori)nimAudio::pump(audible);
 if(page.p==Marble&&audible)marbleAudio::pump(true);
 if(levelBefore!=audio::alarmPercent())dirty=true;
 if(audio::alarming())lastKey=now;
 if(page.p==Welcome&&now-started>=(profile.full?ui::Scene::introMs:850u)){
  lastKey=now;home();fromIntro=profile.full;
 }
 startFilesWhenQuiet();access50::startFiles();
 if(!bootAudioPending&&!baseReady&&now-started>3000&&screen::available()&&pocketboard::supported()){
  PUpdate::confirmBoot();baseReady=true;
 }
 if(!protectGame&&!bus.audio(millis())&&changed&&now-changedAt>800&&now-lastKey>200)save();

 uint32_t idle=now-lastKey,limit=timeouts[profile.timeout];
 uint32_t fading=limit&&!interactive()&&!blank&&idle>=limit?idle-limit:0;
 if(fading>=idle::FadeMs){
  blank=true;dirty=true;

  if(changed)save();
 }
 if(page.p==Passwords)passwords::tick();
 if(blank){
  sunrise.clear();
  if(limit&&!standby::policy.black)access50::dark();
 }

 const bool watch=liftEnabled()&&!sensors::snapshot().crtBusy&&
     (blank||(scheduledLift&&idle==inactivity&&!audio::alarming()));
 if(liftwake::poll(now,watch,blank)&&(blank||fading)){

  wake(true);idle=fading=0;
 }
 if(standby::check(limit)){
  if(!access50::active()&&!resetRequired&&!comm50::overlay())armNotices();
  bus.frame(0,false);sched={};capacity.publish(0);traffic.publish(0);
  PocketScheduler::foregroundPriority(false);
  sunrise.begin(now);return;
 }
 const bool rising=sunrise.remaining>0;
 if(rising){fading=sunrise.phase(now);dirty=true;}
 const bool levelsActive=!blank&&!rising&&!fading&&baseReady&&personalReady&&!bootAudioPending&&
   !resetRequired&&page.p!=Welcome&&!busyPage()&&!access50::active()&&!lowBattery.visible&&
   !audio::alarming()&&!planner::ringing()&&!comm50::overlay()&&!comm50::exclusive()&&!voice50::active();
 if(levelsActive&&!changed&&(adaptive912::retryDue()||adaptive912::pendingSave())&&now-lastKey>200&&
    !music::active()&&!musicDesk::owner()&&!memos::active()&&
    !protectGame&&!bus.audio(millis())&&vault50::usable())adaptive912::commit();
 adaptive912::tick(levelsActive,levelsActive&&!music::active()&&!musicDesk::owner()&&!memos::active()&&
   page.p!=Nimori&&page.p!=Marble&&page.p!=Metronome&&page.p!=Tuner&&page.p!=SoundLab);
 static int64_t nextDraw=0;static uint32_t lastDraw=0;
 if(showingTasks()){
  if(blank)processes::leave();
  else if(processes::tick(now)){
   page.top=std::min(page.top,details(TasksTab)-1);dirty=true;
  }
 }
 if(showingStorage()){
  refreshMedia();
  static bool wasBusy=false;
  const bool inProgress=storage::busy();
  if((wasBusy&&!inProgress)||(inProgress&&!blank&&now-lastDraw>=250))dirty=true;
  wasBusy=inProgress;
 }
 static uint32_t lastZoom=0;
 static int lastBle=-1;
 int bt=keyhost::bleOn()?1+int(keyhost::bleConnected()):0;
 if(bt!=lastBle){dirty=true;lastBle=bt;}
 powerTick(fading!=0,rising);
 const bool glance=deskNotice.tick(lowBattery.visible||planner::ringing()||audio::alarming()||comm50::overlay());
 if(personalReady){depletion::captureCountdown();depletion::stable();}
 sessions::pauseForNotice((comm50::overlay()||lowBattery.visible||planner::ringing())&&!audio::alarming());
 const bool edge=sched.waiting&&sched.nearDraw(uint32_t(esp_timer_get_time()),bus);
 const bool hold=sched.holdBanner(now,movingScene()||audioRisk>=2||edge);
 const bool showInfo=!driveLocked()&&feedback(hold||unreadNotice.visible||messageTrip.pending);
 const bool noticeAllowed=!music::exclusive()&&!quietMode()&&!messageTrip.pending&&!blank&&!access50::active()&&!resetRequired&&!busyPage()&&
   !comm50::overlay()&&!audio::alarming()&&!planner::ringing()&&!lowBattery.visible&&
   !comm50::app(page.p)&&page.p!=Welcome&&!remote::screen()&&!showInfo;
 const bool loaded=comm50::root&&comm50::root->loaded;
 const uint32_t invitation=loaded?comm50::root->invitation:0;
 if(requestOnHome&&loaded&&!blank&&!access50::active()&&!invitation)requestOnHome=false;
 if(requestOnHome&&noticeAllowed&&page.p==Home&&invitation&&!unreadNotice.visible){
  unreadNotice.arm(now);requestOnHome=false;
 }
 if(!unreadNotice.visible)bannerRequest=page.p==Home?invitation:0;
 const bool pendingNotice=bannerRequest?(page.p==Home&&bannerRequest==invitation):comm50::badge(Messages)>0;
 if(unreadNotice.update(now,noticeAllowed,pendingNotice,loaded))dirty=true;
 if(!hold&&!comm50::cuePending())sched.waiting=false;
 const bool sliding=showInfo&&profile.full&&(now-toastAt<apps::Notices::ramp||now-toastAt>=apps::Notices::span-apps::Notices::ramp);
 bool timerLive=page.p==Timer&&instruments::activeTimer()&&!blank;
 bool bannerMotion=(profile.full&&unreadNotice.motion(now))||deskNotice.animating()||(profile.full&&(lowBattery.animating(now)||
     (afterIO::showing()&&now-afterIO::since<afterIO::reveal+175)));
 const bool switchMotion=page.p==Appearance&&lookAction(page.selected)==5&&adaptive912::moving();
 bool animated=switchMotion||music::moving()||(page.p==USBDrive&&driveUI::moving())||(page.p==Passwords&&passwords::moving())||remote::moving()||(page.p==Search&&find90::moving())||(page.p==Calculator&&calc86::moving(now))||(remote::screen()&&profile.full&&((page.p==Pairing&&!remote::live()&&remote::state!=remote::Confirm)||now-remote::at<240))||access50::animating()||comm50::exclusive()||messageTrip.sliding||planner::route.phase||(!blank&&gameSaving())||sliding||(showingTasks()&&processes::animating())||navigation.duration||pager.moving||detail.moving||bannerMotion||page.p==Welcome||fromIntro||((page.p==Bluetooth||page.p==Network)&&idle<185)||now-lastTransition<185||now-lastSlide<185||(page.p==Home&&now-lastSlide<homeReturnMs+20u)||(page.p==Notes&&(idle<230||notes::busy()))||((page.p==Timer||page.p==Tally)&&instruments::animating(now));
 if(blank){motion=false;messageTrip={};unreadNotice.clear();}

 const bool heavyFade=!blank&&fading&&(page.p==Miso||page.p==Pip);

 bool fast=music::active()||(labVisible&&signalLab::running())||musicDesk::engaged()||sched.warm(now)||bus.audio(now)||(!net50::idle()&&!net50::connected())||gameLive()||(!blank&&gameStory())||heavyFade||rising||timerLive||notes::busy()||motion||animated||((page.p==Guest&&PocketVM::running())&&!blank)||PShell::working()||joining||scanning||interactive()||(vault50::usable()&&!storage::ready())||idle<800;
 static uint32_t checkSpeed=0;
 if(now-checkSpeed>90){
  checkSpeed=now;
  if(fast)boost();else if(getCpuFrequencyMhz()!=80)setCpuFrequencyMhz(80);
 }
 int interval=rising?16:fading?33:audio::alarming()?90:authenticating?32:(motion||animated||timerLive)?16:page.p==Notes?55:page.p==Terminal?32:page.p==Guest?50:interactive()?90:600;
 if(profile.full&&afterIO::showing()&&!audio::alarming())interval=std::min(40,interval);
 const int64_t us=esp_timer_get_time();
 const bool zoom=!blank&&navigation.duration;

 if(playback&&rising&&nextDraw>us+33333)nextDraw=us;
 if(zoom&&lastZoom!=navigation.spec.serial){lastZoom=navigation.spec.serial;nextDraw=us;}
 if((blank&&bannerMotion)||(!blank&&(zoom||pager.moving||detail.moving||now-lastDraw>=unsigned(interval))))dirty=true;
 const bool activeFrame=zoom||animated||sched.continuous(uint32_t(us))||motion||rising||fading||now-sched.lastInput<115;
 if(external914::attached&&screen::mirrorPending())dirty=true;
 if(dirty&&us>=nextDraw){

  bus.frame(uint32_t(us),true);
  const bool deskAlert=blank&&lowBattery.glance();
  if(deskAlert){
   drawDeskBattery();
  }else if(blank&&lowBattery.visible){

   scene.begin(1,profile.accent,profile.face);
   scene.lowBattery(lowBattery.level,now-lowBattery.shown,profile.full);
  }else if(glance){
   deskNotice.draw();
   deskNotice.visibleRequest=deskNotice.kind==DeskNotice::Friend;
   deskNotice.visiblePeer=deskNotice.kind==DeskNotice::Text||deskNotice.visibleRequest?deskNotice.peer:0;
   deskNotice.visibleOrdinal=deskNotice.ordinal;
  }else if(!blank){
   if(comm50::overlay()&&!audio::alarming()){scene.begin(profile.theme,profile.accent,profile.face);comm50::drawOverlay();}
   else if(access50::active()&&page.p!=Welcome&&!audio::alarming())access50::draw();
   else if(resetRequired&&page.p!=Clear&&page.p!=Welcome){
    auto& c=scene;c.begin(profile.theme,profile.accent,profile.face);
    c.text(120,22,"PocketOS 1.0 Beta 2.1",Nav,c.accent,216,1);
    c.text(120,48,"Factory reset required",Bold,c.fg,225,1);
    c.text(120,73,"Your Messages & Phone ID stays.",Mini,c.muted,222,1);
    c.text(120,87,"Other local data will be erased.",Mini,c.muted,222,1);
    c.hint("Enter = Continue");
   }
   else paint();
   if(lowBattery.visible)scene.lowBattery(lowBattery.level,now-lowBattery.shown,profile.full);
   else if(planner::ringing()&&!audio::alarming())planner::overlay(access50::locked());
   else if(unreadNotice.visible)drawUnread();
   else if(showInfo&&!messageTrip.pending&&!access50::active()&&!comm50::overlay())drawFeedback();
  }
  displayedDim=blank?idle::FadeMs:fading;
  const bool playerFrame=page.p==PocketMusic&&music::active()&&!blank&&
        !audio::alarming()&&!comm50::overlay()&&!lowBattery.visible&&!planner::ringing();

  const auto light=playerFrame&&!external914::attached?
        idle::playbackFade(brightness(profile.bright),fading):
        idle::fade(brightness(profile.bright),fading);
  const bool story=(page.p==Miso||page.p==Nimori||page.p==Marble)&&!blank&&!lowBattery.visible&&!planner::ringing()&&!audio::alarming();
  if(!glance&&!deskAlert)scene.luminance=(story||messageTrip.sliding||labVisible)?uint8_t((unsigned(scene.luminance)*light.pixels+127)/255):light.pixels;
  if(glance){
   screen::present(scene,brightness(std::min(45,int(profile.bright))));
  }else if(blank&&lowBattery.visible){
   if(!deskAlert)scene.luminance=255;
   screen::present(scene,brightness(std::min(35,int(profile.bright))));
  }else screen::present(scene,blank?0:light.pwm);
  sched.submitted(uint32_t(us),uint32_t(esp_timer_get_time())-uint32_t(us));

  const bool dimTail=playerFrame&&!rising&&fading&&light.pixels<255;
  const int period=dimTail?83333:playerFrame?33333:16667;
  dirty=false;lastDraw=now;nextDraw+=period;
  if(nextDraw<=us||nextDraw>us+period)nextDraw=us+period;
 }
 sched.sample(uint32_t(esp_timer_get_time())-turnStart,bus);
 bus.frame(uint32_t(nextDraw)-sched.reserve(),activeFrame||sched.continuous(uint32_t(us)));
 delay(blank?8:authenticating?3:fast?1:4);
}
}
namespace arcade {
void sound(int effect){
 if(effect>=30&&effect<30+nimori::FxCount){pocket::nimAudio::request(effect-30);return;}
 if(effect>=3&&effect<=29){
  pocket::audio::gameCue(effect);
  return;
 }
 pocket::play(effect==0?pocket::Move:effect==1?pocket::Select:pocket::Back);
}
}
void setup(){pocket::start();}
void loop(){pocket::iteration();}
