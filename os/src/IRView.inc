static void beacon(int x,int y,int phase,Color color){
 scene.dot(x,y+6,2,color);
 for(int j=0;j<3;++j){
  int a=std::max(6,15-abs(phase-5*j));
  scene.arc(x,y+7,6+j*5,2,311,98,mix(scene.plate,color,a));
 }
}
static void toolkit(){
 auto& c=scene;
 for(int i=0;i<(pocketboard::adv()?4:3);++i){
  const bool wide=i==2&&!pocketboard::adv();
  int a=weight(i),x=6+(i%2)*116;
  int y=27+(i/2)*45+lift()+2-a/6;
  Color color=rgb(0xffffff);
  panel(i,x,y,wide?227:111,41,11);
  if(wide)x+=58;
  if(i==1||i==2){
   int cx=x+55,cy=y+13;
   const Color light=i==1?rgb(0xffaf6c):rgb(0xc78aff),shade=i==1?rgb(0xd54e33):rgb(0x6943d7);
   c.surface(cx-11,cy-11,22,22,6,mix(light,c.fg,a/7),shade,light);
   if(i==1){
    c.box(cx-8,cy-6,16,10,color,2);c.box(cx-6,cy-4,12,6,shade,1);
    c.box(cx-1,cy+3,2,3,color);c.box(cx-5,cy+6,10,1,color);
    c.line(cx-2,cy-3,cx+2,cy-1,color);c.line(cx-2,cy+1,cx+2,cy-1,color);
    c.line(cx-2,cy-2,cx-2,cy,color);
   }else{
    c.dot(cx,cy+5,2,color);c.arc(cx,cy+6,7,2,310,100,color);
    c.arc(cx,cy+6,12,2,310,100,color);
   }
  }
  else c.icon(x+44,y+2,i==0?1:39,22,11+a/3);
  c.text(x+55,y+31,rows[i].label,Nav,mix(c.muted,c.fg,6+a*3/5),107,1);
 }
 c.hint("Arrows = Choose    Enter = Open");
}
static void presentation(int offset){
 using namespace remote;
 auto& c=scene;
 const uint32_t elapsed=(now-at)/1000;
 char duration[18];
 if(elapsed<3600)snprintf(duration,sizeof duration,"%02u:%02u",unsigned(elapsed/60),unsigned(elapsed%60));
 else snprintf(duration,sizeof duration,"%u:%02u:%02u",unsigned(elapsed/3600),unsigned(elapsed/60%60),unsigned(elapsed%60));
 const uint32_t age=now-slideAt;
 int pulse=slideKey&&age<290?int((1.f-ease(age,290))*15):0;
 const bool recent=slideKey&&age<660;
 const char* action=slideKey==79?"Next":slideKey==80?"Previous":slideKey==41?"End show":slideKey==5?"Black":"White";
 const int cy=55+offset;
 c.surface(7,cy-27,226,56,14,mix(c.plate,c.accent,1+pulse/4),mix(c.bg,c.plate,10),mix(c.plate,c.accent,3+pulse/2));
 for(int j:{-1,1}){
  int x=120+89*j+((j==1&&slideKey==79)||(j==-1&&slideKey==80)?j*pulse/4:0);
  c.arc(x,cy,16,1,0,360,mix(c.plate,c.accent,7+pulse/3));
  for(int n=0;n<2;++n){
   c.line(x+j*(3+n),cy,x-j*(3-n),cy-6,c.accent);
   c.line(x+j*(3+n),cy,x-j*(3-n),cy+6,c.accent);
  }
 }
 c.text(120,cy-7,duration,ui::width(duration,Hero)>132?Bold:Hero,c.fg,132,1);
 c.text(120,cy+16,recent?action:windows50::remotePause?"Wi-Fi paused":page.p==Typing?"USB-C":"Bluetooth",Mini,c.accent,124,1);
 c.keys(120,96,"Left = Back    Enter = Next",c.accent,c.fg,226);
 c.keys(120,111,"B / W = Blank    Esc = End",c.accent,c.fg,226);
 c.hint("G0 = Back to Remote");
}
static void infraredView(){
 using namespace remote::infrared;
 auto p=remote::infrared::panel();if(!p)return;
 auto& s=*p;auto& c=scene;
 const int lift=lroundf(5*(1.f-ease(now-s.changed,175)));
 const int slideBy=lroundf(5*s.offset*(1.f-ease(now-s.shifted,145)));
 char a[70],b[38],counter[28];
 auto title=[&](const char* t,const char* right){
  c.text(12,35+lift,ui::ellipsize(b,t,Nav,158),Nav,c.fg,158);
  c.text(228,35+lift,right,Mini,c.accent,59,2);
 };

 auto deviceName=[&](int index){
  const char* name=ir90::brand(index);
  const char* model=ir90::model(index,a+56);
  size_t size=strlen(name);
  if(!strncasecmp(name,model,size))return model;
  memcpy(a,name,size);
  a[size]=' ';
  strcpy(a+size+1,model);
  return static_cast<const char*>(a);
 };
 if(s.view==Pad){
  int n=ir90::keys(s.device);
  snprintf(counter,sizeof counter,"%d / %d",s.key+1,n);
  title(s.saved?s.book.records[s.slot].name:deviceName(s.device),counter);
  const int pulse=s.transmitted?lroundf(15*(1.f-ease(now-s.tx.start,295))):0;
  for(int i=0;i<4;++i){
   int index=(s.key/4)*4+i;
   if(index>=n)break;
   int x=7+(i%2)*116,y=48+lift+(i/2)*34;
   bool hot=s.key==index;
   if(hot)y+=abs(slideBy)/2;
   if(hot)c.surface(x,y,110,30,10,mix(c.plate,c.accent,5+pulse/2),mix(c.plate,c.accent,1+pulse/2),c.accent);
   else c.box(x,y,110,30,c.plate,10);
   const char* label=ir90::label(s.device,index,a);
   auto face=ui::width(label,Nav)>98?Mini:Nav;
   c.text(x+55,y+15,ui::ellipsize(b,label,face,98),face,hot?mix(c.accent,c.fg,pulse):c.fg,98,1);
  }
  c.hint(s.saved?"Arrows = Choose    Enter = Send":"Enter = Send    Tab = Save");return;
 }
 if(s.view==Auto){
  const int elapsed=std::min(1000,int(now-s.since));
  snprintf(counter,sizeof counter,"%d / %d",s.trial,s.trials);title("Testing",counter);
  const int y=74+lift;
  c.surface(7,y-26,226,56,13,mix(c.plate,c.accent,2),c.plate,mix(c.plate,c.accent,6));
  c.arc(38,y+2,20,2,0,360,mix(c.plate,c.accent,4));
  if(profile.full)c.arc(38,y+2,20,2,270,360*elapsed/1000,c.accent);
  beacon(38,y+3,profile.full?(elapsed*15/1000):8,c.accent);
  c.text(68,y-7,ui::ellipsize(b,deviceName(s.device),Nav,150),Nav,c.fg,150);
  c.text(68,y+13,ui::ellipsize(b,ir90::label(s.device,s.key,a),Mini,149),Mini,c.accent,149);
  c.hint("Left = Previous    Enter = Match");return;
 }
 if(s.view==Locate){
  c.arc(120,61,15,2,profile.full?(now/4)%360:0,245,c.accent);
  c.text(120,97,"Finding saved remote",Nav,c.fg,218,1);c.hint("Esc = Cancel");return;
 }
 if(s.view==Forget||s.view==NameRemote){
  const bool deleting=s.view==Forget;
  const char* name=deleting?s.book.records[s.slot].name:*s.query?s.query:deviceName(s.device);
  c.text(120,46+lift,deleting?"Remove remote?":"Name this remote",Bold,c.fg,216,1);
  c.surface(12,63+lift,216,36,11,c.plate,mix(c.bg,c.plate,10),mix(c.plate,c.accent,9));
  c.text(120,81+lift,ui::ellipsize(b,name,Nav,197),Nav,deleting||*s.query?c.fg:c.muted,197,1);
  c.hint(deleting?"Enter = Remove    Esc = Cancel":"Type a name    Enter = Save");return;
 }
 int count=0,index=0;const char* titleText="";
 const char* hint="Arrows = Choose    Enter = Open";
 if(s.view==Shelf){
  titleText="My remotes";count=s.book.size+1;index=s.slot;
  if(!s.book.size){
   beacon(120,53+lift,11,c.accent);
   c.text(120,81+lift,"Add a remote",Bold,c.fg,213,1);
   c.text(120,101+lift,"Choose a device and brand",Mini,c.muted,218,1);
   c.hint("Enter = Start    Esc = Back");return;
  }
  if(index<int(s.book.size))hint="Enter = Open    Del = Remove";
 }else if(s.view==Category){titleText="Device type";count=ir90::categories();index=s.category;}
 else if(s.view==Brand){
  titleText=*s.query?s.query:ir90::category(s.category);index=s.brand;
  hint="Type a brand    Enter = Choose";
 }else{
  titleText=s.brand<0?ir90::category(s.category):ir90::brand(s.brand);count=s.hi-s.lo+1;index=s.model;
  hint=s.model?"Enter = Try    Esc = Back":!strcmp(ir90::category(s.category),"Fans")?"Fan on    Enter = Test 1/sec":"Enter = Test once per second";
 }
 if(s.view==Model&&!s.trials)snprintf(counter,sizeof counter,"%d / %d",index,count-1);
 else if(count)snprintf(counter,sizeof counter,"%d / %d",index+1,count);
 else snprintf(counter,sizeof counter,"Brand");
 title(titleText,counter);
 const bool miss=s.view==Brand&&*s.query&&(s.brand<0||strncasecmp(ir90::brand(s.brand),s.query,strlen(s.query)));
 if(miss){
  c.text(120,80,"No brand found",Nav,c.muted,220,1);c.hint("Del = Edit    Esc = Back");return;
 }
 for(int i=-1;i<=1;++i){
  int n=index+i;
  if(s.view==Brand){
   if(i)n=adjacent(s,index,i);
   if(i&&n==index)continue;
  }else if(n<0||n>=count||(s.view==Model&&!s.trials&&!n))continue;
  int y=79+lift+i*24+slideBy;
  if(y<49||y>109)continue;
  const char* label="";
  if(s.view==Shelf)label=n==int(s.book.size)?"+ Add a remote":s.book.records[n].name;
  else if(s.view==Category)label=ir90::category(n);
  else if(s.view==Brand)label=n<0?"Any brand":ir90::brand(n);
  else label=n==0?"Auto test":s.brand<0?deviceName(s.lo+n-1):ir90::model(s.lo+n-1,a);
  if(!i){
   c.surface(8,y-13,224,26,9,mix(c.plate,c.accent,4),c.plate,mix(c.plate,c.accent,10));
   c.line(215,y-4,219,y,c.accent);c.line(219,y,215,y+4,c.accent);
  }
  c.text(19,y,ui::ellipsize(b,label,Nav,189),Nav,i?c.muted:c.accent,189);
 }
 c.hint(hint);
}
