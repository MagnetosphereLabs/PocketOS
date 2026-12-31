namespace tuneUI {
using namespace ui;
constexpr Color walnut[]={
 0,rgb(0x1b1117),rgb(0x41212a),rgb(0x733933),rgb(0xa5563d),rgb(0xd17b51),
 rgb(0xf0b172),rgb(0xffdf90),rgb(0x9d6634),rgb(0x0d1724),rgb(0x253141),
 rgb(0x485465),rgb(0xfff5cb),rgb(0xd69b4f),rgb(0xe49f61),rgb(0x65323a)
};
struct Case {
 static constexpr int w=76,h=82;
 uint8_t pixels[w*h/2]{};
 constexpr Case(){
  for(int y=0;y<h;++y)for(int x=0;x<w;++x){
   int a=x-38;
   int d=a<0?-a:a;
   int wall=13+19*y/68;
   int n=wall-d;
   int c=0;
   if(y>=78){if(d>=21&&d<=29)c=y==78?8:2;}
   else if(y>=68){
    if(d<35)c=d==34||y==77?1:y==68?7:y==69?8:y==75?5:y>74?3:
     d==(a>0?32:31)?5:d>30?2:a<0?4:3;
   }else if(n>=0){
    c=n==0||y==0?1:y==1?6:n==1?(a>0?3:6):n<4?(a>0?2:4):
     n==4||y==3?3:n==5?(a>0?4:5):
     n==6||y==4?6:((a+y/3)%6==0?3:4);
    if(y>=7&&n>=8&&y<65){
     c=y==7||n==8||y==64?2:n==9?8:n==10?1:d<3?1:d<5?10:9;
     if(n>10&&d>=5&&d<=(y%12==0?12:8)&&y%4==0)c=y%12==0?7:8;
     if(y>=58&&d<=16)c=10;
    }
    if(y==67)c=2;
   }
   if(c)pixels[(y*w+x)/2]|=uint8_t(c<<((1-x%2)*4));
  }
 }
};
constexpr Case casing{};
constexpr Sprite body={Case::w,Case::h,casing.pixels,walnut};
void metronome(Scene& c,int bpm,float swing){
 constexpr int xc=53,yc=95;
 c.sprite(xc-38,26,body);
 float si=sinf(swing),co=cosf(swing);
 auto x=[&](int r,int s=0){return xc+int(lroundf(r*si+s*co));};
 auto y=[&](int r,int s=0){return yc+int(lroundf(-r*co+s*si));};
 for(int i=-2;i<=2;++i)
  c.line(xc+i,yc,x(64)+i,y(64),walnut[i==-2||i==2?1:i==-1?12:i==0?7:8]);
 c.dot(x(64),y(64),3,walnut[1]);
 c.dot(x(64),y(64),2,walnut[13]);
 c.dot(x(64)-1,y(64)-1,1,walnut[12]);

 int centre=47-(bpm-20)*27/280;
 for(int i=-5;i<=5;++i){
  int r=centre+i,b=i>3?5:i<-3?8:7;
  Color ink=walnut[i==5||i==-5?1:i==4?12:i>=1?7:i==-4?8:13];
  c.line(x(r,-b),y(r,-b),x(r,b),y(r,b),ink);

  c.line(x(r,-b),y(r,-b)+1,x(r,b),y(r,b)+1,ink);
 }
 c.line(x(centre,-6),y(centre,-6),x(centre,6),y(centre,6),walnut[2]);
 c.dot(xc,yc,6,walnut[1]);c.dot(xc,yc,5,walnut[13]);c.dot(xc,yc-1,4,walnut[7]);
 c.dot(xc,yc,2,walnut[2]);c.line(xc-1,yc+1,xc+1,yc-1,walnut[13]);
}
void header(Scene& c,const char* title,const char* mode,int shift=0){
 c.text(10,11,title,Nav,c.fg,105);
 c.text(230+shift,11,mode,Nav,c.accent,118,2);
 c.box(9,22,222,1,mix(c.bg,c.muted,5));
}
void footer(Scene& c,const char* label){
 c.box(9,112,222,1,mix(c.bg,c.muted,5));
 c.keys(120,123,label,c.accent,c.muted);
}
void selector(Scene& c){
 c.surface(7,54,226,27,7,mix(c.plate,c.accent,3),c.plate,mix(c.plate,c.accent,10));
 for(int sign:{-1,1}){
  int x=170+sign*52;
  c.line(x-sign*3,64,x,67,c.accent);
  c.line(x-sign*3,70,x,67,c.accent);
 }
}
void choice(Scene& c,int dy,const char* label,const char* value){
 int distance=std::abs(dy);
 int focus=std::max(0,15-distance*15/26);
 int visible=std::clamp((37-distance)*15/10,0,15);
 if(!visible)return;
 Color left=mix(c.bg,mix(c.muted,c.fg,focus),visible);
 Color right=mix(c.bg,mix(c.muted,c.accent,focus),visible);
 c.text(17,67+dy,label,Nav,left,97);
 c.text(170,67+dy,value,Nav,right,93,1);
}
void menuHint(Scene& c){footer(c,"Up/Down = Select    Left/Right = Adjust");}
Color green(const Scene& c){return c.focus==rgb(0xffffff)?rgb(0x016750):rgb(0x7de8bc);}
Color amber(const Scene& c){return c.focus==rgb(0xffffff)?rgb(0xa44605):rgb(0xffc883);}
}
namespace metro {
void draw(ui::Scene& c,uint32_t now){
 using namespace tuneUI;using namespace beat;
 if(!view)return;
 const auto& m=*view;
 char text[40];
 if(m.setup){
  header(c,"Metronome","Enter to finish");
  selector(c);
  for(int i=-2;i<=2;++i){
   const char* labels[]={"Meter","Subdivisions","Accent","Sound","Tempo step","Raise every","Tempo cap"};
   int r=(m.row+i+7)%7;
   switch(r){
    case 0:std::snprintf(text,sizeof(text),"%s",meters[m.meter].label);break;
    case 1:std::snprintf(text,sizeof(text),"%d / beat",m.divide);break;
    case 2:std::snprintf(text,sizeof(text),"%s",accents[m.accent]);break;
    case 3:std::snprintf(text,sizeof(text),"%s",voices[m.sound]);break;
    case 4:if(m.ramp)std::snprintf(text,sizeof(text),"+%u BPM",trainStep[m.ramp]);
           else std::strcpy(text,"Off");
           break;
    case 5:std::snprintf(text,sizeof(text),"%u bar%s",bars[m.every],m.every?"s":"");break;
    case 6:std::snprintf(text,sizeof(text),"%u BPM",m.limit);break;
   }
   choice(c,27*i+m.scroll.offset(now),labels[r],text);
  }
  menuHint(c);return;
 }
 const Meter& meter=meters[m.meter];
 if(m.divide>1)std::snprintf(text,sizeof(text),"%s x%u   %s",meter.label,m.divide,voices[m.sound]);
 else std::snprintf(text,sizeof(text),"%s   %s",meter.label,voices[m.sound]);
 header(c,"Metronome",text);
 float phase=m.phase/float(period);
 float swing=m.running?(m.right?1.f:-1.f)*cosf(phase*3.14159265f)*.55f:0.f;
 metronome(c,m.bpm,swing);
 constexpr int cx=163;
 int step=std::min(20,125/meter.beats),radius=step<13?3:4;
 for(int i=0;i<meter.beats;++i){
  int x=cx+(i*2+1-meter.beats)*step/2;
  bool lit=m.running&&unsigned(i)==m.beat;
  if(lit&&phase*m.divide-m.part<.2f)c.dot(x,34,radius+2,mix(c.bg,c.accent,5));
  c.dot(x,34,radius,lit?c.accent:i?mix(c.bg,c.muted,7):c.muted);
  if(!lit&&!i)c.dot(x,34,radius-1,c.bg);
 }
 std::snprintf(text,sizeof(text),"%u",m.typing?m.typed:unsigned(m.bpm));
 bool bad=m.typing&&(m.typed<20||m.typed>300);
 c.text(cx,60,text,Word,bad?amber(c):m.typing?c.accent:c.fg,94,1);
 for(int d:{-1,1}){
  int x=cx+46*d;
  c.line(x-4*d,56,x,60,c.muted);c.line(x-4*d,64,x,60,c.muted);
 }
 c.text(cx,80,bad?"20 - 300":"BPM",Mini,bad?amber(c):c.muted,108,1);
 if(m.flashed)c.text(cx,99,!m.taps?"Tap again":"Tempo set",Nav,c.accent,120,1);
 else if(m.ramp&&m.running&&m.bpm<m.limit){
  std::snprintf(text,sizeof(text),"+%u in %u bar%s",trainStep[m.ramp],bars[m.every]-m.bar,bars[m.every]-m.bar>1?"s":"");
  c.text(cx,99,text,Nav,c.accent,130,1);
 }else c.keys(cx,99,"Space = Tap",c.accent,c.muted,128);
 footer(c,m.typing?"Enter = Set    Esc = Cancel":m.running?"Enter = Stop    Tab = Setup":"Enter = Start    Tab = Setup");
}
}
namespace tuner {
void draw(ui::Scene& c,uint32_t now){
 using namespace tuneUI;using namespace pitch;
 if(!view)return;
 const auto& s=*view;
 const auto& opt=s.pref;
 const auto& preset=instruments[opt.instrument];
 char text[40],note[10];
 if(s.setup){
  header(c,"Tuner","Enter to finish");
  selector(c);
  for(int i=-2;i<=2;++i){
   const char* labels[]={"Mode","String","A4 reference","Note names"};
   int r=(s.row+i+4)%4;
   if(!preset.count){
    static constexpr int chromatic[]={0,2,3};
    r=chromatic[((s.row?s.row-1:0)+i+3)%3];
   }
   switch(r){
    case 0:std::snprintf(text,sizeof(text),"%s",preset.name);break;
    case 1:if(opt.string)s.name(preset.target[opt.string-1],text,sizeof(text));
           else std::strcpy(text,"Auto");
           break;
    case 2:std::snprintf(text,sizeof(text),"%d Hz",opt.ref);break;
    case 3:std::snprintf(text,sizeof(text),"%s",opt.flat?"Flats":"Sharps");break;
   }
   choice(c,27*i+s.scroll.offset(now),labels[r],text);
  }
  menuHint(c);return;
 }
 float remaining=1.f-std::min(1.f,(now-s.slide)/165.f);
 header(c,"Tuner",preset.name,-12-int(s.direction*remaining*remaining*5));
 int left=206-width(preset.name,Nav);
 c.line(left+3,8,left,11,c.muted);c.line(left+3,14,left,11,c.muted);
 c.line(227,8,230,11,c.muted);c.line(227,14,230,11,c.muted);
 constexpr int cx=63,cy=89,r=57;
 bool ok=s.signal&&fabsf(s.cents)<=2;
 Color fine=green(c);
 Color tone=!s.signal?c.muted:ok?fine:amber(c);
 c.arc(cx,cy,r,2,-68,136,mix(c.bg,c.muted,8));
 c.arc(cx,cy,r+1,4,-3,6,fine);
 for(int i=-10;i<=10;++i){
  const float a=i*.11868239f;
  const int d=i%5?i%2?4:6:9;
  const float sn=sinf(a),cs=cosf(a);
  c.line(cx+int(lroundf(sn*(r-1))),cy-int(lroundf(cs*(r-1))),
         cx+int(lroundf(sn*(r-1-d))),cy-int(lroundf(cs*(r-1-d))),
         !i?fine:i%5?c.muted:c.fg);
 }
 c.text(19,80,"-50",Mini,c.muted,32,1);
 c.text(107,80,"+50",Mini,c.muted,32,1);
 float a=s.needle*.02373648f;
 int x=cx+int(lroundf(52*sinf(a))), y=cy-int(lroundf(52*cosf(a)));
 c.line(cx+1,cy,x+1,y,mix(c.bg,tone,10));
 c.line(cx,cy,x,y,tone);c.dot(x,y,2,tone);
 c.dot(cx,cy,5,c.plate);c.dot(cx,cy,3,tone);c.dot(cx-1,cy-1,1,c.focus);
 if(!opt.instrument)std::snprintf(text,sizeof(text),"A4  %d Hz",opt.ref);
 else if(!opt.string)std::strcpy(text,"Auto string");
 else std::snprintf(text,sizeof(text),"String %d",int(preset.count+1-opt.string));
 c.text(cx,104,text,Mini,c.muted,116,1);
 constexpr int tx=179;
 const bool busy=!s.connected&&now-s.opened>800;
 if(s.signal||opt.string){
  s.name(s.signal?s.target:preset.target[opt.string-1],note,sizeof(note));
  c.text(tx,43,note,Word,c.fg,108,1);
 }else{
  for(int i=-3;i<=3;++i){
   int h=busy?2:3+int(6*(.5f+.5f*sinf(now%1440*.00436332313f+i*.84f)));
   c.box(tx+6*i-1,46-h,3,2*h+1,busy?c.muted:c.accent,1);
  }
 }
 if(s.signal){
  int tenths=int(lroundf(s.hz()*10));
  std::snprintf(text,sizeof(text),"%d.%d Hz",tenths/10,tenths%10);
  c.text(tx,66,text,Nav,c.fg,112,1);
  int deviation=int(lroundf(fabsf(s.cents)*10));
  std::snprintf(text,sizeof(text),"%s%d.%d cents",!deviation?"":s.cents<0?"-":"+",deviation/10,deviation%10);
  c.text(tx,81,text,Mini,c.muted,110,1);
  const char* status=ok?"In tune":s.cents<0?"Tune up":"Tune down";
  if(opt.instrument&&fabsf(s.cents)>250)status="Check string";
  if(s.analyzer.overload){status="Too loud";tone=amber(c);}
  c.box(tx-50,91,101,18,mix(c.bg,tone,3),8);
  c.text(tx,100,status,Nav,tone,98,1);
 }else{
  c.text(tx,72,busy?"Mic busy":"Listening",Nav,c.fg,112,1);
  c.text(tx,90,busy?"Retrying":"Play one note",Mini,c.muted,110,1);
 }
 footer(c,opt.instrument?"Up/Down = String    Enter = Setup":"Left/Right = Mode    Enter = Setup");
}
}
