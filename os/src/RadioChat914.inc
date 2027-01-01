namespace air914 {
constexpr unsigned Blocks=4, Slots=5*Blocks, Keep=Slots-1;
constexpr unsigned Topics=6, Nodes=mesh914::Capacity, FirstTopic=0, FirstNode=Topics, Total=Topics+Nodes;
constexpr uint32_t Version=0x33415250;
enum Mode:uint8_t {Channels,Direct};
struct Summary {
 uint32_t next,delivered,at,sent;
 char preview[32];
 int16_t rssi,snr;
 uint8_t slot,unread,hasLevel,draft;
};

struct OldBook {
 uint32_t version;char name[21];uint8_t region,count,mode,preset,topics,reserved[2];
 uint32_t lastSent,node[6];char label[Topics][32];
 uint64_t recent[12][4];uint32_t retired[8][20];Summary info[20];
};
static_assert(sizeof(OldBook)==2400,"Legacy radio book layout");
struct Book {
 uint32_t version;
 char name[21];
 uint8_t mode,preset,topics,primary,modem;
 uint16_t slot;
 uint32_t lastSent,node[Nodes];
 char label[Topics][32];
 uint64_t recent[Total][4];
 Summary info[Total];
 struct Secret {uint8_t key[32],len;bool aead;} channel[Topics];
};
enum Panel:uint8_t {Pick,Region,People,Name,Thread,Forget,Leave,Fault,Join,Publish,
 SetRadioTime,Settings,Modem,Slot,ChannelName,ChannelKey,ChannelType,IdentityCard,UseChannel,OwnCard,MeshEdit};
struct MeshSettings {
 uint32_t version=1;
 cap914::MeshTune radio[cap914::MeshPresets]{};
};
static_assert(sizeof(MeshSettings)==180,"MeshCore tuning layout");
constexpr char MeshFile[]="radio925-tuning";
struct Mesh {
 mesh914::Channel group[Topics];
 mesh914::Contacts contacts;
 uint8_t packet[255]{};
 uint32_t deadline=0,pausedAt=0;
 unsigned queued=0;
 bool inFlight=false,advert=false,publicOK=false,ackFlight=false;
 uint8_t ackRetries=0,ackHolds=0;
};
struct TLink {
 struct Directory {
  tastic::Identity me;
  tastic::Node node[Nodes];
  uint32_t count;
 } dir{};
 tastic::Session radio;
 bool inFlight=false,publicOK=false;
 ~TLink(){volatile uint8_t *p=(volatile uint8_t*)&dir;for(unsigned i=0;i<sizeof dir;i++)p[i]=0;}
};
struct Session {
 Book book{};
 Mesh *mesh=nullptr;
 TLink *link=nullptr;
 MeshSettings* tuning=nullptr;
 cap914::MeshTune edit{};
 ~Session(){delete link;delete mesh;delete tuning;}
 Panel panel=Pick;
 bool powered=false,paused=false,tasticMode=false,fullWarned=false,clockTextPending=false;
 uint8_t selected=0,setting=0,pendingModem=0;
 uint16_t choice=0;
 uint32_t tx=0,seq=0,outgoing=0,drawAt=0,retryAt=0,lastRecovery=0;
 uint8_t attempts=0;
 char channel[32]{};
 Book::Secret pending{};
 const char* problem=nullptr;
};
static_assert(sizeof(Session)<3100&&sizeof(Mesh)<3100&&sizeof(TLink)<4200,"Bound the active radio session");
static Session *s=nullptr;
static bool core(){return !s->tasticMode;}
static const char* bookFile(){return core()?"radio925-book":"tastic01-book";}
static unsigned offset(){return s->book.mode==Channels?FirstTopic:FirstNode;}
static int current(){return int(offset()+s->selected);}
static unsigned nodeCount(){
 return core()?(s->mesh?s->mesh->contacts.count():0):(s->link?s->link->dir.count:0);
}
static int total(){return s->book.mode==Channels?s->book.topics:nodeCount();}
static const char* peerName(int row){
 if(s->book.mode==Channels)return s->book.label[row];
 return core()?s->mesh->contacts.name(row):s->link->dir.node[row].name;
}
static uint8_t band(){return s->book.preset;}
static bool customMesh(uint8_t id){
 return id&&id<=cap914::MeshPresets&&s->tuning&&s->tuning->radio[id-1].khz;
}
static cap914::MeshTune meshTune(uint8_t id){
 return customMesh(id)?s->tuning->radio[id-1]:cap914::meshPreset(id);
}
static bool readMeshSettings(){
 if(!vault50::exists(MeshFile))return true;
 s->tuning=new(std::nothrow) MeshSettings;
 if(!s->tuning||!vault50::readFile(MeshFile,s->tuning,sizeof(MeshSettings))||s->tuning->version!=1)return false;
 for(uint8_t i=1;i<=cap914::MeshPresets;i++){
  const auto& t=s->tuning->radio[i-1];
  if(t.khz?!cap914::validMesh(i,t):bool(t.sf||t.bw||t.cr||t.reserved))return false;
 }
 return true;
}
bool listening(){return s&&s->powered;}
bool sending(){return s&&s->panel!=Fault&&s->tx;}
static bool visible=false,choosing=false,waiting=false;
static uint8_t lastNetwork=0;
static uint16_t counts[2]{};
static uint32_t pressureAt=0;
bool active(){return visible;}
bool running(){return visible||s;}
bool foreground(){return visible&&!choosing&&s;}
bool backgroundPaused(){return s&&!foreground()&&(!s->powered||s->retryAt);}
static unsigned unreadFor(unsigned mode){
 if(!s||unsigned(s->tasticMode)!=mode)return counts[mode];
 unsigned n=0;
 for(const auto& m:s->book.info)n+=m.unread;
 return n;
}
unsigned unread(){return unreadFor(0)+unreadFor(1);}

bool advertKey(){return foreground()&&s->panel==People&&s->book.mode==Direct;}
bool launch(){
 return cap914::radio()&&!messageTrip.pending&&!socialSearch()&&(!root||root->route==List);
}

static void detected(){
 if(page.p!=Messages||!root||!root->ui||running()||!launch())return;
 auto& v=view();
 if((v.screen==Invite&&!v.busy&&!v.input[0]&&!v.invite[0])||v.screen==List)
  dispatch(Messages,List,0);
}
static void erase(void* p,size_t n){
 auto dst=static_cast<volatile uint8_t*>(p);while(n--)*dst++=0;
}
static bool cleanName(const char* p){
 if(!*p||!memchr(p,0,21))return false;
 for(;*p;p++)if(*p<32||*p>=127)return false;
 return true;
}
static bool valid(const Book& b){
 if(b.version!=Version||!cleanName(b.name)||b.mode>Direct||!b.topics||b.topics>Topics||
    b.primary>=b.topics||b.preset>(core()?cap914::presetCount():cap914::regionCount()))return false;
 if(core()&&(memcmp(b.label[0],"Public",7)||b.primary))return false;
 if(!core()&&(!b.modem||b.modem>cap914::modemCount()))return false;
 uint32_t mask=0;
 for(unsigned i=0;i<b.topics;i++){
  if(!b.label[i][0]||!memchr(b.label[i],0,core()?32:13))return false;
  if(core()){
   if(b.channel[i].len!=(!i||b.label[i][0]=='#'?0:16))return false;
  }else if(i&&b.channel[i].len!=16&&b.channel[i].len!=32)return false;
 }
 for(auto& m:b.info){
  if(m.slot<8||m.slot>=8+Total||m.preview[31]||m.next==UINT32_MAX||(mask&(1u<<(m.slot-8))))return false;
  mask|=1u<<(m.slot-8);
 }
 return true;
}
static bool loadBook(){
 auto& b=s->book;
 if(vault50::exists(bookFile()))return vault50::readFile(bookFile(),&b,sizeof b)&&valid(b);
 b.version=Version;b.topics=1;strcpy(b.label[0],"Public");
 for(unsigned i=0;i<Total;i++)b.info[i].slot=i+8;
 snprintf(b.name,sizeof b.name,"Pocket %04X",unsigned(unique()&0xffff));
 if(core()&&vault50::exists("radio914-book")){
  auto old=new(std::nothrow) OldBook;
  if(!old)return false;
  bool ok=vault50::readFile("radio914-book",old,sizeof *old)&&old->version==0x32415250;
  if(ok){
   memcpy(b.name,old->name,sizeof b.name);b.preset=old->preset;b.lastSent=old->lastSent;
   b.topics=old->topics;memcpy(b.label,old->label,sizeof b.label);memcpy(b.node,old->node,sizeof old->node);
   memcpy(b.recent,old->recent,sizeof old->recent);memcpy(b.info,old->info+8,12*sizeof(Summary));
   ok=valid(b);
  }
  erase(old,sizeof *old);delete old;
  return ok;
 }
 return true;
}
static bool saveBook(){
 if(vault50::writeFile(bookFile(),&s->book,sizeof s->book))return true;
 toast("Cannot save radio data");return false;
}
static void route(Panel p){
 if(!foreground()){s->panel=p;dirty=true;return;}
 auto& v=view();
 if(p==SetRadioTime)s->clockTextPending=s->panel==Thread;
 s->panel=p;v.at=now;v.pos=v.scroll=v.wrap=0;v.changed=false;
 v.listMotion=false;erase(v.input,sizeof v.input);v.n=total();v.row=s->selected;
 dirty=true;
}
static void stop(){
 if(s->powered)cap914::end();
 s->powered=false;s->attempts=0;s->retryAt=0;
}
static void fault(const char* msg){
 stop();s->problem=msg;route(Fault);
}
static bool bindMesh();
static bool bindTastic();
static uint16_t tunedSlot();
static bool powerOn(){
 if(!core())return cap914::beginTastic(band(),s->book.modem,tunedSlot());
 return customMesh(band())?cap914::beginMesh(band(),meshTune(band())):cap914::beginMesh(band());
}
static bool start(){
 if(s->powered)return true;
 if(!band())return false;
 if(s->mesh&&s->mesh->queued&&s->mesh->pausedAt){
  s->mesh->deadline+=now-s->mesh->pausedAt;s->mesh->pausedAt=0;
 }
 if(core()?(!s->mesh&&!bindMesh()):(!s->link&&!bindTastic()))return false;
 if(!powerOn()){
  cap914::end();
  s->attempts=1;s->lastRecovery=now;s->retryAt=(now+250u)|1u;
 }
 s->powered=true;return true;
}
static void file(char (&path)[24],uint8_t slot,unsigned block){
 snprintf(path,sizeof path,core()?"radio914-%u-%u":"tastic01-%u-%u",unsigned(slot),block);
}

static Post* record(int i,uint32_t ord,bool writing=false){
 auto& m=s->book.info[i];
 unsigned block=(ord%Slots)/5;
 if(!root->posts.ready())return nullptr;
 Posts *rows=root->posts.get();
 const int tag=-2-int(m.slot*Blocks+block);
 if(root->postPage!=tag){
  root->postPage=-1;root->postPeer=0;
  char path[24];file(path,m.slot,block);
  if(writing&&ord<Slots&&!(ord%5))memset(rows,0,sizeof *rows);
  else if(!vault50::readFile(path,rows,sizeof *rows))return nullptr;
  root->postPage=tag;
 }
 auto* p=&rows->rows[ord%5];
 if(!writing&&(p->local!=ord||p->body[480]||p->audio||p->own>1))return nullptr;
 return p;
}
static bool append(int i,const char* text,uint32_t seq,bool own,uint32_t at=0,uint64_t signature=0){
 auto& b=s->book;auto& m=b.info[i];
 if(m.next>=UINT32_MAX-1)return false;
 auto* p=record(i,m.next,true);
 if(!p){toast("Radio history unavailable");return false;}
 char path[24];file(path,m.slot,(m.next%Slots)/5);
 *p={};p->local=m.next;p->id=seq;p->own=own;p->at=at?at:utc();
 copy(p->body,sizeof p->body,text);
 if(!vault50::writeFile(path,root->posts.get(),sizeof(Posts))){
  root->postPage=-1;toast("Cannot save conversation");return false;
 }
 auto prev=m;auto& cache=b.recent[i];auto savedHash=cache[m.next%4];
 cache[m.next%4]=signature;
 m.sent&=~(1u<<(m.next%Slots));
 m.delivered&=~(1u<<(m.next%Slots));
 m.next++;m.at=p->at;
 copy(m.preview,sizeof m.preview,text);
 if(!own){
  m.rssi=cap914::rssi();m.snr=cap914::snr();m.hasLevel=1;
  if(!foreground()||blank||access50::locked()||(s->panel!=Thread&&s->panel!=Publish)||i!=current())m.unread=std::min(99,int(m.unread)+1);
 }else m.draft=0;
 if(!saveBook()){m=prev;cache[m.next%4]=savedHash;return false;}
 return true;
}
static bool draft(){
 if(!foreground()||!root->ui)return true;
 auto& v=view();
 if((s->panel!=Thread&&s->panel!=Publish)||!v.changed)return true;
 auto& m=s->book.info[current()];
 if(v.input[0]){
  char path[24];file(path,m.slot,Blocks);
  if(!vault50::writeFile(path,v.input,sizeof v.input)){toast("Cannot save draft");return false;}
 }
 const auto was=m.draft;
 m.draft=v.input[0]?1:0;
 if(m.draft!=was&&!saveBook()){m.draft=was;return false;}
 v.changed=false;return true;
}

static void focus(bool bottom=false){
 auto& v=view();auto& m=s->book.info[current()];
 int n=std::min(Keep,m.next);
 v.slideAt=now;v.selected={};v.above={};v.previous2={};v.ordinal=0;
 dirty=true;
 if(!n)return;
 v.scroll=std::clamp(v.scroll,0,n-1);
 uint32_t mark=m.next-1-v.scroll;
 auto* p=record(current(),mark);
 if(!p){toast("History unavailable");return;}
 v.focus=*p;v.ordinal=mark+1;
 if(bottom)v.wrap=0;
 compose(v.selected,v.focus,v.wrap);
 if(v.wrap<0||v.wrap>std::max(0,int(v.selected.rows)-3)){
  v.wrap=std::max(0,int(v.selected.rows)-3);
  compose(v.selected,v.focus,v.wrap);
 }
 if(v.selected.rows<3&&v.scroll+1<n){
  p=record(current(),mark-1);if(p)compose(v.above,*p);
 }
}
static void thread(int i){
 s->selected=i;route(Thread);auto& m=s->book.info[current()];
 auto& v=view();
 if(m.unread){m.unread=0;saveBook();}
 if(m.draft){
  char path[24];file(path,m.slot,Blocks);
  if(!vault50::readFile(path,v.input,sizeof v.input)||v.input[480]){
   memset(v.input,0,sizeof v.input);toast("Draft unavailable");
  }
  v.pos=strlen(v.input);
 }
 focus(true);
}
static void releaseSession(){
 if(s){
  counts[s->tasticMode]=unreadFor(s->tasticMode);
  stop();erase(&s->book,sizeof s->book);erase(&s->pending,sizeof s->pending);
  delete s;s=nullptr;
 }
 if(root->postPage<-1)discardPosts();
 pressureAt=0;
}
static void picker(int index){
 visible=choosing=true;waiting=false;
 if(s&&(!band()||s->panel==Fault))releaseSession();
 if(root->postPage<-1)discardPosts();
 auto& v=view();erase(&v,sizeof v);v.screen=AirView;v.option=index;v.at=now;
 dirty=true;
}
void open(){picker(lastNetwork);}
bool leaveView(){
 if(!foreground())return !waiting;
 if(!root->ui)return false;
 switch(s->panel){
  case People:case Leave:case Fault:return true;
  case Thread:case Publish:return draft();
  default:return false;
 }
}
void hide(){
 if(s&&(!band()||s->panel==Fault))releaseSession();
 if(s)s->panel=People;
 if(root->postPage<-1)discardPosts();
 visible=choosing=waiting=false;lastNetwork=2;
}
void close(){
 if(visible&&root->ui){draft();erase(&view(),sizeof(View));}
 releaseSession();
 visible=choosing=waiting=false;lastNetwork=0;
}
bool text(){
 return foreground()&&root->ui&&(s->panel==Name||s->panel==Join||s->panel==Thread||
   s->panel==ChannelName||s->panel==ChannelKey||s->panel==SetRadioTime||(s->panel==MeshEdit&&!s->setting));
}

static bool busy();
static void choose(bool retry=false){
 auto& v=view();
 waiting=false;
 if(v.option==2){openSocial();return;}
 if(s&&int(s->tasticMode)==v.option&&s->panel!=Fault){
  lastNetwork=v.option;choosing=false;
  if(s->paused){s->paused=false;if(!start())return;}
  route(People);return;
 }
 if(s&&s->panel!=Fault&&busy()){waiting=true;v.at=now;dirty=true;return;}
 if(s)releaseSession();
 if(!retry&&!native04::prepareRadio(16384,4352)){
  waiting=true;v.at=now;dirty=true;return;
 }
 s=new(std::nothrow) Session;
 if(!s){native04::pressure(sizeof(Session)+4096);toast("Radio memory busy");return;}
 choosing=false;lastNetwork=v.option;
 s->tasticMode=v.option==1;
 if(!loadBook()){fault("Radio data unavailable");return;}
 if(core()&&!readMeshSettings()){fault("Check MeshCore settings");return;}
 if(!band()){
  auto hint=core()?cap914::meshHint():cap914::regionHint();
  s->choice=hint?hint-1:0;
  route(Region);return;
 }
 s->selected=s->book.mode==Channels?s->book.primary:0;
 if(start())route(People);
}
static void receipt(unsigned i,uint32_t id,bool delivered){
 auto& m=s->book.info[i];
 for(unsigned k=0;k<std::min(Keep,m.next);k++){
  auto ord=m.next-1-k;
  auto* p=record(i,ord);
  if(p&&p->own&&p->id==id){
   auto bit=1u<<(ord%Slots);
   if(delivered){
    m.delivered|=bit;m.rssi=cap914::rssi();m.snr=cap914::snr();m.hasLevel=1;
   }else if(m.sent&bit)return;
   m.sent|=bit;saveBook();dirty=true;break;
  }
 }
}
static void fullWarning(){
 if(!s->fullWarned){s->fullWarned=true;toast("List full. Del frees a contact");}
}
static bool busy(){
 return s->tx||(s->mesh&&(s->mesh->contacts.replyPending()||(s->powered&&cap914::txStatus()==0)))||
        (s->link&&(s->link->radio.hasPending()||s->link->inFlight));
}
#include "MeshChat914.inc"
#include "TasticChat.inc"
static void post(){
 if(core())postMesh();else postTastic();
}
static bool needsKey(){
 return !core()&&s->book.mode==Direct&&!tastic::hasKey(s->link->dir.node[s->selected]);
}
static void send(){
 auto& v=view();
 if(needsKey()){requestKey();return;}
 if(!*v.input)return;
 if(!v.input[strspn(v.input," ")]){toast("Type a message first");return;}
 if(s->book.mode==Channels&&!s->selected&&!(core()?s->mesh->publicOK:s->link->publicOK)){
  s->panel=Publish;v.at=now;dirty=true;return;
 }
 post();
}

static void recover(){
 if(!s->retryAt){
  if(s->attempts&&now-s->lastRecovery>=60000)s->attempts=0;
  if(s->mesh){
   if(s->mesh->inFlight)finishMesh(false);
   s->mesh->ackFlight=false;
  }
  if(s->link&&s->link->inFlight){s->link->radio.failed(now);s->link->inFlight=false;}
  cap914::end();
 }else if(int32_t(now-s->retryAt)<0){if(now-s->lastRecovery>=200&&s->drawAt!=s->lastRecovery){s->drawAt=s->lastRecovery;dirty=true;}return;}
 else if(powerOn()){s->retryAt=0;dirty=true;return;}
 if(s->attempts>=3){draft();fault("Check the LoRa module");return;}
 s->lastRecovery=now;
 s->retryAt=(now+(250u<<(2*s->attempts++)))|1u;
 dirty=true;
}
static void trimListener(){
 if(foreground()||busy())return;
 if(root->postPage<-1)discardPosts();
 if(s->mesh){
  for(unsigned i=FirstNode;i<Total;i++){
   const auto& m=s->book.info[i];
   if(m.sent&~m.delivered)return;
  }
 }
 delete s->link;s->link=nullptr;delete s->mesh;s->mesh=nullptr;
}
void tick(bool paused){
 if(choosing&&root->ui&&!paused){
  if(waiting){
   if(s&&(!busy()||s->panel==Fault)){choose();return;}
   if(!s&&now-view().at>=300){choose(true);return;}
  }
  if(profile.full&&!blank&&now-view().at<215)dirty=true;
 }
 if(!s||s->panel==Fault)return;
 if(paused){
  if(s->powered){
   s->paused=true;
   if(s->mesh){
    if(s->mesh->inFlight)finishMesh(cap914::txStatus()>0);
    if(s->mesh->queued)s->mesh->pausedAt=now;
    s->mesh->ackFlight=false;
   }
   if(s->link&&s->link->inFlight){
    if(cap914::txStatus()>0)s->link->radio.sent(now);else s->link->radio.failed(now);
    s->link->inFlight=false;
   }
   stop();draft();dirty=true;
   if(!foreground()&&(ESP.getFreeHeap()<44000||ESP.getMaxAllocHeap()<12288))trimListener();
  }
  return;
 }
 if(!foreground()&&!busy()&&(!pressureAt||now-pressureAt>=350)){
  pressureAt=now;
  const auto freeBytes=ESP.getFreeHeap(),span=ESP.getMaxAllocHeap();
  const bool reclaiming=linked&&net50::phase()==net50::Phase::Reclaiming;
  if(!s->paused&&(freeBytes<10240||span<3072||reclaiming)){
   s->paused=true;stop();
   trimListener();dirty=true;return;
  }
  if(s->paused&&(freeBytes<20480||span<4352||reclaiming))return;
 }else if(!foreground()&&s->paused&&!busy())return;
 if(s->paused){s->paused=false;if(!start())return;dirty=true;}
 if(s->powered){
  if(foreground()&&!blank&&s->panel==Thread&&!access50::locked()&&s->book.info[current()].unread){
   s->book.info[current()].unread=0;saveBook();
  }
  if(!s->retryAt)cap914::poll(now);
  if(s->retryAt||!cap914::healthy()){recover();return;}
  if(core())tickMesh();else tickTastic();
 }
 if(!foreground())return;
 auto& v=view();
 if(s->panel==Leave&&!busy())route(People);
 const bool anim=s->tx&&!blank;
 if(v.listMotion&&now-v.listAt>=ListTime){v.listMotion=false;dirty=true;}
 if(profile.full&&(v.listMotion||anim||now-v.at<225||now-v.slideAt<176)&&now-s->drawAt>=33){
  s->drawAt=now;dirty=true;
 }
}
bool back(){
 if(!root->ui)return false;
 if(choosing){
  if(waiting){waiting=false;dirty=true;return true;}
  if(sending()){toast("Finish sending first");return true;}
  return false;
 }
 if(!s)return false;
 if(s->retryAt){if(draft())picker(!core());return true;}
 switch(s->panel){
 case SetRadioTime:if(s->clockTextPending){thread(s->selected);return true;}break;
 case Fault:picker(!core());return true;
 case People:if(busy()){route(Leave);return true;}picker(!core());return true;
 case Publish:s->panel=Thread;dirty=true;return true;
 case MeshEdit:route(Region);return true;
 case Region:
  if(!band()){picker(!core());return true;}
  if(!core()){radioSettings();return true;}break;
 case Slot:case Modem:case UseChannel:case OwnCard:radioSettings();return true;
 case ChannelType:erase(&s->pending,sizeof s->pending);break;
 case Thread:
  if(view().scroll||view().wrap){view().scroll=0;focus(true);return true;}
  if(!draft())return true;
  break;
 default:break;
 }
 route(People);return true;
}
void key(int k){
 if(!root->ui)return;
 auto& v=view();
 const int step=k==UP||k==LEFT?-1:k==DOWN||k==RIGHT?1:0;
 const bool enter=k==13;
 if(choosing){
  if(waiting)return;
  if(step||k==9){v.option=(v.option+(step<0?2:1))%3;v.at=now;dirty=true;}
  else if(enter)choose();
  return;
 }
 if(s->retryAt)return;
 auto& b=s->book;
 switch(s->panel){
 case Fault:if(enter){picker(!core());choose();}break;
 case SetRadioTime:
  if(enter){
   time_t t{};
   if(!calendar::parse(v.input,0,false,profile.zone,t)){toast("Check date and time");return;}
   timeval tv={t,0};
   if(settimeofday(&tv,nullptr)){toast("Clock unavailable");return;}
   wall::stop();wall::fresh();
   if(s->clockTextPending)thread(s->selected);else route(People);
  }else if((k>='0'&&k<='9')||k==8||k==DELKEY||k==LEFT||k==RIGHT)typeKey(v,k,12);
  break;
 case Region:
  if(core()&&(k=='e'||k=='E')){editMesh(false);break;}
  if(step){
   int count=core()?cap914::presetCount():cap914::regionCount();
   s->choice=(s->choice+step+count)%count;v.slideAt=now;
  }
  if(enter){
   if(!core()){setRegion(s->choice+1);break;}
   if(busy()){toast("Finish sending first");return;}
   if(customMesh(band())||customMesh(s->choice+1)){applyMesh(s->choice+1,meshTune(s->choice+1));break;}
   auto previous=b.preset;b.preset=s->choice+1;
   if(!saveBook()){b.preset=previous;return;}
   if(previous!=band()){stop();if(s->mesh)s->mesh->publicOK=false;}
   if(start())route(People);
  }
  break;
 case MeshEdit:meshEditorKey(k,enter);break;
 case People:
  if(k=='w'||k=='W'){openSocial();return;}
  if(k==9||k==LEFT||k==RIGHT){cycleMode();return;}
  if((k=='n'||k=='N')&&b.mode==Channels){
   if(b.topics>=Topics){toast("Leave a channel first");return;}
   if(core()){route(Join);strcpy(v.input,"#");v.pos=1;}
   else if(!busy())route(ChannelName);else toast("Finish sending first");
  }else if(b.mode==Direct&&(k=='a'||k=='A'||(enter&&!total()))){
   if(core())advertise();else announce();
  }else if(b.mode==Direct&&(k=='i'||k=='I'))route(IdentityCard);
  else if(enter&&total()){
   thread(s->selected);
  }else if(k=='p'||k=='P'){
   if(busy()){toast("Finish sending first");return;}
   route(Name);copy(v.input,sizeof v.input,b.name);v.pos=strlen(v.input);
  }else if(k=='r'||k=='R'){
   if(busy()){toast("Finish sending first");return;}
   if(core()){s->choice=band()-1;route(Region);}else{s->setting=0;radioSettings();}
  }else if((k==8||k==DELKEY)&&total()){
   if(b.mode==Channels&&!s->selected){toast("Default is always available");return;}
   if(busy()){toast("Finish sending first");return;}
   route(Forget);
  }else if(step&&total()){
   auto from=listPose(v);v.topFrom=from.top;v.focusFrom=from.focus;
   s->selected=v.row=(v.row+total()+step)%total();
   v.listMotion=profile.full;v.listAt=now;
  }
  break;
 case Name:
  if(!enter)typeKey(v,k,20);
  else{
   if(busy()){toast("Finish sending first");return;}
   contacts::trim(v.input);v.pos=strlen(v.input);
   if(strstr(v.input,": ")){toast("Remove the colon and space");return;}
   if(!*v.input){toast("Enter a radio name");return;}
   char old[21];memcpy(old,b.name,sizeof old);
   copy(b.name,sizeof b.name,v.input);
   if(saveBook()){
    if(core()&&!s->mesh->contacts.begin(b.name)){fault("Check radio contacts");return;}
    if(core())s->mesh->publicOK=false;
    else if(!restartTastic())return;
    route(People);
   }else memcpy(b.name,old,sizeof old);
  }
  break;
 case Join:if(enter)joinTopic();else typeKey(v,k,31);break;
 case Publish:if(enter&&now-v.at>250){s->panel=Thread;post();}break;
 case Thread:
  if(enter){send();return;}
  if(k==UP||k==DOWN){
   int count=int(std::min(Keep,b.info[current()].next));
   if(k==UP){
    if(v.wrap+3<v.selected.rows)v.wrap++;
    else if(v.scroll+1<count){v.scroll++;v.wrap=0;}
    else return;
   }else if(v.wrap)v.wrap--;
   else if(v.scroll){v.scroll--;v.wrap=-1;}
   else return;
   focus();return;
  }
  typeKey(v,k,core()?limitMesh():tastic::MaxText);
  if((v.scroll||v.wrap)&&k>=32&&k<127){v.scroll=0;focus(true);}
  break;
 case Forget:if(enter&&now-v.at>250){
   if(busy()){toast("Finish sending first");return;}
   s->fullWarned=false;if(core())forgetMesh();else forgetTastic();
  }break;
 case Leave:if(enter&&now-v.at>250){const int mode=!core();releaseSession();picker(mode);return;}break;
 case IdentityCard:if(enter)route(People);break;
 case OwnCard:if(enter)radioSettings();break;
 default:tasticKey(k,step,enter);break;
 }
 dirty=true;
}

static void waves(int x,int y,bool moving){
 auto& c=scene;
 for(int i=0;i<3;i++){
  unsigned t=moving&&profile.full?(now/4+85*i)%255:40+72*i;
  int r=5+t/16;
  auto ink=mix(c.bg,c.accent,15-int(t)/19);
  c.arc(x,y,r,2,228,84,ink);c.arc(x,y,r,2,48,84,ink);
 }
 c.dot(x,y,3,c.accent);
}
#include "MeshView914.inc"
template<int N>static void balloon(const Fragment<N>& f,int end){
 if(!f.rows)return;
 auto& c=scene;
 constexpr int clip=41;
 int top=end-f.rows*Pitch-6;
 if(end<=clip+5||top>=89)return;
 const int left=f.own?230-f.wide:10;
 auto fill=f.own?c.accent:c.plate;
 c.box(left,std::max(top,clip),f.wide,std::min(89,end)-std::max(top,clip),fill,7);
 for(int i=0;i<N&&i+f.first<f.rows;i++){
  int y=top+10+Pitch*(i+f.first);
  if(y<clip+5||y>84)continue;
  c.text(left+10,y,f.lines[i],Nav,f.own?c.focus:c.fg,f.wide-15);
 }
}
static void conversation(){
 auto& c=scene;auto& v=view();
 auto& m=s->book.info[current()];
 char label[41]{};
 int dx=glide(v.at);
 if(s->book.mode==Direct)snprintf(label,sizeof label,"ID %08X",unsigned(s->book.node[s->selected]));
 else if(m.hasLevel)snprintf(label,sizeof label,"%s   %d dBm",s->book.channel[s->selected].len?"Group":"Public",int(m.rssi));
 else if(core())strcpy(label,"MeshCore");
 else strcpy(label,"Meshtastic");
 int room=215-width(label,Mini)-dx;
 contacts::fit(10+dx,31,peerName(s->selected),Nav,c.fg,room);
 c.text(230,31,label,Mini,c.muted,130,2);
 if(v.ordinal){
  int end=89-glide(v.slideAt)/3;
  balloon(v.above,end-v.selected.rows*Pitch-10);
  balloon(v.selected,end+v.wrap*Pitch);
  if(v.wrap||v.selected.rows>3){
   int h=std::max(3,42*3/int(v.selected.rows));
   c.box(234,44,2,42,c.plate,1);
   c.box(234,44+(42-h)*(v.selected.rows-v.wrap-3)/std::max(1,int(v.selected.rows)-3),2,h,c.accent,1);
  }
  char at[18];clockText(at,v.focus.at);
  c.text(11,97,at,Mini,c.muted,85);
  bool sending=v.focus.own&&s->tx==unsigned(current()+1)&&v.focus.local==s->seq;
  const char* state=!v.focus.own?"Received":sending?(cap914::holdMs()?"Waiting":"Sending"):
    (m.delivered&(1u<<(v.focus.local%Slots)))?"Delivered":
    (m.sent&(1u<<(v.focus.local%Slots)))?"Sent":"Unconfirmed";
  if(sending){
   c.box(135,96,34,2,c.plate,1);
   int x=profile.full?abs(24-int((now/16)%48)):12;
   c.box(135+x,96,10,2,c.accent,1);
  }
  c.text(228,97,state,Mini,sending?c.accent:c.muted,99,2);
 }else{
  bool dm=s->book.mode==Direct;
  center(57,dm?"Direct message":s->selected?"Shared channel":"Public channel",Bold,c.accent);
  center(79,dm?(needsKey()?"Key needed. Enter requests it":"Encrypted between radios"):core()&&s->selected&&!s->book.channel[s->selected].len?"Anyone who knows this hashtag":s->selected?"Everyone with this key can read":"Anyone on this channel can read",Mini,c.muted);
 }
 c.box(8,105,224,26,c.plate,9);
 int start=std::max(0,v.pos-48);
 auto tail=fitSuffix(v.input+start,v.pos-start,Nav,177);
 c.text(17,118,*v.input?tail.first:"Message",Nav,*v.input?c.fg:c.muted,181);
 c.box(16+tail.pixels,111,1,14,c.accent);
 int n=strlen(v.input);
 int limit=core()?int(limitMesh()):int(tastic::MaxText);
 if(n>limit-40){
  snprintf(label,sizeof label,"%d",limit-n);
  c.text(222,118,label,Mini,c.accent,25,2);
 }else{
  auto ink=*v.input?c.accent:c.muted;
  c.line(209,118,220,118,ink);c.line(215,113,220,118,ink);c.line(215,123,220,118,ink);
 }
}
void draw(){
 auto& c=scene;
 if(!root->ui){spinner(120,70);return;}
 if(choosing||!s){
  if(waiting&&s){center(64,"Finishing transmission",Bold,c.fg);c.hint("Esc = Cancel");}
  else if(waiting)spinner(120,70);else drawPicker();
  return;
 }
 if(s->retryAt&&now-s->lastRecovery>200){
  center(64,"Restoring radio",Bold,c.fg);center(89,"Keeping your conversation open",Mini,c.muted);return;
 }
 auto& b=s->book;auto& v=view();int dx=glide(v.at);
 switch(s->panel){
 case SetRadioTime:{
  center(34,"Set time for MeshCore",Nav,c.fg);
  center(55,"Year   Month   Day        Hour   Min",Mini,c.muted);
  char line[]="____-__-__   __:__";int n=0;
  for(int i=0;line[i]&&v.input[n];i++)if(line[i]=='_')line[i]=v.input[n++];
  c.box(9,65,222,28,c.plate,8);center(79,line,Mono,c.fg);
  center(106,"Use local time in 24-hour format",Mini,c.muted);
  c.hint("Enter = Save   Del = Correct");break;
 }
 case Region:if(core())meshRegion();else tasticView();break;
 case MeshEdit:drawMeshEdit();break;
 case People:meshList();break;
 case IdentityCard:case OwnCard:identityView();break;
 case Join:
  c.text(12+dx,37,"Join a channel",Bold,c.fg,216);
  contacts::fieldLine(68,v.input,"#channel",true,v.pos);
  center(101,v.input[0]=='#'?"For a keyed group, erase the #":"Name the group, then enter its key",Mini,c.muted);
  c.hint(v.input[0]=='#'?"Enter = Join   Esc = Cancel":"Enter = Next   Esc = Cancel");break;
 case Publish:
  center(41,"Send to Public?",Bold,c.fg);
  center(66,b.name,Nav,c.accent);
  center(91,"Anyone on this channel can read",Mini,c.muted);
  c.hint("Enter = Send    Esc = Edit");break;
 case Name:
  c.text(12+dx,37,"Radio name",Bold,c.fg,216);
  contacts::fieldLine(68,v.input,"Name",true,v.pos);
  center(101,core()?"Shown on channel posts and adverts":"Shared with your node information",Mini,c.muted);
  c.hint("Enter = Save   Esc = Cancel");break;
 case Thread:conversation();break;
 case Forget:
  center(40,s->book.mode==Channels?"Leave channel?":"Forget contact?",Bold,c.fg);
  center(66,peerName(s->selected),Nav,c.accent);
  center(94,"This removes the conversation",Mini,c.muted);
  c.hint(s->book.mode==Channels?"Enter = Leave   Esc = Cancel":"Enter = Forget   Esc = Cancel");break;
 case Leave:
  center(52,"Stop sending?",Bold,c.fg);
  center(78,core()&&s->mesh->advert?"Your advert may still arrive":"Your text may still arrive",Mini,c.muted);
  c.hint("Enter = Stop   Esc = Continue");break;
 case Fault:
  center(61,s->problem,Nav,c.fg);center(86,"Radio is off",Mini,c.muted);
  c.hint("Enter = Retry   Esc = Back");break;
 default:tasticView();break;
 }
}
}
