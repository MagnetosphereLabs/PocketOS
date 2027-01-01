static void meshRegion(){
 auto& c=scene;auto& v=view();int dx=glide(v.at);
 c.text(11+dx,35,"MeshCore region",Nav,c.fg,170);
 char page[16];snprintf(page,sizeof page,"%u / %u",unsigned(s->choice+1),unsigned(cap914::presetCount()));
 c.text(228,35,page,Mini,c.muted,51,2);
 c.surface(8,49,224,60,12,mix(c.plate,c.accent,2),c.plate,mix(c.plate,c.accent,6));
 int drift=(v.slideAt?glide(v.slideAt):0)/2;
 c.text(120+drift,67,cap914::presetName(s->choice+1),Bold,c.fg,170,1);
 const char* label=cap914::presetFreq(s->choice+1);
 char tuned[32];
 if(customMesh(s->choice+1)){
  unsigned k=meshTune(s->choice+1).khz;
  snprintf(tuned,sizeof tuned,"%u.%03u MHz   Custom",k/1000,k%1000);label=tuned;
 }
 c.text(120+drift,90,label,Nav,c.accent,180,1);
 for(int d:{-1,1}){
  int x=120+d*99;
  c.line(x,79,x-d*5,74,c.accent);c.line(x,79,x-d*5,84,c.accent);
 }
 c.hint("Left/Right = Region   E = Edit   Enter = Use");
}
static void drawMeshEdit(){
 auto& c=scene;auto& v=view();const auto& t=s->edit;
 const char* names[]={"Frequency","Bandwidth","Spreading factor","Coding rate"};
 const char* widths[]={"62.5 kHz","125 kHz","250 kHz","500 kHz"};
 c.text(11,30,"MeshCore",Nav,c.fg,100);
 contacts::fit(228,30,cap914::presetName(s->choice+1),Mini,c.muted,120,2);
 for(int i=0;i<4;i++){
  bool selected=i==s->setting;
  int y=49+i*18;
  if(selected)c.box(7,y-9,226,18,c.accent,7);
  auto ink=selected?c.focus:c.fg;
  c.text(15,y,names[i],Nav,ink,116);
  char val[20];
  if(!i)snprintf(val,sizeof val,"%.7s  MHz",v.input);
  if(i==1)copy(val,sizeof val,widths[t.bw]);
  if(i==2)snprintf(val,sizeof val,"SF%u",unsigned(t.sf));
  if(i==3)snprintf(val,sizeof val,"4/%u",unsigned(t.cr));
  c.text(224,y,val,Nav,selected?ink:c.accent,98,2);
  if(selected&&!i){
   const int x=224-width(val+v.pos,Nav);
   if(v.changed)c.box(x,y-6,1,12,ink);
   else c.box(224-width(val,Nav),y+6,width(v.input,Nav),1,ink);
  }
 }
 c.hint(s->setting?"Left/Right = Set   R = Reset   Enter = Save":"Type 6 digits   R = Reset   Enter = Save");
}
static void meshList(){
 auto& c=scene;auto& v=view();auto& b=s->book;
 int dx=glide(v.at);
 bool dm=b.mode==Direct;
 c.text(10+dx,33,core()?(dm?"MeshCore  /  Direct":"MeshCore"):(dm?"Meshtastic / Direct":"Meshtastic"),Nav,c.accent,134);
 const unsigned texts=badge(Messages);
 if(texts&&!quietMode()){
  char pending[20];snprintf(pending,sizeof pending,"W = Wi-Fi (%u)",std::min(999u,texts));
  c.keys(230,33,pending,c.fg,c.accent,90,2);
 }else if(dm)c.keys(230,33,core()?"A = Advertise":"A = Discover",c.fg,c.muted,90,2);
 else if(core()&&customMesh(b.preset)){
  char label[20];unsigned k=meshTune(b.preset).khz;
  snprintf(label,sizeof label,"%u.%03u MHz",k/1000,k%1000);
  c.text(230,33,label,Mini,c.muted,105,2);
 }else c.text(230,33,core()?cap914::presetName(b.preset):cap914::regionName(b.preset),Mini,c.muted,105,2);
 if(!total()){
  waves(120+dx,61,busy());
  center(89,core()?(s->tx?"Sending advert":"Exchange adverts"):busy()?"Discovering nodes":"Discover nodes",Nav,c.fg);
  center(105,core()?"Send yours, then receive theirs":"Share your name and public key",Mini,c.muted);
 }else{
  int first=std::min(int(s->selected),std::max(0,total()-2));
  for(int i=first;i<std::min(total(),first+2);i++){
   int y=61+(i-first)*35;
   bool chosen=i==s->selected;
   int slide=chosen&&v.listMotion?glide(v.listAt)/2:0;
   auto& m=b.info[offset()+i];
   const char* title=peerName(i);
   const char* detail=s->tx==offset()+i+1?"Sending...":m.draft?"Draft":m.next?m.preview:
     dm?"Open direct chat":i?(b.channel[i].len?"Shared channel":"Hashtag channel"):"Public channel";
   char when[18];clockText(when,m.at);
   if(!dm&&!core()&&b.topics>1&&i==b.primary)strcpy(when,"Primary");
   stamp(dx/2+slide,y,title,detail,when,chosen?15:0,m.unread);
  }
  if(total()>2){
   int h=60*2/total();
   c.box(234,48,2,60,c.plate,1);
   c.box(234,48+(60-h)*s->selected/(total()-1),2,h,c.accent,1);
  }
 }
 if(dm)c.hint(total()?"I Keys   Del Forget   Tab List   W Wi-Fi":core()?"Enter Advertise  Tab List  W Wi-Fi":"Enter Discover  Tab List  W Wi-Fi");
 else if(s->selected)c.hint("N Join  Del Leave  Tab DM  W Wi-Fi");
 else c.hint(core()?"N Join  P Name  R Region  Tab DM  W Wi-Fi":"N Join  P Name  R Radio  Tab DM  W Wi-Fi");
}
static void drawPicker(){
 auto& c=scene;auto& v=view();int dx=glide(v.at);
 c.text(12+dx,29,"Choose a network",Nav,c.fg,215);
 const int selected=(v.option+1)%3;
 c.box(7,40+selected*25,226,23,c.accent,8);
 for(int i=0;i<3;i++){
  const int mode=(i+2)%3;
  const bool chosen=i==selected,radio=mode!=2;
  const auto ink=chosen?c.focus:c.fg;
  const int y=51+i*25;
  if(radio){
   c.line(18,y+4,25,y-5,ink);c.line(25,y-5,32,y+4,ink);
   if(!mode)c.line(18,y+4,32,y+4,ink);
   c.dot(18,y+4,2,ink);c.dot(25,y-5,2,ink);c.dot(32,y+4,2,ink);
  }else{
   c.arc(25,y+5,10,2,312,96,ink);c.arc(25,y+5,6,2,315,90,ink);c.dot(25,y+4,2,ink);
  }
  c.text(42+(chosen?dx/2:0),y,radio?(mode?"Meshtastic":"MeshCore"):"PocketOS",Bold,ink,111);
  const unsigned count=radio?unreadFor(mode):badge(Messages);
  const bool tuned=radio&&s&&int(s->tasticMode)==mode;
  const char* label=!radio?"Wi-Fi":tuned&&backgroundPaused()?"Paused":"LoRa";
  char state[20];
  if(count)snprintf(state,sizeof state,"%s (%u)",label,std::min(999u,count));
  c.text(211,y,count?state:label,Mini,chosen?ink:(count||tuned?c.accent:c.muted),73,2);
  if(chosen){c.line(218,y-4,222,y,ink);c.line(218,y+4,222,y,ink);}
 }
 c.hint("Enter = Open    Esc = Back");
}
static void identityView(){
 auto& c=scene;bool peer=s->panel==IdentityCard&&s->book.mode==Direct&&total();
 char label[26],mine[18],other[18];mine[0]=other[0]=0;
 if(core()){
  auto& m=s->mesh->contacts;
  auto shortKey=[](const uint8_t* key,char* buf){
   uint8_t hash[32]{};
   if(mesh914::sha(key,32,hash))for(int i=0;i<8;i++)snprintf(buf+i*2,3,"%02X",unsigned(hash[i]));
  };
  shortKey(m.publicKey(Nodes),mine);if(peer)shortKey(m.publicKey(s->selected),other);
 }else{
  tastic::fingerprint(s->link->radio.owner(),mine);
  if(peer)tastic::fingerprint(s->link->dir.node[s->selected],other);
 }
 if(peer)snprintf(label,sizeof label,"ID %08X",unsigned(s->book.node[s->selected]));
 else if(!core())snprintf(label,sizeof label,"!%08x",unsigned(s->link->dir.me.id));
 else strcpy(label,"My radio");
 contacts::fit(10,33,peer?peerName(s->selected):s->book.name,Nav,c.fg,129);
 c.text(230,33,label,Mini,c.muted,98,2);
 c.surface(8,46,224,62,12,mix(c.plate,c.accent,2),c.plate,mix(c.plate,c.accent,6));
 if(peer){
  c.text(18,62,"Theirs",Mini,c.muted,46);
  c.text(219,62,*other?other:"Key needed",Nav,c.accent,150,2);
  c.text(18,87,"Yours",Mini,c.muted,46);
  c.text(219,87,mine,Nav,c.fg,150,2);
 }else{
  center(63,"Your key fingerprint",Mini,c.muted);center(87,mine,Nav,c.accent);
 }
 c.hint(peer?"Compare both codes in person   Esc = Back":"Esc = Back");
}
static void tasticView(){
 auto& c=scene;auto& v=view();auto& b=s->book;int dx=glide(v.at);
 auto choice=s->choice;char detail[64]{},value[40]{};
 if(s->panel==Settings){
  const char* items[]={"Region","Preset","Frequency slot","Primary","My node"};
  for(int i=0;i<5;i++){
   int y=32+18*i;bool on=i==choice;
   if(on)c.box(7,y-9,226,18,c.accent,7);
   if(!i)copy(detail,sizeof detail,cap914::regionName(band()));
   if(i==1)copy(detail,sizeof detail,cap914::modemName(b.modem));
   if(i==2)snprintf(detail,sizeof detail,b.slot?"%u":"Auto  %u",unsigned(tunedSlot()));
   if(i==3)copy(detail,sizeof detail,b.label[b.primary]);
   if(i==4)snprintf(detail,sizeof detail,"!%08x",unsigned(s->link->dir.me.id));
   c.text(15+(on?dx/2:0),y,items[i],Nav,on?c.focus:c.fg,109);
   contacts::fit(225,y,detail,Mini,on?c.focus:c.muted,100,2);
  }
  c.hint("Enter = Select   Esc = Back");return;
 }
 if(s->panel==ChannelName||s->panel==ChannelKey){
  bool key=s->panel==ChannelKey;
  c.text(12+dx,35,key?"Channel key":"Join a channel",Bold,c.fg,212);
  char mask[45]{};int n=std::min(44,int(strlen(v.input)));
  if(key){memset(mask,'*',n);snprintf(detail,sizeof detail,core()?"%d typed   24 Base64 or 32 hex":"Base64    %d of 24 or 44 characters",n);}
  contacts::fieldLine(67,key?mask:v.input,key?"Enter shared key":"Name",true,v.pos);
  center(100,key?detail:"Match the name and case exactly",Mini,c.muted);
  c.hint(core()?"Enter = Join   Esc = Cancel":"Enter = Next   Esc = Cancel");return;
 }
 const char* title=nullptr;const char* main=value;
 const char* hint="Left/Right = Choose    Enter = Use";
 switch(s->panel){
 case Region:{
  title="Meshtastic region";main=cap914::regionName(choice+1);
  auto m=cap914::defaultModem(choice+1);
  snprintf(detail,sizeof detail,"%s    Slot %u",cap914::modemName(m),unsigned(cap914::autoSlot(choice+1,m,nullptr)));break;
 }
 case Modem:title="Radio preset";main=cap914::modemName(choice);
  copy(detail,sizeof detail,"Match your other radios");hint="Left/Right = Choose   Enter = Next";break;
 case Slot:{
  title="Frequency slot";auto m=s->pendingModem?s->pendingModem:b.modem;
  auto slot=choice?choice:cap914::autoSlot(band(),m,b.primary?b.label[b.primary]:nullptr);
  snprintf(value,sizeof value,choice?"Slot %u":"Auto   %u",unsigned(slot));
  auto k=cap914::freqHz(band(),m,slot)/100;
  snprintf(detail,sizeof detail,"%s    %u.%04u MHz",cap914::modemName(m),unsigned(k/10000),unsigned(k%10000));
  hint="Left/Right  1    Up/Down  10    Enter = Set";break;
 }
 case ChannelType:title="Channel security";main=choice?"AES-CCM":"Standard";
  copy(detail,sizeof detail,choice?"Use if peers enable AEAD":"Standard Meshtastic channel");
  hint="Left/Right = Choose    Enter = Join";break;
 case UseChannel:{
  title="Primary channel";main=b.label[choice];
  auto next=b.slot?b.slot:cap914::autoSlot(band(),b.modem,main);
  if(next)snprintf(detail,sizeof detail,"All channels on slot %u",unsigned(next));
  else copy(detail,sizeof detail,"Choose a manual slot first");
  break;
 }
 default:return;
 }
 c.text(11+dx,34,title,Nav,c.fg,220);
 c.surface(8,48,224,61,12,mix(c.plate,c.accent,2),c.plate,mix(c.plate,c.accent,6));
 contacts::fit(120+glide(v.slideAt)/2,66,main,Bold,c.fg,177,1);
 center(90,detail,Mini,c.accent);
 for(int d:{-1,1}){
  int x=120+d*99;c.line(x,78,x-d*5,73,c.accent);c.line(x,78,x-d*5,83,c.accent);
 }
 c.hint(hint);
}
