namespace remote {
enum State : uint8_t { Start, Acquire, Drain, Find, Confirm, Linking, Connected };
static State state=Start;
static uint32_t at=0,token=0,lastFocus=0,stationOffAt=0;
static bool present=false,slideHeld=false;
static uint8_t slideKey=0;
static uint32_t slideAt=0;
static bool mouse=false,previousBLE=false,full=false,waitRelease=true;
static char peer[18]{};
static remote6::Pointer* motion(){return std::get_if<remote6::Pointer>(&foregroundSpace);}

static struct Wheel {
 uint32_t last=0;
 uint16_t delayMs=0;
 int8_t direction=0;
 int8_t read(uint32_t ms,bool up,bool down){
  const int8_t next=int(up)-int(down);
  if(!next){direction=0;return 0;}
  if(next!=direction){direction=next;delayMs=360;}
  else if(ms-last<delayMs)return 0;
  else delayMs=150;
  last=ms;
  return direction;
 }
} wheel;
static bool screen(){return page.p==Pairing||page.p==Typing;}
static bool live(){return screen()&&state==Connected;}
static bool blocked(){return blank||comm50::overlay()||comm50::exclusive()||access50::active()||
    audio::alarming()||planner::ringing()||lowBattery.finalAlert()||lowBattery.glance();}
#include "Infrared.inc"
static void irKey(int key){infrared::key(key);}
static bool moving(){
 if(page.p==Infrared)return infrared::moving();
 return live()&&present&&profile.full&&slideKey&&now-slideAt<295;
}
static void show(State next){
 slideKey=0;slideHeld=false;
 state=next;at=now;page.selected=0;oldRow=0;lastSlide=now;dirty=true;
}
static void begin(bool wired,bool pointer){
 if(depth>=12||(pointer&&!pocketboard::adv()))return;

 previousBLE=radios::bleWanted()&&!radios::wifi.stopTries;mouse=pointer;if(pointer)present=false;
 push(wired?Typing:Pairing);
 if(mouse&&(radios::wifiWanted()||windows50::want))radios::mouseRetry=radios::MouseRetry::Armed;
 waitRelease=true;token=0;lastFocus=now-50;wheel={};
 if(mouse)foregroundSpace.emplace<remote6::Pointer>();
 show(Start);
}
static void move(int k){
 if(page.p==Transport){
  oldRow=page.selected+(oldRow-page.selected)*(1.f-ease(now-lastSlide,180));page.selected^=1;
 }else if(!pocketboard::adv()){
  oldRow=page.selected;
  if(k==PShell::LEFT||k==PShell::RIGHT)page.selected=(page.selected+(k==PShell::LEFT?2:1))%3;
  else page.selected=page.selected==2?(k==PShell::UP?0:1):2;
 }else{
  oldRow=page.selected;
  page.selected=(page.selected+(k==PShell::LEFT?3:k==PShell::RIGHT?1:2))%4;
 }
 lastSlide=now;
}
static void mode(int i){
 if(page.p!=Keyboard||depth>=12||i<0||i>(pocketboard::adv()?3:2))return;
 oldRow=page.selected=i;present=i==1;
 if(i<2)push(Transport);
 else if(i==2){push(Infrared);infrared::open();}
 else begin(false,true);
}

static uint8_t slideUsage(uint8_t u){
 switch(u){
 case 4:case 40:case 44:case 55:case 56:case 79:case 81:return 79;
 case 42:case 51:case 54:case 80:case 82:return 80;
 case 41:case 53:return 41;
 case 5:case 26:return u;
 default:return 0;
 }
}
static void slides(const Keyboard_Class::KeysState& keys){
 const auto& h=keys.hid_keys;
 if(h.empty()){slideHeld=false;keyhost::report(0,nullptr,0);return;}
 const uint8_t u=(!slideHeld&&h.size()==1&&!keys.ctrl&&!keys.opt&&!keys.modifiers)?slideUsage(h[0]):0;
 slideHeld=true;
 if(!u){keyhost::report(0,nullptr,0);return;}
 keyhost::report(0,&u,1);
 slideAt=lastKey=now;slideKey=u;dirty=true;
}
static void resetMotion(bool active=false){
 sensors::pointer(nullptr);

 if(auto* pointer=motion()){
  if(active)pointer->reset(true);
  else foregroundSpace.emplace<RankTables>();
 }
 wheel={};waitRelease=true;
}
static void release(){
 if(page.p==Infrared){infrared::close();return;}
 if(!screen())return;
 resetMotion();
 if(live())keyhost::leave();
 if(page.p==Pairing){
  radios::clearMouseRetry();
  radios::pairReq.clear();
  keyhost::cancelPair();
  const bool borrowed=mouse&&windows50::remotePause;
  if(borrowed)radios::restoreMouseWifi();
  else if(!previousBLE)radios::setBle(false);
  if(windows50::remotePause){

   windows50::remotePause=false;windows50::attemptAt=0;
   if(!borrowed&&!wifiOn)radios::wifi.add();
  }
 }
 state=Start;token=0;
}
static void pause(){
 if(page.p==Infrared)infrared::pause();
 if(live()){resetMotion(mouse);keyhost::pauseTyping();}
}

static void menu(){
 int i=depth;
 while(i&&history[i-1].p!=Keyboard)--i;
 if(i){depth=i;back();}else back();
 lastKey=now;
}
static void end(const char* reason){
 back();lastKey=now;
 if(reason)toast(reason);
}
static void startBLE(){
 show(Acquire);radios::pairMouse=mouse;radios::pairPage=Pairing;
 radios::memoryShort=false;
 radios::pairReq.add();radios::setBle(true);
}
static bool mayPauseWifi(){

 const bool resumable=mouse&&radios::silentRejoin&&windows50::have;
 return wifiOn&&!windows50::remotePause&&!scanning&&(!joining||resumable)&&!radios::wifi.active&&
  !radios::joinReq.active&&!radios::find.active&&!windows50::win&&
  !comm50::busy()&&!comm50::exclusive()&&!comm50::overlay()&&!voice50::active()&&
  !wall::explicitRequest&&net50::idle()&&!net50::pending()&&(!linked||windows50::have);
}
static void tick(){
 if(page.p==Infrared){infrared::tick();return;}
 if(!screen())return;
 if(blocked()){
  if(!live()){end(nullptr);return;}
  if(!waitRelease)pause();

  if(page.p==Pairing&&!previousBLE&&comm50::root&&
     (comm50::root->call.stage==comm50::Answering||
      comm50::root->call.stage==comm50::StartingAudio)){
   const auto available=radios::sample();
   if(available.bytes<44000||available.largest<12*1024)menu();
  }
  return;
 }
 if(live()){
  if(!keyhost::active())end("Disconnected");
  return;
 }

 if(page.p==Typing){
  if(keyhost::usbConnected()&&now-lastFocus>=50){
   lastFocus=now;
   if(keyhost::focus(true))show(Connected);
  }
  return;
 }
 if(state==Start){

  if(!radios::stopping&&!radios::wifi.mouseRestore&&(!profile.full||now-lastTransition>=200))startBLE();
  return;
 }
 if(state==Acquire&&radios::mouseRetry==radios::MouseRetry::Waiting)show(Drain);
 if(state==Drain){
  if(mouse){
   if(windows50::remotePause){
    if(uint32_t(millis()-stationOffAt)>=radios::mouseGap)startBLE();
    return;
   }

   if(!mayPauseWifi()){
    if(!wifiOn||now-at>=6500)end("Bluetooth unavailable");
    return;
   }
   windows50::remotePause=true;
   radios::clearMouseRetry();
  }else if(comm50::busy()||net50::pending()||!net50::idle()||wall::explicitRequest||
     scanning||joining||voice50::active()||now-at>=1500){end("Bluetooth unavailable");return;}

  const bool stopped=station04::stop();
  if(!stopped&&station04::started()){
   windows50::remotePause=false;end("Bluetooth unavailable");return;
  }
  wifiOn=linked=false;windows50::prior=false;
  if(mouse){
   joining=radios::silentRejoin=false;
   stationOffAt=millis();dirty=true;return;
  }
  if(!stopped){end("Bluetooth unavailable");return;}
  startBLE();return;
 }
 if(radios::ble.active||radios::pairReq.active)return;
 if(!keyhost::bleOn()){
  if(!mouse&&state==Acquire&&radios::memoryShort&&mayPauseWifi()){

   windows50::remotePause=true;show(Drain);return;
  }
  end("Bluetooth unavailable");return;
 }
 const uint32_t request=keyhost::consentID();
 if(request){
  if(state!=Confirm||token!=request){
   token=request;peer[0]=0;keyhost::peerAddress(peer);
   full=keyhost::bondsFull();show(Confirm);
  }
  return;
 }
 if(keyhost::bleReady()){
  if(state!=Linking)show(Linking);
  if(now-lastFocus>=40){
   lastFocus=now;
   if(keyhost::focus(false)){if(auto* pointer=motion())pointer->prepare();show(Connected);waitRelease=true;return;}
  }
 }else if(keyhost::bleConnected()){
  if(state!=Linking)show(Linking);
 }else if(keyhost::pairing()){
  if(state!=Linking&&state!=Find)show(Find);
 }else{end("Pairing ended");return;}
 if(state==Linking&&now-at>18000)end("Reconnect on your host");
}
static void choose(int key){
 using namespace PShell;
 if(live())return;
 if(key==Escape){end(nullptr);play(Back);return;}
 if(state!=Confirm||!token||keyhost::consentID()!=token)return;
 if(key>=UP&&key<=RIGHT){
  oldRow=page.selected;page.selected^=1;lastSlide=now;play(Move);return;
 }
 if((key==Enter||key=='a'||key=='A')&&now-at>=130){
  bool allow=page.selected==1;
  keyhost::consent(token,allow);token=0;
  if(!allow){end(nullptr);play(Back);}
  else{show(Linking);play(Select);}
 }
}
static bool motionActive(){return live()&&mouse&&motion()&&!waitRelease&&!blocked();}
static void sendMotion(){
 const auto& keys=M5Cardputer.Keyboard.keysState();
 bool tab=false,esc=false,up=false,down=false;
 for(auto u:keys.hid_keys){esc|=u==41||u==53;tab|=u==43;up|=u==30;down|=u==31;}

 for(auto point:M5Cardputer.Keyboard.keyList()){
  auto raw=M5Cardputer.Keyboard.getKeyValue(point).value_first;
  tab|=raw==KEY_TAB;esc|=raw==0x60;up|=raw=='1';down|=raw=='2';
 }
 auto report=motion()->read(now,keys.ctrl,keys.fn,esc,tab);
 const int8_t scroll=wheel.read(now,up,down);
 if(report.changed||scroll){keyhost::pointer(report.x,report.y,report.buttons,scroll);lastKey=now;}
}
}
