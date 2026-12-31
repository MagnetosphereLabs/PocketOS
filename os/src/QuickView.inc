#include "FieldGuide.inc"
case RoomHome:{
 title("Room",r.pending?"Opening...":r.window.id==identity()&&identity()&&format()&&int32_t(now-r.window.last)<300?"CSI live":"Signal Lab");
 if(stationaryOnly()){
  for(int i=-6;i<=6;i++){
   int h=2+int((9-abs(i))*fabsf(sinf(now*.004f+i*.64f)));
   s.box(119+i*6,48-h,3,2*h,green,1);
  }
  s.text(120,76,"Watch motion",ui::Bold,ice,220,1);
  s.text(120,97,"Leave on a steady surface",ui::Mini,muted,221,1);
  foot("Enter   Start stationary CSI");break;
 }
 for(int i=0;i<3;++i){
  bool chosen=r.row==i;int y=41+i*29;
  auto fill=chosen?ui::rgb(0x103343):ui::rgb(0x0a1827);
  auto hue=chosen?green:muted;
  s.surface(8,y-13,224,26,7,fill,chosen?ui::rgb(0x092439):fill,chosen?ui::rgb(0x22626b):grid);
  if(i==2){
   for(int j=0;j<3;j++)s.box(18+j*2,y+4-j*4,17-j*2,2,hue,1);
  }else if(i){
   for(int j=0;j<5;j++){
    int h=chosen?2+int(6*fabsf(sinf(now*.006f+j*1.1f))):2+(j*5)%6;
    s.box(19+j*4,y-h,2,h*2,hue,1);
   }
  }else{
   s.box(18,y-8,18,16,hue,3);s.box(20,y-6,14,12,fill,2);
   s.box(22,y+5,5,4,fill);s.dot(34,y-6,4,fill);s.dot(34,y-6,2,hue);
  }
  s.text(48,y,i==2?"Saved areas":i?"Watch motion":r.fitted?"View map":"Map area",ui::Bold,chosen?ice:muted,163);
  if(chosen){s.line(215,y-4,219,y,hue);s.line(219,y,215,y+4,hue);}
 }
 foot(r.fitted?"N  New    L  Last    Tab  More":!r.row?"Enter at corner   L  Last   Tab  More":"Enter  Open    L  Last    Tab  More");
 break;
}
case QuickWalk:{
 int i=std::min(3,int(p.n));
 bool live=r.window.id==identity()&&identity()&&format()&&int32_t(now-r.window.last)<300;
 bool other=m.link&&identity()&&(m.link!=identity()||(m.csiFmt&&format()&&format()!=m.csiFmt));
 snprintf(stat,sizeof stat,"%s   %d / 4",other?"Link changed":live?"CSI live":identity()?"Wi-Fi":"Offline",i+1);
 title("Map room",stat);

 static constexpr int x[]={18,98,98,18,18},y[]={44,44,97,97,44};
 s.surface(18,44,81,54,3,ui::rgb(0x0a2432),ui::rgb(0x0d1c31),grid);
 for(int j=0;j<4;j++){
  int x0=x[j],y0=y[j],x1=x[j+1],y1=y[j+1];
  s.box(std::min(x0,x1)-1,std::min(y0,y1)-1,std::abs(x0-x1)+3,std::abs(y0-y1)+3,j<i?green:j==i?blue:grid,1);
 }
 for(int j=0;j<4;j++)s.dot(x[j],y[j],3,j<=i?green:j==i+1?ice:grid);
 int delta=int(age%1400);
 int ax=x[i]+(x[i+1]-x[i])*delta/1400,ay=y[i]+(y[i+1]-y[i])*delta/1400;
 s.dot(ax,ay,4,blue);s.dot(ax,ay,2,ice);
 s.arc(x[i+1],y[i+1],7+int((age/150)%3),1,0,360,green);
 s.text(171,49,!i?"Walk to the":"Turn right",ui::Bold,ice,126,1);
 s.text(171,69,!i?"next corner":i==3?"Back to start":"Next corner",ui::Bold,green,126,1);
 if(!i)snprintf(buf,sizeof buf,"Room on your right");
 else if(r.atlas.frames)snprintf(buf,sizeof buf,"%lu samples",(unsigned long)r.atlas.frames);
 else if(m.count)snprintf(buf,sizeof buf,"%d readings",int(m.count));
 else snprintf(buf,sizeof buf,"Keep walking");
 s.text(171,95,buf,ui::Mini,muted,127,1);
 foot(i==3?"Press Enter at the start":"Press Enter at the corner");
 break;
}
case Summary:{
 int n=r.atlas.count()?r.atlas.count()+r.atlas.extra:m.profiles();
 bool changes=n&&!r.row;
 snprintf(stat,sizeof stat,"%d points",changes?n:r.atlas.count()?n:int(m.count));
 char el[38];title(*r.areas.current?ui::ellipsize(el,r.areas.current,ui::Bold,125):changes?"CSI change":"Your map",stat);plot(r,s,now);
 foot(r.autoWatch?"Set it down and step back":!n?"Enter  Watch motion    Tab  More":
      changes?"Up  Signal   Enter  Motion   Tab  More":"Up  CSI   Enter  Motion   Tab  More");break;
}
case Resting:{
 bool linked=identity()!=0;
 bool noData=linked&&age>4600&&!format();
 if(mapped99(r)&&linked&&!noData){
  uint32_t elapsed=now-r.started;
  int left=30-int(std::min(leave99,elapsed>settle99?(elapsed-settle99)/1000:0u));
  bool down=elapsed>=settle99;
  title("Calibration",down?"Settling":"Placement");
  snprintf(buf,sizeof buf,"%d s",left);
  s.arc(49,69,29,4,0,360,grid);
  s.arc(49,69,29,4,-90,12*(30-left)+2,blue);
  s.text(49,69,buf,ui::Bold,ice,52,1);
  s.text(155,55,down?"Step back":"Set it down",ui::Bold,ice,145,1);
  s.text(155,80,down?"Then stay still":"On a steady spot",ui::Body,green,146,1);
  foot(r.canSave&&!r.areas.current[0]?"Enter  Save area    Esc  Map":
        r.reason?r.reason:cueHint99());break;
 }
 title("Motion",linked?"Wi-Fi":"Offline");
 center(42,!linked?"Connect to Wi-Fi":noData?"Waiting for Wi-Fi data":r.reason?r.reason:"You can stay here",muted);
 center(65,!linked?"Wi-Fi needed":noData?"Try near router":"Set it down",ice,true);
 for(int i=0;i<3;i++)s.dot(106+14*i,89,2+int(((age/200)%3)==unsigned(i)),int((age/200)%3)==i?green:grid);
 foot("Starts automatically    Esc  Back");break;
}
case Listening:{
 bool mapped=mapped99(r);
 int total=mapped?DSP::roomLearn+DSP::roomCheck:DSP::quickLearn+DSP::quickCheck;
 int n=std::min(total,int(r.quiet+r.check));
 bool sparse=age>3500&&r.received<20;
 title(mapped?"Calibration":"Motion",sparse?"Weak link":mapped&&r.quiet>=DSP::roomLearn?"Checking":"Learning");
 snprintf(buf,sizeof buf,"%d s",total-n);
 s.arc(49,69,29,4,0,360,grid);
 if(mapped||n)s.arc(49,69,29,4,-90,mapped?12*(leave99+n):360*n/total,green);
 s.text(49,69,buf,ui::Bold,ice,52,1);
 s.text(155,57,sparse?"Waiting for data":"Keep still",ui::Bold,ice,149,1);
 s.text(155,81,sparse?"Check Wi-Fi":mapped?(r.quiet>=DSP::roomLearn?"Final check":"Learning quiet"):"Stay beside it",ui::Body,green,151,1);
 foot(mapped?(r.canSave&&!r.areas.current[0]?"Enter  Save area    Esc  Map":cueHint99()):"Starts automatically    Esc  Back");break;
}
case Watching:{
 auto& h=r.history;
 int z=h.count?h.ago(0).zone:int(History::Gap);
 bool busy=r.csi&&r.active;
 auto col=busy?warm:green;
 if(r.field.usable){
  char el[38];
  title(*r.areas.current?ui::ellipsize(el,r.areas.current,ui::Bold,126):"Motion map",r.monitor.learning?"Settling":r.monitor.carry?"Walking":age<2800?"Ready":r.csi?"Live":"Listening");
  fieldView(r,s,now);
  foot(*r.areas.current?"Enter  Areas    Esc  Map":"Enter  Save area    Esc  Map");break;
 }
 title("Motion",r.csi?"Live":"Listening");
 const char* msg=!r.csi?"Listening":!busy?"Quiet":z==0?"Near start":z==1?"Far corner":"Movement";
 if(r.pattern){

  static constexpr int x[]={16,87,87,16},y[]={38,38,79,79};
  static constexpr const char* areas[]={"First wall","Right wall","Far wall","Left wall"};
  for(int j=0;j<4;j++){
   int b=(j+1)%4,mx=(x[j]+x[b])/2,my=(y[j]+y[b])/2;
   bool hit=busy&&z==j;
   s.box(std::min(x[j],x[b])-1,std::min(y[j],y[b])-1,std::abs(x[j]-x[b])+3,
         std::abs(y[j]-y[b])+3,hit?warm:grid,1);
   if(hit)s.arc(mx,my,5+int((now/130)%5),1,0,360,warm);
   if(j==r.receiverEdge){s.dot(mx,my,4,night);s.dot(mx,my,3,blue);}
  }
  bool hit=busy&&z>=0&&z<4;
  s.text(161,47,hit?"CSI match":busy?"No clear match":"Motion",ui::Mini,muted,138,1);
  s.text(161,68,hit?areas[z]:msg,ui::Bold,r.csi?col:muted,140,1);
 }else{
  for(int i=0;i<3;i++)s.arc(44,59,9+i*7+(busy?int((now/90)%5):0),1,0,360,ui::mix(grid,col,4+i*4));
  s.dot(44,59,busy?6:3,col);
  s.text(153,58,msg,ui::Hero,r.csi?col:muted,158,1);
 }

 s.box(10,108,220,1,grid);
 for(int i=0;i<h.count;i++){
  auto& a=h.ago(i);
  if(a.zone==History::Gap)continue;
  int height=a.zone==History::Silent?2:std::clamp(int(a.score[2])/5,4,19);
  auto color=a.zone==History::Silent?green:a.zone==0?blue:a.zone==1?ui::rgb(0xc69aff):
    a.zone==2?ui::rgb(0xff8bb5):a.zone==3?ui::rgb(0x8899ff):warm;
  s.box(227-11*i/3,108-height,3,height,color,1);
 }
 foot(r.fromSummary?(*r.areas.current?"Enter  Areas    Esc  Map":"Enter  Save area    Esc  Map"):
      "Last 60 seconds    Esc  Back");break;
}
