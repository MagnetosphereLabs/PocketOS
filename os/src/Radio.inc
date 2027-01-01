namespace windows50 {static void need(bool);}
namespace radios {
struct ScanRows {station04::AP rows[station04::maxAP];};
native04::Block<ScanRows> networks(native04::Settings);
enum Kind { WifiInit, BleInit, Resume, Pair, Scan, Join, Count };
struct Sample { size_t bytes, largest, dma, dmaLargest; };
Sample sample(){
 constexpr auto normal=MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT;
 constexpr auto dma=MALLOC_CAP_INTERNAL|MALLOC_CAP_DMA;
 return {heap_caps_get_free_size(normal),heap_caps_get_largest_free_block(normal),
         heap_caps_get_free_size(dma),heap_caps_get_largest_free_block(dma)};
}

struct Goal { uint16_t preferred,minimum,block,dma,dmaBlock; };
constexpr Goal goals[Count]={
 {76,52,10,16,3}, {60,48,16,12,3}, {32,19,6,11,3},
 {16,8,3,6,2}, {24,14,4,8,2}, {24,16,5,9,2}
};
struct History {
 uint32_t netCost=0, lowAfter=0, misses=0;
 Sample lastFailure{};
} history[Count];

bool memoryShort=false;
struct Request {
 bool active=false;
 uint32_t since=0, next=0;
 unsigned failures=0;
 bool holding=false,shortage=false;
 uint8_t stopTries=0;
 bool mouseRestore=false;
 void hold(){
  if(!holding){PocketScheduler::radioHandoff.start();holding=true;}
 }
 void add(){if(!active){*this={true,millis(),millis(),0};}}
 void clear(){
  if(holding)PocketScheduler::radioHandoff.release();
  *this={};
 }
} wifi,ble,find,joinReq,pairReq;
bool silentRejoin=false,resuming=false,reconnect=false,reconnectOnly=false,manual=false;
bool pairMouse=false;
static bool stopping=false;
static uint32_t mousePairAt=0;
Page pairPage=Home;
enum class MouseRetry : uint8_t { Off, Armed, Waiting };
static MouseRetry mouseRetry=MouseRetry::Off;
static void clearMouseRetry(){
 if(mouseRetry==MouseRetry::Waiting)PocketScheduler::radioHandoff.release();
 mouseRetry=MouseRetry::Off;
}
static bool requestMouseRetry(){
 if(mouseRetry!=MouseRetry::Armed||!wifiOn||!pairMouse||page.p!=Pairing||pairPage!=Pairing)return false;

 mouseRetry=MouseRetry::Waiting;
 PocketScheduler::radioHandoff.start();
 PocketScheduler::radioHandoff.ask();
 return true;
}
constexpr uint32_t mouseGap=1000;
static void restoreMouseWifi(){

 ble.clear();
 wifi.add();
 wifi.mouseRestore=true;
 if(!keyhost::setBLE(false)){
  wifi.stopTries=1;
  wifi.next=millis()+250;
 }else wifi.since=wifi.next=millis()+mouseGap;
}
char pass[65]{},targetSSID[33]{};
void clearPass(){for(volatile auto& b:pass)b=0;targetSSID[0]=0;}
bool pending(){return stopping||wifi.active||ble.active||find.active||joinReq.active||pairReq.active;}
bool wifiWanted(){return !stopping&&(wifi.active||wifiOn);}
bool bleWanted(){return ble.active||keyhost::bleOn();}
void resetActions(){
 manual=false;find.clear();joinReq.clear();clearPass();
 resuming=reconnect=reconnectOnly=false;
}
void leaving(Page old){
 if(old==pairPage)pairReq.clear();
 if(old==Network||old==Networks){find.clear();manual=false;}
}
template<class Run,class Cancel> void attempt(Request& task,Kind op,Run run,Cancel fail){
 const uint32_t tick=millis();
 if(!task.active || int32_t(tick-task.next)<0)return;
 task.next=tick+40;
 auto goal=goals[op];auto& log=history[op];
 const uint32_t waited=tick-task.since;
 const bool mousePair=op==Pair&&pairMouse;
 if(mousePair&&!task.holding)mousePairAt=tick;
 const uint32_t stageAge=mousePair?tick-mousePairAt:waited;
 size_t ask=std::max(size_t(goal.preferred)*1024,size_t(log.netCost)+12288);
 const bool remote=op==BleInit||op==Pair;
 if(remote){
  task.hold();
  if(op==BleInit)memoryShort=false;
 }

 if(waited>=(remote?200u:850u)&&(!remote||waited>=600||!native04::busy()))
  ask=size_t(goal.minimum)*1024;
 bool ready=native04::prepareRadio(ask,size_t(goal.block)*1024);

 struct Claim{
  Claim(){native04::reserveDriver(true);}
  ~Claim(){native04::reserveDriver(false);}
 } claim;
 const auto before=sample();
 const bool shortDma=before.dma<size_t(goal.dma)*1024||before.dmaLargest<size_t(goal.dmaBlock)*1024;
 if(shortDma){

  native04::prepareRadio(std::max(ask,before.bytes+4096),size_t(goal.block)*1024);
 }
 if(!ready||before.bytes<ask||before.largest<size_t(goal.block)*1024||shortDma){
  if(remote&&waited>=320&&(!task.failures||task.shortage))
   PocketScheduler::radioHandoff.ask();
  if(stageAge<3200)return;
  if(op==BleInit)memoryShort=!task.failures||task.shortage;
 }else if(task.shortage&&waited<850&&PocketScheduler::radioHandoff.requested()&&
          net50::connected()){

  return;
 }else if(run()){
  auto after=sample();
  if(before.bytes>after.bytes)log.netCost=std::max(log.netCost,uint32_t(before.bytes-after.bytes));
  if(!log.lowAfter||after.bytes<log.lowAfter)log.lowAfter=after.bytes;
  task.clear();dirty=true;
  return;
 }else {
  if(op==BleInit)memoryShort=task.shortage=keyhost::memoryShort();
  if(++task.failures<2 && stageAge<2800){
   if(task.shortage)PocketScheduler::radioHandoff.ask();

   native04::prepareRadio(size_t(goal.preferred+8)*1024,size_t(goal.block)*1024);
   task.next=millis()+260;
   return;
  }
 }
 log.lastFailure=before;++log.misses;task.clear();fail();dirty=true;
}
void pump(){
 if(stopping)return;
 if(wifi.active){
  if(wifi.stopTries){
   if(int32_t(millis()-wifi.next)<0)return;
   if(!keyhost::setBLE(false)){

    if(wifi.stopTries<4&&++wifi.stopTries==4)toast("Bluetooth still active");
    wifi.next=millis()+(wifi.stopTries<4?250u:5000u);return;
   }
   wifi.stopTries=0;
   wifi.since=wifi.next=millis()+mouseGap;
   return;
  }
  attempt(wifi,resuming?Resume:WifiInit,[]{
   if(!(resuming?station04::resume():station04::start()))return false;
   wifiOn=true;resuming=false;
   if(reconnect){reconnect=false;joinReq.add();}
   if(manual&&page.p==Network){manual=false;inputs(SSID);}
   return true;
  },[]{
   if(resuming)station04::stop();
   resetActions();toast("Wi-Fi unavailable");
  });
  if(wifi.active)return;
 }
 if(ble.active){
  attempt(ble,BleInit,[]{return keyhost::setBLE(true);},[]{
   if(pairReq.active)requestMouseRetry();
   pairReq.clear();if(page.p!=Pairing)toast("Bluetooth unavailable");
  });
  if(ble.active)return;
 }
 if(pairReq.active){
  if(page.p!=Pairing||page.p!=pairPage){pairReq.clear();return;}
  attempt(pairReq,Pair,[]{
   return keyhost::bleOn()&&keyhost::pair(pairMouse);
  },[]{if(!requestMouseRetry())toast("Could not start pairing");});
 }
 if(joinReq.active){
  attempt(joinReq,Join,[]{
   if(!(reconnectOnly?station04::reconnect():station04::connect(targetSSID,pass)))return false;
   silentRejoin=reconnectOnly;clearPass();reconnectOnly=false;
   joinStart=millis();joining=true;linked=false;
   return true;
  },[]{clearPass();reconnectOnly=false;toast("Could not join network");});
 }
 if(find.active){
  attempt(find,Scan,[]{
   if(!networks.ready())return false;
   if(!station04::scanStart(millis())){networks.reset();return false;}
   found=0;scanning=true;
   if(page.p==Network)push(Networks);
   return true;
  },[]{toast("Scan failed. Try again");});
 }
}
void setWifi(bool enabled){
 if(stopping){stopping=false;lastNetwork=millis()-300;}
 windows50::need(enabled);
 if(enabled){if(!wifiOn)wifi.add();pump();}
 else {
  wifi.clear();
  if((wifiOn||resuming)&&!station04::stop()){
   if(station04::started()){wifiOn=true;windows50::need(true);dirty=true;toast("Wi-Fi still active");return;}

   toast("Wi-Fi off");
  }
  resetActions();found=0;networks.reset();
  wifiOn=scanning=joining=linked=false;
 }
 dirty=true;
}
void manualWifi(bool enabled){
 if(enabled||!wifiOn||net50::idle()){setWifi(enabled);return;}
 if(stopping)return;
 stopping=true;
 windows50::need(false);
 net50::sleep();
 wifi.clear();resetActions();
 if(scanning)station04::scanCancel();
 scanning=joining=silentRejoin=linked=false;
 found=0;networks.reset();dirty=true;
}
void setBle(bool enabled){
 if(enabled){if(!keyhost::bleOn())ble.add();pump();}
 else {
  ble.clear();pairReq.clear();
  if(!keyhost::setBLE(false))toast("Bluetooth still active");
 }
 dirty=true;
}
void restore(bool wasWifi,bool wasConnected,bool wasBle){
 if(wasWifi){
  linked=wifiOn=joining=false;
  resuming=true;reconnect=wasConnected;reconnectOnly=wasConnected;wifi.add();
 }
 if(wasBle)ble.add();
 pump();
}
void otherNetwork(){
 if(stopping)setWifi(true);
 if(wifiOn)inputs(SSID);else{manual=true;setWifi(true);}
}
void disconnect(){
 joinReq.clear();clearPass();reconnectOnly=false;
 station04::disconnect();linked=joining=false;
}
}
void toggleWifi(){radios::manualWifi(!radios::wifiWanted());}
void toggleBLE(){radios::setBle(!radios::bleWanted());}
void scan(){
 if(scanning||joining||radios::joinReq.active)return;
 radios::find.add();radios::setWifi(true);
}
void join(const char* password){
 if(!wifiOn||radios::stopping||!*ssid)return;
 if(scanning){station04::scanCancel();scanning=false;}
 radios::find.clear();
 radios::joinReq.clear();radios::reconnectOnly=false;

 snprintf(radios::targetSSID,sizeof(radios::targetSSID),"%s",ssid);
 snprintf(radios::pass,sizeof(radios::pass),"%s",password);
 radios::joinReq.add();toast("Connecting...");radios::pump();
}
void serviceNetwork(){
 if(radios::stopping){
  if(!net50::idle())return;
  radios::setWifi(false);
 }
 if(radios::pending())radios::pump();
 if(!wifiOn)return;
 if(scanning){
  int state=station04::scanPoll(millis(),radios::networks.get()->rows,found);
  if(state){
   scanning=false;dirty=true;
   if(page.p==Networks){
    if(state<0)toast("Scan failed. Try again");
    else if(!found)toast("No networks. Enter to retry");
   }
  }
 }
 if(uint32_t(now-lastNetwork)<300)return;
 lastNetwork=now;
 int old=strength;
 bool up=station04::online(strength,connected,ip);
 if(up){
  if(old!=strength)dirty=true;
  if(!linked){
   if(joining&&!radios::silentRejoin)toast("Connected");
   radios::silentRejoin=false;
   joining=false;dirty=true;
  }
 }
 if(!up&&joining&&int32_t(now-joinStart)>18000){
  bool quiet=radios::silentRejoin;radios::disconnect();if(!quiet)toast("Could not join network");
 }
 if(linked!=up)dirty=true;
 linked=up;
}
