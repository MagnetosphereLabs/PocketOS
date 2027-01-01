void openPage(Page,bool);
void back();
namespace comm50 {
using namespace PShell;
using V=voice50::Mode;
namespace air914 {
bool running(); bool sending(); bool foreground(); bool backgroundPaused();
unsigned unread(); bool leaveView(); void hide();
bool listening(); bool active(); bool launch(); bool socialSearch(); bool advertKey();
void open(); void close(); void draw(); void tick(bool paused);
bool text(); bool back(); void key(int);
}
using contactbook::copy;
constexpr uint8_t Rows=16,Pages=6,OutLimit=7,RecentLimit=32;
enum Relation:uint8_t {None,Invited,Pending,Approved};
enum LogType:uint8_t {Placed,Received,Unanswered,Declined,Mailbox,LeftMail};
enum Screen:uint8_t {List,Invite,Username,FindUser,FoundUser,RequestView,Address,MyProfile,ChangeName,
 SoundPick,Conversation,Record,Review,Playback,CallDetail,Identity,RemoveConfirm,RateLimit,BlockConfirm,AirView,Servers};
enum Stage:uint8_t {Idle,Connecting,Waiting,Outbound,Inbound,Answering,StartingAudio,Live,Replay,LeaveMail};
struct Person {
 uint32_t id,at,received,sentThrough,delivered,seen,read,next,readPending;
 char username[21],label[21],fingerprint[65],preview[40];
 uint8_t relation,unread,slot,request;

 uint8_t layout;
 bool recovered()const{return layout>=128&&layout<228;}
 uint32_t index(uint32_t pos)const{return (pos%100+(recovered()?layout-128:0))%100;}
 const char* name()const{return *label?label:username;}
};
struct Leaf {Person peers[Rows];};
struct Log {
 uint32_t peer,id,at,local,duration;
 uint8_t type,unread,archived;
};
struct Info {
 uint32_t owner;
 uint8_t pages,nlog,ring,chirp;
 char name[21],print[65];
 Log log[RecentLimit];
};
struct Post {
 uint32_t id,at,local;
 uint8_t audio,own;
 char body[481];
};
struct Posts {Post rows[5];};
struct Packet {
 uint32_t peer,local;
 net50::Op op;
 char body[481];
};

constexpr uint16_t DraftStamp=0xD069;
struct Outbox {uint8_t count,clears;uint16_t stamp;Packet rows[OutLimit];};
static_assert(OutLimit<=8&&sizeof(Packet)==492&&sizeof(Outbox)==3448,"Preserve the 0.6.8 outbox layout");
static_assert(sizeof(Leaf)<4000&&sizeof(Posts)<4000&&sizeof(Outbox)<4000,"Bound a transfer to one cluster");
struct Draft {char body[481];};
struct PendingText {
 uint32_t owner,scope,peer,local,due;
 uint8_t failures;
};
struct Accepted {
 uint32_t peer,id,local,at;
 net50::Op op;
 uint8_t failures;
};

template<int N> struct Fragment {
 uint16_t rows,first;
 uint8_t wide;
 bool own,audio;
 char lines[N][56];
};
struct View {
 Screen screen,previous;
 bool showInvite,peekInvite;
 uint32_t peer,media,at,touched,firstRead,download,joining,logID;
 int row,scroll,pos,wrap,option,seconds;
 uint8_t n;
 bool mic,changed,mail,busy,mailList,failed,storedDraft;
 char input[481],account[21],foundPrint[65],status[42];

 union {
  char invite[net50::InviteMax+1];
  uint32_t order[contactbook::maxEntries+RecentLimit+2];
 };
 Post focus;uint32_t ordinal,shown;bool queued;
 Fragment<11> selected;
 Fragment<6> above;
 Fragment<4> previous2,below;
 Fragment<3> previous3;
 Fragment<2> previous4,next2;
 bool toEnd;
 int8_t pendingStep;
 uint8_t duration;
 uint32_t slideAt;
 int16_t slide,hidden;

 uint32_t tapAt,listAt,switchAt;bool quietFocus;
 uint8_t taps;
 bool keyRepeat,composeAtEnd,listMotion;
 int16_t topFrom,focusFrom;
 PendingText submit;
};
static_assert(sizeof(View)<=4000,"Conversation fits in one pager allocation");
namespace server915 {
 bool typing(View&);bool back(View&);bool key(View&,int);bool draw(View&);
 void done(View&,unsigned,bool);
}
bool requestHost(unsigned,const char*,bool);
bool hostBusy();
struct CallState {
 Stage stage;
 uint32_t peer,id,since,accepted,qualityAt,lost,nextAudio;
 bool muted,ptt,held,incoming,ringPending;
 uint8_t volume,attempts;
 char name[24],warning[43];
};
struct Snapshot {
 std::atomic<uint8_t> phase{0};
 bool ok=false;
 uint8_t bit=0;
 void* data=nullptr;
 size_t bytes=0;
 char path[32]{};
};

struct Arrival {
 Posts bucket;
 Post item;
 uint32_t owner,peer,next;
 uint8_t slot,scan,remaining,loaded=255;
 bool recovered,exists=false,miss=false;
};
static_assert(sizeof(Arrival)<=sizeof(Leaf),"Keep one snapshot at a time");
struct Bookmark {Page origin;Screen screen;uint32_t peer;int row,scroll,wrap,pos;bool mail;};
static_assert(sizeof(Person)==188&&sizeof(Log)==24,"Preserve 0.5.x storage records");
struct RestoreBatch {
 Post rows[4];
 Log mail[RecentLimit];
 uint32_t before=0,original=0,left=0,sent=0,at=0;
 uint8_t rowsIn=0,scanned=0,count=0,mails=0;
 char preview[40]{};
};
struct Restore {
 native04::Block<RestoreBatch> batch{native04::Comms};
 native04::Block<Posts> output{native04::Comms};
 uint32_t after=0,peer=0,token=0,started=0,retry=0;
 bool initialized=false,done=false,publishing=false,partial=false;
};
struct Resident {
 presence67::Typing typing;
 Restore restore;
 native04::Block<Info> info{native04::Comms};
 struct Tab: native04::Block<Leaf>{Tab():native04::Block<Leaf>(native04::Comms){}};
 Tab leaves[Pages];
 native04::Block<Outbox> out{native04::Comms};
 native04::Block<View> view{native04::Comms};
 native04::Block<Posts> posts{native04::Comms};
 uint32_t owner=0,postPeer=0,flight=0,sentAt=0,retryAt=0,drawAt=0,saveAt=0,chirpAt=0,limit=0,lastIO=0;
 Accepted accepted{};
 bool seenOnline=false;
 uint32_t socialAnchor=0;
 uint32_t wantSocial=0;
 int postPage=-1;
 bool pinned=false,loaded=false,waiting=false,locked=false,indexed=false,more=false,online=false,mailReminder=false;
 bool ui=false,receipt=false,failed=false,deferred=false,parkedCall=false,readsPending=false;
 Bookmark trail[12]{};
 uint8_t changed=0;
 uint16_t messages=0,missed=0;
 uint32_t routePeer=0,linkPeer=0,reportPeer=0,invitation=0;
 Screen route=List;
 CallState call{};
 Snapshot shot;
 audio::Communication cue;
};
static Resident* root=nullptr;
bool init(){if(!root)root=new(std::nothrow) Resident;return root;}
bool app(Page p){return p==Phone||p==Messages||p==Inbox;}
unsigned badge(Page p){return !root?0:p==Phone?root->missed:p==Messages?root->messages:0;}
bool ringing(){return root&&root->call.stage==Inbound;}
bool cuePending(){return root&&root->cue.pending()&&audio::messageAlert(root->cue.index);}
bool overlay(){return root&&root->call.stage&&(!root->locked||root->call.stage!=Replay);}
bool exclusive(){
 if(!root)return false;
 auto v=voice50::mode();
 return (root->call.stage&&root->call.stage!=Replay)||v==V::Play||v==V::Record;
}
bool busy(){return hostBusy()||root&&(root->cue.pending()||root->shot.phase.load()!=0||(root->changed&&int32_t(root->saveAt-now)<1000)||root->flight||net50::pending());}
static Info& info(){return *root->info.get();}
static View& view(){return *root->view.get();}
static uint32_t utc(){time_t t=time(nullptr);return t>0?uint32_t(t):0;}
static uint32_t unique(){
 uint32_t id;do{id=esp_random();}while(!id);return id;
}
static void makePath(char* s,uint32_t owner,char kind,uint32_t peer,uint32_t sub){
 auto scope=hosts915::scope();
 if(scope)snprintf(s,40,"s%08xm%08x%c%08x%02x",unsigned(scope),unsigned(owner),kind,unsigned(peer),unsigned(sub));
 else snprintf(s,40,"m%08x%c%08x%02x",unsigned(owner),kind,unsigned(peer),unsigned(sub));
}
void path(char* s,char kind,uint32_t peer=0,uint32_t sub=0){
 makePath(s,root->owner,kind,peer,sub);
}
template<typename T> bool load(T& dst,char kind,uint32_t peer=0,uint32_t sub=0,bool optional=false){
 char s[40];path(s,kind,peer,sub);
 if(vault50::readFile(s,&dst,sizeof dst))return true;
 if(optional&&!vault50::exists(s)){memset(&dst,0,sizeof dst);return true;}
 return false;
}
template<typename T> bool save(const T& src,char kind,uint32_t peer=0,uint32_t sub=0){
 char s[40];path(s,kind,peer,sub);
 return vault50::writeFile(s,&src,sizeof src);
}
void each(void (*fn)(Person&)){
 for(int p=0;p<info().pages;p++)for(auto& row:root->leaves[p].get()->peers)if(row.id)fn(row);
}
Person* person(uint32_t peer,bool create=false){
 if(!root||!root->pinned||!peer)return nullptr;
 Person* empty=nullptr;
 for(int p=0;p<info().pages;p++)for(auto& row:root->leaves[p].get()->peers){
  if(row.id==peer)return &row;
  if(!row.id&&!empty)empty=&row;
 }
 if(!create)return nullptr;
 if(!empty&&info().pages<Pages){
  auto& leaf=root->leaves[info().pages];
  if(!leaf.ready())return nullptr;
  *leaf.get()={};
  ++info().pages;root->changed|=1;
  empty=leaf.get()->peers;
 }
 if(empty){*empty={};empty->id=peer;}
 return empty;
}
void badges(){
 root->messages=root->missed=0;root->readsPending=false;root->invitation=0;
 each([](Person& p){
  if(p.relation==Pending&&p.request&&!root->invitation)root->invitation=p.id;
  if(p.relation!=Approved)return;
  root->messages+=p.unread;
  if(p.readPending)root->readsPending=true;
 });
 for(int i=0;i<info().nlog;++i)root->missed+=info().log[i].unread;
}
void changed(Person* ptr=nullptr){
 if(ptr){
  for(int p=0;p<info().pages;p++)for(auto& row:root->leaves[p].get()->peers)if(ptr==&row)root->changed|=uint8_t(2u<<p);
 }else root->changed|=1;
 root->saveAt=now+75;badges();dirty=true;
}

enum class Result {More,Done,Failed};
static Result storeArrival(Arrival& a){
 const unsigned i=(a.remaining?a.scan:a.slot)/5;
 char name[40];makePath(name,a.owner,a.recovered?'R':'B',a.peer,i);
 if(a.loaded!=i){
  if(!vault50::readFile(name,&a.bucket,sizeof a.bucket)){
   if(a.remaining||vault50::exists(name))return Result::Failed;
   memset(&a.bucket,0,sizeof a.bucket);
  }
  a.loaded=i;
 }
 while(a.remaining){
  if(a.scan/5!=i)return Result::More;
  const auto id=a.bucket.rows[a.scan%5].id;
  if(id==a.item.id){a.exists=true;return Result::Done;}
  if(id<a.item.id){a.remaining=0;break;}
  --a.remaining;a.scan=(a.scan+99)%100;
 }
 if(a.slot/5!=i)return Result::More;
 auto& row=a.bucket.rows[a.slot%5];
 const auto old=row.local;
 row=a.item;
 if(!vault50::writeFile(name,&a.bucket,sizeof a.bucket))return Result::Failed;
 if(old&&old!=row.local)voice50::remove(old);
 return Result::Done;
}
void writeWorker(void*){
 auto& s=root->shot;
 if(s.bit)s.ok=vault50::writeFile(s.path,s.data,s.bytes);
 else{
  for(;;){
   const auto result=storeArrival(*static_cast<Arrival*>(s.data));
   if(result!=Result::More){s.ok=result==Result::Done;break;}
#if POCKET_SHARED_IO
   if(storage04::jobs.post(storage04::Comms,writeWorker))return;
   s.ok=false;break;
#endif
  }
 }
 s.phase.store(2);
}
static void publishArrival(Arrival&,bool);
void flush(){
 auto& s=root->shot;
 const auto phase=s.phase.load();
 if(phase==1)return;
 if(phase==2){
  if(!s.bit)publishArrival(*static_cast<Arrival*>(s.data),s.ok);
  else if(!s.ok){
   root->failed=true;
   root->changed|=s.bit;root->saveAt=now+5000;
   if(!root->locked)toast("Cannot save. Check storage");
  }
  memset(s.data,0,s.bytes);s.phase.store(0);
  if(root->loaded&&!root->changed)hosts915::acknowledgeRetired();
 }
 if(!root->pinned||!root->changed||int32_t(now-root->saveAt)<0){
  if(s.data){free(s.data);s.data=nullptr;}
  return;
 }
 uint8_t n=31-__builtin_clz(unsigned(root->changed));
 uint8_t flag=uint8_t(1u<<n);
 size_t bytes=n?sizeof(Leaf):sizeof(Info);

 if(s.data&&s.bytes!=bytes){free(s.data);s.data=nullptr;}
 void* data=s.data?s.data:malloc(bytes);if(!data){native04::pressure(bytes+2048);return;}
 memcpy(data,n?(const void*)root->leaves[n-1].get():(const void*)root->info.get(),bytes);

 char name[40];path(name,n?'L':'H',n);
 copy(s.path,sizeof s.path,name);
 s.data=data;s.bytes=bytes;s.bit=flag;s.phase.store(1);
 root->changed&=~flag;
#if POCKET_SHARED_IO
 if(!storage04::jobs.post(storage04::Comms,writeWorker)){
  root->changed|=flag;memset(data,0,bytes);free(data);s.data=nullptr;s.phase.store(0);
 }
#else
 writeWorker(nullptr);
#endif
}
bool pin(){
 if(!init())return false;
 if(root->pinned)return true;
 if(!vault50::key()||!storage::ready())return false;
 if(!root->info.ready())return false;
 if(!root->indexed){
  root->owner=net50::self();
  if(!root->owner)return false;
  root->accepted={};root->seenOnline=false;
  if(!load(info(),'H',0,0,true))return false;
  if(info().pages>Pages||info().nlog>RecentLimit||(info().owner&&info().owner!=root->owner))return false;

  if(!info().owner){
   info().ring=2;
   info().chirp=0;
  }
  info().owner=root->owner;root->indexed=true;
 }
 for(unsigned i=0;i<info().pages;i++){
  if(!root->leaves[i].ready())return false;
  if(!root->loaded&&!load(*root->leaves[i].get(),'L',i+1))return false;
 }
 if(!root->loaded){

  char marker[40];path(marker,'J');
  if(!vault50::afterIdentityReset()||!vault50::exists(marker)){
   for(unsigned i=0;i<info().pages;++i){
    for(auto& person:root->leaves[i].get()->peers)if(person.layout){
     person.layout=0;
     if(vault50::afterIdentityReset())root->changed|=uint8_t(2u<<i);
    }
   }
   for(auto& log:info().log)if(log.archived){
    log.archived=0;
    if(vault50::afterIdentityReset())root->changed|=1;
   }
  }

  for(unsigned i=0;i<info().pages;++i)
   for(auto& person:root->leaves[i].get()->peers)
    if(person.id&&person.slot&&hosts915::retiredCard(person.slot)){
     person.slot=0;person.label[0]=0;root->changed|=uint8_t(2u<<i);
    }
  if(!root->changed)hosts915::acknowledgeRetired();

  char queue[40];path(queue,'Q');
  if(vault50::exists(queue)){
   if(!root->out.ready()||!load(*root->out.get(),'Q')||root->out.get()->count>OutLimit)return false;
   auto& q=*root->out.get();
   if(q.stamp!=DraftStamp)q.clears=0;
   root->more=q.count;
   if(!root->more)root->out.reset();
  }else root->more=false;
 }
 if(root->more&&!root->out.ready())return false;
 root->pinned=root->loaded=true;badges();return true;
}

void discardPosts(){
 root->postPage=-1;root->postPeer=0;
 root->posts.reset();
}
void parkIndex(){
 if(!root||!root->pinned||root->changed||root->shot.phase.load()||root->flight)return;
 for(int i=0;i<info().pages;++i)root->leaves[i].park();
 root->info.park();if(!root->ui)discardPosts();if(root->more)root->out.park();root->pinned=false;
}
void park(){
 if(!root||app(page.p))return;
 for(int k=0;k<depth;k++)if(app(history[k].p))return;
 if(root->ui){root->view.park();discardPosts();root->ui=false;}
 if(page.p!=Contacts)parkIndex();
}
bool ready(){
 if(!hosts915::begin()){toast("Server data unavailable");return false;}
 if(root&&root->parkedCall&&root->call.stage&&root->call.stage<=Live)return false;
 if(!init()||!root->view.ready())return false;
 root->ui=true;root->parkedCall=false;
 if(net50::self()&&!pin())return false;
 return true;
}

bool readyMessages(){
 if(!air914::launch())return ready();
 if(!vault50::usable()||!storage::ready()||!init()||root->call.stage||!root->view.ready())return false;
 root->ui=true;root->parkedCall=false;
 return true;
}
bool postPage(uint32_t peer,unsigned ordinal,bool create,bool recovered=false){
 if(!root->posts.ready())return false;
 int i=int((ordinal%100)/5);
 if(root->postPeer==peer&&root->postPage==i)return true;

 auto& s=root->shot;
 if(!s.bit&&s.phase.load()){
  auto& a=*static_cast<Arrival*>(s.data);
  if(a.peer==peer&&a.slot/5==i){a.miss=true;return false;}
 }
 root->postPage=-1;
 if(!load(*root->posts.get(),recovered?'R':'B',peer,i,create))return false;
 root->postPeer=peer;root->postPage=i;return true;
}
Post* postAt(Person& p,uint32_t ordinal){
 ordinal=p.index(ordinal);
 if(!postPage(p.id,ordinal,false,p.recovered()))return nullptr;
 return &root->posts.get()->rows[ordinal%5];
}
static void indexPost(Person& p,const Post& post){
 ++p.next;p.at=post.at;
 if(post.own)p.sentThrough=std::max(p.sentThrough,post.id);else p.received=std::max(p.received,post.id);
 copy(p.preview,sizeof p.preview,post.audio?"Voice message":post.body);
}
bool append(Person& p,Post& post){
 unsigned pos=p.index(p.next);
 if(!postPage(p.id,pos,true,p.recovered()))return false;
 auto& buf=*root->posts.get();
 auto& slot=buf.rows[pos%5];
 const auto old=slot.local;
 slot=post;
 if(!save(buf,p.recovered()?'R':'B',p.id,root->postPage)){root->postPage=-1;return false;}
 if(old&&old!=post.local)voice50::remove(old);
 indexPost(p,post);changed(&p);return true;
}
void recordLog(uint32_t peer,uint32_t id,uint32_t at,uint32_t local,uint32_t duration,LogType type,bool unread){
 auto& b=info();
 for(unsigned i=0;i<b.nlog;i++){
  auto& o=b.log[i];
  if(o.id&&o.id==id&&o.peer==peer&&(o.type>=Mailbox)==(type>=Mailbox))return;
 }
 b.nlog=std::min(RecentLimit,uint8_t(b.nlog+1));
 memmove(&b.log[1],b.log,(b.nlog-1)*sizeof(Log));
 b.log[0]={peer,id,at?at:utc(),local,duration,uint8_t(type),uint8_t(unread)};
 changed();
}
static bool inviteVisible(const View& v){
 return (v.showInvite||v.peekInvite)&&now-v.touched<(v.showInvite?15000u:1200u);
}
static void hideInvite(View& v){
 if(!v.showInvite&&!v.peekInvite)return;
 v.showInvite=v.peekInvite=false;
 scene.forgetPrivate();
 dirty=true;
}
static void checkInvite(View& v,bool hidden){
 if(hidden||!inviteVisible(v))hideInvite(v);
}
void screen(Screen to,int row=0){
 auto& v=view();
 v.submit={};
 if(v.screen==Invite){hideInvite(v);memset(v.input,0,sizeof v.input);}
 if(v.screen==Username)memset(v.invite,0,sizeof v.invite);
 v.previous=v.screen;v.screen=to;v.row=row;v.scroll=v.wrap=v.option=v.pos=0;v.at=now;
 v.busy=v.mic=false;v.status[0]=0;v.input[0]=0;dirty=true;
 v.listMotion=v.keyRepeat=v.composeAtEnd=false;v.taps=0;
}
bool inThread(){
 return page.p==Messages&&root&&root->ui&&view().screen==Conversation;
}
bool text(){
 if(air914::active())return air914::text();
 if(!root||!root->ui||!app(page.p))return false;
 auto& v=view();
 return server915::typing(v)||v.screen==Invite||v.screen==Username||v.screen==ChangeName||v.screen==FindUser||(v.screen==Conversation&&!v.mic);
}
static uint8_t consumedDraft(uint32_t peer){
 auto q=root->out.get();
 if(!q||!q->clears)return 0;
 for(unsigned i=0;i<q->count;++i)
  if((q->clears&(1u<<i))&&q->rows[i].peer==peer)return uint8_t(1u<<i);
 return 0;
}

static bool saveDraft(View& v){
 if(!*v.input&&!v.storedDraft)return true;
 Draft d{};
 if(auto bit=consumedDraft(v.peer)){
  if(!save(d,'D',v.peer))return false;
  auto& q=*root->out.get();
  q.clears&=~bit;
  if(!save(q,'Q')){q.clears|=bit;return false;}
 }
 copy(d.body,sizeof d.body,v.input);
 return save(d,'D',v.peer);
}
bool draft(View& v){
 if(v.changed&&v.screen==Conversation){
  if(saveDraft(v)){v.changed=false;v.storedDraft=*v.input!=0;}
  else{toast("Cannot save draft");return false;}
 }
 return true;
}
void openThread(Person& p){
 auto& v=view();
 if(p.relation!=Approved){toast("Contact unavailable");return;}
 screen(Conversation);v.peer=p.id;v.changed=false;v.firstRead=now+250;
 v.shown=0;v.slide=0;v.pendingStep=0;v.toEnd=false;v.duration=0;
 v.storedDraft=false;
 if(!consumedDraft(p.id)){
  Draft d{};
  if(load(d,'D',p.id,0,true)){
   copy(v.input,sizeof v.input,d.body);v.pos=strlen(v.input);
   v.storedDraft=*v.input!=0;
  }else v.storedDraft=true;
 }
}
void close(){
 if(root){root->wantSocial=0;root->socialAnchor=0;}
 if(air914::active()){air914::close();return;}
 if(air914::running())air914::close();
 if(!root||!root->ui)return;
 auto& v=view();v.submit={};draft(v);
 if(depth&&history[depth-1].p==page.p){
  auto& trail=root->trail[depth-1];
  trail={page.p,v.screen,v.peer,v.row,v.scroll,v.wrap,v.pos,v.mailList};
 }
 if(v.screen==Invite)hideInvite(v);
 if(v.screen==Invite||v.screen==Username)memset(v.invite,0,sizeof v.invite);
 if(voice50::mode()==V::Record||voice50::mode()==V::Play||v.screen==SoundPick)voice50::stop();
 if(v.screen==Review||v.screen==Record)voice50::remove(v.media);
 memset(v.input,0,sizeof v.input);
}
void beginRecording(View&,bool);
static void inviteForm(){
 root->route=List;root->routePeer=0;
 view().peer=view().download=0;
 screen(root->limit&&int32_t(root->limit-now)>0?RateLimit:Invite);
}
static void buildSocialList(View&);
static void openSocial(){
 if(!root||!root->ui||page.p!=Messages||!air914::active()||root->call.stage)return;
 if(!root->wantSocial&&!air914::leaveView())return;
 if(!ready()){
  native04::pressure(sizeof(Leaf)+8192);
  root->wantSocial=(millis()+160u)|1u;
  dirty=true;return;
 }
 root->wantSocial=0;
 air914::hide();
 auto& v=view();
 memset(&v,0,sizeof v);
 root->deferred=false;root->route=List;root->routePeer=0;
 if(!net50::registered())inviteForm();
 else {screen(List);buildSocialList(v);}
}
void open(){
 if(!init())return;
 const bool air=page.p==Messages&&air914::launch();
 if(!(air?readyMessages():ready())){root->deferred=true;return;}
 root->deferred=false;
 auto& v=view();
 memset(&v,0,sizeof v);
 if(air){
  if(depth<12)root->trail[depth]={};
  v.screen=AirView;air914::open();return;
 }
 if(!net50::registered()){
  if(page.p==Inbox)screen(List);else inviteForm();
  return;
 }
 auto to=root->route;root->route=List;
 v.peer=root->routePeer;root->routePeer=0;
 if(to==List&&!messageTrip.pending&&depth<12&&root->trail[depth].origin==page.p){
  const auto trail=root->trail[depth];root->trail[depth]={};
  auto restore=person(trail.peer);
  if(trail.screen==Conversation&&restore&&restore->relation==Approved){
   openThread(*restore);v.scroll=trail.scroll;v.wrap=trail.wrap;v.pos=std::min(trail.pos,int(strlen(v.input)));return;
  }
  if(trail.screen==Address||trail.screen==List||trail.screen==MyProfile){
   screen(trail.screen,trail.row);v.mailList=trail.mail;return;
  }
 }
 if(depth<12)root->trail[depth]={};
 auto p=person(v.peer);
 if(to==Conversation&&p)openThread(*p);
 else if(to==Record&&p){screen(List);beginRecording(v,true);}
 else screen(to);
}
bool command(net50::Op op,uint32_t peer=0,uint32_t id=0,uint32_t local=0,const char* name="",const char* text=""){
 net50::Command c{};c.op=op;c.peer=peer;c.id=id;c.local=local;
 copy(c.name,sizeof c.name,name);copy(c.text,sizeof c.text,text);
 bool ok=net50::send(c);
 if(op==net50::Register){volatile char* t=c.text;for(size_t i=0;i<sizeof c.text;i++)t[i]=0;}
 return ok;
}
static bool presence(uint32_t peer,bool on){
 return net50::connected()&&command(net50::Typing,peer,on?1:0);
}
bool online(){
 if(net50::connected())return true;
 toast(!wifiOn?"Turn on Wi-Fi":!linked?"Wi-Fi disconnected":"Connecting to service");
 return false;
}
bool dispatch(Page app,Screen to,uint32_t peer){
 if(page.p==Messages&&app==Messages&&(to!=List||messageTrip.pending)){
  if(air914::active()){
   if(!air914::leaveView())return false;
   air914::hide();
  }else if(root->ui){
   auto& v=view();
   if(v.screen==Conversation){
    if(to==Conversation&&v.peer==peer)return true;
    v.submit={};
    if(!draft(v))return false;
   }
   if(v.screen==Record||v.screen==Review||v.busy)return false;
   if(voice50::mode()==V::Play||v.screen==SoundPick)voice50::stop();
  }
  root->wantSocial=0;
  root->route=to;root->routePeer=peer;open();return true;
 }
 root->route=to;root->routePeer=peer;
 if(page.p==app){close();open();return true;}
 openPage(app,false);return page.p==app;
}
void stopSound(){
 if(voice50::active())voice50::stop();
}
void play(V mode,int sound){
 stopSound();
 const unsigned level=audio::voiceLevel(mode);

 if(audio::queued==Move||audio::queued==Select)audio::queued=-1;
 if(sound>=0&&sound<3&&level)voice50::start(mode,0,level,sound);
}
void pump();
static bool queueBusy(View& v,uint32_t local){
 if(!local){toast("Cannot save outbox");return false;}
 auto& t=v.submit;
 native04::pressure(sizeof(Outbox)+8192);
 if(++t.failures>=5){
  t={};toast("Not saved. Enter to retry");
 }else t.due=millis()+(125u<<(t.failures-1));
 dirty=true;
 return false;
}
bool enqueue(View& v,net50::Op op,uint32_t local=0){
 auto p=person(v.peer);
 if(!p||p->relation!=Approved){v.submit={};toast("Contact unavailable");return false;}
 if(!root->out.ready())return queueBusy(v,local);
 auto& q=*root->out.get();
 if(q.count>=OutLimit){v.submit={};toast("Outbox full");return false;}
 auto& m=q.rows[q.count++];
 m.peer=v.peer;m.local=op==net50::Text?(local?local:unique()):v.media;m.op=op;
 if(op==net50::Text)copy(m.body,sizeof m.body,v.input);
 else snprintf(m.body,sizeof m.body,"%d",v.seconds);
 const auto prior=q.clears;
 q.stamp=DraftStamp;
 if(op==net50::Text&&v.storedDraft)q.clears|=1u<<(q.count-1);
 if(!save(q,'Q')){q.clears=prior;m={};--q.count;return queueBusy(v,local);}
 root->more=true;
 if(op==net50::Text){
  v.submit={};dirty=true;
  v.pos=0;v.input[0]=0;v.changed=v.storedDraft=false;

  if(q.count==1)pump();
  root->typing.stop(presence);
 }
 root->cue.sending();
 if(!net50::connected())toast("Queued until online");
 return true;
}

static bool savingBusy(){
 return root->shot.phase.load()==1||storage::busy()||native04::busy();
}
static void submitText(View& v,bool retry=false){
 auto& t=v.submit;
 if(!retry){
  if(t.local||!*v.input)return;
  t={root->owner,hosts915::scope(),v.peer,unique(),now,0};
  dirty=true;
 }
 if(!t.local)return;
 if(!*v.input||v.peer!=t.peer||root->owner!=t.owner||net50::self()!=t.owner||hosts915::scope()!=t.scope){
  t={};dirty=true;return;
 }
 if(!root->pinned||root->shot.phase.load()==1)return;
 if(t.failures&&(int32_t(now-t.due)<0||savingBusy()))return;
 if(enqueue(v,net50::Text,t.local)&&v.composeAtEnd&&(v.scroll||v.wrap))++v.scroll;
}

static bool retirePacket(Outbox& q,unsigned i,bool cancelled){
 auto& m=q.rows[i];
 if((q.clears&(1u<<i))&&!save(Draft{},'D',m.peer))return false;
 const auto prior=q.clears;
 Packet retired=m;
 memmove(&m,&m+1,sizeof(m)*(--q.count-i));q.rows[q.count]={};
 const unsigned low=(1u<<i)-1;
 q.clears=(prior&low)|((prior>>1)&~low);
 if(!save(q,'Q')){

  memmove(&m+1,&m,sizeof(m)*(q.count-i));
  ++q.count;m=retired;q.clears=prior;
  return false;
 }
 if(cancelled&&retired.op!=net50::Text)voice50::remove(retired.local);
 return true;
}
static void queueUpdated(Outbox& q){
 root->more=q.count;
 if(!root->more)root->out.reset();
 if(root->ui&&!air914::active())view().shown=0;
 dirty=true;
}
static void cancelQueued(uint32_t peer){
 if(!root->more)return;
 auto& q=*root->out.get();
 if(q.count&&q.rows[0].peer==peer){root->flight=0;root->retryAt=0;root->accepted={};}
 unsigned before=q.count;
 for(unsigned i=q.count;i;--i){
  if(q.rows[i-1].peer==peer&&!retirePacket(q,i-1,true)){
   root->failed=true;root->retryAt=now+6000;
   if(!root->locked)toast("Cannot save outbox");
   break;
  }
 }
 if(q.count!=before)queueUpdated(q);
}
void pump(){
 if(!root->pinned||!net50::connected()||!root->more||root->call.stage||root->accepted.local||(root->retryAt&&int32_t(now-root->retryAt)<0))return;
 if(root->flight&&now-root->sentAt<70000)return;
 auto& q=*root->out.get();if(!q.count)return;
 auto& m=q.rows[0];

 auto p=person(m.peer);
 if(!p||p->relation!=Approved){cancelQueued(m.peer);return;}
 if(command(m.op,m.peer,0,m.local,"",m.body)){root->flight=m.local;root->sentAt=now;dirty=true;}
 else root->retryAt=now+600;
}
static bool finalizePacket(Outbox& q,Packet& m,const Accepted& e){
 if(auto p=person(m.peer)){
  if(m.op==net50::Voicemail)recordLog(p->id,e.id,e.at,m.local,atoi(m.body),LeftMail,false);
  else if(e.id>p->sentThrough){
   Post post{e.id,e.at?e.at:utc(),m.op==net50::Voice?m.local:0,uint8_t(m.op==net50::Voice),1,{}};
   copy(post.body,sizeof post.body,m.body);
   if(!append(*p,post))return false;
  }
 }
 return retirePacket(q,0,false);
}
static void finishAccepted(){
 auto& e=root->accepted;
 if(!root->more){e={};return;}
 auto& q=*root->out.get();auto& m=q.rows[0];
 if(!q.count||e.local!=m.local||e.peer!=m.peer||e.op!=m.op){e={};return;}
 if(!finalizePacket(q,m,e)){
  if(!e.failures){dirty=true;if(root->ui&&!air914::active())view().shown=0;}
  if(e.failures<7)++e.failures;
  if(e.failures==5&&!root->locked)toast("Sent. Retrying storage");
  native04::pressure(sizeof(Outbox)+8192);
  root->retryAt=millis()+(250u<<(e.failures-1));return;
 }
 e={};root->retryAt=0;queueUpdated(q);
}
void sent(const net50::Event& e){
 if(!root->more)return;
 auto& q=*root->out.get();if(!q.count)return;
 const auto& m=q.rows[0];
 if(m.local!=e.local||m.peer!=e.peer||m.op!=e.op)return;
 root->flight=0;root->retryAt=0;
 root->accepted={e.peer,e.id,e.local,e.time,e.op,0};
 finishAccepted();
}

void stageCall(){
 if(air914::running())air914::tick(true);
 if(root->ui&&!view().busy){
  if(view().screen==Invite)hideInvite(view());
  root->ui=false;root->parkedCall=true;root->view.park();
 }
 discardPosts();

#ifdef POCKET_NATIVE_PAGING
 if(net50::connected())native04::prepareLink(44000,12*1024);
#else
 native04::pressure(44000);
#endif
}
void resumeView(){
 if(!root->parkedCall)return;
 if(!app(page.p)){root->parkedCall=false;return;}
 if(root->view.ready()){root->ui=true;root->parkedCall=false;dirty=true;}
}
bool startCall(uint32_t peer){
 auto p=person(peer);
 if(!p||p->relation!=Approved){toast("Add this contact first");return false;}
 if(!online())return false;
 stageCall();
 if(!command(net50::Call,peer)){resumeView();toast("Try again");return false;}
 auto& c=root->call;c={};c.stage=Connecting;c.peer=peer;c.since=now;c.volume=profile.volume;
 copy(c.name,sizeof c.name,p->name());
 dirty=true;return true;
}
void localEnd(bool signal,bool offer=false){
 auto& c=root->call;
 if(!c.stage)return;
 if(signal&&c.stage<=Live)command(net50::End,c.peer,c.id);
 stopSound();
 if(c.stage<=Live&&root->pinned){
  if(c.stage==Live||!c.incoming||signal)
   recordLog(c.peer,c.id,utc(),0,c.stage==Live?(now-c.accepted)/1000:0,
     c.incoming?(c.stage==Live?Received:Declined):Placed,false);
 }
 if(offer&&!root->locked&&!c.incoming){c.stage=LeaveMail;c.since=now;}
 else c={};
 resumeView();
 dirty=true;
}

void startAudio(){
 auto& c=root->call;
 if(pocketboard::classic())c.ptt=true;
 if(audio::alarming()){localEnd(true);return;}
 if(voice50::mode()==V::Call&&voice50::elapsed()){
  c.stage=Live;dirty=true;return;
 }
 if(now-c.since>=1600){
  localEnd(true);
  if(!root->locked)toast("Audio unavailable");
  return;
 }
 if(voice50::active()||int32_t(now-c.nextAudio)<0||!net50::connected())return;
 if(c.attempts)stageCall();
 c.nextAudio=now+std::min(320u,80u<<std::min(2u,unsigned(c.attempts)));
 ++c.attempts;
 if(voice50::start(V::Call,c.id,c.volume)&&voice50::elapsed()){
  c.stage=Live;dirty=true;
 }
}
void hangup(){
 if(!root)return;
 localEnd(true);
}
void spaceHeld(bool held){
 if(!root)return;
 auto& c=root->call;
 if(c.stage!=Live||!c.ptt||c.held==held)return;
 c.held=held;voice50::mute(c.muted||!held);dirty=true;
}
void overlayKey(int k){
 auto& c=root->call;
 if(k=='a'||k=='A')k=13;
 if(k==27){localEnd(true);return;}
 if(c.stage==Live){
  if((k=='p'||k=='P')&&!pocketboard::classic()){c.ptt=!c.ptt;c.held=false;voice50::mute(c.ptt||c.muted);}
  else if(k=='m'||k=='M'){c.muted=!c.muted;voice50::mute(c.muted||(c.ptt&&!c.held));}
  else if(k==UP||k==DOWN){c.volume=std::clamp(int(c.volume)+(k==UP?5:-5),0,100);voice50::volume(c.volume);}
 }else if(k==13){
  if(c.stage==Inbound&&now-c.since>=250){
   stageCall();
   if(command(net50::Answer,c.peer,c.id)){c.stage=Answering;c.since=now;stopSound();}
  }else if(c.stage==Replay&&!root->locked&&pin()){
   uint32_t peer=c.peer;
   for(unsigned i=0;i<info().nlog;i++)if(info().log[i].peer==peer&&info().log[i].id==c.id){info().log[i].unread=0;changed();break;}
   c={};startCall(peer);
  }else if(c.stage==LeaveMail&&!root->locked){
   auto peer=c.peer;c={};
   if(!voice50::present()){toast("Insert a microSD card");return;}
   dispatch(Phone,Record,peer);
  }
 }
 dirty=true;
}
void presentMissed(uint32_t id,uint32_t peer){
 if(quietMode())return;
 if(root->call.stage&&root->call.stage!=Replay)return;
 auto p=person(peer);
 auto& c=root->call;c={};c.stage=Replay;c.id=id;c.peer=peer;c.since=now;
 copy(c.name,sizeof c.name,p?p->name():"Missed call");
 dirty=true;
}
void receiveCall(const net50::Event& e){
 auto& c=root->call;
 if(e.kind==net50::Offer){
  if(c.stage==Inbound&&c.id==e.id)return;
  auto p=person(e.peer);
  if(!p||p->relation!=Approved||exclusive()||busyPage()||audio::alarming()){
   command(net50::End,e.peer,e.id);return;
  }

  if(quietMode()){
   command(net50::End,e.peer,e.id);
   for(int i=0;i<info().nlog;++i){
    const auto& l=info().log[i];if(l.peer==e.peer&&l.id==e.id&&l.type<Mailbox)return;
   }
   recordLog(e.peer,e.id,e.time?e.time:utc(),0,0,Unanswered,true);return;
  }
  adaptive912::beforeOutput();
  stageCall();
  c={};c.stage=Inbound;c.id=e.id;c.peer=e.peer;c.incoming=true;c.since=now;c.volume=profile.volume;
  copy(c.name,sizeof c.name,p->name());
  c.ringPending=true;
  if(!command(net50::Ring,e.peer,e.id))localEnd(true);
 }else if(e.kind==net50::Calling){
  if(c.id&&c.id==e.id&&c.peer==e.peer)return;
  if(c.stage!=Connecting||c.peer!=e.peer){command(net50::End,e.peer,e.id);return;}
  c.id=e.id;c.stage=Waiting;
 }else if(c.stage&&c.peer==e.peer&&(!c.id||e.id==c.id)){
  if(e.kind==net50::Ringing&&c.stage==Waiting){
   stageCall();c.stage=Outbound;c.since=now;play(V::Ringback,0);
  }else if(e.kind==net50::Active&&(c.stage==Answering||c.stage==Outbound||c.stage==Waiting)){
   stopSound();stageCall();c.stage=StartingAudio;c.since=c.accepted=c.nextAudio=now;c.id=e.id;c.lost=0;
  }else if(e.kind==net50::Ended&&c.stage<=Live){
   bool offer=c.stage<StartingAudio&&!c.incoming&&strcmp(e.text,"cancelled");
   localEnd(false,offer);
  }else if(e.kind==net50::Quality){
   copy(c.warning,sizeof c.warning,e.text);c.qualityAt=now;
  }
 }
 dirty=true;
}
void beginRecording(View& v,bool mail){
 if(!voice50::present()){toast("Insert a microSD card");return;}
 if(!draft(v))return;
 stopSound();
 uint32_t id=unique();
 if(!voice50::start(V::Record,id,profile.volume)){toast("Microphone unavailable");return;}
 screen(Record);v.mail=mail;v.media=id;v.seconds=0;
}
void stopRecording(View& v){
 stopSound();
 auto n=voice50::size(v.media);
 if(!n){toast(voice50::elapsed()<120?"Recording too short":"Recording not saved");screen(List);return;}
 v.seconds=std::min<uint32_t>(60,(n+voice50::frameBytes*50-1)/(voice50::frameBytes*50));
 screen(Review);
}
void listen(uint32_t peer,uint32_t id,uint32_t local,bool mail){
 auto& v=view();
 if(!voice50::present()){toast("Insert a microSD card");return;}
 stopSound();
 if(voice50::size(local)){
  if(voice50::start(V::Play,local,profile.volume)){
   v.media=local;v.mail=mail;
   if(mail){
    command(net50::Read,peer,id,1);
    for(int i=0;i<info().nlog;i++)if(info().log[i].id==id&&info().log[i].peer==peer&&info().log[i].type==Mailbox){
     info().log[i].unread=0;changed();break;
    }
   }
   dirty=true;
  }else toast("Playback unavailable");
 }else if(online()&&command(net50::Download,peer,id,local)){
  v.busy=true;v.download=id;v.joining=now;v.media=local;v.mail=mail;
 }
}
void bulletin(const Person& p,DeskNotice::Kind kind,uint32_t mark=0){
 if(quietMode())return;

 adaptive912::beforeOutput();
 if(blank){
  deskNotice.show(kind,p.username,root->locked,p.id,mark);
 }else if(!root->locked){
  const auto limit=timeouts[profile.timeout];
  if(limit&&now-lastKey>=limit)wake(true);
  const char* what=kind==DeskNotice::Friend?"Friend request from ":kind==DeskNotice::Mail?"Voicemail from ":"One new message from ";
  char line[42];snprintf(line,sizeof line,"%s%.20s",what,p.username);
  notify(apps::Notices::communications,line,apps::Priority::Action);
 }
 if(!exclusive()&&!audio::alarming()&&(!root->chirpAt||now-root->chirpAt>2000)){
  root->cue.request(info().chirp);root->chirpAt=now;
 }
}
#include "Recovery54.inc"
void incoming(const net50::Event& e){
 auto p=person(e.peer);

 if(!p&&vault50::afterIdentityReset()){p=person(e.peer,true);if(p)changed(p);}
 if(!p||!e.id||(p->relation!=Approved&&!vault50::afterIdentityReset())){
  root->failed=true;return;
 }
 bool visible=p->relation==Approved;
 if(e.op==net50::Voicemail){
  for(int i=0;i<info().nlog;i++){
   auto& l=info().log[i];
   if(l.peer!=p->id||l.id!=e.id||l.type<Mailbox)continue;
   if(l.archived&&!e.retry){
    l.archived=0;l.unread=1;changed();if(visible)bulletin(*p,DeskNotice::Mail);
   }
   return;
  }
  recordLog(p->id,e.id,e.time,unique(),atoi(e.text),e.retry?LeftMail:Mailbox,!e.retry);
  if(visible&&!e.retry)bulletin(*p,DeskNotice::Mail);
  return;
 }
 if(e.id<=(e.retry?p->sentThrough:p->received))return;
 auto& s=root->shot;
 if(s.phase.load()){root->failed=true;return;}
 void* data=malloc(sizeof(Leaf));
 if(!data&&root->posts.get()){discardPosts();data=malloc(sizeof(Leaf));}
 if(!data){native04::pressure(sizeof(Leaf)+2048);root->failed=true;return;}
 auto& a=*new(data) Arrival{};
 a.owner=root->owner;a.peer=p->id;a.next=p->next;a.recovered=p->recovered();
 a.slot=p->index(p->next);a.scan=(a.slot+99)%100;
 if(a.recovered&&!e.retry)a.remaining=std::min(100u,p->next);
 a.item.id=e.id;a.item.at=e.time;a.item.own=e.retry!=0;
 if(e.op==net50::Voice){a.item.audio=1;a.item.local=unique();}
 copy(a.item.body,sizeof a.item.body,e.text);

 const int first=(a.remaining?a.scan:a.slot)/5;
 if(root->postPeer==a.peer&&root->postPage==first){
  a.bucket=*root->posts.get();a.loaded=first;
 }
 s.data=data;s.bytes=sizeof(Leaf);s.bit=0;s.phase.store(1);
#if POCKET_SHARED_IO
 if(!storage04::jobs.post(storage04::Comms,writeWorker)){s.ok=false;s.phase.store(2);}
#else
 writeWorker(nullptr);
#endif
}

static void publishArrival(Arrival& a,bool ok){
 auto p=person(a.peer);
 const bool here=inThread()&&view().peer==a.peer;
 if(here&&a.miss){view().shown=0;dirty=true;}
 if(!ok||!p||root->owner!=a.owner||p->next!=a.next||
    p->recovered()!=a.recovered||p->index(p->next)!=a.slot){
  root->failed=true;
  if(!root->locked)toast("Message storage unavailable");
  return;
 }
 if(a.exists){

  p->received=a.item.id;
 }else{
  const bool cached=root->postPeer==a.peer&&root->postPage==a.slot/5;
  const bool visible=here&&(a.miss||(!view().scroll&&!view().wrap));
  if(cached||(visible&&root->posts.ready())){
   *root->posts.get()=a.bucket;root->postPeer=a.peer;root->postPage=a.slot/5;
  }
  indexPost(*p,a.item);
 }
 if(!a.item.own)p->unread=std::min(100,int(p->unread)+1);
 changed(p);root->saveAt=now;
 if(a.item.own||p->relation!=Approved)return;

 const uint32_t mark=a.exists?p->next-((a.slot+99u-a.scan)%100u):p->next;
 if(here&&!root->locked){
  auto& v=view();
  if(v.scroll||v.wrap){if(!a.exists)v.scroll++;}
  else{

   if(!a.exists&&!root->typing.other&&root->typing.bubble==a.peer)root->typing.dismiss();
   v.firstRead=now+250;
  }
  if(blank)bulletin(*p,DeskNotice::Text,mark);
 }else bulletin(*p,DeskNotice::Text,mark);
}

static void detach(uint32_t peer){
 if(!peer)return;
 if(root->call.peer==peer)localEnd(false);
 if(root->restore.peer==peer)restoreNext();
 if(root->routePeer==peer){root->routePeer=0;root->route=List;}
 if(root->linkPeer==peer)root->linkPeer=0;
 if(root->typing.mine==peer)root->typing.mine=0;
 if(root->typing.other==peer)root->typing.other=0;
 if(root->typing.bubble==peer)root->typing.dismiss();
 if(deskNotice.peer==peer)deskNotice={};
 else if(deskNotice.visiblePeer==peer){
  deskNotice.visiblePeer=deskNotice.visibleOrdinal=0;deskNotice.visibleRequest=false;
 }
 if(messageTrip.peer==peer)messageTrip={};
 cancelQueued(peer);
 bool logged=false;
 for(unsigned i=0;i<info().nlog;++i){
  auto& l=info().log[i];
  if(l.peer!=peer)continue;
  logged=true;
  if(l.unread){l.unread=0;changed();}
 }
 if(auto p=person(peer)){
  if(p->relation!=None||p->request||p->unread||p->slot||p->readPending||*p->label){

   if((p->relation==Pending||p->relation==Invited)&&!p->next&&!p->slot&&!logged)*p={};
   else{p->relation=None;p->request=p->unread=p->slot=0;p->readPending=0;p->label[0]=0;}
   changed(p);
  }
 }
 if(bannerRequest==peer){unreadNotice.clear();bannerRequest=0;}
 contacts::refreshProfiles=true;
 if(root->ui&&app(page.p)&&!air914::active()&&view().peer==peer){
  auto& v=view();
  switch(v.screen){
   case Record:case Review:stopSound();voice50::remove(v.media);break;
   case Conversation:draft(v);break;
   case BlockConfirm:case RequestView:case Identity:case RemoveConfirm:case FoundUser:case CallDetail:break;
   default:return;
  }
  v.peer=v.download=0;screen(List);
 }
}
void networkEvent(const net50::Event& e){
 if((e.op==net50::Block||e.op==net50::Unblock||e.op==net50::Blocks)&&
    (e.kind==net50::Success||e.kind==net50::Error)){
  if(e.op==net50::Block&&e.kind==net50::Success)detach(e.peer);
  contacts::blockReply(e);dirty=true;return;
 }
 if(e.op==net50::History||e.kind==net50::Archived||e.kind==net50::Restored){restoreEvent(e);return;}
 auto& c=root->call;
 auto v=root->ui&&app(page.p)&&!air914::active()?&view():nullptr;
 switch(e.kind){
 case net50::Offer:case net50::Calling:case net50::Ringing:case net50::Ended:
 case net50::Active:case net50::Quality:receiveCall(e);break;
 case net50::Missed:{
  for(int i=0;i<info().nlog;++i){
   auto& l=info().log[i];
   if(l.id==e.id&&l.peer==e.peer&&l.type<Mailbox)return;
  }
  recordLog(e.peer,e.id,e.time,0,0,Unanswered,true);
  if(c.stage==Inbound&&c.id==e.id)localEnd(false);
  presentMissed(e.id,e.peer);break;
 }
 case net50::Profile:
  if(strcmp(info().name,e.name)||strcmp(info().print,e.text)){
   copy(info().name,sizeof info().name,e.name);copy(info().print,sizeof info().print,e.text);changed();
  }
  if(v&&(v->screen==Username||v->screen==Invite||v->screen==ChangeName))screen(List);
  break;
 case net50::Friend:case net50::Incoming:case net50::Outgoing:{
  auto p=person(e.peer,true);
  if(!p){root->failed=true;toast("Address book full");break;}
  auto relation=e.kind==net50::Friend?Approved:e.kind==net50::Incoming?Pending:Invited;
  if(p->relation==relation&&!strcmp(p->username,e.name)&&!strcmp(p->fingerprint,e.text))break;
  bool fresh=p->relation!=relation;
  if(p->fingerprint[0]&&*e.text&&strcmp(p->fingerprint,e.text)){root->failed=true;toast("Contact key changed");break;}
  p->relation=relation;
  copy(p->username,sizeof p->username,e.name);
  if(*e.text)copy(p->fingerprint,sizeof p->fingerprint,e.text);
  if(fresh){
   p->request=relation==Pending;
   if(p->request)bulletin(*p,DeskNotice::Friend);
   if(relation==Approved&&!root->locked&&!quietMode())toast("Contact added");
  }
  changed(p);
  contacts::refreshProfiles=true;
  if(v&&v->peer==p->id&&(v->screen==RequestView||v->screen==FoundUser||v->screen==BlockConfirm))screen(List);
  break;
 }
 case net50::Found:
  if(!v||v->screen!=FindUser)break;
  v->busy=false;
  if(!e.peer){toast("Username not found");break;}
  if(e.peer==net50::self()){toast("This is your username");break;}
  v->peer=e.peer;copy(v->account,sizeof v->account,e.name);
  copy(v->foundPrint,sizeof v->foundPrint,e.text);screen(FoundUser);break;
 case net50::Removed:
  if(e.op==net50::Deny&&v&&v->peer==e.peer&&v->screen==RequestView&&!root->locked)
   toast(net50::supportsBlocks()?"No repeat requests for 7 days":"Request declined");
  detach(e.peer);break;
 case net50::TypingPulse:{
  if(!v||root->locked||blank||!inThread()||v->peer!=e.peer||c.stage)return;
  auto p=person(e.peer);
  if(!p||p->relation!=Approved)return;
  root->typing.other=e.id?e.peer:0;root->typing.seenAt=now;dirty=true;break;
 }
 case net50::Message:
  if(root->typing.other==e.peer){root->typing.other=0;dirty=true;}
  incoming(e);break;
 case net50::Delivered:case net50::Seen:
  if(auto p=person(e.peer)){
   bool update=e.id>p->delivered||(e.kind==net50::Seen&&e.id>p->seen);
   p->delivered=std::max(p->delivered,e.id);if(e.kind==net50::Seen&&!e.local)p->seen=std::max(p->seen,e.id);
   if(update)changed(p);
  }
  break;
 case net50::Downloaded:
  if(v&&v->busy&&v->download==e.id){v->busy=false;v->download=0;if(!c.stage)listen(e.peer,e.id,v->media,v->mail);}
  break;
 case net50::Success:
  if(e.op==net50::Text||e.op==net50::Voice||e.op==net50::Voicemail)sent(e);
  if(e.op==net50::Read)if(auto p=person(e.peer))if(p->readPending&&p->readPending<=e.id&&!e.local){p->readPending=0;changed(p);}
  if(v&&e.op==net50::Register)screen(List);
  if(v&&e.op==net50::Request&&v->screen==FoundUser){screen(List);toast("Request sent");}
  if(v&&e.op==net50::Deny&&v->screen==RequestView)screen(List);
  if(v&&e.op==net50::Rename&&v->screen==ChangeName)screen(List);
  break;
 case net50::Error:
  if(e.op==net50::Call||e.op==net50::Answer||e.op==net50::Ring)localEnd(false);
  if(e.local&&e.local==root->flight){
   root->flight=0;root->retryAt=now+(e.retry?std::min(e.retry,86400u)*1000:15000);
  }
  if(v){v->busy=false;v->download=0;}
  if(e.retry&&e.op==net50::Register){
   root->limit=now+std::min(e.retry,1728000u)*1000;
   if(v)screen(RateLimit);
  }else if(v&&e.op==net50::Register&&(v->screen==Username||v->screen==Invite)){
   if(strcasestr(e.text,"invite"))screen(Invite);
   copy(v->status,sizeof v->status,*e.text?e.text:"Try again");
  }else if(!root->locked)toast(*e.text?e.text:"Try again");
  break;
 }
 dirty=true;
}
bool linking(){return root&&root->linkPeer&&page.p==Contacts;}

static_assert(Rows*Pages==contactbook::maxEntries&&contactbook::maxEntries<127);
constexpr uint8_t hiddenCard=127;
bool profilesReady(){return !net50::self()||(root&&root->pinned);}
void cancelLink(){if(root)root->linkPeer=0;contacts::refreshProfiles=true;}
static bool visibleProfile(const Person* p){
 return p&&p->id&&p->relation==Approved&&!p->slot&&*p->username&&*p->fingerprint;
}
const char* profileAt(unsigned index,uint32_t* id){
 if(!root||!root->pinned||index>=unsigned(info().pages)*Rows)return nullptr;
 const auto& p=root->leaves[index/Rows].get()->peers[index%Rows];
 if(!visibleProfile(&p))return nullptr;
 if(id)*id=p.id;
 return p.username;
}
void hideProfile(uint32_t id){
 auto p=person(id);
 if(!visibleProfile(p))return;
 p->slot=hiddenCard;changed(p);contacts::refreshProfiles=true;
}
uint8_t slotOf(const contactbook::Entry& e){return uint8_t(e.slot|(e.sd?128:0));}
Person* paired(uint8_t slot){
 if(!slot||!root||!root->pinned)return nullptr;
 for(int i=0;i<info().pages;++i)
  for(auto& p:root->leaves[i].get()->peers)if(p.id&&p.slot==slot&&p.relation==Approved)return &p;
 return nullptr;
}
uint32_t linkedPeer(const contactbook::Entry& e){
 auto p=paired(slotOf(e));
 return p?p->id:0;
}
const char* peerName(uint32_t id){
 auto p=person(id);
 return p&&(p->relation==Approved||p->relation==Pending)&&*p->username?p->username:nullptr;
}
void updatedEntry(const contactbook::Entry& e,bool removed,uint32_t peer){
 if(removed&&!hosts915::retireCard(slotOf(e)))toast("Cannot save server links");
 if(!net50::self()||!pin())return;
 auto p=paired(slotOf(e));
 if(!removed&&(peer||root->linkPeer)){

  auto link=person(peer?peer:root->linkPeer);
  if(!peer)cancelLink();
  if(!link||link->relation!=Approved)return;
  if((link->slot&&link->slot!=hiddenCard&&link->slot!=slotOf(e))||(p&&p!=link)){
   toast("Already linked");return;
  }
  p=link;p->slot=slotOf(e);
  if(!peer)toast("Contact linked");
 }
 if(p){
  contacts::refreshProfiles=true;
  if(removed){p->slot=hiddenCard;p->label[0]=0;}
  else copy(p->label,sizeof p->label,e.title);
  changed(p);
 }
}
bool connectEntry(const contactbook::Entry* e,contactbook::Book& b){
 auto p=person(root->linkPeer);if(!p||p->relation!=Approved)return false;
 if(e){updatedEntry(*e,false);return true;}
 if(b.size>=contactbook::maxEntries){toast("Address book full");return false;}
 b.existing=false;
 contactbook::clear(b.person);
 copy(b.person.name,sizeof b.person.name,p->username);
 return true;
}
static bool contactAction(Person* p,int k){
 if(!p)return false;
 if(!k)return true;
 if(k=='m'||k=='M')dispatch(Messages,Conversation,p->id);
 else if(k=='c'||k=='C')startCall(p->id);
 else if(k=='p'||k=='P')dispatch(Messages,Identity,p->id);
 else return false;
 return true;
}
bool actions(const contactbook::Entry& e,int k){
 return contactAction(paired(slotOf(e)),k);
}
bool profileAction(uint32_t id,int k){
 auto p=person(id);
 return visibleProfile(p)&&contactAction(p,k);
}
bool lookup(){
 if(!net50::registered()){toast("Join in Messages or Phone");return true;}
 if(!init()||!pin()){toast("Contacts busy");return true;}
 dispatch(Messages,FindUser,0);return true;
}
void contactsLink(uint32_t peer){
 auto p=person(peer);
 if(!p||p->relation!=Approved||(p->slot&&p->slot!=hiddenCard))return;
 root->linkPeer=peer;root->reportPeer=now;screen(List);openPage(Contacts,false);
}
bool back(){
 if(air914::active()){
  if(root&&root->wantSocial){root->wantSocial=0;dirty=true;return true;}
  return air914::back();
 }
 if(!root||!root->ui)return false;
 auto& v=view();
 if(v.screen==Servers)return server915::back(v);
 if(v.busy&&(v.screen==Username||v.screen==Invite)){
  net50::cancelJoin();
  v.busy=false;v.status[0]=0;dirty=true;
  return true;
 }
 if(v.busy){v.busy=false;v.download=0;}
 if(voice50::mode()==V::Play||voice50::mode()==V::Ring||voice50::mode()==V::Chirp)stopSound();
 switch(v.screen){
 case List:case Invite:case RateLimit:
  if(air914::sending()){toast("LoRa is still sending");return true;}
  return false;
 case Username:screen(Invite);break;
 case Record:case Review:
  stopSound();voice50::remove(v.media);
  if(!v.mail&&person(v.peer))openThread(*person(v.peer));else screen(List);
  break;
 case Conversation:
  if(v.mic||v.scroll||v.wrap){v.taps=0;v.composeAtEnd=v.mic=false;v.toEnd=false;v.pendingStep=v.slide=v.scroll=v.wrap=0;v.firstRead=now+200;}
  else{v.submit={};if(draft(v))screen(List);}
  break;
 case FoundUser:screen(FindUser);break;
 case FindUser:
  if(depth&&history[depth-1].p==Contacts)return false;
  screen(Address);break;
 case Identity:screen(Address);break;
 case ChangeName:screen(MyProfile);break;
 case RemoveConfirm:screen(Identity);break;
 case BlockConfirm:{int option=v.row;screen(RequestView);v.option=option;break;}
 default:screen(List);break;
 }
 return true;
}
void typeKey(View& v,int k,unsigned cap){
 int len=strlen(v.input),i=v.pos=std::clamp(v.pos,0,len);
 if(k==LEFT&&i){--v.pos;return;}
 if(k==RIGHT&&i<len){++v.pos;return;}
 if(k==HOMEKEY){v.pos=0;return;}
 if(k==ENDKEY){v.pos=len;return;}
 if(k==8&&i){--v.pos;memmove(v.input+i-1,v.input+i,len-i+1);}
 else if(k==DELKEY&&i<len)memmove(v.input+i,v.input+i+1,len-i);
 else if(k>=32&&k<127){
  if(unsigned(len)>=cap){toast("Field full");return;}
  memmove(v.input+i+1,v.input+i,len-i+1);v.input[i]=char(k);v.pos++;
  if(v.screen==Invite&&!v.showInvite)v.peekInvite=true;
 }else return;
 v.submit={};v.changed=true;v.touched=now;
}
bool setupKey(View& v,int k){
 if(v.busy)return true;
 v.status[0]=0;
 if(k!=13){typeKey(v,k,v.screen==Invite?net50::InviteMax:20);return true;}
 if(v.screen==Invite)hideInvite(v);
 contacts::trim(v.input);v.pos=strlen(v.input);
 if(!*v.input){toast(v.screen==Invite?"Enter invite code":"Enter username");return true;}
 if(v.screen==Invite&&!net50::self()){
  copy(v.invite,sizeof v.invite,v.input);
#ifdef POCKET_NATIVE_PAGING

  if(linked)native04::prepareLink(46*1024,11*1024);
#endif
  screen(Username);return true;
 }
 if(!linked){toast("Connect Wi-Fi first");return true;}
 if(v.screen==Invite)v.busy=command(net50::Register,0,0,0,"",v.input);
 else if(v.screen==Username){
  if(strspn(v.input,"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_")!=strlen(v.input)){
   copy(v.status,sizeof v.status,"Use letters, numbers or _");return true;
  }
  v.busy=command(net50::Register,0,0,0,v.input,v.invite);
 }
 else if(online())v.busy=command(v.screen==FindUser?net50::Search:net50::Rename,0,0,0,v.input);
 if(!v.busy)toast((v.screen==Username||v.screen==Invite)&&!net50::idle()?"Finishing previous request":"Try again");
 else v.joining=now;
 return true;
}
uint32_t personOrder(const Person& p){return p.at;}
constexpr uint32_t CallRef=0x80000000u;
static bool networkList(const View& v){
 return page.p==Messages&&v.screen==List&&cap914::radio();
}
void buildRows(View& v){
 v.n=0;
 if(!root->pinned)return;
 auto& b=info();
 const bool picker=v.screen==Address;
 if(picker||networkList(v))v.order[v.n++]=0;
 if((page.p==Phone||page.p==Inbox)&&!picker){
  for(unsigned i=0;i<b.nlog;i++){
   const auto& l=b.log[i];
   if(page.p==Inbox?!l.unread:v.mailList!=(l.type>=Mailbox))continue;
   v.order[v.n++]=CallRef|i;
  }
 }
 if(picker||page.p!=Phone)for(int i=0;i<b.pages;++i)for(auto& p:root->leaves[i].get()->peers){
  if(!p.id||p.relation==None)continue;

  if(!picker&&page.p==Inbox&&!p.unread&&p.relation!=Pending)continue;
  if(!picker&&page.p==Messages&&p.relation==Invited)continue;
  int j=v.n++;
  uint32_t rank=p.request?UINT32_MAX:personOrder(p);
  while(j>0&&v.order[j-1]&&!(v.order[j-1]&CallRef)){
   auto q=person(v.order[j-1]);if(!q||(q->request?UINT32_MAX:personOrder(*q))>=rank)break;
   v.order[j]=v.order[j-1];--j;
  }
  v.order[j]=p.id;
 }
 v.row=std::clamp(v.row,0,std::max(0,int(v.n)-1));
}
static void buildSocialList(View& v){
 buildRows(v);
 if(root->socialAnchor)
  for(int i=1;i<v.n;i++)if(v.order[i]==root->socialAnchor){v.row=i;break;}
}
void chooseRow(View& v){
 buildRows(v);
 if(!v.n){if(page.p!=Inbox)screen(Address);return;}
 auto ref=v.order[v.row];
 if(!ref){screen(networkList(v)?Address:FindUser);return;}
 if(ref&CallRef){
  auto i=ref&~CallRef;auto& log=info().log[i];
  v.peer=log.peer;v.logID=log.id;
  if(log.type!=Mailbox){log.unread=0;changed();}
  if(page.p==Inbox){dispatch(Phone,CallDetail,v.peer);if(page.p==Phone){view().row=i;view().logID=log.id;}}
  else screen(CallDetail,i);
  return;
 }
 auto p=person(ref);if(!p)return;
 v.peer=ref;
 if(p->relation==Pending){p->request=false;changed(p);screen(RequestView);return;}
 if(p->relation==Invited){toast("Request pending");return;}
 if(page.p==Phone)startCall(p->id);
 else if(page.p==Inbox)dispatch(Messages,Conversation,p->id);
 else openThread(*p);
}

struct ListPose {int top,focus;};
static constexpr uint32_t ListTime=151;
static bool phoneRows(const View& v){return page.p==Phone&&v.screen!=Address;}
static ListPose listPose(const View& v){
 const bool phone=phoneRows(v);
 const int pitch=phone?36:32,lines=phone||page.p==Inbox?2:3;
 const int end=std::max(0,int(v.n)-lines)*pitch;
 int top=std::clamp((v.row-1)*pitch,0,end),focus=v.row*pitch;
 const uint32_t age=now-v.listAt;
 if(v.listMotion&&profile.full&&age<ListTime){
  const int u=ListTime-age,den=ListTime*ListTime;
  auto blend=[&](int from,int to){
   int n=(from-to)*u*u;
   return to+(n+(n<0?-den/2:den/2))/den;
  };
  top=std::clamp(blend(v.topFrom,top),0,end);
  focus=std::clamp(blend(v.focusFrom,focus),0,std::max(0,int(v.n)-1)*pitch);
 }
 return {top,focus};
}
void listKey(View& v,int k){

 buildRows(v);
 if(k==9&&networkList(v)){
  root->socialAnchor=v.n?v.order[v.row]:0;
  air914::open();return;
 }
 if(k==13&&(v.previous==RequestView||v.previous==BlockConfirm)&&now-v.at<300){

  auto target=page.p==Messages&&v.n?person(v.order[v.row]):nullptr;
  if(!target||target->relation!=Approved||!target->unread)return;
 }
 if(page.p==Inbox){
  if(!v.n||(v.row==0&&k==UP))v.quietFocus=true;
  if(v.quietFocus){
   if(k==DOWN&&v.n){v.quietFocus=false;v.row=0;}
   if(k==13){
    profile.design^=dndBit;modified();lastSlide=v.switchAt=now;
    if(quietMode()){
     unreadNotice.clear();
     if(audio::messageAlert(root->cue.index))root->cue.index=-1;
     if(audio::messageAlert(audio::queued))audio::queued=-1;
    }
   }
   return;
  }
 }
 if(k==UP||k==DOWN){
  int dest=std::clamp(v.row+(k==UP?-1:1),0,std::max(0,int(v.n)-1));
  if(dest==v.row)return;
  auto from=listPose(v);
  v.row=dest;v.topFrom=from.top;v.focusFrom=from.focus;
  v.listMotion=profile.full;v.listAt=lastSlide=v.touched=now;return;
 }
 if(k==13){chooseRow(v);return;}
 if(v.screen==Address){
  if(k=='n'||k=='N')screen(FindUser);
  if(k=='p'||k=='P'){
   uint32_t id=v.order[v.row];if(!id)screen(MyProfile);
   else{v.peer=id;screen(Identity);}
  }
  return;
 }
 if(page.p==Inbox)return;
 if(k=='n'||k=='N')screen(Address);
 else if(k=='p'||k=='P')screen(MyProfile);
 else if(k=='s'||k=='S'){screen(SoundPick);v.option=page.p==Phone?info().ring:info().chirp;}
 else if(page.p==Phone&&(k==LEFT||k==RIGHT)){v.mailList=!v.mailList;v.listMotion=false;v.row=0;v.at=now;}
}
static bool visiblePacket(const Packet& m,const Person& p){
 if(m.peer!=p.id||m.op==net50::Voicemail)return false;
 auto& e=root->accepted;
 return m.local!=e.local||e.id>p.sentThrough;
}
int queued(Person& p){
 if(!root->more)return 0;
 int n=0;
 auto& q=*root->out.get();
 for(int i=0;i<q.count;i++)if(visiblePacket(q.rows[i],p))n++;
 return n;
}

constexpr int Pitch=13,Step=Pitch+10,ClipTop=17,ClipEnd=91;
static void duration(char* dst,unsigned sec);
static int threadLine(const char*& src,char* out){
 int len=0,word=0,x=0,wordWidth=0;
 const char* split=nullptr;
 while(*src&&len<54&&*src!='\n'&&*src!='\r'){
  const char* next=src;
  char c=displaytext::next(next);
  if(!c){src=next;continue;}
  const char ch[2]={*src=='\t'?' ':c,0};
  int w=width(ch,Nav);
  if(x+w>170)break;
  if(ch[0]==' '){word=len;split=next;wordWidth=x;}
  x+=w;out[len++]=ch[0];
  src=next;
 }
 if(*src=='\r'||*src=='\n'){
  if(*src++=='\r'&&*src=='\n')++src;
 }else if(*src){
  if(word&&*src!=' '){len=word;src=split;x=wordWidth;}
  while(*src==' ')++src;
 }
 out[len]=0;return x;
}

template<int N> static void compose(Fragment<N>& part,const Post& msg,int trailing=0,bool head=false){
 part={};part.own=msg.own;part.audio=msg.audio;part.wide=37;
 if(msg.audio){
  part.rows=1;
  duration(part.lines[0],std::clamp(atoi(msg.body),0,60));
  return;
 }
 const char* src=msg.body;
 char scratch[56];
 do{
  int w=threadLine(src,scratch);
  part.wide=std::max(int(part.wide),w+20);
  ++part.rows;
 }while(*src);
 part.first=head?0:std::max(0,int(part.rows)-trailing-(N==11?8:N));
 src=msg.body;
 for(int i=0;i<part.rows&&i<part.first+N;++i)
  threadLine(src,i<part.first?scratch:part.lines[i-part.first]);
}
static bool loadPost(Post& dst,Person& p,uint32_t mark){
 if(mark<=p.next){
  if(auto post=postAt(p,mark-1)){dst=*post;return true;}
 }else if(root->more){
  auto& q=*root->out.get();
  int i=0;
  for(int j=0;j<q.count;j++){
   auto& packet=q.rows[j];
   if(!visiblePacket(packet,p)||++i!=int(mark-p.next))continue;
   dst={};dst.audio=packet.op==net50::Voice;dst.own=1;dst.local=packet.local;
   copy(dst.body,sizeof dst.body,packet.body);return true;
  }
 }
 return false;
}
static int maxWrap(const View& v){

 return std::max(0,int(v.selected.rows)-(v.above.rows?1:5));
}

template<int N,int M> static void keepTail(Fragment<N>& dst,const Fragment<M>& src,int hidden=0){
 dst={};dst.rows=std::max(0,int(src.rows)-hidden);
 dst.wide=src.wide;dst.audio=src.audio;dst.own=src.own;
 dst.first=std::max(0,int(dst.rows)-N);
 for(int i=dst.first;i<dst.rows;i++){
  int j=i-src.first;
  if(j>=0&&j<M)memcpy(dst.lines[i-dst.first],src.lines[j],sizeof(dst.lines[0]));
 }
}

static void threadView(View& v,Person& p){
 const int waiting=queued(p);
 const int total=waiting+std::min(100u,p.next);
 v.scroll=std::clamp(v.scroll,0,std::max(0,total-1));
 const uint32_t mark=p.next+waiting-v.scroll;
 const int older=total-v.scroll-1;
 if(v.shown!=p.id||v.ordinal!=mark||v.queued!=(mark>p.next)){
  bool up=v.shown==p.id&&mark+1==v.ordinal;
  bool down=v.shown==p.id&&mark==v.ordinal+1;
  if(up){
   v.next2={};v.next2.rows=v.below.rows;v.next2.wide=v.below.wide;
   v.next2.audio=v.below.audio;v.next2.own=v.below.own;
   memcpy(v.next2.lines,v.below.lines,sizeof v.next2.lines);
   compose(v.below,v.focus,0,true);
  }else if(down){
   v.below={};v.next2={};
   keepTail(v.previous4,v.previous3);keepTail(v.previous3,v.previous2);
   keepTail(v.previous2,v.above);keepTail(v.above,v.selected);
  }else{
   v.below={};v.next2={};
  }
  if(!down){

   int remaining=ClipEnd-ClipTop+43-Step;
   auto read=[&](auto& part,int distance,const auto& cached){
    part={};
    if(older<distance||remaining<=0)return;
    if(up&&cached.rows&&!cached.first)keepTail(part,cached);
    else if(loadPost(v.focus,p,mark-distance))compose(part,v.focus);
    remaining-=10+Pitch*part.rows;
   };
   read(v.above,1,v.previous2);read(v.previous2,2,v.previous3);
   read(v.previous3,3,v.previous4);
   v.previous4={};
   if(older>=4&&remaining>0&&loadPost(v.focus,p,mark-4))compose(v.previous4,v.focus);
  }
  v.shown=p.id;v.ordinal=mark;v.focus={};v.queued=mark>p.next;v.hidden=-1;
  if(!total){v.selected={};v.wrap=0;return;}
  if(!loadPost(v.focus,p,mark)){v.focus={};v.selected={};v.shown=0;return;}
 }

 if(older<4)v.previous4.rows=0;
 if(older<3)v.previous3.rows=0;
 if(older<2)v.previous2.rows=0;
 if(older<1)v.above.rows=0;
 if(total&&v.hidden!=v.wrap){
  compose(v.selected,v.focus,v.wrap);
  int clamped=std::clamp(v.wrap,0,maxWrap(v));
  if(clamped!=v.wrap){v.wrap=clamped;compose(v.selected,v.focus,v.wrap);}
  v.hidden=v.wrap;
 }
}
static int threadOffset(const View& v){
 const unsigned t=now-v.slideAt;
 const int duration=v.duration;
 if(!profile.full||!v.slide||t>=v.duration)return 0;
 const int u=duration-int(t);

 const int den=duration*duration;
 const int n=v.slide*u*(u+duration);
 return (n+(n<0?-den:den))/(2*den);
}
static void moveThread(View& v,Person& p,int direction){
 threadView(v,p);
 const int remaining=threadOffset(v);
 if(direction*remaining>17){
  v.pendingStep=std::clamp(int(v.pendingStep)+direction,-6,6);return;
 }
 int by=0;
 if(direction<0&&v.wrap<maxWrap(v)){
  int n=std::min(2,maxWrap(v)-v.wrap);v.wrap+=n;by=-Pitch*n;
 }else if(direction>0&&v.wrap){
  int n=std::min(2,v.wrap);v.wrap-=n;by=Pitch*n;
 }else if(direction<0&&v.scroll+1<queued(p)+int(std::min(100u,p.next))){
  ++v.scroll;v.wrap=0;by=-Step;
 }else if(direction>0&&v.scroll){
  --v.scroll;v.wrap=0;threadView(v,p);v.wrap=maxWrap(v);by=Step;
 }
 if(by){
  threadView(v,p);
  v.slide=profile.full?remaining+by:0;

  v.duration=v.toEnd?(v.scroll||v.wrap?47:106):137;
  v.slideAt=lastSlide=now;dirty=true;
 }
 if(!v.scroll&&!v.wrap){v.toEnd=v.composeAtEnd=false;v.firstRead=now+200;}
}
bool holdLatest(){
 if(!inThread())return false;
 auto& v=view();
 if((v.scroll||v.wrap)&&!v.toEnd){
  v.mic=false;v.pendingStep=0;v.toEnd=true;
  if(!profile.full){v.scroll=v.wrap=v.slide=0;v.firstRead=now+200;v.toEnd=v.composeAtEnd=false;}
  dirty=true;
 }
 return true;
}

bool repeatDown(uint32_t held){
 if(!inThread())return false;
 auto& v=view();v.taps=0;
 if(held>=2200)return holdLatest();
 v.keyRepeat=true;v.tapAt=now;return false;
}
static void scrollTick(View& v){
 if(v.slide){
  dirty=true;
  if(!profile.full||now-v.slideAt>=v.duration)v.slide=0;
 }
 if(!v.pendingStep&&!v.toEnd)return;
 if(v.toEnd&&v.slide&&now-v.slideAt<29)return;
 const int dir=v.toEnd?1:v.pendingStep<0?-1:1;
 if(dir*threadOffset(v)>17)return;
 if(v.pendingStep)v.pendingStep-=dir;
 auto p=person(v.peer);
 if(!p){v.pendingStep=0;v.toEnd=false;return;}
 moveThread(v,*p,dir);
}
void conversationKey(View& v,int k){
 auto p=person(v.peer);if(!p||p->relation!=Approved){screen(List);return;}
 threadView(v,*p);
 const bool repeat=v.keyRepeat&&now==v.tapAt;
 v.keyRepeat=false;
 if(k!=DOWN||repeat||now-v.tapAt>330)v.taps=0;
 if(k==UP||k==DOWN){
  v.mic=false;
  if(k==DOWN&&v.toEnd)return;
  bool triple=false;
  if(k==DOWN&&!repeat){
   v.tapAt=now;
   if(++v.taps==3){v.taps=0;triple=true;}
  }
  v.toEnd=v.composeAtEnd=false;
  if((k==UP&&v.pendingStep>0)||(k==DOWN&&v.pendingStep<0))v.pendingStep=0;
  moveThread(v,*p,k==UP?-1:1);
  if(triple)holdLatest();
  return;
 }
 const bool typed=k>=32&&k<127;
 const bool edit=typed||k==8||k==DELKEY||k==HOMEKEY||k==ENDKEY;
 if(!v.mic&&(edit||(v.composeAtEnd&&(k==LEFT||k==RIGHT)))){

  if(v.scroll||v.wrap){v.composeAtEnd=true;holdLatest();}
  if(edit&&voice50::mode()==V::Play)stopSound();
  size_t oldLength=strlen(v.input);
  typeKey(v,k,480);
  if(net50::connected()&&oldLength!=strlen(v.input))
   root->typing.edit(v.peer,now,v.input[0]!=0,presence);
  return;
 }
 if(v.composeAtEnd&&k==13&&v.input[0]){

  submitText(v);
  return;
 }
 if(voice50::mode()==V::Play){
  if(k!=13)return;
  bool same=v.focus.local==v.media;stopSound();
  if(same||!v.focus.audio)return;
 }
 if(k==13&&v.focus.audio&&(v.scroll||!v.input[0])&&!v.mic){
  v.toEnd=v.composeAtEnd=false;v.pendingStep=0;
  if(!v.busy)listen(v.peer,v.focus.id,v.focus.local,false);return;
 }
 if(v.scroll||v.wrap){holdLatest();return;}
 v.toEnd=v.composeAtEnd=false;v.pendingStep=0;
 if(v.mic){
  if(k==RIGHT)v.mic=false;
  else if(k==13)beginRecording(v,false);
  return;
 }
 if(k==LEFT&&v.pos==0){v.submit={};v.mic=true;return;}
 if(k==13){if(v.input[0])submitText(v);return;}
 typeKey(v,k,480);
}

static constexpr int requestX[]={41,113,192};
static int requestFocus(const View& v){
 int x=requestX[v.option];
 uint32_t age=now-v.listAt;
 if(v.listMotion&&profile.full&&age<ListTime){
  int left=ListTime-age;
  x+=(v.focusFrom-x)*left*left/int(ListTime*ListTime);
 }
 return x;
}
void key(int k){
 if(air914::active()){if(!root->wantSocial)air914::key(k);return;}
 if(!root||!root->ui)return;
 auto& v=view();bool enter=k==13;
 if(v.screen==Invite){
  checkInvite(v,v.peekInvite||blank||root->locked);
  if(k==9&&M5Cardputer.Keyboard.keysState().shift){
   if(!v.busy&&!blank&&!root->locked){
    if(v.showInvite)hideInvite(v);
    else{v.showInvite=true;v.touched=now;dirty=true;}
   }
   return;
  }
 }
 if(server915::key(v,k))return;
 int step=k==LEFT||k==UP?-1:k==RIGHT||k==DOWN?1:0;
 auto p=person(v.peer);
 if(v.screen==Invite||v.screen==Username||v.screen==FindUser||v.screen==ChangeName){setupKey(v,k);return;}
 if(!root->pinned&&page.p!=Inbox)return;
 switch(v.screen){
 case List:case Address:listKey(v,k);break;
 case SoundPick:{
  const bool phone=page.p==Phone;
  if(step){v.option=(v.option+4+step)%4;play(phone?V::Ring:V::Chirp,v.option);v.touched=now;}
  if(enter){stopSound();(phone?info().ring:info().chirp)=v.option;changed();screen(List);}
  break;
 }
 case MyProfile:case Identity:{
  if(v.screen==MyProfile&&(k=='e'||k=='E')){screen(ChangeName);copy(v.input,sizeof v.input,info().name);v.pos=strlen(v.input);}
  else if(v.screen==Identity&&p&&p->relation==Approved){
   if(enter&&(!p->slot||p->slot==hiddenCard))contactsLink(v.peer);else if(k==8||k==DELKEY)screen(RemoveConfirm);
  }
  break;
 }
 case RemoveConfirm:if(enter&&online())command(net50::Remove,v.peer);break;
 case BlockConfirm:
  if(!p||p->relation!=Pending){screen(List);break;}
  if(enter&&online()&&contacts::requestBlock(v.peer))screen(List);
  break;
 case RequestView:
  if(!p||p->relation!=Pending){screen(List);break;}
  if(v.busy)break;
  if((k=='b'||k=='B')||(enter&&v.option==2)){screen(BlockConfirm,v.option);break;}
  if(step){
   v.focusFrom=requestFocus(v);v.listAt=now;v.listMotion=profile.full;
   v.option=(v.option+step+3)%3;
  }
  if(enter&&online()){
   v.busy=command(v.option?net50::Deny:net50::Accept,v.peer);v.joining=now;
   if(!v.busy)toast("Try again");
  }
  break;
 case FoundUser:
  if(enter&&online()&&!v.busy){
   if(p&&p->relation==Approved){screen(Identity);break;}
   if(p&&p->relation==Pending){screen(RequestView);break;}
   v.busy=command(net50::Request,v.peer);v.joining=now;
  }
  break;
 case CallDetail:{
  if(v.row>=info().nlog){screen(List);break;}
  auto& l=info().log[v.row];
  if(l.type>=Mailbox&&enter){
   if(voice50::mode()==V::Play)stopSound();
   else if(!v.busy)listen(l.peer,l.id,l.local,true);
  }else if(enter||k=='c'||k=='C')startCall(l.peer);
  break;
 }
 case Conversation:conversationKey(v,k);break;
 case Record:if(enter)stopRecording(v);break;
 case Review:
  if(k=='p'||k=='P'){
   if(voice50::mode()==V::Play)stopSound();
   else voice50::start(V::Play,v.media,profile.volume);
  }else if(enter){
   stopSound();
   if(enqueue(v,v.mail?net50::Voicemail:net50::Voice)){
    if(v.mail||!p)screen(List);else openThread(*p);
   }
  }
  break;
 default:break;
 }
}
#include "ServerSwitch915.inc"
void tick(bool locked,bool busyFrame=false,bool deferChime=false){
 if(root&&root->ui&&view().screen==Invite)checkInvite(view(),locked||blank||root->call.stage);
 if(hostBusy()){tickHost915();return;}
 if(air914::running()){
  const bool hold=!root->ui||root->call.stage||
      (!air914::sending()&&(messageTrip.pending||(!air914::foreground()&&blank)));
  air914::tick(hold);
  if(!hold&&root->wantSocial&&int32_t(now-root->wantSocial)>=0)openSocial();
 }
 if(!vault50::key()||!storage::ready())return;
 if(!root&&!net50::self()&&!net50::pending())return;
 if(!init())return;
 root->locked=locked;
 const bool resumeReads=root->readsPending&&net50::connected()&&
     (!root->online||!root->lastIO||now-root->lastIO>=12000);
 if(net50::self()&&(!root->loaded||(net50::pending()&&!net50::hintsOnly())||page.p==Contacts||resumeReads||
     (root->more&&(root->accepted.local||net50::connected())&&
      (!root->retryAt||int32_t(now-root->retryAt)>=0)))&&!pin())return;
 if(root->linkPeer&&page.p!=Contacts&&!contacts::busy()&&root->reportPeer&&now-root->reportPeer>5000)root->linkPeer=0;
 if(page.p==Contacts)root->reportPeer=now;
 const bool onlineNow=net50::connected();
 if(root->online!=onlineNow)dirty=true;
 if(!root->online&&onlineNow)root->lastIO=0;
 root->online=onlineNow;
 if(onlineNow)root->seenOnline=true;

 if(net50::pending()&&!root->receipt&&!root->shot.phase.load()){
  auto& budget=PocketScheduler::linkBudget;
  PocketScheduler::LinkInbox turn(budget.demand(),budget.remote(),busyFrame);
  uint32_t start=uint32_t(esp_timer_get_time());
  net50::Event e{};
  for(unsigned i=0;turn.next(i,uint32_t(esp_timer_get_time())-start)&&net50::poll(e);++i){
   if(!root->pinned&&e.kind!=net50::TypingPulse&&e.kind!=net50::Error&&(!net50::self()||!pin())){net50::receipt(false);continue;}
   root->failed=false;
   networkEvent(e);
   if(root->failed)net50::receipt(false);
   else if((root->changed||root->shot.phase.load())&&(e.kind==net50::Message||e.kind==net50::Incoming||e.kind==net50::Friend||e.kind==net50::Missed||e.kind==net50::Removed)){
    root->receipt=true;root->saveAt=now;break;
   }else net50::receipt(true);
  }
 }
 auto& c=root->call;
 if(c.stage){
  if(c.stage==StartingAudio)startAudio();
  else if(c.stage==Live){
   if(voice50::mode()!=V::Call){localEnd(true);if(!locked)toast("Audio unavailable");}
   else if(!net50::connected()){if(!c.lost)c.lost=now;else if(now-c.lost>10000)localEnd(true);}
   else c.lost=0;
  }else if(c.stage==Connecting&&now-c.since>16000)localEnd(true,true);
  else if(c.stage==Waiting&&now-c.since>120000)localEnd(true,true);
  else if(c.stage==Answering&&now-c.since>12000)localEnd(true);
  else if(c.stage==LeaveMail&&now-c.since>45000)localEnd(false);
  else if((c.stage==Inbound||c.stage==Outbound)&&now-c.since>64000){
   if(c.stage==Inbound){
    uint32_t peer=c.peer,id=c.id;localEnd(false);
    recordLog(peer,id,utc(),0,0,Unanswered,true);presentMissed(id,peer);
   }else localEnd(true,true);
  }
 }
 if(c.stage&&c.stage<=Live){
  if(root->postPage>=0)discardPosts();
 }else{
  resumeView();
  if(root->deferred&&app(page.p))open();
 }

 const bool enrolled=net50::registered();
 bool here=app(page.p)&&root->ui&&!air914::active();
 if(root->typing.mine||root->typing.other||root->typing.bubble){
  const uint32_t visible=here&&!c.stage&&!locked&&!blank&&inThread()&&net50::connected()?view().peer:0;
  if(root->typing.mine&&visible&&!view().input[0])root->typing.stop(presence);
  const bool latest=visible&&!view().scroll&&!view().wrap;
  if(root->typing.tick(visible,now,profile.full,presence,latest))dirty=true;
 }
 if(here){
  auto& v=view();
  if(v.listMotion){
   if(!profile.full||now-v.listAt>=ListTime)v.listMotion=false;
   dirty=true;
  }
  if(v.screen==CallDetail&&root->pinned&&v.logID){
   int i=0;for(;i<info().nlog;i++)if(info().log[i].id==v.logID&&info().log[i].peer==v.peer)break;
   if(i<info().nlog)v.row=i;else screen(List);
  }
  if(v.screen==RateLimit&&int32_t(now-root->limit)>=0)screen(Invite);
  if(v.screen==Record&&voice50::mode()!=V::Record)stopRecording(v);
  if(v.screen==SoundPick&&v.touched&&now-v.touched>=3500){stopSound();v.touched=0;}
  if(v.screen==Conversation&&!locked&&!c.stage&&!blank&&!messageTrip.pending){
   auto p=person(v.peer);
   if(v.submit.local)submitText(v,true);
   else if(v.changed&&now-v.touched>1800){draft(v);v.touched=now;}
   if(p&&p->unread&&!v.scroll&&!v.wrap&&int32_t(now-v.firstRead)>=0){
    p->unread=0;p->readPending=p->read=p->received;changed(p);root->lastIO=0;
   }
  }

  if(!enrolled&&net50::self()&&page.p!=Inbox&&!c.stage&&!locked&&!blank&&
     v.screen!=Servers&&v.screen!=Invite&&v.screen!=RateLimit&&v.screen!=Username&&v.screen!=Record&&
     v.screen!=Review&&!(v.screen==Conversation&&v.changed)&&!voice50::active())inviteForm();
  const bool joining=v.screen==Username||v.screen==Invite;
  if(v.busy&&joining&&!linked&&!enrolled){
   net50::cancelJoin();v.busy=false;copy(v.status,sizeof v.status,"Wi-Fi disconnected");dirty=true;
  }

  if(v.busy&&joining&&net50::phase()==net50::Phase::Reclaiming)v.joining=now;
  if(v.busy&&now-v.joining>(v.download?90000u:joining?28000u:18000u)){
   v.busy=false;
   if(joining){
    net50::cancelJoin();copy(v.status,sizeof v.status,"Timed out. Press Enter to retry");
   }else toast("Connection timed out");
   dirty=true;
  }
 }
 if(here&&view().screen==Conversation&&!locked&&!c.stage&&!blank)scrollTick(view());
 if((here||c.stage)&&now-root->drawAt>=35){
  if(c.stage||(here&&(now-view().at<230||view().busy||(root->flight&&view().queued)||(view().screen==Servers&&hostBusy())||view().screen==Record||view().screen==RateLimit||voice50::active())))dirty=true;
  root->drawAt=now;
 }
 if(root->flight&&(!net50::connected()||now-root->sentAt>70000)){root->flight=0;dirty=true;}
 if(root->accepted.local&&root->pinned&&!c.stage&&int32_t(now-root->retryAt)>=0&&
    !savingBusy()&&(root->shot.bit||!root->shot.phase.load()))
  finishAccepted();
 if(root->pinned&&!c.stage&&net50::connected()){
  pump();
  if(!root->lastIO||now-root->lastIO>=12000){
   root->lastIO=now;
   for(unsigned i=0;i<info().pages;i++)for(auto& p:root->leaves[i].get()->peers)
    if(p.id&&p.relation==Approved&&p.readPending)command(net50::Read,p.id,p.readPending);
  }
 }
 flush();
 if(root->receipt&&(root->failed||(!root->changed&&!root->shot.phase.load()))){
  net50::receipt(!root->failed);root->receipt=root->failed=false;
 }

 const bool transferring=here&&(view().busy||view().listMotion||
    (view().screen==Conversation&&(view().slide||view().pendingStep||view().toEnd)));

 if(c.stage==Inbound&&c.ringPending&&now-c.since>=150&&!audio::alarming()&&
    (now-c.since>=750||(!root->shot.phase.load()&&!root->changed&&
     !root->receipt&&!storage::busy()&&!net50::pending()))){
  c.ringPending=false;play(V::Ring,info().ring);
 }

 const bool alert=cuePending();
 const bool scansMayWait=alert&&millis()-root->cue.at>=480;
 root->cue.service(exclusive()||voice50::active(),
    root->shot.phase.load()||root->changed||root->receipt||net50::pending()||
    (!scansMayWait&&storage::busy())||(deferChime&&alert),
    transferring||root->flight||(root->more&&net50::connected()));
 if(enrolled&&!root->restore.done)restoreStep();
 if(!here&&!root->parkedCall&&page.p!=Contacts&&!c.stage&&!net50::pending()&&!root->deferred&&!root->restore.peer)parkIndex();
}

static int glide(uint32_t t){
 if(!profile.full||now-t>=176)return 0;
 float f=1-(now-t)/176.f;return int(13*f*f+.5f);
}
static void center(int y,const char* s,Face f,Color ink){contacts::fit(120,y,s,f,ink,215,1);}
static void clockText(char* dst,uint32_t at){
 if(!at){*dst=0;return;}
 auto total=int64_t(at)+profile.zone*60;
 int h=(total/3600)%24,m=(total/60)%60;
 if(profile.clock24)snprintf(dst,18,"%02d:%02d",h,m);
 else snprintf(dst,18,"%d:%02d %s",h%12?h%12:12,m,h<12?"AM":"PM");
}
static void duration(char* dst,unsigned sec){
 if(sec>=3600)snprintf(dst,20,"%u:%02u:%02u",sec/3600,sec/60%60,sec%60);
 else snprintf(dst,20,"%u:%02u",sec/60,sec%60);
}
static void wave(int y,Color ink,unsigned level,bool glideOnly=false){
 auto& s=scene;
 for(int i=-10;i<=10;i++){
  float phase=now*.009f+float(i)*.64f;
  auto f=(1-.052f*std::abs(i))*(.53f+.47f*sinf(phase));
  unsigned vol=glideOnly?62:level;
  int h=1+int(f*std::min(100u,vol)*.14f);
  s.box(119+5*i,y-h,3,h*2+1,ink,1);
 }
}
static void pill(int x,int y,int w,const char* label,bool selected){
 auto& s=scene;
 s.box(x,y-11,w,23,selected?s.accent:s.plate,8);
 contacts::fit(x+w/2,y,label,Nav,selected?s.focus:s.fg,w-7,1);
}
static void stamp(int x,int y,const char* title,const char* sub,const char* when,int weight,int count){
 auto& s=scene;
 const bool focus=weight>=8;
 auto body=focus?s.focus:s.fg,minor=focus?s.focus:s.muted;
 if(weight)s.box(x+5,y-14,226,29,mix(s.bg,s.accent,weight),8);
 const int cx=x+22;
 s.dot(cx,y,10,focus?s.focus:s.plate);
 if(!title){

  s.box(cx-6,y-1,13,3,s.accent,1);s.box(cx-1,y-6,3,13,s.accent,1);
  s.text(x+39,y,*sub?sub:"Add by username",Nav,body);
  return;
 }
 char letter[]={displaytext::initial(title),0};
 s.text(cx,y,letter,Bold,s.accent,18,1);
 const int badgeWidth=count>1?28:count?17:0;
 int text=(*when?122:185)-badgeWidth;
 contacts::fit(x+39,*sub?y-5:y,title,Nav,body,text);
 contacts::fit(x+39,y+6,sub,Mini,minor,184-badgeWidth);
 if(*when)s.text(x+222-badgeWidth,y-5,when,Mini,minor,62,2);
 if(count){
  if(count>1){
   char n[8];snprintf(n,sizeof n,"%d",std::min(99,count));
   s.box(x+201,y-6,23,13,focus?s.focus:s.accent,6);
   s.text(x+212,y,n,Mini,focus?s.accent:s.focus,20,1);
  }else s.dot(x+215,y,3,focus?s.focus:s.accent);
 }
}
static const char* const kindNames[]={"Outgoing call","Incoming call","Missed call","Declined","Voicemail","Left voicemail"};
static void listView(View& v){
 auto& s=scene;
 if(!root->pinned&&page.p!=Inbox){center(71,"No notifications",Body,s.muted);return;}
 buildRows(v);
 const bool picker=v.screen==Address,phone=page.p==Phone&&!picker;
 const int x=glide(v.at);
 if(phone){
  const char* title=v.mailList?"Voicemail":"Recent calls";
  s.text(12,30,title,Nav,s.accent,125);
  s.text(228,30,v.mailList?"<  Calls":"Voicemail  >",Mini,s.muted,95,2);
 }
 const bool inbox=page.p==Inbox;
 const bool toggle=inbox&&(v.quietFocus||!v.n);
 if(inbox){
  if(!v.n)v.quietFocus=true;
  auto on=quietMode();
  int slide=!v.switchAt||!profile.full?15:std::min(15u,(now-v.switchAt)/9);
  int q=on?slide:15-slide;
  auto plate=toggle?mix(s.plate,s.accent,3):s.plate;
  s.surface(7,23,226,28,9,plate,s.plate,toggle?s.accent:plate);
  s.text(16,37,"Do Not Disturb",Nav,s.fg,139);
  s.text(185,37,on?"On":"Off",Mini,on?s.accent:s.muted,32,2);
  s.box(193,29,32,17,mix(s.muted,s.accent,q),8);
  s.dot(201+q,37,6,rgb(0xffffff));
 }
 if(!v.n){
  if(inbox){center(83,"No notifications",Body,s.muted);s.hint("Enter = Toggle    Esc = Back");return;}
  if(phone&&v.mailList){center(72,"No voicemail",Body,s.muted);s.hint("Left = Calls");return;}
  pill(29,68,182,phone?"New call":"New message",true);
  s.hint("Enter = Contacts   S = Sound   P = Profile");return;
 }

 const int lines=phone||inbox?2:3,pitch=phone?36:32,base=phone?56:inbox?69:38;
 const int first=phone?41:inbox?54:23,last=first+pitch*lines-1;
 const auto pose=listPose(v);
 const int fixed=s.n;
 if(v.listMotion||(profile.full&&v.listAt&&now-v.listAt<ListTime+32))s.scrolling=true;
 for(int j=pose.top/pitch;j<v.n;++j){
  int y=base+j*pitch-pose.top;
  if(y-14>=last)break;
  if(y+14<first)continue;
  auto ref=v.order[j];
  int sel=toggle?0:std::max(0,15-(std::abs(j*pitch-pose.focus)*15+pitch/2)/pitch);
  char time[18]{};
  if(!ref){stamp(x,y,nullptr,networkList(v)?"New Conversation":"","",sel,0);continue;}
  if(ref&CallRef){
   auto& l=info().log[ref&~CallRef];auto p=person(l.peer);
   clockText(time,l.at);
   stamp(x,y,p?p->name():"Contact removed",kindNames[l.type],time,sel,l.unread);
  }else{
   auto p=person(ref);if(!p)continue;
   char subtitle[44];
   snprintf(subtitle,sizeof subtitle,"@%s",p->username);
   const char* sub=p->relation==Pending?"Friend request":p->relation==Invited?"Request sent":picker||!*p->preview?subtitle:p->preview;
   if(!picker)clockText(time,p->at);
   stamp(x,y,p->name(),sub,time,sel,picker?0:p->unread+p->request);
  }
 }
 if(pose.top%pitch){

  s.box(0,0,240,first,s.bg);
  s.box(0,last,240,135-last,s.bg);
  std::rotate(s.ops,s.ops+fixed,s.ops+s.n);
 }
 if(v.n>lines){
  int y=phone?43:inbox?56:25,h=phone?63:inbox?59:89,thumb=std::max(7,h*lines/v.n);
  s.box(234,y,2,h,s.plate,1);
  s.box(234,y+pose.focus*(h-thumb)/((v.n-1)*pitch),2,thumb,s.accent,1);
 }
 if(picker)s.hint("Enter = Select    P = Profile");
 else if(inbox)s.hint(toggle?"Enter = Toggle    Esc = Back":"Enter = Open    Esc = Back");
 else if(networkList(v)){
  if(air914::backgroundPaused())s.hint("Tab = Networks    LoRa paused");
  else if(auto n=air914::unread()){
   char hint[42];snprintf(hint,sizeof hint,"Tab = Networks    LoRa (%u)",std::min(n,99u));s.hint(hint);
  }else s.hint("Tab Networks   S Sound   P Profile");
 }else s.hint("N = New   S = Sound   P = Profile");
}
static void spinner(int x,int y){
 auto& s=scene;
 s.arc(x,y,6,2,0,360,s.plate);
 s.arc(x,y,6,2,profile.full?int((now/3)%360):280,230,s.accent);
}
static void writeView(View& v){
 auto& s=scene;
 bool invite=v.screen==Invite;
 bool renew=invite&&net50::self();
 auto title=renew?"Enter new invite":invite?"Join PocketOS":v.screen==Username?"Choose username":v.screen==FindUser?"Find a contact":"Change username";
 s.text(13+glide(v.at),36,title,Bold,s.fg,205);
 if(!renew&&(invite||v.screen==Username)){
  s.dot(212,36,3,invite?s.accent:s.plate);s.dot(223,36,3,invite?s.plate:s.accent);
 }
 char mask[net50::InviteMax+1];
 const bool visible=invite&&!v.busy&&!blank&&!root->locked&&inviteVisible(v);
 const bool shown=visible&&v.showInvite;
 if(visible)s.privateFrame=true;
 if(invite&&!shown){
  const auto n=std::min(sizeof mask-1,strlen(v.input));
  memset(mask,'*',n);mask[n]=0;
  if(visible&&v.pos>0&&size_t(v.pos)<=n)mask[v.pos-1]=v.input[v.pos-1];
 }
 const bool hint=invite&&!v.busy;
 contacts::fieldLine(69,invite&&!shown?mask:v.input,invite?"Invite code":"Username",true,v.pos,hint?103:0);
 if(hint)s.keys(221,69,shown?"Shift+Tab = Hide":"Shift+Tab = Show",s.accent,s.muted,99,2);
 if(v.busy){
  const char* label=renew?"Reconnecting":v.screen==FindUser?"Finding contact":v.screen==ChangeName?"Saving name":"Joining PocketOS";
  int x=(240-ui::width(label,Nav)-19)/2;
  spinner(x+6,101);
  s.text(x+19,101,label,Nav,s.fg,214);
 }else if(v.status[0])center(101,v.status,Mini,s.accent);
 else if((invite||v.screen==Username)&&hosts915::active())center(101,hosts915::domain(),Mini,s.muted);
 else center(101,!wifiOn?"Wi-Fi is off":!linked?"Connect Wi-Fi first":renew?"Keep your username and messages":invite?"One invite for Messages and Phone":"Letters, numbers and underscores",Mini,s.muted);
 s.hint(v.busy?"Esc = Cancel":renew?"Enter = Reconnect   Tab = Server":invite?"Enter = Next   Tab = Server   Esc = Back":v.screen==Username?"Enter = Join    Esc = Back":"Enter = Next    Esc = Back");
}

static void transferBar(int x,int y,int w,uint32_t id){
 auto& s=scene;
 int percent=net50::transferPercent(id);
 s.box(x,y,w,3,s.plate,1);
 if(percent>=0){
  int fill=(w*percent+50)/100;
  if(fill)s.box(x,y,fill,3,s.accent,1);
 }else{
  int d=w/4,t=profile.full?int((now/12)%(2*(w-d))):0;
  s.box(x+std::min(t,2*(w-d)-t),y,d,3,s.accent,1);
 }
}
template<int N> static void bubble(const Fragment<N>& b,int top,const View& v,bool selected){
 if(!b.rows)return;
 int bottom=top+b.rows*Pitch+6;
 if(top>=ClipEnd||bottom<=ClipTop)return;
 auto& s=scene;

 char audio[52];
 int w=b.wide;
 Face face=Nav;
 if(b.audio){
  bool playing=voice50::mode()==V::Play&&v.media==v.focus.local;
  bool loading=v.busy&&v.download&&v.media==v.focus.local;

  bool canPlay=!v.mic&&!v.composeAtEnd&&(v.scroll||!v.input[0]);
  const char* title=!selected?"Voice message":loading?"Downloading":playing?"Enter = Stop":
                    canPlay?"Enter = Play Voice Message":"Voice message";
  snprintf(audio,sizeof audio,"%s   %s",title,b.lines[0]);
  if(width(audio,Nav)>200)face=Mini;
  w=std::min(220,width(audio,face)+20);
 }
 int left=b.own?230-w:10;
 const int inside=std::min(bottom-ClipTop,ClipEnd-top);
 const Color fill=mix(s.bg,b.own?s.accent:s.plate,3*std::max(0,inside-2));
 s.box(left,std::max(0,top),w,std::min(103,bottom)-std::max(0,top),fill,8);
 int count=std::min(N,int(b.rows)-b.first);
 for(int i=0;i<count;i++){
  int mid=top+Pitch*(b.first+i)+10;
  int room=std::min(mid-ClipTop,ClipEnd-mid);
  if(room>3)s.text(left+10,mid,b.audio?audio:b.lines[i],face,
                   mix(fill,b.own?s.focus:s.fg,5*(room-3)),w-17);
 }
}
static void typingBubble(int top,int reveal){
 const int height=std::min(Pitch+6,ClipEnd-top);
 if(height<3||!reveal)return;
 auto& s=scene;

 const int fade=std::min((15*reveal+127)/255,2*(height-2));
 const int w=33+(10*reveal+127)/255;
 const Color fill=mix(s.bg,s.plate,fade);
 s.box(10,top,w,height,fill,std::min(8,height/2));
 if(height<8)return;
 const int dots=std::min(fade,2*(height-7));
 for(int i=0;i<3;++i){

  int t=int((now+1000u-i*125u)%1000u)-200;
  int pulse=profile.full?std::max(0,15-(t*t*15)/40000):0;
  int y=top+height/2+(profile.full?1-(pulse*3+7)/15:0);
  Color ink=mix(s.muted,s.accent,profile.full?4+11*pulse/15:11);
  s.dot(10+w/2+(i-1)*9,y,2,mix(fill,ink,dots));
 }
}
static void messageCard(View& v,Person& p){
 auto& s=scene;threadView(v,p);
 const auto& typing=root->typing;
 const int reveal=typing.bubble==p.id&&net50::connected()?typing.reveal():0;
 const int lift=(Step*reveal+127)/255;
 const int bottom=ClipEnd+v.wrap*Pitch+threadOffset(v)-lift;

 if(profile.full&&((reveal&&reveal<255)||v.slide||v.toEnd||(v.duration&&now-v.slideAt<uint32_t(v.duration)+32)))s.scrolling=true;
 auto& f=v.focus;int x=glide(v.at);
 if(v.ordinal){
  const int top=bottom-v.selected.rows*Pitch-6;
  int edge=top;
  auto prior=[&](const auto& part){
   if(part.rows){edge-=10+part.rows*Pitch;bubble(part,edge,v,false);}
  };
  prior(v.above);prior(v.previous2);prior(v.previous3);prior(v.previous4);
  bubble(v.selected,top,v,true);
  bubble(v.below,bottom+4,v,false);
  if(v.below.rows)bubble(v.next2,bottom+14+v.below.rows*Pitch,v,false);
 }
 if(reveal){

  if(!v.scroll)typingBubble(bottom+4,reveal);
  else if(v.scroll==1&&v.below.rows)typingBubble(bottom+14+v.below.rows*Pitch,reveal);
 }
 if(v.ordinal||reveal){
  s.box(0,0,240,ClipTop,s.bg);s.box(0,ClipEnd,240,104-ClipEnd,s.bg);
 }
 contacts::fit(11+x,9,p.name(),Nav,s.fg,138);
 char when[18];clockText(when,f.at);
 const bool online=net50::connected();
 const char* link=!wifiOn||!linked?"Offline":root->seenOnline?"Reconnecting":"Connecting";
 s.text(229,9,v.submit.local?"Saving...":online?when:link,Mini,s.muted,80,2);
 if(!v.ordinal)center(54,"Start a conversation",Body,s.muted);
 else{
  const bool sending=v.queued&&online&&root->flight==f.local;
  const char* footer=v.queued?(root->accepted.local==f.local?"Sent":sending?"Sending...":online?"Queued":
    !wifiOn?"Wi-Fi off":!linked?"Waiting for Wi-Fi":"Queued"):
    f.own?(f.id<=p.seen?"Read":f.id<=p.delivered?"Delivered":"Sent"):"";
  s.text(227,97,footer,Mini,s.muted,120,2);
  if(v.busy&&v.download)transferBar(123,96,49,v.media);
  else if(sending){
   if(f.audio)transferBar(123,96,49,f.local);
   else s.box(145+(profile.full?int((now/17)%37):0),95,9,2,s.accent,1);
  }
 }
 s.box(8,104,27,26,v.mic?s.accent:s.plate,9);
 auto mic=v.mic?s.focus:s.accent;
 s.box(19,109,5,10,mic,2);

 s.box(16,114,1,3,mic);s.box(26,114,1,3,mic);
 s.arc(21,116,6,2,90,180,mic);s.box(21,122,1,4,mic);s.box(18,125,7,1,mic);
 s.box(39,104,193,26,s.plate,9);
 if(v.mic){s.text(50,117,"Enter = Record",Nav,s.accent,168);return;}
 int start=std::max(0,v.pos-38);
 const auto tail=ui::fitSuffix(v.input+start,v.pos-start,Nav,167);
 if(*v.input)s.text(49,117,tail.first,Nav,s.fg,174);
 else s.text(50,117,"Message",Nav,s.muted,172);
 if(v.composeAtEnd||(!v.scroll&&!v.wrap))s.box(48+tail.pixels,110,1,14,s.accent);
}
static void identityView(View& v,Person* p){
 auto& s=scene;
 char t[32];
 bool self=v.screen==MyProfile;
 auto name=self?info().name:p?p->username:"";
 auto print=self?info().print:p?p->fingerprint:"";
 snprintf(t,sizeof t,"@%.20s",name);
 center(self?31:35,t,Bold,s.fg);
 if(self)center(46,hosts915::domain(),Mini,s.muted);
 center(self?58:55,"Identity fingerprint",Mini,s.accent);
 if(strlen(print)==64){
  for(int i=0;i<4;i++){
   for(int j=0;j<4;j++)memcpy(t+j*5,print+16*i+4*j,4);
   t[4]=t[9]=t[14]=' ';t[19]=0;
   center((self?70:68)+12*i,t,Mono,s.muted);
  }
 }
 s.hint(self?"E = Rename   S = Server   Esc = Back":
        !p||p->relation!=Approved?"Esc = Back":
        p->slot==hiddenCard?"Enter = Save contact    Del = Remove":
        p->slot?"Esc = Back    Del = Remove":"Enter = Link contact    Del = Remove");
}
static void decision(View& v,Person* p){
 auto& s=scene;bool found=v.screen==FoundUser,remove=v.screen==RemoveConfirm;
 const char* who=found?v.account:p?p->username:"";
 char t[32];snprintf(t,sizeof t,"@%.20s",who);
 if(v.screen==BlockConfirm){
  int dy=glide(v.at);
  center(39+dy,"Block this account?",Nav,s.muted);
  center(62+dy,t,width(t,contacts::face(Bold))<=215?Bold:Mono,s.fg);
  center(91+dy,"No calls, messages or requests",Nav,s.muted);
  s.hint("Enter = Block    Esc = Cancel");
  return;
 }
 if(v.screen==RequestView){
  int dy=glide(v.at)/2;
  contacts::avatar(23,43+dy,who,false);
  s.text(42,34+dy,"Friend request",Mini,s.accent);
  contacts::fit(42,51+dy,t,width(t,contacts::face(Bold))<=190?Bold:Mono,s.fg,190);
  if(v.busy){spinner(120,86);s.hint("Esc = Back");return;}
  static const char* const actions[]={"Accept","Decline","Block user"};
  static const char* const notes[]={"Add to your Address Book","No new requests from them for 7 days","Stop requests, calls and messages"};
  static constexpr int widths[]={66,70,80};
  int x=requestFocus(v);
  for(int i=0;i<3;i++){
   int centerX=requestX[i];
   int weight=std::max(0,15-std::abs(centerX-x)*15/60);
   int y=80+dy-weight/5;
   s.box(centerX-widths[i]/2,y-11,widths[i],23,mix(s.plate,s.accent,weight),8);
   contacts::fit(centerX,y,actions[i],Nav,weight>=8?s.focus:s.fg,widths[i]-8,1);
  }
  s.box(x-6,93+dy,13,2,s.accent,1);
  center(106+dy,v.option==1&&!net50::supportsBlocks()?"Decline this request":notes[v.option],Mini,s.muted);
  s.hint("Left/Right = Choose    Enter = Select");
  return;
 }
 center(40,remove?"Remove contact?":"Contact found",Nav,s.muted);
 center(63,t,Bold,s.fg);
 if(v.busy)spinner(120,93);
 else pill(23,94,194,remove?"Remove":p&&p->relation==Approved?"View profile":"Send request",true);
 s.hint("Enter = Select    Esc = Back");
}
static void soundsView(View& v){
 auto& s=scene;
 static constexpr const char* ring[]={"Classic","Aurora","Signal","Silent"};
 static constexpr const char* notes[]={"Drop","Chirp","Pulse","Silent"};
 center(38,page.p==Phone?"Ringtone":"Message sound",Nav,s.muted);
 center(62,page.p==Phone?ring[v.option]:notes[v.option],Bold,s.fg);
 s.text(30,62,"<",Bold,s.accent);s.text(202,62,">",Bold,s.accent);
 if(voice50::active())wave(93,s.accent,voice50::level(),true);
 else for(int i=0;i<4;i++)s.dot(102+i*12,94,i==v.option?3:2,i==v.option?s.accent:s.muted);
 s.hint("Left/Right = Preview    Enter = Save");
}
static void recording(View& v){
 auto& s=scene;char t[20];
 bool capture=v.screen==Record;
 center(37,capture?(v.mail?"Leave voicemail":"Voice message"):(v.mail?"Voicemail":"Voice message"),Nav,s.fg);
 wave(69,capture?rgb(0xff7369):s.accent,voice50::level(),false);
 duration(t,capture?voice50::elapsed()/1000:v.seconds);center(98,t,Bold,s.fg);
 if(capture){s.box(37,114,166,2,s.plate,1);s.box(37,114,std::min(166u,voice50::elapsed()*166u/60000),2,s.accent,1);}
 s.hint(capture?"Enter = Stop    Esc = Discard":"P = Play    Enter = Send    Esc = Discard");
}
#include "RadioChat914.inc"
#include "ServerView915.inc"
void draw(){
 if(air914::active()){
  if(root->wantSocial){center(64,"Opening Messages",Bold,scene.fg);scene.hint("Esc = Cancel");}
  else air914::draw();
  return;
 }
 auto& s=scene;
 if(!root||!root->ui){spinner(120,76);return;}
 auto& v=view();if(server915::draw(v))return;
 if(v.screen==MyProfile&&!root->pinned){spinner(120,76);return;}
 auto p=person(v.peer);
 switch(v.screen){
 case List:case Address:listView(v);break;
 case Invite:case Username:case FindUser:case ChangeName:writeView(v);break;
 case MyProfile:case Identity:identityView(v,p);break;
 case SoundPick:soundsView(v);break;
 case RequestView:case FoundUser:case RemoveConfirm:case BlockConfirm:decision(v,p);break;
 case Conversation:if(p)messageCard(v,*p);else center(65,"Contact unavailable",Body,s.muted);break;
 case Record:case Review:recording(v);break;
 case CallDetail:{
  if(!root->pinned||v.row>=info().nlog)break;
  auto& l=info().log[v.row];char t[20];
  center(37,kindNames[l.type],Nav,s.accent);
  center(59,p?p->name():"Contact removed",Bold,s.fg);
  if(v.busy)transferBar(55,82,130,v.media);
  else if(voice50::mode()==V::Play)wave(82,s.accent,voice50::level(),false);
  else{if(l.duration)duration(t,l.duration);else clockText(t,l.at);center(83,t,Nav,s.muted);}
  s.hint(l.type>=Mailbox?(voice50::mode()==V::Play?"Enter = Stop":"Enter = Play    C = Call"):"Enter = Call    Esc = Back");
  break;
 }
 case RateLimit:{
  uint32_t seconds=(root->limit-now+999)/1000;
  char t[32];snprintf(t,sizeof t,"Try again in %uh %02um",unsigned(seconds/3600),unsigned(seconds%3600/60));
  center(42,"Rate limited",Bold,s.fg);
  center(66,"Too many invite attempts",Nav,s.muted);center(91,t,Nav,s.accent);s.hint("Tab = Server    Esc = Back");break;
 }
 default:break;
 }
}
void drawOverlay(){
 if(!overlay())return;
 auto& c=root->call;
 auto& s=scene;
 s.n=s.used=s.filled=0;s.hasStatus=false;s.transition={};
 s.box(0,0,240,135,s.bg);
 int x=glide(c.since);
 bool active=c.stage==Live;
 const char* label=c.stage==Connecting?"Connecting to server":c.stage==Waiting?"Waiting for device":
  c.stage==Outbound?"Ringing":c.stage==Inbound?"Incoming call from":(c.stage==Answering||c.stage==StartingAudio)?"Connecting":
  c.stage==Replay?"Missed call":c.stage==LeaveMail?"No answer":c.lost?"Reconnecting":"Connected";
 center(15,label,Nav,s.muted);
 contacts::fit(120+x,39,c.name,Bold,s.fg,212,1);
 if(active){
  char t[32];duration(t,(now-c.accepted)/1000);
  center(61,t,Nav,s.accent);
  if(c.qualityAt&&now-c.qualityAt<5500)center(80,c.warning,Mini,s.fg);
  else if(voice50::unstable())center(80,"Connection unstable",Mini,s.fg);
  else if(c.muted)center(80,"Muted",Nav,s.muted);
  else if(c.ptt&&!c.held)center(80,"Hold Space to talk",Nav,s.fg);
  else wave(80,s.accent,voice50::level());
  s.box(45,101,150,3,s.plate,1);s.box(45,101,c.volume*150/100,3,s.accent,1);
  s.hint(pocketboard::classic()?"Space = Talk    M = Mute    Esc = End":
         c.ptt?"M = Mute    P = Hands-free    Esc = End":"M = Mute    P = PTT    Esc = End");
 }else if(c.stage==Replay||c.stage==Inbound||c.stage==LeaveMail){
  if(c.stage==Inbound)wave(67,s.accent,0,true);
  else center(66,c.stage==Replay?"Call back?":"Leave a voicemail?",Nav,s.muted);
  pill(11,99,105,c.stage==Inbound?"Esc = Decline":"Esc = Back",false);
  pill(122,99,107,c.stage==Inbound?"A = Answer":c.stage==Replay?"A = Call":"A = Record",true);
 }else{
  if(c.stage==Outbound)wave(75,s.accent,0,true);else spinner(120,77);
  s.hint("Esc = Cancel");
 }
}
}
