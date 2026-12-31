void drawDevice(){
 auto &c=scene;
 const int i=page.selected;
 const float t=ease(now-lastSlide,150);
 constexpr int dx=0;
 auto panel=[&](int x,int y,int w,int h,int radius,int light){
  c.surface(x+dx,y,w,h,radius,mix(c.plate,c.accent,light),mix(c.bg,c.plate,9),
            mix(c.plate,c.accent,light*2+1));
 };
 if(page.p!=Clock&&page.p!=Energy)return;
 panel(7,31,226,83,15,3);
 const int count=num;
 const int base=72-7*(count-1);
 for(int j=0;j<count;j++)
  c.box(dx+217,base+14*j-2,4,4,mix(c.plate,c.muted,9),2);
 int prior=page.top+int(oldRow);
 if(page.p==Clock && lastTransition!=lastSlide){

  if(i==0)prior=oldRow==3?4:1;
  if(i==4)prior=oldRow==0?0:3;
 }
 c.box(dx+217,base+14*i-4+lroundf((prior-i)*14*(1-t)),4,9,c.accent,2);
 const int x=dx+49,y=72;
 const char *main="",*detail="",*hint="";
 char value[20]{},sub[32]{};
 Face size=Hero;
 if(page.p==Clock){
  time_t stamp=time(nullptr);
  bool valid=wall::valid(stamp);
  struct tm tm{};
  if(valid){stamp+=profile.zone*60;gmtime_r(&stamp,&tm);}
  c.dot(x,y,32,mix(c.bg,c.plate,6));
  c.arc(x,y,32,1,0,360,mix(c.plate,c.accent,9));
  auto hand=[&](float turns,int a,int b,Color ink,int thickness){
   float angle=turns*6.28318531f,ux=sinf(angle),uy=-cosf(angle);
   for(int j=0;j<thickness;j++)
    c.line(x+lroundf(a*ux-uy*j),y+lroundf(a*uy+ux*j),
           x+lroundf(b*ux-uy*j),y+lroundf(b*uy+ux*j),ink);
  };
  for(int j=0;j<12;j++)hand(j/12.f,j%3?27:25,28,j%3?c.muted:c.fg,1);
  if(valid){
   hand((tm.tm_hour%12+tm.tm_min/60.f)/12.f,-1,15,c.fg,2);
   hand((tm.tm_min+tm.tm_sec/60.f)/60.f,-1,22,c.accent,2);
   c.dot(x,y,3,c.accent);c.dot(x,y,1,c.bg);
  }else c.text(x,y,"?",Hero,c.muted,45,1);
  if(valid)clocktext::timeLabel(sub,tm.tm_hour,tm.tm_min,profile.clock24,true);
  else strcpy(sub,"Not set");
  switch(i){
   case 0:
    main=rows[i].value;detail=wall::approximate?"Estimated time":sub;
    hint="Up/Down = Browse    Left/Right = Set";break;
   case 1:
    main=rows[i].value;size=Bold;detail="15 min steps";
    hint="Up/Down = Browse    Left/Right = Set";break;
   case 2:
    main=sub;
    if(valid)clocktext::dateLabel(value,sizeof value,tm,false);
    detail=wall::approximate?"Confirm date":valid?value:"Set local date";
    hint="Up/Down = Browse    Enter = Edit";break;
   case 3:
    if(wall::invited){
     unsigned sec=90-std::min(90u,unsigned((now-wall::opened)/1000));
     snprintf(value,sizeof value,"Waiting   %us",sec);
     main=value;detail="Connect & sync";size=Bold;
    }else{main="PC clock";detail="Time and zone";}
    hint=wall::explicitRequest?"Enter = Stop sync":"Up/Down = Browse    Enter = Start";break;
   default:
    main=linked?"Ready":"Offline";detail="Network time";
    hint=linked?"Up/Down = Browse    Enter = Sync":"Connect to Wi-Fi in Settings";break;
  }
 }else{
  int pct=std::clamp(battery,0,100);
  constexpr int ringRadius=34;
  c.arc(x,y,ringRadius,4,221,278,mix(c.bg,c.muted,5));
  if(pct>0)c.arc(x,y,ringRadius,4,221,lroundf(278*pct/100.f),fuel.indicator()?rgb(0x35bf83):pct<=ui::redBatteryPercent?rgb(0xf97660):c.accent);
  if(battery<0)strcpy(value,"--");
  else snprintf(value,sizeof value,"%d%%",pct);
  c.text(x,y-2,value,Bold,c.fg,56,1);
  if(mv>0)snprintf(sub,sizeof sub,"%.2f V",mv*.001);
  c.text(x,y+18,sub,Mini,c.muted,54,1);
  switch(powerAction(i)){
   case 0:main=rows[i].value;detail="When idle";
    hint="Up/Down = Browse    Left/Right = Set";break;
   case 1:main=rows[i].value;detail=liftEnabled()?"Lift after resting":"Key wake only";
    hint="Up/Down = Browse    Enter = Toggle";break;
   case 2:main=vault50::protectedBoot()?"On":"Off";detail="Boot and standby";
    hint="Up/Down = Browse    Enter = Configure";break;
   default:main="Pocket OS";detail="Save work first";
    hint="Up/Down = Browse    Enter = Review";break;
  }
 }
 int ty=72+lroundf(4*(1-t));
 c.text(dx+93,ty-22,rows[i].label,Nav,c.accent,121);
 if(width(main,size)>121)size=Bold;
 c.text(dx+93,ty,main,size,c.fg,121);
 c.text(dx+93,ty+22,detail,Mini,c.muted,121);
 c.hint(hint);
}
