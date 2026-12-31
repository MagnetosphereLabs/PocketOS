constexpr unsigned maxLines=8;
struct Landmark {
  char name[16];
  uint16_t az100;
};
struct Data {
  uint32_t magic=0x31504d43;
  int32_t latE6=0,lonE6=0;
  char zip[6]={};
  uint8_t located=0,count=0;
  Landmark line[maxLines]={};
  uint32_t checksum=0;
};
static_assert(sizeof(Data)==168 && offsetof(Data,checksum)==164);
uint32_t hashData(const Data& d){
  uint32_t v=2166136261u;
  auto bytes=reinterpret_cast<const uint8_t*>(&d);
  for(unsigned i=0;i<offsetof(Data,checksum);++i) v=(v^bytes[i])*16777619u;
  return v;
}
bool validData(const Data& d){
  if(d.magic!=Data{}.magic||hashData(d)!=d.checksum||d.count>maxLines||
     d.located>1||d.latE6>90000000||d.latE6< -90000000||
     d.lonE6>180000000||d.lonE6< -180000000||d.zip[5])return false;
  if(d.zip[0])for(int i=0;i<5;i++)if(d.zip[i]<'0'||d.zip[i]>'9')return false;
  for(unsigned i=0;i<d.count;i++){
    const auto& m=d.line[i];
    if(!m.name[0]||m.name[15]||m.az100>=36000)return false;
    for(const char* p=m.name;*p;p++)if(*p<32||*p>126)return false;
  }
  return true;
}
Reader readPrefs=nullptr;
Writer writePrefs=nullptr;
#ifdef POCKET_NATIVE_PAGING
native04::Block<Data> CompassBlock{native04::Compass};
#define saved ((*CompassBlock.get()))
#else
Data saved;
#endif
bool store(Data d){
  d.checksum=hashData(d);
  if(!validData(d)||!writePrefs||!writePrefs(&d,sizeof d))return false;
  saved=d;
  return true;
}
enum class View { Main, Tools, Zip, Lat, Lon, SetTime, Shadow, Lines, Point, Pick, Name, Erase, Clear };
enum class Tool { Sun, Lines, Save, Location, Bearing, Target, Count };
View view=View::Main;
Tool tool=Tool::Sun;
int active=0;
bool trueNorth=false, askClock=false, lostNorth=false, usingLine=false;
bool returnToSun=false;
char entry[16]={}, latText[16]={};
const char* issue=nullptr;
int32_t latEntry=0;
uint16_t capture=0;
int64_t stamp=0, sunAt=0;
int zone=0;
bool validTime=false;
solar::Sun sun{};
float azimuth(float deg) {
  float d=fmodf(deg,360.f);
  return d<0?d+360.f:d;
}
const char* cardinal(float deg){
  const char* const points[]={"N","NE","E","SE","S","SW","W","NW"};
  return points[int((azimuth(deg)+22.5f)/45.f)%8];
}

float forward(const sensors::Snapshot& s){
  float y=1.f+s.upZ;
  return s.heading+atan2f(-s.upX*s.upY,y-s.upY*s.upY)*57.295779513f;
}
bool usableIncline(const sensors::Snapshot& s){
  return s.upZ>-.1f && fabsf(s.upY)<.95f;
}
bool flat(const sensors::Snapshot& s){
  return s.az>.98f&&s.az<1.05f&&s.ax*s.ax+s.ay*s.ay<.025f&&s.upZ>.97f;
}
bool stationary(const sensors::Snapshot& s){
  return s.calibrated&&s.available&&!s.moving&&!s.unreliable&&flat(s);
}
void show(View v){view=v;issue=nullptr;entry[0]=0;}
void positionSun(){
  if(validTime&&saved.located&&stamp!=sunAt){
    sun=solar::position(stamp,saved.latE6/1.e6,saved.lonE6/1.e6);
    sunAt=stamp;
  }
}
const char* sunError(){
  if(!validTime)return "Set date and time";
  if(!saved.located)return "Set a location";
  if(saved.latE6==90000000||saved.latE6==-90000000)return "At the pole";
  if(sun.elevation<=0.)return "Sun below horizon";
  if(sun.elevation<3.)return "Sun too low";
  if(sun.elevation>80.)return "Shadow too short";
  return nullptr;
}
void prepareAlignment(){
  const auto& s=sensors::snapshot();
  if(!s.calibrating&&(!s.calibrated||s.impact||s.quality<40))align();
}
void location(bool proceed){
  returnToSun=proceed;
  show(View::Zip);
}
void solarSetup(){
  tool=Tool::Sun;
  if(!validTime){ show(View::SetTime);return; }
  if(!saved.located){location(true);return;}
  positionSun();
  if(!sunError())prepareAlignment();
  show(View::Shadow);
}
void newLocation(int32_t lat,int32_t lon,const char* zip){
  Data d=saved;
  d.latE6=lat;d.lonE6=lon;d.located=1;
  memset(d.zip,0,sizeof d.zip);
  if(zip)memcpy(d.zip,zip,5);
  if(!store(d)){issue="Could not save location";return;}
  sunAt=0;
  if(returnToSun)solarSetup();
  else show(View::Tools);
}

bool parseCoord(const char* p,int bound,int32_t& micro){
  bool negative=*p=='-';
  if(negative||*p=='+')p++;
  int32_t whole=0,f=0,m=100000;
  unsigned digits=0;
  while(*p>='0'&&*p<='9'){
    whole=whole*10+(*p++-'0');
    if(whole>bound)return false;
    ++digits;
  }
  if(*p=='.'){
    ++p;
    while(*p>='0'&&*p<='9'){
      if(!m)return false;
      f+=(*p++-'0')*m;m/=10;++digits;
    }
  }
  if(!digits||*p||(whole==bound&&f))return false;
  micro=whole*1000000+f;if(negative)micro=-micro;
  return true;
}
void alignNorth(float az,bool fromLine){
  const auto& s=sensors::snapshot();
  if(!stationary(s)){prepareAlignment();return;}
  origin=forward(s)-az;
  trueNorth=true;usingLine=fromLine;lostNorth=false;
  displayedTenths=int(lroundf(az*10.f))%3600;
  aiming=false;aim=0;
  show(View::Main);
}
const char* saveError(){
  auto& s=sensors::snapshot();
  if(!trueNorth||!s.calibrated)return "Align north first";
  if(s.unreliable)return "Check north first";
  if(saved.count==maxLines)return "All 8 slots used";
  return nullptr;
}
void record(){
  if(!saveError()&&stationary(sensors::snapshot())){
    capture=uint16_t(lroundf(100.f*azimuth(forward(sensors::snapshot())-origin))%36000);
    show(View::Name);
  }
}
void storeName(){
  int end=int(strlen(entry));
  while(end&&entry[end-1]==' ')entry[--end]=0;
  if(!end){issue="Enter a name";return;}
  if(saved.count==maxLines){issue="All 8 slots used";return;}
  for(uint8_t i=0;i<saved.count;i++){
    if(!strcmp(entry,saved.line[i].name)){issue="Name already in use";return;}
  }
  Data d=saved;auto& m=d.line[d.count++];
  strcpy(m.name,entry);m.az100=capture;
  if(!store(d)){issue="Could not save";return;}
  active=saved.count-1;tool=Tool::Lines;show(View::Lines);
}
void removeLine(){
  if(active<0||active>=saved.count)return;
  Data d=saved;
  for(unsigned i=active+1;i<d.count;i++)d.line[i-1]=d.line[i];
  d.line[--d.count]={};
  if(!store(d)){issue="Could not delete";return;}
  if(active&&active>=saved.count)--active;
  show(View::Lines);
}
void activate(){
  switch(tool){
    case Tool::Sun:solarSetup();break;
    case Tool::Lines:show(View::Lines);break;
    case Tool::Save:show(View::Pick);break;
    case Tool::Location:location(false);break;
    case Tool::Bearing:
      trueNorth=lostNorth=aiming=false;aim=0;displayedTenths=0;
      if(sensors::snapshot().calibrated&&!sensors::snapshot().unreliable)
        origin=sensors::snapshot().heading;
      else align();
      show(View::Main);break;
    case Tool::Target:
      if(!aiming){
        aim=trueNorth?int(lroundf(azimuth(forward(sensors::snapshot())-origin)))%360:0;
      }
      aiming=true;show(View::Main);break;
    default:break;
  }
}
void navigate(int k){
  using namespace PShell;
  const bool enter=k==13,del=k==8||k==DELKEY;
  const int direction=(k==RIGHT||k==DOWN)?1:(k==LEFT||k==UP)?-1:0;
  issue=nullptr;
  if(view==View::Tools){
    const int n=int(Tool::Count);
    if(direction)tool=Tool((int(tool)+direction+n)%n);
    if(enter)activate();
  }else if(view==View::SetTime){
    if(enter)askClock=true;
  }else if(view==View::Shadow){
    if(k=='l'||k=='L')location(true);
    if(k=='f'||k=='F'){tool=Tool::Lines;show(View::Lines);}
    if(k=='t'||k=='T'||(enter&&!validTime))askClock=true;
    if(enter&&!sunError())alignNorth(float(solar::shadow(sun)),false);
  }else if(view==View::Lines){
    if(saved.count){
      if(direction)active=(active+direction+saved.count)%saved.count;
      if(del)show(View::Erase);
      if(enter){prepareAlignment();show(View::Point);}
    }else if(enter){
      if(trueNorth)show(View::Pick);else solarSetup();
    }
  }else if(view==View::Erase){
    if(enter)removeLine();
  }else if(view==View::Clear){
    if(enter){
      Data d=saved;d.located=0;d.latE6=d.lonE6=0;memset(d.zip,0,sizeof d.zip);
      if(store(d)){sunAt=0;show(View::Zip);}
      else issue="Could not clear location";
    }
  }else if(view==View::Point){
    if(enter&&active<saved.count)alignNorth(saved.line[active].az100*.01f,true);
  }else if(view==View::Pick){
    if(enter){
      if(saved.count==maxLines){tool=Tool::Lines;show(View::Lines);}
      else if(saveError())solarSetup();
      else record();
    }
  }else if(editing()){
    size_t n=strlen(entry);
    if(view==View::Zip&&(k=='c'||k=='C')){show(View::Lat);return;}
    if(del){
      if(n)entry[n-1]=0;
      else if(view==View::Zip&&saved.located)show(View::Clear);
      return;
    }
    if(enter){
      if(view==View::Zip){
        double lat,lon;
        if(!zipdb::lookup(entry,lat,lon))issue=n==5?"Unknown ZIP. C for coordinates":"Enter five digits";
        else newLocation(int32_t(lround(lat*1.e6)),int32_t(lround(lon*1.e6)),entry);
      }else if(view==View::Lat){
        if(!parseCoord(entry,90,latEntry))issue="Use -90 to 90";
        else{strcpy(latText,entry);show(View::Lon);}
      }else if(view==View::Lon){
        int32_t lon;
        if(!parseCoord(entry,180,lon))issue="Use -180 to 180";
        else newLocation(latEntry,lon,nullptr);
      }else storeName();
      return;
    }
    if(view==View::Name){
      if(k<32||k>126||(!n&&k==' '))return;
    }else if(k<'0'||k>'9'){
      if(view==View::Zip||!((!n&&(k=='-'||k=='+'))||(k=='.'&&!strchr(entry,'.'))))return;
    }
    if(n>=(view==View::Zip?5u:view==View::Name?15u:11u)){
      issue="No more characters";return;
    }
    entry[n]=char(k);entry[n+1]=0;
  }
}
