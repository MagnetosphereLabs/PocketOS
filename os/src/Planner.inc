#include "Diary.inc"
namespace planner {
enum Screen:uint8_t {Grid,Day,Inbox,EditItem,EditName,EditDate,EditTime,Confirm};
enum Link:uint8_t {None,ReminderLink,CheckLink,NoteLink};
struct Handoff {
 Link link=None;
 int day=0;
 uint8_t phase=0;
 uint32_t at=0,span=0;
} route;
static bool creatingNote(){return route.link==NoteLink||route.link==CheckLink;}
struct View {
 Screen screen=Grid, origin=Grid;
 int day=0, cursor=0, saved=0, index=-1, field=0;
 uint32_t original=0;
 Item draft{};
 char entry[56]{};
 int pos=0, selection=0;
 uint8_t digits=0;
 bool typing()const{return screen==EditName||screen==EditTime;}
};

struct ReminderSession:View { View prior{}; bool held=false; };
static native04::Block<View> cal(native04::Calendar);
static native04::Block<ReminderSession> rem(native04::Reminders);
static bool readyCal(){return cal.ready();}
static bool readyRem(){return rem.ready();}
static void parkCal(){cal.park();}
static void parkRem(){rem.park();}
static bool calText(){return cal.get()&&cal.get()->typing();}
static bool remText(){return rem.get()&&rem.get()->typing();}
using clocktext::month;
static void dateText(char* out,int day){
 auto d=date(day);snprintf(out,24,"%s %d, %d",month(d.m),d.d,d.y);
}
static void timeText(char* out,int minute){
 clocktext::timeLabel(out,minute/60,minute%60,profile.clock24);
}
static int alarmMinute(){
 auto& book=instruments::alarms();
 int64_t local=alarms::local(time(nullptr));if(!local)return 0;
 int64_t best=0,us=esp_timer_get_time();
 for(unsigned i=0;i<book.data.count;i++){
  auto a=wakeclock::Book::next(book.data.entries[i],local);
  if(a>=local&&(!best||a<best))best=a;
  if(book.snoozeAt[i]&&int64_t(book.snoozeAt[i])>us){
   auto b=local+(int64_t(book.snoozeAt[i])-us+999999)/1000000;
   if(!best||b<best)best=b;
  }
 }
 return int(best/60);
}
static void drawGrid(int chosen,bool picker){
 auto& c=scene;auto d=date(chosen);char text[32];
 auto first=chosen-d.d+1;
 int start=(first+4)%7,days=calendar::monthDays(d.y,d.m);
 int current=today();
 snprintf(text,sizeof text,"%s  %d",month(d.m),d.y);
 c.text(11,30,text,Nav,c.fg,115);
 c.text(229,30,picker?"Set date":"T = Today",Mini,c.accent,91,2);
 constexpr char labels[]="SMTWTFS";
 for(int i=0;i<7;i++){text[0]=labels[i];text[1]=0;c.text(21+33*i,44,text,Mini,c.muted,24,1);}
 int spacing=(start+days>35)?11:12;
 if(dots.first!=first){
  dots={first,0,0};
  for(int i=0;i<slotCount;i++)if(auto p=row(i)){
   auto& item=p->data;
   auto& mask=item.event?dots.events:dots.reminders;
   for(int j=item.at(first);j<first+days;j=item.at(j+1))mask|=1u<<(j-first);
  }
 }
 for(int j=0;j<days;j++){
  int cell=j+start,x=21+33*(cell%7),y=(spacing==11?55:56)+spacing*(cell/7);
  bool selected=j+first==chosen;
  if(selected)c.box(x-14,y-spacing/2,28,spacing,c.accent,spacing/2);
  else if(j+first==current)c.box(x-14,y-spacing/2,28,spacing,c.focus,spacing/2);
  Color ink=selected?c.bg:(first+j==current?c.accent:c.fg);
  snprintf(text,sizeof text,"%d",j+1);c.text(x,y,text,Mini,ink,18,1);
  if((dots.events|dots.reminders)&(1u<<j))c.dot(x+10,y,1,selected?ink:(dots.reminders&(1u<<j))?c.accent:c.fg);
 }
 c.hint(picker?"Arrows = Date    Enter = Set":"Arrows = Date    Enter = Open");
}
static void browseDate(int& day,int k){
 int step=k==UP?-7:k==DOWN?7:k==LEFT?-1:k==RIGHT?1:0;
 if(k=='T'||k=='t')day=today();
 else if(k=='['||k=='p'||k=='P'||k==PGUP)day=shift(day,-1);
 else if(k==']'||k=='n'||k=='N'||k==PGDN)day=shift(day,1);
 else day=std::clamp(day+step,First,diary::Last);
}
enum Action:int { NewEvent=-1,NewReminder=-2,NewCheck=-3,NewNote=-4,NextAlarm=-5 };
struct List {
 int8_t id[Capacity+5];
 int n=0,alarm=0;
 int stamp(int i)const{
  auto& v=row(i)->data;return v.day*1440+v.minute;
 }
 List(View& s){
  const bool inbox=s.screen==Inbox;
  bool isToday=s.day==today();
  if(inbox)id[n++]=NewReminder;
  for(int i=0;i<slotCount;i++)if(auto p=row(i)){
   if(inbox?p->data.event:!p->data.occurs(s.day))continue;
   id[n++]=i;
  }
  if(inbox){
   std::sort(id+1,id+n,[&](int i,int j){
    int a=row(i)->due,b=row(j)->due;
    if(a!=b)return a<b;
    return stamp(i)>stamp(j);
   });
  }else{
   std::sort(id,id+n,[](int i,int j){return row(i)->data.minute<row(j)->data.minute;});
   if(isToday&&(alarm=alarmMinute()))id[n++]=NextAlarm;
   id[n++]=NewEvent;id[n++]=NewReminder;
   if(isToday){id[n++]=NewCheck;id[n++]=NewNote;}
  }
  s.cursor=std::clamp(s.cursor,0,n-1);
  if(id[s.cursor]==NextAlarm)++s.cursor;
 }
};
static void band(int pos,const char* label,const char* detail,bool selected,int style=0){
 auto& c=scene;int y=52+18*pos;
 if(selected)c.box(6,y-9,228,18,mix(c.bg,c.accent,3),7);
 int ink=selected?c.accent:c.fg;
 if(style==1){c.box(14,y-4,2,9,c.accent,1);c.box(11,y-1,8,2,c.accent,1);}
 if(style==2||style==3){
  const Color icon=style==2?c.accent:c.muted;
  if(style==2){
   c.box(11,y-4,9,9,icon,2);c.box(12,y-1,7,5,selected?mix(c.bg,c.accent,3):c.bg,1);
   c.box(13,y-5,1,3,icon);c.box(17,y-5,1,3,icon);
  }else{
   c.box(12,y-4,7,7,icon,3);c.box(11,y+1,9,2,icon,1);
   c.dot(15,y+4,1,icon);
  }
 }
 int w=detail?std::min(115,width(detail,Mini)):0, x=style?25:13;
 int room=226-x-(w?w+7:0);
 char part[59];
 c.text(x,y,ui::ellipsize(part,label,Nav,room),Nav,ink,room);
 if(w)c.text(226,y,detail,Mini,selected?c.fg:c.muted,w,2);
}
static void heading(const char* head,int ix,int n){
 auto& c=scene;char str[24];snprintf(str,sizeof str,"%d of %d",ix+1,n);
 c.text(11,32,head,Nav,c.accent,171);
 c.text(228,32,str,Mini,c.muted,54,2);
}
static void drawList(View& s){
 List list(s);char hdr[32];dateText(hdr,s.day);
 if(s.screen==Inbox)strcpy(hdr,localMinute()?"Scheduled":"Check clock");
 else if(s.day==today()){char b[24];strcpy(b,hdr);snprintf(hdr,sizeof hdr,"Today   %s",b);}
 heading(hdr,s.cursor,list.n);
 int first=std::clamp(s.cursor-2,0,std::max(0,list.n-4));
 for(int i=first;i<list.n&&i<first+4;i++){
  int id=list.id[i],pos=i-first;bool sel=s.cursor==i;
  char detail[36]={};
  if(id==NextAlarm){
   char t[20];timeText(t,list.alarm%1440);
   int distance=list.alarm/1440-s.day;
   if(distance>1){auto d=date(list.alarm/1440);snprintf(detail,sizeof detail,"%s %d  %s",month(d.m),d.d,t);}
   else snprintf(detail,sizeof detail,"%s%s",distance?"Tomorrow  ":"",t);
   band(pos,"Next alarm",detail,false,0);
  }else if(id<0){
   band(pos,id==NewEvent?"New Event":id==NewReminder?"New Reminder":id==NewCheck?"New Checklist":"New Note",nullptr,sel,1);
  }else{
   auto p=row(id);auto& v=p->data;
   if(s.screen==Day)timeText(detail,v.minute);
   else if(p->due==End&&v.last)strcpy(detail,"Done");
   else{
    int m=p->due==End?v.day*1440+v.minute:int(p->due);
    auto d=date(m/1440);char t[20];timeText(t,m%1440);
    if(p->due==End&&localMinute())strcpy(detail,"Past due");
    else if(m/1440==today())snprintf(detail,sizeof detail,"Today  %s",t);
    else snprintf(detail,sizeof detail,"%s %d  %s",month(d.m),d.d,t);
   }
   band(pos,v.name,detail,sel,v.event?2:3);
  }
 }
 int id=list.id[s.cursor];
 scene.hint(id==NextAlarm?"Up/Down = Browse    Esc = Back":id>=0?"Enter = Edit    Del = Delete":"Up/Down = Browse    Enter = Select");
}
enum Field { Label,DateRow,TimeRow,Repeats,Interval,Lead,Tone,Plays,Save,Delete };
static int fields(View& s,Field* f){
 int n=0;f[n++]=Label;f[n++]=DateRow;f[n++]=TimeRow;f[n++]=Repeats;
 if(s.draft.repeat==Custom)f[n++]=Interval;
 if(s.draft.event)f[n++]=Lead;
 if(!s.draft.event||s.draft.lead){f[n++]=Tone;if(s.draft.tone)f[n++]=Plays;}
 f[n++]=Save;if(s.index>=0)f[n++]=Delete;
 s.field=std::min(s.field,n-1);
 return n;
}
static void drawEditor(View& s){
 static constexpr const char* names[]={"Title","Date","Time","Repeat","Every","Alert","Sound","Play","Save","Delete"};
 static constexpr const char* repeat[]={"Never","Daily","Every other day","Weekly","Monthly","Yearly","Custom"};
 static constexpr const char* lead[]={"None","At start","5 min early","15 min early","30 min early","1 hour early"};
 static constexpr const char* tone[]={"Silent","Ripple","Frost","Mallet","Orbit"};
 auto& v=s.draft;
 Field rows[10];int n=fields(s,rows);
 heading(v.event?(s.index>=0?"Edit Event":"New Event"):(s.index>=0?"Edit Reminder":"New Reminder"),s.field,n);
 int first=std::clamp(s.field-2,0,n-4);
 for(int i=first;i<first+4;i++){
  char t[56]={};
  switch(rows[i]){
   case Label:strcpy(t,v.name[0]?v.name:"Add title");break;
   case DateRow:dateText(t,v.day);break;
   case TimeRow:timeText(t,v.minute);break;
   case Repeats:strcpy(t,repeat[v.repeat]);break;
   case Interval:snprintf(t,sizeof t,"%d day%s",v.period,v.period==1?"":"s");break;
   case Lead:strcpy(t,lead[v.lead]);break;
   case Tone:strcpy(t,tone[v.tone]);break;
   case Plays:snprintf(t,sizeof t,"%d time%s",v.plays,v.plays==1?"":"s");break;
   case Save:break;
   case Delete:break;
  }
  band(i-first,names[rows[i]],t,i==s.field);
 }
 auto f=rows[s.field];
 scene.hint(f==Save?"Enter = Save    Esc = Cancel":f==Delete?"Enter = Delete    Esc = Back":f<=TimeRow?"Enter = Edit    Ctrl+S = Save":"Left/Right = Adjust    Ctrl+S = Save");
}
static void draw(View& s){
 auto& c=scene;
 switch(s.screen){
  case Grid:case EditDate:drawGrid(s.day,s.screen==EditDate);break;
  case Day:case Inbox:drawList(s);break;
  case EditItem:drawEditor(s);break;
  case EditName:{
   c.text(12,38,s.draft.event?"Event title":"Reminder title",Nav,c.accent,214);
   c.box(7,54,226,38,c.plate,10);
   auto tail=ui::fitSuffix(s.entry,s.pos,c.round?Round:Body,190);
   c.text(16,73,tail.first,Body,c.fg,205);
   c.box(16+tail.pixels,64,2,18,c.accent,1);
   c.hint("Enter = Next    Esc = Cancel");break;
  }
  case EditTime:{
   char t[24];timeText(t,s.selection);
   c.text(120,37,s.draft.event?"Event time":"Remind me at",Nav,c.accent,210,1);
   c.box(12,50,216,43,c.plate,11);
   c.text(120,71,t,Bold,c.fg,201,1);
   if(s.digits){
    char val[24];snprintf(val,sizeof val,"24h   %s",s.entry);c.text(120,104,val,Mini,c.accent,218,1);
   }else c.text(120,104,"Type HHMM in 24-hour time",Mini,c.muted,225,1);
   c.hint("Left/Right = Hour    Up/Down = Min    Enter = Set");break;
  }
  case Confirm:
   c.text(120,42,s.draft.event?"Delete event?":"Delete reminder?",Bold,c.fg,221,1);
   c.text(120,69,s.draft.name,Nav,c.accent,215,1);
   if(s.draft.repeat)c.text(120,92,"Includes all repeats",Mini,c.muted,214,1);
   c.hint("Enter = Delete    Esc = Cancel");break;
 }
}
static void editName(View& s){
 strcpy(s.entry,s.draft.name);s.pos=int(strlen(s.entry));s.screen=EditName;
}
static uint32_t contentId(Item v){

 v.last=v.snooze=0;
 return v.check();
}
static bool stale(View& s){
 if(s.index<0)return false;
 auto r=row(s.index);
 if(r&&contentId(r->data)==s.original)return false;
 toast("Entry changed. Reopen it");return true;
}
static void edit(View& s,int index,bool event){
 s.origin=s.screen;s.index=index;s.saved=s.day;s.field=0;
 if(index>=0){s.draft=row(index)->data;s.original=contentId(s.draft);s.screen=EditItem;return;}
 s.draft=Item{};s.draft.day=s.day;s.draft.event=event;
 if(!event)s.draft.plays=3;
 if(s.day==today()&&localMinute())s.draft.minute=std::min(1439,((localMinute()%1440)/15+1)*15);
 editName(s);
}
static void endEdit(View& s){
 s.day=s.saved;s.screen=s.origin;s.index=-1;
}
static void commit(View& s){
 Item v=s.draft;
 if(!v.name[0]||!v.name[strspn(v.name," ")]){toast("Enter a title");editName(s);return;}
 if(stale(s)){endEdit(s);return;}
 if(s.index>=0){
  auto p=row(s.index);
  if(!p){endEdit(s);return;}
  auto& old=p->data;
  bool same=old.day==v.day&&old.minute==v.minute&&old.repeat==v.repeat&&old.period==v.period&&old.lead==v.lead;
  v.last=same?old.last:0;v.snooze=same?old.snooze:0;
 }
 int m=localMinute();
 if(!v.event&&!v.repeat&&m&&v.next(m)==End&&!v.last){
  toast("Choose a future time");return;
 }
 int id=s.index<0?freeSlot():s.index;
 if(!store(id,v))return;
 endEdit(s);if(s.screen==Day)s.day=v.day;
 List l(s);for(int i=0;i<l.n;i++)if(l.id[i]==id)s.cursor=i;
 toast(!m&&(!v.event||v.lead)?"Saved. Set clock for alerts":v.event?"Event saved":"Reminder saved");
}
static void newRoute(int id,int day){
 route={id==NewReminder?ReminderLink:id==NewCheck?CheckLink:NoteLink,day,1,now};
}
static void keyList(View& s,int k){
 List l(s);
 if(k==UP||k==DOWN){
  do{s.cursor=(s.cursor+l.n+(k==UP?-1:1))%l.n;}while(l.id[s.cursor]==NextAlarm);
  return;
 }
 if(s.screen==Day&&(k=='t'||k=='T')){s.day=today();s.cursor=0;return;}
 if(s.screen==Day&&(k==LEFT||k==RIGHT)){browseDate(s.day,k);s.cursor=0;return;}
 int id=l.id[s.cursor];
 if(k=='n'||k=='N')id=s.screen==Day?NewEvent:NewReminder;
 else if((k==8||k==DELKEY)&&id>=0){edit(s,id,false);s.screen=Confirm;return;}
 else if(k!=13)return;
 if(id==NextAlarm){s.cursor=(s.cursor+1)%l.n;return;}
 if(id>=0||id==NewEvent||s.screen==Inbox){
  if(s.screen==Inbox)s.day=today();
  edit(s,id,id==NewEvent);return;
 }
 newRoute(id,s.day);
}
static bool back(View& s){
 switch(s.screen){
  case Grid:case Inbox:return false;
  case Day:s.screen=Grid;break;
  case Confirm:s.screen=EditItem;break;
  case EditDate:s.day=s.saved;s.screen=EditItem;break;
  case EditTime:s.screen=EditItem;break;
  case EditName:if(s.draft.name[0]){s.screen=EditItem;break;}[[fallthrough]];
  case EditItem:endEdit(s);break;
 }
 return true;
}
static void key(View& s,int k){
 auto& v=s.draft;
 if(s.screen==Grid||s.screen==EditDate){
  if(k==13){
   if(s.screen==Grid){s.screen=Day;s.cursor=0;}
   else{v.day=s.day;s.day=s.saved;s.screen=EditItem;s.field=2;}
  }else browseDate(s.day,k);
  return;
 }
 if(s.screen==Day||s.screen==Inbox){keyList(s,k);return;}
 if(s.screen==Confirm){
  if(stale(s)){endEdit(s);return;}
  if(k==13&&store(s.index,Item{})){endEdit(s);toast("Deleted");}return;
 }
 if(s.screen==EditName){
  int n=int(strlen(s.entry));
  if(k==13||k==19){
   if(!s.entry[strspn(s.entry," ")]){toast("Enter a title");return;}
   strcpy(v.name,s.entry);s.screen=EditItem;s.field=s.index>=0?0:2;
   if(k==19)commit(s);
  }else if(k==LEFT&&s.pos>0)--s.pos;
  else if(k==RIGHT&&s.pos<n)++s.pos;
  else if(k==8&&s.pos){--s.pos;memmove(s.entry+s.pos,s.entry+s.pos+1,n-s.pos);}
  else if(k>=32&&k<127&&n<55){memmove(s.entry+s.pos+1,s.entry+s.pos,n-s.pos+1);s.entry[s.pos++]=char(k);}
  return;
 }
 if(s.screen==EditTime){
  if(k>='0'&&k<='9'){
   if(s.digits==4)s.digits=0;
   s.entry[s.digits++]=char(k);s.entry[s.digits]=0;
   if(s.digits==4){
    int h=calendar::decimal(s.entry,2),m=calendar::decimal(s.entry+2,2);
    if(h<24&&m<60)s.selection=h*60+m;
   }
  }else if(k==8&&s.digits)s.entry[--s.digits]=0;
  else if(k==13||k==19){
   if(s.digits&&(s.digits!=4||calendar::decimal(s.entry,2)>=24||calendar::decimal(s.entry+2,2)>=60)){toast("Use 0000 to 2359");return;}
   v.minute=s.selection;s.screen=EditItem;
   if(k==19)commit(s);else s.field=3;
  }else if(k>=UP&&k<=RIGHT){
   int off=k==LEFT?-60:k==RIGHT?60:k==UP?1:-1;
   s.selection=(s.selection+1440+off)%1440;s.digits=0;
  }
  return;
 }
 Field f[10];int n=fields(s,f);
 if(k==19){commit(s);return;}
 if(k==UP||k==DOWN){s.field=(s.field+n+(k==UP?-1:1))%n;return;}
 if(k!=13&&k!=LEFT&&k!=RIGHT)return;
 int delta=k==LEFT?-1:1;
 switch(f[s.field]){
  case Label:if(k==13)editName(s);break;
  case DateRow:if(k==13){s.day=v.day;s.screen=EditDate;}else v.day=std::clamp(v.day+delta,First,diary::Last);break;
  case TimeRow:if(k==13){s.digits=0;s.selection=v.minute;s.screen=EditTime;}else v.minute=(v.minute+1440+5*delta)%1440;break;
  case Repeats:v.repeat=(v.repeat+delta+7)%7;break;
  case Interval:v.period=(v.period-1+delta+99)%99+1;break;
  case Tone:v.tone=(v.tone+delta+5)%5;sound(v.tone);break;
  case Plays:v.plays=(v.plays-1+delta+5)%5+1;break;
  case Lead:v.lead=(v.lead+delta+6)%6;break;
  case Delete:if(k==13)s.screen=Confirm;break;
  case Save:if(k==13)commit(s);break;
 }
}
static void calOpen(){
 load();auto& v=*cal.get();
 if(v.screen==Grid||v.screen==Day){v=View{};v.day=today();}
}
static void remOpen(){
 load();auto& v=*rem.get();
 if(v.screen==Grid||v.screen==Inbox){v.screen=Inbox;v.day=today();}
 if(route.link==ReminderLink){
  if(v.screen!=Inbox&&!v.held){
   v.prior=v;v.held=true;
   static_cast<View&>(v)=View{};v.screen=Inbox;
  }
  if(v.screen==Inbox){v.day=route.day;edit(v,NewReminder,false);}
  else toast("Finish your open reminder");
  route={};
 }
}
static void drawCal(){draw(*cal.get());}
static void drawRem(){draw(*rem.get());}
static void calKey(int k){key(*cal.get(),k);}
static void restoreDraft(){
 auto& v=*rem.get();
 if(v.held&&v.screen==Inbox){static_cast<View&>(v)=v.prior;v.held=false;toast("Back to your draft");}
}
static void remKey(int k){key(*rem.get(),k);restoreDraft();}
static bool calBack(){return back(*cal.get());}
static bool remBack(){bool stay=back(*rem.get());restoreDraft();return stay;}
}
