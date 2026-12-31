wakeclock::Book calendar;
struct AlarmEditor {
  enum Stage:uint8_t {Browse, Edit, Days, Delete} stage=Browse;
  enum Field:uint8_t {Time, Repeat, Sound, Length, Name, Enabled, End};
  unsigned index=0;
  int field=Time, selected=0, digits=0, entry=0, day=0, swipe=0;
  uint32_t moved=0;
  bool custom=false, enabledOnOpen=false, toggled=false;
  uint8_t mask=0;
  uint16_t scheduledDay=0;
  wakeclock::Entry draft;

  bool validTime(bool clock24) const {
    const int hour=entry/100;
    return !digits||(entry%100<60&&(clock24?hour<24:(hour>=1&&hour<=12)));
  }
  void applyTime(bool clock24){
    if(!digits)return;
    const int hour=clock24?entry/100:entry/100%12+(draft.minute>=720?12:0);
    draft.minute=hour*60+entry%100;
    digits=entry=0;
  }
  void start(bool add){
    scheduledDay=0;
    if(add)index=calendar.data.count;
    if(index>=wakeclock::Capacity){index=wakeclock::Capacity-1;return;}
    draft=index<calendar.data.count?calendar.data.entries[index]:wakeclock::Entry{};
    stage=Edit;field=Time;entry=digits=0;
    enabledOnOpen=draft.enabled;toggled=false;
    switch(draft.days){
      case 0:selected=0;break;
      case 127:selected=1;break;
      case 31:selected=2;break;
      case 96:selected=3;break;
      default:selected=4;
    }
    custom=selected==4&&draft.days!=0;
    mask=draft.days;
  }
  void cycle(int d,uint32_t now){
    int slots=std::min(wakeclock::Capacity,calendar.data.count+1);
    if(slots<=1)return;
    index=(int(index)+d+slots)%slots;
    moved=now;swipe=d;
  }
  bool cancel(){
    if(stage==Browse)return false;
    if(stage==Days){
      stage=Edit;mask=draft.days;
      if(!custom){
        selected=0;
        draft.days=0;
      }
    }else stage=Browse;
    return true;
  }
  void key(int k,uint32_t now,bool clock24){
    using namespace PShell;
    auto& book=calendar;
    const bool saved=index<book.data.count;
    const int dir=k==LEFT?-1:k==RIGHT?1:0;
    if(stage==Browse){
      if(k==UP||k==DOWN)cycle(k==DOWN?1:-1,now);
      else if(k==13)start(false);
      else if((k=='n'||k=='N')&&book.data.count<wakeclock::Capacity)start(true);
      else if(k==8&&saved)stage=Delete;
      else if(k==' '&&saved){
        auto e=book.data.entries[index];
        if(book.snoozeAt[index])book.snoozeAt[index]=0;
        else {e.enabled=!e.enabled;book.store(index,e);}
      }
      return;
    }
    if(stage==Delete){
      if(k==13){
        book.remove(index);
        if(index&&index>=book.data.count)--index;
        stage=Browse;
      }
      return;
    }
    if(stage==Days){
      if(dir)day=(day+dir+7)%7;
      else if(k==DOWN||k==UP){
        draft.days=mask;custom=mask!=0;
        if(!mask)selected=0;
        stage=Edit;
      }else if(k==13||k==' ')mask^=1u<<day;
      return;
    }
    if(!validTime(clock24)&&(k==UP||k==DOWN||k==13))return;
    if(k==UP||k==DOWN){
      if(field==Time)applyTime(clock24);
      field=(field+(k==UP?-1:1)+End)%End;
      swipe=k==UP?-1:1;moved=now;
      return;
    }
    if(k==13){
      if(field==Repeat&&selected==4){stage=Days;day=0;mask=draft.days;return;}
      if(field==Time)applyTime(clock24);
      if(saved&&enabledOnOpen&&!toggled){
        const auto& prior=book.data.entries[index];
        if(!prior.enabled&&prior.minute==draft.minute&&prior.days==draft.days)draft.enabled=false;
      }
      if(book.store(index,draft)){

        if(scheduledDay&&!draft.days&&draft.enabled&&book.trusted&&
           int64_t(scheduledDay)*86400+draft.minute*60>book.wall)
          book.data.entries[index].day=scheduledDay;
        stage=Browse;swipe=0;
      }
      return;
    }
    switch(field){
      case Time:
        if(k==' '&&!clock24)draft.minute=(draft.minute+720)%1440;
        else if(dir){
          if(validTime(clock24))applyTime(clock24);
          draft.minute=(draft.minute+1440+dir)%1440;entry=digits=0;
        }else if(k>='0'&&k<='9'){
          if(digits==4)digits=entry=0;
          entry=entry*10+k-'0';++digits;
        }else if(k==8&&digits){--digits;entry/=10;}
        break;
      case Repeat:
        if(dir){
          constexpr uint8_t choices[]={0,127,31,96};
          selected=(selected+dir+5)%5;
          if(selected<4)draft.days=choices[selected];
          else{draft.days=custom?mask:0;day=0;stage=Days;}
        }
        break;
      case Sound:if(dir)draft.tone=(draft.tone+dir+4)%4;break;
      case Length:if(dir)draft.length=(draft.length+dir+8)%8;break;
      case Name:{
        unsigned count=std::strlen(draft.name);
        if(k==8&&count)draft.name[count-1]=0;
        else if(k>=32&&k<127&&count<sizeof(draft.name)-1)draft.name[count]=char(k);
        break;
      }
      case Enabled:if(dir||k==' '){draft.enabled=!draft.enabled;toggled=true;}break;
    }
  }
};
#ifdef POCKET_NATIVE_PAGING
native04::Block<AlarmEditor> ClockBlock{native04::Clock};
#define editor ((*ClockBlock.get()))
#else
AlarmEditor editor;
#endif
void toClockTime(unsigned minute,bool clock24,char *out){
  unsigned h=minute/60;
  std::snprintf(out,8,"%02u:%02u",clock24?h:(h+11)%12+1,minute%60);
}
void alarmDigits(Scene& c,int x,int y,const char *digits,Color ink,bool clock24,bool pm){

  const char* period=pm?"PM":"AM";
  const int room=clock24?0:width(period,Nav)+7;
  const int center=x-room/2;
  number(c,center,y,digits,Word,ink,160-room);
  if(!clock24){
    const int w=width("0",Word);
    c.text(center+(4*w+w/2+1)/2+7,y,period,Nav,ink,room);
  }
}
const char* repeatName(unsigned days){
  return !days?"Once":days==127?"Every day":days==31?"Weekdays":days==96?"Weekends":"Custom";
}
void drawWeek(Scene& c,int x,int y,int cell,uint8_t mask,int focus=-1){
  for(int i=0;i<7;++i){
    char initial[2]={"MTWTFSS"[i],0};
    const int xx=x+(i-3)*cell;
    const bool chosen=mask&(1u<<i);
    const int size=cell-3;
    if(focus==i)c.box(xx-size/2-2,y-size/2-2,size+4,size+4,c.fg,7);
    c.box(xx-size/2,y-size/2,size,size,chosen?c.accent:mix(c.bg,c.muted,4),5);
    c.text(xx,y,initial,cell>20?Nav:Mini,chosen?c.focus:c.fg,size,1);
  }
}
void drawAlarms(Scene& c,uint32_t now,bool clock24){
  auto&e=editor;auto&book=calendar;
  const auto n=book.data.count;
  const bool saved=e.index<n;
  const int shift=e.swipe*pixel(5*remaining(now-e.moved));
  const Color rim=mix(c.plate,c.accent,5),top=mix(c.plate,c.accent,2),bottom=mix(c.plate,c.bg,5);
  using AE=AlarmEditor;
  char b[42]{};
  if(e.stage==AE::Browse){
    const int x=120+timer.direction*pixel(6*remaining(now-timer.slide));
    chevron(c,54,39,-1,c.muted);chevron(c,186,39,1,c.muted);
    if(saved&&n>1)std::snprintf(b,sizeof b,"Alarms  %u of %u",e.index+1,n);
    c.text(x,39,*b?b:"Alarms",Nav,c.accent,111,1);
    int mid=81+shift;
    c.surface(12,mid-30,n?206:216,60,13,top,bottom,rim);
    if(n){
      for(int direction:{1,-1}){
        int y=81+direction*11;
        c.line(223,y-2*direction,227,y+2*direction,c.accent);
        c.line(227,y+2*direction,231,y-2*direction,c.accent);
      }
    }
    if(!saved){
      c.dot(41,mid,15,c.accent);c.box(34,mid-1,15,3,c.focus,1);c.box(40,mid-7,3,15,c.focus,1);
      c.text(68,mid-8,"Add alarm",Bold,c.fg,140);
      c.text(68,mid+10,book.trusted?"One time or repeating":"Check date and time",Mini,c.muted,143);
      c.hint(n?"Enter = Add    Up/Down = Browse":"Enter = Add an alarm");
    }else{
      const auto&a=book.data.entries[e.index];
      const bool snoozed=book.snoozeAt[e.index]>0;
      toClockTime(a.minute,clock24,b);
      const Color ink=a.enabled||snoozed?c.fg:c.muted;
      const int left=clock24?25:23;
      c.text(left,mid-10,b,Word,ink,126);
      if(!clock24)c.text(left+width(b,Word)+4,mid-10,a.minute>=720?"PM":"AM",Nav,ink,35);
      const char* state=snoozed?"Snoozed":(a.enabled?"On":"Off");
      const int wide=snoozed?(clock24?61:57):39;
      const bool active=a.enabled||snoozed;
      c.box(205-wide,mid-20,wide,19,active?c.accent:mix(c.plate,c.muted,4),9);
      c.text(205-wide/2,mid-11,state,Mini,active?c.focus:c.fg,wide-3,1);
      c.text(left,mid+14,*a.name?a.name:"Alarm",Mini,c.fg,102);
      c.text(204,mid+14,repeatName(a.days),Mini,c.accent,72,2);
      c.hint(book.fault?"Storage error   Alarm not saved":
             !book.trusted?"Check date in Clock settings":
             book.missed?"Alarm missed   Check the clock":
             snoozed?"Enter = Edit    Space = End snooze":
             "Enter = Edit    Space = Toggle    Del = Delete");
    }
    return;
  }
  if(e.stage==AE::Delete){
    c.text(120,47,"Delete alarm?",Bold,c.fg,211,1);
    const auto minute=book.data.entries[e.index].minute;
    toClockTime(minute,clock24,b);
    alarmDigits(c,120,77,b,c.accent,clock24,minute>=720);
    c.text(120,101,book.data.entries[e.index].name,Mini,c.muted,199,1);
    c.hint("Enter = Delete    Esc = Cancel");
    return;
  }
  if(e.stage==AE::Days){
    c.text(120,43,"Repeat on",Bold,c.fg,211,1);
    drawWeek(c,120,74,30,e.mask,e.day);
    c.keys(120,102,e.mask?"Up/Down = Done":"No days selected   One time",c.fg,c.muted,221);
    c.hint("Left/Right = Move    Enter = Toggle");
    return;
  }
  const auto &a=e.draft;
  const char*fields[]={"Time","Repeat","Sound","Ring for","Label","Status"};
  const char*tones[]={"Boot chime","Quiet beep","Medium beep","Loud beep"};
  const char*lengths[]={"5 seconds","10 seconds","15 seconds","30 seconds","1 minute","2 minutes","5 minutes","10 minutes"};
  const int y=72+shift;
  c.surface(11,31,211,82,14,top,bottom,rim);
  c.text(117,44,fields[e.field],Nav,c.accent,166,1);
  for(int i=0;i<AE::End;i++){
    const int off=38+13*i;
    c.box(229,off,3,7,i==e.field?c.accent:mix(c.bg,c.muted,4),1);
  }
  if(e.field!=AE::Name){chevron(c,26,y,-1,c.muted);chevron(c,207,y,1,c.muted);}
  const char* value="",*helper="Left/Right = Adjust";
  const char *action="Up/Down = Options    Enter = Save";
  switch(e.field){
    case AE::Time:{
      if(e.digits)std::snprintf(b,sizeof b,"%02d:%02d",e.entry/100,e.entry%100);
      else toClockTime(a.minute,clock24,b);
      const bool partial=!clock24&&e.digits&&e.digits<3;
      if(partial){b[0]=b[1]='-';if(e.digits==1)b[3]='-';}
      const bool ok=e.validTime(clock24)||partial;
      alarmDigits(c,117,y,b,ok?(e.digits?c.accent:c.fg):rgb(0xef655f),clock24,a.minute>=720);
      if(clock24)helper=ok?"Type HHMM   24-hour clock":"Use 00:00 to 23:59";
      else helper=ok?"Type HHMM    Space = AM/PM":"Use 1:00 to 12:59";
      break;
    }
    case AE::Repeat:
      value=e.scheduledDay&&!a.days&&e.scheduledDay==wakeclock::Book::today(calendar.wall)+1?"Tomorrow":repeatName(a.days);
      if(e.selected==4){
        drawWeek(c,117,99,17,a.days);
        helper="";action="Enter = Days    Up/Down = Options";
      }
      break;
    case AE::Sound:value=tones[a.tone];break;
    case AE::Length:value=lengths[a.length];break;
    case AE::Name:
      value=*a.name?a.name:"Alarm";helper="Type a name    Del = Erase";
      value=ui::fitSuffix(value,strlen(value),c.round?RoundBold:Bold,186).first;
      break;
    case AE::Enabled:value=a.enabled?"On":"Off";helper="Space = Toggle";break;
  }
  if(*value)c.text(117,y,value,e.field==AE::Name?Bold:Hero,c.fg,e.field==AE::Name?193:162,1);
  c.keys(117,99,helper,c.fg,c.muted,196);
  c.hint(action);
}
