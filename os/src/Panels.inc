void drawSetLevel(){
 auto& c=scene;
 c.icon(12,42,5,38);
 c.text(61,47,"Set a new zero?",Bold,c.fg,174);
 c.text(61,68,"Keep it flat and still.",Nav,c.muted,172);
 c.text(120,93,"Resets when you restart",Nav,c.fg,222,1);
 c.hint(now-lastTransition<400?"Hold still...":"Enter = Set zero    Esc = Cancel");
}

void mediaSize(char (&out)[20],uint64_t bytes){
 const char* units[]={"B","KiB","MiB","GiB","TiB"};
 int i=0;
 uint64_t step=1;
 while(i<4&&bytes>=step*1024){step*=1024;++i;}
 const unsigned scale=bytes>=step*100?10:100;
 unsigned whole=unsigned(bytes/step);
 const unsigned part=unsigned((bytes%step*scale+step/2)/step);
 whole+=part/scale;
 if(!(part%scale))snprintf(out,sizeof out,"%u %s",whole,units[i]);
 else snprintf(out,sizeof out,"%u.%0*u %s",whole,scale==10?1:2,part,units[i]);
}

void drawOverview(int x,int y){
 auto& c=scene;char t[48];const auto& s=sensors::snapshot();
 auto metric=[&](int pos,int w,const char* label,const char* value,Color ink,bool regular=false){
  constexpr int top=45;
  pane(x+pos,y+top,w,31,0,8);
  c.text(x+pos+w/2,y+top+8,label,Mini,c.muted,w-6,1);
  c.text(x+pos+w/2,y+top+22,value,!regular&&width(value,Nav)<=w-6?Nav:Mini,ink,w-6,1);
 };

 static constexpr char model[]="Cardputer-ADV\0" "1.0.2.1\0" "1.0 Beta 2.1";
 c.brand(x+9,y);
 c.text(x+51,y+10,"PocketOS",Bold,c.fg,112);

 const char* subtitle=pocketboard::classic()?"Cardputer":model;
 switch(esp_reset_reason()){
  case ESP_RST_TASK_WDT:subtitle="Task watchdog";break;
  case ESP_RST_INT_WDT:subtitle="IRQ watchdog";break;
  case ESP_RST_WDT:subtitle="Watchdog reset";break;
  case ESP_RST_PANIC:subtitle="System panic";break;
  case ESP_RST_BROWNOUT:subtitle="Brownout reset";break;
  default:break;
 }
 c.text(x+51,y+26,subtitle,Mini,c.muted,108);
 Color chip=mix(c.bg,c.accent,2);
 c.surface(x+148,y+6,77,23,11,chip,chip,mix(c.bg,c.accent,5));
 c.text(x+186,y+18,model+sizeof("Cardputer-ADV")+sizeof("1.0.2.1"),Mini,c.accent,72,1);
 snprintf(t,sizeof t,"2 x %u MHz",getCpuFrequencyMhz());
 metric(7,75,"Processor",t,c.fg,true);
 snprintf(t,sizeof t,"%.1f C",s.tempC);
 metric(86,54,s.hot?"Hot":"Chip",s.tempValid?t:"--",s.hot?rgb(0xf28a4c):c.fg);
 snprintf(t,sizeof t,"%d%%  %.2f V",battery,mv*.001);
 metric(144,81,"Battery",battery>=0?t:"--",c.fg);
}
void systemGauge(int x,int y,uint64_t used,uint64_t total,const char* label){
 auto& c=scene;
 pane(x+7,y,218,83,0,11);
 if(!total)return;
 used=std::min(used,total);
 const int pct=int((used*100+total/2)/total);
 const int arc=int((used*360+total/2)/total);
 char amount[12];
 if(used&&!pct)strcpy(amount,"<1%");
 else if(used<total&&pct==100)strcpy(amount,">99%");
 else snprintf(amount,sizeof amount,"%d%%",pct);
 c.arc(x+40,y+41,28,4,0,360,mix(c.plate,c.muted,4));
 if(used)c.arc(x+40,y+41,28,4,0,std::max(1,arc),c.accent);
 c.text(x+40,y+39,amount,width(amount,Nav)<=45?Nav:Mini,c.fg,46,1);
 c.text(x+40,y+53,label,Mini,c.muted,42,1);
}
void systemRow(int x,int y,const char* label,const char* amount,bool highlight=false){
 auto& c=scene;
 int w=width(amount,Mini);

 c.text(x+74,y,label,Mini,c.muted,142-w);
 c.text(x+219,y,amount,Mini,highlight?c.accent:c.fg,w,2);
}
void systemBytes(int x,int y,const char* label,uint64_t n,bool highlight=false){
 char value[20];
 mediaSize(value,n);systemRow(x,y,label,value,highlight);
}
void drawMemory(int x,int y,int sheet){
 auto& c=scene;
 auto v=PocketVM::snapshot();
 const auto pages=native04::snapshot();
 if(!sheet){

  const unsigned total=ESP.getHeapSize(),free=std::min(total,unsigned(ESP.getFreeHeap()));
  const unsigned used=total-free,cache=std::min(used,v.cacheKiB*1024u+pages.cache);
  systemGauge(x,y,used,total,"Heap");
  systemBytes(x,y+10,"Total heap",total);
  systemBytes(x,y+26,"Page cache",cache);
  systemBytes(x,y+42,"Other used",used-cache);
  systemBytes(x,y+58,"Largest block",ESP.getMaxAllocHeap());
  systemBytes(x,y+74,"Free heap",free,true);
  return;
 }
 pane(x+7,y,218,83,0,11);
 if(sheet==1){
  c.text(x+18,y+13,"Virtual memory",Nav,c.fg,157);
  c.text(x+214,y+13,storage::mounted()?"microSD":"No card",Mini,c.muted,60,2);
  c.box(x+18,y+25,196,1,mix(c.plate,c.muted,5));
  const uint64_t values[]={uint64_t(v.usedKiB)<<10,8ULL<<30};
  for(int i=0;i<2;i++){
   int mx=x+66+99*i;
   char value[20];
   mediaSize(value,values[i]);
   c.text(mx,y+44,value,Bold,i?c.fg:c.accent,95,1);
   c.text(mx,y+65,i?"Limit":"Stored pages",Mini,c.muted,95,1);
  }
 }else if(sheet>=MemoryCount){
  static constexpr const char* owners[]={"","Notes","Terminal","Nano","Bricks","Tetroid",
   "Tally","Clock","Compass","Level","Remote","Settings","Pocket VM","Home","Miso","Pip","Calendar","Reminders","Address Book","Social","Nimori","Marble","Studio","Metronome","Tuner","Calculator","Sound Lab","Astronomy","Signal Lab","Pocket Music"};
  static_assert(sizeof owners/sizeof *owners==native04::Owners);
  c.text(x+18,y+13,"App",Nav,c.fg,72);
  c.text(x+150,y+13,"SRAM",Mini,c.fg,58,2);
  c.text(x+214,y+13,"microSD",Mini,c.fg,60,2);
  c.box(x+18,y+25,196,1,mix(c.plate,c.muted,5));
  int row=-3*(sheet-MemoryCount);
  for(int owner=1;owner<native04::Owners&&row<3;owner++){
   if(!pages.bytes[owner]&&!pages.out[owner])continue;
   if(row>=0){
    const int y0=y+37+17*row;
    c.text(x+18,y0,owners[owner],Mini,c.fg,74);
    char value[20];mediaSize(value,pages.bytes[owner]);
    c.text(x+150,y0,value,Mini,c.muted,58,2);
    mediaSize(value,pages.out[owner]);
    c.text(x+214,y0,value,Mini,pages.out[owner]?c.accent:c.muted,60,2);
   }
   row++;
  }
 }else if(sheet==3||sheet==4){
  const bool totals=sheet==3;
  c.text(x+18,y+13,totals?"Native apps":"Page activity",Nav,c.fg,142);
  const char* state=!storage::mounted()?"No card":pages.retrying?"Retrying":pages.unavailable?"Check card":
                    pages.pending?"Working":pages.recoveries?"Recovered":"Ready";
  c.text(x+214,y+13,state,Mini,c.muted,70,2);
  c.box(x+18,y+25,196,1,mix(c.plate,c.muted,5));
  const char* labels[]={"In SRAM","Reclaimable","Evicted to SD","Evictions","Restores","I/O errors","Recoveries"};
  const uint32_t values[]={pages.resident,pages.eligible,pages.evicted,pages.written,pages.restored,pages.failures,pages.recoveries};
  for(int i=0;i<(totals?3:4);i++){
   unsigned n=i+(totals?0:3);char value[20];
   if(totals)mediaSize(value,values[n]);else snprintf(value,sizeof value,"%u",unsigned(values[n]));
   const int baseline=y+(totals?37+i*17:34+i*13);
   c.text(x+18,baseline,labels[n],Mini,c.muted,114);
   c.text(x+214,baseline,value,Mini,c.fg,80,2);
  }
 }else{
  c.text(x+18,y+13,"App memory",Nav,c.fg,124);
  c.text(x+214,y+13,"Since startup",Mini,c.muted,74,2);
  c.box(x+18,y+25,196,1,mix(c.plate,c.muted,5));
  const char* names[]={"Cache hits","Cache misses","Page writes"};
  uint32_t counters[]={v.hits,v.faults,v.writes};
  for(int i=0;i<3;i++){
   char num[16];snprintf(num,sizeof num,"%u",unsigned(counters[i]));
   c.text(x+18,y+37+i*17,names[i],Mini,c.muted,102);
   c.text(x+214,y+37+i*17,num,Mini,c.fg,90,2);
  }
 }
}
Color caution(){return profile.theme==2?rgb(0xac302a):rgb(0xff9381);}
void drawStorage(int x,int y,int sheet){
 auto& c=scene;const auto& flash=flashusage::current();
 const auto sd=storage::usage();const auto files=pocketfiles::usage();
 const bool mounted=storage::mounted(),ready=storage::ready();
 const bool internal=files.valid&&files.free<=files.total&&files.total<=flash.files;
 char summary[36]{};
 if(!mounted)snprintf(summary,sizeof summary,"%s",storage::diagnosis());
 else if(sd.failed)strcpy(summary,"Could not read usage");
 else if(sd.progress)snprintf(summary,sizeof summary,"Checking  %u%%",unsigned(sd.progress));
 else strcpy(summary,"Checking space...");
 auto summaryRow=[&](int row,const char* name,uint64_t total,uint64_t free,const char* info){
  const int pos=y+row*43;
  pane(x+7,pos,218,40,0,9);
  c.text(x+16,pos+10,name,Nav,c.fg,113);
  if(!total){
   c.text(x+16,pos+25,info,Mini,c.muted,198);
   return;
  }
  free=std::min(free,total);
  const uint64_t used=total-free;
  char value[20],detail[32];
  mediaSize(value,total);c.text(x+216,pos+10,value,Mini,c.muted,87,2);
  mediaSize(value,used);snprintf(detail,sizeof detail,"%s used",value);
  c.text(x+16,pos+24,detail,Mini,c.accent,99);
  mediaSize(value,free);snprintf(detail,sizeof detail,"%s free",value);
  c.text(x+216,pos+24,detail,Mini,c.fg,99,2);
  c.box(x+16,pos+33,200,3,mix(c.plate,c.muted,4),1);
  if(used)c.box(x+16,pos+33,free?std::clamp(int((used*200+total/2)/total),1,199):200,3,c.accent,1);
 };
 auto missing=[&](const char* title,const char* info,bool retry=false){
  pane(x+7,y,218,83,0,11);
  c.text(x+116,y+23,title,Bold,c.fg,202,1);
  c.text(x+116,y+43,info,Nav,c.accent,202,1);
  if(retry)c.text(x+116,y+65,"Enter = Restart to retry",Mini,c.muted,202,1);
 };
 if(sheet==SummarySheet){

  const uint64_t available=flash.free+(internal?files.free:0);
  summaryRow(0,"Internal",flash.files&&!internal?0:flash.total,available,
             files.scanning||!ready?"Checking space...":"Usage unavailable");
  const char* label=mounted?sd.scanning&&sd.valid?"microSD   Updating":"microSD":ready?"SD unavailable":"Mounting...";
  summaryRow(1,label,mounted&&sd.valid?sd.total:0,sd.free,summary);
  if(!mounted&&ready)c.text(x+216,y+53,"Enter = Restart",Mini,c.accent,85,2);
 }else if(sheet==InternalSheet){
  if(!flash.total){missing("Internal flash","Usage unavailable");return;}
  systemGauge(x,y,flash.image,flash.image+flash.free,"OS");
  systemBytes(x,y+10,"PocketOS",flash.image);
  systemBytes(x,y+26,"Boot & system",flash.system);
  systemBytes(x,y+42,"Settings",flash.settings);
  systemBytes(x,y+58,flash.reserve==flashusage::updaterSize?"Updater":"Update slot",flash.reserve);
  systemBytes(x,y+74,"Free for OS",flash.free,true);
 }else if(sheet==FilesSheet){
  if(!internal){missing("Internal files",files.scanning?"Checking space...":"Unavailable");return;}
  systemGauge(x,y,flash.files-files.free,flash.files,"Files");
  systemBytes(x,y+10,taskmeter::AppsLabel,files.apps);
  systemBytes(x,y+26,"Notes",files.notes);
  systemBytes(x,y+42,"Game saves",files.games);
  systemBytes(x,y+58,"Other",files.other+flash.files-files.total);
  systemBytes(x,y+74,"Free for files",files.free,true);
 }else if(sheet==CardSheet){
  if(!mounted){missing(ready?"SD unavailable":"Mounting...",summary,ready);return;}
  if(!sd.valid){missing("microSD",summary);return;}
  systemGauge(x,y,sd.used,sd.total,"SD");
  systemBytes(x,y+10,taskmeter::AppsLabel,sd.apps);
  systemBytes(x,y+26,"Notes",sd.notes);
  systemBytes(x,y+42,"Game saves",sd.games);
  systemBytes(x,y+58,"Virtual memory",sd.workspace,true);
  systemBytes(x,y+74,sd.partial?"Unsorted":"Other",sd.other);
 }else if(sheet==DetailsSheet){
  if(!mounted){missing(ready?"SD unavailable":"Mounting...",summary,ready);return;}
  pane(x+7,y,218,83,0,11);
  c.icon(x+15,y+10,9,44);
  char text[20];mediaSize(text,storage::size());c.text(x+68,y+14,text,Bold,c.fg,151);
  snprintf(text,sizeof text,"/sd     %d MHz SPI",storage::speed());
  c.text(x+68,y+32,text,Nav,c.accent,146);
  c.text(x+68,y+50,"Card date",Mini,c.muted,69);
  c.text(x+215,y+50,storage::date(),Mini,c.fg,76,2);
  c.text(x+116,y+70,"Power off before changing SD",Mini,c.muted,207,1);
 }else{
  const bool card=sheet==FormatSheet;
  const bool ok=maintenance::available(card);
  pane(x+7,y,218,83,0,11);
  c.text(x+116,y+15,card?"Format microSD":"Factory reset",Bold,c.fg,210,1);
  c.text(x+116,y+36,card?"Erase all card files and use FAT32":"Keeps your Messages & Phone ID",Mini,c.muted,206,1);
  if(ok){
   const Color bg=mix(c.plate,caution(),3);
   c.surface(x+49,y+50,134,23,11,bg,bg,mix(c.plate,caution(),8));
   c.text(x+116,y+62,"Enter = Reset",Nav,caution(),128,1);
  }else c.text(x+116,y+62,card?"Compatible card required":"Unavailable",Mini,c.muted,208,1);
 }
}
void drawClear(){
 auto& c=scene;
 const auto supply=resetPower();
 const bool blocked=supply==Supply::Critical;
 c.text(120,35,formatCard?"Erases all files on this card":"Erases settings and internal files",Mini,caution(),224,1);
 c.text(120,49,formatCard?"Quick format to FAT32":storage::mounted()?"Also Pocket data on this card":"No card files affected",Mini,c.muted,225,1);
 c.text(120,64,resetHint(supply),Mini,blocked?caution():c.accent,225,1);
 c.text(120,80,formatCard?"Type FORMAT to continue":"Type RESET to continue",Nav,c.fg,222,1);
 c.surface(51,90,138,21,9,c.plate,c.plate,mix(c.plate,c.accent,8));
 c.text(120,101,*verifyText?verifyText:"_",Mono,c.fg,124,1);
 c.hint(!blocked&&!strcmp(verifyText,approvalWord())?"Enter = Erase and restart    Esc = Cancel":"Esc = Cancel");
}
void drawSystem(){
 auto& c=scene;
 const float horizontal=pager.value(page.selected);
 const int scroll=lroundf(horizontal*240);
 for(int tab=SummaryTab;tab<=TasksTab;++tab){
  const int x=tab*240-scroll;
  if(x<=-240||x>=240)continue;
  const int count=details(tab);
  const float index=tab==page.selected?std::clamp(detail.value(page.top),0.f,float(count-1)):float(std::min(count-1,leavingSheet[tab]));
  if(tab==TasksTab)processes::draw(x,26,index);
  else {
   constexpr int stride=90;
   const int shift=int(lroundf(index*stride));
   for(int i=shift/stride;i<count&&i*stride<shift+stride;++i){
    const int y=26+stride*i-shift;
    if(tab==SummaryTab)drawOverview(x,y);
    if(tab==StorageTab)drawStorage(x,y,i);
    if(tab==MemoryTab)drawMemory(x,y,i);
   }
  }
  if(count>1){

   const int center=x+232;
   const int height=std::max(5,tab==TasksTab?60*processes::visible/(count+processes::visible-1):60/count);
   const int top=38+lroundf((60-height)*index/(count-1));
   c.box(center-1,38,3,60,mix(c.bg,c.muted,4),1);
   c.box(center-1,top,3,height,c.accent,1);
   for(int d:{-1,1}){
    const Color color=(d<0?index<=0:index>=count-1)?mix(c.bg,c.muted,5):c.accent;
    const int y=68+38*d;
    c.line(center-3,y-3*d,center,y,color);c.line(center,y,center+3,y-3*d,color);
   }
  }
 }
 c.box(0,110,240,25,c.bg);
 const int left[]={6,65,116,168,234};
 const char* names[]={"Overview","Storage","Memory","Processes"};
 const int j=std::min(2,int(horizontal));
 const int delta=lroundf((horizontal-j)*256);
 const int a=left[j]+((left[j+1]-left[j])*delta+128)/256;
 const int b=left[j+1]+((left[j+2]-left[j+1])*delta+128)/256;
 c.box(5,111,230,22,c.plate,10);

 const auto tint=mix(c.plate,c.accent,4);
 c.surface(a,112,b-a,20,10,tint,mix(c.plate,c.accent,2),mix(c.plate,c.accent,10));
 for(int i=0;i<4;i++){
  int mid=(left[i]+left[i+1])/2;
  const int strength=lroundf(15*(1-std::min(1.f,fabsf(i-horizontal))));
  c.text(mid,122,names[i],Mini,mix(c.muted,c.fg,strength),left[i+1]-left[i]-4,1);
 }
}
void drawUpdate(){
 auto s=PUpdate::snapshot();auto&c=scene;
 if(s.state==PUpdate::Browser){
  c.text(120,39,s.status,Bold,c.accent,226,1);
  c.text(120,61,"Unplug USB-C and switch off",Nav,c.fg,228,1);
  c.text(120,80,"Click Back up & install",Nav,c.fg,228,1);
  c.text(120,99,"Hold G0 while plugging in",Nav,c.fg,228,1);
  c.hint("Esc = Back");
  return;
 }
 c.text(120,43,s.status,Bold,c.accent,226,1);
 if(s.state==PUpdate::Receiving){
  char v[8];snprintf(v,sizeof v,"%u%%",unsigned(s.percent));
  c.text(120,71,v,Hero,c.fg,135,1);gauge(20,94,200,s.percent);c.hint("Keep power connected");
 }else if(s.state==PUpdate::Waiting){

  c.box(35,57,170,28,mix(c.bg,c.accent,4),12);
  c.text(120,71,s.detail,Bold,c.fg,164,1);
  c.text(120,101,"Then plug in USB-C",Nav,c.fg,222,1);
  c.hint("Esc = Cancel");
 }else{
  c.text(120,65,s.detail,Body,c.fg,230,1);
  if(*s.code){
   c.box(25,78,190,27,c.plate,8);
   c.text(120,91,s.code,Mono,c.fg,182,1);
  }
  if(s.state!=PUpdate::Restarting)c.hint(s.state==PUpdate::Review?"Enter = Install    Esc = Cancel":"Esc = Back");
 }
}
