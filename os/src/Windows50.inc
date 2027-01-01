namespace windows50 {
static bool remotePause=false,labPause=false;
static bool started=false,have=false,want=false,prior=false,paused=false,
            standby=false,bleDeferred=false,win=false,netDone=false,closing=false;
static uint64_t attemptAt=0,checkAt=0,clockAt=0,waitingSince=0,phaseAt=0,windowAt=0,hardStop=0;
static uint8_t failed=0,misses=0;
constexpr uint64_t second=1000000ULL,interval=60*second,hour=3600*second;
struct Saved {
 char name[33],password[65];uint8_t ch,bssid[6];
};
static bool quietLab(bool enable){
 if(enable&&(remotePause||win||closing||standby||prior||(want&&have&&!paused)))return false;
 labPause=enable;return true;
}
static void need(bool enabled){
 if(!started||want==enabled)return;
 want=enabled;attemptAt=0;failed=0;
 uint8_t on=enabled;prefs.putBytes("w50",&on,1);
 if(!enabled){
  esp_sntp_stop();
  net50::sleep();waitingSince=0;prior=false;checkAt=0;win=closing=false;
 }
}
static void forget(){
 if(joining){radios::disconnect();paused=true;return;}
 if(have&&!secret50::erase("wire")){toast("Could not forget");return;}
 have=false;paused=true;radios::disconnect();toast("Network forgotten");
}
static bool joinKnown(){
 Saved a{};
 bool ok=secret50::get("wire",&a,sizeof a)&&a.name[0]&&!a.name[32]&&!a.password[64];
 if(ok){
#if defined(ARDUINO_ARCH_ESP32)
  if(page.p==SignalLab)signalLab::beforeJoin();
#endif
  station04::hint(a.ch,a.bssid);
  ok=station04::connect(a.name,a.password);
  if(ok){snprintf(ssid,sizeof ssid,"%s",a.name);joining=radios::silentRejoin=true;joinStart=now;}
 }
 for(volatile auto& x:a.password)x=0;
 return ok;
}
static void remember(){
 wifi_config_t cfg{};wifi_ap_record_t ap{};
 if(esp_wifi_get_config(WIFI_IF_STA,&cfg)!=ESP_OK||esp_wifi_sta_get_ap_info(&ap)!=ESP_OK)return;
 Saved a{},old{};
 memcpy(a.name,cfg.sta.ssid,32);memcpy(a.password,cfg.sta.password,64);
 memcpy(a.bssid,ap.bssid,6);a.ch=ap.primary;
 if(*a.name&&(!secret50::get("wire",&old,sizeof old)||memcmp(&old,&a,sizeof a))){
  if(secret50::put("wire",&a,sizeof a))have=true;
  else toast("Network could not be saved");
 }
 for(volatile auto& x:cfg.sta.password)x=0;
 for(volatile auto& x:a.password)x=0;
 for(volatile auto& x:old.password)x=0;
}

static void callPower(uint64_t t){
 static bool requested=false;
 static uint64_t retryAt=0;
 const bool live=voice50::mode()==voice50::Mode::Call;
 if(prior&&requested==live&&(!retryAt||t<retryAt))return;
 requested=live;
 retryAt=esp_wifi_set_ps(live?WIFI_PS_NONE:WIFI_PS_MIN_MODEM)==ESP_OK?0:t+second;
}
static void plan(uint64_t t){
 if(!checkAt)checkAt=t+interval;
 if(!clockAt)clockAt=t+hour;
}
static uint64_t until(){
 if(!started||!want||!have||paused||win)return UINT64_MAX;
 const uint64_t t=esp_timer_get_time();
 plan(t);
 if(!standby&&!closing)checkAt=t+interval;
 uint64_t at=net50::registered()?std::min(clockAt,checkAt):clockAt;
 if(at<attemptAt)at=attemptAt;
 return at<=t?0:at-t;
}
static void beginWindow(){
 const uint64_t t=esp_timer_get_time();
 win=true;prior=false;netDone=false;windowAt=t;hardStop=t+18*second;phaseAt=0;attemptAt=0;
 checkAt=t+interval;
 if(net50::registered())net50::check();
}
static void enableInteractive(){
 if(!standby&&!closing)return;
 standby=closing=win=netDone=false;attemptAt=0;failed=misses=0;
 if(bleDeferred){bleDeferred=false;radios::setBle(true);}
}
static bool quiesce(){
 if(!started||(!net50::registered()&&net50::idle()))return true;
 if(win)return false;
 if(!closing){closing=true;net50::sleep();}
 return net50::idle();
}
static void tick(){
 if(remotePause||labPause||!vault50::usable()||!baseReady||page.p==Welcome||bootAudioPending||!storage::ready())return;
 const uint64_t t=esp_timer_get_time();
 if(!started){
  if(!hosts915::begin())return;
  started=true;uint8_t on=0;
  if(persistent&&prefs.getBytesLength("w50")==1)prefs.getBytes("w50",&on,1);
  want=wifiOn||on;
  Saved saved{};have=secret50::get("wire",&saved,sizeof saved);
  for(volatile auto& x:saved.password)x=0;
  if(want&&!wifiOn)radios::setWifi(true);
  net50::begin();
 }
 if(!blank||comm50::exclusive()||(closing&&clockAt<=t+second))enableInteractive();
 if(busyPage()){net50::sleep();return;}
 if(!want){if(!net50::idle())net50::sleep();return;}
 if(standby&&!win&&!closing&&until()<=500000)beginWindow();
 if((standby&&!win)||closing)return;
 if(!wifiOn&&!radios::wifi.active&&t>=attemptAt){radios::setWifi(true);if(!wifiOn)attemptAt=t+second;}
 if(linked&&!prior){
  remember();failed=0;attemptAt=0;paused=false;
  if(!standby)checkAt=t+interval;
  if(!clockAt||clockAt<=t+(standby?interval:0))clockAt=t;
 }
 if(linked)callPower(t);
 if(!linked&&prior){if(waitingSince){esp_sntp_stop();clockAt=t;}waitingSince=0;if(!standby)attemptAt=t+second;}
 prior=linked;
 if(wifiOn&&have&&!paused&&!linked&&!joining&&!scanning&&!radios::pending()&&t>=attemptAt&&page.p!=Input){
  static const int delays[]={5,15,30,60,120,300};
  if(failed<6)++failed;
  attemptAt=t+second*delays[failed-1];
  joinKnown();
 }
 if(linked){
  if(!phaseAt)phaseAt=t;
  if(wall::received){
   wall::received=false;clockAt=t+hour;waitingSince=0;esp_sntp_stop();
  }
  if(waitingSince&&t-waitingSince>=4*second){waitingSince=0;clockAt=t+interval+second;esp_sntp_stop();}
  if(!waitingSince&&clockAt<=t+(win&&net50::registered()?interval:0)){
   waitingSince=t;clockAt=t+hour;
   configTime(0,0,"pool.ntp.org","time.cloudflare.com");
  }
 }
#if POCKET_ANONYMOUS_COUNT

 net50::setCounting(linked&&!blank&&!win&&!comm50::exclusive()&&
                    !wall::approximate&&wall::valid(time(nullptr)));
#endif
 if(!netDone)net50::tick(linked,win);
 if(!win){netDone=false;return;}
 if(!linked&&!phaseAt&&t-windowAt>=8*second)hardStop=t;
 const bool complete=linked&&!comm50::busy()&&!waitingSince&&(!net50::registered()||net50::checked());
 if(complete||t>=hardStop){
  if(!netDone){
   netDone=true;net50::sleep();
   if(waitingSince){esp_sntp_stop();waitingSince=0;clockAt=t+interval;}
   if(complete){misses=0;attemptAt=0;}
   else {misses=std::min<uint8_t>(5,misses+1);attemptAt=t+second*std::min(900,60<<(misses-1));}
  }
  if(net50::idle()){
   if(joining)radios::disconnect();
   win=false;phaseAt=0;
  }
 }
}
}
