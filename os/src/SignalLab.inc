namespace windows50 {static bool quietLab(bool);}
namespace signalLab {
#include "SignalLink.inc"
enum Mode:uint8_t {Signal,Spectrum,Change,Room,Surface,Stability,Packets,BluetoothAir,Modes};
constexpr const char* titles[]={"Signal","CSI spectrum","Change field","Room","CSI surface","Stability","Wi-Fi packets","Bluetooth LE"};
constexpr int windows[]={15,30,60}, dbRange[]={8,14,22}, rotation[]={-45,-25,0,25,45};
constexpr Color accents[]={rgb(0x62f6d3),rgb(0x53dcff),rgb(0xffbf6c),rgb(0x62f6d3),rgb(0xc29aff),rgb(0x8fcaff),rgb(0x51e6c1),rgb(0x83baff)};
constexpr Color dayAccents[]={rgb(0x007057),rgb(0x006f94),rgb(0x9e4800),rgb(0x007057),rgb(0x693cb8),rgb(0x065eb1),rgb(0x007057),rgb(0x065eb1)};
struct History{
 sigplot::Change heat;
 int8_t peak[48],common[48];
 uint8_t row[48],kind[48];
};
struct Rates {
 airMeter::Counts last;
 uint16_t rates[60]{};
 uint8_t count=0,channel=0;
 bool listening=false,peak=false;
};
union View{
 Rates air;
 sigplot::Trace trace;
 sigplot::Spectrum spectrum;
 History changes;
 sigplot::Surface surface;
 sigplot::Stability stability;
 View(){}
};
struct Analysis{
 signal94::DSP dsp;
 link94::Inbox inbox;
 uint32_t accepted=0,start=0,hist=0;
 uint8_t format=0,counts[8]{};
 int8_t referenceRSSI[30]{},common=0;
 int learned=0;
 uint32_t usableAt=0,coverage[8]{};
 bool chart=false,rearmed=false,hasSample=false,comparing=false;
};
struct Nearby{
 uint32_t since=0,seen=0,attempt=0,measured=0;
 uint16_t rates[14]{};
 airMeter::Counts summary{};
 int8_t peaks[14]{},samples[120]{};
 uint8_t first=0,last=0,ch=0,original=0,n=0;
 bool active=false,sweep=false,busy=false;
};
struct Session{
 Mode mode=Signal;
 int index[Modes]={1,1,1,0,2,1,1,1},cursor=0,row=0,direction=1;
 bool option[Modes]={true,true,false,false,false,false};
 bool hold=false,setup=false,suspended=false,testing=false,mesh=false,assist=true;
 bool failed=false,started=false,discovering=false,redraw=true;
 char nearby[33]{};
 uint32_t rowTime=0;int8_t previousRow=0;
 uint32_t frame=0,transition=0,readAt=0,sampleAt=0,scanAt=0,seenAt=0,retry=0,heldAt=0;

 Nearby local{};
 uint32_t fresh=0,linkAt=0;
 uint8_t channel=0,best=0;
 bool connectedView=false;
 bool temporary=false,quiet=false,prepare=false,allow[2]{},roomMenu=false,heldLocal=false;
 link94::Reading ap{};
 link94::Capture capture;
 link94::Echo echo;
 View view;
};
static_assert(sizeof(Session)<1600&&sizeof(Analysis)<4608,"Signal Lab foreground heap");
using Survey=::signal94::room::State;
static native04::Block<Session> memory(native04::SignalLab);
static native04::Block<Analysis> analysis(native04::SignalLab);
static native04::Block<Survey> surveyMemory(native04::SignalLab);
static Session* live=nullptr;
static Survey* map=nullptr;
static Analysis* rx=nullptr;
static uint32_t identity(){return live->ap.identity;}
static uint32_t stamp(){return live->linkAt;}
static uint8_t format(){return rx?rx->format:0;}
static Color tint(const Scene& c){
 return c.focus==rgb(0xffffff)?dayAccents[live->mode]:accents[live->mode];
}
static void header(Scene& c,const char* title,const char* value,Color ink){
 const auto& s=*live;
 int left=std::clamp(width(title,Bold),82,158);
 char buf[42];const char* clipped=ellipsize(buf,value,Nav,217-left);
 c.text(9,11,title,Bold,c.fg,158);
 c.text(231,11,clipped,Nav,ink,218-left,2);
 const Color line=mix(c.bg,c.muted,5);
 for(int i=0;i<Modes;i++)c.box(13+i*(216/Modes),23,216/Modes-3,1,i==s.mode?tint(c):line);
 for(int x:{7,232}){
  int dir=x==7?1:-1;
  c.line(x+dir*2,20,x,23,c.muted);c.line(x+dir*2,26,x,23,c.muted);
 }
}
#include "SignalRoom.inc"
static_assert(sizeof(Session)+sizeof(Analysis)+sizeof(Survey)+sizeof(room::Request)+room::log98::allocated+600<=27*1024,
              "Signal Lab, journal and save job budget");

bool ready(){return memory.ready();}
bool text(){return map&&room::text(*map);}
bool survey(){
 if(!map)return false;
 auto m=map->page;
 return m==room::Walk||m==room::Pivot||m==room::QuickWalk||m==room::Traverse||room::needCSI(*map);
}
bool running(){return live&&!live->suspended&&!live->hold&&!live->setup&&
 (live->mode!=Stability||live->testing||!linked);}
bool awake(){
 if(map)return room::keepAwake(*map);

 return running()&&rx&&live->mode!=Surface&&rx->dsp.frames&&!rx->dsp.unstable&&
        !rx->dsp.qualified&&now-rx->start<90000;
}
static void animate(int direction=1){
 live->transition=now;live->direction=direction;live->redraw=true;
}
static void endScan(){
 if(!live||!live->discovering)return;
 radios::find.clear();
 if(scanning){station04::scanCancel();scanning=false;}
 live->discovering=false;
}
static void stopAir(){
 if(live->mode<Packets||!live->view.air.listening)return;
 airMeter::stop();live->view.air.listening=false;
}
static bool localView(){
 auto& s=*live;
 if(s.hold)return s.heldLocal;
 if(s.mode==BluetoothAir||s.connectedView||s.ap.identity||s.nearby[0])return false;
 return !map||(!s.roomMenu&&map->page==room::RoomHome&&!map->pending&&
               !map->fitted&&!map->modified&&!map->areas.dialog);
}
static bool canTune(){
 return wifiOn&&!linked&&!scanning&&!joining&&!radios::pending();
}
static void stopNearby(){
 auto& s=*live;auto& m=s.local;
 if(!m.active)return;
 s.capture.stop();
 airMeter::stop();m.active=false;
 if(s.mode==Packets)s.view.air.listening=false;
 if(m.original&&canTune()&&airMeter::channel()!=m.original)airMeter::tune(m.original);
}
static void beforeJoin(){
 if(!live||live->suspended)return;
 stopNearby();stopAir();
 live->capture.stop();live->echo.stop();
 live->best=0;
}
static void releasePower(){
 auto& s=*live;
 const bool bt=s.mode==BluetoothAir;
 if(s.temporary){
  if(bt){
   if(!keyhost::pairing()&&!keyhost::bleConnected()&&!radios::pairReq.active)
    radios::setBle(false);
  }else if(!linked&&!joining&&!scanning&&!radios::joinReq.active&&!radios::find.active){
   radios::wifi.clear();
   if(wifiOn&&(station04::stop()||!station04::started()))wifiOn=false;
  }
  s.temporary=false;
 }
 if(s.quiet){
  if(bt){
   windows50::quietLab(false);
   if(!wifiOn){radios::wifi.add();radios::pump();}
  }else radios::setBle(true);
  s.quiet=false;
 }
 s.prepare=false;
}
static void power(bool request=false){
 auto& s=*live;
 const bool bt=s.mode==BluetoothAir;
 if(request)s.allow[bt]=true;
 if(s.prepare&&!request)return;
 if(radios::pending()||joining||scanning)return;
 const bool enabled=bt?keyhost::bleOn():wifiOn;
 if(!enabled&&!s.allow[bt])return;
 s.prepare=true;

 if(!s.quiet&&bt&&wifiOn&&!linked&&!comm50::busy()&&!voice50::active()&&
    !wall::explicitRequest&&net50::idle()&&!net50::pending()&&windows50::quietLab(true)){
  if(station04::stop()||!station04::started()){wifiOn=false;s.quiet=true;}
  else windows50::quietLab(false);
 }else if(!s.quiet&&!bt&&keyhost::bleOn()&&!keyhost::pairing()&&!keyhost::bleConnected()&&
          !keyhost::active()&&!keyhost::consentPending()){
  s.quiet=keyhost::setBLE(false);
 }
 if(enabled)return;
 s.temporary=true;
 auto& task=bt?radios::ble:radios::wifi;
 task.add();
 if(s.quiet)task.since=task.next=millis()+radios::mouseGap;
 radios::pump();
}
static void stop(){
 stopNearby();stopAir();
 live->capture.stop();live->echo.stop();endScan();
 if(map){map->window.cut(now);map->route.samples.cut(now);}
}
void park(){
 if(live&&!live->suspended)return;
 live=nullptr;map=nullptr;rx=nullptr;
 surveyMemory.reset();analysis.reset();memory.reset();
}
void leave(){
 if(!live)return;
 stop();releasePower();
 if(map){
  room::interrupt(*map);
  if(depth&&history[depth-1].p==SignalLab){
   live->suspended=true;new(rx) Analysis{};return;
  }
 }
 live=nullptr;map=nullptr;rx=nullptr;
 park();
}
static void clearPlot(){
 auto& v=live->view;
 switch(live->mode){
 case Signal:new(&v.trace) sigplot::Trace{};break;
 case Spectrum:new(&v.spectrum) sigplot::Spectrum{};break;
 case Change:
  new(&v.changes) History{};
  memset(v.changes.heat.gap,1,sizeof v.changes.heat.gap);break;
 case Surface:
  new(&v.surface) sigplot::Surface{};
  memset(v.surface.gap,1,sizeof v.surface.gap);break;
 case Packets:case BluetoothAir:stopAir();new(&v.air) Rates{};break;
 case Stability:new(&v.stability) sigplot::Stability{};break;
 default:break;
 }
 live->sampleAt=live->seenAt=0;live->cursor=0;
}
static void resetAnalysis(){
 live->capture.stop();
 if(map){live->echo.stop();map->window.cut(now);map->route.samples.cut(now);}
 if(rx)new(rx) Analysis{};
 live->failed=false;live->retry=0;
 if(!map)clearPlot();
}
static void select(Mode next,int direction){
 auto& s=*live;
 stop();
 if((next==BluetoothAir)!=(s.mode==BluetoothAir)){
  releasePower();s.allow[s.mode==BluetoothAir]=false;
 }
 s.local={};s.roomMenu=false;
 if(map)room::interrupt(*map);
 if(next!=Signal&&s.mode==Signal&&radios::networks.get()&&!sessions::kept(Networks)){
  found=0;radios::networks.reset();
 }
 if(next!=Room){map=nullptr;surveyMemory.reset();}
 if(next==Signal||next>=Stability){rx=nullptr;analysis.reset();}
 else if(analysis.ready()){
  rx=analysis.get();
  if(next==Room){
   if(surveyMemory.ready()){map=surveyMemory.get();room::open(*map);}
   else next=Signal;
  }
 }else next=Signal;
 if(next==Signal){rx=nullptr;analysis.reset();surveyMemory.reset();}
 if(next>=Packets)new(&s.view.air) Rates{};
 s.mode=next;s.setup=s.hold=s.testing=false;s.row=0;s.started=false;
 s.connectedView=linked;
 s.nearby[0]=0;s.ap={};s.failed=false;
 resetAnalysis();animate(direction);
}
void open(){
 if(live){live->started=false;return;}
 if(!ready())return;
 live=memory.get();
 select(Signal,1);
}
static void changeMode(Mode next,int dir){
 select(next,dir);
 if(live->mode!=next)toast("Waiting for memory");
}
template<class T,size_t N>static void add(T (&list)[N],uint8_t& size,int capacity,int value){
 if(size>=capacity){
  memmove(list,list+1,(capacity-1)*sizeof(T));size=capacity-1;
 }
 list[size++]=T(value);
}
static int tracePeriod(){return 150<<live->index[Signal];}
static void addTrace(int db,uint32_t t){
 auto& s=*live;auto& h=s.view.trace;
 if(!s.nearby[0]&&s.sampleAt&&t-s.sampleAt>uint32_t(tracePeriod()*2)){
  int n=std::min(100,int((t-s.sampleAt)/tracePeriod())-1);
  for(int j=0;j<n;j++)add(h.dbm,h.count,101,-128);
 }
 add(h.dbm,h.count,s.nearby[0]?1+windows[s.index[Signal]]/6:101,db);s.sampleAt=t;
 if(db!=-128)s.seenAt=t;
}
static void requestScan(){
 auto& s=*live;
 if(!wifiOn||joining||scanning||radios::pending()||s.discovering)return;
 s.discovering=true;s.scanAt=now;radios::find.add();radios::pump();
}
static void handleScan(){
 auto& s=*live;
 if(s.discovering&&!scanning&&!radios::find.active){
  s.discovering=false;
  auto list=radios::networks.get();
  if(!found&&s.setup)toast("No nearby signals");
  if(s.nearby[0]){
   int db=-128;
   if(list)for(int j=0;j<found;j++)if(!strcmp(list->rows[j].label,s.nearby))db=list->rows[j].db;
   addTrace(db,now);
  }
  s.redraw=true;
 }
 if(s.nearby[0]&&!s.setup&&!s.hold&&!s.discovering&&now-s.scanAt>=6000){
  if(!wifiOn){if(now-s.sampleAt>=6000)addTrace(-128,now);}
  else requestScan();
 }
}
static void observe(){
 auto& s=*live;
 if(s.started&&now-s.readAt<140)return;
 s.started=true;s.readAt=now;
 auto ap=link94::read();
 if(ap.identity)s.linkAt=now;
 else if(s.ap.identity&&wifiOn&&!joining&&now-s.linkAt<500)return;
 if(s.ap.identity!=ap.identity){
  stopNearby();s.local={};s.best=0;s.echo.stop();
  if(!s.nearby[0])resetAnalysis();
  if(s.mode==Stability&&s.ap.identity)s.testing=false;
 }else if(s.ap.gateway!=ap.gateway)s.echo.stop();
 s.ap=ap;
}
static bool recent(uint32_t t){
 return rx&&rx->dsp.frames&&int32_t(t-rx->accepted)<360;
}
static bool populated(const link94::Packet& p){
 const bool shifted=(p.format-1)&3;
 int count=0;
 for(int k=-26;k<=26;k++){
  if(!k||(k==1&&!shifted&&p.invalid))continue;
  int i=((k+(shifted?32:64))&63)*2;
  if((p.iq[i]||p.iq[i+1])&&++count>=13)return true;
 }
 return false;
}
static void checkFormat(Analysis& a){
 if(a.dsp.valid){
  if(a.comparing)link94::choose(a.inbox,a.format);
  a.comparing=false;a.usableAt=now;return;
 }
 if(!a.comparing){
  if(now-a.usableAt<2400)return;
  memset(a.coverage,0,sizeof a.coverage);
  a.comparing=true;a.usableAt=now;
  link94::choose(a.inbox,0);return;
 }
 if(now-a.usableAt<1000)return;
 a.comparing=false;a.usableAt=now;
 int best=a.format,score=19;
 for(int f=1;f<=7;f++){
  uint32_t mask=a.coverage[f];
  if(!mask)continue;
  int slots=0,missed=0;
  for(int i=0;i<25;i++){
   if(mask&(1u<<i)){++slots;missed=0;}
   else if(++missed>3){slots=0;break;}
  }
  if(slots>score){best=f;score=slots;}
 }
 if(best!=a.format){
  resetAnalysis();rx->format=best;
 }
 link94::choose(rx->inbox,rx->format);
}
static void capture(bool ambient){
 auto& s=*live;auto& a=*rx;auto& d=a.dsp;
 if(!ambient&&s.ap.identity&&!linked&&wifiOn&&!joining&&!scanning){
  s.echo.stop();d.tick(now);return;
 }
 if((ambient?(!s.local.active||s.local.sweep||!canTune()):!s.ap.identity)||scanning||joining||!wifiOn){

  if(map&&s.capture.attached){resetAnalysis();s.started=false;return;}
  s.capture.stop();s.echo.stop();return;
 }
 if(map&&map->last&&now-map->last>300){map->window.cut(now);map->route.samples.cut(now);}
 if(!s.capture.attached){
  if(s.failed&&now-s.retry<2500)return;
  auto ref=s.ap;
  if(ambient)ref.channel=s.local.ch;
  if(a.comparing){link94::choose(a.inbox,a.format);a.comparing=false;}
  s.retry=now;s.failed=!s.capture.start(a.inbox,ref);
  if(s.failed)return;
  a.start=a.usableAt=now;
 }
 if(!ambient&&s.assist)s.echo.step(now,s.ap.gateway,false);else s.echo.stop();

 link94::Packet p;
 for(int j=0;j<8&&a.inbox.pop(p);++j){
  if(p.format<1||p.format>7||(map&&int32_t(now-p.ms)>300))continue;
  if(!a.format){
   if(!ambient&&!populated(p))continue;
   if(a.counts[p.format]<255)++a.counts[p.format];
   if(now-a.start<950)continue;
   for(int f=1;f<=7;f++)if(a.counts[f]>a.counts[a.format])a.format=f;
   link94::choose(a.inbox,a.format);
  }
  if(p.format!=a.format){
   uint32_t age=p.ms-a.usableAt;
   if(a.comparing&&age<1000&&populated(p))a.coverage[p.format]|=1u<<(age/40);
   continue;
  }
  if(d.push(p.ms,p.iq,p.invalid,((p.format-1)&3)!=0)){
   a.accepted=p.ms;a.hasSample=true;a.rearmed=false;
   if(map&&!ambient)room::feed98(*map,p.ms,s.ap.identity,p.format,d.latestBands(),
                       p.dbm<0&&p.dbm>-128?p.dbm:s.ap.db,sensors::snapshot());
  }
 }
 d.tick(now);
 if(!ambient&&a.format)checkFormat(a);
 else if(ambient&&!map){
  if(recent(now)&&(s.mode==Change?(d.valid&&d.progress):d.slots>=5)){
   a.usableAt=now;a.chart=true;
  }else if(a.chart&&now-a.usableAt>=4000)a.chart=false;
 }
 if(!s.capture.attached)return;
 if(now-a.start>4000&&(!a.hasSample||int32_t(now-a.accepted)>3500)){
  s.echo.stop();
  if(!ambient&&a.hasSample&&!a.rearmed){
   s.capture.stop();d.gap();a.rearmed=true;
   if(map){map->window.cut(now);map->route.samples.cut(now);}
   return;
  }
  resetAnalysis();rx->rearmed=!ambient;return;
 }
 if(!ambient&&!map&&a.learned<d.progress&&s.ap.db>-128){
  auto r=a.referenceRSSI;r[a.learned++]=s.ap.db;
  std::sort(r,r+a.learned);a.common=r[a.learned/2];
 }
}
static void nibble(uint8_t* row,int i,int v){
 int shift=(i&1)*4;
 row[i/2]=uint8_t((row[i/2]&~(15<<shift))|(std::clamp(v,0,15)<<shift));
}
template<class T,size_t N>static void scroll(T(&array)[N]){
 memmove(array,array+1,(N-1)*sizeof(T));
}
static void changeColumn(bool valid){
 auto& b=live->view.changes;auto& h=b.heat;auto& d=rx->dsp;
 scroll(h.data);scroll(h.gap);scroll(b.common);scroll(b.peak);scroll(b.row);scroll(b.kind);
 h.gap[47]=!valid;
 if(!valid){b.common[47]=b.peak[47]=b.row[47]=b.kind[47]=0;return;}
 const int range=live->option[Change]?12:6;
 const int broad=rx->common&&live->ap.identity&&live->ap.db>-128?(live->ap.db-rx->common)*8:0;
 int values[26],peak=0,bin=0;
 for(int i=0;i<26;i++){
  int k=i*2,v=d.tone[k+1]-d.reference[k+1];
  if(k!=26||!d.missingPlusOne)v=(v+d.tone[k]-d.reference[k])/2;
  v+=broad;values[i]=v;
  if(abs(v)>abs(peak)){peak=v;bin=i;}
  nibble(h.data[47],i,7+int(lroundf(float(7*v)/(range*8))));
 }
 std::sort(values,values+26);
 int cm=(values[12]+values[13])/2;
 for(int &v:values)v=abs(v-cm);
 std::sort(values,values+26);
 b.kind[47]=abs(peak)<12?0:abs(cm)>std::max(12,2*values[13])?1:2;
 b.common[47]=std::clamp(cm/2,-127,127);
 b.peak[47]=std::clamp(peak/2,-127,127);
 b.row[47]=bin;
}
static void surfaceRow(bool valid){
 auto& h=live->view.surface;
 memmove(h.data+1,h.data,24*sizeof h.data[0]);
 memmove(h.gap+1,h.gap,24);memmove(h.missingPlusOne+1,h.missingPlusOne,24);
 h.gap[0]=!valid;h.missingPlusOne[0]=rx->dsp.missingPlusOne;
 if(valid)for(int i=0;i<52;i++)nibble(h.data[0],i,(15*(rx->dsp.tone[i]+80)+76)/152);
}
static void advance(){
 auto& s=*live;auto& a=*rx;
 if(s.mode!=Change&&s.mode!=Surface)return;
 int period=s.mode==Surface?167:(4000<<s.index[Change])/48;
 if(now-s.sampleAt<uint32_t(period))return;
 uint32_t elapsed=s.sampleAt?(now-s.sampleAt)/period:1;
 int n=std::min(48u,elapsed);
 s.sampleAt=elapsed==1&&s.sampleAt?s.sampleAt+period:now;
 for(int j=n;j>0;--j){
  bool present=j==1&&recent(now)&&a.accepted!=a.hist;
  if(s.mode==Change)changeColumn(present&&a.dsp.progress>0&&(s.ap.identity||a.dsp.valid));
  else surfaceRow(present);
 }
 a.hist=a.accepted;
}
static bool radioOn(){return live->mode==BluetoothAir?keyhost::bleOn():wifiOn;}
static bool waiting(){
 if(live->mode==BluetoothAir)return radios::ble.active||joining||scanning||
    keyhost::pairing()||keyhost::bleConnected()||keyhost::consentPending();
 return scanning||joining||radios::wifi.active;
}
static int channelRow(){
 switch(live->mode){
 case Signal:case Surface:case Packets:return 3;
 default:return 0;
 }
}
static void scale(airMeter::Counts& v,uint32_t dt){
 for(auto& n:v.mix)n=uint32_t((uint64_t(n)*1000+dt/2)/dt);
 v.bytes=uint32_t((uint64_t(v.bytes)*1000+dt/2)/dt);
}
static void startNearby(){
 auto& s=*live;auto& m=s.local;
 if(m.busy&&now-m.attempt<2000)return;
 const bool peak=s.mode==Packets&&s.view.air.peak;
 resetAnalysis();
 if(peak)s.view.air.peak=true;
 m={};m.attempt=now;m.original=airMeter::channel();
 if(!m.original||!airMeter::start(airMeter::Wifi)){m.busy=true;return;}
 m.active=true;m.ch=m.original;m.since=m.measured=now;
 memset(m.peaks,-128,sizeof m.peaks);
 if(airMeter::range(m.first,m.last)){
  if(s.channel&&(s.channel<m.first||s.channel>m.last))s.channel=0;
  auto preferred=s.channel;
  if(!preferred&&s.best>=m.first&&s.best<=m.last&&now-s.fresh<20000)preferred=s.best;
  auto first=preferred?preferred:m.first;
  if(airMeter::tune(first)){m.ch=first;m.sweep=!preferred;}
 }
}
static void measureNearby(){
 auto& s=*live;auto& m=s.local;
 if(!canTune()){
  stopNearby();
  if(!wifiOn)m={};
  return;
 }
 if(!m.active){startNearby();return;}
 if(m.ch!=airMeter::channel()){stopNearby();startNearby();return;}
 const uint32_t dt=now-m.since;
 if(dt<(m.sweep?210u:s.mode==Packets?1000u:500u))return;
 auto v=airMeter::take();
 scale(v,dt);m.since=now;
 if(m.sweep){
  const int i=m.ch-1;
  m.rates[i]=std::min(65535u,v.total());m.peaks[i]=v.high;
  uint8_t best=m.first;
  for(unsigned c=m.first+1;c<=m.ch;++c)
   if(m.rates[c-1]>m.rates[best-1]||
     (m.rates[c-1]==m.rates[best-1]&&m.peaks[c-1]>m.peaks[best-1]))best=c;
  bool done=m.ch==m.last;
  uint8_t next=done?best:m.ch+1;
  if(airMeter::tune(next))m.ch=next;
  else{m.ch=airMeter::channel();done=true;}
  if(done&&m.ch==best&&m.rates[best-1]){s.best=best;s.fresh=now;}
  m.sweep=!done;m.measured=now;
  return;
 }
 if(v.levels)m.seen=now;
 else if(!s.channel&&now-(m.seen?m.seen:m.measured)>4000){
  s.best=0;stopNearby();startNearby();return;
 }
 m.summary=v;
 if(s.mode==Packets){
  auto& h=s.view.air;
  h.channel=m.ch;h.last=v;h.listening=true;
  add(h.rates,h.count,windows[s.index[Packets]],std::min(65535u,v.total()));
 }else{
  const int capacity=s.mode==Signal||s.mode==Stability?2*windows[s.index[s.mode]]:60;
  for(unsigned j=1;j<std::min(120u,dt/500);++j)add(m.samples,m.n,capacity,-128);
  add(m.samples,m.n,capacity,v.mean());
 }
}
static void measure(){
 auto& s=*live;auto& h=s.view.air;
 const bool wifi=s.mode==Packets;
 if(!radioOn()||waiting()){stopAir();s.failed=false;return;}
 if(!h.listening){
  if(s.failed&&now-s.retry<3000)return;
  s.retry=now;
  h.listening=airMeter::start(wifi?airMeter::Wifi:airMeter::Ble);
  s.failed=!h.listening;s.sampleAt=now;
  if(wifi){
   const auto ch=airMeter::channel();
   if(h.channel!=ch){h.count=0;h.last={};h.channel=ch;}
  }
  return;
 }
 const uint32_t dt=now-s.sampleAt;
 if(dt<1000)return;
 s.sampleAt=now;auto v=airMeter::take();
 if(wifi&&h.channel!=airMeter::channel()){clearPlot();return;}
 scale(v,dt);
 h.last=v;add(h.rates,h.count,windows[s.index[s.mode]],std::min(65535u,v.total()));
}
bool tick(bool visible){
 if(!live){if(visible)open();return false;}
 auto& s=*live;
 if(!visible){
  if(!s.suspended){
   stop();releasePower();if(map)room::interrupt(*map);
   if(rx)resetAnalysis();
   s.hold=false;s.cursor=0;s.testing=false;s.suspended=true;
  }
  return false;
 }
 if(s.suspended){s.suspended=false;s.started=false;animate();}
 if(s.mode==Signal)handleScan();
 if(!s.hold&&!s.setup){
  s.connectedView=linked;
  if(s.mode==BluetoothAir||(!linked&&!s.ap.identity))power();
  if(s.mode<Packets)observe();
  const bool ambient=localView();
  if(ambient)measureNearby();
  else{
   if(s.local.active){stopNearby();s.local={};resetAnalysis();}
   if(s.mode>=Packets)measure();
  }
  if(rx){

   capture(ambient);
   if(map){
    auto before=map->page;
    room::tick(*map,sensors::snapshot(),now,s.ap.identity?s.ap.db:-128,rx->dsp);
    if(before!=map->page)animate();
   }else advance();
  }else if(!ambient&&s.mode==Signal){
   if(!s.nearby[0]&&(!s.sampleAt||now-s.sampleAt>=uint32_t(tracePeriod())))
    addTrace(s.ap.identity?s.ap.db:-128,now);
  }else if(!ambient&&s.testing&&s.ap.identity){
   auto& h=s.view.stability;
   int v=s.echo.step(now,s.ap.gateway,true);
   if(v!=-1)add(h.ms,h.count,windows[s.index[Stability]]*2,v<0?65534:v);
  }
 }
 bool moving=profile.full&&(now-s.transition<180||(s.setup&&now-s.rowTime<140));
 unsigned step=moving?16:map?40:s.hold||s.setup?250:s.mode>=Packets?250:s.mode==Signal||s.mode==Stability?100:50;
 if(!s.redraw&&now-s.frame<step)return false;
 s.redraw=false;s.frame=now;return true;
}
static void setHold(bool hold){
 auto& s=*live;
 s.heldLocal=hold&&localView();s.hold=hold;s.cursor=0;
 if(hold){
  stop();s.heldAt=now;
  if(s.mode==Spectrum&&(!s.heldLocal||rx->chart))s.cursor=51-std::min(51,int(s.view.spectrum.cursor));
 }else{
  if(rx)rx->dsp.gap();
  if(!localView()&&s.mode==Stability&&s.view.stability.count){
   auto& h=s.view.stability;add(h.ms,h.count,windows[s.index[Stability]]*2,65534);
  }
 }
 animate(hold?1:-1);
}
static void options(bool show){
 auto& s=*live;
 if(show){s.previousRow=s.row=0;stop();}
 else if(rx)rx->dsp.gap();
 s.setup=show;animate(show?1:-1);
}
bool back(){
 if(!live)return false;
 auto& s=*live;
 if(s.setup){options(false);return true;}
 if(map&&s.roomMenu&&!s.connectedView&&!s.ap.identity&&map->page==room::RoomHome&&
    !map->pending&&!map->fitted&&!map->modified&&!map->areas.dialog){
  s.roomMenu=false;resetAnalysis();animate(-1);return true;
 }
 if(map){auto prev=map->page;bool used=room::key(*map,27,now,rx->dsp);
  if(map->page!=prev)animate(-1);
  return used;
 }
 if(s.hold){setHold(false);return true;}
 return false;
}
static void adjust(int row,int delta){
 auto& s=*live;Mode m=s.mode;
 if(localView()&&row==channelRow()){
  uint8_t first,last;
  if(!wifiOn||!airMeter::range(first,last))return;
  int i=s.channel?s.channel-first+1:0,n=last-first+2;
  i=(i+delta+n)%n;s.channel=i?first+i-1:0;s.hold=false;
  s.best=0;s.local={};resetAnalysis();animate(delta);return;
 }
 if(row==0){
  if(m>=Packets)s.view.air.peak=!s.view.air.peak;
  else if(m==Signal){
   auto list=radios::networks.get();
   if(!s.nearby[0]&&(!list||!found||now-s.scanAt>30000)){
    if(!wifiOn){toast("Enable Wi-Fi in Settings");return;}
    requestScan();return;
   }
   if(scanning||s.discovering)return;
   int at=0;
   if(list)for(int i=0;i<found;i++)if(!strcmp(s.nearby,list->rows[i].label))at=i+1;
   at=list?(at+delta+found+1)%(found+1):0;
   snprintf(s.nearby,sizeof s.nearby,"%s",at?list->rows[at-1].label:"");
   clearPlot();s.hold=false;
   if(at&&now-s.scanAt<6000)addTrace(list->rows[at-1].db,now);
  }else if(m==Stability){
   s.testing=!s.testing;s.hold=false;
   if(s.testing)clearPlot();
  }else if(m==Surface)s.mesh=!s.mesh;
  else s.assist=!s.assist;
 }else if(row==1){
  int count=m==Surface?5:3;
  s.index[m]=(s.index[m]+count+delta)%count;
  if(m==Change||m>=Stability||m==Signal){if(localView())stopNearby();clearPlot();s.hold=false;}
 }else if(row==2){
  s.option[m]=!s.option[m];
  if(m==Change){clearPlot();s.hold=false;}
 }else if(row==3){
  if(m==Surface||m==Room)s.assist=!s.assist;
  else if(rx){resetAnalysis();s.hold=false;options(false);return;}
  else {clearPlot();s.hold=false;}
 }
 animate(delta);
}
void key(int k){
 if(!live||live->suspended)return;
 auto& s=*live;
 int dx=(k==PShell::RIGHT)-(k==PShell::LEFT),dy=(k==PShell::DOWN)-(k==PShell::UP);
 const bool enter=k==13||k==' ';
 s.redraw=true;
 if(s.setup){
  if(k==9){options(false);return;}
  if(enter){
   if(localView()&&s.row==channelRow()){options(false);return;}
   if((s.row==3&&s.mode!=Surface&&s.mode!=Room)||
      (!s.row&&s.mode==Stability))adjust(s.row,1);
   else if(!s.row&&s.mode==Signal&&!s.discovering&&!found){adjust(0,1);return;}
   options(false);return;
  }
  if(dy){s.previousRow=s.row;s.row=(s.row+4+dy)%4;s.rowTime=now;}
  if(dx&&(s.row!=3||s.mode==Surface||s.mode==Room||(localView()&&s.row==channelRow())))adjust(s.row,dx);
  return;
 }
 if(enter&&!s.hold&&!radioOn()&&(!map||localView())){
  if(!waiting())power(true);
  return;
 }
 if(map&&localView()){
  if(enter||k==9){stop();resetAnalysis();s.roomMenu=true;animate();return;}
 }else if(map){
  auto last=map->page;
  if(room::key(*map,k,now,rx->dsp)){
   if(map->page!=last)animate(dx?dx:1);
   return;
  }
  if(k==9){room::key(*map,'f',now,rx->dsp);return;}
 }
 if(k>='1'&&k<'1'+Modes&&k-'1'!=s.mode){changeMode(Mode(k-'1'),k-'1'>s.mode?1:-1);return;}
 if(dx){changeMode(Mode((s.mode+dx+Modes)%Modes),dx);return;}
 if(k==9){options(true);return;}
 if(s.mode>=Packets){
  if(k==8){stopNearby();s.best=0;clearPlot();s.hold=false;animate(-1);return;}
  if(enter&&!s.hold&&!s.view.air.count)return;
 }
 if(localView()&&s.mode<Packets){
  if(k==8){stop();s.best=0;s.local={};resetAnalysis();s.hold=false;animate(-1);return;}
  if(map)return;
  if(!rx||!rx->chart){
   if(enter){
    if(s.hold||std::any_of(s.local.samples,s.local.samples+s.local.n,[](int db){return db!=-128;}))setHold(!s.hold);
    return;
   }
   if(dy&&s.hold){s.cursor=std::clamp(s.cursor-dy,0,std::max(0,s.local.n-1));return;}
  }
 }
 if(k==8&&rx){stop();resetAnalysis();s.hold=false;animate(-1);return;}
 if(enter){
  if(!s.hold&&((rx&&!rx->dsp.frames)||(s.mode==Signal&&!s.seenAt)||
    (s.mode==Stability&&(!s.ap.gateway||(s.testing&&!s.view.stability.count)))))return;
  if(s.mode==Stability&&!s.testing){s.testing=true;clearPlot();animate();return;}
  setHold(!s.hold);return;
 }
 if(!dy)return;
 if(!s.hold||s.mode==Surface){adjust(1,-dy);return;}
 int count=s.mode>=Packets?s.view.air.count:s.mode==Signal?s.view.trace.count:s.mode==Spectrum?52:
  s.mode==Change?48:s.view.stability.count;
 s.cursor=std::clamp(s.cursor-dy,0,std::max(0,count-1));
}
#include "SignalView.inc"
}
