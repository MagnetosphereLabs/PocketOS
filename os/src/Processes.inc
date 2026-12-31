struct RankTables {taskmeter::Table data,prior;};
static std::variant<RankTables,remote6::Pointer> foregroundSpace;
namespace processes {
static RankTables* tables(){return std::get_if<RankTables>(&foregroundSpace);}
constexpr int visible=3,rowHeight=22;
constexpr uint32_t changeMs=216;
static taskmeter::Sort mode=taskmeter::Sort::Cpu;
static bool opened=false,ok=false,refreshMode=false,changing=false;
static uint32_t last=0;
void enter(){mode=taskmeter::Sort::Cpu;if(auto t=tables())t->data.clear();refreshMode=true;changing=false;}
void leave(){
 if(opened){
  taskmeter::stop();
  if(mode==taskmeter::Sort::Files)storage::cancel();
 }
 opened=changing=false;
}
void cycle(){
 if(mode==taskmeter::Sort::Files)storage::cancel();
 mode=taskmeter::Sort((unsigned(mode)+1)%3);
 if(auto t=tables())t->data.clear();
 refreshMode=true;changing=false;
}
int count(){const auto t=tables();return t?std::max(1,int(t->data.n)-visible+1):1;}
bool animating(){return changing&&profile.full;}
bool tick(uint32_t t){
 auto* state=tables();if(!state)return false;
 auto& data=state->data;auto& prior=state->prior;
 if(!opened){opened=true;ok=taskmeter::start();last=t;refreshMode=true;}
 const bool due=uint32_t(t-last)>=1000;
 if(!due&&!refreshMode){
  if(changing&&(!profile.full||uint32_t(t-last)>=changeMs)){
   changing=false;
   return true;
  }
  return false;
 }
 if(due)last=t;
 changing=false;
 const bool compare=profile.full&&!refreshMode&&data.n;
 if(compare)prior=data;
 taskmeter::next(mode,data,due);
 if(compare){
  for(unsigned i=0;i<data.n;i++){
   if(i>=prior.n||prior.rows[i].value!=data.rows[i].value||
      strcmp(prior.rows[i].name,data.rows[i].name)){changing=true;break;}
  }
 }
 refreshMode=false;
 return true;
}
const char* pretty(const char* raw){
 if(!strcmp(raw,"loopTask"))return "PocketOS";
 if(!strcmp(raw,"PocketIO"))return "Storage service";
 if(!strcmp(raw,"P.shell"))return "Terminal";
 if(!strcmp(raw,"PocketVM"))return "Pocket VM";
 if(!strcmp(raw,"Panel"))return "Display";
 if(!strcmp(raw,"esp_timer"))return "System timer";
 if(!strcmp(raw,"Tmr Svc"))return "RTOS timers";
 return raw;
}
void bytes(char (&s)[20],uint64_t v){
 static const char* suffix[]={"B","KiB","MiB","GiB","TiB"};
 uint64_t den=1;
 unsigned u=0;
 while(u<4&&v>=den*1024){den*=1024;u++;}
 unsigned whole=unsigned(v/den);
 const unsigned digit=unsigned((v%den*10+den/2)/den);
 if(digit==10)++whole;
 if(digit&&digit<10&&whole<100)snprintf(s,20,"%u.%u %s",whole,digit,suffix[u]);
 else snprintf(s,20,"%u %s",whole,suffix[u]);
}
int bar(const taskmeter::Table& table,unsigned pos){
 if(pos>=table.n||!table.rows[pos].value)return 0;
 const uint64_t scale=mode==taskmeter::Sort::Cpu?1000:table.rows[0].value;
 return std::max(2,int((table.rows[pos].value*180+scale/2)/scale));
}
void draw(int x,int y,float index){
 const auto* state=tables();if(!state)return;
 const auto& data=state->data;const auto& prior=state->prior;
 auto& c=scene;
 const bool files=mode==taskmeter::Sort::Files,cpu=mode==taskmeter::Sort::Cpu;
 const int top=y+16;
 if(!data.n){
  const char* msg=files?(data.partial?"File totals unavailable":"Reading files..."):!ok?"Sampler unavailable":"Sampling both cores...";
  c.text(x+116,y+48,msg,Nav,c.muted,205,1);
 }else{

  const float phase=animating()?std::min(1.f,uint32_t(now-last)/float(changeMs)):1.f;
  const float p=phase*phase*(3-2*phase);
  const int shift=lroundf(index*rowHeight);
  c.box(x+7,top-1,217,visible*rowHeight+2,c.plate,8);
  for(int i=shift/rowHeight;i<int(data.n)&&i*rowHeight<shift+visible*rowHeight;i++){
   const int row=top+i*rowHeight-shift;
   const auto& current=data.rows[i];
   const bool transition=p<1.f&&unsigned(i)<prior.n;
   const bool changed=transition&&strcmp(current.name,prior.rows[i].name);
   const auto& r=changed&&p<.5f?prior.rows[i]:current;
   const int alpha=changed?lroundf(15*fabsf(2*p-1)):15;
   const int slide=changed?lroundf(10*((p<.5f?0:1)-p)):0;
   const char* label=files?r.name:pretty(r.name);
   char text[20];
   if(cpu)snprintf(text,sizeof text,"%u.%u%%",unsigned(r.value/10),unsigned(r.value%10));
   else bytes(text,r.value);
   char rank[6];snprintf(rank,sizeof rank,"%02u",unsigned(i+1));
   c.text(x+14,row+9,rank,Mini,c.muted,20);
   c.text(x+36+slide,row+9,label,width(label,Nav)<=106?Nav:Mini,mix(c.plate,c.fg,alpha),106);
   c.text(x+216,row+9,text,width(text,Nav)<=72?Nav:Mini,mix(c.plate,c.accent,alpha),72,2);
   int length=bar(data,i);
   if(transition)length=lroundf((1-p)*bar(prior,i)+p*length);
   c.box(x+36,row+18,180,2,mix(c.plate,c.muted,3),1);
   if(length)c.box(x+36,row+18,length,2,c.accent,1);
  }
 }

 c.box(x+7,23,217,top-23,c.bg);
 const char* title=files?"File storage":cpu?"CPU usage":"RAM usage";
 const Face face=data.partial?Mini:Nav;
 c.text(x+8,y+5,title,face,c.fg,80);
 if(!cpu)c.text(x+12+width(title,face),y+5,files?"by owner":"Stacks",Mini,c.muted,49);
 if(data.partial)c.text(x+153,y+5,"Partial",Mini,c.muted,34,2);
 c.text(x+220,y+5,"Enter = Sort",Mini,c.accent,64,2);
}
}
