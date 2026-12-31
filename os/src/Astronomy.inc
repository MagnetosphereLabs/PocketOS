#ifdef saved
#undef saved
#endif
#include "Planner.h"
#include "Moon90.h"
#include "MoonRaster.h"
namespace astro90 {
namespace {
using namespace ui;
enum Event:uint8_t {Sun,Civil,Nautical,Dark,Low,High,Events};
constexpr float angles[]={-50.f/60,-6,-12,-18,-4,6};
constexpr int step=1800,period=86400;
struct Crossing {
 int rise=-1,set=-1,seconds=0;
};

struct Almanac {
 double lat=0,lon=0;
 int64_t origin=0;
 float elevation[51]{};
 Crossing times[Events]{};
 int pos=0,row=0,edge=0,begin=0,end=0,low=0,high=0;
 int noon=-1;
 float a=0,b=0;
 bool ready=false,up=false;
 float height(int s)const{
  return float(bearing::solar::position(origin+s,lat,lon).elevation);
 }
 int transit()const{

  int at=period/2;
  for(int pass=0;pass<3;pass++){
   const auto p=bearing::solar::position(origin+at,0,lon);
   constexpr auto radians=bearing::solar::radians;
   const double east=std::cos(p.elevation*radians)*std::sin(p.azimuth*radians);
   const double up=std::sin(p.elevation*radians);
   int delta=int(std::lround(std::atan2(east,up)*240/radians));
   if(std::abs(delta)<=1)return at;
   at=(period+at+delta)%period;
  }
  return -1;
 }
 void start(int day,int zone,int32_t latE6,int32_t lonE6){
  lat=latE6/1.e6;lon=lonE6/1.e6;
  origin=int64_t(day)*period-int64_t(zone)*60;
  for(auto& r:times)r=Crossing{};
  pos=row=edge=begin=low=high=0;
  noon=transit();ready=false;
 }
 void cross(int t){
  auto& e=times[row];
  if(up){if(e.rise<0)e.rise=t;e.seconds+=period-t;}
  else{if(e.set<0)e.set=t;e.seconds-=period-t;}
  low=high=0;++row;
 }

 int extremum(int i)const{
  const float c=elevation[i+1],d=elevation[i+2],prev=elevation[i],next=elevation[i+3];
  if((c-prev)*(d-c)<=0 && 2*c!=d+prev){
   const int offset=lroundf((d-prev)*(step/2.f)/(2*c-d-prev));
   if(offset>0&&offset<step)return i*step+offset;
  }
  if((d-c)*(next-d)<=0 && 2*d!=c+next){
   const int offset=lroundf((next-c)*(step/2.f)/(2*d-next-c));
   if(offset<0&&offset> -step)return (i+1)*step+offset;
  }
  return -1;
 }
 void work(int budget){
  while(budget>0&&!ready){
   if(pos<=50){
    int at=(pos-1)*step;
    const float h=height(at);--budget;elevation[pos]=h;
    if(pos==1){
     for(unsigned i=0;i<Events;i++)if(h>=angles[i])times[i].seconds=period;
     a=h;
    }
    ++pos;continue;
   }
   if(edge>=48){ready=true;break;}
   if(!row&&!high){
    end=(edge+1)*step;b=elevation[edge+2];
    if(begin==edge*step){
     int ext=extremum(edge);
     if(ext>begin&&ext<end){
      end=ext;b=height(end);--budget;
     }
    }
   }
   if(row>=Events){
    if(end==(edge+1)*step)++edge;
    begin=end;a=b;row=0;continue;
   }
   const float angle=angles[row];
   if(!high){
    up=b>=angle;
    if((a>=angle)==up){++row;continue;}
    low=begin;high=end;
   }
   if(high-low<=1){cross(high);continue;}
   if(!budget)break;
   int middle=low+(high-low)/2;--budget;
   if((height(middle)>=angle)==up)high=middle;else low=middle;
  }
 }
};
enum Page:uint8_t {Sky,Daylight,Twilight,Golden,Position,Moon,Pages,Date,Zip,Latitude,Longitude,Help};
struct State {
 Almanac book;
 lunar90::Cycle moon;
 int day=0,today=0,second=0,base=0,temp=0,field=0;
 int32_t lat=0,lon=0,latInput=0;
 char zip[6]{},entry[14]{},latText[14]{};
 Page page=Sky,previous=Sky;
 bool located=false,clock24=false,smooth=true,trust=false,follow=true;
 bool animate=false,dirty=true;
 int direction=1,emphasis=0;
 float altitude=0,azimuth=0;
 uint32_t changed=0,frame=0;
 const char* error=nullptr;
 void slide(uint32_t now,int sign=1){
  changed=now;direction=sign;animate=smooth;dirty=true;error=nullptr;
 }
 void location(const bearing::Data& d){
  located=d.located;lat=d.latE6;lon=d.lonE6;std::memcpy(zip,d.zip,sizeof zip);
 }
 void store(int32_t y,int32_t x,const char* id){
  bearing::Data d;
  if(bearing::readPrefs&&bearing::readPrefs(&d,sizeof d)){
   if(!bearing::validData(d)){error="Check Compass settings";return;}
  }else if(located){error="Cannot read location";return;}
  d.located=1;d.latE6=y;d.lonE6=x;
  std::memset(d.zip,0,sizeof d.zip);
  if(id)std::memcpy(d.zip,id,5);
  d.checksum=bearing::hashData(d);
  if(!bearing::writePrefs||!bearing::writePrefs(&d,sizeof d)){error="Could not save location";return;}
  location(d);page=previous;
 }
 void current(){
  auto p=bearing::solar::position(book.origin+second,book.lat,book.lon);
  altitude=float(p.elevation);azimuth=float(p.azimuth);
 }
 void refresh(uint32_t now,int sign=1){
  slide(now,sign);
  if(located&&trust){
   book.start(day,base,lat,lon);current();
  }
 }
 void sync(uint32_t now,bool h24){
  auto local=bearing::stamp+bearing::zone*60LL;
  bool ok=bearing::validTime&&local>=diary::First*86400LL&&local<(diary::Last+1)*86400LL;
  if(clock24!=h24||ok!=trust)dirty=true;
  clock24=h24;
  if(!ok){trust=false;return;}
  int td=int(local/period),sec=int(local%period);
  bool reset=!trust||base!=bearing::zone||(follow&&today!=td);
  trust=true;today=td;
  if(follow)day=today;
  base=bearing::zone;
  bool update=second/60!=sec/60;second=sec;
  if(reset)refresh(now);
  else if(update&&located){current();dirty=true;}
 }
 void changeDay(int target,uint32_t now){
  target=std::clamp(target,diary::First,diary::Last);
  int dir=target<day?-1:1;
  day=target;follow=day==today;emphasis=0;refresh(now,dir);
 }
 void edit(int k,uint32_t now){
  error=nullptr;dirty=true;
  unsigned n=std::strlen(entry);
  if(page!=Zip&&k==PShell::DOWN)k='.';
  if(k==8||k==PShell::DELKEY){if(n)entry[n-1]=0;return;}
  if((k=='c'||k=='C')&&page==Zip){page=Latitude;entry[0]=0;slide(now);return;}
  if(k==13){
   if(page==Zip){
    double y,x;
    if(!zipdb::lookup(entry,y,x)){error=n==5?"ZIP not found. C for coordinates":"Enter five digits";return;}
    store(int32_t(std::lround(1e6*y)),int32_t(std::lround(1e6*x)),entry);
   }else if(page==Latitude){
    if(!bearing::parseCoord(entry,90,latInput)){error="Use -90 to 90";return;}
    std::strcpy(latText,entry);entry[0]=0;page=Longitude;slide(now);return;
   }else{
    int32_t x;
    if(!bearing::parseCoord(entry,180,x)){error="Use -180 to 180";return;}
    store(latInput,x,nullptr);
   }
   if(!error)refresh(now);
   return;
  }
  if(k<'0'||k>'9'){
   if(page==Zip||!((!n&&(k=='+'||k=='-'))||(k=='.'&&!std::strchr(entry,'.'))))return;
  }
  if(n<(page==Zip?5u:11u)){entry[n]=char(k);entry[n+1]=0;}
 }
};
static_assert(sizeof(State)<=640,"Astronomy foreground budget");
static native04::Block<State> memory(native04::Astronomy);
static State* screen=nullptr;
}
bool ready(){return memory.ready();}
void park(){if(!screen)memory.reset();}
void open(uint32_t now,bool smooth,bool h24){
 if(!ready())return;
 screen=memory.get();auto& s=*screen;
 s.smooth=smooth;s.frame=now;
 bearing::Data d;
 if(bearing::readPrefs&&bearing::readPrefs(&d,sizeof d)&&bearing::validData(d))s.location(d);
 if(!s.located)s.page=Zip;
 s.sync(now,h24);s.slide(now);
}
void leave(){screen=nullptr;park();}
bool text(){return screen&&screen->page>=Zip&&screen->page<=Longitude;}
void focus(int offset,int event,uint32_t now){
 if(auto s=screen){
  s->previous=event==2?Moon:Sky;
  s->page=s->located?s->previous:Zip;
  if(s->trust)s->changeDay(s->today+std::clamp(offset,-6000,6000),now);
  s->emphasis=event==2?0:event+1;
 }
}
bool tick(uint32_t now,bool h24){
 if(!screen)return false;
 auto& s=*screen;s.sync(now,h24);
 if(s.trust&&s.located&&!s.book.ready){
  s.book.work(8);
  if(s.book.ready)s.slide(now,s.direction);
 }
 if(s.trust&&s.located&&s.page==Moon){
  const int64_t at=s.book.origin+s.second;
  if(!s.moon.at||s.moon.at/60!=at/60){s.moon.update(at);s.dirty=true;}
 }
 bool busy=s.trust&&s.located&&!s.book.ready;
 if(now-s.frame<16||(!s.dirty&&!s.animate&&!busy))return false;
 s.frame=now;s.dirty=false;
 if(now-s.changed>=250)s.animate=false;
 return true;
}
bool back(uint32_t now){
 if(!screen)return false;
 auto& s=*screen;
 if(s.page<Pages)return false;
 if(s.page==Longitude){s.page=Latitude;std::strcpy(s.entry,s.latText);}
 else if(s.page==Latitude){s.page=Zip;s.entry[0]=0;}
 else if(!s.located)return false;
 else s.page=s.previous;
 s.slide(now,-1);return true;
}
void key(int k,uint32_t now){
 if(!screen)return;
 auto& s=*screen;
 if(text()){s.edit(k,now);return;}
 if(!s.trust){if(k==13)bearing::askClock=true;return;}
 const int h=(k==PShell::RIGHT)-(k==PShell::LEFT),v=(k==PShell::DOWN)-(k==PShell::UP);
 if(s.page==Help){
  if(k==13||k=='?')back(now);
  return;
 }
 if(s.page==Date){
  if(h){s.field=(s.field+3+h)%3;s.slide(now,h);}
  if(v){
   if(!s.field)s.temp=std::clamp(s.temp-v,diary::First,diary::Last);
   else s.temp=diary::shift(s.temp,s.field==1?-v:-v*12);
   s.slide(now,-v);
  }
  if(k==13){s.page=s.previous;s.changeDay(s.temp,now);}
  return;
 }
 if(k=='l'||k=='L'){s.previous=s.page;s.page=Zip;s.entry[0]=0;s.slide(now);return;}
 if(k=='z'||k=='Z'){bearing::askClock=true;return;}
 if(k=='?'||k=='h'||k=='H'){s.previous=s.page;s.page=Help;s.slide(now);return;}
 if(k==13){s.previous=s.page;s.page=Date;s.field=0;s.temp=s.day;s.slide(now);return;}
 if(k=='t'||k=='T')s.changeDay(s.today,now);
 if(k=='n'||k=='N'||k=='p'||k=='P')s.changeDay(diary::shift(s.day,k=='n'||k=='N'?1:-1),now);
 if(h)s.changeDay(s.day+h,now);
 if(v||k==9||k==' '){int d=v?v:1;s.page=Page((int(s.page)+Pages+d)%Pages);s.emphasis=0;s.slide(now,d);}
}

namespace {
constexpr const char* names[]={"Sun path","Daylight","Twilight","Golden hour","Sun position","Moon"};
void label(char* out,int seconds,bool h24){
 if(seconds<0){std::strcpy(out,"--");return;}
 unsigned minutes=((seconds+30)/60)%1440;
 clocktext::timeLabel(out,minutes/60,minutes%60,h24);
}
void length(char* out,int seconds){
 int mins=(std::clamp(seconds,0,period)+30)/60;
 std::snprintf(out,20,"%dh %02dm",mins/60,mins%60);
}
int remains(const Almanac& b,int second){

 const auto& r=b.times[Sun];
 int elapsed=b.elevation[1]>=angles[Sun]?second:0;
 if(r.rise>=0)elapsed+=std::max(0,second-r.rise);
 if(r.set>=0)elapsed-=std::max(0,second-r.set);
 return std::clamp(r.seconds-elapsed,0,r.seconds);
}
void footer(Scene& c,const char* t){
 c.keys(120,124,t,c.accent,c.muted,228,1);
}
void locationView(Scene& c,const State& s,int dx){
 const bool zip=s.page==Zip,lat=s.page==Latitude;
 char t[48];
 c.text(12,14,zip?"Location":lat?"Latitude":"Longitude",Bold,c.fg,122);
 c.text(228,14,"Astronomy",Nav,c.accent,98,2);
 if(zip&&s.located){
  if(*s.zip)std::snprintf(t,sizeof t,"Current ZIP   %s",s.zip);
  else std::snprintf(t,sizeof t,"%.4f, %.4f",s.lat/1.e6,s.lon/1.e6);
 }else std::strcpy(t,zip?"Enter your US ZIP code":lat?"North +     South -":"East +     West -");
 c.text(120+dx,39,t,Nav,c.muted,214,1);
 c.surface(16,52,208,35,10,mix(c.plate,c.bg,4),c.plate,mix(c.plate,c.accent,8));
 std::snprintf(t,sizeof t,"%s_",s.entry);
 c.text(120,69,t,Hero,c.fg,202,1);
 c.text(120,102,s.error?s.error:"Shared with Compass",Mini,s.error?c.accent:c.muted,220,1);
 footer(c,zip?"Enter = Save    C = Coordinates":lat?"Enter = Next    Esc = Back":"Enter = Save    Esc = Back");
}
void dateView(Scene& c,const State& s,int dx){
 const auto d=diary::date(s.temp);
 c.text(11,14,"Choose date",Bold,c.fg,162);
 c.text(229,14,"Local",Nav,c.accent,60,2);
 for(int i=0;i<3;i++){
  const int x=45+i*75;
  bool active=i==s.field;
  char value[16];
  if(i==1)std::strcpy(value,clocktext::month(d.m));
  else std::snprintf(value,sizeof value,"%02d",i?d.y:d.d);
  c.text(x,40,i==0?"Day":i==1?"Month":"Year",Mini,active?c.accent:c.muted,68,1);
  c.box(x-35,53,70,39,active?c.accent:c.plate,10);
  c.text(x,72+(active?dx:0),value,Bold,active?c.focus:c.fg,64,1);
  if(active)c.box(x-10,99,20,2,c.accent,1);
 }
 footer(c,"Arrows = Adjust    Enter = Show");
}
void helpView(Scene& c,const State& s,int dx){
 char t[32];
 std::snprintf(t,sizeof t,"UTC%c%02d:%02d",s.base<0?'-':'+',std::abs(s.base)/60,std::abs(s.base)%60);
 c.text(10,13,"Astronomy",Bold,c.fg,130);
 c.text(230,13,t,Nav,c.accent,96,2);
 const char* hints[]={"Left/Right = Day    P/N = Month","Tab = Page    T = Today","Enter = Date    L = Location","Z = Time zone"};
 for(int i=0;i<4;i++)c.keys(120+dx,36+i*19,hints[i],c.accent,c.fg,222,1);
 c.box(10,108,220,1,c.plate);
 footer(c,"Enter = Return");
}
void pathView(Scene& c,const State& s,int reveal){
 const auto& b=s.book;
 const auto& u=b.times[Sun];

 auto y=[](float h){return 71-int(std::lround(.40f*std::clamp(h,-25.f,90.f)));};
 const Color sun=rgb(0xffd980),moonlit=rgb(0x9bc6ff);
 const int phase=std::clamp(int((s.altitude+10)*.75f),0,15);
 const auto top=mix(rgb(0x121d41),rgb(0x184c82),phase);
 const auto bottom=mix(rgb(0x363962),rgb(0xb16a5b),phase);
 c.surface(8,29,224,56,11,top,bottom,top);
 for(int i=0;i<8;i++)
  c.dot(21+(i*59)%201,37+(i*23)%22,0,mix(top,moonlit,(21-phase)/2));
 c.box(20,71,201,1,mix(bottom,rgb(0xffc891),7));
 if(s.altitude>=-1)c.box(20+s.second/432,72,1,8,mix(bottom,sun,7));
 int n=(48*reveal+14)/15;
 for(int i=0;i<n;i++){
  int x=20+i*200/48,xx=20+(i+1)*200/48;
  c.line(x,y(b.elevation[i+1]),xx,y(b.elevation[i+2]),b.elevation[i+1]+b.elevation[i+2]>-1.66f?sun:moonlit);
 }
 int at=s.second*reveal/15;
 int i=at/step;
 float z=reveal==15?s.altitude:b.elevation[1+i]+(b.elevation[2+i]-b.elevation[1+i])*(at%step)/step;
 int x=20+at/432,cy=y(z);
 bool daylight=z>=angles[Sun];
 c.dot(x,cy,daylight?6:3,daylight?rgb(0xd98249):rgb(0x607cba));
 c.dot(x,cy,daylight?4:2,daylight?rgb(0xfff4bb):rgb(0xd4e5ff));
 if(u.rise<0&&u.set<0){
  c.text(120,101,u.seconds?"24 hours of sunlight":"No sunrise today",Bold,c.fg,226,1);
 }else{
  for(int k=0;k<2;k++){
   char t[12];label(t,k?u.set:u.rise,s.clock24);
   int left=8+k*114;
   const Color ink=k?(c.focus==rgb(0xffffff)?rgb(0x983144):rgb(0xff9e93)):(c.focus==rgb(0xffffff)?rgb(0x854606):sun);
   c.box(left,89,110,24,s.emphasis==k+1?mix(c.plate,ink,5):c.plate,8);
   const int x=left+16;
   c.line(x-7,106,x+7,106,ink);
   c.arc(x,105,5,2,270,180,ink);
   c.line(x-3,k?94:97,x,k?97:94,ink);c.line(x+3,k?94:97,x,k?97:94,ink);
   c.text(left+66,101,t,Nav,c.fg,86,1);
  }
 }
}
void daylightView(Scene& c,const State& s,int dx,int reveal){
 const auto& b=s.book;
 char t[24];
 c.arc(51,71,39,4,0,360,c.plate);
 int degrees=int((int64_t(b.times[Sun].seconds)*360*reveal)/(period*15));
 if(degrees)c.arc(51,71,39,4,0,degrees,c.accent);
 length(t,b.times[Sun].seconds);
 c.text(51,64,t,Nav,c.fg,70,1);
 c.text(51,81,"Day length",Mini,c.muted,68,1);
 int x=165+dx;
 label(t,b.noon,s.clock24);c.text(x,41,"Solar noon",Mini,c.muted,122,1);
 c.text(x,58,t,Bold,c.fg,120,1);
 c.box(105,72,119,1,c.plate);
 c.text(x,84,s.day==s.today?"Daylight left":"Night length",Mini,c.muted,122,1);
 length(t,s.day==s.today?remains(b,s.second):period-b.times[Sun].seconds);
 c.text(x,101,t,Bold,c.accent,122,1);
}
void tableView(Scene& c,const State& s,int dx){
 const auto& b=s.book;
 bool golden=s.page==Golden;
 const char* twilight[]={"Civil","Nautical","Astronomical"};
 c.text(125,37,golden?"From":"Dawn",Mini,c.muted,63,1);
 c.text(198,37,golden?"Until":"Dusk",Mini,c.muted,63,1);
 for(int i=0;i<(golden?2:3);i++){
  int y=56+i*22;
  if(!(i&1))c.box(7,y-10,226,21,c.plate,6);
  const char* left=golden?(i?"Evening":"Morning"):twilight[i];
  c.text(13+dx,y,left,Mini,c.fg,80);
  int first=golden?(i?b.times[High].set:b.times[Low].rise):b.times[Civil+i].rise;
  int last=golden?(i?b.times[Low].set:b.times[High].rise):b.times[Civil+i].set;
  char t[12];label(t,first,s.clock24);c.text(125,y,t,Mini,c.accent,66,1);
  label(t,last,s.clock24);c.text(198,y,t,Mini,c.fg,66,1);
 }
 if(golden){
  char t[20],total[48];
  length(t,b.times[Low].seconds-b.times[High].seconds);
  std::snprintf(total,sizeof total,"-4 to +6 deg     %s",t);
  c.text(120,101,total,Nav,c.muted,215,1);
 }
}
void moonView(Scene& c,const State& s,int dx,int reveal){
 const auto& m=s.moon;
 constexpr int r=lunar90::radius;
 const int x=49+dx,y=70;
 c.dot(x,y,r+4,mix(c.bg,c.plate,9));
 c.dot(x,y,r+1,mix(c.plate,c.muted,7));
 if(c.n<96){

  const int direction=(m.phase<180)!=(s.lat<0);
  const int factor=std::lround(1024.f-2048.f*m.lit);
  c.ops[c.n++]={int16_t(x-r),int16_t(y-r),2*r,2*r,0,0,21,uint8_t(reveal),int16_t(factor),int16_t(direction),0,0};
 }
 c.text(161,39,lunar90::phaseName(m.phase),Nav,c.fg,138,1);
 char pct[20];
 std::snprintf(pct,sizeof pct,"%.1f%%",100.*m.lit);
 c.text(161,60,pct,Hero,c.accent,130,1);
 c.box(95,76,133,1,c.plate);
 for(int i=0;i<2;i++){
  bool isFull=i?m.full>m.fresh:m.full<m.fresh;
  int64_t utc=isFull?m.full:m.fresh;
  auto d=diary::date(int((utc+s.base*60)/period));
  int mins=int(std::max<int64_t>(0,utc-s.book.origin-s.second+30)/60);
  char date[20],wait[20];
  std::snprintf(date,sizeof date,"%d %s",d.d,clocktext::month(d.m));
  if(mins>=1440)std::snprintf(wait,sizeof wait,"%dd %dh",mins/1440,mins/60%24);
  else std::snprintf(wait,sizeof wait,"%dh %dm",mins/60,mins%60);
  int y=88+17*i;
  c.text(95,y,isFull?"Full":"New",Mini,c.muted,32);
  c.text(149,y,date,Mini,c.fg,48,1);
  c.text(229,y,wait,Mini,c.accent,54,2);
 }
}
void positionView(Scene& c,const State& s,int dx,int reveal){
 constexpr int x=50,y=71;
 c.arc(x,y,38,2,0,360,c.plate);
 for(int i=0;i<12;i++){
  float a=i*.52359878f;
  c.dot(x+int(std::lround(33*sinf(a))),y-int(std::lround(33*cosf(a))),i%3==0?1:0,i?c.muted:c.accent);
 }
 c.text(x,y-23,"N",Mini,c.muted,18,1);
 float a=s.azimuth*.017453293f;
 int ex=x+int(26*sinf(a)*reveal/15),ey=y-int(26*cosf(a)*reveal/15);
 c.line(x,y,ex,ey,c.accent);c.dot(x,y,2,c.fg);
 c.dot(ex,ey,5,s.altitude>=angles[Sun]?rgb(0xffbd58):rgb(0x669be3));
 char t[32],at[10];label(at,s.second-s.second%60,s.clock24);
 std::snprintf(t,sizeof t,"%s   %s",s.day==s.today?"Now":"At",at);
 c.text(161+dx,40,t,Nav,c.accent,139,1);
 std::snprintf(t,sizeof t,"%.1f deg  %s",s.azimuth,bearing::cardinal(s.azimuth));
 c.text(161+dx,62,t,Bold,c.fg,139,1);
 std::snprintf(t,sizeof t,"Elevation   %+.1f deg",s.altitude);
 c.text(161+dx,82,t,Mini,c.fg,139,1);
 c.text(161+dx,102,s.altitude>=angles[Sun]?"Above horizon":"Below horizon",Mini,c.muted,137,1);
}
}
void draw(ui::Scene& c,uint32_t now){
 if(!screen)return;
 auto& s=*screen;
 int rest=s.smooth?240-int(std::min(240u,now-s.changed)):0;
 int dx=s.direction*(rest*rest*8/57600),reveal=15-rest*rest*15/57600;
 if(reveal<15)c.luminance=uint8_t(144+reveal*111/15);
 if(text()){locationView(c,s,dx);return;}
 if(!s.trust){
  c.text(120,24,"Astronomy",Bold,c.fg,214,1);
  c.text(120,59,"Set the clock first",Bold,c.accent,214,1);
  c.text(120,83,"Check the date and time zone",Nav,c.muted,221,1);
  footer(c,"Enter = Date and time");return;
 }
 if(s.page==Help){helpView(c,s,dx);return;}
 if(s.page==Date){dateView(c,s,dx);return;}
 const auto date=diary::date(s.day);
 char title[28];
 std::snprintf(title,sizeof title,"%d %s %d",date.d,clocktext::month(date.m),date.y);
 c.text(10+dx,12,names[s.page],Bold,c.fg,123);
 c.text(230,12,title,Nav,s.day==s.today?c.accent:c.muted,102,2);
 for(int i=0;i<Pages;i++)c.box(8+i*37,24,35,2,i==s.page?c.accent:c.plate,1);
 if(!s.book.ready||(s.page==Moon&&s.moon.at/60!=(s.book.origin+s.second)/60)){
  c.arc(120,67,18,3,0,360,c.plate);
  c.arc(120,67,18,3,now/3%360,103,c.accent);
 }else switch(s.page){
  case Sky:pathView(c,s,reveal);break;
  case Daylight:daylightView(c,s,dx,reveal);break;
  case Twilight:case Golden:tableView(c,s,dx);break;
  case Position:positionView(c,s,dx,reveal);break;
  case Moon:moonView(c,s,dx,reveal);break;
  default:break;
 }
 footer(c,"Tab = More    Enter = Date    H = Help");
}
}
