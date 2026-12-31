struct Progress {
 uint32_t magic=0x3142524du;
 uint8_t marks[70]{},skin=0,music=1;
 uint32_t best[70]{},dailyDate=0,dailyBest=0,streak=0;
 uint8_t last=0;
 bool valid()const{
  if(magic!=0x3142524du||skin>=10||music>1||last>=70)return false;
  for(auto m:marks)if(m>7)return false;
  return true;
 }
};
struct Point {uint8_t x,y,depth;};
struct Trail {
 static constexpr unsigned Capacity=768;
 uint32_t magic=0x3148524du,time=0,spacing=8;
 uint16_t count=0,level=0;
 Point points[Capacity]{};
 bool valid(unsigned id)const{
  return magic==0x3148524du&&time&&spacing>=8&&spacing<=0x4000000&&level==id&&count>0&&count<=Capacity;
 }
 void start(int id){count=0;time=0;level=id;spacing=8;}
 void record(const World& w,unsigned t){
  if(t%spacing)return;
  if(count==Capacity){
   for(unsigned i=1;i<Capacity/2;i++)points[i]=points[2*i];
   count=Capacity/2;spacing*=2;
   if(t%spacing)return;
  }
  points[count++]={uint8_t(std::clamp(int(w.x+.5f),0,239)),uint8_t(std::clamp(int(w.y+.5f),0,134)),
   uint8_t((w.stage<<4)|(w.fall?128:0)|std::clamp(int(w.z+.5f),0,15))};
 }
 Point at(unsigned t,int stage)const{
  const Point invisible={255,255,0};
  if(!count||!spacing||t>time||t/spacing>=count)return invisible;
  unsigned i=t/spacing;
  Point a=points[i],b=points[std::min(i+1,unsigned(count-1))];
  if((a.depth>>4)!=stage)return invisible;
  if((b.depth>>4)!=stage||abs(int(a.x)-b.x)+abs(int(a.y)-b.y)>32)b=a;
  float mix=(t%spacing)/float(spacing);
  auto px=[&](int x,int y){return uint8_t(x+(y-x)*mix+.5f);};
  return {px(a.x,b.x),px(a.y,b.y),px(a.depth&15,b.depth&15)};
 }
};
namespace disk {
enum Action:uint8_t {ProfileIn,ProfileOut,TrailIn,TrailOut};
struct Message {Action cmd;uint8_t id;bool ok,found;};
template<typename T> struct Job:Message {T data;};
static std::atomic<Message*> mailbox{},done{};
static std::atomic<bool> writing{false},discard{false};

static std::atomic<uint8_t> receipt{0};
enum Reply:uint8_t {Stored=1,Recorded,Failed};
bool busy(){return mailbox.load()||writing.load();}
static void destroy(Message* p){
 if(!p)return;
 if(p->cmd<=ProfileOut)delete static_cast<Job<Progress>*>(p);
 else delete static_cast<Job<Trail>*>(p);
}
template<typename T> static bool submit(Action cmd,int id,const T& data){
 if(busy()||done.load()||receipt.load())return false;
 discard=false;
 auto q=new(std::nothrow) Job<T>;
 if(!q)return false;
 q->cmd=cmd;q->id=id;q->ok=q->found=false;
 if(cmd==ProfileOut||cmd==TrailOut)q->data=data;
 mailbox.store(q);
 return true;
}
template<typename T> static void transfer(Job<T>& j){
 const bool read=j.cmd==ProfileIn||j.cmd==TrailIn;
 char name[28];
 if(j.cmd<=ProfileOut)strcpy(name,"Marble/Progress");
 else snprintf(name,sizeof name,"Marble/Trial%02u",unsigned(j.id));
 if(read){
  size_t got=0;
  const int status=pfs::objectState(name);
  j.found=status>0;
  j.ok=status==0||(status>0&&pfs::load(name,&j.data,sizeof(T),got)&&got==sizeof(T));
 }else j.ok=pfs::store(name,&j.data,sizeof(T));
}
void service(){
 if(!mailbox.load())return;
 writing=true;
 auto p=mailbox.exchange(nullptr);
 if(p->cmd<=ProfileOut)transfer(*static_cast<Job<Progress>*>(p));
 else transfer(*static_cast<Job<Trail>*>(p));
 if(p->cmd==ProfileOut||p->cmd==TrailOut){
  const auto result=p->ok?(p->cmd==ProfileOut?Stored:Recorded):Failed;
  destroy(p);receipt.store(result);
 }else{
  done.store(p);
  if(discard.load())destroy(done.exchange(nullptr));
 }
 writing=false;
}
}
