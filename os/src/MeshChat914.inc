static void resetSlot(Summary& m){
 const auto slot=m.slot;m={};m.slot=slot;
}
static bool syncNodes(){
 auto& b=s->book;auto& contacts=s->mesh->contacts;
 if(contacts.count()>Nodes)return false;
 bool changed=false;
 for(unsigned i=0;i<Nodes;i++){
  auto id=i<contacts.count()?contacts.id(i):0u;
  if(id==b.node[i])continue;

  if(id)for(unsigned k=i+1;k<Nodes;k++)if(b.node[k]==id){
   std::swap(b.node[i],b.node[k]);std::swap(b.recent[Topics+i],b.recent[Topics+k]);
   std::swap(b.info[FirstNode+i],b.info[FirstNode+k]);break;
  }
  if(id!=b.node[i]){resetSlot(b.info[FirstNode+i]);memset(b.recent[Topics+i],0,sizeof b.recent[0]);b.node[i]=id;}
  changed=true;
 }
 return !changed||saveBook();
}
static bool openTopics(){
 auto& b=s->book;
 for(unsigned i=0;i<b.topics;i++){
  auto& channel=s->mesh->group[i];
  if(b.channel[i].len?!channel.openShared(b.channel[i].key):!channel.open(b.label[i]))return false;
  for(unsigned j=0;j<i;j++)if(channel.sameKey(s->mesh->group[j]))return false;
  for(auto sig:b.recent[i])channel.remember(sig);
 }
 return true;
}
static bool bindMesh(){
 s->mesh=new(std::nothrow) Mesh;
 if(!s->mesh){native04::pressure(8192);fault("Radio memory busy");return false;}
 if(!openTopics()||!s->mesh->contacts.begin(s->book.name)||!syncNodes()){
  fault("Check MeshCore storage");return false;
 }
 return true;
}
static void cycleMode(){
 auto& b=s->book;
 b.mode=b.mode==Direct?Channels:Direct;
 s->selected=b.mode==Channels?b.primary:0;
 route(People);
}
static unsigned limitMesh(){
 return s->book.mode==Channels?s->mesh->group[s->selected].limit(s->book.name):
  s->mesh->contacts.limit(s->selected);
}
static bool distinctGroup(unsigned i){
 auto& g=s->mesh->group[i];
 for(unsigned j=0;j<i;j++)if(g.sameKey(s->mesh->group[j])){
  g={};toast("Channel key already in use");return false;
 }
 return true;
}
static void joinKeyedGroup(){
 auto& v=view();auto& b=s->book;unsigned i=b.topics;
 if(i>=Topics){toast("Leave a channel first");return;}
 auto& g=s->mesh->group[i];
 uint8_t key[16]{};
 bool ok=false;
 if(strlen(v.input)==32){
  ok=true;
  for(unsigned k=0;k<32;k++){
   char a=v.input[k];
   int h=a>='0'&&a<='9'?a-'0':a>='A'&&a<='F'?a-'A'+10:a>='a'&&a<='f'?a-'a'+10:-1;
   if(h<0){ok=false;break;}
   key[k/2]=uint8_t(key[k/2]*16+h);
  }
 }else if(strlen(v.input)==24){
  size_t count=0;
  ok=mbedtls_base64_decode(key,16,&count,(const uint8_t*)v.input,24)==0&&count==16;
 }
 if(!ok||!g.openShared(key)){erase(key,16);toast("Use the group key from its owner");return;}
 if(!distinctGroup(i)){erase(key,16);return;}
 b.channel[i].len=16;memcpy(b.channel[i].key,key,16);erase(key,16);
 copy(b.label[i],sizeof b.label[i],s->channel);b.topics++;
 if(!saveBook()){--b.topics;b.channel[i]={};b.label[i][0]=0;g={};return;}
 thread(i);
}
static void joinTopic(){
 auto& b=s->book;auto& v=view();
 contacts::trim(v.input);v.pos=strlen(v.input);
 if(b.topics>=Topics){toast("Leave a channel first");return;}
 if(!v.pos){toast("Enter the group name");return;}
 if(v.input[0]!='#'){
  for(unsigned i=0;i<b.topics;i++)if(!strcmp(v.input,b.label[i])){toast("Channel already saved");return;}
  copy(s->channel,sizeof s->channel,v.input);route(ChannelKey);return;
 }
 for(auto* a=v.input;*a;a++)if(*a>='A'&&*a<='Z')*a+=32;
 for(unsigned i=0;i<b.topics;i++)if(!strcmp(v.input,b.label[i])){thread(i);return;}
 auto i=b.topics;
 if(!s->mesh->group[i].open(v.input)){toast("Use a hashtag without spaces");return;}
 if(!distinctGroup(i))return;
 copy(b.label[i],sizeof b.label[i],v.input);b.topics++;
 if(!saveBook()){b.topics--;b.label[i][0]=0;return;}
 thread(i);
}
static void forgetMesh(){
 auto& b=s->book;unsigned i=s->selected;
 if(b.mode==Direct){
  if(!s->mesh->contacts.remove(i)||!syncNodes()){
   fault("Check contact storage");return;
  }
 }else if(b.mode==Channels&&i&&i<b.topics){
  unsigned end=--b.topics;
  if(i!=end){
   std::swap(b.info[FirstTopic+i],b.info[FirstTopic+end]);
   std::swap(b.channel[i],b.channel[end]);
   std::swap(b.label[i],b.label[end]);std::swap(b.recent[i],b.recent[end]);
  }
  resetSlot(b.info[FirstTopic+end]);b.channel[end]={};s->mesh->group[end]={};
  memset(b.label[end],0,sizeof b.label[end]);memset(b.recent[end],0,sizeof b.recent[end]);
  if(!saveBook()||!openTopics()){fault("Check channel storage");return;}
 }
 root->postPage=-1;s->selected=0;route(People);
}
static uint32_t timestamp(){
 uint32_t t=utc();
 if(!wall::valid(t))return 0;

 if(t<=s->book.lastSent&&s->book.lastSent-t<120)t=s->book.lastSent+1;
 return t;
}
static void advertise(){
 if(s->tx){toast("Radio is sending");return;}
 if(!timestamp()){route(SetRadioTime);return;}
 auto& m=*s->mesh;
 unsigned bytes=m.contacts.advertise(m.packet);
 if(!bytes||bytes>sizeof m.packet){toast("Cannot start advert");return;}
 m.queued=bytes;m.deadline=now+cap914::holdMs()+45000;m.advert=true;s->tx=UINT32_MAX;
 dirty=true;
}
static void postMesh(){
 auto& b=s->book;auto& m=*s->mesh;auto& v=view();
 dirty=true;
 if(s->tx){toast("Radio is sending");return;}
 uint32_t t=timestamp();
 if(!t){if(draft())route(SetRadioTime);return;}
 if(strlen(v.input)>limitMesh()){toast("Shorten the message");return;}
 const bool group=b.mode==Channels;
 const auto bytes=group?m.group[s->selected].send(m.packet,b.name,v.input,t):
                        m.contacts.send(s->selected,v.input,t,m.packet);
 if(!bytes||bytes>sizeof m.packet){toast("Check the message and name");return;}
 auto previous=b.lastSent;b.lastSent=t;
 const unsigned i=current();s->seq=b.info[i].next;
 if(!append(i,v.input,t,true,t,group?m.group[s->selected].signature():0)){
  b.lastSent=previous;
  if(group)openTopics();else m.contacts.cancel(m.contacts.id(s->selected),t);
  return;
 }
 if(group&&!s->selected)m.publicOK=true;
 s->tx=i+1;m.queued=bytes;m.deadline=now+cap914::holdMs()+45000;
 memset(v.input,0,sizeof v.input);v.pos=v.scroll=0;v.changed=false;focus(true);
}
static void finishMesh(bool success){
 auto& m=*s->mesh;
 if(m.advert)toast(success?"Advert sent":"Advert not confirmed");
 else if(s->tx&&s->tx<=Total){
  auto& info=s->book.info[s->tx-1];
  if(success&&info.next-s->seq<=Keep){
   info.sent|=1u<<(s->seq%Slots);saveBook();
  }else if(!success)toast("Transmission unconfirmed");
 }
 s->tx=0;m.queued=0;m.inFlight=m.advert=false;dirty=true;

}
static void receivedMesh(unsigned i){
 auto& v=view();

 if((blank||access50::locked()||s->panel!=Thread||unsigned(current())!=i)&&
    !audio::alarming()&&!planner::ringing()&&!quietMode()&&(!root->chirpAt||now-root->chirpAt>2500)){
  adaptive912::beforeOutput();
  root->cue.request(root->pinned?info().chirp:0);root->chirpAt=now;
 }
 if((s->panel==Thread||s->panel==Publish)&&unsigned(current())==i){
  if(v.scroll||v.wrap)v.scroll++;
  focus();
 }else if(!blank&&!access50::locked()&&s->book.info[i].unread==1&&s->panel!=Publish){
  if(i>=FirstNode&&s->book.mode!=Direct)toast("New direct message");
  if(i<FirstNode&&s->book.mode!=Channels)toast("New channel message");
 }
 dirty=true;
}
static void readMesh(const uint8_t* bytes,unsigned n){
 auto& b=s->book;auto& m=*s->mesh;
 mesh914::Frame frame;
 if(!mesh914::parse(bytes,n,frame))return;
 if(frame.type==5){
  mesh914::Message message{};
  for(unsigned i=0;i<b.topics;i++)if(m.group[i].receive(bytes,n,message)){
   char body[212];snprintf(body,sizeof body,"%s: %s",message.name,message.text);
   auto stamp=wall::valid(message.stamp)?message.stamp:utc();
   if(append(FirstTopic+i,body,message.hops,false,stamp,message.signature))receivedMesh(FirstTopic+i);
   else openTopics();
   return;
  }
  return;
 }
 mesh914::DirectMessage post{};
 auto count=m.contacts.count();
 if(m.contacts.receive(bytes,n,post)){
  bool ok=false;
  for(unsigned i=0;i<m.contacts.count();i++)if(m.contacts.id(i)==post.id){
   for(auto sig:b.recent[Topics+i])if(sig&&sig==post.signature){ok=true;break;}
   if(ok)break;
   ok=append(FirstNode+i,post.text,0,false,wall::valid(post.stamp)?post.stamp:utc(),post.signature);
   if(ok)receivedMesh(FirstNode+i);
   break;
  }
  m.contacts.accept(ok);
 }
 if(frame.type==4&&count==Nodes)fullWarning();
 if(m.contacts.count()!=count){
  if(!syncNodes()){fault("Check contact storage");return;}
  view().n=total();dirty=true;
  if(s->panel==People&&b.mode==Channels)toast("MeshCore contact added");
 }
 uint32_t when=0;
 if(auto id=m.contacts.delivered(&when)){
  for(unsigned i=0;i<m.contacts.count();i++)if(m.contacts.id(i)==id){
   receipt(FirstNode+i,when,true);break;
  }
 }
}
static bool sendFrame(uint8_t* packet,unsigned size){

 if(size>=2&&(packet[0]&3)==1&&!(packet[1]&63))
  packet[1]=uint8_t((cap914::meshPathWidth(band())-1)<<6);
 return cap914::send(packet,size);
}
static void tickMesh(){
 auto& m=*s->mesh;
 uint8_t packet[255];
 unsigned n=cap914::receive(packet,sizeof packet);
 if(n&&n<=sizeof packet)readMesh(packet,n);
 if(!s->powered)return;
 if(m.inFlight){
  int status=cap914::txStatus();
  if(status||int32_t(now-m.deadline)>=0)finishMesh(status>0);
 }
 if(m.queued&&int32_t(now-m.deadline)>=0)finishMesh(false);

 if(m.ackFlight){
  int status=cap914::txStatus();
  if(!status)return;
  m.ackFlight=false;
  if(status>0||++m.ackRetries>=2){m.contacts.receiptSent();m.ackRetries=0;}
 }
 bool ready=!m.inFlight&&cap914::ready();
 unsigned bytes=m.contacts.prepareReceipt(packet,now,ready);
 if(ready&&bytes&&bytes<=sizeof packet){
  if(sendFrame(packet,bytes))m.ackFlight=true;
 }
 else if(ready&&m.queued&&sendFrame(m.packet,m.queued)){
  m.deadline=now+cap914::packetMs(m.queued)+5000;m.queued=0;m.inFlight=true;dirty=true;
 }
}
