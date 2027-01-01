static unsigned channelIndex(unsigned i){
 auto p=s->book.primary;
 return !i?p:i==p?0:i;
}
static bool readChannel(unsigned index,tastic::Channel& c,const char* preset=nullptr){
 auto& b=s->book;
 if(!index)return tastic::channel(c,preset?preset:b.label[0]);
 auto& key=b.channel[index];
 copy(c.name,sizeof c.name,b.label[index]);memcpy(c.key,key.key,sizeof c.key);
 c.len=key.len;c.aead=key.aead;
 return true;
}
static bool channelsDistinct(const char* preset=nullptr){
 auto& b=s->book;uint8_t hashes[Topics];
 for(unsigned i=0;i<b.topics;i++){
  tastic::Channel c{};
  if(!readChannel(i,c,preset))return false;
  hashes[i]=tastic::selector(c);erase(&c,sizeof c);
  for(unsigned j=0;j<i;j++){
   auto& x=b.channel[i];auto& y=b.channel[j];
   if(!strcmp(b.label[i],j?b.label[j]:preset?preset:b.label[0])||hashes[i]==hashes[j]||
      (j&&x.len==y.len&&!memcmp(x.key,y.key,x.len)))return false;
  }
 }
 return true;
}
static constexpr char DirectoryFile[]="tastic01-nodes";
static uint16_t tunedSlot(){
 auto& b=s->book;
 return b.slot?b.slot:cap914::autoSlot(b.preset,b.modem,b.label[b.primary]);
}
static int nodeIndex(uint32_t id){
 auto& d=s->link->dir;
 for(unsigned i=0;i<d.count;i++)if(d.node[i].id==id)return i;
 return -1;
}
static bool findNode(uint32_t id,tastic::Node& result){
 int i=nodeIndex(id);
 if(i<0)return false;
 result=s->link->dir.node[i];return true;
}
static bool syncDirectory(){
 auto& b=s->book;auto& d=s->link->dir;bool altered=false;
 for(unsigned i=0;i<Nodes;i++){
  uint32_t id=i<d.count?d.node[i].id:0;
  if(b.node[i]==id)continue;
  altered=true;
  if(id)for(unsigned j=i+1;j<Nodes;j++)if(b.node[j]==id){
   std::swap(b.node[j],b.node[i]);
   std::swap(b.recent[Topics+j],b.recent[Topics+i]);
   std::swap(b.info[Topics+j],b.info[Topics+i]);break;
  }
  if(id!=b.node[i]){
   b.node[i]=id;resetSlot(b.info[Topics+i]);erase(b.recent[Topics+i],sizeof b.recent[0]);
  }
 }
 return !altered||saveBook();
}
static bool storeDirectory(){
 auto& d=s->link->dir;
 if(!vault50::writeFile(DirectoryFile,&d,sizeof d)||!syncDirectory()){
  fault("Check radio storage");return false;
 }
 return true;
}
static bool learnNode(const tastic::Node& n){
 auto& d=s->link->dir;int i=nodeIndex(n.id);
 if(!n.id||n.id==d.me.id||!n.name[0]||n.name[sizeof n.name-1])return false;
 if(i<0){
  if(d.count==Nodes){fullWarning();return false;}
  i=d.count++;
 }else{
  auto& before=d.node[i];
  if(tastic::hasKey(before)&&memcmp(before.key,n.key,32))return false;
  if(!strcmp(n.name,before.name)&&!memcmp(before.key,n.key,32))return true;
 }
 d.node[i]=n;
 if(!storeDirectory())return false;
 if(foreground()){view().n=total();dirty=true;}
 return true;
}
static bool onText(uint32_t from,bool direct,const char* body,uint32_t packet){
 const int peer=nodeIndex(from);
 if(direct&&peer<0)return false;
 auto& b=s->book;unsigned i=direct?FirstNode+peer:channelIndex(s->link->radio.receivedChannel());
 uint64_t tag=(uint64_t(from)<<32)|packet;
 for(auto sig:b.recent[i])if(sig==tag)return true;
 char line[284];
 if(!direct){
  if(peer<0)snprintf(line,sizeof line,"!%08x: %s",unsigned(from),body);
  else snprintf(line,sizeof line,"%s: %s",s->link->dir.node[peer].name,body);
  body=line;
 }
 if(!append(i,body,packet,false,0,tag))return false;
 receivedMesh(i);return true;
}
static void onStatus(uint32_t to,uint32_t packet,tastic::Status status){
 int peer=nodeIndex(to);
 if(peer<0&&to!=tastic::Broadcast)return;
 unsigned i=to==tastic::Broadcast?channelIndex(s->link->radio.receivedChannel()):FirstNode+peer;
 if(s->tx==i+1&&s->outgoing==packet)s->tx=0;
 if(status!=tastic::Status::Failed)receipt(i,packet,status==tastic::Status::Delivered);
 else toast("Delivery unconfirmed");
 dirty=true;
}
static bool restartTastic(){
 auto& b=s->book;auto& t=*s->link;
 tastic::Channel c{};t.publicOK=false;
 bool ok=readChannel(b.primary,c)&&t.radio.begin(t.dir.me,c,b.name,findNode,learnNode,onText,onStatus);
 for(unsigned i=1;ok&&i<b.topics;i++)
  ok=readChannel(channelIndex(i),c)&&t.radio.secondary(i,c);
 erase(&c,sizeof c);
 if(!ok){fault("Check Meshtastic identity");return false;}
 return true;
}
static bool bindTastic(){
 s->link=new(std::nothrow) TLink;
 if(!s->link){native04::pressure(8192);fault("Radio memory busy");return false;}
 auto& d=s->link->dir;
 if(vault50::exists(DirectoryFile)){
  if(!vault50::readFile(DirectoryFile,&d,sizeof d)||d.count>Nodes){fault("Check node storage");return false;}
  for(unsigned i=0;i<d.count;i++){
   auto& n=d.node[i];
   if(!n.id||!n.name[0]||n.name[sizeof n.name-1]||nodeIndex(n.id)!=int(i)){
    fault("Check node storage");return false;
   }
  }
  if(!syncDirectory()){fault("Check radio storage");return false;}
 }else{
  if(!tastic::create(d.me)){fault("Cannot create node");return false;}
  if(!storeDirectory())return false;
 }
 return restartTastic();
}
static void announce(){
 if(!s->link->radio.advertise(now,tastic::Broadcast,true))toast("Discovery already queued");
 else toast("Discovering nearby nodes");
}
static void requestKey(){
 bool queued=s->link->radio.advertise(now,s->book.node[s->selected],true);
 toast(queued?"Key requested. Try again later":"Could not queue key request");
}
static void postTastic(){
 auto& b=s->book;auto& t=*s->link;auto& v=view();
 if(s->tx){toast("Finishing the last send");return;}
 const bool dm=b.mode==Direct;
 if(dm&&!tastic::hasKey(t.dir.node[s->selected])){
  requestKey();return;
 }
 if(t.radio.busy()){toast("Waiting for receipts");return;}
 const auto destination=dm?b.node[s->selected]:tastic::Broadcast;
 auto packet=dm?t.radio.send(destination,v.input,now):t.radio.sendChannel(channelIndex(s->selected),v.input,now);
 if(!packet){toast("Could not queue message");return;}
 const unsigned i=current();s->seq=b.info[i].next;
 if(!append(i,v.input,packet,true)){t.radio.drop(packet);return;}
 s->tx=i+1;s->outgoing=packet;
 if(!dm&&!s->selected)t.publicOK=true;
 erase(v.input,sizeof v.input);v.pos=v.scroll=0;v.changed=false;focus(true);
}
static void tickTastic(){
 auto& t=*s->link;
 if(t.inFlight){
  int status=cap914::txStatus();
  if(!status)return;
  t.inFlight=false;
  if(status>0)t.radio.sent(now);else t.radio.failed(now);
  dirty=true;
 }
 uint8_t packet[255];
 unsigned n=cap914::receive(packet,sizeof packet);
 if(n&&n<=sizeof packet)t.radio.receive(packet,n,now);
 if(!s->powered||!t.radio.hasPending())return;
 unsigned len=t.radio.prepare(packet,now);
 if(len&&cap914::ready()&&cap914::send(packet,len))t.inFlight=true;
}
static bool retune(){
 if(!saveBook()){fault("Cannot save radio setup");return false;}
 stop();
 if(s->link&&!restartTastic())return false;
 return start();
}
static void radioSettings(){
 s->pendingModem=0;s->choice=s->setting;route(Settings);
}
static void setRegion(uint8_t r){
 auto& b=s->book;
 if(r==band()){radioSettings();return;}
 if(busy()){toast("Finish sending first");return;}
 bool first=!band();
 uint8_t modem=cap914::defaultModem(r);
 if(!cap914::autoSlot(r,modem,b.primary?b.label[b.primary]:nullptr)){
  toast("Select default channel first");return;
 }
 if(!channelsDistinct(cap914::modemName(modem))){toast("Channel conflict. Check groups");return;}
 b.preset=r;b.modem=modem;b.slot=0;
 copy(b.label[0],sizeof b.label[0],cap914::modemName(b.modem));
 if(retune()){
  if(first)route(People);else radioSettings();
 }
}
static void changePrimary(unsigned i){
 if(busy()){toast("Finish sending first");return;}
 auto& b=s->book;auto old=b.primary;b.primary=i;
 if(!tunedSlot()){b.primary=old;toast("Set a slot in Radio first");return;}
 b.mode=Channels;
 if(old!=i&&!retune())return;
 s->selected=i;route(People);
}
static void forgetTastic(){
 auto& b=s->book;auto& d=s->link->dir;unsigned i=s->selected;
 if(b.mode==Direct){
  d.node[i]=d.node[--d.count];d.node[d.count]={};
  if(!storeDirectory())return;
 }else if(i&&i<b.topics){
  bool active=b.primary==i;
  if(active){
   b.primary=0;
   if(!tunedSlot()){b.primary=i;toast("Set a slot in Radio first");return;}
  }
  unsigned last=--b.topics;
  if(i!=last){
   if(last==b.primary)b.primary=i;
   std::swap(b.channel[i],b.channel[last]);std::swap(b.label[i],b.label[last]);
   std::swap(b.info[i],b.info[last]);std::swap(b.recent[i],b.recent[last]);
  }
  resetSlot(b.info[last]);erase(&b.channel[last],sizeof b.channel[0]);
  erase(b.label[last],sizeof b.label[0]);erase(b.recent[last],sizeof b.recent[0]);
  if(!retune())return;
 }
 root->postPage=-1;s->selected=b.mode==Channels?b.primary:0;route(People);
}
static void tasticKey(int k,int step,bool enter){
 auto& b=s->book;auto& v=view();auto& choice=s->choice;
 if(enter&&busy()&&s->panel!=Settings){toast("Finish sending first");return;}
 switch(s->panel){
 case Settings:
  if(step)choice=(choice+step+5)%5;
  else if(enter){
   s->setting=choice;
   if(choice==0){choice=band()-1;route(Region);}
   else if(choice==1){choice=b.modem;route(Modem);}
   else if(choice==2){choice=b.slot;route(Slot);}
   else if(choice==3){
    if(b.topics==1){toast("N joins another channel");return;}
    choice=b.primary;route(UseChannel);
   }else route(OwnCard);
  }
  break;
 case Modem:
  if(step){
   int n=cap914::modemCount();
   do{choice=1+(choice-1+step+n)%n;}while(!cap914::slots(band(),choice));
  }else if(enter){
   if(choice==b.modem){radioSettings();return;}
   s->pendingModem=choice;choice=0;
   if(!cap914::autoSlot(band(),s->pendingModem,b.primary?b.label[b.primary]:nullptr)){
    choice=1;route(Slot);return;
   }
   route(Slot);return;
  }
  break;
 case Slot:{
  uint8_t modem=s->pendingModem?s->pendingModem:b.modem;
  const int n=cap914::slots(band(),modem);
  bool automatic=cap914::autoSlot(band(),modem,b.primary?b.label[b.primary]:nullptr);
  const int first=automatic?0:1;
  if(step){
   int stride=k==UP||k==DOWN?10:1;
   choice=first+(choice-first+step*stride+10*(n+1-first))%(n+1-first);
  }else if(enter){
   if(!channelsDistinct(cap914::modemName(modem))){toast("Channel conflict. Check groups");return;}
   b.modem=modem;b.slot=choice;copy(b.label[0],sizeof b.label[0],cap914::modemName(modem));
   if(retune())radioSettings();
  }
  break;
 }
 case ChannelName:
  if(!enter){typeKey(v,k,11);return;}
  if(!v.input[0]||v.input[0]==' '||v.input[strlen(v.input)-1]==' '){toast("Enter the exact channel name");return;}
  for(unsigned i=0;i<b.topics;i++)if(!strcmp(v.input,b.label[i])){toast("Channel already saved");return;}
  copy(s->channel,sizeof s->channel,v.input);route(ChannelKey);break;
 case ChannelKey:{
  if(!enter){typeKey(v,k,core()?32:44);return;}
  if(core()){joinKeyedGroup();return;}
  tastic::Channel c{};
  if(!tastic::channel(c,s->channel,v.input)){toast("Use a 16 or 32 byte Base64 key");return;}
  s->pending.len=c.len;memcpy(s->pending.key,c.key,32);erase(&c,sizeof c);
  choice=0;route(ChannelType);break;
 }
 case ChannelType:
  if(step)choice^=1;
  else if(enter){
   unsigned i=b.topics++;s->pending.aead=choice;b.channel[i]=s->pending;
   erase(&s->pending,sizeof s->pending);copy(b.label[i],sizeof b.label[i],s->channel);
   if(!channelsDistinct()){
    --b.topics;erase(&b.channel[i],sizeof b.channel[i]);erase(b.label[i],sizeof b.label[i]);
    route(People);toast("Channel conflict. Use another key");return;
   }
   if(retune())thread(i);
  }
  break;
 case UseChannel:if(step)choice=(choice+step+b.topics)%b.topics;else if(enter)changePrimary(choice);break;
 default:break;
 }
 if(step)v.slideAt=now;
}
