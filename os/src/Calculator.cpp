#include "Calculator.h"
#include "CalcGraph.h"
#include "Native.h"
#include "PShell.h"
#include <atomic>
#include <cstdlib>
#include <iterator>
#include <cctype>
#include <strings.h>
#define CALC_DEVICE
#include "UserFiles.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
namespace calc86 {
using namespace ui;
using namespace std;
using namespace PShell;
struct Saved {uint32_t version=1;Book book;char input[160]{};};
namespace {
#include "CalcExamples.inc"
template<class T> void dispose(T* p){
 if(!p)return;volatile uint8_t* z=(volatile uint8_t*)p;
 for(unsigned j=0;j<sizeof(T);j++)z[j]=0;
 delete p;
}
struct Job {Saved data;Answer answer;};
static atomic<Job*> done{};
static atomic<bool> running{};
void run(void* args){
 auto* j=static_cast<Job*>(args);compute(j->data.input,j->answer,j->data.book);
 done.store(j);if(aborted())dispose(done.exchange(nullptr));running=false;
#ifdef CALC_DEVICE
 vTaskDelete(nullptr);
#endif
}
void cancel(){cancelWork(true);dispose(done.exchange(nullptr));}
}
namespace disk {
struct Request {Saved data;bool write=false,ok=false;int slot=0;};
static atomic<Request*> queue{},reply{};
static atomic<bool> active{},discard{};

bool busy(){return queue.load()!=nullptr||active.load();}
void dismiss(){discard=true;dispose(reply.exchange(nullptr));}
bool submit(int slot,bool write,const char* line,const Book& b){
 if(slot<0||slot>=6||busy()||reply.load())return false;
 auto* j=new(nothrow) Request;if(!j)return false;
 j->slot=slot;j->write=write;
 if(write){j->data.book=b;copy(j->data.input,line);}
 discard=false;queue=j;return true;
}
void service(){
 if(!queue.load())return;
 active=true;auto* j=queue.exchange(nullptr);
 if(!j){active=false;return;}
#ifdef CALC_DEVICE
 char path[32];snprintf(path,sizeof path,"Calculator/Sheet%02d",j->slot+1);
 size_t n=0;
 if(j->write)j->ok=pfs::store(path,&j->data,sizeof j->data);
 else j->ok=pfs::load(path,&j->data,sizeof j->data,n)&&n==sizeof j->data;
#else
 static Saved host[6];static bool present[6]{};
 if(j->write){host[j->slot]=j->data;present[j->slot]=true;}
 else j->data=host[j->slot];
 j->ok=present[j->slot];
#endif
 if(j->ok&&!j->write){
  auto& d=j->data;j->ok=d.version==1&&!d.input[159];
  for(auto& t:d.book.lines)if(t.id[11]||t.rhs[81])j->ok=false;
 }
 reply=j;if(discard.load())dispose(reply.exchange(nullptr));active=false;
}
}
namespace {
enum Page:uint8_t{Edit,Result,Steps,Tools,Groups,Examples,Templates,Recent,Preferences,Help,GraphView,Analyze,Table,Functions,Gallery,Sheet,Matrix,Save,Load,Working,Variable,Grouping,Details,MatrixEntry};
struct Place {Page page=Edit;int index=0;};

struct Camera {
 double cx,cy,sx,sy,t,rotate,tilt;
 explicit Camera(const Graph& g):cx(g.cx),cy(g.cy),sx(g.sx),sy(g.sy),t(g.t),rotate(g.rotate),tilt(g.tilt){}
 Camera()=default;
 void restore(Graph& g)const{
  bool shifted=g.cx!=cx||g.cy!=cy||g.sx!=sx||g.sy!=sy||g.rotate!=rotate||g.tilt!=tilt;
  g.cx=cx;g.cy=cy;g.sx=sx;g.sy=sy;g.t=t;g.rotate=rotate;g.tilt=tilt;
  g.changed|=shifted;
 }
 void tween(Graph& g,double u)const{
  Camera c(g);
  auto blend=[&](double a,double b){return a+(b-a)*u;};
  c.cx=blend(cx,c.cx);c.cy=blend(cy,c.cy);c.sx=blend(sx,c.sx);c.sy=blend(sy,c.sy);
  c.rotate=blend(rotate,c.rotate);c.tilt=blend(tilt,c.tilt);
  if(g.action==Trace&&(g.kind==Curve||g.kind==Vertical||g.kind==Param||g.kind==Polar||g.kind==Implicit))c.t=blend(t,c.t);
  c.restore(g);
 }
};
struct State {
 Camera camera{};bool movingPlot=false;
 Book book;Answer out;
 char input[160]{},undo[160]{},past[6][160]{},message[48]{},choices[3]{};
 bool pastDegrees[6]{},pastComplex[6]{};char previousCell[13]{},matrix[4][13]={"4","7","2","6"};
 int caret=0,nPast=0,unit=0,category=0,depth=0,oldIndex=0,cell=0;
 Place place,stack[8];
 uint32_t start=0,frame=0,notice=0,lastBlink=0,editAt=0;
 bool decimal=false,full=true,submitted=false,busyFile=false,backwards=false,swapping=false,oldDecimal=false,menuTween=false,redraw=false;
 int oldUnit=0;
 int mass=75,speed=12;bool formula=false;
};
static native04::Block<State> session(native04::Calculator);
static native04::Block<Graph> plot(native04::Calculator);
static constexpr int Enter=13,Tab=9;
static constexpr const char* tools[]={"Examples","Templates","Graph types","History","Worksheet","Matrix","Saved sheets","Save sheet","Preferences","Key guide"};
static constexpr const char* pref[]={"Angle","Domain","Stored names","Reset variables"};
static constexpr const char* actions[]={"Trace","Pan","Roots","Intersections","Minimum","Maximum","Tangent","Area between","Integral","Value table","Functions","Reset view","Graph types"};
struct Entry {const char* name;const char* line;int pos;};
static constexpr Entry templates[]={
 {"Fraction","()/()",1},{"Square root","sqrt()",5},{"Power","^()",2},{"Solve","solve(,x)",6},{"Integral","integrate(,x,0,1)",10},{"Derivative","diff(,x)",5},{"Pi","pi",2},{"Sine","sin()",4},{"Logarithm","ln()",3},{"Absolute value","abs()",4},{"Variable",":=",2},{"Decimal point",".",1},{"Comma",",",1},{"Division","/",1},{"Compare curves","y=;y=",2},{"Matrix","[[,],[,]]",2},{"Limit","limit(,x,0)",6},{"Degrees"," deg",4},{"Radians"," rad",4},{"Square brackets","[]",1}};
static constexpr Entry galleries[]={
 {"Two functions","plot([x^2-4x+3,x-1],x,[-2,6])"},{"Polar rose","r=2.16*cos(5t)"},{"Parametric","[4.65*cos(3t),2*sin(2t)]"},{"Circle","x^2+y^2=4"},{"Linear fit","linreg([0,1,2,3,4,5,6,7],[1,2,2,4,4,6,5,7])"},{"Inequality","y<=0.5x+1"},{"3D surface","z=sin(x)*cos(y)"},{"Reciprocal","y=1/x"},{"Sequence","seq(6*0.65^n,n,0,7)"},{"Sine wave","y=sin(x)"},{"Slope field","slopefield(x-y,x,y)"},{"Contours","contour(x^2+y^2,[1,4,9])"},{"Histogram","hist([1,2,2,3,4,4,4],1)"},{"Points","[(0,1),(2,3),(4,2)]"}};
static constexpr const char* help[][4]={
 {"Writing","Type an expression, then Enter.","Up for history. Down for examples.","Tab opens the tools."},
 {"Punctuation","Hold Fn with the arrow keys.","Left types ,    Right types /","Down types .    Up types ;"},
 {"Editor","Ctrl+A or E jumps to either end.","Ctrl+Z undoes an edit.","Ctrl+S saves the current sheet."},
 {"Answers","Enter explains. Esc edits the line.","G graphs. D switches number form.","U cycles compatible units."},
 {"Graph","Left and Right move the point.","Up and Down switch curves.","Tab pans. Enter for analysis."},
 {"Explore","Zoom with + and -. Reset with 0.","Rotate a surface with arrows.","Use y=x^2;y=x+1 for two curves."},
 {"Definitions","Use := to store a value.","Try f(x):=x^2 and then f(4).","Use ans for the last number."},
 {"Everyday","Type 18% tip on 42.50","Try 5 ft 8 in to cm","Or 2 h 35 min plus 50 min"}};
const char* const titles[]={"Calculator","Answer","Steps","Tools","Examples","Examples","Templates","History","Preferences","Key guide","Graph","Graph tools","Value table","Functions","Graph types","Worksheet","Matrix","Save sheet","Saved sheets","Calculating","Solve for","Choose grouping","Read answer","Matrix entry"};
void note(State& s,const char* msg,uint32_t now){copy(s.message,msg);s.notice=now;}
void transition(State& s,Page p,uint32_t now,bool push=true,int index=0){
 if(push&&s.depth<8)s.stack[s.depth++]=s.place;
 s.place={p,index};s.start=now;s.backwards=false;s.swapping=s.menuTween=false;s.redraw=true;s.message[0]=0;s.movingPlot=false;
}
void goBack(State& s,uint32_t now){
 Place q=s.depth?s.stack[--s.depth]:Place{};
 transition(s,q.page,now,false,q.index);s.backwards=true;
}
void edit(State& s,const char* txt,uint32_t now){
 if(plot.exists())plot.reset();
 copy(s.undo,s.input);copy(s.input,txt);s.caret=strlen(s.input);s.depth=0;
 transition(s,Edit,now,false);s.editAt=now;
}
void insert(State& s,const char* str,int focus,uint32_t now){
 int n=strlen(str),len=strlen(s.input);if(n+len>=int(sizeof s.input)){note(s,"Line limit   159 characters",now);return;}
 copy(s.undo,s.input);memmove(s.input+s.caret+n,s.input+s.caret,len-s.caret+1);
 memcpy(s.input+s.caret,str,n);s.caret+=focus;s.editAt=now;
}
bool graph(State& s,const char* line,uint32_t now){
 if(!plot.ready()){note(s,"Preparing graph. Try again.",now);return false;}
 auto& g=*plot.get();
 if(!g.open(line,s.book.env)){plot.reset();note(s,"Use a function of x, y or t",now);return false;}
 transition(s,GraphView,now);if(g.table)transition(s,Table,now);
 return true;
}
void complete(State& s,uint32_t now){
 s.unit=0;s.decimal=false;s.submitted=false;
 if(!s.out.error){
  int p=0;while(p<s.nPast&&strcmp(s.past[p],s.input))p++;
  if(p==s.nPast&&s.nPast<6)s.nPast++;
  for(int j=min(5,p);j>0;j--){
   copy(s.past[j],s.past[j-1]);s.pastDegrees[j]=s.pastDegrees[j-1];s.pastComplex[j]=s.pastComplex[j-1];
  }
  s.pastDegrees[0]=s.book.env.degrees;s.pastComplex[0]=s.book.env.complexMode;
  copy(s.past[0],s.input);
 }
 transition(s,Result,now,false);
 if(*s.out.plot&&!strcmp(s.out.detail,"G opens the graph")&&strcmp(s.out.title,"Intersections")&&strcmp(s.out.title,"Area between"))graph(s,s.out.plot,now);
}
void startJob(State& s,uint32_t now){
 if(s.submitted||running||done.load())return;
 auto* job=new(nothrow) Job;
 if(!job){native04::pressure(26000);return;}
 job->data.book=s.book;copy(job->data.input,s.input);cancelWork(false);running=true;s.submitted=true;
#ifdef CALC_DEVICE

 if(xTaskCreatePinnedToCore(run,"Calculator",14336,job,1,nullptr,0)!=pdPASS){
  running=false;s.submitted=false;dispose(job);native04::pressure(30720);
 }
#else
 run(job);
#endif
}
void solve(State& s,uint32_t now){

 int left=0,len=strlen(s.input);
 while(left<len&&s.input[left]==' ')++left;
 while(len>left&&s.input[len-1]==' ')--len;
 if(left)memmove(s.input,s.input+left,len-left);
 s.input[len-left]=0;s.caret=clamp(s.caret-left,0,len-left);
 if(!*s.input){transition(s,Groups,now);return;}
 char a[160],b[160];
 if(grouping(s.input,a,b)){transition(s,Grouping,now);return;}
 if(variables(s.input,s.choices)){transition(s,Variable,now);return;}

 if(quick(s.input,s.out,s.book)){
  transition(s,Working,now);complete(s,now);return;
 }
 transition(s,Working,now);s.submitted=false;s.editAt=now;startJob(s,now);
}
const char* display(const State& s,int u,bool dec){
 return u?s.out.units[u-1]:dec&&*s.out.decimal?s.out.decimal:s.out.value;
}
int elements(const State& s){
 switch(s.place.page){
 case Tools:return size(tools);case Templates:return size(templates);case Groups:return size(categories);case Recent:return s.nPast;
 case Examples:return offsets[s.category+1]-offsets[s.category];case Preferences:return size(pref);
 case Gallery:return size(galleries);case Analyze:return size(actions);case Save:case Load:return 6;
 case Functions:return plot.get()->pair?3:2;default:return 1;
 }
}
void fileAction(State& s,bool save,uint32_t now){
 if(disk::submit(s.place.index,save,s.input,s.book)){s.busyFile=true;note(s,save?"Saving sheet":"Opening sheet",now);}
 else note(s,"Storage is busy",now);
}
void showTable(State& s,Graph& g,uint32_t now){
 g.startTable();
 transition(s,Table,now);
}
void activate(State& s,uint32_t now){
 int i=s.place.index;
 switch(s.place.page){
 case Tools:{
  static constexpr Page choices[]={Groups,Templates,Gallery,Recent,Sheet,Matrix,Load,Save,Preferences,Help};
  if(i==4)s.formula=false;
  if(i==3&&!s.nPast)note(s,"History is empty",now);
  else transition(s,choices[i],now,true,i==4?1:0);
  break;}
 case Templates:{
  auto& e=templates[i];s.depth=0;transition(s,Edit,now,false);insert(s,e.line,e.pos,now);break;}
 case Groups:s.category=i;transition(s,Examples,now);break;
 case Examples:{
  int q=offsets[s.category]+i;edit(s,examples[q],now);

  s.book.env.degrees=(q==21||q==22||q==25||q==26);
  s.book.env.complexMode=!strcmp(categories[s.category],"Complex numbers");

  break;}
 case Recent:
  s.book.env.degrees=s.pastDegrees[i];s.book.env.complexMode=s.pastComplex[i];
  edit(s,s.past[i],now);break;
 case Gallery:{
  const char* preset=galleries[i].line;
  if(strstr(preset,"sin(")||strstr(preset,"cos("))s.book.env.degrees=false;
  edit(s,preset,now);graph(s,s.input,now);break;}
 case Save:
  if(strcmp(s.message,"Enter again to write this slot"))note(s,"Enter again to write this slot",now);
  else fileAction(s,true,now);
  break;
 case Load:fileAction(s,false,now);break;
 case Preferences:
  if(i==0)s.book.env.degrees=!s.book.env.degrees;
  if(i==1)s.book.env.complexMode=!s.book.env.complexMode;
  if(i==2){char b[48]="";for(auto& d:s.book.lines)if(*d.id&&strlen(b)+strlen(d.id)<45){strcat(b,d.id);strcat(b,"  ");}note(s,*b?b:"No names stored",now);}
  if(i==3){if(strcmp(s.message,"Enter again to reset names"))note(s,"Enter again to reset names",now);else{for(auto& d:s.book.lines)d=Def{};note(s,"Names reset",now);}}
  break;
 case Analyze:{
  auto& g=*plot.get();goBack(s,now);
  if(i<=Integral){if(!g.analyze(Analysis(i)))note(s,"Unavailable in this window",now);}
  else if(i==9){
   if(g.kind!=Curve&&g.kind!=Fit&&g.kind!=Implicit&&g.kind!=Sequence)note(s,"Choose a function of x",now);
   else showTable(s,g,now);
  }else if(i==10){
   if(g.kind==Curve&&!g.shade)transition(s,Functions,now,true,g.branch);
   else note(s,"Choose a function of x",now);
  }
  else if(i==11){g.reset();g.action=Trace;}
  else transition(s,Gallery,now);
  break;}
 case Functions:{
  auto& g=*plot.get();
  if(i==(g.pair?2:1)){char txt[160];snprintf(txt,sizeof txt,"y=%s;y=",g.first);edit(s,txt,now);}
  else{
   g.branch=i;g.analyze(Trace);
   double y=g.at(g.t,i);
   if(isfinite(y)&&abs(y)<1e10&&abs(y-g.cy)*g.sy>41){g.cy=y;g.changed=true;}
   goBack(s,now);
  }
  break;}
 default:break;
 }
}
}
bool fromFind(const char* line,bool plotOnly,uint32_t now){
 auto* s=session.get();
 if(!s||s->busyFile||s->place.page==Working||s->place.page==MatrixEntry)return false;
 edit(*s,line,now);
 if(plotOnly)graph(*s,s->input,now);else solve(*s,now);
 return true;
}
bool ready(){return session.ready()&&(!plot.exists()||plot.ready());}
void park(){if(plot.exists())plot.park();session.park();}
void open(uint32_t now,bool full){auto* s=session.get();if(!s)return;s->start=now;s->full=full;s->redraw=true;}
void close(){
 auto* s=session.get();if(!s)return;
 if(s->place.page==Working){cancel();s->submitted=false;goBack(*s,s->start);}
 s->busyFile=false;disk::dismiss();
}
bool text(){auto* s=session.get();return s&&(s->place.page==Edit||s->place.page==Result||s->place.page==MatrixEntry);}
bool moving(uint32_t now){
 auto* s=session.get();return s&&s->full&&((now-s->start<360)||(now-s->editAt<180)||s->place.page==Working||s->busyFile);
}
bool tick(uint32_t now){
 auto* q=session.get();if(!q)return false;auto& s=*q;
#ifndef CALC_DEVICE
 disk::service();
#endif
 bool changed=s.redraw;s.redraw=false;
 if(s.place.page==Working){
  if(!s.submitted&&now-s.editAt>=90){s.editAt=now;startJob(s,now);}
  if(auto* j=s.submitted&&!running.load()?done.exchange(nullptr):nullptr){s.out=j->answer;s.book=j->data.book;dispose(j);complete(s,now);changed=true;}
  else if(!s.submitted&&now-s.start>1750){goBack(s,now);note(s,"Workspace busy. Retry.",now);changed=true;}
 }
 if(auto* r=s.busyFile&&!disk::busy()?disk::reply.exchange(nullptr):nullptr){
  s.busyFile=false;
  if(!r->ok)note(s,r->write?"Save failed. Kept in memory.":"No readable worksheet",now);
  else{
   if(!r->write){s.book=r->data.book;edit(s,r->data.input,now);}
   else goBack(s,now);
   note(s,r->write?"Worksheet saved":"Worksheet opened",now);
  }
  dispose(r);changed=true;
 }
 if(s.message[0]&&!s.busyFile&&now-s.notice>1700){s.message[0]=0;changed=true;}
 if(s.full&&s.place.page==Edit&&now/500!=s.lastBlink){s.lastBlink=now/500;changed=true;}
 if(s.full&&s.frame-s.start<350&&now-s.start>=350){changed=true;s.frame=now;}
 return changed;
}
bool back(uint32_t now){
 auto* v=session.get();if(!v)return false;auto& s=*v;
 if(s.busyFile){
  if(s.place.page==Save)return true;
  disk::dismiss();s.busyFile=false;
 }
 if(s.place.page==MatrixEntry)copy(s.matrix[s.cell],s.previousCell);
 if(s.place.page==Edit){if(plot.exists())plot.reset();return false;}
 if(s.place.page==Working){cancel();s.submitted=false;}
 if(s.place.page==Sheet&&s.formula){s.formula=false;s.start=now;return true;}
 if(s.place.page==GraphView&&plot.get()&&plot.get()->action!=Trace){plot.get()->analyze(Trace);s.start=now;return true;}
 if(s.place.page==GraphView&&plot.exists())plot.reset();
 goBack(s,now);return true;
}
void key(int k,uint32_t now){
 auto* q=session.get();if(!q)return;auto& s=*q;
 int h=(k==RIGHT)-(k==LEFT),v=(k==DOWN)-(k==UP),dir=h?h:v;
 int& i=s.place.index;
 if(s.busyFile)return;
 if(k==19&&(s.place.page==Edit||s.place.page==Result)){transition(s,Save,now);return;}
 if(s.place.page==Result){
  if(k==Enter){if(s.out.error)goBack(s,now);else transition(s,s.out.count?Steps:Details,now);return;}
  if(k==Tab){transition(s,Tools,now);return;}
  if(k==UP&&s.nPast){transition(s,Recent,now);return;}
  if(k==DOWN||k==' '){transition(s,Details,now);return;}
  if((k=='g'||k=='G')&&s.out.plot[0]){graph(s,s.out.plot,now);return;}
  bool format=(k=='d'||k=='D')&&*s.out.decimal,units=(k=='u'||k=='U')&&s.out.nunits;
  if(format||units){
   s.oldUnit=s.unit;s.oldDecimal=s.decimal;s.swapping=true;s.start=now;
   if(units){s.unit=(s.unit+1)%(1+s.out.nunits);s.decimal=false;}
   else{s.decimal=!s.decimal;s.unit=0;}return;
  }
  if(h||k==8){goBack(s,now);if(s.place.page!=Edit)return;}
  else if(k>=32&&k<127)edit(s,"",now);else return;
 }
 switch(s.place.page){
 case Edit:{
  if(k==Enter){solve(s,now);return;}
  if(k==Tab||k==DOWN||k==UP){if(k==UP&&!s.nPast){note(s,"History is empty",now);break;}transition(s,k==Tab?Tools:k==UP&&s.nPast?Recent:Groups,now);return;}
  int len=strlen(s.input);
  if(k==26){char t[160];copy(t,s.input);copy(s.input,s.undo);copy(s.undo,t);s.caret=strlen(s.input);}
  else if(k==1)s.caret=0;
  else if(k==5)s.caret=len;
  else if(k==21)edit(s,"",now);
  else if(h)s.caret=clamp(s.caret+h,0,len);
  else if(k==8||k==DELKEY){
   int pos=s.caret-(k==8);if(pos>=0&&pos<len){
    copy(s.undo,s.input);memmove(s.input+pos,s.input+pos+1,len-pos);s.caret=pos;
   }
  }else if(k>=32&&k<127){char t[2]={char(k),0};insert(s,t,1,now);}
  s.editAt=now;break;}
 case Steps:
  if(k==Enter&&i+1>=s.out.count)goBack(s,now);
  else if(dir||k==Enter){i=clamp(i+(k==Enter?1:dir),0,max(0,int(s.out.count)-1));s.start=now;s.backwards=dir<0;}
  break;
 case Variable:case Grouping:{
  if(dir){i=1-i;s.start=now;}
  if(k!=Enter)break;
  char a[160],b[160];
  if(s.place.page==Grouping){if(!grouping(s.input,a,b))return;edit(s,i?b:a,now);}
  else{
   if(strlen(s.input)>156){note(s,"Shorten the equation",now);return;}
   snprintf(a,sizeof a,"%.*s,%c)",int(strlen(s.input)-1),s.input,s.choices[i]);edit(s,a,now);
  }
  solve(s,now);break;}
 case Working:break;
 case GraphView:{
  auto& g=*plot.get();
  if(k==Tab){if(g.kind!=Surface){g.analyze(g.action==Pan?Trace:Pan);s.start=now;s.backwards=true;s.movingPlot=false;}}
  else if(k==Enter)transition(s,Analyze,now);
  else if(k=='0'){g.reset();g.action=Trace;s.start=now;s.movingPlot=false;s.backwards=false;}
  else if(k=='e'||k=='E')edit(s,s.input,now);
  else if(k=='t'||k=='T'){if(g.kind==Curve||g.kind==Fit||g.kind==Implicit||g.kind==Sequence)showTable(s,g,now);}
  else if(dir||k=='-'||k=='+'||k=='='){
   s.camera=Camera(g);s.movingPlot=s.full;
   g.move(h,v,(k=='+'||k=='=')-(k=='-'));s.editAt=now;
  }
  break;}
 case Table:{
  auto& g=*plot.get();
  if(v){g.scrollTable(v);s.start=now;s.message[0]=0;}
  if(k==Enter){
   if(g.traceRow())goBack(s,now);
   else note(s,"No point at this x",now);
  }break;}
 case Sheet:
  if(k==Enter){s.formula=!s.formula;s.start=now;}
  else if(v||h){if(v)i=1-i;else if(i==0)s.mass=clamp(s.mass+h,1,100);else s.speed=clamp(s.speed+h,0,30);s.editAt=s.start=now;}
  else if(k=='e'||k=='E'){char line[60];snprintf(line,sizeof line,"0.5*%d kg*(%d m/s)^2",s.mass,s.speed);edit(s,line,now);}
  break;
 case Matrix:
  if(h||v){i^=h?1:2;s.start=now;}
  else if(k==Enter||k=='d'||k=='D'){
   char a[110];snprintf(a,sizeof a,"%s([[%s,%s],[%s,%s]])",k==Enter?"inv":"det",s.matrix[0],s.matrix[1],s.matrix[2],s.matrix[3]);edit(s,a,now);solve(s,now);
  }else if(k==8||k=='.'||k=='-'||(k>='0'&&k<='9')){
   s.cell=i;copy(s.previousCell,s.matrix[i]);transition(s,MatrixEntry,now);
   if(k==8){auto* cell=s.matrix[i];if(*cell)cell[strlen(cell)-1]=0;}
   else{s.matrix[s.cell][0]=k;s.matrix[s.cell][1]=0;}
  }break;
 case MatrixEntry:{
  char* p=s.matrix[s.cell];int n=strlen(p);
  if(k==Enter){if(!n)strcpy(p,"0");char* end;strtod(p,&end);
   if(*end)note(s,"Enter a number",now);else goBack(s,now);}
  else if(k==8&&n)p[n-1]=0;
  else if(n<12&&((k>='0'&&k<='9')||(k=='-'&&!n)||(k=='.'&&!strchr(p,'.')))){p[n]=k;p[n+1]=0;}
  break;}
 case Help:if(dir||k==Enter){i=(i+(dir?dir:1)+int(size(help)))%int(size(help));s.start=now;}break;
 case Details:if(k==Enter)goBack(s,now);else if(dir){i=clamp(i+dir,0,5);s.start=now;}break;
 default:{
  int n=elements(s);
  if(k==Tab)goBack(s,now);
  else if(k==Enter||(h&&s.place.page==Preferences&&i<2))activate(s,now);
  else if(n&&(dir||k==PGUP||k==PGDN)){
   int d=k==PGUP?-4:k==PGDN?4:dir;
   s.oldIndex=i;i=(i+d+n*5)%n;s.menuTween=true;s.start=now;s.message[0]=0;
  }break;}
 }
}
#include "CalcViews.inc"
}
