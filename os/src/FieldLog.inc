namespace log98 {
constexpr unsigned allocated=2800;
static constexpr char liveName[]="0:/Pocket/Data/Files/SignalLab/Capture";
static constexpr char stageName[]="0:/Pocket/Data/Files/SignalLab/Writing";
static constexpr char oldName[]="0:/Pocket/Data/Files/SignalLab/Prior";

struct Row {
 uint32_t elapsed;
 int16_t accel[3],gyro[3],roll,pitch,yaw;
 int8_t band[13],rssi;
 uint8_t leg,step,flags,reserved;
};
struct Header {uint32_t magic,session,recordBytes,limit;};
static constexpr unsigned cap=12000,slots=52,chunk=12;
static_assert(sizeof(Header)==16&&sizeof(Row)==40);
static_assert(2*pfs::footprint(sizeof(Header)+sizeof(Row)*cap)<=1024*1024);
struct Journal {
 pfs::File file{};
 Row ring[slots]{};
 std::atomic<unsigned> head{0},tail{0};
 std::atomic<int> end{0};
 uint32_t origin=0,session=0,verified=0;
 bool opened=false,staged=false,checking=false,sampled=false;
};
static std::atomic<Journal*> owned{nullptr};
static Journal* writer=nullptr;
static std::atomic<bool> pending{false},running{false},refused{false};
static std::atomic<int> result{0};
static_assert(sizeof(Journal)+sizeof(owned)+sizeof(writer)+sizeof(pending)+
 sizeof(running)+sizeof(refused)+sizeof(result)<=allocated,"Field capture budget");
bool busy(){return pending.load()||running.load();}
int status(){return refused.load()?-1:result.load();}
void finish(bool commit){
 auto* j=writer;
 if(!j)return;
 writer=nullptr;
 if(commit&&!j->sampled)result=-1;
 const int stop=commit&&j->sampled?1:-1;
 j->end.store(stop);

 pending=true;
}
void start(uint32_t ms,uint32_t session){
 if(writer)finish(false);
 if(owned.load()){refused=true;return;}
 refused=false;
 auto* j=new(std::nothrow) Journal{};
 if(!j){result=-1;return;}
 j->origin=ms;j->session=session;
 result=1;writer=j;owned=j;pending=true;
}
static int16_t scale(float x,float factor){
 if(!std::isfinite(x))return INT16_MIN;
 return int16_t(lroundf(std::clamp(x*factor,-32767.f,32767.f)));
}
static void push(uint32_t ms,uint8_t leg,uint8_t step,int dbm,
                 const int8_t* bands,const sensors::Snapshot* motion){
 auto* j=writer;
 if(!j||result.load()!=1)return;
 const unsigned n=j->head.load(),used=n-j->tail.load();
 if(used>=slots||n>=cap){

  result=-1;finish(false);return;
 }
 auto& b=j->ring[n%slots];b={};
 b.elapsed=ms-j->origin;b.leg=leg;b.step=step;
 b.rssi=int8_t(std::clamp(dbm,-128,0));
 if(motion){
  auto& s=*motion;
  std::memcpy(b.band,bands,sizeof b.band);
  b.flags=s.available|(s.calibrated<<1)|(s.moving<<2)|(s.unreliable<<3);
  b.accel[0]=scale(s.ax,1024);b.accel[1]=scale(s.ay,1024);b.accel[2]=scale(s.az,1024);
  b.gyro[0]=scale(s.gx,16);b.gyro[1]=scale(s.gy,16);b.gyro[2]=scale(s.gz,16);
  b.roll=scale(s.roll,100);b.pitch=scale(s.pitch,100);
  b.yaw=scale(s.heading>180?s.heading-360:s.heading,100);j->sampled=true;
 }else b.flags=128;
 j->head=n+1;
 if(used+1>=chunk)pending=true;
}
void append(uint32_t ms,uint8_t leg,uint8_t step,int dbm,const int8_t* bands,
            const sensors::Snapshot& s){
 if(!bands){if(writer){result=-1;finish(false);}return;}
 push(ms,leg,step,dbm,bands,&s);
}
void mark(uint32_t ms,uint8_t leg){push(ms,leg,0,-128,nullptr,nullptr);}

static bool volume(){

 return pocketfiles::sd()&&storage::mounted()&&storage::sameCard();
}
static bool directory(const char* path){
 FILINFO info{};
 auto rc=pfs::info(path,&info);
 if(rc==FR_NO_FILE&&pfs::mkdir(path)==FR_OK)rc=pfs::info(path,&info);
 return rc==FR_OK&&(info.fattrib&AM_DIR)&&!(info.fattrib&(AM_RDO|AM_SYS|AM_HID))&&
        !strcasecmp(info.fname,strrchr(path,'/')+1);
}
static bool clearPath(const char* path){
 auto rc=pfs::remove(path);
 return rc==FR_OK||rc==FR_NO_FILE;
}
static bool writeAll(Journal& j,const void* p,unsigned len){
 UINT n=0;
 return pfs::write(&j.file,p,len,&n)==FR_OK&&n==len;
}
static bool beginFile(Journal& j){
 if(!volume()||!directory("0:/Pocket")||!directory("0:/Pocket/Data")||
    !directory("0:/Pocket/Data/Files")||!directory("0:/Pocket/Data/Files/SignalLab"))return false;

 FILINFO fi{};
 const auto current=pfs::info(liveName,&fi);
 if(current==FR_NO_FILE){
  auto prior=pfs::info(oldName,&fi);
  if(prior==FR_OK){if(pfs::move(oldName,liveName)!=FR_OK)return false;}
  else if(prior!=FR_NO_FILE)return false;
 }else if(current!=FR_OK||!clearPath(oldName))return false;
 if(!clearPath(stageName)||pfs::open(&j.file,stageName,FA_WRITE|FA_CREATE_NEW)!=FR_OK)return false;
 j.opened=j.staged=true;
 const Header h{0x31524c53,j.session,sizeof(Row),cap};
 return writeAll(j,&h,sizeof h);
}
static bool publish(Journal& j){
 if(pfs::close(&j.file)!=FR_OK||!volume())return false;
 FILINFO fi{};
 const auto prior=pfs::info(liveName,&fi);
 if(prior==FR_OK){if(pfs::move(liveName,oldName)!=FR_OK)return false;}
 else if(prior!=FR_NO_FILE)return false;
 if(pfs::move(stageName,liveName)!=FR_OK){
  if(prior==FR_OK)pfs::move(oldName,liveName);
  return false;
 }
 j.staged=false;
 return prior!=FR_OK||clearPath(oldName);
}
static bool advance(Journal& j,int end){
 if(!j.opened&&!beginFile(j))return false;
 const unsigned read=j.tail.load(),n=j.head.load(),left=n-read;
 if(left){
  if(!volume())return false;
  const unsigned count=std::min(std::min(left,chunk),slots-read%slots);
  if(!writeAll(j,j.ring+read%slots,count*sizeof(Row)))return false;
  j.tail=read+count;
  if(end||left-count>=chunk)pending=true;
  return true;
 }
 if(!end)return true;

 const unsigned bytes=sizeof(Header)+n*sizeof(Row);
 if(!j.checking){
  if(pfs::close(&j.file)!=FR_OK||!volume()||
     pfs::open(&j.file,stageName,FA_READ)!=FR_OK||pfs::size(&j.file)!=bytes)return false;
  j.checking=true;
 }
 const unsigned want=std::min(2048u,bytes-j.verified);
 UINT got=0;
 if(pfs::read(&j.file,j.ring,want,&got)!=FR_OK||got!=want)return false;
 if(!j.verified){
  Header h{};std::memcpy(&h,j.ring,sizeof h);
  if(h.magic!=0x31524c53||h.session!=j.session||h.recordBytes!=sizeof(Row)||h.limit!=cap)return false;
 }
 j.verified+=got;
 if(j.verified<bytes){pending=true;return true;}
 return publish(j);
}
void service(){
 if(!pending.load())return;
 running=true;pending=false;
 auto* j=owned.load();
 if(j){
  const int end=j->end.load();
  bool ok=result.load()==1&&end>=0;
  if(ok&&!advance(*j,end)){result=-1;ok=false;}
  if(!ok){
   if(j->file.active)pfs::close(&j->file);
   if(j->staged&&volume()){clearPath(stageName);j->staged=false;}
  }
  if(end&&(!ok||!j->staged)){
   const int code=ok?2:result.load()<0?-1:0;

   auto q=reinterpret_cast<volatile uint8_t*>(j->ring);
   for(unsigned i=0;i<sizeof j->ring;i++)q[i]=0;
   delete j;result=code;owned=nullptr;
  }
 }
 running=false;
}
}
