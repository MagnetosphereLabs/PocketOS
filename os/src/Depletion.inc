#include "ChargeScreen.h"
int brightness(int);
namespace depletion {
using namespace critical;
RTC_NOINIT_ATTR Journal retained;
Guard guard;
bool recovering=false,showMissed=false,showFault=false;
static uint32_t startup=0;
static bool coldLock=false,keyWake=false;
static pocketulp::ChargeCheck monitor{};

static int latch(bool write=false,int value=0){

 Preferences p;
 if(!p.begin("cell-guard",!write,"settings"))return false;
 int result=write?int(p.putUShort("emptyMv",uint16_t(value))==2):p.getUShort("emptyMv",0);
 p.end();
 return result;
}
static int read(){
 auto& p=M5.Power;
 const int a=p.getBatteryVoltage(),b=p.getBatteryVoltage(),c=p.getBatteryVoltage();
 return cell::median(a,b,c);
}
static bool low(int volts){return valid(volts)&&volts<=Empty;}
static bool confirmed(int volts){
 if(!low(volts))return false;
 if(volts<=Collapse)return true;
 for(int i=0;i<2;i++){
  delay(925);
  const int sample=read();
  if(!low(sample))return false;
  if(sample<=Collapse)return true;
 }
 return true;
}

struct CableRecord {
 CableHistory rest;
 int32_t loaded,priorBoot;

 uint32_t matrix,seal;
 uint32_t digest()const{
  const auto* p=reinterpret_cast<const uint8_t*>(this);
  uint32_t hash=0x049ca81du;
  for(unsigned i=0;i<offsetof(CableRecord,seal);++i)hash=(hash^p[i])*16777619u;
  return hash;
 }
};
RTC_NOINIT_ATTR CableRecord cable;
static bool arrival=false;
static void plugged(bool value){
 if(bool(cable.rest.on)==value)return;

 cable_set(&cable.rest,value,0);
 cable.loaded=cable.priorBoot=0;
}
struct Window {
 uint32_t start=0,drawAt=0,sampleAt=0;
 int pct=0,reference=0,last=0,hits=0;
 bool green=false,hostSeen=false;
 void paint(int volts){
  green=cable.rest.on;

  pct=std::clamp(cell::estimate(volts),0,9);
  chargeui::draw(M5.Display,pct,green,millis()-start,true);
 }
 bool begin(int volts,bool first){
  start=millis();
  M5.Display.setBrightness(0);
  hostSeen=tud_mounted();
  if(hostSeen)plugged(true);
  if(!first&&valid(cable.priorBoot)&&!hostSeen){

   const int ref=cable.priorBoot;
   const int dir=cable.rest.on?-1:1;
   if(dir*(volts-ref)>=54){
    delay(100);
    const int again=read();
    if(again<=Collapse)return false;
    if(valid(again)&&dir*(again-ref)>=54)plugged(!cable.rest.on);
   }
  }
  if(!first)cable.priorBoot=volts;

  if(!first)reference=cable.loaded;
  paint(volts);
  M5.Display.setBrightness(brightness(25));
  sampleAt=300;return true;
 }
 bool tick(){
  const uint32_t age=millis()-start;
  if(age>=sampleAt){
   sampleAt=age+440;
   const int v=read();
   if(v<=Collapse)return false;
   if(valid(v)){
    if(!reference)reference=v;
    const bool host=tud_mounted();
    const int delta=green?reference-v:v-reference;
    const bool evidence=delta>=54||(green&&delta>=36);
    if(evidence)++hits;else hits=0;

    if((host&&!hostSeen)||hits>=(delta>=54?2:4)){
     plugged((host&&!hostSeen)||!green);
     reference=v;hits=0;
    }
    hostSeen=host;
    if(green!=bool(cable.rest.on)){paint(v);last=0;}

    if(last&&std::abs(v-last)<=16&&!hits)cable.loaded=(last+v)/2;
    last=v;
   }
  }
  if(green&&age>=drawAt){
   chargeui::draw(M5.Display,pct,true,age,false);
   drawAt=age+40;
  }
  return true;
 }
};
static void stopBoard(){

 if(pocketboard::adv()){
  audio::isolate();audio::codecWrite(0x12,0x02);audio::codecWrite(0x0d,0xfc);
  if(auto *imu=M5.Imu.getImuInstancePtr(0)){
   imu->writeRegister8(0x7c,0);delay(1);
   imu->writeRegister8(0x7d,0);delay(1);
   imu->writeRegister8(0x7c,1);
  }
 }
 M5.Display.setBrightness(0);M5.Display.sleep();
}
static void clearPins(bool matrix){
 for(gpio_num_t pin:{GPIO_NUM_11,GPIO_NUM_0}){
  if(matrix&&pin==GPIO_NUM_11)continue;
  rtc_gpio_hold_dis(pin);rtc_gpio_deinit(pin);gpio_set_direction(pin,GPIO_MODE_INPUT);
 }
 gpio_pullup_en(GPIO_NUM_0);
}

[[noreturn]] static void sleep(bool board){
 if(board)cable.matrix=pocketboard::classic();
 const bool matrix=cable.matrix==1;
 if(board){
  stopBoard();
  for(unsigned i=0;i<70;++i){
   M5Cardputer.update();
   if((matrix||digitalRead(11)!=LOW)&&digitalRead(0)!=LOW&&M5Cardputer.Keyboard.keyList().empty())break;
   delay(5);
  }
  delay(110);

  if(!cable.rest.previous){
   const int quiet=read();
   if(valid(quiet))cable_set(&cable.rest,cable.rest.on,quiet);
  }
 }
 uint64_t lines=0;
 if(gpio_get_level(GPIO_NUM_0))lines|=1ULL;
 if(!matrix&&gpio_get_level(GPIO_NUM_11))lines|=1ULL<<11;
 esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);
 esp_sleep_pd_config(ESP_PD_DOMAIN_RTC_SLOW_MEM,ESP_PD_OPTION_ON);
 esp_sleep_pd_config(ESP_PD_DOMAIN_RTC_PERIPH,ESP_PD_OPTION_ON);
 rtc_gpio_pullup_en(GPIO_NUM_0);rtc_gpio_pulldown_dis(GPIO_NUM_0);
 bool keys=lines&&esp_sleep_enable_ext1_wakeup(lines,ESP_EXT1_WAKEUP_ANY_LOW)==ESP_OK;

 cable.seal=cable.digest();
 retained.armed=!retained.watchdog && pocketulp::armBattery(retained.failures,cable.rest,matrix);
 if(!retained.armed){
  retained.watchdog=1;

  if(matrix)pocketulp::guardKeys();
 }
 uint32_t seconds=retained.armed?300u:(retained.high?10u:30u);
 if(!retained.armed&&retained.failures)seconds+=30u*std::min(4u,retained.failures);
 if(!keys||lines!=(matrix?1ULL:((1ULL<<11)|1ULL)))seconds=10;
 retained.seal();
 __sync_synchronize();
 esp_sleep_enable_timer_wakeup(uint64_t(seconds)*1000000u);
 esp_deep_sleep_start();
 for(;;)delay(100);
}

static void early(){
 const bool deep=esp_reset_reason()==ESP_RST_DEEPSLEEP;
 const auto reason=esp_sleep_get_wakeup_cause();
 const bool had=retained.intact();
 const bool trusted=had&&cable.seal==cable.digest()&&cable.matrix<=1;
 const bool matrix=trusted&&cable.matrix==1;
 if(deep || had){
  monitor=pocketulp::stopBattery(matrix);
  clearPins(matrix);
 }
 const int saved=had?0:latch();
 coldLock=had||low(saved);
 arrival=false;
 if(!trusted)cable={};
 if(!coldLock)return;
 if(!had){
  retained={};retained.floorMv=saved;retained.seal();
 }
 keyWake=deep && (reason==ESP_SLEEP_WAKEUP_EXT1||(matrix&&monitor.key));
 if(!deep)return;
 if(retained.armed && !keyWake&&!monitor.healthy)retained.watchdog=1;
 const int mv=pocketulp::batteryMv();
 bool timed=!keyWake&&reason==ESP_SLEEP_WAKEUP_TIMER;
 bool high=retained.measured(mv,timed);
 if(retained.armed&&monitor.healthy){
  if(cable.rest.on!=monitor.cable.on)cable.loaded=cable.priorBoot=0;
  cable.rest=monitor.cable;
  arrival=monitor.notice;
 }else if(timed&&valid(mv)){
  const bool before=cable.rest.on;
  arrival=cable_rest(&cable.rest,mv)&&mv<Resume;
  if(before!=bool(cable.rest.on))cable.loaded=cable.priorBoot=0;
 }

 if(arrival&&(!valid(mv)||mv<=Collapse||int(cable.rest.previous)-mv>=60)){
  arrival=false;plugged(false);
 }
 if(!keyWake && !monitor.confirmed && !high && !arrival){

  if(retained.high)retained.watchdog=1;
  if(trusted&&(matrix||gpio_get_level(GPIO_NUM_11)!=0))sleep(false);
 }
}
static void filterEdge(){

 if(!pocketboard::adv()||!keyWake || (esp_sleep_get_ext1_wakeup_status()&1))return;
 uint8_t count=0;
 if(!M5.In_I2C.readRegister(0x34,0x03,&count,1,100000))return;
 count&=15;
 if(!count || count>10)return;
 for(unsigned i=0;i<count;i++){
  uint8_t event=0;
  if(!M5.In_I2C.readRegister(0x34,0x04,&event,1,100000) || (event&128))return;
 }
 keyWake=false;
}
static void acceptEmergencyBoot(){

 if(!pocketboard::supported()||
    M5.Display.width()!=240||M5.Display.height()!=135||!low(latch()))return;
 const auto *run=esp_ota_get_running_partition();
 esp_ota_img_states_t state;
 if(run && esp_ota_get_state_partition(run,&state)==ESP_OK && state==ESP_OTA_IMG_PENDING_VERIFY){
  retained.pendingUpdate=1;
  retained.seal();
  PUpdate::confirmBoot();
 }
}

static void postBoot(){
 const int v=read();
 if(!coldLock&&!confirmed(v))return;
 if(!coldLock){
  retained={};
  retained.since=sleepclock::wallUs();
  retained.seal();
  if(v>Collapse)latch(true,v);
 }

 bool high=monitor.confirmed || retained.high>=3;
 if(high&&valid(v)&&v>=Resume){
  delay(150);int second=read();delay(150);int third=read();
  if(resume(true,tud_mounted(),monitor.rise,retained.floorMv,v,second,third)){
   recovering=true;
   showFault=retained.watchdog;
   retained.failures++;retained.seal();
   return;
  }
  retained.high=0;
 }
 bool show=(!coldLock||keyWake||arrival||esp_reset_reason()!=ESP_RST_DEEPSLEEP)&&
            valid(v)&&v>Collapse;
 if(show){
  Window window;if(!window.begin(v,false))sleep(true);
  const uint32_t start=millis();
  while(millis()-start<5000u){
   M5Cardputer.update();delay(20);
   if(!window.tick())break;
  }
 }

 if(!retained.floorMv && valid(v))retained.floorMv=v;
 if(show && read()>Collapse)acceptEmergencyBoot();
 retained.seal();
 sleep(true);
}
static void remember(){
 auto &book=instruments::alarms();
 const int64_t t=wall::approximate?0:sleepclock::wallUs();
 const uint32_t left=instruments::countdownLeft(millis());
 retained.since=t;
 retained.missed|=bool(audio::alarming()||alarms::pendingTimer||book.queued.sources);
 if(left!=UINT32_MAX){
  if(t&&left)retained.deadline=t+int64_t(left)*1000;
  else retained.missed=1;
 }
 if(t){
  static_assert(wakeclock::Capacity==24);
  uint64_t nowUs=esp_timer_get_time();
  for(unsigned i=0;i<book.data.count;i++)if(book.snoozeAt[i]){
   if(book.snoozeAt[i]>nowUs)retained.snooze[i]=t+(book.snoozeAt[i]-nowUs);
   else retained.missed=1;
  }
 }
 retained.seal();
}

struct Running {
 uint64_t at,deadline,check;
 bool intact()const{
  return check==(at^deadline^0x65c61493dece73cbULL) && at &&
         deadline>at && deadline-at<=5999000000ULL;
 }
};
RTC_NOINIT_ATTR Running running;
static void captureCountdown(){
 const uint32_t stamp=millis(), left=instruments::countdownLeft(stamp);
 static uint32_t previous=0,sampled=0;
 if(!left||left==UINT32_MAX||wall::approximate){
  if(running.check)running.check=0;
  return;
 }

 if(running.check&&stamp+left==previous&&stamp-sampled<1000u)return;
 const uint64_t t=sleepclock::wallUs();
 previous=stamp+left;sampled=stamp;
 running.check=0;
 if(!t)return;
 running.at=t;
 running.deadline=t+uint64_t(left)*1000;
 __sync_synchronize();
 running.check=t^running.deadline^0x65c61493dece73cbULL;
}
static void resumeTimers(){
 if(!recovering){
  const uint64_t t=wall::approximate?0:sleepclock::wallUs();
  if(running.intact() && t>=running.at){
   if(t<running.deadline)
    instruments::resumeCountdown(uint32_t((running.deadline-t+999)/1000),millis());
   else if(t-running.deadline<=120000000ULL)alarms::pendingTimer=true;
  }
  running.check=0;
  return;
 }
 running.check=0;
 startup=millis();
 auto &book=instruments::alarms();
 auto t=wall::approximate?0:sleepclock::wallUs();
 bool validClock=retained.since>0 && t>=retained.since;
 if(retained.pendingUpdate)wall::beginSync(false);

 showMissed=bool(retained.missed||book.queued.sources||book.missed);
 book.queued={};
 if(retained.deadline){
  auto remain=retained.deadline-t;
  if(validClock&&remain>0 && remain<=5999000000LL)
   instruments::resumeCountdown(uint32_t((remain+999)/1000),millis());
  else showMissed=true;
 }
 for(unsigned i=0;i<book.data.count;++i){
  if(retained.snooze[i]){
   if(validClock && retained.snooze[i]>t && retained.snooze[i]-t<=300000000LL){
    book.snoozeAt[i]=esp_timer_get_time()+retained.snooze[i]-t;
    book.hasSnooze=true;
   }else showMissed=true;
  }
  if(validClock){
   int64_t next=wakeclock::Book::next(book.data.entries[i],retained.since/1000000+profile.zone*60);
   if(next && next<=t/1000000+profile.zone*60)showMissed=true;
  }
 }
 book.missed|=showMissed;
}
static void stable(){
 if(!recovering || !baseReady || page.p==Welcome || !valid(mv) || mv<=Empty ||
    now-startup<6000u)return;

 if(!latch(true,0)){startup=now;return;}
 retained={};recovering=false;
 if(showMissed)toast("Missed alarm or timer");
 else if(showFault)toast("Battery monitor used RTC");
}
static void drain(){

 if(page.p==Nimori)nimori::leave();
 if(page.p==Marble)marble::leave();
 musicDesk::close();
 if(page.p==MusicStudio)studio::leave();
 arcade::commit();
 storage::cancel();
 PocketVM::select(-1);
 const uint32_t begin=millis();
 while(storage::ready() && millis()-begin<1900u){
  const bool note=notes::emergencySave();
  const bool nano=PShell::emergencySave();
  if(note&&nano&&!arcade::busy())break;
  delay(10);
 }
 while(storage::ready() && millis()-begin<2500u&&!storage::quiesce())delay(10);
}
[[noreturn]] static void enter(int voltage,bool dark=false,bool suspended=false){
 const bool collapse=voltage<=Collapse;
 const uint32_t failures=recovering?retained.failures:0;
 retained={};retained.failures=failures;
 retained.pendingUpdate=wall::invited&&!wall::explicitRequest;
 remember();
 if(!collapse)latch(true,voltage);
 if(!suspended){
  if(keyhost::active())keyhost::leave();
  radios::setBle(false);
  comm50::hangup();voice50::stop();net50::sleep();windows50::started=false;radios::setWifi(false);
  if(page.p==Receive)PUpdate::cancel();
  liftwake::stop();
  if(M5.Mic.isRunning())M5.Mic.end();
  audio::powerDown();
 }
 screen::present(scene,0);
 uint32_t t=millis();
 while(!screen::dark()&&millis()-t<100)delay(1);
 bool visible=!dark&&!collapse&&screen::dark();
 cable={};arrival=false;
 Window window;
 if(visible)visible=window.begin(voltage,true);
 t=millis();
 if(!collapse){
  bootAudioPending=false;
  save();wall::prepareRestart();alarms::commit(instruments::alarms());
  drain();
 }
 while(visible && millis()-t<5000){
  M5Cardputer.update();delay(20);
  if(!window.tick())break;
 }
 M5.Display.setBrightness(0);
 delay(100);
 int floor=read();
 if(valid(floor))retained.floorMv=floor;
 if(!baseReady&&visible&&floor>Collapse)acceptEmergencyBoot();
 retained.seal();
 sleep(true);
}
static bool standbySample(){

 static uint32_t prev=0;
 if(uint32_t(millis()-prev)<15000u)return false;
 prev=millis();
 const int v=read();
 return low(v)||restBattery.probe(prev,v,lowBattery,fuel,true);
}
static void beforeSleep(){
 const int v=read();
 if(confirmed(v))enter(std::min(v,read()),true);
}
static void afterSleep(bool key){
 const int v=read();
 if(confirmed(v)){
  if(key && v>Collapse){M5.Display.wakeup();delay(125);}
  enter(std::min(v,read()),!key,true);
 }
}
static void sample(int v){
 if(guard.sample(now,v))enter(v,blank);
 if(guard.count)nextBattery=now+1000;

 static bool prepared=false;
 if(v>=Resume+100)prepared=false;
 if(!prepared && v>Empty&&v<=FinalWarning && fuel.criticalCount>=2 &&
    !bootAudioPending&&!audio::alarming()&&page.p!=Receive&&page.p!=Clear){
  prepared=true;
  storage::cancel();save();wall::checkpoint();
  if(!notes::busy()&&notes::unsaved())notes::emergencySave();
 }
}
}
