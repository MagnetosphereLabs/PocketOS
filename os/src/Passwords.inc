namespace passwords {
using namespace pwcore;
#include "PasswordFiles.inc"
namespace art {
#include "PasswordGlyphs.inc"
}
enum View:Byte {Start,NeedPin,Wait,Directory,Details,Edit,Writing,Generate,Reveal,
                 Options,Help,Code,Discard,Remove,ClearKey};
enum Field:Byte {Label,User,Secret,Setup,Size,Period};
struct State {
 View view=Start,source=Start;
 Field field=Label;
 Policy policy{};
 Entry item{};
 disk::Catalog* book=nullptr;
 cardqr::Code* qr=nullptr;
 char draft[145]{},generated[129]{},digits[9]{};
 int row=0,slot=-1,caret=0,first=0;
 bool codes=false,existing=false,edited=false,inlineGen=false,show=false;
 bool preview=false,showUser=false,showGen=false;
 const char* error=nullptr;
 uint32_t opened=0,scrolled=0,typed=0;
 int fromRow=0,fromTop=0;
 time_t stamp=0;
};
static State* state=nullptr;
static void scrubScene(){
 scene.forgetPrivate();
}
static void clearQR(){
 if(!state->qr)return;
 disk::dispose(state->qr);state->qr=nullptr;
 scrubScene();
}
void close(){
 if(!state)return;
 clearQR();
 disk::cancel();disk::dispose(state->book);disk::dispose(state);
 state=nullptr;scrubScene();dirty=true;
}
void open(){
 close();state=new(std::nothrow) State;
 if(state)state->opened=now;
 dirty=true;
}
bool text(){return state&&state->view==Writing;}
bool moving(){
 return state&&!blank&&profile.full&&(now-state->opened<180||now-state->scrolled<140||state->view==Wait);
}
static void problem(const char* msg){state->error=msg;dirty=true;}
static bool match(const disk::Summary& r){return state->codes?r.otp:r.password;}
static int slotAt(int row){
 for(int i=0;i<Capacity;++i)if(match(state->book->rows[i])&&!--row)return i;
 return -1;
}
static int count(){
 auto& s=*state;
 switch(s.view){
 case Start:return 3;
 case Directory:{
  int n=1;for(auto& r:s.book->rows)n+=match(r);
  return n;
 }
 case Details:return 1+!!s.item.password[0]+!!s.item.user[0]+!!s.item.otp.length;
 case Edit:return s.existing?7:6;
 case Options:return s.item.otp.length?8:7;
 case Generate:return 7;
 default:return 1;
 }
}
static int top(int row,int n){return std::clamp(row-1,0,std::max(0,n-4));}
static void go(View v,int row=0){
 auto& s=*state;
 clearQR();
 if(s.view==Writing)clear(s.draft);
 if(s.view==Code){clear(s.digits);s.stamp=0;}
 s.view=v;s.row=std::clamp(row,0,count()-1);
 s.fromTop=top(s.row,count());s.fromRow=s.row;s.opened=now;
 s.scrolled=now-160;s.error=nullptr;s.first=0;s.show=false;
 dirty=true;
}
static void list(int slot=-1){
 auto& s=*state;
 clear(s.item);s.item=Entry{};clear(s.generated);
 s.existing=s.edited=s.inlineGen=false;s.slot=-1;
 int row=0;
 if(slot>=0&&match(s.book->rows[slot])){
  for(int i=0;i<=slot;++i)row+=match(s.book->rows[i]);
 }
 go(Directory,row);
}
static void startNew(bool useGenerated=false){
 auto& s=*state;
 int slot=s.book->freeSlot();
 if(slot<0){
  clear(s.generated);list();problem(s.book->missing?"Check microSD, then reopen":"All 128 slots in use");return;
 }
 s.slot=slot;s.existing=false;s.edited=useGenerated;s.item=Entry{};
 if(useGenerated){memcpy(s.item.password,s.generated,sizeof s.generated);clear(s.generated);}
 go(Edit,0);
}
static void request(disk::Op op){
 auto& s=*state;
 if(!disk::submit(op,op==disk::List?0:s.slot,op==disk::Write?&s.item:nullptr,s.existing)){
  problem("Storage busy. Try again");return;
 }
 s.source=s.view;go(Wait);
}
void authenticated(){
 if(!state||!disk::guarded()||!((state->view==Start)||(state->view==Reveal&&state->showGen)))return;
 request(disk::List);
}
static void unlock(){
 auto& s=*state;
 if(!disk::guarded()){
  s.source=s.view;go(NeedPin);return;
 }
 if(!s.book)access50::show(access50::OpenPasswords);
 else if(s.view==Reveal)startNew(true);
 else list();
}
static void reply(){
 auto& s=*state;
 if(disk::busy())return;
 auto j=disk::reply.exchange(nullptr);
 if(!j)return;
 if(!j->ok){
  if(j->op==disk::Read)list(s.slot);
  else if(j->op==disk::List)go(s.source,s.codes);
  else go(Edit,5);
  problem(j->op==disk::Write?"Save failed. Check space and SD":"Can't read storage. Check SD");
 }else switch(j->op){
 case disk::List:
  s.book=j->catalog;j->catalog=nullptr;
  if(s.source==Reveal)startNew(true);else list();
  break;
 case disk::Read:
  s.item=j->entry;s.existing=true;s.edited=false;
  s.preview=false;go(s.codes?Code:Details);break;
 case disk::Write:
  disk::summarize(s.book->rows[j->slot],j->entry);
  if(!match(s.book->rows[j->slot]))s.codes=!s.codes;
  list(s.slot);break;
 case disk::Delete:
  clear(s.book->rows[s.slot]);list();break;
 }
 disk::release(j);
}
static const char* revealText(){
 const auto& s=*state;
 return s.showGen?s.generated:s.showUser?s.item.user:s.item.password;
}
static void reveal(bool gen,bool user=false){
 auto& s=*state;
 s.showGen=gen;s.showUser=user;
 go(Reveal);
}

static void toggleQR(){
 auto& s=*state;
 if(s.qr){clearQR();return;}
 if(!s.book||!s.existing||s.showGen||s.showUser||!s.item.password[0])return;
 auto code=new(std::nothrow) cardqr::Code;
 auto encoder=new(std::nothrow) cardqr::Encoder;
 const bool ok=code&&encoder&&encoder->make(*code,s.item.password,strlen(s.item.password));
 disk::dispose(encoder);
 if(!ok){disk::dispose(code);problem("QR unavailable");return;}
 s.qr=code;scrubScene();
}
static void generate(){
 auto& s=*state;
 if(s.policy.generate(s.generated,vault50::passwordRandom))reveal(true);
 else problem("Random source unavailable");
}
static int limit(Field f){
 constexpr int maxChars[]={32,80,128,144,3,3};
 return maxChars[f];
}
static void edit(Field f){
 auto& s=*state;
 go(Writing);
 s.field=f;clear(s.draft);
 if(f==Size||f==Period)snprintf(s.draft,sizeof s.draft,"%u",f==Size?s.policy.length:s.item.otp.period);
 else if(f!=Setup)strcpy(s.draft,f==Label?s.item.label:f==User?s.item.user:s.item.password);
 s.caret=strlen(s.draft);s.typed=now;
}
static void done(){
 auto& s=*state;
 auto f=s.field;
 if(f==Setup){
  if(!s.item.otp.enroll(s.draft)){problem("Invalid Base32. Check the setup key");return;}
  s.edited=true;go(Options,5);return;
 }
 if(f==Period||f==Size){
  int n=atoi(s.draft);
  if(f==Size){
   if(n<8||n>128){problem("Choose 8 to 128");return;}
   s.policy.length=n;go(Generate);
  }else{
   if(n<1||n>120){problem("Choose 1 to 120 seconds");return;}
   s.item.otp.period=n;s.edited=true;go(Options,3);
  }
  return;
 }
 if(f==Label&&!s.draft[strspn(s.draft," ")]){problem("Give the entry a name");return;}
 auto& r=s.item;
 char* out=f==Label?r.label:f==User?r.user:r.password;
 if(strcmp(out,s.draft)){
  clear(out,limit(f)+1);strcpy(out,s.draft);s.edited=true;
 }
 go(Edit,s.existing?int(f):f==Label?(s.codes?4:1):f==User?2:5);
}
static void typeKey(int k){
 auto& s=*state;auto& a=s.draft;
 int n=strlen(a);
 if(k==13){done();return;}
 if(k==9){s.show=!s.show;s.typed=now;return;}
 if(k==PShell::LEFT&&s.caret>0)--s.caret;
 if(k==PShell::RIGHT&&s.caret<n)++s.caret;
 if(k==PShell::UP||k==PShell::HOMEKEY)s.caret=0;
 if(k==PShell::DOWN||k==PShell::ENDKEY)s.caret=n;
 if(k==8||k==PShell::DELKEY){
  if(s.caret){--s.caret;memmove(a+s.caret,a+s.caret+1,n-s.caret);}
 }else if(k>=32&&k<=126){
  if((s.field==Period||s.field==Size)&&(k<'0'||k>'9'))return;
  if(n==limit(s.field)){problem("Character limit reached");return;}
  memmove(a+s.caret+1,a+s.caret,n-s.caret+1);
  a[s.caret++]=char(k);
 }
 s.typed=now;
}
static int detailAction(int row){
 const auto& e=state->item;
 if(e.password[0]&&!row--)return 0;
 if(e.user[0]&&!row--)return 1;
 if(e.otp.length&&!row--)return 2;
 return 3;
}
static void hide(){
 auto& s=*state;
 if(s.showGen){clear(s.generated);go(Generate);}
 else go(Details,s.showUser&&s.item.password[0]);
}
bool back(){
 if(!state)return false;
 auto& s=*state;
 switch(s.view){
 case Start:return false;
 case Wait:break;
 case NeedPin:go(s.source,s.codes);break;
 case Directory:go(Start,s.codes);break;
 case Details:list(s.slot);break;
 case Code:if(s.preview)go(Options,5);else if(s.codes)list(s.slot);else go(Details,!!s.item.password[0]+!!s.item.user[0]);break;
 case Edit:if(s.edited)go(Discard);else list(s.slot);break;
 case Discard:go(Edit,5);break;
 case Remove:go(Edit,6);break;
 case ClearKey:go(Options,7);break;
 case Writing:
  if(s.field==Setup||s.field==Period)go(Options,s.field==Setup?0:3);
  else if(s.field==Size)go(Generate,1);
  else go(Edit,s.field);
  break;
 case Options:go(Edit,4);break;
 case Help:go(Options,0);break;
 case Generate:go(s.inlineGen?Edit:Start,s.inlineGen?3:2);break;
 case Reveal:hide();break;
 }
 return true;
}
static void configure(int delta,bool enter){
 auto& s=*state;
 if(s.view==Generate){
  Policy& p=s.policy;
  switch(s.row){
  case 0:if(enter)generate();break;
  case 1:if(enter)edit(Size);else p.length=std::clamp(p.length+delta,8,128);break;
  case 6:p.avoid=!p.avoid;break;
  default:{
   int bit=1<<(s.row-2);
   if(p.groups==bit)problem("Keep at least one group on");
   else p.groups^=bit;
   break;
  }}
 }else{
  auto& f=s.item.otp;
  switch(s.row){
  case 0:if(enter)edit(Setup);break;
  case 1:f.algorithm=(f.algorithm+delta+3)%3;s.edited=true;break;
  case 2:f.digits=f.digits==6?8:6;s.edited=true;break;
  case 3:
   if(enter)edit(Period);
   else{f.period=std::clamp(f.period+delta,1,120);s.edited=true;}
   break;
  case 4:if(enter)go(Help);break;
  case 5:
   if(!enter)break;
   if(!f.length)problem("Enter a setup key first");
   else{s.preview=true;go(Code);}
   break;
  case 6:if(enter)go(Edit,5);break;
  case 7:if(enter)go(ClearKey);break;
  }
 }
}
void key(int k){
 if(!state)return;
 auto& s=*state;
 s.error=nullptr;dirty=true;
 if(s.view==Writing){typeKey(k);return;}
 const bool enter=k==13;
 int d=k==PShell::UP?-1:k==PShell::DOWN?1:k==PShell::PGUP?-4:k==PShell::PGDN?4:0;
 if(s.view==Reveal){
  if(k=='q'||k=='Q'){toggleQR();return;}
  if(s.qr){if(enter)hide();return;}
  if(d){
   int last=std::max(0,(int(strlen(revealText()))+11)/12-3);
   s.first=std::clamp(s.first+d,0,last);
  }
  if(s.showGen&&(k=='g'||k=='G'))generate();
  if(enter){
   if(!s.showGen)hide();
   else if(s.inlineGen){
    memcpy(s.item.password,s.generated,sizeof s.generated);clear(s.generated);
    s.edited=true;go(Edit,5);
   }else{s.codes=false;unlock();}
  }
  return;
 }
 if(d){
  int n=count(),r=std::clamp(s.row+d,0,n-1);
  if(n>1&&r!=s.row){
   s.fromRow=s.row;s.fromTop=top(s.row,n);s.row=r;s.scrolled=now;
  }
  return;
 }
 if(s.view==Options&&(k=='h'||k=='H')){go(Help);return;}
 if(s.view==Generate||s.view==Options){
  if(enter||k==PShell::LEFT||k==PShell::RIGHT)configure(k==PShell::LEFT?-1:1,enter);
  return;
 }
 if(!enter&&!(s.view==Code&&(k=='e'||k=='E')))return;
 switch(s.view){
 case Start:
  if(s.row==2){s.inlineGen=false;go(Generate);}
  else{s.codes=s.row==1;unlock();}
  break;
 case NeedPin:access50::configure();go(s.source,s.codes);break;
 case Directory:
  if(!s.row)startNew();
  else{s.slot=slotAt(s.row);request(disk::Read);}
  break;
 case Details:
  switch(detailAction(s.row)){
  case 0:reveal(false);break;
  case 1:reveal(false,true);break;
  case 2:s.preview=false;go(Code);break;
  case 3:go(Edit);break;
  }
  break;
 case Code:if(!s.preview&&!enter)go(Edit,4);else back();break;
 case Edit:
  if(s.row<3)edit(Field(s.row));
  else if(s.row==3){s.inlineGen=true;go(Generate);}
  else if(s.row==4)go(Options);
  else if(s.row==5){
   if(!s.item.valid())problem(s.item.label[0]?"Add a password or setup key":"Add a name first");
   else request(disk::Write);
  }else go(Remove);
  break;
 case Discard:list(s.slot);break;
 case Remove:request(disk::Delete);break;
 case ClearKey:clear(s.item.otp);s.item.otp=Factor{};s.edited=true;go(Edit,4);break;
 case Help:edit(Setup);break;
 default:break;
 }
}
static void refreshCode(){
 auto& s=*state;
 auto t=time(nullptr);
 const auto& f=s.item.otp;
 bool trusted=wall::valid(t)&&!wall::approximate;
 if(!trusted){if(s.stamp){clear(s.digits);s.stamp=0;dirty=true;}return;}
 if(s.stamp!=t){
  if(!s.stamp||uint64_t(t)/f.period!=uint64_t(s.stamp)/f.period)f.code(t,s.digits);
  s.stamp=t;dirty=true;
 }
}
static void tick(){
 if(blank||audio::alarming()||planner::ringing()||comm50::overlay()||access50::locked()){
  if(access50::state==access50::OpenPasswords&&!access50::writing()){
   uint32_t prior=lastKey;access50::end();lastKey=prior;
  }
  close();return;
 }
 if(access50::active())return;
 if(!state)open();
 if(!state)return;
 auto& s=*state;
 if((s.view!=Start||s.book)&&now-lastKey>=60000){open();return;}
 if(s.view==Wait)reply();
 if(s.view==Code)refreshCode();
 if(s.view==Reveal&&now-lastKey>=20000)hide();
 if(s.view==Writing&&s.show&&now-s.typed>=15000){s.show=false;dirty=true;}
}
static int shift(){
 if(!profile.full||now-state->opened>=176)return 0;
 float t=1.f-(now-state->opened)/176.f;
 return int(14*t*t*t+.5f);
}
static void legend(const char* text){
 auto& c=scene;
 if(state->error)c.text(120,125,state->error,Mini,profile.theme==2?rgb(0x9b242c):rgb(0xffaaa4),230,1);
 else c.keys(120,125,text,c.accent,c.muted);
}
static void header(const char* name,const char* tag=""){
 auto& c=scene;int x=shift();
 c.icon(x+7,3,52,20);
 char clipped[42];
 int w=std::min(193,194-ui::width(tag,Mini));
 c.text(x+33,13,ellipsize(clipped,name,Bold,w),Bold,c.fg,w);
 c.text(231,13,tag,Mini,c.accent,78,2);
 clear(clipped);
}
static void scale(int total,int visible,int start,int y,int h){
 if(visible>=total)return;
 auto& c=scene;int size=std::max(7,h*visible/total);
 c.box(235,y,2,h,c.plate,1);
 c.box(235,y+(h-size)*start/(total-visible),2,size,c.accent,1);
}
static void homeView(){
 auto& c=scene;auto& s=*state;
 header("Passwords",s.book?"Unlocked":disk::guarded()?"Locked":"Local");
 static const char* names[]={"Saved logins","Authenticator","Generator"};
 static const char* descriptions[]={"Usernames and passwords","Time-based sign-in codes","Create a random password"};
 for(int i=0;i<3;++i){
  int x=shift()+6,y=26+31*i;
  bool sel=i==s.row;
  Color ink=sel?c.focus:c.fg;
  Color tint=sel?c.focus:c.accent;
  c.surface(x,y,228,29,10,sel?mix(c.accent,c.fg,2):mix(c.plate,c.accent,1),sel?c.accent:c.plate,sel?c.accent:mix(c.bg,c.plate,12));
  int a=x+17,b=y+14;
  if(!i){
   c.arc(a,b-4,5,2,270,180,tint);
   c.box(a-5,b-5,2,7,tint);c.box(a+4,b-5,2,7,tint);
   c.box(a-8,b-2,17,10,tint,3);c.dot(a,b+2,1,sel?c.accent:c.plate);
  }else if(i==1){
   c.arc(a,b,9,2,0,360,tint);
   c.box(a,b-5,2,6,tint,1);c.line(a,b,a+4,b+2,tint);
  }else{
   c.box(a-8,b-8,17,17,tint,4);
   for(int j=-1;j<=1;j++){
    c.dot(a+4*j,b+4*j,1,sel?c.accent:c.plate);
    c.dot(a+4*j,b-4*j,1,sel?c.accent:c.plate);
   }
  }
  c.text(x+35,y+9,names[i],Nav,ink,175);
  c.text(x+35,y+21,descriptions[i],Mini,sel?mix(ink,c.accent,3):c.muted,180);
  c.text(x+214,b,">",Nav,tint,14,1);
 }
 legend("Enter = Open    Esc = Exit");
}
static void labels(int i,const char*& label,const char*& value,char (&n)[12]){
 auto& s=*state;auto& r=s.item;auto& f=r.otp;
 const char* on[]={"Off","On"};
 switch(s.view){
 case Directory:
  if(!i)label=s.codes?"+  Add authenticator":"+  New login";
  else{
   auto& row=s.book->rows[slotAt(i)];
   label=row.label;value=row.otp&&row.password?"Both":">";
  }
  break;
 case Details:{
  static const char* actions[]={"Show password","Show username","View code","Edit entry"};
  label=actions[detailAction(i)];value=">";break;
 }
 case Edit:{
  static const char* fields[]={"Name","Username","Password","Generate password","Authenticator","Save entry","Delete entry"};
  label=fields[i];
  value=!i?(*r.label?r.label:"Required"):i==1?(*r.user?r.user:"Optional"):i==2?(*r.password?"Set":"Add"):
    i==4?(f.length?"Set":"Add"):">";
  break;
 }
 case Generate:{
  static const char* options[]={"Make password","Length","Uppercase   A-Z","Lowercase   a-z","Numbers   0-9","Symbols   #$%","Skip lookalikes"};
  label=options[i];
  if(!i)value=">";
  else if(i==1){snprintf(n,sizeof n,"%d",s.policy.length);value=n;}
  else value=on[i==6?s.policy.avoid:bool(s.policy.groups&(1<<(i-2)))];
  break;
 }
 case Options:{
  static const char* rows[]={"Setup key","Algorithm","Digits","Period","Where is my key?","Preview code","Done","Remove key"};
  static const char* types[]={"SHA-1","SHA-256","SHA-512"};
  label=rows[i];
  if(!i)value=f.length?"Replace":"Base32";
  else if(i==1)value=types[f.algorithm];
  else if(i==2)value=f.digits==6?"6":"8";
  else if(i==3){snprintf(n,sizeof n,"%ds",f.period);value=n;}
  else value=">";
  break;
 }
 default:break;
 }
}
static void table(){
 auto& s=*state;auto& c=scene;
 int total=count(),first=top(s.row,total);
 char tag[18]="";
 if(s.view==Directory)snprintf(tag,sizeof tag,"%d saved",total-1);
 if(s.view==Edit)strcpy(tag,s.edited?"Unsaved":"");
 header(s.view==Directory?(s.codes?"Authenticator":"Saved logins"):s.view==Details?s.item.label:
  s.view==Generate?"Generator":s.view==Edit?(s.existing?"Edit entry":"New entry"):"Authenticator",tag);
 const int x=7+shift();
 float t=profile.full?std::min(1.f,(now-s.scrolled)/132.f):1.f;
 t=1-(1-t)*(1-t)*(1-t);
 int dy=int(lroundf((1-t)*22*(first-s.fromTop)));
 int sel=36+22*(s.row-first)+int(lroundf((1-t)*22*(s.fromRow-s.row)))+dy;
 c.surface(x,sel-10,224,21,8,mix(c.accent,c.fg,1),c.accent,c.accent);
 for(int i=std::max(0,first-4);i<std::min(first+8,total);++i){
  int y=36+(i-first)*22+dy;
  if(y<31||y>109)continue;
  const char* label="",*value="";
  char number[12]{},trimmed[40]{};
  labels(i,label,value,number);
  bool selected=abs(y-sel)<11;
  int v=std::min(106,width(value,Nav)),room=199-v;
  c.text(x+10,y,ellipsize(trimmed,label,Nav,room),Nav,selected?c.focus:c.fg,room);
  c.text(x+213,y,ellipsize(trimmed,value,Nav,v),Nav,selected?c.focus:c.accent,v,2);
  clear(trimmed);
 }
 scale(total,4,first,31,77);
 if(s.view==Options&&!s.row)legend("Enter = Key    H = Setup help");
 else if(s.view==Directory&&s.book->missing){
  if(total==1){
   c.text(120,70,"Check the microSD card",Nav,c.muted,220,1);
   c.text(120,86,"Reopen Passwords to retry",Mini,c.muted,220,1);
  }
  legend("Some entries unavailable. Check SD");
 }
 else if(s.view==Directory&&total==1){
  c.text(120,70,s.codes?"Need a setup key?":"No logins yet",Nav,c.muted,220,1);
  c.text(120,86,s.codes?"Choose Can't scan? on the service":"Choose New login to get started",Mini,c.muted,220,1);
  legend("Enter = Add    Esc = Back");
 }else if((s.view==Generate&&s.row)||(s.view==Options&&s.row>=1&&s.row<=3))
   legend("Left/Right = Adjust    Enter = Select");
 else legend("Enter = Select    Esc = Back");
}
static void writing(){
 auto& s=*state;auto& c=scene;
 static const char* fields[]={"Name","Username","Password","Setup key","Length","Period (seconds)"};
 int n=strlen(s.draft);char tag[18];
 snprintf(tag,sizeof tag,"%d / %d",n,limit(s.field));header(fields[s.field],tag);
 bool sensitive=s.field==Secret||s.field==Setup;
 bool hide=sensitive&&!s.show;
 int x=7+shift();
 c.surface(x,35,226,39,11,mix(c.plate,c.accent,2),c.plate,mix(c.plate,c.accent,5));
 int start=std::max(0,s.caret-23);
 if(!n)c.text(x+10,54,s.field==Setup?"Type the Base32 key":"Type here",Nav,c.muted,192);
 else for(int i=start;i<std::min(n,start+25);i++){
  if(hide)c.dot(x+14+(i-start)*8,54,2,c.fg);
  else{
   char ch[2]={s.draft[i],0};
   c.text(x+10+(i-start)*8,54,ch,Mono,c.fg,12);clear(ch);
  }
 }
 c.box(x+9+(s.caret-start)*8,45,1,18,c.accent);
 if(start)c.text(x+3,54,"<",Mini,c.accent,7);
 if(n>start+25)c.text(x+215,54,">",Mini,c.accent,8);
 c.text(120,88,s.field==Setup?"A-Z and 2-7. Spaces are fine":s.field==Size?"8 to 128 characters":
        s.field==Period?"Default 30. Check the service":"Fn + arrow = punctuation",Mini,c.muted,224,1);
 if(s.field==Setup)c.text(120,104,"Use the service's key, not a login code",Mini,c.muted,224,1);
 legend(sensitive?(hide?"Tab = Reveal    Enter = Apply":"Tab = Hide    Enter = Apply"):"Enter = Apply    Esc = Cancel");
}
static void fullText(){
 auto& s=*state;auto& c=scene;
 if(s.qr){
  const int side=s.qr->side,zoom=135/(side+8),start=(135-zoom*side)/2;
  c.box(0,0,135,135,0xffff);
  c.qr(start,start,s.qr->modules,side,zoom);
  c.text(187,21,"Password",Bold,c.accent,96,1);
  c.text(187,49,"Scan with",Nav,c.fg,96,1);
  c.text(187,65,"your phone",Nav,c.fg,96,1);
  c.keys(187,99,"Q = Text",c.accent,c.muted,96);
  c.keys(187,117,"Enter = Hide",c.accent,c.muted,96);
  return;
 }
 auto value=revealText();
 int len=strlen(value),rows=(len+11)/12;
 char position[20];snprintf(position,sizeof position,"%d-%d / %d",12*s.first+1,std::min(len,12*s.first+36),len);
 header(s.showGen?"Generated":s.showUser?"Username":"Password",position);
 int x=shift();
 c.box(7+x,26,224,88,rgb(0x0e1b30),12);
 int y=28+(3-std::min(3,rows))*14;
 for(int i=12*s.first;i<len&&i<12*s.first+36;i++){
  int j=i%12;
  c.sprite(x+17+16*j+8*(j/4),y+28*(i/12-s.first),art::glyphs[value[i]-32]);
 }
 scale(rows,3,s.first,34,72);
 legend(s.showGen?(rows>3?"Up/Down = Scroll    G = New    Enter = Use":"G = Regenerate    Enter = Use"):
   s.showUser?(rows>3?"Up/Down = Scroll    Enter = Hide":"Enter = Hide    Esc = Back"):
   rows>3?"Up/Down = Scroll    Q = QR    Enter = Hide":"Q = QR code    Enter = Hide    Esc = Back");
}
static void codeView(){
 auto& s=*state;auto& c=scene;
 auto& f=s.item.otp;
 header(*s.item.label?s.item.label:"Authenticator",s.preview?"Preview":"");
 int x=shift();
 if(!s.stamp||!s.digits[0]){
  c.text(120+x,56,!s.stamp?"Time needed":"Code unavailable",Bold,c.fg,215,1);
  c.text(120+x,78,!s.stamp?"Settings > Date & time":"Reopen the entry to retry",Nav,c.muted,225,1);
 }else{
  unsigned left=f.period-s.stamp%f.period;
  c.surface(8+x,30,224,78,14,mix(c.plate,c.accent,2),c.plate,mix(c.plate,c.accent,4));
  char groups[10]={};int half=f.digits/2;
  memcpy(groups,s.digits,half);groups[half]=' ';memcpy(groups+half+1,s.digits+half,half);
  c.text(x+120,56,groups,Word,c.fg,206,1);clear(groups);
  char counter[24];snprintf(counter,sizeof counter,"New code in %us",left);
  c.text(x+120,83,counter,Nav,c.accent,200,1);
  c.box(x+25,96,190,3,c.bg,1);c.box(x+25,96,(190*left+f.period-1)/f.period,3,c.accent,1);
 }
 legend(s.preview?"Enter = Back":"E = Edit    Enter = Close");
}
static void notice(){
 auto& c=scene;auto& s=*state;
 int x=shift();
 if(s.view==Help){
  header("Find your setup key");
  static const char* steps[]={"On the site, turn on two-step","sign-in. Pick Authenticator app.","By the QR code, look for","Can't scan? or Setup key.","Type the key, not a login code."};
  for(int i=0;i<5;++i)c.text(12+x,35+17*i,steps[i],Nav,i==3?c.accent:c.fg,220);
  legend("Enter = Type key    Esc = Back");return;
 }
 if(s.view==Wait){
  c.arc(120,52,15,3,0,360,c.plate);c.arc(120,52,15,3,(now/3)%360,235,c.accent);
  c.text(120,86,s.source==Edit?"Saving entry...":s.source==Remove?"Deleting entry...":"Opening vault...",Nav,c.muted,206,1);return;
 }
 bool pin=s.view==NeedPin;
 c.icon(x+102,12,52,36);
 c.text(x+120,65,pin?"Set a device passcode":s.view==Discard?"Discard changes?":s.view==ClearKey?"Remove setup key?":"Delete this entry?",Bold,c.fg,226,1);
 c.text(x+120,89,pin?"Required to save logins and codes":s.view==Remove?"This cannot be undone":s.view==ClearKey?"Save the entry to apply":"Your edits will be lost",Nav,c.muted,225,1);
 legend(pin?"Enter = Set up    Esc = Back":"Enter = Confirm    Esc = Cancel");
}
void draw(){
 if(!state){scene.text(120,67,"Passwords unavailable",Bold,scene.muted,220,1);return;}
 scene.privateFrame=true;
 switch(state->view){
 case Start:homeView();break;
 case Directory:case Details:case Edit:case Options:case Generate:table();break;
 case Writing:writing();break;
 case Reveal:fullText();break;
 case Code:codeView();break;
 default:notice();break;
 }
}
}
