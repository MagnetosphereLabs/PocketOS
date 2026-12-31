namespace access50 {
enum Step:uint8_t{Off,Unlock,ConfirmOld,PassMenu,NewPin,ConfirmPin,DisplayName,SetupWifi,OpenPasswords,Failure};
static Step state=Off;
static bool welcome=false,filesStarted=false;
struct Form {
 char input[33]{},first[33]{};
 const char* problem=nullptr;
 uint32_t stamp=0,until=0;
 uint8_t failures=0;
 std::atomic<int> task{0};
 bool setting=false,resuming=false;
};
static Form* form=nullptr;
static bool active(){return state!=Off;}
static bool locked(){return state==Unlock||state==Failure;}
static bool writing(){return active()&&form&&form->task.load()!=0;}
static void clear(char* p){for(unsigned i=0;i<33;i++)((volatile char*)p)[i]=0;}
static void show(Step s){
 if(!form)form=new(std::nothrow) Form;
 state=form?s:Failure;
 if(form){clear(form->input);form->problem=nullptr;form->stamp=now;}
 lastKey=now;dirty=true;message[0]=0;
}
static void end(){
 if(form){clear(form->input);clear(form->first);delete form;form=nullptr;}
 state=Off;dirty=true;lastKey=now;
}
static void finishSetup(){
 if(persistent){uint8_t done=1;prefs.putBytes("setup67",&done,1);}
 welcome=false;end();
}
static void begin(){
 filesStarted=false;
 uint8_t step=0;
 if(persistent&&prefs.getBytesLength("setup67")==1)prefs.getBytes("setup67",&step,1);

 resetRequired=persistent&&!step&&(prefs.rawLength("setup50")||prefs.rawLength("a")||prefs.rawLength("b"));
 const bool setup=persistent&&!resetRequired&&(step==2||!step);
 if(setup&&!step){uint8_t pending=2;if(prefs.putBytes("setup67",&pending,1)!=1){show(Failure);return;}}
 if(!persistent||!vault50::begin(setup)){show(Failure);return;}
 if(vault50::protectedBoot()){welcome=setup;show(Unlock);return;}
 if(setup){welcome=true;show(DisplayName);}
}
static void startFiles(){
 if(!filesStarted&&!writing()&&vault50::usable()&&!bootAudioPending){storage::start();filesStarted=true;}
}

static uint32_t darkAt=0;
static bool pendingLock=false;
static void dark(){
 if(!pendingLock&&!locked()&&!welcome&&vault50::protectedBoot()){
  darkAt=now;pendingLock=true;
 }
}
static void lock(){
 if(writing())return;
 pendingLock=false;
 if(state==Unlock&&form){clear(form->first);clear(form->input);}
 if(!welcome&&state!=Failure&&vault50::protectedBoot()){

  if(state!=Unlock){
   if(form)clear(form->first);
   show(Unlock);
  }
  if(form)form->resuming=vault50::usable();
 }
}
static void checkLock(){
 if(!pendingLock||uint32_t(now-darkAt)<idle::DarkMs||writing())return;

 const uint32_t before=lastKey;
 lock();
 lastKey=before;
}
static void configure(){show(vault50::protectedBoot()?ConfirmOld:NewPin);}
static void run(void* arg){
 auto f=(Form*)arg;

 int result;
 if(f->setting)result=vault50::set(f->first)?2:-2;
 else{
  using Check=vault50::Check;
  Check check=vault50::checkAccess(f->first,f->resuming);

  if(check==Check::Unavailable){
#ifdef ARDUINO
   vTaskDelay(2);
#endif
   check=vault50::checkAccess(f->first,false);
  }
  result=check==Check::Accepted?2:check==Check::Rejected?-1:-2;
 }
 clear(f->first);f->task.store(result);
 vTaskDelete(nullptr);
}
static void submit(bool set){
 memcpy(form->first,form->input,sizeof form->first);clear(form->input);
 form->resuming=form->resuming&&state==Unlock&&!welcome&&!set;
 form->setting=set;form->task.store(1);dirty=true;

#if defined(CONFIG_ESP_TASK_WDT_CHECK_IDLE_TASK_CPU1) && CONFIG_ESP_TASK_WDT_CHECK_IDLE_TASK_CPU1
 constexpr unsigned priority=tskIDLE_PRIORITY;
#else
 constexpr unsigned priority=1;
#endif
 auto launch=[&]{return xTaskCreatePinnedToCore(run,"Unlock",5120,form,priority,nullptr,1)==pdPASS;};
 bool launched=launch();
 if(!launched){

#ifdef ARDUINO
  vTaskDelay(2);
#endif
  launched=launch();
 }
 if(!launched){
  clear(form->first);form->task.store(0);
  if(state==ConfirmPin)show(NewPin);
  form->problem="Please retry";
 }
}
static void tick(){
 if(!form)return;
 if(form->until&&int32_t(now-form->until)>=0){form->until=0;form->problem=nullptr;dirty=true;}
 int t=form->task.load();if(!t)return;
 lastKey=now;if(t==1)return;
 form->task.store(0);
 if(t<0){
  if(state==ConfirmPin)show(NewPin);
  form->problem=form->setting?"Could not save":t==-2?"Please retry":"Try again";
  if(t==-1&&form->failures<10)++form->failures;
  if(t==-1&&form->failures>=4){
   form->until=now+(1000u<<std::min(6,int(form->failures)-4));
   if(!form->until)form->until=1;
  }
  dirty=true;return;
 }
 if(state==OpenPasswords){
  end();
  if(page.p==Passwords&&!blank)passwords::authenticated();
  return;
 }
 if(state==ConfirmOld){form->failures=0;show(PassMenu);}

 else if(welcome)show(state==Unlock?DisplayName:SetupWifi);
 else end();
}
static bool text(){return active()&&state!=PassMenu&&state!=SetupWifi;}
static bool animating(){return active()&&form&&(now-form->stamp<260||writing()||form->until);}
static void key(int k){
 if(!form||state==Failure||writing())return;
 if(form->until&&int32_t(now-form->until)<0)return;
 form->until=0;form->problem=nullptr;dirty=true;
 const bool enter=k==13||(!text()&&(k=='a'||k=='A'));
 if(k==27){
  if(state==Unlock){clear(form->input);return;}
  if(state==ConfirmPin){clear(form->first);show(NewPin);return;}
  if(welcome){if(state==DisplayName)show(vault50::protectedBoot()?SetupWifi:NewPin);else if(state==NewPin){clear(form->input);submit(true);}else finishSetup();return;}
  end();return;
 }
 if(state==SetupWifi){if(enter){finishSetup();push(Network);scan();}return;}
 if(state==PassMenu){
  if(enter)show(NewPin);
  else if(k==8||k==PShell::DELKEY){
   if(passwords::disk::busy()||vault50::passwordLockRequired()){
    form->problem="Remove saved logins and codes first";
    return;
   }
   clear(form->input);submit(true);
  }
  return;
 }
 auto &s=form->input;size_t n=strlen(s);
 if(k==8||k==PShell::DELKEY){if(n)s[n-1]=0;return;}
 if(enter){
  if(state==DisplayName){memset(profile.name,0,sizeof profile.name);memcpy(profile.name,s,std::min(n,sizeof profile.name-1));modified();show(vault50::protectedBoot()?SetupWifi:NewPin);return;}
  if(n<4){form->problem="Use at least 4 characters";return;}
  if(state==Unlock||state==ConfirmOld||state==OpenPasswords){submit(false);return;}
  if(state==NewPin){strcpy(form->first,s);show(ConfirmPin);return;}
  if(state==ConfirmPin){
   if(strcmp(form->first,s)){clear(s);form->problem="Doesn't match";return;}
   submit(true);
  }
 }else if(k>=32&&k<=126&&n<(state==DisplayName?19:32)){s[n]=char(k);s[n+1]=0;}
}
static void draw(){
 auto&c=scene;c.begin(profile.theme,profile.accent,profile.face);
 if(!form||state==Failure){c.text(120,63,"Storage unavailable",Bold,c.fg,220,1);return;}
 const int shift=profile.full?int(10*powf(1-std::min(1.f,(now-form->stamp)/240.f),3)):0;
 int center=120+shift;
 const bool name=state==DisplayName,wifi=state==SetupWifi,menu=state==PassMenu;
 const char* heading=state==OpenPasswords?"Unlock Passwords":state==Unlock?"Unlock PocketOS":state==ConfirmOld?"Current passcode":
  state==NewPin?"Create a passcode":state==ConfirmPin?"Confirm passcode":name?"Your display name":wifi?"Connect to Wi-Fi":"Passcode";
 if(welcome){
  const int n=wifi?2:state==Unlock?0:name?int(vault50::protectedBoot()):1;
  for(int i=0;i<3;i++)c.box(94+i*19,10,14,3,i==n?c.accent:c.plate,1);
 }else {

  c.arc(center,13,6,2,270,180,c.accent);
  c.box(center-5,13,2,5,c.accent);c.box(center+4,13,2,5,c.accent);
  c.box(center-8,16,17,11,c.accent,3);c.dot(center,21,2,c.bg);
 }
 c.text(center,40,heading,Bold,c.fg,224,1);
 c.surface(center-96,56,192,33,11,mix(c.plate,c.accent,2),c.plate,mix(c.plate,c.accent,5));
 const size_t n=strlen(form->input);
 if(writing())c.arc(center,72,8,2,(now/3)%360,250,c.accent);
 else if(wifi||menu||name)c.text(center,72,name?(n?form->input:"Name"):wifi?"Choose a network":"Change passcode",Nav,n||!name?c.fg:c.muted,178,1);
 else{
  int count=std::min(int(n),16);
  for(int i=0;i<count;++i)c.dot(center+(i*2-count+1)*5,72,3,c.accent);
  if(!count)c.text(center,72,"Passcode",Nav,c.muted,175,1);
  if(n>16){char len[5];snprintf(len,sizeof len,"%u",unsigned(n));c.text(232,72,len,Mini,c.muted,18,2);}
 }
 char timed[36];const char* detail=form->problem;
 if(!detail&&welcome&&state==Unlock)detail="Enter your existing passcode";
 if(form->until&&int32_t(form->until-now)>0){
  snprintf(timed,sizeof timed,"Try again in %us",unsigned(form->until-now+999)/1000);detail=timed;
 }
 if(!detail)detail=state==NewPin?"4 to 32 characters":wifi?"You can also do this later":menu?"Del = Turn off":name?"Shown on this device":state==ConfirmPin?"Type it again":"";
 c.text(center,102,detail,Mini,form->problem?rgb(0xff8175):c.muted,220,1);
 c.hint(state==Unlock?"Enter = Unlock":welcome&&state!=ConfirmPin&&state!=Unlock?"Enter = Continue    Esc = Skip":"Enter = Continue    Esc = Back");
}
}
