namespace driveUI {
enum View:uint8_t { Prompt, Files, Confirm, Transfer, Done, Failed };
struct Panel {
 pdrive::State data{};
 uint32_t checked=0,entered=0,moved=0,retryAt=0;
 View view=Prompt;
 uint8_t row=0,from=0;
 bool opened=false,waiting=true,ejecting=false,retryVisible=false,usbDetected=false;
};
static Panel* panel=nullptr;
bool exclusive(){return panel&&panel->view==Transfer;}
bool moving(){
 return panel&&profile.full&&(now-panel->entered<175||
        (panel->view==Files&&now-panel->moved<130));
}
static void show(View view){
 auto& s=*panel;
 s.view=view;s.entered=now;s.from=s.row;dirty=true;
}
static void request(uint32_t first,uint8_t row){
 auto& s=*panel;
 if(!pdrive::browse(first)){toast("Drive busy");return;}
 s.row=s.from=row;s.waiting=true;s.checked=now-150;
 if(s.view!=Files)show(Files);
}
void tick(){
 if(!panel||!panel->opened)return;
 auto& s=*panel;
 if(exclusive())lastKey=now;
 if(s.retryAt&&now-s.retryAt>=1500){s.retryAt=0;dirty=true;}

 if((!s.waiting&&!exclusive())||now-s.checked<100)return;
 s.checked=now;
 auto& d=s.data;
 const bool oldHost=d.hostReady,oldRx=d.receiving;const int oldMode=d.mode;const auto oldSize=d.capacity,oldBytes=d.received;
 if(!pdrive::snapshot(d))return;
 const bool ready=d.mode==2&&pdrive::canRetry();
 const bool detected=ready&&!d.hostReady&&!d.received&&usbRecognized();
 if(ready!=s.retryVisible||detected!=s.usbDetected){s.retryVisible=ready;s.usbDetected=detected;dirty=true;}
 if(oldRx!=d.receiving||oldHost!=d.hostReady||oldMode!=d.mode||oldSize!=d.capacity||oldBytes!=d.received)dirty=true;
 if(d.mode>=1&&d.mode<=3){
  if(!exclusive())show(Transfer);
  return;
 }
 if(d.pending||d.mode==5)return;
 const bool loading=s.waiting;
 if(loading)dirty=true;
 s.waiting=false;
 if(d.mode==4){
  if(s.view!=Failed)show(Failed);
  return;
 }
 if(exclusive()){show(Done);return;}
 if(s.view==Files){

  if(loading&&!d.count&&d.first&&d.card){
   request(d.first>4?d.first-4:0,3);return;
  }
  if(!d.count||s.row>=d.count)s.from=s.row=d.count?uint8_t(d.count-1):0;
 }
}
void open(){
 if(!panel)panel=new(std::nothrow) Panel;
 if(!panel)return;
 auto& s=*panel;
 s.opened=pdrive::open();s.checked=now-150;
 show(Prompt);tick();
}
void close(){
 if(!panel)return;
 if(panel->opened)pdrive::close();
 memset(panel->data.rows,0,sizeof panel->data.rows);
 delete panel;panel=nullptr;
}
bool back(){
 if(!panel)return false;
 auto& s=*panel;
 if(exclusive())return true;
 if(s.view==Confirm){show(Files);return true;}
 if(s.view==Files||s.view==Done||(s.view==Failed&&s.data.card)){show(Prompt);return true;}
 return false;
}
void key(int k){
 using namespace PShell;
 if(!panel||!panel->opened){
  if(k==Enter)open();
  return;
 }
 auto& s=*panel;auto& d=s.data;
 const int ch=k>='A'&&k<='Z'?k+32:k;
 if(exclusive()){
  if(ch=='e'&&d.mode==2&&!d.receiving&&!s.ejecting){
   s.ejecting=true;pdrive::eject();s.checked=now-150;
  }else if(ch=='r'&&d.mode==2&&!s.ejecting&&pdrive::canRetry()&&pdrive::retry()){
   s.retryAt=now;s.checked=now-150;
  }
  return;
 }
 if(s.waiting||!d.card)return;
 if(s.view==Confirm){
  if(k==Enter){
   if(pdrive::erase(d.first+s.row)){
    s.waiting=true;s.checked=now-150;show(Files);
   }else{show(Files);toast("Drive busy");}
  }else if(ch=='n')show(Files);
  return;
 }
 if(s.view==Files){
  if(!d.count)return;
  if(k==8||k==DELKEY){show(Confirm);return;}
  if(k==LEFT||k==PGUP||(k==UP&&!s.row)){
   if(d.first)request(d.first>4?d.first-4:0,k==UP?3:s.row);
  }else if(k==RIGHT||k==PGDN||(k==DOWN&&s.row+1u>=d.count)){
   if(d.more)request(d.first+d.count,k==DOWN?0:s.row);
  }else if(k==UP||k==DOWN){
   s.from=s.row;s.row+=k==UP?-1:1;s.moved=now;
  }
  return;
 }
 if(ch=='f'){request(0,0);return;}

 if(s.view==Done||s.view==Failed){if(k==Enter)show(Prompt);return;}
 if(ch=='n'){pocket::back();return;}
 if(k==Enter||ch=='y'){
  if(!pdrive::connect()){toast("Drive busy");return;}

  s.waiting=true;s.ejecting=false;s.retryAt=0;s.checked=now-150;
  show(Transfer);lastKey=now;
 }
}
static void amount(char (&out)[20],uint64_t value){

 constexpr const char* units[]={"B","KB","MB","GB","TB","PB","EB"};
 unsigned unit=0;uint64_t scale=1;
 while(unit<6&&value/scale>=1000){++unit;scale*=1000;}
 unsigned whole=value/scale;
 if(unit){
  unsigned tenth=(value%scale+scale/20)/(scale/10);
  if(tenth==10||(whole>=100&&tenth>=5))++whole;
  else if(whole<100&&tenth){snprintf(out,sizeof out,"%u.%u %s",whole,tenth,units[unit]);return;}
  if(whole==1000&&unit<6){++unit;whole=1;}
 }
 snprintf(out,sizeof out,"%u %s",whole,units[unit]);
}
static void center(int y,const char* label,Face face,Color ink){
 scene.text(120,y,label,face,ink,228,1);
}
static void lines(int y,const char* label,int maxRows,Color ink){
 char part[72];
 for(int i=0;*label&&i<maxRows;++i){
  int n=fitPrefix(label,Mini,224);
  if(label[n]&&i+1<maxRows){
   int gap=n;
   while(gap>n/2&&label[gap]!=' ')--gap;
   if(label[gap]==' ')n=gap;
  }
  memcpy(part,label,n);part[n]=0;
  center(y+14*i,part,Mini,ink);
  label+=n;
  while(*label==' ')++label;
 }
}
static void hint(const char* label){scene.keys(120,125,label,scene.fg,scene.muted);}
static void fileList(int x){
 auto& c=scene;auto& s=*panel;auto& d=s.data;
 c.privateFrame=true;
 c.icon(9+x,3,54,19);c.text(34+x,13,"Files",Bold,c.fg,100);
 if(s.waiting||!d.count){
  center(60,s.waiting?"Reading drive":"No files yet",Bold,c.fg);
  if(!s.waiting)center(82,"Connect to a PC to add files",Body,c.muted);
  hint("Esc = Back");return;
 }
 char text[72],size[20];
 const char* selected=d.rows[s.row].name;
 const char* slash=strrchr(selected,'/');
 Face font=c.round?Round:Body;

 if(width(slash?slash+1:selected,font)>127){
  c.text(228+x,13,fitSuffix(selected,strlen(selected),Mini,148).first,Mini,c.accent,148,2);
 }else if(slash){
  memcpy(text,selected,slash-selected);text[slash-selected]=0;
  c.text(228+x,13,fitSuffix(text,strlen(text),Mini,148).first,Mini,c.accent,148,2);
 }else{
  snprintf(text,sizeof text,"#%u",unsigned(d.first+s.row+1));
  c.text(228+x,13,text,Mini,c.accent,112,2);
 }
 int pos=35+s.row*22;
 if(profile.full&&now-s.moved<130)pos+=int((s.from-s.row)*22*(1.f-ease(now-s.moved,130)));
 c.surface(x+6,pos-10,228,21,9,mix(c.plate,c.accent,5),c.plate,mix(c.plate,c.accent,7));
 for(unsigned i=0;i<d.count;++i){
  auto& r=d.rows[i];int y=35+22*i;
  const char* name=strrchr(r.name,'/');
  name=name?name+1:r.name;
  const char* ext=strrchr(name,'.');
  char type[9]="FILE";
  if(ext&&ext>name&&ext[1]){
   int j=0;
   while(ext[j+1]&&j<8){char a=ext[++j];type[j-1]=a>='a'&&a<='z'?a-32:a;}
   type[j]=0;
  }
  amount(size,r.size);
  c.text(x+12,y,ellipsize(text,name,font,127),font,c.fg,127);
  c.text(x+160,y,ellipsize(text,type,Mini,36),Mini,i==s.row?c.accent:c.muted,36,1);
  c.text(x+228,y,size,Mini,c.muted,49,2);
 }
 hint("Up/Dn = Move   Del = Delete   Esc = Back");
}
void draw(){
 auto& c=scene;
 if(!panel||!panel->opened){
  center(56,"USB Drive unavailable",Bold,c.fg);
  center(79,"Try again in a moment",Body,c.muted);
  hint("Enter = Retry    Esc = Back");return;
 }
 auto& s=*panel;auto& d=s.data;
 int offset=profile.full&&now-s.entered<175?int(8*(1.f-ease(now-s.entered,175))):0;
 if(s.view==Files&&d.card){fileList(offset);return;}
 if(s.view==Confirm){
  c.privateFrame=true;
  auto& r=d.rows[s.row];char size[20];amount(size,r.size);
  center(19+offset,"Delete this file?",Bold,c.fg);
  lines(40+offset,r.name,4,c.fg);
  center(103+offset,size,Mini,c.muted);hint("Enter = Delete    Esc = Cancel");return;
 }
 c.icon(102,5+offset,54,36);
 char value[20],detail[46];
 if(exclusive()){
  const bool ending=d.mode==3||s.ejecting;
  const bool live=d.mode==2&&!ending,waiting=live&&!d.hostReady,copying=live&&d.receiving;
  if(waiting&&!copying&&!d.received&&!s.retryAt&&s.retryVisible&&pdrive::canRetry()){
   usbWaitHelp(s.usbDetected);hint("E = Finish    R = Reconnect");return;
  }
  center(55+offset,ending?"Finishing transfer":copying?"Receiving files":waiting?"Waiting for computer":live?"USB Drive active":"Preparing drive",Bold,c.fg);
  center(76+offset,copying?"Keep USB connected":waiting?"Connect a USB data cable":live?"Open POCKETDRIVE on your PC":"Keep USB connected",Body,c.muted);
  if(d.received){amount(value,d.received);snprintf(detail,sizeof detail,"%s written",value);}
  else if(d.capacity){amount(value,d.capacity);snprintf(detail,sizeof detail,"%s drive",value);}
  else strcpy(detail,"Use a USB data cable");
  center(97+offset,detail,Mini,c.accent);
  if(copying)hint("Eject on PC when done");
  else if(live&&s.retryAt)hint("Reconnecting USB");
  else if(live&&pdrive::canRetry()){
   center(110,"Eject on PC before finishing",Mini,c.muted);
   hint("E = Finish    R = Reconnect");
  }else hint(waiting?"E = Finish":live?"Eject on PC, then press E":"Please wait");
  return;
 }
 if(s.waiting){
  center(68,"Checking microSD",Bold,c.fg);hint("Esc = Back");return;
 }
 if(!d.card){
  center(58+offset,"Insert a microSD card",Bold,c.fg);
  center(83+offset,"Then restart Pocket OS",Body,c.muted);
  center(101+offset,"to use USB Drive.",Body,c.muted);
  hint("Esc = Back");return;
 }
 if(s.view==Done){
  center(58+offset,"Safe to disconnect",Bold,c.fg);
  center(84+offset,"Files encrypted on microSD",Body,c.muted);
  hint("Enter = Done    F = Files");return;
 }
 if(s.view==Failed){
  center(57+offset,"USB Drive unavailable",Bold,c.fg);
  lines(77+offset,*d.status?d.status:"Try again in a moment",3,c.muted);
  hint("Enter = Back    F = Files");return;
 }
 center(54+offset,"Would you like to put",Bold,c.fg);
 center(74+offset,"Pocket OS in USB Drive mode?",Bold,c.fg);
 center(99+offset,"Files encrypted on microSD",Body,c.accent);
 hint("Enter = Yes    F = Files    Esc = No");
}
}
