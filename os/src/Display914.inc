namespace external914 {
static bool attached=false,editing=false,checked=false,modifiedPanel=false;
static mirror914::Settings cfg;
static uint8_t running=0,saved=0,choice=0;
struct PanelInfo {const char *name,*label,*detail,*key;};
static constexpr PanelInfo panels[]={
 {"Automatic","Automatic","Detect wired XPT2046 panels","screen914"},
 {"Cap TFT V2","Cap TFT V2 / 2.8","ILI9341   /   Also TERM512","extCapILI"},
 {"TERM512 ST","TERM512","ST7789   /   DC 6   RST 3","extCapST"},
 {"DIY ILI9341","DIY ILI9341","2.4 in   /   DC 15   RST 13","extDIY"},
 {"Waveshare","Waveshare 2 in","ST7789V   /   BL 4   DC 6   RST 3","extWave"}
};
constexpr int total=sizeof(panels)/sizeof(*panels);
static_assert(total==mirror914::Waveshare+1);
static const char *shortName(uint8_t n){return panels[n].name;}
static const char *status(){
 if(!checked)return "Starting...";
 if(saved!=running)return "Restart to apply";
 if(cap914::radio())return "LoRa connected";
 if(!attached)return running?"Unavailable":"No panel found";
 return cfg.mode==1?"Built-in only":cfg.mode==2?"External only":"Mirroring";
}
static uint8_t readChoice(){
 uint8_t n=0;
 return persistent&&prefs.getBytesLength("extProfile")==1&&
        prefs.getBytes("extProfile",&n,1)==1&&n<total?n:0;
}
static mirror914::Settings settings(uint8_t n){
 mirror914::Settings s{},candidate{};

 const auto key=panels[n].key;
 if(n)s.slow=1;
 if(persistent&&prefs.getBytesLength(key)==sizeof candidate&&
    prefs.getBytes(key,&candidate,sizeof candidate)==sizeof candidate&&
    candidate.mode<2&&candidate.brightness<=100&&candidate.rotation<=1&&
    candidate.scale<=2&&candidate.controller<=1&&candidate.slow<=1)s=candidate;
 if(n)s.controller=n==mirror914::CapST||n==mirror914::Waveshare;
 if(!mirror914::controlsLight(n))s.brightness=0;
 return s;
}
static void detect(){
 if(!pocketboard::adv()||checked)return;
 checked=true;
 running=saved=choice=readChoice();
 cap914::identify(storage::mounted(),running!=0);
 if(!cap914::display())return;
 cfg=settings(running);
 attached=mirror914::start(cfg,running);
 if(!attached)toast("Display unavailable");
}
static bool choosing(){return !attached||editing;}
static void cancel(){editing=false;choice=saved;dirty=true;}
static void step(int d){choice=(choice+total+d)%total;dirty=true;}
static void commit(){
 if(!checked){toast("Storage starting");return;}
 if(choice!=saved){
  if(choice&&cap914::radio()){toast("LoRa connected");return;}
  if(!persistent||prefs.putBytes("extProfile",&choice,1)!=1){
   toast("Profile not saved");return;
  }
  saved=choice;
 }
 cancel();
 if(saved!=running)toast("Saved. Restart to apply");
 else toast("Profile unchanged");
}
static void draw(){
 const auto& panel=panels[choice];
 auto& c=scene;
 c.text(12,36,"Display profile",Nav,c.fg,170);
 char index[12];snprintf(index,sizeof index,"%d / %d",choice+1,total);
 c.text(228,36,index,Nav,c.muted,48,2);
 c.surface(8,48,224,46,9,c.plate,c.plate,mix(c.plate,c.accent,8));
 for(int d:{-1,1}){
  int x=120+98*d;
  c.line(x-4*d,66,x,71,c.accent);
  c.line(x,71,x-4*d,76,c.accent);
 }
 c.text(120,62,panel.label,Bold,c.fg,179,1);
 c.text(120,81,panel.detail,Mini,c.muted,184,1);
 c.text(120,105,choice!=saved?"Applies after restart":status(),Nav,c.accent,222,1);
 c.hint("Left/Right = Profile    Enter = Save    Esc = Back");
}
static void saveOnExit(){
 cancel();
 if(!modifiedPanel)return;
 auto s=cfg;
 if(s.mode==2)s.mode=0;
 if(persistent&&prefs.putBytes(panels[running].key,&s,sizeof s)==sizeof s)modifiedPanel=false;
}
static void options(){
 const char* const modes[]={"Mirror","Built-in","External"};
 const char* const scales[]={"Full","Fit","Native"};
 item("Profile",shortName(saved));
 if(!attached)return;
 item("Output",modes[cfg.mode]);
 if(mirror914::controlsLight(running)){
  if(cfg.brightness)percent("Brightness",cfg.brightness);else item("Brightness","Follow");
 }
 item("Orientation",cfg.rotation?"Flipped":"Normal");
 item("Image size",scales[cfg.scale]);
 if(!running)item("Controller",cfg.controller?"ST7789V":"ILI9341");
 item("Speed",cfg.slow?"20 MHz":"40 MHz");
}
static void adjust(int i,int d,bool enter=false){
 if(!attached)return;
 if(!i){editing=true;choice=saved;if(!enter)step(d);return;}
 --i;
 if(!mirror914::controlsLight(running)&&i>=1)++i;
 if(running&&i>=4)++i;
 switch(i){

 case 0:cfg.mode=running?(cfg.mode?0:1):(int(cfg.mode)+d+3)%3;break;
 case 1:cfg.brightness=(int(cfg.brightness)+d*5+105)%105;break;
 case 2:cfg.rotation^=1;break;
 case 3:cfg.scale=(int(cfg.scale)+d+3)%3;break;
 case 4:cfg.controller^=1;break;
 case 5:cfg.slow^=1;break;
 default:return;
 }
 modifiedPanel=true;mirror914::configure(cfg);dirty=true;
}
}
