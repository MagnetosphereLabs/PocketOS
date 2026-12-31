void drawInspector(){
 auto&c=scene;
 int i=page.selected;
 bool look=page.p==Appearance,level=!i;
 const Item&r=rows[i];
 float progress=ease(now-lastSlide,142);
 int dy=lroundf(6*inspectDirection*(1-progress));
 constexpr int dx=0;
 const int x=114+dx,y=82+dy;
 const bool automatic=look&&lookAction(i)==5;

 int origin=74-5*(num-1);
 for(int j=0;j<num;j++)
  c.box(228,origin+10*j-2,4,4,mix(c.bg,c.muted,8),2);
 int from=inspectDirection?inspectFrom:i;
 c.box(228,origin+lroundf(10*(from+(i-from)*progress))-4,4,9,c.accent,2);
 if(!look&&i<=2){

  for(int j=0;j<3;++j){
   const int yy=26+30*j;
   const int f=j==i?(from==i?15:int(progress*15)):j==from?int((1-progress)*15):0;
   pane(7,yy,214,28,f,7);
   Color ink=mix(c.muted,c.accent,f);
   c.text(16,yy+10,rows[j].label,Nav,c.fg,153);
   c.text(212,yy+10,rows[j].value,Nav,ink,41,2);
   const int value=adaptive912::level(j+1);
   c.box(16,yy+20,196,3,mix(c.bg,c.muted,5),1);
   if(value)c.box(16,yy+20,(196*value+50)/100,3,ink,1);
  }
  c.hint("Left/Right = Adjust    Up/Down = Navigate");
  return;
 }
 c.text(11,41,r.label,Bold,c.fg,automatic?210:160);
 pane(7+dx,54+dy,214,56,8,13);
 if(look)i=lookAction(i);
 if(look&&i<0){
  c.surface(x-85,y-16,50,29,4,c.bg,c.bg,c.accent);
  c.box(x-65,y+13,10,4,c.accent,1);c.box(x-72,y+16,24,2,c.accent,1);
  c.box(x-81,y-12,42,21,mix(c.bg,c.accent,5),2);
  c.line(x-73,y+3,x-65,y-5,c.accent);c.line(x-65,y-5,x-57,y+2,c.accent);
  c.line(x-57,y+2,x-48,y-8,c.accent);
  c.text(x+26,y-6,external914::shortName(external914::saved),Bold,c.fg,126,1);
  c.text(x+26,y+10,external914::status(),Mini,c.muted,122,1);
  c.hint("Enter = Open    Up/Down = Navigate");
  return;
 }
 const bool action=(look&&i==1)||(!look&&i==7);
 const bool binary=look?i>=5:(i>=4&&i<=6);
 if(!action&&!binary){
  for(int d:{-1,1}){
   int edge=x+d*97;
   c.line(edge-4*d,y-4,edge,y,c.accent);
   c.line(edge,y,edge-4*d,y+4,c.accent);
  }
 }
 if(level){
  c.icon(x-86,y-18,16,18);
  c.text(x+84,y-8,r.value,Bold,c.fg,67,2);
  controlRail(x-86,y+11,172,profile.bright,c.accent);
 }else if(look&&i==1){
  char name[40]="Welcome";
  if(*greetingText(profile.name))snprintf(name,sizeof name,"Welcome, %.19s",profile.name);
  c.text(x,y,name,width(name,c.round?RoundBold:Bold)<202?Bold:Nav,c.fg,202,1);
 }else if(look&&i==2){
  for(int j=0;j<6;j++){
   int xx=x-75+30*j;
   static constexpr uint32_t ink[]={0x88efcb,0x8ac8ff,0xc3afff,0xffb788,0xffa9c1,0xffdb76};
   if(profile.accent==j)c.arc(xx,y,13,2,0,360,c.fg);
   c.arc(xx,y,9,9,0,360,rgb(ink[j]));
   if(profile.accent==j){
    for(int k=0;k<2;k++){
     c.line(xx-4,y+k,xx-1,y+3+k,rgb(0x111b29));
     c.line(xx-1,y+3+k,xx+5,y-3+k,rgb(0x111b29));
    }
   }
  }
 }else if(look&&i==3){
  for(int j=0;j<3;j++){
   int xx=x+62*(j-1);
   Color paper=rgb(j==2?0xf3f7ff:j?0x000000:0x0b1627);
   Color ink=j==2?rgb(0x102848):rgb(0xdce8f7);
   c.surface(xx-26,y-21,52,26,6,paper,paper,j==profile.theme?c.accent:c.muted);
   c.box(xx-19,y-15,17,3,ink,1);c.box(xx-19,y-9,36,6,j==2?rgb(0x206dbb):rgb(0x8ac8ff),2);
   c.text(xx,y+15,themes[j],Mini,profile.theme==j?c.accent:c.muted,57,1);
  }
 }else if(look&&i==4){
  c.text(x-52,y,"Aa",Word,c.accent,65,1);
  c.text(x+28,y,r.value,Bold,c.fg,106,1);
 }else if(!look&&(i==3||i==7)){
  int timbre=profile.timbre;
  for(int j=0;j<27;++j){
   float phase=j*.53f+.8f*timbre;
   float shape=fabsf(sinf(phase)*cosf(.56f*phase));
   int h=2+lroundf((4+12*shape)*sinf((j+1)*.1122f));
   c.box(x+4+3*j,y-h,2,h*2,mix(c.accent,c.fg,j%4),1);
  }
  c.text(x-82,i==3?y-5:y,sounds[timbre],Bold,c.fg,79);
  if(i==3)c.text(x-82,y+12,"Sound set",Mini,c.muted,84);
 }else{
  bool state=!strcmp(r.value,"On")||!strcmp(r.value,"Smooth");
  const int cy=automatic?y-7:y;
  c.text(x-75,cy,r.value,Hero,c.fg,112);
  switchTrack(x+41,cy-10,36,20,automatic?adaptive912::phase():(state?15:0));
  if(automatic)c.text(x,y+14,state?"Learns your settings by time of day":"Your settings stay manual",Mini,c.muted,196,1);
 }
 const char *hint=binary?"Enter = Toggle    Up/Down = Navigate":
                  !action?"Left/Right = Adjust    Up/Down = Navigate":
                  !look?"Enter = Play    Up/Down = Navigate":
                  *profile.name?"Enter = Edit name    Up/Down = Navigate":
                                "Enter = Set name    Up/Down = Navigate";
 c.hint(hint);
}
