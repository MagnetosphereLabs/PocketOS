namespace standby {
idle::Policy policy;
bool draining=false;
static bool keyLatched=false;
static bool matrixWake(){return pocketboard::classic();}
static bool digitalKey(){
 return digitalRead(0)==LOW||(pocketboard::classic()?
    !M5Cardputer.Keyboard.keyList().empty():digitalRead(11)==LOW);
}
static bool keyDetected(){return keyLatched||digitalKey();}
static int releaseMatrix(bool fault){
 const int answer=pocketulp::stopKeys(fault);
 if(answer>0)keyLatched=true;
 return answer;
}
uint32_t resumed=0;
bool eligible(){
 if(comm50::air914::listening())return false;
 if(music::active()||pmusic::lib::busy()||pdrive::busy()||deskNotice.kind||comm50::busy()||access50::writing()||comm50::exclusive()||voice50::active()||windows50::win||restBattery.checking||lowBattery.visible||!baseReady||!screen::dark()||interactive()||gameLive()||sensors::snapshot().crtBusy||
    (vault50::usable()&&!storage::ready())||storage::busy()||native04::busy()||PocketVM::running()||PShell::working()||
    notes::busy()||contacts::busy()||planner::ringing()||arcade::busy()||scanning||joining||alertPending||wall::invited||
    audio::ramp.busy()||audio::queued>=0||audio::samplePending||M5.Speaker.isPlaying()||M5.Mic.isRunning()||
    keyhost::pairing()||radios::pending())return false;

 if(bool(Serial)&&keyhost::usbConnected())return false;
 return M5Cardputer.Keyboard.keyList().empty()&&!digitalKey();
}
bool wakeKey(){
 const bool down=rtc_gpio_get_level(GPIO_NUM_0)==LOW||(pocketboard::classic()?
     pocketulp::keyPressed():rtc_gpio_get_level(GPIO_NUM_11)==LOW);
 if(down&&pocketboard::classic())keyLatched=true;
 return down;
}
bool motionWake(){

 return wakeKey()||liftwake::poll(millis(),true,true);
}
uint64_t nextDeadline(){
 return std::min({windows50::until(),alarms::nextUs(),planner::until(),background.until(esp_timer_get_time())});
}
bool suspend(){
 constexpr auto irq=GPIO_NUM_11,button=GPIO_NUM_0;
 const bool matrix=pocketboard::classic();
 keyLatched=false;
 const bool ble=keyhost::bleOn(), wifi=wifiOn, reconnect=wifiOn&&linked;
 if(ble&&!keyhost::setBLE(false))return false;
 if(wifi&&!station04::pause()){radios::restore(false,false,ble);return false;}

 const bool usb=tud_disconnect();
 M5.Display.sleep();
 const uint32_t sleepAt=millis();
 const bool isolated=audio::powerDown();

 if(matrix){
  do{
   M5Cardputer.update();
   keyLatched|=digitalKey();
   if(millis()-sleepAt>=125)break;
   delay(4);
  }while(true);
 }else audio::waitFrom(sleepAt,125);
 bool slept=false;

 const uint64_t mask=(1ULL<<button)|(matrix?0:(1ULL<<irq));
 if(isolated&&esp_sleep_pd_config(ESP_PD_DOMAIN_RTC_PERIPH,ESP_PD_OPTION_ON)==ESP_OK&&
    rtc_gpio_pullup_en(button)==ESP_OK&&rtc_gpio_pulldown_dis(button)==ESP_OK&&
    esp_sleep_enable_ext1_wakeup(mask,ESP_EXT1_WAKEUP_ANY_LOW)==ESP_OK){

  if(keyDetected())slept=true;
  else if(matrix)slept=sleepclock::start(matrixWake,nullptr,
   {nextDeadline,pocketulp::startKeys,pocketulp::keysHealthy,releaseMatrix,wakeKey,true})==ESP_OK;
  else slept=sleepclock::start(liftwake::active,motionWake,
   {nextDeadline,liftwake::beginULP,liftwake::healthyULP,liftwake::endULP,wakeKey})==ESP_OK;
  esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_EXT1);
 }
 for(gpio_num_t pin:{irq,button}){
  if(matrix&&pin==irq)continue;
  rtc_gpio_hold_dis(pin);rtc_gpio_deinit(pin);gpio_set_direction(pin,GPIO_MODE_INPUT);
 }
 gpio_pullup_en(button);
 esp_sleep_pd_config(ESP_PD_DOMAIN_RTC_PERIPH,ESP_PD_OPTION_AUTO);
 if(matrix){
  M5Cardputer.update();
  keyLatched|=digitalKey();
 }
 slept=slept||keyDetected();
 const bool maintenance=slept&&!keyDetected()&&
   alarms::nextUs()>500000&&planner::until()>500000&&
   (windows50::until()<=500000||restBattery.requested||background.until(esp_timer_get_time())<=500000);
 if(slept&&!maintenance)liftwake::stop();
 if(slept){windows50::prior=false;access50::lock();windows50::standby=maintenance;windows50::closing=false;}
 if(maintenance){
  windows50::bleDeferred|=ble;
  if(windows50::until()<=500000)windows50::beginWindow();
 }
 if(slept)depletion::afterSleep(keyDetected());

 if(slept)adaptive912::beforeOutput();
 M5.Display.wakeup();
 if(usb)tud_connect();

 const uint32_t panelAt=millis();
 gain();
 if(maintenance&&!windows50::win){linked=false;wifiOn=false;}
 else radios::restore(wifi||(windows50::started&&windows50::want),reconnect,maintenance?false:(ble||windows50::bleDeferred));
 if(!maintenance)windows50::bleDeferred=false;
 audio::waitFrom(panelAt,125);
 return slept;
}
bool check(uint32_t timeout){
 policy.observe(blank,now);
 if(!policy.due(now,timeout))return false;
 if(!eligible())return false;
 if(nextDeadline()<=500000){if(windows50::closing)windows50::enableInteractive();return false;}
 if(!windows50::quiesce())return false;
 depletion::beforeSleep();
 save();wall::checkpoint();
#ifdef POCKET_NATIVE_PAGING
 if(vault50::usable()){

  native04::standbyHandoff(true);
  bool held=storageHandoff();
  native04::standbyHandoff(false);
  if(!held){windows50::enableInteractive();policy.failed();return false;}
 }
#endif
 bool panelIdle=mirror914::suspend();
 bool ok=panelIdle&&suspend();
 mirror914::resume();
#ifdef POCKET_NATIVE_PAGING
 if(vault50::usable())storage::resume();
#endif
 now=millis();
 if(!ok){windows50::enableInteractive();restBattery.requested=false;policy.failed();return false;}

 if(restBattery.resume(alarms::nextUs()>500000&&planner::until()>500000&&
    !keyDetected(),now)){
  nextBattery=now;return false;
 }
 if(windows50::win){nextBattery=now;return false;}

 if(background.until(esp_timer_get_time())<=500000&&alarms::nextUs()>500000&&planner::until()>500000&&
    !keyDetected()){
  nextBattery=now;return false;
 }

 adaptive912::beforeOutput();
 draining=true;resumed=lastKey=now;blank=false;dirty=true;
 policy.observe(false,now);
 home();boost();
 nextBattery=now;
 static uint32_t reported=0;
 if(reported!=liftwake::faults()){
  reported=liftwake::faults();
  auto status=liftwake::status();
  if(!strncmp(status,"CPU",3)||strstr(status,"unavailable")||strstr(status,"error"))toast(status);
 }
 return true;
}
}
