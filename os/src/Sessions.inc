namespace sessions {
struct Game {
 void (*open)(uint32_t);
 void (*leave)();
 bool (*playing)();
 bool (*back)(uint32_t);
 bool (*tick)(uint32_t);
 void (*key)(int,uint32_t);
 void (*draw)(Scene&,uint32_t);
 void (*freeze)(bool,uint32_t);
};
#define CONTROLS(ns) {ns::open,ns::leave,ns::playing,ns::back,ns::tick,ns::key,ns::draw,ns::freeze}
constexpr Game blocks=CONTROLS(prism),stack=CONTROLS(flux),cat=CONTROLS(miso),bird=CONTROLS(pip),pet=CONTROLS(nimori),maze=CONTROLS(marble);
#undef CONTROLS
struct App {
 Page p;
 native04::Owner owner;
 const char* label;
 uint8_t icon;
 bool (*pin)()=nullptr;
 void (*park)()=nullptr;
 const Game* game=nullptr;

 void (*draw)()=nullptr;
 void (*key)(int)=nullptr;
 bool (*text)()=nullptr;
 bool (*back)()=nullptr;
 void (*open)()=nullptr;
 void (*close)()=nullptr;
 void (*admit)(bool)=nullptr;
};
#ifdef POCKET_NATIVE_PAGING
#define STATE(a,b) a,b
#else
#define STATE(a,b) nullptr,nullptr
#endif
constexpr App catalog[]={
 {Messages,native04::Comms,"Messages",36,comm50::readyMessages,comm50::park,nullptr,comm50::draw,comm50::key,comm50::text,comm50::back,comm50::open,comm50::close},
 {Phone,native04::Comms,"Phone",37,comm50::ready,comm50::park,nullptr,comm50::draw,comm50::key,comm50::text,comm50::back,comm50::open,comm50::close},
 {Inbox,native04::Comms,"Notifications",36,comm50::ready,comm50::park,nullptr,comm50::draw,comm50::key,comm50::text,comm50::back,comm50::open,comm50::close},
 {Terminal,native04::Terminal,"Terminal",0,STATE(PShell::ready,PShell::park),nullptr,terminalView,PShell::key,[]{return true;}},
 {Keyboard,native04::Keyboard,"Remote",38,nullptr,nullptr,nullptr,drawConnection},
 {Timer,native04::Clock,"Clock",2,STATE(instruments::readyClock,instruments::parkClock),nullptr,
  []{instruments::drawTimer(scene,now,profile.clock24);},[](int k){instruments::timerKey(k,now,profile.clock24);},instruments::alarmText,instruments::timerBack},
 {Tally,native04::Tally,"Tally",3,STATE(instruments::readyTally,instruments::parkTally),nullptr,
  []{instruments::drawTally(scene,now);},[](int k){instruments::tallyKey(k,now);}},
 {Notes,native04::Notes,"Notes",4,STATE(notes::ready,notes::park),nullptr,
  []{notes::draw(scene,now,profile.full);},notes::key,notes::editing,notes::back,nullptr,nullptr,
  [](bool warm){if(warm||notes::editing())notes::resume();else notes::open();}},
 {Level,native04::Level,"Level",5,STATE(sensors::readyLevel,sensors::parkLevel),nullptr,drawMotion,levelInput},
 {Compass,native04::Compass,"Compass",6,STATE(bearing::readyCompass,bearing::parkCompass),nullptr,
  drawMotion,compassInput,bearing::editing,bearing::back,openCompass,bearing::close},
 {Calendar,native04::Calendar,"Calendar",33,planner::readyCal,planner::parkCal,nullptr,planner::drawCal,planner::calKey,planner::calText,planner::calBack,planner::calOpen},
 {Reminders,native04::Reminders,"Reminders",34,planner::readyRem,planner::parkRem,nullptr,planner::drawRem,planner::remKey,planner::remText,planner::remBack,planner::remOpen},
 {Contacts,native04::Contacts,"Address Book",35,contacts::ready,contacts::park,nullptr,contacts::draw,contacts::key,contacts::text,contacts::back,contacts::open},
 {Bricks,native04::Bricks,"Bricks",27,STATE(prism::readyBricks,prism::parkBricks),&blocks},
 {Tetroid,native04::Tetroid,"Tetroid",28,STATE(flux::readyTetroid,flux::parkTetroid),&stack},
 {Miso,native04::Miso,"Miso",29,miso::ready,miso::park,&cat},
 {Pip,native04::Pip,"Pip",30,pip::ready,pip::park,&bird},
 {Nimori,native04::Nimori,"Nimori",42,nimori::ready,nimori::park,&pet},
 {Marble,native04::Marble,"Marble",43,marble::ready,marble::park,&maze},
 {MusicStudio,native04::Studio,"Music Studio",44,studio::ready,studio::park,nullptr,
  []{studio::draw(scene,now);},[](int k){studio::key(k,now);},studio::text,[]{return studio::back(now);},[]{studio::open(now);},studio::leave},
 {Metronome,native04::Metronome,"Metronome",45,metro::ready,metro::park,nullptr,
  []{metro::draw(scene,now);},[](int k){metro::key(k,now);},nullptr,[]{return metro::back(now);},[]{metro::open(now);},metro::leave},
 {Tuner,native04::Tuner,"Tuner",46,tuner::ready,tuner::park,nullptr,
  []{tuner::draw(scene,now);},[](int k){tuner::key(k,now);},nullptr,[]{return tuner::back(now);},[]{tuner::open(now);},tuner::leave},
 {Calculator,native04::Calculator,"Calculator",47,calc86::ready,calc86::park,nullptr,
  []{calc86::draw(scene,now,profile.full);},[](int k){calc86::key(k,now);},calc86::text,[]{return calc86::back(now);},[]{calc86::open(now,profile.full);},calc86::close},
 {VoiceMemos,native04::Home,"Voice Memos",48,nullptr,nullptr,nullptr,memos::draw,memos::key,memos::text,memos::back,memos::open,memos::close},
 {SoundLab,native04::SoundLab,"Sound Lab",49,lab90::ready,lab90::park,nullptr,[]{lab90::draw(scene,now);},[](int k){lab90::key(k,now);},nullptr,[]{return lab90::back(now);},[]{lab90::open(now,profile.full);},lab90::leave},
 {Astronomy,native04::Astronomy,"Astronomy",50,astro90::ready,astro90::park,nullptr,[]{astro90::draw(scene,now);},[](int k){astro90::key(k,now);if(bearing::clockRequested())push(Clock);},astro90::text,[]{return astro90::back(now);},openAstronomy,astro90::leave},
 {SignalLab,native04::SignalLab,"Signal Lab",51,signalLab::ready,signalLab::park,nullptr,signalLab::draw,signalLab::key,signalLab::text,signalLab::back,signalLab::open,signalLab::leave},
 {Passwords,native04::Home,"Passwords",52,nullptr,nullptr,nullptr,passwords::draw,passwords::key,passwords::text,passwords::back,passwords::open,passwords::close},
 {PocketMusic,native04::Music,"Pocket Music",53,music::pin,music::park,nullptr,music::draw,music::key,music::text,music::back,music::open,music::close},
 {USBDrive,native04::Home,"USB Drive",54,nullptr,nullptr,nullptr,driveUI::draw,driveUI::key,nullptr,driveUI::back,driveUI::open,driveUI::close},
 {Settings,native04::Settings,"Settings",7,nullptr,nullptr,nullptr,drawIndex},
 {Guest,native04::Guest,nullptr,15,nullptr,nullptr,nullptr,guestView,guestInput,nullptr,nullptr,
  []{PocketVM::select(vmID);},[]{PocketVM::select(-1);} }
};
#undef STATE
constexpr unsigned count=sizeof(catalog)/sizeof(*catalog);
struct Directory {
 const App* slot[PageCount]{};
 constexpr Directory(){for(auto& a:catalog)slot[a.p]=&a;}
 constexpr bool valid()const{
  for(auto& a:catalog)if(slot[a.p]!=&a)return false;
  return true;
 }
};
constexpr Directory index{};
static_assert(index.valid(),"Invalid app registration");
inline const App* find(Page p){return p<PageCount?index.slot[p]:nullptr;}
inline const Game* game(Page p){auto a=find(p);return a?a->game:nullptr;}
static Page next=Welcome,from=Welcome,frozen=Welcome;
static uint32_t since=0,parkedAt=0;
static bool resume=false;

static uint32_t live[(count+31)/32]{};
bool pin(Page p){

 if((p==USBDrive&&pmusic::lib::busy())||(p==PocketMusic&&pdrive::busy()))return false;
 auto* a=find(p);
 if(!a||!a->pin)return true;
 const unsigned i=a-catalog;
 live[i/32]|=1u<<(i%32);
 return a->pin();
}
bool kept(Page p){
 if(p==page.p||p==next)return true;
 for(int i=0;i<depth;++i)if(history[i].p==p)return true;
 return false;
}
void park(){
 if(now-parkedAt<100)return;
 parkedAt=now;
 for(unsigned k=0;k<(count+31)/32;++k){
  for(auto mask=live[k];mask;mask&=mask-1){
   const unsigned n=__builtin_ctz(mask);
   const auto& app=catalog[k*32+n];
   if(kept(app.p))continue;
   app.park();
   if(app.p==Contacts&&contacts::busy())continue;
   if(app.p==MusicStudio&&studio::disk::busy())continue;
   if((app.p==Notes&&(notes::busy()||notes::unsaved()))||
      (app.p==Terminal&&PShell::working()))continue;
   live[k]&=~(1u<<n);
  }
 }
}
void cancel(){
 if(next!=Welcome){
  auto a=find(next);
  if(a&&a->park&&! (page.p==next))a->park();
 }
 next=Welcome;
}
bool request(Page p,bool warm){
 cancel();
 if(pin(p))return true;
 next=p;from=page.p;since=now;resume=warm;
 return false;
}
void pauseForNotice(bool active){
 if(frozen!=Welcome&&(!active||page.p!=frozen)){
  if(page.p==frozen)game(frozen)->freeze(false,now);
  frozen=Welcome;
 }
 if(active&&frozen==Welcome){
  auto g=game(page.p);
  if(g&&g->playing()){g->freeze(true,now);frozen=page.p;}
 }
}
}
