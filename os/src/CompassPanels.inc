uint32_t panelNow=0,scrollAt=0;
void iconAt(Scene& c,Tool id,int x,int y,Color color){
  const Color light=mix(c.plate,color,8);
  if(id==Tool::Sun){
    c.dot(x,y,9,light);c.dot(x,y,7,color);
    for(unsigned i=0;i<8;i++){
      Ray p(i*45.f);
      c.line(x+p.X(13)-cx,y+p.Y(13)-cy,x+p.X(16)-cx,y+p.Y(16)-cy,color);
    }
  }else if(id==Tool::Location){
    c.dot(x,y-4,12,color);
    for(int i=-8;i<=8;++i)c.line(x+i,y+3,x,y+15,color);
    c.dot(x,y-4,6,c.plate);c.dot(x,y-4,3,c.bg);
  }else if(id==Tool::Save||id==Tool::Lines){
    c.box(x-10,y-14,21,28,color,3);
    for(int i=-9;i<=9;i++)c.line(x+i,y+15,x,y+7,c.plate);
    if(id==Tool::Save){
      c.box(x-5,y-4,11,3,c.plate);c.box(x-1,y-8,3,11,c.plate);
    }else{
      c.box(x-6,y-8,13,2,c.plate);c.box(x-6,y-3,9,2,c.plate);
    }
  }else{
    c.arc(x,y,16,2,0,360,light);
    if(id==Tool::Target){
      c.arc(x,y,10,2,0,360,color);c.dot(x,y,3,color);
      c.line(x+3,y-3,x+15,y-15,color);
    }else{
      for(int i=-4;i<=4;i++){
        c.line(x+i,y+i,x+7,y-10,color);
        c.line(x+i,y+i,x-7,y+10,light);
      }
      c.dot(x,y,3,c.bg);
    }
  }
}
void carousel(Scene& c,Tool icon,int i,int n,const char* title,const char* detail){
  const int d=std::min(150u,panelNow-scrollAt);
  const int reveal=15-(150-d)*(150-d)/2250;
  c.surface(20,34,200,65,13,mix(c.plate,c.accent,2),mix(c.bg,c.plate,9),mix(c.plate,c.accent,4));
  iconAt(c,icon,49,66,mix(c.muted,c.accent,reveal));
  if(n>1){
    for(int h:{0,1}){
      c.line(10+h,61,5+h,66,c.muted);c.line(5+h,66,10+h,71,c.muted);
      c.line(228+h,61,233+h,66,c.muted);c.line(233+h,66,228+h,71,c.muted);
    }
    for(int j=0;j<n;j++){
      int x=119+(2*j-n+1)*6+(j<i?-3:j>i?3:0);
      c.box(x-(i==j?5:2),106,i==j?11:5,4,i==j?c.accent:c.plate,2);
    }
  }
  c.text(74,56,title,width(title,c.round?RoundBold:Bold)<=137?Bold:width(title,Nav)<=137?Nav:Mini,mix(c.muted,c.fg,reveal),137);
  c.text(74,77,detail,Mini,c.muted,137);
}
void toolsPanel(Scene& c){
  const char* title=""; const char* detail="";
  switch(tool){
    case Tool::Sun:title="Solar compass";detail="Find true north";break;
    case Tool::Lines:title="Saved directions";detail="Realign at a landmark";break;
    case Tool::Save:title="Save direction";detail="Remember a landmark";break;
    case Tool::Location:title="Location";detail="ZIP or coordinates";break;
    case Tool::Bearing:title="Relative bearing";detail="Set a fresh zero";break;
    case Tool::Target:title="Target angle";detail="Arrows adjust the aim";break;
    default:break;
  }
  carousel(c,tool,int(tool),int(Tool::Count),title,detail);
  c.hint("Left/Right = Browse    A = Select");
}
void fields(Scene& c,Color warn){
  const char *title="",*sample="",*hint="",*detail="";
  char buf[48];
  if(view==View::Name){
    title="Name the direction";sample="Desk to window";
    detail="Use a fixed landmark";hint="Enter = Save";
  }else if(view==View::Zip){
    title="US ZIP code";sample="e.g. 60601";
    detail="Approximate location";
    if(saved.located){
      if(saved.zip[0])snprintf(buf,sizeof buf,"Saved   %s",saved.zip);
      else snprintf(buf,sizeof buf,"%+.3f  %+.3f",saved.latE6/1.e6,saved.lonE6/1.e6);
      detail=buf;
    }
    hint=!entry[0]&&saved.located?"C = Coordinates    Del = Forget":"C = Coordinates    Enter = Next";
  }else if(view==View::Lat){
    title="Latitude";sample="41.8781";hint="Enter = Longitude";detail="Use - for south";
  }else if(view==View::Lon){
    title="Longitude";sample="-87.6298";hint="Enter = Continue";detail="Use - for west";
  }
  c.text(12,43,title,Bold,c.fg,215);
  c.text(12,63,detail,Nav,c.muted,215);
  c.surface(10,77,220,32,8,mix(c.plate,c.accent,2),c.plate,mix(c.plate,c.accent,7));
  const Face f=width(entry,c.round?RoundBold:Bold)>184?Nav:Bold;
  c.text(*entry?20:24,93,*entry?entry:sample,f,*entry?c.fg:mix(c.plate,c.muted,10),196);
  c.box(19+(*entry?width(entry,(c.round&&f==Bold)?RoundBold:f)+2:0),86,2,15,c.accent,1);
  c.text(120,124,issue?issue:hint,Mini,issue?warn:c.muted,226,1);
}
void clockPanel(Scene& c,Color warn){
  c.arc(35,66,18,2,0,360,warn);
  c.line(35,54,35,66,warn);c.line(35,66,43,71,warn);c.dot(35,66,2,warn);
  c.text(66,48,"Check the clock",Bold,c.fg,165);
  c.text(66,70,"Solar needs the date,",Nav,c.muted,166);
  c.text(66,87,"time and UTC offset.",Nav,c.muted,166);
  c.text(120,118,"A = Date & time",Nav,c.accent,224,1);
}
void shadowArt(Scene& c,Color sunColor){

  c.surface(9,35,57,69,10,mix(c.plate,c.accent,2),c.plate,mix(c.plate,c.accent,4));
  c.dot(21,48,6,sunColor);
  c.line(22,57,31,68,mix(c.plate,sunColor,8));
  c.line(30,49,47,70,mix(c.plate,sunColor,8));
  c.line(23,90,57,90,c.muted);
  c.box(31,62,3,28,c.fg,1);
  c.box(34,88,25,4,c.accent,2);
  for(int j=0;j<2;j++){
    c.line(36,80+j,56,80+j,c.accent);
    c.line(51,76+j,56,80+j,c.accent);c.line(51,84+j,56,80+j,c.accent);
  }
}
void readyHint(Scene& c,const char* action){
  const auto& s=sensors::snapshot();
  char q[42];
  const char* hint=action;
  if(s.crtBusy)hint="Tuning gyro";
  else if(!s.available)hint="Motion unavailable";
  else if(s.calibrating){snprintf(q,sizeof q,"Hold still    %d%%",s.progress);hint=q;}
  else if(!s.calibrated||s.impact||s.quality<40)hint="A = Reset gyro";
  else if(!flat(s))hint="Lay the device flat";
  else if(s.moving||s.unreliable)hint="Hold steady";
  c.text(120,120,hint,Nav,stationary(s)?c.accent:c.muted,222,1);
}
void shadowPanel(Scene& c,Color warn){
  if(!validTime){clockPanel(c,warn);return;}
  char loc[56],date[28];
  time_t local=time_t(stamp+60LL*zone);
  struct tm parts{};
  gmtime_r(&local,&parts);
  clocktext::dateLabel(date,sizeof date,parts,true);
  if(saved.zip[0])snprintf(loc,sizeof loc,"%s",saved.zip);
  else snprintf(loc,sizeof loc,"%+.2f %+.2f",saved.latE6/1.e6,saved.lonE6/1.e6);
  const char* err=sunError();
  if(err){
    c.text(12,45,err,Bold,warn,218);
    c.text(12,68,saved.count?"F = Saved directions":sun.elevation>80.?"Try later in the day":"Use daylight and a shadow",Nav,c.fg,218);
    char desc[62];snprintf(desc,sizeof desc,"%.13s    %.20s",date,loc);
    c.text(12,91,desc,Mini,c.muted,218);
    c.hint("L = Location    T = Time    Esc = Back");
    return;
  }
  shadowArt(c,c.bg==rgb(0xf5f8fa)?rgb(0xad6100):rgb(0xffcf65));
  c.text(75,40,"Stand a stick upright.",Nav,c.fg,159);
  c.text(75,58,"Point the display end",Nav,c.fg,159);
  c.text(75,76,"from base to shadow tip.",Nav,c.fg,159);
  char desc[64];
  if(saved.zip[0])snprintf(desc,sizeof desc,"L  %.5s    %.13s",loc,date);
  else snprintf(desc,sizeof desc,"L %.16s   %.6s",loc,date);
  c.text(75,96,desc,Mini,c.muted,160);
  readyHint(c,"A = Set true north");
}
void drawPanel(Scene& c,Color warn){
  char q[50];
  if(editing())fields(c,warn);
  else if(view==View::Tools)toolsPanel(c);
  else if(view==View::SetTime)clockPanel(c,warn);
  else if(view==View::Shadow)shadowPanel(c,warn);
  else if(view==View::Lines){
    if(saved.count){
      const auto& m=saved.line[active];
      snprintf(q,sizeof q,"%03d deg    %s    True",(m.az100+50)/100%360,cardinal(.01f*m.az100));
      carousel(c,Tool::Lines,active,saved.count,m.name,q);
      c.hint("A = Align    Del = Remove");
    }else{
      carousel(c,Tool::Lines,0,1,"No saved lines","Save a fixed direction");
      c.hint(trueNorth?"A = Save direction":"A = Solar compass");
    }
  }else if(view==View::Erase||view==View::Clear){
    bool del=view==View::Erase;
    c.text(120,47,del?"Remove direction?":"Forget location?",Bold,c.fg,220,1);
    c.text(120,77,del?saved.line[active].name:"Saved directions stay",Nav,c.muted,222,1);
    c.text(120,115,issue?issue:"A = Confirm    Esc = Cancel",Nav,issue?warn:c.accent,222,1);
  }else if(view==View::Point||view==View::Pick){
    bool pick=view==View::Pick;
    const char* err=pick?saveError():nullptr;
    if(err){
      carousel(c,Tool::Save,0,1,err,"Use a fixed landmark");
      c.hint(saved.count==maxLines?"A = Manage directions":"A = Solar compass");
      return;
    }
    const char* title=pick?"Save this direction":saved.line[active].name;
    c.text(120,45,title,width(title,c.round?RoundBold:Bold)<=218?Bold:Nav,c.fg,218,1);
    c.text(120,70,pick?"Aim the display end toward":"Return to the same spot and",Nav,c.muted,224,1);
    c.text(120,88,pick?"a fixed landmark.":"aim at the same landmark.",Nav,c.muted,224,1);
    readyHint(c,pick?"A = Record":"A = Restore true north");
  }
}
