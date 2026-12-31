namespace wall {
constexpr uint32_t validFrom=1640995200,validTo=2145916800,estimateTag=0x434c4b32;
RTC_NOINIT_ATTR uint32_t hint;
bool approximate=false,invited=false,explicitRequest=false,discard=false;
constexpr uint32_t checkpointMs=60000u,retryMs=15000u;
uint32_t lastSaved=0,stamp=0,opened=0,lastInvite=0;
bool retry=false;
char line[48];unsigned used=0;
bool received=false,requestedNetwork=false;
std::atomic<bool> ntpReady{false};
bool valid(time_t t){return t>=validFrom && t<validTo;}

uint32_t stored(){
 if(!persistent)return 0;
 uint32_t prior=0;
 prior=prefs.getUInt("utcSec",0);
 if(valid(prior))return prior;
 if(prefs.getBytesLength("lastUtc")==4&&prefs.getBytes("lastUtc",&prior,4)==4&&valid(prior))return prior;
 return 0;
}
void checkpoint(){

 lastSaved=millis();
 if(!persistent)return;
 const time_t t=time(nullptr);
 if(!valid(t))return;
 const uint32_t value=uint32_t(t);

 if(value==stamp){retry=false;return;}
 retry=prefs.putUInt("utcSec",value)!=4;
 if(!retry)stamp=value;
}
void maintain(){
 if(uint32_t(millis()-lastSaved)>=(retry?retryMs:checkpointMs))checkpoint();
}

struct RestartTime {
 uint64_t tick;
 int32_t zone;
 uint32_t seconds,micros,period,confidence,seal;
 uint32_t checksum()const{
  uint32_t h=0x55544334u;
  for(uint32_t word:{uint32_t(tick),uint32_t(tick>>32),uint32_t(zone),seconds,micros,period,confidence})
   h=(h^word)*16777619u;
  return h|1u;
 }
};
RTC_NOINIT_ATTR RestartTime handoff;
constexpr uint64_t tickMask=(1ULL<<48)-1;
void prepareRestart(){
 handoff.seal=0;
 checkpoint();
 timeval tv{};
 if(gettimeofday(&tv,nullptr)||!valid(tv.tv_sec))return;
 handoff.tick=rtc_time_get()&tickMask;
 handoff.zone=profile.zone;
 handoff.seconds=uint32_t(tv.tv_sec);handoff.micros=uint32_t(tv.tv_usec);
 handoff.period=rtc_clk_slow_freq_get()==RTC_SLOW_FREQ_RTC?esp_clk_slowclk_cal_get():0;
 if(!handoff.period)handoff.period=esp_clk_slowclk_cal_get();
 handoff.confidence=approximate?estimateTag:0;
 __sync_synchronize();
 handoff.seal=handoff.checksum();
 __sync_synchronize();
}
bool resumeRestart(){
 const RestartTime r=handoff;
 handoff.seal=0;
 __sync_synchronize();
 bool fromEmergency=false;
 fromEmergency=esp_reset_reason()==ESP_RST_DEEPSLEEP;
 if((!fromEmergency&&esp_reset_reason()!=ESP_RST_SW)||r.seal!=r.checksum()||!valid(r.seconds)||
    r.zone< -720||r.zone>840||r.micros>=1000000u||(r.confidence&&r.confidence!=estimateTag))return false;

 const uint64_t ticks=(rtc_time_get()-r.tick)&tickMask;
 const uint64_t boot=esp_timer_get_time();
 if(boot>60000000ULL)return false;
 uint64_t elapsed=boot;
 constexpr uint32_t q=1u<<RTC_CLK_CAL_FRACT;
 if(fromEmergency){

  if(!ticks||ticks>450000000000ULL||r.period<4*q||r.period>21*q)return false;
  elapsed=(ticks/q)*r.period+((ticks%q)*r.period+q/2)/q;
  if(elapsed<boot||elapsed>30ULL*86400*1000000)return false;
 }else if(r.period>=4*q&&r.period<=11*q&&ticks<=16000000ULL&&
    rtc_clk_slow_freq_get()==RTC_SLOW_FREQ_RTC){
  const uint64_t us=(ticks*r.period+q/2)/q;
  if(us>=boot&&us<=boot+3000000ULL)elapsed=us;
 }
 const uint64_t sub=r.micros+elapsed;
 const uint32_t seconds=r.seconds+uint32_t(sub/1000000);
 if(!valid(seconds))return false;
 timeval tv={time_t(seconds),long(sub%1000000)};
 if(settimeofday(&tv,nullptr))return false;
 if(profile.zone!=r.zone){profile.zone=r.zone;modified();}
 hint=r.confidence;approximate=hint==estimateTag;
 return true;
}
void fresh(){
 approximate=false;hint=0;checkpoint();dirty=true;
}
void stop(){invited=explicitRequest=false;used=0;discard=false;}
void beginSync(bool request){
 stop();invited=true;explicitRequest=request;opened=now;lastInvite=now-400;
}
void restore(){
 lastSaved=millis();retry=false;
 stamp=stored();
 approximate=false;
 if(!resumeRestart()){
  if(valid(time(nullptr)))approximate=hint==estimateTag;
  else if(stamp){
   timeval tv={time_t(stamp),0};
   if(!settimeofday(&tv,nullptr)){approximate=true;hint=estimateTag;}
  }
 }
 sleepclock::onMaintenance=maintain;
 sntp_set_time_sync_notification_cb([](timeval*){ntpReady.store(true);});
 esp_ota_img_states_t state;
 auto run=esp_ota_get_running_partition();
 if(run&&esp_ota_get_state_partition(run,&state)==ESP_OK&&state==ESP_OTA_IMG_PENDING_VERIFY)
  beginSync(false);
}
bool parse(const char* s){
 constexpr char tag[]="POCKET-TIME/1 ";
 if(strncmp(s,tag,sizeof(tag)-1))return false;
 const char* p=s+sizeof(tag)-1;
 if(strlen(p)<13)return false;
 uint64_t t=0;
 for(int i=0;i<10;i++){if(*p<'0'||*p>'9')return false;t=10*t+(*p++-'0');}
 if(t<validFrom||t>=validTo||*p++!=' ')return false;
 bool neg=*p=='-';if(neg||*p=='+')p++;
 if(!*p||strlen(p)>3)return false;
 int zone=0;
 for(;*p;p++){if(*p<'0'||*p>'9')return false;zone=zone*10+(*p-'0');}
 if(neg)zone=-zone;if(zone< -720||zone>840)return false;
 timeval tv={time_t(t),0};
 if(settimeofday(&tv,nullptr))return false;
 if(profile.zone!=zone){profile.zone=zone;modified();save();}
 fresh();return true;
}
void update(bool reserved,bool quietFlash=false){

 static bool due=false;
 if(ntpReady.exchange(false)&&valid(time(nullptr))){
  approximate=false;hint=0;dirty=true;due=true;
  received=true;if(requestedNetwork&&!reserved)toast("Network clock updated");requestedNetwork=false;
 }
 if(due&&!quietFlash){checkpoint();due=false;}

 if(!reserved&&!quietFlash)maintain();
 if(!invited)return;
 if(reserved){stop();return;}
 if(now-opened>=90000u){bool show=explicitRequest;stop();if(show)toast("USB clock timed out");return;}
 if(!Serial)return;
 if(now-lastInvite>=400&&Serial.availableForWrite()>=20){
  Serial.print("POCKET-TIME/1 READY\n");lastInvite=now;
 }
 for(int i=0;i<72&&Serial.available();i++){
  int b=Serial.read();if(b<0)break;
  if(b=='\n'){
   line[used]=0;
   if(!discard&&parse(line)){
    Serial.print("POCKET-TIME/1 OK\n");stop();toast("Clock set from PC");return;
   }
   used=0;discard=false;
  }else if(b!='\r'){
   if(b<32||b>126||used>=sizeof(line)-1)discard=true;
   else if(!discard)line[used++]=char(b);
  }
 }
}
}
