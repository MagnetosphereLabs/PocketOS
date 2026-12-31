float travel(){
 if(!profile.full&&launcher(page.p))return 0;
 if(page.p==Home&&homeReturnMs){
  const float t=std::min(1.f,float(now-lastSlide)/homeReturnMs);
  return shiftFrom*(1-t*t*(3-2*t));
 }
 if(planner::route.phase==3&&planner::route.span){
  const float t=std::min(1.f,float(now-lastSlide)/planner::route.span);
  return shiftFrom*(1.f-t*t*(3.f-2.f*t));
 }
 return shiftFrom*(1.f-ease(now-lastSlide,176));
}
int iconFor(Page p,int id){
 if(auto a=sessions::find(p);a&&p!=Guest)return a->icon;
 switch(p){
 case Bricks:return 27;case Tetroid:return 28;case Terminal:return 0;case Keyboard:return 38;case Timer:return 2;case Tally:return 3;
 case Notes:return 4;case Level:return 5;case Compass:return 6;case Settings:return 7;
 case Utilities:return 31;case Games:return 32;
 case Guest:{
  const char* name=PocketVM::name(id);
  if(!strcmp(name,"Dice"))return 13;
  if(!strcmp(name,"Undo counter"))return 14;
  return 15;
 }
 case Appearance:return 16;case Sound:return 17;case Network:return 18;case Bluetooth:return 19;
 case Clock:return 20;case Energy:return 21;case System:return 23;
 case Receive:return 24;
 default:return 15;
 }
}

void homeMarker(float index,int num,int opacity=15){
 if(opacity<=0)return;
 auto& c=scene;
 const Color active=mix(c.bg,c.accent,opacity),track=mix(c.bg,c.plate,opacity);
 const int stride=num<13?10:8;
 const int left=120-(num-1)*stride/2;
 if(index<0)index+=num;
 if(index>=num)index-=num;
 const float blend=std::max(0.f,index-(num-1));
 const auto dot=mix(c.bg,c.muted,(9*opacity+7)/15);
 if(num>23){
  c.box(52,125,136,2,track,1);
  if(!blend)c.box(52+lroundf(124*index/(num-1)),124,12,4,active,2);
  else{
   int w=lroundf(12*blend);
   c.box(52,124,w,4,active,2);c.box(176+w,124,12-w,4,active,2);
  }
  return;
 }
 for(int i=0;i<num;i++){
  float margin=std::clamp(i-index,-1.f,1.f);
  if(blend)margin=(i+1==num?0.f:-1.f)*(1-blend)+(i?1.f:0.f)*blend;
  c.box(left+i*stride+lroundf(4*margin)-2,124,4,4,dot,2);
 }
 if(blend){
  for(int i:{0,num-1}){
   const float v=i?1-blend:blend;
   const int x=left+i*stride+(i?1:-1)*lroundf(4*(1-v));
   const int r=2+lroundf(4*v);
   c.box(x-r,124,r*2,4,mix(dot,active,lroundf(15*v)),2);
  }
 }else{
  const int k=int(index);
  const float t=index-k;
  const int x=left+k*stride;
  const int a=lroundf(stride*t*t),b=lroundf(stride*t*(2-t));
  c.box(x-6+a,124,12+b-a,4,active,2);
 }
}

static void stripIcon(int x,int y,int id,int size,int strength){
 auto& c=scene;
 const auto before=c.n;
 c.icon(x,y,id,size,strength);
 if(id!=31||pocketboard::adv()||c.n==before)return;
 c.ops[before].ax=1;
 constexpr int preview[]={0,2,4,38};
 const int side=(size*21+28)/56,pad=(size*5+28)/56,far=size-side-pad;
 for(int i=0;i<4;i++)c.icon(x+(i%2?far:pad),y+(i/2?far:pad),preview[i],side,strength);
}
void drawStrip(Place place,float disp){
 auto &c=scene;
 auto at=[&](int offset)->const Item&{return rows[(place.selected+offset+num)%num];};
 const float arrive=fromIntro?1.f-ease(now-lastTransition,170):0.f;
 const int center=-int(lroundf(disp));
 const auto &focus=at(center);
 auto symbol=[&](int off){
  const Item&it=rows[(place.selected+off+num)%num];return iconFor(it.p,it.id);
 };
 for(int rel=center-2;rel<=center+2;rel++){
  float d=rel+disp, prominence=1.f-std::min(1.f,fabsf(d));
  prominence=prominence*prominence*(3-2*prominence);
  int x=120+lroundf(d*(79+arrive*9)),y=62+lroundf((1-prominence)*2+arrive*4);
  int side=38+lroundf(18*prominence-4*arrive);
  if(x+side/2<=0||x-side/2>=240)continue;
  stripIcon(x-side/2,y-side/2,symbol(rel),side,lroundf(11+4*prominence-5*arrive));
  if(place.p==Home){
   unsigned count=comm50::badge(at(rel).p);
   if(count){
    char value[5];if(count>99)strcpy(value,"99+");else snprintf(value,sizeof value,"%u",count);
    int w=count<10?16:count<100?20:26,xx=x+side/2-4,yy=y-side/2+4;
    c.box(xx-w/2-1,yy-9,w+2,18,c.bg,9);
    c.box(xx-w/2,yy-8,w,16,rgb(0xe5324e),8);
    c.text(xx,yy,value,Mini,rgb(0xffffff),w,1);
   }
  }
 }
 const float weight=fabsf(center+disp);
 Face label=width(focus.label,Hero)<=225?Hero:width(focus.label,Bold)<=220?Bold:Nav;
 c.text(120+lroundf(14*(center+disp)),105+lroundf(3*arrive),focus.label,label,mix(c.bg,c.fg,15-lroundf(17*weight+4*arrive)),224,1);
 homeMarker(place.selected-disp,num);
}
void drawHome(){drawStrip(page,travel());}

void drawFolder(){
 auto& c=scene;
 const auto tray=navigation.tray;
 const bool games=tray.p==Games;
 const float t=navigation.expansion(),q=1.f-t;
 const int root=games?2:1;
 const bool leaving=page.p==Home;
 if(navigation.sliding()){
  num=0;
  if(leaving)folderMenu(tray.p);else homeMenu();
  c.text(10,12,leaving?title(tray.p):"Home",Nav,c.fg,100);
  drawStrip(leaving?tray:Place{Home,root,0},navigation.sliding());
  menus();return;
 }
 const char* name=title(tray.p);
 const int caption=lroundf(15*std::max(0.f,1.f-2.8f*t));
 const int label=lroundf(15*std::max(0.f,1.f-2.8f*q));
 c.text(10,12,t<.5f?"Home":name,Nav,mix(c.bg,c.fg,lroundf(15*fabsf(1-2*t))),100);
 if(t==0.f){
  for(int i=-1;i<=1;i++){
   const int id=(root+i+homeCount)%homeCount;
   stripIcon(120+i*79-(i?19:28),i?45:34,iconFor(homeTiles[id],0),i?38:56,i?11:15);
  }
  c.text(120,105,name,Hero,c.fg,224,1);
  homeMarker(root,homeCount);return;
 }
 if(leaving){num=0;folderMenu(tray.p);}
 const int selected=std::clamp(leaving?tray.selected:page.selected,0,num-1);
 const float disp=leaving?0.f:travel();
 const int center=-int(lroundf(disp));
 const auto at=[&](int offset)->const Item&{return rows[(selected+offset+num)%num];};
 const auto idAt=[&](int offset){const auto& it=at(offset);return iconFor(it.p,it.id);};
 auto phase=[](float pos){pos=std::clamp(pos,0.f,1.f);return pos*pos*(3-2*pos);};

 for(int sign:{-1,1}){
  int id=(root+sign+homeCount)%homeCount;
  int x=120+sign*(79+lroundf(68*phase(t*2.2f)));
  stripIcon(x-19,45,iconFor(homeTiles[id],0),38,lroundf(11*(1-phase(t*2.5f))));
 }
 const int shell=lroundf(15*(1-phase(t*2.25f)));
 if(shell)c.folderShell(92,34,games,shell);
 const int grid[2][4]={{0,2,4,pocketboard::adv()?6:38},{27,28,29,30}};
 if(!games&&selected==0&&fabsf(disp)<.005f){

  constexpr int target[]={0,1,-1,2};
  const float bend=4*t*q;
  for(int slot:{3,2,1,0}){
   const int k=target[slot];
   const float x0=slot%2?132.5f:107.5f,y0=slot<2?49.5f:74.5f;
   const float x1=120+79*k,y1=k?64:62;
   const float mid=120+54*(k-.5f);
   const float x=x0*q+x1*t+(mid-(x0+x1)*.5f)*bend;
   const float y=y0*q+y1*t+(slot<2?-4.f:4.f)*bend;
   const int size=lroundf(21*q+(k?38:56)*t);
   c.icon(lroundf(x-size*.5f),lroundf(y-size*.5f),grid[0][slot],size,k?lroundf(15-4*t):15);
  }
 }else{

 auto fly=[&](int id,int slot,float dest,int size,int opacity,float u){
  const float left=slot<0?120.f:slot%2?132.5f:107.5f;
  const float top=slot<0?62.f:slot<2?49.5f:74.5f;
  const int side=lroundf((slot<0?12:21)*(1-u)+size*u);
  const float arc=slot<0?0:(slot<2?-6.f:6.f)*4*u*(1-u);
  const float dx=left+(dest-left)*u;
  const float dy=top+((size==56?62.f:64.f)-top)*u+arc;
  c.icon(lroundf(dx-side*.5f),lroundf(dy-side*.5f),id,side,opacity);
 };
 for(int j=0;j<4;++j){
  const int id=grid[games][j];
  bool found=false;
  for(int k=-2;k<=2;k++)if(fabsf(center+k+disp)<1.84f&&idAt(center+k)==id)found=true;
  if(!found){
   const float u=phase(t*1.45f);
   fly(id,j,120+(j%2?154:-154),25,lroundf(15*(1-u)),u);
  }
 }

 for(int d:{-2,2,-1,1,0}){
  const int rel=center+d,id=idAt(rel);
  const float delta=rel+disp;
  const float emphasis=phase(1.f-fabsf(delta));
  if(fabsf(delta)>=1.84f)continue;
  int j=-1;
  for(int i=0;i<4;i++)if(grid[games][i]==id)j=i;
  const int size=38+lroundf(18*emphasis);
  const int opacity=lroundf((j<0?phase((t-.15f)*2):1)*(15+(4*emphasis-4)*t));
  fly(id,j,120+79*delta,size,opacity,t);
 }
 }
 if(caption)c.text(120,105+lroundf(4*t),name,Hero,mix(c.bg,c.fg,caption),224,1);
 if(label){
  const char* app=at(center).label;
  const auto face=width(app,Hero)<=225?Hero:width(app,Bold)<=220?Bold:Nav;
  c.text(120+lroundf(14*(center+disp)),105+lroundf(5*q),app,face,
         mix(c.bg,c.fg,label*(15-lroundf(fabsf(center+disp)*17))/15),224,1);
 }
 if(t<.5f)homeMarker(root,homeCount,lroundf(15*(1-2*t)));
 else homeMarker(selected-disp,num,lroundf(15*(2*t-1)));
 if(leaving)menus();
}

void pane(int x,int y,int w,int h,int f,int r=10){
 auto& c=scene;
 Color top=mix(c.plate,c.accent,2+f*4/15);
 Color base=mix(c.bg,c.plate,9);
 Color bottom=mix(base,c.accent,(f*3+7)/15);
 Color rim=mix(mix(c.plate,c.muted,3),c.accent,f);
 c.surface(x,y,w,h,r,top,bottom,rim);
}
int emphasis(int index){
 float t=ease(now-lastSlide,154);
 int prior=int(oldRow)+page.top;
 return index==page.selected?int(15*(prior==index?1:t)):index==prior?int(15*(1-t)):0;
}

void switchTrack(int x,int y,int w,int h,int phase){
 auto& c=scene;
 const int inset=h==14?2:3;
 const int d=h-2*inset;
 const Color track=mix(mix(c.bg,c.muted,6),c.accent,phase);
 const Color knob=phase>7?c.focus:c.fg;
 const int left=x+inset+((w-h)*phase+7)/15;
 c.surface(x,y,w,h,h/2,track,track,track);
 c.surface(left,y+inset,d,d,d/2,knob,knob,knob);
}
void togglePill(int x,int y,bool value,int w=26){
 switchTrack(x,y,w,14,value?15:0);
}

void pagerMark(int x,float t){
 auto& c=scene;
 const int a=lroundf(9*t*t),b=lroundf(9*(1-(1-t)*(1-t)));
 const auto dot=mix(c.bg,c.muted,8);
 c.box(x+2,9,4,4,dot,2);c.box(x+11,9,4,4,dot,2);
 c.box(x+a,9,8+b-a,4,c.accent,2);
}
void drawIndex(){
 auto& c=scene;
 const bool settings=page.p==Settings;
 const float phase=settings?pager.value(page.top/4):0.f;
 if(settings)pagerMark(71,phase);
 const int offset=lroundf(240*phase);
 for(int idx=0;idx<num;++idx){
  const int j=idx%4;
  const int x=7+116*(j%2)+240*(idx/4)-offset, y=26+54*(j/2);
  constexpr int w=110;
  if(x+w<=0||x>=240)continue;
  const int f=emphasis(idx);
  const Item& entry=rows[idx];
  pane(x,y,w,50,f,11);
  c.icon(x+8,y+5,iconFor(entry.p,entry.id),18);
  const int end=x+w-9;
  if(entry.p==Network||entry.p==Bluetooth)togglePill(end-24,y+7,entry.p==Network?wifiOn:keyhost::bleOn(),24);
  else if(entry.value[0])c.text(end,y+14,entry.value,Mini,c.muted,72,2);
  else{
   Color arrow=mix(c.muted,c.accent,f);
   c.line(end-7,y+17,end-1,y+11,arrow);c.line(end-6,y+11,end-1,y+11,arrow);c.line(end-1,y+11,end-1,y+16,arrow);
  }
  Face face=width(entry.label,Bold)>w-17?Nav:Bold;
  c.text(x+9,y+35,entry.label,face,mix(c.fg,c.accent,f*8/15),w-14);
 }
}
void controlRail(int x,int y,int w,int z,Color color){
 auto&c=scene;
 int fill=(w-8)*z/100;
 c.box(x,y-2,w,5,mix(c.bg,c.muted,4),2);
 c.box(x,y-2,fill+4,5,color,2);
 c.arc(x+4+fill,y,4,4,0,360,c.fg);
}
void drawControls(){
 auto& c=scene;
 constexpr int dx=0;

 for(int i=0;i<4;++i){
  const int f=emphasis(i),x=7+58*i+dx;
  pane(x,34,52,59,f,12);
  c.icon(x+17,43,16+i,18);
  const char* value=i==2&&linked?"Linked":rows[i].value;
  const Face font=width(value,c.round?RoundBold:Bold)>44?Nav:Bold;
  c.text(x+26,77,value,font,mix(c.fg,c.accent,f),46,1);
 }
 const int center=120+dx;
 c.text(center,107,rows[page.selected].label,Bold,c.fg,140,1);
 for(int d:{-1,1}){
  const int edge=center+d*(page.selected==1?72:59);
  c.line(edge-4*d,103,edge,107,c.accent);
  c.line(edge,107,edge-4*d,111,c.accent);
 }
 c.hint(page.selected<2?"Up/Down = Adjust    A = Open":"Up = On    Down = Off    A = Open");
}
