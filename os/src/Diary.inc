namespace planner {
using namespace diary;
using namespace PShell;
struct Row {Item data; int32_t due=End;};
static Row* chunks[Capacity/8]{};
static int active=-1,dueAt=End,previous=0;
static unsigned playsLeft=0;
static uint32_t shownAt=0,soundAt=0;
static bool loaded=false,broken=false;
static int slotCount=0;

static struct MonthDots {
 int first=0;
 uint32_t events=0,reminders=0;
} dots;
static int localMinute(){
 auto local=alarms::local(time(nullptr));
 int m=local/60;
 return m>=First*1440&&m<End?m:0;
}
static int today(){
 int64_t s=int64_t(time(nullptr))+profile.zone*60;
 return s/86400>=First&&s/86400<=diary::Last?s/86400:First;
}
static Row* row(int i){
 if(i<0||i>=Capacity)return nullptr;
 auto b=chunks[i/8];return b&&b[i%8].data.name[0]?b+i%8:nullptr;
}
static Row* ensure(int i){
 auto& b=chunks[i/8];
 if(!b)b=new(std::nothrow) Row[8];
 return b?b+i%8:nullptr;
}
static void keyName(int i,char* s){snprintf(s,10,"plan1%02u",unsigned(i));}
static void schedule(int m,bool fresh=false){
 dueAt=End;previous=m;
 if(!m)return;
 for(int i=0;i<slotCount;i++)if(auto p=row(i)){
  auto& v=p->data;

  int floor=m;
  if(fresh&&!v.repeat&&!v.event)floor=m-1440;
  p->due=v.next(floor);
  dueAt=std::min(dueAt,int(p->due));
 }
}
static void load(){
 if(loaded)return;
 loaded=true;dots.first=0;
 if(!persistent){broken=true;return;}
 for(int i=0;i<Capacity;i++){
  char key[10];keyName(i,key);
  size_t n=prefs.getBytesLength(key);if(!n)continue;
  if(n==1){uint8_t marker=1;if(prefs.getBytes(key,&marker,1)!=1||marker)broken=true;continue;}
  Item v{};
  if(n!=sizeof v||prefs.getBytes(key,&v,n)!=n||!v.valid()){broken=true;continue;}
  auto p=ensure(i);if(!p){broken=true;continue;}
  p->data=v;slotCount=i+1;
 }
 schedule(localMinute(),true);
 if(broken)toast("Check planner storage");
}
static int freeSlot(){for(int i=0;i<Capacity;i++)if(!row(i))return i;return -1;}
static bool store(int i,Item v){
 if(!loaded)load();
 if(broken||!persistent||i<0||i>=Capacity){toast(i<0?"Planner full":"Storage unavailable");return false;}
 auto p=ensure(i);if(!p){toast("Memory busy");return false;}
 char key[10];keyName(i,key);
 v.sum=v.check();
 if(v.name[0]&&!v.valid()){toast("Check date and time");return false;}

 size_t n=v.name[0]?sizeof v:1;
 if(prefs.putBytes(key,&v,n)!=n){toast("Could not save");return false;}

 if(i==active){
  active=-1;playsLeft=0;dirty=true;
  if(audio::queued>=52&&audio::queued<=55)audio::queued=-1;
 }
 dots.first=0;
 p->data=v;slotCount=std::max(slotCount,i+1);
 int m=localMinute();
 p->due=v.name[0]?v.next(m):End;
 if(!v.name[0]){

  auto& group=chunks[i/8];
  unsigned j=0;while(j<8&&!group[j].data.name[0])++j;
  if(j==8){delete[] group;group=nullptr;}
  while(slotCount&&!row(slotCount-1))--slotCount;
 }
 dueAt=End;
 for(int j=0;j<slotCount;j++)if(auto r=row(j))dueAt=std::min(dueAt,int(r->due));
 return true;
}
static uint64_t until(){
 if(!loaded||active>=0)return 0;
 if(dueAt==End)return UINT64_MAX;
 int64_t s=alarms::local(time(nullptr));
 if(!s)return UINT64_MAX;
 int64_t left=dueAt*60LL-s;
 return left<=0?0:uint64_t(left)*1000000;
}
static bool ringing(){return row(active)!=nullptr;}
static bool finish(bool snooze){
 auto p=row(active);if(!p)return false;
 Item v=p->data;
 int m=localMinute();
 v.last=std::max(p->due,m);v.snooze=snooze&&m?m+5:0;
 if(!store(active,v)){

  p->data=v;p->due=v.next(m);schedule(m);
 }else if(snooze)toast("Snoozed for 5 min");
 if(audio::queued>=52&&audio::queued<=55)audio::queued=-1;
 active=-1;dirty=true;lastKey=now;return true;
}
static void sound(int tone){
 if(tone&&audio::noticeVolume&&!audio::alarming()&&audio::queued!=audio::powerCue)
  audio::queued=51+tone;
}
static bool service(bool allow){
 if(!loaded){if(!allow)return false;load();}
 if(!allow)return false;
 if(active>=0&&!row(active)){active=-1;playsLeft=0;dirty=true;}
 if(active>=0){
  if(now-shownAt>=30000){finish(false);return false;}
  if(playsLeft&&int32_t(now-soundAt)>=0&&!M5.Speaker.isPlaying(0)&&!M5.Mic.isRunning()&&
    !audio::releasing()&&audio::queued!=audio::powerCue&&
    (!audio::started||uint32_t(now-audio::startTime)>=audio::minGap)){
   sound(row(active)->data.tone);playsLeft--;soundAt=now+1050;
  }
  return false;
 }
 if(!slotCount)return false;
 int m=localMinute();
 if(m!=previous){
  if(!previous||!m||m<previous||m-previous>2)schedule(m,!previous);
  previous=m;
 }
 if(!m||m<dueAt)return false;
 for(int i=0;i<slotCount;i++)if(auto p=row(i);p&&p->due<=m){
  active=i;shownAt=soundAt=now;playsLeft=p->data.tone?p->data.plays:0;
  dirty=true;return true;
 }
 return false;
}
static void overlay(bool locked=false){
 auto& c=scene;
 auto current=row(active);if(!current)return;
 auto& v=current->data;
 c.begin(profile.theme,profile.accent,profile.face);
 c.surface(6,5,228,125,16,mix(c.plate,c.accent,2),c.plate,mix(c.plate,c.accent,6));
 c.icon(19,14,v.event?33:34,25);
 c.text(54,27,v.event?"Calendar event":"Reminder",Nav,c.accent,159);

 char lines[3][56]{};
 const char* a=locked?"Unlock to view":v.name;
 int count=0;
 while(*a&&count<3){
  char* line=lines[count++];
  int n=ui::fitPrefix(a,Nav,204);
  memcpy(line,a,n);line[n]=0;
  if(a[n]&&count<3){
   const char* space=strrchr(line,' ');
   if(space&&space-line>n/2&&int(strlen(a)-(space-line))<=17*(3-count)){
    n=int(space-line);line[n]=0;
   }
  }
  a+=n;while(*a==' ')++a;
 }
 for(int i=0;i<count;i++){
  Face face=count==1&&width(lines[i],Bold)<=198?Bold:Nav;
  c.text(120,70-(count-1)*9+i*18,lines[i],face,c.fg,206,1);
 }
 c.keys(120,113,"A = Done    S = Snooze 5m",c.accent,c.fg);
}
}
