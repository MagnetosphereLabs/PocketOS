namespace connectionUI {
int lift(){return lroundf(5.f*(1.f-ease(now-lastTransition,165)));}
int weight(int index){
 const int phase=lroundf(15*ease(now-lastSlide,132));
 if(index==page.selected)return oldRow==index?15:std::max(6,phase);
 return index==int(oldRow)?std::max(0,9-phase):0;
}
void panel(int index,int x,int y,int w,int h,int r){
 auto& c=scene;int t=weight(index);
 Color top=mix(c.plate,c.accent,1+t/3),base=mix(c.bg,c.plate,8);
 c.surface(x,y,w,h,r,top,mix(base,c.accent,t/5),mix(c.plate,c.accent,1+t));
}
void button(int i,int x,int width,const char* label,bool caution=false){
 auto& c=scene;
 int y=96+lift();
 panel(i,x,y,width,33,10);
 Color alert=c.bg==rgb(0xf5f8fa)?rgb(0x9f2c28):rgb(0xffada1);
 c.text(x+width/2,y+16,label,ui::width(label,Nav)>width-8?Mini:Nav,
        page.selected==i?c.accent:caution?alert:c.fg,width-6,1);
}
void radio(bool wifi){
 auto&c=scene;
 const bool on=wifi?wifiOn:keyhost::bleOn();
 const bool connectedNow=wifi?linked:keyhost::bleConnected();
 const int y=32+lift(),cy=y+29;
 panel(0,7,y,226,58,14);
 c.icon(20,cy-9,wifi?18:19,18);
 const char* name=wifi?(linked?connected:joining?ssid:"Wi-Fi"):"Pocket Keyboard";
 char shortName[36];
 if(wifi)name=ui::ellipsize(shortName,name,Nav,132);
 const char* state=wifi?(linked?ip:joining?"Connecting...":scanning?"Scanning...":on?"Not connected":"Off"):
     keyhost::bleReady()?"Connected":connectedNow?"Linking...":on?"Not connected":"Off";

 if(wifi && radios::wifi.active)state="Starting...";
 if(wifi && radios::stopping)state="Stopping...";
 if(!wifi && radios::ble.active)state="Starting...";
 const bool nameFocus=wifi&&linked&&page.selected==3;
 const bool ipFocus=wifi&&linked&&page.selected==4;

 if(nameFocus||ipFocus)c.box(43,y+(nameFocus?7:30),141,21,c.accent,6);
 c.text(48,y+18,name,ui::width(name,c.round?RoundBold:Bold)>132?Nav:Bold,nameFocus?c.focus:c.fg,132);
 c.text(48,y+41,state,Mini,ipFocus?c.focus:connectedNow?c.accent:c.muted,132);

 static Page lastPage=Welcome;
 static bool before=false,turning=false;
 static uint32_t entry=0,switched=0;
 if(lastPage!=page.p||entry!=lastTransition){
  lastPage=page.p;entry=lastTransition;turning=false;
 }else if(before!=on){switched=now;turning=true;}
 before=on;
 const float travel=turning?ease(now-switched,145):1.f;
 if(travel>=1.f)turning=false;
 const int position=lroundf(15*(on?travel:1.f-travel));

 const int focus=weight(0);
 switchTrack(190,cy-10-(9*focus+7)/15,36,20,position);
 if(page.selected==0)c.text(208,y+41,"Enter",Mini,c.accent,42,1);
}

#include "IRView.inc"
static void modes(){
 if(page.p==Keyboard){toolkit();return;}
 auto& c=scene;
 const bool transport=page.p==Transport;
 const float travel=page.selected+(oldRow-page.selected)*(1.f-ease(now-lastSlide,180));
 const int y=29+lift(),middle=120+int(lroundf(10-20*travel));
 const int icon[2]={transport?40:1,transport?41:39};
 for(int i=0;i<2;++i){
  float amount=i?travel:1.f-travel;
  int x=i?middle+3:7,right=i?233:middle-3,cx=(x+right)/2;
  int a=lroundf(15*amount),size=38+lroundf(10*amount);
  const int up=lroundf(4*(1.f-amount));
  c.surface(x,y+up,right-x,83-2*up,15,mix(c.plate,c.accent,1+a/4),
   mix(c.bg,c.plate,9),mix(c.plate,c.accent,2+a));
  c.icon(cx-size/2,y+30-size/2,icon[i],size,11+a/3);
  c.text(cx,y+67,rows[i].label,Nav,mix(c.muted,c.fg,a),right-x-8,1);
 }
 c.hint("Left/Right = Choose    Enter = Select");
}
static void session(){
 using namespace remote;
 auto& c=scene;
 bool wired=page.p==Typing;
 const uint32_t age=now-at;
 const int offset=int(lroundf(5*(1.f-ease(age,155))));
 if(state==Confirm){
  c.text(120,43+offset,"Pair with this device?",Bold,c.fg,227,1);
  c.text(120,67+offset,peer[0]?peer:"Bluetooth host",Mono,c.accent,224,1);
  if(full)c.text(120,84+offset,"Replaces a saved link",Mini,c.muted,224,1);
  button(0,10,106,"No");button(1,124,106,"Yes");return;
 }
 if(state==Connected){
  if(present){presentation(offset);return;}
  const bool paused=windows50::remotePause;
  int y=31+offset;
  c.icon(15,y+4,mouse?39:1,38);
  c.text(65,y+13,mouse?"Air mouse":"Keyboard",Bold,c.fg,168);
  c.dot(68,y+34,3,paused?rgb(0xffac3c):c.accent);
  c.text(77,y+34,paused?"Wi-Fi paused":mouse?"USB-C toward you":wired?"USB-C connected":"Bluetooth connected",Mini,c.muted,156);
  if(mouse){
   c.box(10,82,106,24,c.plate,8);c.box(124,82,106,24,c.plate,8);
   c.keys(63,94,"Ctrl/Fn = Left",c.accent,c.fg,102,1);
   c.keys(177,94,"Esc/Tab = Right",c.accent,c.fg,102,1);
  }else c.text(120,95,"Sending keys",Body,c.muted,220,1);
  c.hint(mouse?"1 = Up    2 = Down    G0 = Back":"G0 = Back to Remote");return;
 }
 const bool discover=state==Find;
 const int cy=50+offset;
 c.icon(101,cy-19,wired?40:41,38);
 if(!wired&&profile.full){

  for(int i=0;i<2;i++){
   int phase=(age+uint32_t(i?620:0))%1240;
   int weight=2+(620-abs(phase-620))*12/620;
   Color q=mix(c.bg,c.accent,weight);
   c.arc(120,cy,26+i*5,2,62,56,q);
   c.arc(120,cy,26+i*5,2,242,56,q);
  }
 }
 c.text(120,84+offset,wired?"Connect a data cable":discover?"Discoverable as":
       state==Linking?"Connecting":"Starting Bluetooth",Nav,c.muted,228,1);
 c.text(120,102+offset,wired?"USB-C":state==Start||state==Acquire||state==Drain?
       (mouse?"Air mouse":present?"Presentation":"Keyboard"):"Pocket Keyboard",Bold,c.fg,226,1);
 c.hint(windows50::remotePause?"Wi-Fi paused    Esc = Back":"Esc = Back");
}
}
void drawConnection(){
 if(page.p==Infrared){connectionUI::infraredView();return;}
 if(page.p==Keyboard||page.p==Transport){connectionUI::modes();return;}
 if(remote::screen()){connectionUI::session();return;}
 connectionUI::radio(false);
 connectionUI::button(1,7,110,"Remote");
 connectionUI::button(2,123,110,rows[2].label);
}
void drawWifi(){
 using connectionUI::button;
 connectionUI::radio(true);
 if(linked||joining){
  button(1,7,65,"Find");button(2,77,65,"Other");
  button(linked?5:3,147,86,linked?"Forget":"Cancel",true);
 }else{
  button(1,7,110,scanning?"Scanning...":"Find networks");
  button(2,123,110,"Join manually");
 }
}

void drawSavedDevices(){
 auto& c=scene;
 if(page.p==ForgetConfirm){
  c.text(120,46,"Forget this device?",Bold,c.fg,222,1);
  pane(22,59,196,29,3,10);
  c.text(120,73,toForget.address,Mono,c.accent,190,1);
  c.text(120,101,"Pair again to reconnect",Nav,c.muted,228,1);
  c.hint("Enter = Forget    Esc = Cancel");return;
 }
 if(bondCount<=0){
  c.icon(105,37,19,30);
  c.text(120,84,bondCount?"Read error":"No saved devices",Bold,c.fg,224,1);
  c.hint("Esc = Back");return;
 }
 int y=73-15*bondCount;
 for(int j=0;j<bondCount;++j,y+=30){
  pane(8,y,224,27,emphasis(j),9);
  c.text(18,y+13,bonds[j].address,Mono,j==page.selected?c.accent:c.fg,145);
  if(bonds[j].connected)c.text(222,y+13,"Linked",Mini,c.accent,58,2);
  else{
   c.line(215,y+10,218,y+13,c.muted);c.line(218,y+13,215,y+16,c.muted);
  }
 }
 c.hint("Enter = Choose    Esc = Back");
}
