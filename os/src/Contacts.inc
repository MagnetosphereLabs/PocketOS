namespace access50 { static bool locked(); }
namespace comm50 {
 uint32_t linkedPeer(const contactbook::Entry&);
 const char* peerName(uint32_t);
 bool linking();
 bool connectEntry(const contactbook::Entry* e,contactbook::Book& b);
 void updatedEntry(const contactbook::Entry& e,bool removed,uint32_t peer=0);
 bool profilesReady();
 const char* profileAt(unsigned index,uint32_t* id=nullptr);
 bool profileAction(uint32_t id,int k);
 void hideProfile(uint32_t id);
 void cancelLink();
 bool actions(const contactbook::Entry& e,int k);
 bool lookup();
}
namespace contacts {
using namespace contactbook;
using namespace PShell;

static bool refreshProfiles=true;
static constexpr int profileBase=maxEntries;
static_assert(2*maxEntries<256,"One byte per contact row");
enum Mode:uint8_t { Browse,View,Form,TypingField,Discard,Delete,Share,Choose,CheckBlock,Blocked,CheckUnblock };
constexpr int BlockField=ShowQR+1,BlockedRow=255;
struct BlockPage {
 struct Row {uint32_t id;char name[21];};
 Row rows[6];
 uint32_t start,total,token;
 uint8_t count;
};
static_assert(net50::BlockPageSize==6);
static bool hasBlocks();
enum CardAction:uint8_t { WriteMessage,MakeCall,SeeProfile,EditCard,ExportCard,ActionCount };
struct State {
 Book book;
 Mode mode;
 CardAction action;
 int row,detail,offset;
 uint8_t fields[36],n;
 bool modified,editingLabel;

 union {char input[257];cardqr::Code qr;BlockPage blocked;};
 char label[17];
 int caret[2];
 uint32_t selection;
 uint32_t target,animateAt;
 int16_t delta;
 uint8_t motion;
 Work op;
 Result result;
 Entry last;
 uint32_t peer;
 uint8_t peerRow,total;
 uint8_t order[2*maxEntries+1];
 uint32_t account()const{
  if(peer)return comm50::profileAction(peer,0)?peer:0;
  if(book.existing&&book.selected<book.size)return comm50::linkedPeer(book.entries[book.selected]);
  return 0;
 }
 bool existing()const{return book.existing||peer;}
 const char* title(int key)const{
  if(key==BlockedRow)return "Blocked contacts";
  if(key<profileBase)return book.entries[key].title;
  if(auto name=comm50::profileAt(key-profileBase))return name;
  return "";
 }

 void sortRows(int focus){
  total=book.size;
  for(int i=0;i<total;++i)order[i]=i;
  refreshProfiles=!comm50::profilesReady();
  if(!refreshProfiles&&!comm50::linking()){
   for(unsigned i=0;i<maxEntries;++i){
    auto name=comm50::profileAt(i);
    if(!name)continue;
    int lo=0,hi=total;
    while(lo<hi){
     int mid=(lo+hi)/2;
     if(strcasecmp(title(order[mid]),name)<=0)lo=mid+1;
     else hi=mid;
    }
    memmove(order+lo+1,order+lo,total-lo);
    order[lo]=profileBase+i;++total;
   }
   if(hasBlocks())order[total++]=BlockedRow;
  }
  row=0;
  for(int i=0;i<total;++i)if(order[i]==focus){row=i+1;break;}
 }
 void loadProfile(int key){
  uint32_t id=0;
  auto name=comm50::profileAt(key-profileBase,&id);
  if(!name||(peer&&id!=peer)){list();return;}
  peer=id;peerRow=key;
  book.existing=false;clear(book.person);
  copy(book.person.name,sizeof book.person.name,name);
  action=WriteMessage;modified=false;enter(View);
 }
 void pushField(int k){fields[n++]=uint8_t(k);}
 void rows(){
  n=0;
  auto& c=book.person;
  const bool edit=mode==Form;
  if(edit)pushField(FullName);
  if(edit||*c.nick)pushField(Nick);
  for(int i=0;i<count(c.phones);i++)pushField(contactbook::Phone+i);
  if(edit&&count(c.phones)<perKind)pushField(AddPhone);
  for(int i=0;i<count(c.mail);i++)pushField(Email+i);
  if(edit&&count(c.mail)<perKind)pushField(AddEmail);
  if(edit||*c.birthday)pushField(Birth);
  if(edit||*c.address)pushField(Address);
  if(edit||*c.note)pushField(Private);
  if(edit){pushField(Save);if(account())pushField(BlockField);if(existing())pushField(Remove);}
  if(mode==Choose)pushField(ShowQR);
  row=std::clamp(row,0,std::max(0,int(n)-1));offset=0;
 }
 int id()const{return n?int(fields[row]):int(FullName);}
 FieldRef current(){
  if(id()==AddPhone)return contactbook::field(book.person,contactbook::Phone+count(book.person.phones));
  if(id()==AddEmail)return contactbook::field(book.person,Email+count(book.person.mail));
  return contactbook::field(book.person,id());
 }
 void enter(Mode m,int at=0){mode=m;row=at;rows();}
 void list(){
  mode=Browse;
  sortRows(peer?int(peerRow):book.size?int(book.selected):-1);
  peer=0;
  modified=false;offset=0;
 }
 void edit(){
  auto f=current();
  copy(input,sizeof input,f.value);copy(label,sizeof label,f.custom?f.custom:"");
  editingLabel=false;caret[0]=strlen(input);caret[1]=strlen(label);
  mode=TypingField;
 }
 void create(){
  if(book.size>=maxEntries){toast("Address book full");return;}
  book.existing=false;modified=false;
  clear(book.person);enter(Form);edit();
 }
};
static_assert(sizeof(State)<6300,"Address Book working set");
static native04::Block<State> state(native04::Contacts);
enum Phase:uint8_t { Idle,Working,Finished };
static std::atomic<uint8_t> phase{Idle};
bool busy(){return phase.load()!=Idle;}
bool ready(){return state.ready();}
void park(){if(!busy())state.park();}
bool text(){return !busy()&&state.get()&&state.get()->mode==TypingField;}
static void work(void*){
 State& s=*state.get();
 s.result=execute(s.book,s.op);
 phase.store(Finished);
}

struct BlockControl {
 uint32_t owner,token,next,since,peer;
 net50::Op op;
 bool has,checked,foreground;
 bool waiting()const{return token&&op!=net50::Blocks;}
 void identify(){
  const auto uid=net50::self();
  if(uid==owner)return;
  owner=uid;has=checked=false;token=0;
  uint32_t prior=0;
  if(hosts915::custom()){
   char key[12];snprintf(key,sizeof key,"blocks915%u",unsigned(hosts915::active()));
   uint32_t data[2]{};
   if(uid&&persistent&&prefs.getBytes(key,data,sizeof data)==sizeof data)
    has=data[0]==hosts915::scope()&&data[1]==uid;
   return;
  }
  if(uid&&persistent&&prefs.getBytesLength("blocks93")==sizeof prior&&
     prefs.getBytes("blocks93",&prior,sizeof prior)==sizeof prior)has=prior==uid;
 }
 void remember(bool any){
  if(any!=has){
   has=any;refreshProfiles=true;
   uint32_t prior=any?owner:0;
   if(hosts915::custom()){
    char key[12];snprintf(key,sizeof key,"blocks915%u",unsigned(hosts915::active()));
    uint32_t data[]={hosts915::scope(),prior};
    if(persistent)prefs.putBytes(key,data,sizeof data);
   }else if(persistent)prefs.putBytes("blocks93",&prior,sizeof prior);
  }
 }
} control;
static bool hasBlocks(){return control.has;}
static bool sendBlock(net50::Op op,uint32_t peer,uint32_t start=0,bool foreground=true){
 control.identify();
 if(control.waiting()&&now-control.since<12000){if(foreground)toast("Please wait");return false;}
 if(!control.owner||!net50::registered()||!net50::connected()||!net50::supportsBlocks()){
  if(foreground)toast(!net50::registered()?"Sign in to Messages":!net50::connected()?"Connect to the network":"Update the server");
  return false;
 }
 if(!++control.next)++control.next;
 net50::Command c{};c.op=op;c.peer=peer;c.id=start;c.local=control.next;
 if(!net50::send(c)){if(foreground)toast("Try again in a moment");return false;}
 control.token=c.local;control.since=now;control.peer=peer;control.op=op;
 control.foreground=foreground;control.checked=true;dirty=true;
 return true;
}
bool requestBlock(uint32_t peer){return peer&&sendBlock(net50::Block,peer);}
static void loadPage(State& s,uint32_t start,int select){
 if(!sendBlock(net50::Blocks,0,start))return;
 s.mode=Blocked;s.blocked={};s.blocked.token=control.token;s.row=select;
}
static bool readPage(BlockPage& b,const net50::Event& e){
 if(e.id>e.retry||e.id%net50::BlockPageSize)return false;
 const unsigned size=std::min(e.retry-e.id,uint32_t(net50::BlockPageSize));
 const char* p=e.text;
 for(unsigned j=0;j<size;++j){
  uint32_t id=0;
  while(*p>='0'&&*p<='9'){
   const unsigned digit=*p++-'0';
   if(id>(UINT32_MAX-digit)/10)return false;
   id=10*id+digit;
  }
  if(!id||id==control.owner||*p++!=':')return false;
  for(unsigned k=0;k<j;++k)if(b.rows[k].id==id)return false;
  auto& row=b.rows[j];row.id=id;
  unsigned n=0;
  while((*p>='a'&&*p<='z')||(*p>='A'&&*p<='Z')||(*p>='0'&&*p<='9')||*p=='_'){
   if(n>=20)return false;
   row.name[n++]=*p++;
  }
  if(!n||(j+1<size&&*p++!=','))return false;
  row.name[n]=0;
 }
 if(*p)return false;
 b.start=e.id;b.total=e.retry;b.count=size;b.token=0;
 return true;
}
void blockReply(const net50::Event& e){
 if(!control.token||control.token!=e.local||control.peer!=e.peer||control.op!=e.op||
    control.owner!=net50::self())return;
 control.token=0;
 State* s=page.p==Contacts&&!busy()?state.get():nullptr;
 const bool wanted=s&&s->mode==Blocked&&s->blocked.token==e.local;
 if(e.kind!=net50::Success){
  if(wanted){s->list();s->row=s->total;}
  if(control.foreground&&!blank&&!access50::locked())toast(*e.text?e.text:"Please try again");
  return;
 }
 if(wanted&&!readPage(s->blocked,e)){s->list();toast("Try again");return;}
 control.remember(e.retry!=0);
 if(e.op==net50::Blocks){
  if(wanted){
   if(!e.retry)s->list();
   else s->row=std::min(s->row,int(s->blocked.count)-1);
   lastSlide=now;
  }
  return;
 }
 if(s&&e.op==net50::Block&&s->mode==CheckBlock&&s->target==e.peer){
  s->list();s->row=s->total;
 }else if(s&&e.op==net50::Unblock&&s->mode==CheckUnblock&&s->target==e.peer){
  const auto at=s->blocked.start;const int pick=s->row;
  s->list();s->row=s->total;
  if(e.retry)loadPage(*s,at,pick);
 }
 if(!blank&&!access50::locked())toast(e.op==net50::Block?"Contact blocked":"Contact unblocked");
}
static void tickBlocks(){
 control.identify();
 if(!net50::connected())control.checked=false;
 if(control.token&&(!net50::connected()||now-control.since>=12000)){
  control.token=0;control.checked=false;
  if(control.foreground&&!blank&&!access50::locked())
   toast(control.op==net50::Blocks?"Could not load list":"Change unconfirmed");
 }
 if(page.p!=Contacts||busy()||blank||access50::locked())return;
 auto s=state.get();
 if(!s||!s->book.loaded)return;
 if(s->mode==Blocked&&s->blocked.token&&s->blocked.token!=control.token){
  s->list();s->row=s->total;dirty=true;
 }
 if(!control.checked&&!control.token&&!comm50::linking()&&s->mode==Browse&&
    net50::connected()&&net50::supportsBlocks()&&net50::registered()){
  if(!sendBlock(net50::Blocks,0,0,false))control.checked=true;
 }
 if(control.token&&control.foreground&&profile.full&&now-lastSlide>=120)lastSlide=now;
}

void tick(){
 tickBlocks();
 const auto status=phase.load();
 if(status!=Finished){

  if(status==Idle&&refreshProfiles&&page.p==Contacts&&comm50::profilesReady()){
   auto s=state.get();
   if(s&&s->book.loaded){
    if(s->mode==Browse)s->sortRows(s->row?s->order[s->row-1]:-1);
    else if(s->mode==View&&s->peer){
     uint32_t id=0;
     auto name=comm50::profileAt(s->peerRow-profileBase,&id);
     if(!name||id!=s->peer)s->list();
     else{copy(s->book.person.name,sizeof s->book.person.name,name);s->offset=0;}
    }
    refreshProfiles=false;dirty=true;
   }
  }
  return;
 }
 State& s=*state.get();
 if(s.result!=contactbook::OK){
  if(s.op==Load)s.list();
  if(s.op==Erase)s.mode=Form;
  if(page.p==Contacts)toast(s.result==Changed?"Contact changed on disk":s.result==Offline?"Storage unavailable":
      s.result==Full?"Storage full":s.result==Invalid?"Check contact details":"Storage error");
 }else if(s.op==Load||s.op==Commit){
  s.modified=false;s.action=WriteMessage;s.enter(View);
  if(s.op==Commit){

   comm50::updatedEntry(s.book.entries[s.book.selected],false,s.peer);
   s.peer=0;
  }
 }else{
  if(s.op==Erase)comm50::updatedEntry(s.last,true);
  s.list();
  if(s.op==Scan&&s.book.warning&&page.p==Contacts)toast("Some contacts unavailable");
 }
 phase.store(Idle);
 dirty=true;
}
void post(State& s,Work op){
 if(busy())return;
 if(op==Erase&&s.book.selected<s.book.size)s.last=s.book.entries[s.book.selected];
 s.op=op;phase.store(Working);
#if POCKET_SHARED_IO
 if(!storage04::jobs.post(storage04::Contacts,work)){
  phase.store(Idle);toast("Storage busy");
 }
#else
 work(nullptr);tick();
#endif
}
void open(){
 refreshProfiles=true;
 control.identify();control.checked=false;
 if(!busy()&&state.get()&&comm50::linking()){state.get()->list();state.get()->row=0;}
 if(!busy()&&state.get()&&!state.get()->book.loaded)post(*state.get(),Scan);
}

void trim(char* value){
 size_t i=0,n=strlen(value);
 while(i<n&&value[i]==' ')i++;
 while(n>i&&value[n-1]==' ')--n;
 memmove(value,value+i,n-i);value[n-i]=0;
}
template<typename T> void removeLine(T& list,int index){
 memmove(&list[index],&list[index]+1,(perKind-index-1)*sizeof list[0]);
 clear(list[perKind-1]);
}
bool accept(State& s,bool advance=true){
 FieldRef f=s.current();
 const int id=s.id();
 trim(s.input);trim(s.label);

 s.caret[0]=std::min(s.caret[0],int(strlen(s.input)));
 s.caret[1]=std::min(s.caret[1],int(strlen(s.label)));
 if(id==FullName&&!*s.input){toast("Enter a name");return false;}
 if(id==Birth&&!dateOK(s.input)){toast("Use YYYY-MM-DD");return false;}
 if(f.pair()&&!*s.input){
  if(*f.value){
   if(id>=Email)removeLine(s.book.person.mail,id-Email);
   else removeLine(s.book.person.phones,id-contactbook::Phone);
   s.modified=true;
  }
 }else{
  if(strcmp(f.value,s.input)||(f.custom&&strcmp(f.custom,s.label)))s.modified=true;
  copy(f.value,f.len,s.input);
  if(f.custom)copy(f.custom,sizeof s.label,s.label);
 }
 s.enter(Form,s.row+(advance&&id==FullName&&!s.existing()?1:0));
 return true;
}
void save(State& s){
 if(!*s.book.person.name){s.row=0;s.edit();return;}
 if(s.peer&&!s.modified){s.enter(View);return;}
 post(s,Commit);
}
void typing(State& s,int k){
 auto f=s.current();
 if(k==13||k==19){
  if(accept(s)&&k==19)save(s);
  return;
 }
 if((k==UP||k==DOWN)&&f.pair()){s.editingLabel=!s.editingLabel;return;}
 char* value=s.editingLabel?s.label:s.input;
 int& cur=s.caret[s.editingLabel];
 const int size=s.editingLabel?int(sizeof s.label):f.len;
 const int len=strlen(value);
 if(k==LEFT)cur=std::max(0,cur-1);
 else if(k==RIGHT)cur=std::min(len,cur+1);
 else if(k==HOMEKEY)cur=0;
 else if(k==ENDKEY)cur=len;
 else if(k==8&&cur){memmove(value+cur-1,value+cur,len-cur+1);--cur;}
 else if(k==DELKEY&&cur<len)memmove(value+cur,value+cur+1,len-cur);
 else if(k>=32&&k<127){
  if(len+1>=size){toast("Field full");return;}
  if(s.id()==Birth){
   if(k!='-'&&(k<'0'||k>'9'))return;
   if((len==4||len==7)&&cur==len&&k!='-'){
    value[cur++]='-';value[cur]=0;
   }
  }
  memmove(value+cur+1,value+cur,strlen(value)-cur+1);
  value[cur++]=char(k);
 }
}
bool code(State& s){
 VCard card;
 if(!card.pack(s.book.person,s.selection)){toast("Select fewer fields");return false;}
 auto encoder=new(std::nothrow) cardqr::Encoder;
 if(!encoder){toast("Memory busy");return false;}
 bool ok=encoder->make(s.qr,card.bytes,card.length);
 delete encoder;
 if(!ok){toast("Could not encode");return false;}
 s.mode=Share;
 return true;
}
void exportCard(State& s){

 VCard card;
 s.selection=0;s.detail=s.row;
 bool reduced=false;
 auto pick=[&](int id){
  if(!*contactbook::field(s.book.person,id).value)return;
  uint32_t bit=1u<<id;
  if(card.pack(s.book.person,s.selection|bit))s.selection|=bit;
  else reduced=true;
 };
 for(int i=0;i<perKind;i++){pick(contactbook::Phone+i);pick(Email+i);}
 pick(Nick);
 if(reduced){s.enter(Choose);toast("Choose details to share");}
 else code(s);
}
static bool hasAccount(const State& s){
 if(s.peer)return comm50::profileAction(s.peer,0);
 return s.book.selected<s.book.size&&comm50::actions(s.book.entries[s.book.selected],0);
}

static CardAction selectedAction(const State& s,bool paired){
 return paired?s.action:std::max(EditCard,s.action);
}
static const char* detailText(State& s){
 return s.n?s.current().value:s.book.person.name;
}

static void browseDetail(State& s,int step){
 const char* value=detailText(s);
 if(step>0&&width(value+s.offset,Nav)>200){
  s.offset+=10;
 }else if(step<0&&s.offset){
  s.offset-=10;
 }else if(s.row+step>=0&&s.row+step<s.n){
  s.row+=step;s.offset=0;
  if(step<0){
   value=detailText(s);
   const int first=ui::fitSuffix(value,strlen(value),Nav,200).first-value;
   s.offset=((first+9)/10)*10;
  }
 }
}
static void cardKey(State& s,int k,int step){
 if(step){browseDetail(s,step);return;}
 const bool paired=hasAccount(s);
 auto action=selectedAction(s,paired);
 if(k==LEFT||k==RIGHT){
  const int first=paired?WriteMessage:EditCard;
  int next=int(action)+(k==LEFT?-1:1);
  s.action=CardAction(next<first?ActionCount-1:next==ActionCount?first:next);
  return;
 }

 if(k==13){
  if(action==ExportCard){exportCard(s);return;}
  k=action==WriteMessage?'m':action==MakeCall?'c':action==SeeProfile?'p':'e';
 }
 if(k=='e'||k=='E')s.enter(Form);
 else if(paired){
  if(s.peer)comm50::profileAction(s.peer,k);
  else comm50::actions(s.book.entries[s.book.selected],k);
 }
}
static void handle(int k){
 if(busy()||!state.get())return;
 auto& s=*state.get();
 const bool enter=k==13;
 int step=k==UP?-1:k==DOWN?1:0;
 if(s.mode==TypingField){typing(s,k);return;}
 if(s.mode==CheckBlock||s.mode==CheckUnblock){
  if(enter&&!control.waiting()){
   if(s.mode==CheckBlock){
    if(!s.target||s.account()!=s.target){s.list();toast("Contact changed");return;}
    requestBlock(s.target);
   }else if(s.row>=0&&s.row<s.blocked.count&&s.blocked.rows[s.row].id==s.target)
    sendBlock(net50::Unblock,s.target);
  }
  return;
 }
 if(s.mode==Blocked){
  auto& b=s.blocked;
  if(b.token||!b.count)return;
  if(enter){s.target=b.rows[s.row].id;s.mode=CheckUnblock;return;}
  const int to=s.row+(k==LEFT?-3:k==RIGHT?3:step);
  if(to<0&&b.start)loadPage(s,b.start-net50::BlockPageSize,net50::BlockPageSize+to);
  else if(to>=b.count&&b.start+b.count<b.total)loadPage(s,b.start+b.count,to-b.count);
  else s.row=std::clamp(to,0,int(b.count)-1);
  return;
 }
 if(s.mode==Browse){
  if(!s.book.loaded){if(enter)post(s,Scan);return;}
  if(k==HOMEKEY||k==ENDKEY){s.row=k==HOMEKEY?0:int(s.total);return;}
  if(step){s.row=std::clamp(s.row+step,0,int(s.total));return;}
  if(k==LEFT||k==RIGHT){
   s.row=std::clamp(s.row+(k==LEFT?-3:3),0,int(s.total));return;
  }
  if(!comm50::linking()&&(k=='f'||k=='F'||k=='p'||k=='P')&&comm50::lookup())return;
  if(comm50::linking()&&(enter||k=='n'||k=='N')){
   if(enter&&s.row){s.book.selected=s.order[s.row-1];comm50::connectEntry(&s.book.entries[s.book.selected],s.book);}
   else if(comm50::connectEntry(nullptr,s.book))post(s,Commit);
   return;
  }
  if(k=='n'||k=='N'||(enter&&!s.row))s.create();
  else if(enter){
   const auto key=s.order[s.row-1];
   if(key==BlockedRow){loadPage(s,0,0);return;}
   if(key>=profileBase){s.loadProfile(key);return;}
   s.book.selected=key;post(s,Load);
  }
  return;
 }
 if(s.mode==Discard){
  if(enter){
   if(s.peer){s.loadProfile(s.peerRow);return;}
   if(s.book.existing){post(s,Load);}
   else s.list();
  }
  return;
 }
 if(s.mode==Delete){
  if(enter){
   if(s.peer){comm50::hideProfile(s.peer);s.list();return;}
   post(s,Erase);
  }
  return;
 }
 if(s.mode==Share){
  if(enter||k=='f'||k=='F')s.enter(Choose);
  return;
 }
 if(s.mode==View){cardKey(s,k,step);return;}
 if(step){
  int to=std::clamp(s.row+step,0,std::max(0,int(s.n)-1));
  if(to!=s.row){s.row=to;s.offset=0;}
  return;
 }
 auto id=s.id();
 if(s.mode==Form){
  if(k==HOMEKEY||k==ENDKEY){s.row=k==HOMEKEY?0:int(s.n)-1;return;}
  if((enter&&id==BlockField)||((k=='b'||k=='B')&&s.account())){
   s.target=s.account();
   if(!s.target){toast("Contact changed");return;}
   if(s.modified){toast("Save changes first");return;}
   s.mode=CheckBlock;return;
  }
  if(k=='s'||k=='S'||k==19||(enter&&id==Save))save(s);
  else if(enter&&id==Remove)s.mode=Delete;
  else if(enter)s.edit();
 }else if(s.mode==Choose){
  if(k=='q'||k=='Q'||(enter&&id==ShowQR))code(s);
  else if(enter)s.selection^=1u<<id;
 }
}
static bool leave(){
 if(busy())return true;
 if(!state.get())return false;
 State& s=*state.get();
 switch(s.mode){
  case Browse:
   if(comm50::linking())comm50::cancelLink();
   return false;
  case View:s.list();break;
  case Blocked:s.list();s.row=s.total;break;
  case CheckBlock:case CheckUnblock:
   if(control.waiting())return true;
   s.mode=s.mode==CheckBlock?Form:Blocked;break;
  case Share:case Choose:s.enter(View,s.detail);break;
  case Delete:case Discard:s.mode=Form;break;
  case Form:
   if(s.modified)s.mode=Discard;
   else if(s.existing())s.enter(View);
   else s.list();
   break;
  case TypingField:
   if(s.id()==FullName&&!s.existing()&&!*s.book.person.name&&!*s.input)s.list();
   else s.mode=Form;
   break;
 }
 return true;
}

struct Motion {
 State* s; Mode mode;int row,action,offset;
 Motion():s(busy()?nullptr:state.get()),mode(s?s->mode:Browse),row(s?s->row:0),
          action(s?s->action:0),offset(s?s->offset:0){}
 void changed(int dir){
  if(!s||busy()||!profile.full)return;
  int d=s->row-row;
  if(mode!=s->mode){s->motion=1;d=dir;}
  else if(mode==View&&s->action!=action){s->motion=2;d=dir;}
  else if(d||offset!=s->offset){s->motion=3;if(!d)d=dir;}
  else return;
  s->delta=std::clamp(d,-3,3);s->animateAt=lastSlide=now;dirty=true;
 }
};
void key(int k){Motion m;handle(k);m.changed(k==LEFT||k==UP?-1:1);}
bool back(){Motion m;bool ok=leave();if(ok)m.changed(-1);return ok;}
static int tween(const State& s,int kind,int px){
 if(profile.full&&s.motion==kind&&now-s.animateAt<158){
  int left=158-int(now-s.animateAt);
  return (s.delta<0?-1:1)*(left*left*px+12482)/24964;
 }
 return 0;
}

static Face face(Face f){
 if(scene.round&&f==Body)return Round;
 if(scene.round&&f==Bold)return RoundBold;
 return f;
}
static void fit(int x,int y,const char* label,Face f,Color ink,int w,int align=0){
 f=face(f);
 char name[69];
 scene.text(x,y,ui::ellipsize(name,label,f,w),f,ink,w,align);
}
static void avatar(int x,int y,const char* title,bool selected){
 auto& c=scene;
 c.dot(x,y,10,selected?c.focus:c.plate);
 Color ink=c.accent;
 if(title){
  char first[]={displaytext::initial(title),0};
  c.text(x,y,first,Nav,ink,16,1);
 }else{
  c.box(x-4,y-1,10,2,ink,1);c.box(x,y-5,2,10,ink,1);
 }
}
static void track(int where,int total,int y,int h,int visible){
 if(total<=visible)return;
 auto& c=scene;
 int thumb=std::max(7,h*visible/total);
 c.box(234,y,2,h,c.plate,1);
 c.box(234,y+where*(h-thumb)/(total-1),2,thumb,c.accent,1);
}
static Color warning(){
 return rgb(scene.focus==rgb(0xffffff)?0xb33329:0xff8d80);
}
static void restriction(int x,int y,Color color){
 scene.arc(x,y,8,2,0,360,color);
 scene.line(x-5,y-5,x+5,y+5,color);scene.line(x-4,y-5,x+5,y+4,color);
}
static void arrow(int x,int y,int dir,Color ink){
 scene.line(x,y-3,x+3*dir,y,ink);scene.line(x+3*dir,y,x,y+3,ink);
}
static void browse(const State& s){
 auto& c=scene;
 if(!s.book.loaded){
  c.text(120,67,"Address book unavailable",Body,c.fg,222,1);
  c.hint("Enter = Retry");return;
 }
 bool linking=false,social=false;
 linking=comm50::linking();social=net50::registered();
 const int top=std::clamp(s.row-1,0,std::max(0,int(s.total)-2));
 for(int i=0;i<3&&top+i<=s.total;i++){
  int row=top+i,y=38+i*31+(!s.total?29:s.total==1?14:0);
  const bool focus=row==s.row;
  int inset=focus?abs(tween(s,3,8)):0;
  if(focus)c.box(7+inset,y-14,223-inset*2,29,c.accent,10);
  const int key=row?s.order[row-1]:-1;
  const char* name=row?s.title(key):nullptr;
  const bool restricted=key==BlockedRow;
  bool linked=key>=profileBase&&!restricted;
  if(!linking&&row&&key<profileBase)linked=comm50::linkedPeer(s.book.entries[key])!=0;
  auto ink=focus?c.focus:c.muted;
  if(restricted)restriction(24+inset,y,ink);
  else avatar(24+inset,y,name,focus);
  const bool tag=social&&!linking&&row&&!restricted;
  fit(42+inset,y,name?name:linking?"Save as new contact":"New contact",
      focus?Bold:Body,focus?c.focus:c.fg,(tag?115:162)-inset);
  if(tag)c.text(203-inset,y,linked?"Friend":"Local",Mini,focus?c.focus:linked?c.accent:c.muted,44,2);
  arrow(214-inset,y,1,ink);
 }
 track(s.row,s.total+1,26,87,3);
 if(linking)c.hint(s.row?"Enter = Link    N = Create":"Enter = Save as new contact");
 else if(social)c.hint(s.row?"Enter = Open    F = Find friend":"Enter = Create    F = Find friend");
 else c.hint(s.row?"Enter = Open    N = New":"Enter = Create");
}
static void actionRow(const State& s,bool details){
 auto& c=scene;
 const bool paired=hasAccount(s);
 const auto selected=selectedAction(s,paired);
 constexpr const char* labels[]={"Message","Call","Profile","Edit","Export"};
 int glide=tween(s,2,18);
 if(paired){

  c.box(8,92,224,23,c.plate,9);
  c.box(75-glide/2,92,90,23,c.accent,9);
  c.text(40,103,labels[(selected+ActionCount-1)%ActionCount],Mini,c.muted,56,1);
  c.text(200,103,labels[(selected+1)%ActionCount],Mini,c.muted,56,1);
  c.text(120+glide/3,103,labels[selected],Nav,c.focus,67,1);
  arrow(84-glide/2,103,-1,c.focus);arrow(156-glide/2,103,1,c.focus);
 }else{
  bool edit=selected==EditCard;
  c.box(8,92,80,23,edit?c.accent:c.plate,8);
  c.box(92,92,140,23,!edit?c.accent:c.plate,8);
  c.text(48,103,"Edit",Nav,edit?c.focus:c.fg,75,1);
  c.text(162,103,"Export to phone",Nav,!edit?c.focus:c.fg,136,1);
 }
 c.hint(details?"Up/Down = Info    Left/Right = Action":paired?"Left/Right = Action    E = Edit":"Left/Right = Choose    Enter = Open");
}
static void showPerson(State& s){
 auto& c=scene;auto& person=s.book.person;
 bool longLine=false;
 if(s.n){
  avatar(22,36,person.name,false);
  fit(41,36,person.name,Bold,c.fg,185);
  FieldRef f=s.current();
  c.box(8,51,224,37,c.plate,8);
  char label[36];
  if(f.custom&&*f.custom)snprintf(label,sizeof label,"%s - %s",f.label,f.custom);
  else copy(label,sizeof label,f.label);
  fit(19,61,label,Mini,c.accent,156);
  longLine=width(f.value,Nav)>200;
  if(s.n>1){
   char pageText[16];snprintf(pageText,sizeof pageText,"%d / %d",s.row+1,s.n);
   c.text(221,61,pageText,Mini,c.muted,49,2);
  }
  fit(19,76+tween(s,3,3),f.value+s.offset,Nav,c.fg,200);
  track(s.row,s.n,52,35,1);
 }else{
  avatar(120,40,person.name,false);
  longLine=width(person.name,Nav)>200;
  fit(120,62,person.name+s.offset,longLine?Nav:Bold,c.fg,200,1);
  c.text(120,80,s.account()?"Friend":"Local contact",Mini,c.muted,204,1);
 }
 actionRow(s,longLine||s.n>1);
}
static void progress(const char* caption){
 auto& c=scene;
 c.arc(120,54,12,3,0,360,c.plate);
 c.arc(120,54,12,3,profile.full?(now%900)*2/5:270,115,c.accent);
 c.text(120,86,caption,Nav,c.fg,220,1);
}
static void blockView(const State& s){
 auto& c=scene;
 const auto& b=s.blocked;
 if(s.mode==Blocked){
  if(b.token||!b.count){progress("Loading blocked contacts");c.hint("Esc = Back");return;}
  c.text(12,32,"Blocked contacts",Nav,c.fg,158);
  char position[26];
  snprintf(position,sizeof position,"%u / %u",unsigned(b.start+s.row+1),unsigned(b.total));
  c.text(228,32,position,Mini,c.muted,75,2);
  int top=std::clamp(s.row-1,0,std::max(0,int(b.count)-3));
  for(int i=top;i<top+3&&i<b.count;++i){
   bool sel=i==s.row;
   int y=55+24*(i-top),pad=sel?abs(tween(s,3,7)):0;
   if(sel)c.box(8+pad,y-11,224-2*pad,23,c.accent,8);
   restriction(24+pad,y,sel?c.focus:c.muted);
   fit(42+pad,y,b.rows[i].name,Nav,sel?c.focus:c.fg,160);
   arrow(214-pad,y,1,sel?c.focus:c.muted);
  }
  c.hint("Enter = Unblock    Esc = Back");return;
 }
 bool remove=s.mode==CheckUnblock;
 if(control.waiting()){progress(remove?"Unblocking...":"Blocking...");return;}
 auto name=remove?(s.row>=0&&s.row<b.count?b.rows[s.row].name:nullptr):comm50::peerName(s.target);
 if(!name){c.text(120,66,"Contact changed",Nav,c.fg,212,1);c.hint("Esc = Back");return;}
 c.text(120,34,remove?"Unblock contact?":"Block contact?",Nav,c.muted,222,1);
 fit(120,54,name,Bold,c.fg,216,1);
 c.text(120,76,remove?"A new friend request is required.":"Stops requests, messages and calls.",Mini,c.fg,226,1);
 c.box(42,90,156,23,remove?c.accent:warning(),8);
 c.text(120,101,remove?"Unblock":"Block",Nav,c.focus,148,1);
 c.hint("Enter = Confirm    Esc = Cancel");
}
static void editRows(State& s){
 auto& c=scene;
 bool picker=s.mode==Choose;
 if(picker){
  VCard card;
  bool fits=card.pack(s.book.person,s.selection);
  c.text(11,32,"Share with name",Mini,c.muted,127);
  c.text(226,32,fits?"Fits QR":"Too large",Mini, fits?c.accent:rgb(0xee7254),84,2);
 }
 const int lines=picker?3:4;
 int top=std::clamp(s.row-1,0,std::max(0,int(s.n)-lines));
 for(int i=0;i<lines&&i+top<s.n;i++){
  int y=(picker?53:35)+i*(picker?25:22),key=s.fields[i+top];
  bool focus=i+top==s.row;
  auto ink=focus?c.focus:c.fg;
  const bool danger=key==BlockField||key==Remove;
  const Color alert=warning();
  int inset=focus?abs(tween(s,3,6)):0;
  if(focus)c.box(6+inset,y-10,224-2*inset,21,danger?alert:c.accent,7);
  if(key>=Save){
   auto t=key==Save?"Save contact":key==BlockField?"Block contact":
          key==Remove?(s.peer?"Hide contact":"Delete contact"):
          key==ShowQR?"Show QR code":key==AddPhone?"+ Add phone":"+ Add email";
   c.text(16,y,t,Nav,focus?ink:danger?alert:c.accent,200);
  }else{
   FieldRef f=contactbook::field(s.book.person,key);
   if(picker){
    bool checked=s.selection&(1u<<key);
    c.box(14,y-6,13,13,ink,4);
    if(checked){
     auto mark=focus?c.accent:c.bg;
     c.line(17,y,19,y+2,mark);c.line(19,y+2,24,y-3,mark);
    }else c.box(15,y-5,11,11,focus?c.accent:c.bg,3);
   }
   fit(picker?35:15,y,f.custom&&*f.custom?f.custom:f.label,Nav,focus?ink:c.muted,picker?73:77);
   fit(220,y,*f.value?f.value:key==FullName?"Required":"Add",Nav,
          focus?ink:*f.value?c.fg:c.accent,picker?104:121,2);
  }
 }
 track(s.row,s.n,picker?44:25,picker?68:86,lines);
 c.hint(picker?(s.id()==ShowQR?"Enter = Show QR    Esc = Back":"Enter = Toggle    Q = Show QR"):
        s.id()==Save?"Enter = Save    Esc = Back":s.id()==Remove||s.id()==BlockField?"Enter = Review    Esc = Back":
        s.id()==FullName&&s.account()?"Enter = Edit    B = Block":
        s.id()==AddPhone||s.id()==AddEmail?"Enter = Add    S = Save":"Enter = Edit    S = Save");
}
static void fieldLine(int y,const char* value,const char* prompt,bool active,int pos,int reserve=0){
 auto& c=scene;
 c.box(9,y-13,222,27,active?c.accent:c.plate,8);
 if(active)c.box(10,y-12,220,25,c.plate,7);
 if(!*value)c.text(20,y,prompt,Nav,c.muted,203-reserve);
 else{
  Face f=face(Body);
  auto tail=ui::fitSuffix(value,pos,f,197-reserve);
  c.text(17,y,tail.first,f,c.fg,204-reserve);
  if(active)c.box(17+tail.pixels,y-7,1,15,c.accent);
 }
 if(!*value&&active)c.box(17,y-7,1,15,c.accent);
}
static void inputView(State& s){
 auto& c=scene;
 FieldRef f=s.current();
 c.text(11,34,f.label,Nav,c.accent,130);
 char count[20];
 const int size=s.editingLabel?int(sizeof s.label):f.len;
 snprintf(count,sizeof count,"%u of %d",unsigned(strlen(s.editingLabel?s.label:s.input)),size-1);
 c.text(228,34,count,Mini,c.muted,82,2);
 fieldLine(f.pair()?59:66,s.input,s.id()==Birth?"YYYY-MM-DD":f.label,!s.editingLabel,s.caret[0]);
 if(f.pair())fieldLine(92,s.label,"Label (optional)",s.editingLabel,s.caret[1]);
 else if(s.id()!=FullName)c.text(120,98,"Optional",Mini,c.muted,212,1);
 c.hint(f.pair()?"Up/Down = Field    Enter = Done":"Enter = Done    Esc = Cancel");
}
static void transfer(const State& s){
 auto& c=scene;

 c.n=c.used=c.filled=0;c.hasStatus=false;
 c.box(0,0,135,135,0xffff);
 int scale=135/(s.qr.side+8),start=(135-scale*s.qr.side)/2;
 c.qr(start,start,s.qr.modules,s.qr.side,scale);
 fit(187,21,s.book.person.name,Nav,c.accent,91,1);
 c.text(187,49,"Scan with",Nav,c.fg,95,1);
 c.text(187,65,"your phone",Nav,c.fg,95,1);
 c.text(187,108,"Esc = Back",Mini,c.muted,95,1);
}
void draw(){
 auto& c=scene;
 if(!state.get()||busy()){
  c.text(120,74,"One moment...",Body,c.muted,214,1);return;
 }
 State& s=*state.get();
 int first=c.n;
 switch(s.mode){
 case Browse:browse(s);break;
 case Blocked:case CheckBlock:case CheckUnblock:
  blockView(s);
  break;
 case View:showPerson(s);break;
 case Form:case Choose:editRows(s);break;
 case TypingField:inputView(s);break;
 case Share:transfer(s);break;
 case Delete:case Discard:
  c.text(120,42,s.mode==Delete?(s.peer?"Hide contact?":"Delete contact?"):"Discard changes?",Bold,c.fg,215,1);
  fit(120,68,s.book.person.name,Nav,c.muted,202,1);
  c.box(26,86,188,26,rgb(c.focus==rgb(0xffffff)?0xb33329:0xff8d80),8);
  c.text(120,99,s.mode==Delete?(s.peer?"Enter = Hide":"Enter = Delete"):"Enter = Discard",Nav,c.focus,181,1);
  c.hint("Esc = Cancel");break;
 }

 const int dx=tween(s,1,10);
 if(dx&&s.mode!=Share)for(int i=first;i<c.n;++i){
  auto& op=c.ops[i];
  if(op.type>2||(op.type==2&&op.y>=116))continue;
  op.x+=dx;if(op.type==1)op.w+=dx;
  op.c=mix(op.c,c.bg,abs(dx)/2);
 }
}
}
