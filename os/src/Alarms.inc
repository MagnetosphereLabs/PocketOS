namespace alarms {
static uint8_t tone=0;
static uint32_t durationMs=0;
static char label[17]{};
static bool pendingTimer=false;
static uint32_t retryAt=0;
static int64_t local(time_t utc){
  if(wall::approximate||!wall::valid(utc))return 0;
  return int64_t(utc)+int64_t(profile.zone)*60;
}
static void begin(){
  auto &book=instruments::alarms();
  book=wakeclock::Book{};
  bool any=false,good=false;
  for(auto key:{"alarmA","alarmB"}){
    if(!persistent||!prefs.getBytesLength(key))continue;
    any=true;wakeclock::Saved s;
    if(prefs.getBytesLength(key)!=sizeof s||prefs.getBytes(key,&s,sizeof s)!=sizeof s||!s.valid())continue;
    if(!good||int32_t(s.generation-book.data.generation)>0)book.data=s;
    good=true;
  }
  book.fault=!persistent||(any&&!good);
  book.service(local(time(nullptr)),esp_timer_get_time());
}
static void commit(wakeclock::Book& book){
  if(!book.changed||!persistent)return;
  if(book.fault&&retryAt&&int32_t(now-retryAt)<0)return;
  auto copy=book.data;
  ++copy.generation;copy.sum=copy.check();
  auto key=(copy.generation&1)?"alarmA":"alarmB";
  if(prefs.putBytes(key,&copy,sizeof copy)==sizeof copy){
    book.data=copy;book.changed=false;book.fault=false;retryAt=0;
  }else{
    if(!book.fault)toast("Alarm save failed");
    book.fault=true;retryAt=now+15000;
  }
}
static bool tick(bool deferWrite=false,bool holdAlert=false){
  auto &book=instruments::alarms();
  pendingTimer|=instruments::tick(now);
  book.service(local(time(nullptr)),esp_timer_get_time());
  if(!deferWrite)commit(book);

  if(holdAlert||audio::alarming())return false;
  if(book.pop()){
    tone=book.sounding.tone;durationMs=book.sounding.durationMs;
    snprintf(label,sizeof label,"%s",book.sounding.label);
    return true;
  }
  if(!pendingTimer)return false;
  tone=0;durationMs=0;label[0]=0;pendingTimer=false;return true;
}
static bool snooze(){
  return durationMs&&instruments::alarms().snooze(esp_timer_get_time());
}
static uint64_t nextUs(){
  if(pendingTimer)return 0;
  uint32_t left=instruments::countdownLeft(millis());
  uint64_t countdown=left==UINT32_MAX?UINT64_MAX:uint64_t(left)*1000;
  timeval tv{};
  if(gettimeofday(&tv,nullptr))return 0;
  return std::min(countdown,instruments::alarms().until(local(tv.tv_sec),tv.tv_usec,esp_timer_get_time()));
}
}
