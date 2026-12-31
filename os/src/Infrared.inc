namespace infrared {
enum View:uint8_t { Shelf, Category, Brand, Model, Auto, Pad, NameRemote, Forget, Locate };
constexpr int limit=12;
struct Saved { uint32_t signature; uint16_t index; char name[20];uint16_t reserved; };
struct Book { uint32_t size; Saved records[limit]; };
struct Panel {
 Book book{};
 ir90tx::Sender tx;
 View view=Shelf;
 int slot=0,category=0,brand=-1,lo=0,hi=0,model=0,device=0,key=0;
 int offset=0,lookup=0,trial=0,trials=0;
 char query[20]{};
 bool saved=false,repeat=false,readOnly=false,transmitted=false;
 uint32_t changed=0,shifted=0,since=0,down=0;
};
static native04::Block<Panel> memory(native04::Keyboard);
static Panel* panel(){return memory.get();}
static void close(){if(auto p=panel())p->tx.close();memory.reset();}
static void open(){
 if(!memory.ready()){back();toast("Remote unavailable");return;}
 Panel& s=*panel();
 s.changed=s.shifted=now;
 if(prefs.getBytesLength("ir90")){
  if(prefs.getBytes("ir90",&s.book,sizeof s.book)!=sizeof s.book||s.book.size>limit){
   s.readOnly=true;s.book={};toast("Saved remotes unreadable");return;
  }
  for(unsigned i=0;i<s.book.size;++i)s.book.records[i].name[19]=0;
 }
}
static bool persist(Panel& s,const Book& b){
 if(s.readOnly||prefs.putBytes("ir90",&b,sizeof b)!=sizeof b){toast("Could not save remotes");return false;}
 s.book=b;return true;
}

static uint32_t signature(int i){
 char number[13];
 uint32_t h=2166136261u;
 for(int field=0;field<3;++field){
  const char* t=field==0?ir90::category(ir90::group(i)):field==1?ir90::brand(i):ir90::model(i,number);
  while(*t)h=(h^uint8_t(*t++))*16777619u;
  h*=16777619u;
 }

 return (h^uint32_t(ir90::signal(i,0).protocol))*16777619u;
}
static void view(Panel& s,View next){
 s.view=next;s.query[0]=0;s.repeat=false;s.transmitted=false;s.offset=0;
 s.changed=s.shifted=now;dirty=true;
}
static void slide(Panel& s,int direction){
 s.offset=direction;s.shifted=now;s.repeat=false;s.transmitted=false;dirty=true;
}
static int wrap(int i,int n){return ((i%n)+n)%n;}
static int first(const Panel& s){return ir90::first(s.category);}
static int last(const Panel& s){return ir90::end(s.category);}

static int seek(const Panel& s,const char* name,bool after=false){

 auto fold=[](unsigned char c){return c>='A'&&c<='Z'?c+('a'-'A'):int(c);};
 const int initial=fold(name[0]);
 int l=first(s),r=last(s);
 while(l<r){
  int m=l+(r-l)/2;
  const char* value=ir90::brand(m);
  int cmp=fold(value[0])-initial;
  if(!cmp)cmp=strcasecmp(value,name);
  if(cmp<0||(after&&!cmp))l=m+1;else r=m;
 }
 return l;
}
static int adjacent(const Panel& s,int from,int delta){
 if(delta>0){
  const int i=from<0?first(s):seek(s,ir90::brand(from),true);
  return i>=last(s)?-1:i;
 }
 if(from==first(s))return -1;
 return seek(s,ir90::brand((from<0?last(s):from)-1));
}
static bool text(char* buf,int k){
 size_t n=strlen(buf);
 if(k==8){if(n)buf[n-1]=0;return true;}
 if(k<32||k>126)return false;
 if(n<19&&(k!=' '||n)){buf[n]=char(k);buf[n+1]=0;}
 return true;
}
static void controls(Panel& s,int i,bool saved){
 s.device=i;s.saved=saved;
 s.key=std::max(0,ir90::testKey(i));view(s,Pad);
}
static bool send(Panel& s,int key,bool held=false){
 if(blocked())return false;
 auto result=s.tx.send(now,ir90::signal(s.device,key),held);
 if(result==ir90tx::Sender::Sent){
  s.transmitted=true;dirty=true;return true;
 }
 if(result!=ir90tx::Sender::Wait){
  toast(result==ir90tx::Sender::Invalid?"Unsupported signal":"IR unavailable");
  s.repeat=false;
  if(s.view==Auto)view(s,Model);
 }
 return false;
}
static void press(Panel& s){
 s.repeat=false;
 if(send(s,s.key)){s.down=now;s.repeat=ir90::repeats(ir90::labelID(s.device,s.key));}
}
static void slotOpen(Panel& s){
 Saved& ref=s.book.records[s.slot];
 int i=ref.index;
 if(i<ir90::count()&&ref.signature==signature(i)){controls(s,i,true);return;}
 s.lookup=0;view(s,Locate);
}

static void test(Panel& s,int pos,int direction){
 if(s.tx.busy(now))return;
 for(;pos>=s.lo&&pos<s.hi;pos+=direction){
  if(!ir90::candidate(pos,s.brand<0))continue;
  int key=ir90::testKey(pos);if(key<0)continue;
  const int prior=s.device,priorKey=s.key;
  s.device=pos;s.key=key;
  if(send(s,key)){
   s.trial+=direction;s.model=pos-s.lo+1;s.since=now;lastKey=now;
  }else{
   s.device=prior;s.key=priorKey;
   if(!s.trial)view(s,Model);
  }
  return;
 }
 if(direction>0){view(s,Model);s.model=0;toast("Test complete");}
 else toast("First signal");
}
static void pause(){
 if(auto p=panel()){
  p->repeat=false;
  if(p->view==Auto)view(*p,Model);
  p->tx.close();
 }
}
static void tick(){
 Panel* p=panel();if(!p){open();return;}
 Panel& s=*p;
 if(blocked()){pause();return;}
 if(s.view==Locate){
  Saved& ref=s.book.records[s.slot];
  for(int j=0;j<32&&s.lookup<ir90::count();++j){
   int pos=s.lookup++;
   if(signature(pos)==ref.signature){ref.index=pos;controls(s,pos,true);return;}
  }
  if(s.lookup>=ir90::count()){view(s,Shelf);toast("Profile unavailable");}
 }else if(s.view==Auto){
  if(now-s.since>=1000)test(s,s.device+1,1);
 }else if(s.repeat){
  const auto& h=M5Cardputer.Keyboard.keysState().hid_keys;
  if(h.size()!=1||h[0]!=40)s.repeat=false;
  else if(now-s.down>=365&&now-s.tx.start>=125){

   if(send(s,s.key,now-s.tx.start<200))lastKey=now;
  }
 }
 if(s.tx.active&&now-s.tx.start>1500)s.tx.close();
}
static bool moving(){
 auto p=panel();if(!p||!profile.full||blocked())return false;
 return p->view==Auto||p->view==Locate||now-p->changed<210||now-p->shifted<160||
 (p->transmitted&&now-p->tx.start<310);
}

__attribute__((noinline)) static void saveRemote(Panel& s){
 Book b=s.book;
 Saved& r=b.records[b.size++];
 r.index=s.device;r.signature=signature(s.device);
 if(s.query[0])snprintf(r.name,sizeof r.name,"%s",s.query);
 else{

  snprintf(r.name,sizeof r.name,"%s %s",ir90::brand(s.device),ir90::model(s.device,s.query));
  s.query[0]=0;
 }
 if(persist(s,b)){s.slot=s.book.size-1;s.saved=true;view(s,Pad);toast("Remote saved");}
}
__attribute__((noinline)) static void forgetRemote(Panel& s){
 Book b=s.book;
 for(int i=s.slot;i+1<int(b.size);++i)b.records[i]=b.records[i+1];
 b.records[--b.size]={};
 if(persist(s,b))view(s,Shelf);
}
static void key(int k){
 using namespace PShell;
 auto p=panel();
 if(!p){if(k==Escape)back();return;}
 Panel& s=*p;
 const int step=k==LEFT||k==UP?-1:k==RIGHT||k==DOWN?1:0;
 if(k==Escape){
  switch(s.view){
   case Shelf:back();break;
   case Category:case Locate:case Forget:view(s,Shelf);break;
   case Brand:view(s,Category);break;
   case Model:view(s,Brand);break;
   case Auto:view(s,Model);break;
   case Pad:view(s,s.saved?Shelf:Model);break;
   case NameRemote:view(s,Pad);break;
  }
  play(Back);return;
 }
 switch(s.view){
 case Shelf:
  if(step){s.slot=wrap(s.slot+step,s.book.size+1);slide(s,step);}
  else if(k==8&&s.slot<int(s.book.size))view(s,Forget);
  else if(k==Enter){
   if(s.slot==int(s.book.size))view(s,Category);
   else slotOpen(s);
  }
  break;
 case Category:
  if(step){s.category=wrap(s.category+step,ir90::categories());slide(s,step);}
  else if(k==Enter){s.brand=-1;view(s,Brand);}
  break;
 case Brand:
  if(step){s.query[0]=0;s.brand=adjacent(s,s.brand,step);slide(s,step);}
  else if(k==Enter){
   if(*s.query&&(s.brand<0||strncasecmp(ir90::brand(s.brand),s.query,strlen(s.query)))){toast("No brand found");return;}
   s.lo=s.brand<0?first(s):s.brand;

   const int end=last(s);
   s.hi=s.lo;s.trials=0;
   while(s.hi<end){
    int i=s.hi++;
    s.trials+=ir90::candidate(i,s.brand<0);
    if(s.brand>=0&&ir90::brandEnd(i))break;
   }
   s.model=(s.hi-s.lo==1||!s.trials)?1:0;view(s,Model);
  }else if(text(s.query,k)){
   int i=seek(s,s.query);
   s.brand=*s.query&&i<last(s)?i:-1;slide(s,1);
  }
  break;
 case Model:
  if(step){int base=s.trials?0:1;s.model=base+wrap(s.model-base+step,s.hi-s.lo+1-base);slide(s,step);}
  else if(k==Enter){
   if(s.model)controls(s,s.lo+s.model-1,false);
   else if(!s.tx.busy(now)){s.trial=0;view(s,Auto);test(s,s.lo,1);}
  }
  break;
 case Auto:
  if(k==Enter){controls(s,s.device,false);}
  else if(step&&now-s.since>=320)test(s,s.device+step,step);
  break;
 case Pad:
  if(step){
   const int n=ir90::keys(s.device);
   int offset=(k==UP||k==DOWN)&&n>2?2:1;
   s.key=wrap(s.key+offset*step,n);slide(s,step);
  }else if(k==Enter)press(s);
  else if(k==Tab&&!s.saved){
   if(s.readOnly)toast("Storage unavailable");
   else if(s.book.size>=limit)toast("Remove a saved remote");
   else view(s,NameRemote);
  }else if(k>='0'&&k<='9'){
   for(int i=0;i<ir90::keys(s.device);++i){
    if(ir90::labelID(s.device,i)==ir90::digitLabels[k-'0']){s.key=i;slide(s,1);press(s);return;}
   }
  }
  break;
 case NameRemote:
  if(k==Enter)saveRemote(s);
  else if(text(s.query,k))slide(s,1);
  break;
 case Forget:
  if(k==Enter)forgetRemote(s);
  break;
 case Locate:break;
 }
}
}
