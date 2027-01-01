constexpr Color edge=rgb(0x213348),warm=rgb(0xffbc68),violet=rgb(0xc39bff),rose=rgb(0xff839c);
static void footer(Scene& c,const char* left,const char* right,Color color){
 c.box(8,115,224,1,edge);
 int area=std::min(145,width(right,Mini));
 c.text(8,125,left,Mini,c.muted,216-area);
 c.text(232,125,right,Mini,color,area+1,2);
}
static void waitView(Scene& c,const char* msg,const char* detail,bool spin){
 auto ink=tint(c);
 if(spin){
  c.arc(120,43,8,2,0,360,edge);
  c.arc(120,43,8,2,profile.full?(now/3)%360:275,106,ink);
 }else{
  for(int i=0;i<4;i++)c.box(109+6*i,48-4*i,4,4+4*i,i==0?ink:edge,2);
 }
 c.text(120,69,msg,width(msg,Bold)<224?Bold:Nav,c.fg,225,1);
 c.text(120,93,detail,Mini,c.muted,228,1);
}
static void configuration(Scene& c){
 auto& s=*live;auto m=s.mode;
 auto ink=tint(c);
 header(c,"Options",titles[m],ink);
 char field[4][36]{};
 const char* name[4]={"Network","Time window","Envelope","History"};
 auto set=[&](int j,const char* v){
  const char* clipped=ellipsize(field[j],v,Nav,103);
  if(clipped!=field[j])snprintf(field[j],sizeof field[j],"%s",clipped);
 };
 const int setting=s.index[m];
 snprintf(field[1],36,"%d s",windows[std::min(2,setting)]);
 set(2,s.option[m]?"On":"Off");set(3,"Clear");
 const char *hint="Left / Right   Adjust    Enter   Done";
 if(m>=Packets){
  name[0]="Summary";set(0,s.view.air.peak?"Peak rate":"kB / s");
  name[2]="Midline";set(2,s.option[m]?"On":"Off");
  if(!s.row)hint=m==Packets?"Includes nearby networks":"Strong >= -60    Weak < -80 dBm";
 }else if(m==Signal){
  set(0,s.discovering?"Scanning...":s.nearby[0]?s.nearby:localView()?"Nearby":"Connected");
  if(!s.row)hint=s.discovering?"Checking nearby networks":found?"Left / Right   Pick network":"Right   Find nearby networks";
 }else if(m==Stability){
  name[0]="Router test";set(0,s.testing?"Stop":"Start");
  name[2]="Target line";set(2,s.option[m]?"50 ms":"20 ms");
  if(!s.row)hint="Enter   Toggle router test";
 }else if(m==Surface){
  name[0]="Surface";set(0,s.mesh?"Mesh":"Shaded");
  name[1]="Rotation";snprintf(field[1],36,"%+d deg",rotation[setting]);
  name[2]="Altitude";set(2,s.option[m]?"High":"Normal");
  name[3]="Sampling";set(3,s.assist?"Assisted":"Passive");
 }else{
  name[0]="Sampling";set(0,s.assist?"Assisted":"Passive");
  name[3]="Baseline";set(3,"Reset");
  if(m==Spectrum){
   name[1]="Range";snprintf(field[1],36,"%d dB",dbRange[setting]);name[2]="Reference";
  }else{
   snprintf(field[1],36,"%d s",4<<setting);
   name[2]="Color scale";set(2,s.option[m]?"+/- 12 dB":"+/- 6 dB");
  }
 }
 if(((m==Change||m==Spectrum)&&s.row==0)||(m==Surface&&s.row==3))
  hint=s.assist?"Local router supplies packets":"Use existing traffic only";
 if(s.row==3&&m!=Surface)hint=rx?"Enter   Learn a new baseline":"Enter   Clear this chart";
 if(localView()){
  const int row=channelRow();
  name[row]="Channel";
  if(s.channel)snprintf(field[row],36,"%d",s.channel);else set(row,"Auto");
  if(m==Stability){name[2]="Envelope";set(2,s.option[m]?"On":"Off");}
  if(s.row==row)hint="Left / Right   Select channel";
 }
 unsigned rem=profile.full&&now-s.rowTime<135?135-(now-s.rowTime):0;
 int y0=28+21*s.row+(s.previousRow-s.row)*21*int(rem*rem)/18225;
 c.surface(6,y0,228,20,6,mix(c.bg,ink,3),mix(c.bg,ink,1),mix(c.bg,ink,6));
 for(int i=0;i<4;i++){
  int y=38+21*i;
  c.text(13,y,name[i],Nav,i==s.row?c.fg:c.muted,103);
  c.text(227,y,field[i],Nav,i==s.row?ink:c.fg,107,2);
 }
 c.text(120,125,hint,Mini,c.muted,232,1);
}
static void localViewDraw(Scene& c){
 auto& s=*live;auto& m=s.local;
 const Color ink=tint(c);
 char a[40],b[42];
 const bool ready=s.hold||(!waiting()&&m.active);
 if(!ready){
  header(c,titles[s.mode],"Nearby",ink);
  const bool off=!wifiOn&&!waiting();
  waitView(c,off?"Wi-Fi is off":m.busy?"Radio busy":"Waiting for Wi-Fi",
    off?"Enter   Enable for Signal Lab":m.busy?"Retrying automatically":"Keeping your connection safe",!off);
  footer(c,"Nearby",map?"Tab   Room menu":"Tab   Options",ink);return;
 }
 snprintf(a,sizeof a,"Ch %d",m.ch);
 header(c,titles[s.mode],s.hold?"Hold":a,ink);
 if(m.sweep){
  int step=222/(m.last-m.first+1),top=1;
  for(int i=m.first;i<m.ch;i++)top=std::max(top,int(m.rates[i-1]));
  c.text(10,38,"Nearby activity",Nav,c.fg,143);
  c.text(230,38,"frames / s",Mini,c.muted,80,2);
  for(int i=m.first;i<=m.last;i++){
   int x=9+step*(i-m.first),height=2+38*m.rates[i-1]/top;
   c.box(x+1,91-height,step-3,height,i==m.ch?warm:m.rates[i-1]?ink:edge,1);
   snprintf(a,sizeof a,"%d",i);
   c.text(x+step/2,103,a,Mini,i==m.ch?warm:c.muted,step,1);
  }
  footer(c,"Checking channels",map?"Tab   Room menu":"Tab   Options",ink);return;
 }
 const bool stability=s.mode==Stability;
 const bool csi=rx&&s.mode!=Room;
 sigplot::Trace h{};
 h.count=m.n;h.phase=profile.full&&!s.hold?now/4:0;
 h.envelope=(!rx&&s.option[s.mode])||map;
 int count=0,lo=127,hi=-128,sum=0,jump=0,pairs=0;
 for(int i=0;i<m.n;i++){
  int db=h.dbm[i]=m.samples[i];
  if(db==-128)continue;
  if(i&&h.dbm[i-1]!=-128){jump+=abs(db-h.dbm[i-1]);++pairs;}
  ++count;sum+=db;hi=std::max(hi,db);lo=std::min(lo,db);
 }
 if(!count){
  waitView(c,"Listening for signals",s.channel?"Try Auto in Options":"Measuring channel activity",true);
  footer(c,"Nearby",map?"Tab   Room menu":"Tab   Options",ink);return;
 }
 h.median=sum/count;
 h.floor=std::clamp(int(h.median)-15,-127,-30);
 if(hi-lo<28)h.floor=std::clamp(int(h.floor),hi-28,lo-1);
 const int k=h.count-1-std::min(s.cursor,int(h.count)-1);
 h.cursor=s.hold?k:255;
 sigplot::draw(c,h);
 c.box(166,34,1,76,edge);
 if(stability){
  c.text(175,40,"Spread",Mini,c.muted,56);
  snprintf(a,sizeof a,"%d dB",hi-lo);
  c.text(175,57,a,Nav,c.fg,56);
  c.text(175,79,"Gaps",Mini,c.muted,56);
  snprintf(a,sizeof a,"%d",m.n-count);
  c.text(175,96,a,Nav,ink,56);
 }else{
  if(h.dbm[k]==-128)strcpy(a,"--");else snprintf(a,sizeof a,"%d",h.dbm[k]);
  c.text(200,43,a,width(a,Hero)<=62?Hero:Bold,ink,64,1);
  c.text(200,62,"dBm",Mini,c.muted,60,1);
  for(int i=0;i<2;i++){
   int y=80+i*19;
   snprintf(a,sizeof a,"%d",i?lo:hi);
   c.text(174,y,i?"Lo":"Hi",Mini,c.muted,18);c.text(232,y,a,Nav,c.fg,42,2);
  }
 }
 snprintf(a,sizeof a,"-%.1fs",.5*(h.count-1));
 c.text(8,105,a,Mini,c.muted,62);
 if(s.hold)snprintf(a,sizeof a,"-%.1fs",s.cursor*.5);
 else if(!m.summary.levels)snprintf(a,sizeof a,"%us ago",unsigned(now-m.seen)/1000);
 else snprintf(a,sizeof a,"%u frames/s",unsigned(m.summary.total()));
 c.text(158,105,a,Mini,c.muted,98,2);
 if(s.hold){footer(c,"Up / Down   Inspect","Enter   Live",ink);return;}
 if(csi){
  if(s.failed)strcpy(b,"CSI unavailable");
  else if(!rx->dsp.serial)strcpy(b,"Waiting for CSI");
  else snprintf(b,sizeof b,"CSI   %d / 25 slots",rx->dsp.slots);
  footer(c,"Signal strength",b,ink);
 }else if(map){
  snprintf(a,sizeof a,"Spread   %d dB",hi-lo);
  footer(c,a,"Enter   Room menu",ink);
 }else if(stability){
  if(pairs)snprintf(a,sizeof a,"Mean change   %.1f dB",double(jump)/pairs);
  else strcpy(a,"Signal variation");
  footer(c,a,"Tab   Options",ink);
 }else{
  snprintf(a,sizeof a,"Mean   %d dBm",int(h.median));
  footer(c,a,"Tab   Options",ink);
 }
}
static void traceView(Scene& c){
 auto& s=*live;auto& h=s.view.trace;
 bool nearby=*s.nearby;
 Color ink=tint(c);
 header(c,titles[Signal],s.hold?"Hold":nearby?s.nearby:s.ap.identity?connected:"Wi-Fi",ink);
 int8_t valid[101];int n=0;
 for(int i=0;i<h.count;i++)if(h.dbm[i]!=-128)valid[n++]=h.dbm[i];
 if(!n){
  waitView(c,nearby?"Waiting for signal":"Connect to Wi-Fi",nearby?"Checking at intervals":"Open Settings, then Wi-Fi",nearby);
  footer(c,"Signal Lab","Tab   Options",ink);return;
 }
 std::sort(valid,valid+n);
 int med=(int(valid[(n-1)/2])+valid[n/2])/2;
 h.median=med;h.floor=std::clamp(med-15,-127,-30);
 if(valid[n-1]-valid[0]<28)h.floor=std::clamp(int(h.floor),valid[n-1]-28,valid[0]-1);
 int k=std::max(0,h.count-1-s.cursor);
 h.cursor=s.hold?k:255;h.phase=profile.full&&!s.hold?now/4:0;
 h.sparse=nearby;h.envelope=s.option[Signal];
 sigplot::draw(c,h);
 char a[36],b[32];
 c.box(166,34,1,76,edge);
 int v=h.dbm[k];
 if(v==-128)strcpy(a,"--");else snprintf(a,sizeof a,"%d",v);
 c.text(200,43,a,width(a,Hero)<=62?Hero:Bold,ink,64,1);
 c.text(200,62,"dBm",Mini,c.muted,60,1);
 for(int i=0;i<2;i++){
  int y=80+i*19;
  snprintf(a,sizeof a,"%d",valid[i?0:n-1]);
  c.text(174,y,i?"Lo":"Hi",Mini,c.muted,18);c.text(232,y,a,Nav,c.fg,42,2);
 }
 unsigned step=nearby?6000:tracePeriod();
 snprintf(a,sizeof a,"-%.1fs",(h.count-1)*step*.001);
 c.text(8,105,a,Mini,c.muted,64);
 if(s.hold)snprintf(a,sizeof a,"-%.1fs",s.cursor*step*.001);
 else if(nearby)snprintf(a,sizeof a,"%us ago",unsigned(now-s.seenAt)/1000);
 else strcpy(a,"Now");
 c.text(158,105,a,Mini,c.muted,92,2);
 snprintf(a,sizeof a,"2.4 GHz   /   Ch %d",s.ap.channel);
 snprintf(b,sizeof b,"Median %d dBm",med);
 footer(c,nearby?"Nearby  /  Sampled":a,b,ink);
}
static int toneId(int k){return k<26?k-26:k-25;}
static void spectrumView(Scene& c){
 auto& s=*live;auto& a=*rx;auto& d=a.dsp;auto& h=s.view.spectrum;
 char a0[38],b[32];
 int span=dbRange[s.index[Spectrum]]*8,k=0;
 for(int i=0;i<52;i++){
  auto scale=[&](int v){return std::clamp(127+v*128/span,0,255);};
  h.value[i]=scale(d.tone[i]);h.ref[i]=scale(d.reference[i]);
  if(d.tone[i]<d.tone[k]&&!(i==26&&d.missingPlusOne))k=i;
 }
 if(s.hold)k=51-s.cursor;
 h.cursor=k;h.missingPlusOne=d.missingPlusOne;h.showRef=s.option[Spectrum]&&d.progress;
 h.phase=profile.full&&!s.hold?now/4:0;h.stale=!s.hold&&!recent(now);
 bool missing=k==26&&d.missingPlusOne;
 snprintf(a0,sizeof a0,"%+.1f dB",d.tone[k]*.125);
 header(c,titles[Spectrum],h.stale?"Waiting":missing?"Gap":a0,tint(c));
 sigplot::draw(c,h);
 c.text(8,105,"-26",Mini,c.muted,40);
 c.text(120,105,s.hold?"Up / Down   Inspect":"Subcarrier",Mini,c.muted,154,1);
 c.text(232,105,"+26",Mini,c.muted,40,2);
 snprintf(a0,sizeof a0,"%s %+d   /   %d tones",s.hold?"Hold":"Dip",toneId(k),52-d.missingPlusOne);
 snprintf(b,sizeof b,"%s%d MHz",h.showRef?"Ref   /   ":"",a.format>=5?40:20);
 footer(c,a0,b,violet);
}
static void changeView(Scene& c){
 auto& s=*live;auto& p=s.view.changes;auto& h=p.heat;
 int k=47-s.cursor;char a[32],b[32];
 h.cursor=s.hold?k:255;h.peak=p.row[k];
 snprintf(a,sizeof a,"%+.1f dB",p.peak[k]*.25);
 header(c,titles[Change],h.gap[k]?"Gap":a,tint(c));
 sigplot::draw(c,h);
 bool high=s.option[Change];
 c.text(232,34,high?"+12":"+6",Mini,warm,23,2);
 c.text(232,69,"0",Mini,c.muted,23,2);
 c.text(232,104,high?"-12":"-6",Mini,rgb(0x85deff),23,2);
 int seconds=4<<s.index[Change];
 if(s.hold){
  snprintf(a,sizeof a,"-%.1fs   /   Pair %d",s.cursor*seconds/48.,int(h.peak)+1);
  snprintf(b,sizeof b,"Median %+.1f",p.common[k]*.25);
 }else{
  snprintf(a,sizeof a,"%d s   /   Difference",seconds);
  strcpy(b,p.kind[k]==1?"Broad shift":p.kind[k]==2?"Selective":"Quiet");
 }
 footer(c,a,h.gap[k]?"No sample":b,tint(c));
}
static void surfaceView(Scene& c){
 auto& s=*live;auto& h=s.view.surface;
 h.angle=rotation[s.index[Surface]];h.steep=s.option[Surface];h.mesh=s.mesh;
 char a[24];snprintf(a,sizeof a,"%+d deg",int(h.angle));
 header(c,titles[Surface],s.hold?"Hold":a,tint(c));sigplot::draw(c,h);
 c.text(17,36,"+9",Mini,c.muted,28);
 c.text(17,103,"-10",Mini,c.muted,30);
 footer(c,recent(now)||s.hold?"52 bins   /   4 s":"No fresh CSI",h.mesh?"Mesh   /   dB":"Amplitude dB",tint(c));
}
struct Stats{
 int p95=-1,replies=0,missed=0,pairs=0,spread=0;
 void collect(const sigplot::Stability& h){
  uint16_t list[120];int last=-1;
  for(int i=0;i<h.count;i++){
   int v=h.ms[i];
   if(v==65535)++missed;
   if(v>=65534){last=-1;continue;}
   list[replies++]=v;
   if(last>=0){spread+=abs(v-last);++pairs;}
   last=v;
  }
  if(replies){
   std::sort(list,list+replies);
   p95=list[(95*replies+99)/100-1];
  }
 }
};
static void stabilityView(Scene& c){
 auto& s=*live;auto& h=s.view.stability;Color ink=tint(c);
 if(!s.testing||!h.count||s.echo.failed||!s.ap.gateway){
  header(c,"Stability","Local router",ink);
  if(!s.ap.identity||!s.ap.gateway)waitView(c,"No local router","Connect to Wi-Fi first",false);
  else if(s.echo.failed)waitView(c,"Test unavailable","Retrying the local connection",true);
  else if(s.testing)waitView(c,"Waiting for reply","Testing your Wi-Fi router",true);
  else waitView(c,"Connection test","Two local requests per second",false);
  footer(c,"Latency and loss",s.testing?"Tab   Options":"Enter   Start",ink);return;
 }
 Stats stats{};stats.collect(h);
 int k=h.count-1-s.cursor;
 char a[32],b[32];
 snprintf(a,sizeof a,"%u ms",h.ms[k]);
 header(c,"Stability",h.ms[k]==65535?"Timeout":h.ms[k]==65534?"Gap":a,ink);
 h.target=s.option[Stability]?50:20;
 h.high=std::max(int(2*h.target),stats.p95*5/4);
 h.cursor=s.hold?k:255;
 sigplot::draw(c,h);
 c.box(168,34,1,76,edge);
 c.text(176,40,"P95 ms",Mini,c.muted,57);
 if(stats.p95<0)strcpy(a,"--");else snprintf(a,sizeof a,"%d",stats.p95);
 c.text(176,57,a,Bold,c.fg,56);
 c.text(176,79,"Loss",Mini,c.muted,56);
 int tests=stats.replies+stats.missed;
 snprintf(a,sizeof a,"%.1f%%",100.*stats.missed/std::max(1,tests));
 c.text(176,96,a,Nav,stats.missed?rose:ink,57);
 snprintf(a,sizeof a,"-%.1fs",.5*(s.hold?s.cursor:h.count-1));
 c.text(8,105,a,Mini,c.muted,55);
 snprintf(a,sizeof a,"%d ms target",h.target);
 c.text(160,105,a,Mini,warm,98,2);
 snprintf(a,sizeof a,"Router   /   %d tests",tests);
 if(!stats.pairs)strcpy(b,"Jitter  --");else snprintf(b,sizeof b,"Jitter %.1f ms",double(stats.spread)/stats.pairs);
 footer(c,a,b,ink);
}
#include "SignalAir.inc"
static void view(Scene& c){
 auto& s=*live;
 if(s.setup){configuration(c);return;}
 if(localView()){
  const bool showFrames=s.mode==Packets&&(s.hold||(!waiting()&&s.local.active&&!s.local.sweep&&s.view.air.count));
  const bool showCsi=rx&&!map&&rx->dsp.frames&&
    (s.hold||(s.local.active&&!s.local.sweep&&recent(now)&&
      (s.mode!=Change||(rx->dsp.valid&&rx->dsp.progress))));
  if(!showFrames&&!showCsi){localViewDraw(c);return;}
 }
 if(s.mode>=Packets){airView(c);return;}
 if(map){room::view(*map,c,now);return;}
 if(rx&&!localView()&&(!s.ap.identity||!rx->dsp.frames||s.failed)){
  bool wifi=s.ap.identity;
  header(c,titles[s.mode],wifi?"CSI":"Offline",tint(c));
  waitView(c,!wifi?"Connect to Wi-Fi":s.failed?"CSI unavailable":"Listening for CSI",
     !wifi?"Open Settings, then Wi-Fi":s.failed?"Retrying the Wi-Fi driver":
     s.echo.failed?"Router assist unavailable":s.assist&&now-s.retry>5500?"Check router or try passive":
     s.assist?"Place on a steady surface":"Tab   Enable assisted sampling",wifi);
  footer(c,wifi?(s.assist?"Router assist":"Passive"):"Signal Lab","Tab   Options",tint(c));return;
 }
 switch(s.mode){
 case Signal:traceView(c);break;
 case Spectrum:spectrumView(c);break;
 case Change:changeView(c);break;
 case Surface:surfaceView(c);break;
 case Stability:stabilityView(c);break;
 default:break;
 }

 const char* hint=nullptr;char msg[54];
 if(!s.hold&&localView()&&rx){
  snprintf(msg,sizeof msg,"Ch %d    Passive CSI    %d / 25 slots",s.local.ch,rx->dsp.slots);
  if(now%5000<2350)hint=msg;
 }else if(s.hold)hint=s.mode==Surface?"Up / Down   Rotate     Enter   Live":"Up / Down   Inspect    Enter   Live";
 else if(rx&&s.mode!=Surface){
  auto& d=rx->dsp;
  if(s.echo.failed)strcpy(msg,"No router assist  /  Passive CSI");
  else if(d.serial&&(!d.valid||!recent(now)))snprintf(msg,sizeof msg,"Sparse CSI   %d/25   /   Tab  Options",d.slots);
  else if(!d.ready)snprintf(msg,sizeof msg,"Hold still   /   Learning   %d of 30",d.progress);
  else if(d.unstable)strcpy(msg,"Baseline noisy    Del   Relearn");
  else if(!d.qualified)snprintf(msg,sizeof msg,"Quiet check   /   %d of 30",d.checked);
  else msg[0]=0;
  if(msg[0]&&now%5000<2600)hint=msg;
 }
 if(!hint&&now-s.transition<2600&&s.mode!=Stability&&s.mode!=Room&&
    (s.mode!=Signal||s.ap.identity))hint="Enter   Hold     Tab   Options";
 if(hint){
  c.box(0,116,240,19,c.bg);
  c.text(120,125,hint,Mini,tint(c),228,1);
 }
}
void draw(){
 auto& c=scene;
 if(!live){c.text(120,66,"Opening Signal Lab",Nav,c.fg,221,1);return;}
 c.bg=rgb(0x040913);c.fg=rgb(0xf4f7ff);c.muted=rgb(0x9fb1cb);
 c.plate=rgb(0x152438);c.focus=rgb(0x07172a);c.accent=tint(c);
 int first=c.n;view(c);
 uint32_t age=now-live->transition;
 if(profile.full&&age<160){
  int left=160-age;
  int move=live->direction*((left*left*18+12800)/25600);
  for(int i=first;i<c.n;i++){
   auto& op=c.ops[i];op.x+=move;if(op.type==1)op.w+=move;
  }
  c.luminance=uint8_t(255-96*left*left/25600);
 }
}
