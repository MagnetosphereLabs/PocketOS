int iconFor(Page,int);
namespace find90 {
using namespace quick90;
constexpr int actionID=101;
static uint32_t typed;
static Command pending;
bool makeList(){return pending.kind==List;}
static Page target(const Command& a){
 switch(a.kind){
  case Countdown:case Watch:case Alarm:return Timer;
  case Remind:return Reminders;
  case List:return Notes;
  case Chat:return Messages;
  case Call:return Phone;
  case Light:return Appearance;
  case Volume:return Sound;
  case Remote:return Keyboard;
  case Lab:return SoundLab;
  case Memo:return VoiceMemos;
  case Sky:return Astronomy;
  case Math:case Graph:return Calculator;
  default:return Welcome;
 }
}
static void detailFor(const Command& a,char (&t)[72]){
 switch(a.kind){
  case Countdown:if(a.value){snprintf(t,sizeof t,"%02d:%02d",a.value/60,a.value%60);return;}break;
  case Volume:case Light:snprintf(t,sizeof t,"%d%%",a.value);return;
  case Alarm:if(a.value>=0){
   char stamp[24];clocktext::timeLabel(stamp,a.value/60,a.value%60,profile.clock24);
   snprintf(t,sizeof t,"%s   %s",stamp,a.option?"Tomorrow":a.days==31?"Weekdays":a.days==96?"Weekends":a.days?"Daily":"Once");return;
  }break;
  case Graph:strcpy(t,"Calculator   /   Plot");return;
  case Math:strcpy(t,strchr(a.text,'%')&&strcasestr(a.text,"tip")?"Tip and total":strcasestr(a.text," to ")?"Unit conversion":"Calculator");return;
  case Call:case Chat:case List:case Remind:if(a.text[0]){strcpy(t,a.text);return;}break;
  case Invalid:strcpy(t,"Edit your search");return;
  default:break;
 }
 snprintf(t,sizeof t,"%s",title(target(a)));
}
static Page result=Welcome;
void suggestions(){
 result=Welcome;
 if(!*edit)return;
 auto a=parse(edit);if(a.kind==None)return;
 if(a.kind==Remote&&a.value==3&&!pocketboard::adv())return;
 result=target(a);
 char t[72];detailFor(a,t);
 item(a.label,t,Welcome,actionID);
}
static void contact(const Command& a){
 if(!comm50::root||!comm50::root->pinned||!comm50::root->ui||!net50::registered())return;
 comm50::Person* hit=nullptr;int best=0;
 for(int i=0;i<comm50::info().pages;++i){
  for(auto& p:comm50::root->leaves[i].get()->peers){
   if(!p.id||p.relation!=comm50::Approved)continue;
   size_t n=strlen(a.text);
   int score=(!strcasecmp(a.text,p.name())||!strcasecmp(a.text,p.username))?2:
      (!strncasecmp(a.text,p.name(),n)&&p.name()[n]==' ')?1:0;
   if(!score||score<best)continue;
   hit=score>best?&p:nullptr;best=score;
  }
 }
 if(hit&&a.kind==Chat){comm50::openThread(*hit);return;}
 comm50::screen(comm50::Address);
 if(!hit){toast(best?"Choose a contact":"No matching contact");return;}
 auto& v=comm50::view();comm50::buildRows(v);
 for(int i=0;i<v.n;i++)if(v.order[i]==hit->id){v.row=i;break;}
}
static void reminder(const Command& a){
 auto* v=planner::rem.get();
 if(!v||v->screen!=planner::Inbox){toast("Finish your open reminder");return;}
 int local=planner::localMinute();if(!local){toast("Set the clock first");return;}
 int minute=a.option==2?local+a.value/60:
   (local/1440+(a.option==1||a.value<=local%1440))*1440+a.value;
 if(minute>=diary::End){toast("Check reminder date");return;}
 v->day=minute/1440;planner::edit(*v,planner::NewReminder,false);
 snprintf(v->draft.name,sizeof v->draft.name,"%.*s",int(sizeof v->draft.name)-1,a.text);
 v->draft.minute=minute%1440;v->screen=planner::EditItem;v->field=0;
}
void apply(){
 auto& a=pending;
 if(a.kind==None||page.p!=target(a))return;
 const char* warning=nullptr;
 switch(a.kind){
  case Countdown:case Watch:warning=instruments::quickClock(a.value,a.kind==Watch,a.option,now);break;
  case Alarm:warning=instruments::quickAlarm(a.value,a.days,a.option);break;
  case Remind:reminder(a);break;
  case List:if(!notes::checklist(a.text))warning="Finish your current note";break;
  case Call:case Chat:contact(a);break;
  case Remote:
   remote::mode(a.value);
   if(page.p==Transport&&a.option)remote::begin(a.option==2,false);
   break;
  case Lab:lab90::select(a.value,now);break;
  case Sky:astro90::focus(a.value,a.option,now);break;
  case Math:case Graph:if(!calc86::fromFind(a.text,a.kind==Graph,now))warning="Finish current calculation";break;
  default:break;
 }
 if(warning)toast(warning);
 a={};dirty=true;
}
void drain(){if(pending.kind!=None&&sessions::next!=target(pending))pending={};}
void activate(){
 pending=parse(edit);
 auto& a=pending;
 Page destination=target(a);
 if(destination==Welcome){a={};return;}
 back();
 if(a.kind==Light||a.kind==Volume){
  if(a.kind==Light)profile.bright=a.value;
  else{profile.volume=a.value;gain();}
  adaptive912::manual(a.kind==Volume);
  char b[24];snprintf(b,sizeof b,"%s  %d%%",a.kind==Light?"Brightness":"Volume",a.value);
  modified();toast(b);a={};return;
 }
 openPage(destination,a.kind==List);
 apply();drain();
}
bool moving(){return profile.full&&(now-typed<200||now-lastSlide<186||now-lastTransition<230);}
void draw(){
 menus();
 auto& c=scene;
 const float entry=ease(now-lastTransition,225),slide=ease(now-lastSlide,170),letter=ease(now-typed,190);
 const int top=5-int(7*(1-entry)),x=7;
 const auto edge=mix(c.bg,c.accent,6+int((1-letter)*7));
 c.surface(x,top,226,32,13,mix(c.plate,c.accent,2),c.plate,edge);
 c.arc(22,top+14,6,2,0,360,c.accent);
 c.line(26,top+18,31,top+23,c.accent);c.line(26,top+19,30,top+23,c.accent);
 if(*edit){
  auto tail=fitSuffix(edit,strlen(edit),Body,182);
  if(tail.first!=edit){
   tail=fitSuffix(edit,strlen(edit),Body,170);
   c.text(36,top+16,"...",Mini,c.muted,14);
  }
  const int pad=tail.first==edit?0:12;
  c.text(38+pad,top+16,tail.first,Body,c.fg,183-pad);
  c.box(39+pad+tail.pixels,top+9,2,14,c.accent,1);
 }else c.text(38,top+16,"Find an app or action",Nav,c.muted,182);
 if(!num)return;
 const auto& hit=rows[page.selected];
 const bool action=hit.id==actionID&&hit.p==Welcome;
 const Page dest=action?result:hit.p;
 const int y=43+int((1-entry)*12+(1-slide)*inspectDirection*10+(1-letter)*3);
 if(dest==Welcome){
  c.text(120,y+22,action?hit.label:"No match",Bold,c.fg,216,1);
  c.text(120,y+47,action?hit.value:"Try  15 min timer",Nav,c.muted,220,1);
  return;
 }
 const auto tint=mix(c.bg,c.accent,4);
 const int offset=int(6*(1-slide));
 c.surface(x,y,226,47,13,mix(c.plate,c.accent,3),mix(c.plate,c.accent,1),mix(tint,c.accent,4));
 const int icon=iconFor(dest,hit.id);
 const bool small=icon>=16&&icon<=26;
 if(small)c.box(14+offset,y+6,35,35,mix(c.bg,c.plate,6),11);
 c.icon(14+offset+(small?8:0),y+6+(small?8:0),icon,small?18:35,15-int(5*(1-slide)));
 const char* sub=action?hit.value:dest==Guest?"Pocket VM":sessions::find(dest)?"Open app":"Open";
 char line[84],label[64];
 c.text(56+offset,y+15,ellipsize(label,hit.label,Nav,143),Nav,c.fg,144);
 c.text(56+offset,y+33,ellipsize(line,sub,Mini,143),Mini,c.accent,144);
 c.box(204,y+13,21,21,c.accent,7);
 c.box(218,y+19,2,6,c.bg);c.box(210,y+24,10,2,c.bg);
 c.line(213,y+21,209,y+25,c.bg);c.line(213,y+28,209,y+25,c.bg);
 if(num>1){
  const auto& next=rows[(page.selected+1)%num];
  c.icon(16,96+int(4*(1-slide)),iconFor(next.id==actionID?result:next.p,next.id),22,11);
  c.text(48,107,next.label,Nav,c.muted,132);
  char count[20];snprintf(count,sizeof count,"%d / %d",page.selected+1,num);
  c.text(224,107,count,Mini,c.muted,48,2);
  c.box(13,126,214,2,c.plate,1);
  c.box(13+(214-18)*page.selected/(num-1),126,18,2,c.accent,1);
 }else {
  const char* hint=action?(dest==Timer&&!strcmp(hit.label,"Start timer")?"Enter = Start    Esc = Back":
     dest==Sound||dest==Appearance?"Enter = Apply    Esc = Back":
     dest==Calculator?"Enter = Run    Esc = Back":"Enter = Open    Esc = Back"):"Enter = Open    Esc = Back";
  c.keys(120,112,hint,c.fg,c.muted,210);
 }
}
}
