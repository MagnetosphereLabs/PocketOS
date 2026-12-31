namespace disk98 {

static bool cleanName(char (&label)[17]){
 for(unsigned i=0;i<sizeof label;++i){
  if(!label[i]){std::memset(label+i,0,sizeof label-i);return true;}
  if(label[i]<32||label[i]>126)return false;
 }
 return false;
}

static uint32_t tag911(const Request& r){
 uint32_t hash=2166136261u^uint32_t(r.generation+1);
 auto add=[&](const void* src,size_t len){
  auto p=static_cast<const uint8_t*>(src);
  while(len--)hash=(hash^*p++)*16777619u;
 };
 add(&r.data,sizeof r.data);
 if(r.hasAtlas)add(&r.atlas,sizeof r.atlas);
 return hash?hash:1;
}
struct Header {
 uint32_t magic=0x38394c53u,revision=0;
 uint16_t version=2,slot=0,mapBytes=sizeof(Map),atlasBytes=sizeof(Atlas);
};
static_assert(sizeof(Header)==16&&sizeof(Map)==1012,"Room disk layout");
constexpr unsigned oldBytes=sizeof(Header)+sizeof(Map)+sizeof(Atlas);
constexpr unsigned recordBytes=oldBytes+sizeof(Request::areaName);

static bool card(){
 return pocketfiles::sd()&&storage::mounted()&&storage::sameCard();
}
static bool parents(){
 FILINFO info{};
 for(const char* dir:{"0:/Pocket","0:/Pocket/Data","0:/Pocket/Data/Files"}){
  auto rc=pfs::info(dir,&info);
  if(rc==FR_NO_FILE&&pfs::mkdir(dir)==FR_OK)rc=pfs::info(dir,&info);
  if(rc!=FR_OK||!(info.fattrib&AM_DIR)||(info.fattrib&(AM_RDO|AM_SYS|AM_HID))||
     strcasecmp(info.fname,strrchr(dir,'/')+1))return false;
 }
 return true;
}
static bool get(pfs::File& f,void* data,unsigned n){
 UINT got=0;
 return pfs::read(&f,data,n,&got)==FR_OK&&got==n;
}
static bool put(pfs::File& f,const void* data,unsigned n){
 UINT sent=0;
 return pfs::write(&f,data,n,&sent)==FR_OK&&sent==n;
}

static bool verify(pfs::File& f,const void* expected,unsigned n){
 const auto* src=static_cast<const uint8_t*>(expected);
 uint8_t scratch[128];
 bool ok=true;
 for(unsigned i=0;ok&&i<n;i+=sizeof scratch){
  unsigned bytes=std::min<unsigned>(sizeof scratch,n-i);
  ok=get(f,scratch,bytes)&&(!src||!std::memcmp(scratch,src+i,bytes));
 }
 auto* p=static_cast<volatile uint8_t*>(scratch);
 for(unsigned i=0;i<sizeof scratch;++i)p[i]=0;
 return ok;
}
enum class Action {Inspect,Load,Check,Compare};

static int readRecord(pfs::File& f,const char* path,Request& r,Action action,uint32_t& rev){
 auto rc=pfs::open(&f,path,FA_READ);
 if(rc==FR_NO_FILE||rc==FR_NO_PATH)return 0;
 if(rc!=FR_OK)return -1;
 Header h;
 bool ok=get(f,&h,sizeof h)&&h.magic==0x38394c53u&&
   ((h.version==1&&pfs::size(&f)==oldBytes)||(h.version==2&&pfs::size(&f)==recordBytes))&&
   h.slot==r.slot&&h.revision&&
   h.mapBytes==sizeof(Map)&&h.atlasBytes==sizeof(Atlas);
 if(ok&&action!=Action::Inspect){
  ok=h.revision==rev;
  if(ok&&action==Action::Load){
   std::memset(r.areaName,0,sizeof r.areaName);
   ok=get(f,&r.data,sizeof r.data)&&get(f,&r.atlas,sizeof r.atlas)&&
      (h.version==1||(get(f,r.areaName,sizeof r.areaName)&&cleanName(r.areaName)))&&
      r.data.valid()&&r.atlas.valid(r.data);
  }
  else if(ok){
   bool compare=action==Action::Compare;
   ok=verify(f,compare?&r.data:nullptr,sizeof r.data)&&
      verify(f,compare?&r.atlas:nullptr,sizeof r.atlas)&&
      (h.version==1 ? !compare : verify(f,compare?r.areaName:nullptr,sizeof r.areaName));
  }
 }
 if(pfs::close(&f)!=FR_OK||!ok)return -1;
 rev=h.revision;return 1;
}
static void cardPath911(char (&path)[48],int slot,int generation){
 snprintf(path,sizeof path,"0:/Pocket/Data/Files/SignalLab98/Room%c%c",'1'+slot,"ABT"[generation]);
}
static int cardRecord(pfs::File& f,Request& r){
 if(r.write&&!parents())return -1;
 char paths[3][48];
 for(int i=0;i<3;i++)cardPath911(paths[i],r.slot,i);
 uint32_t rev[2]{};
 int state[2];
 for(int i=0;i<2;i++)state[i]=readRecord(f,paths[i],r,Action::Inspect,rev[i]);
 const int current=rev[1]>=rev[0],other=1-current;
 if(!r.write){
  if(!state[0]&&!state[1])return 0;
  for(int i:{current,other})
   if(state[i]==1&&readRecord(f,paths[i],r,Action::Load,rev[i])==1){r.generation=i;return 1;}
  return -1;
 }

 if(state[0]<0||state[1]<0||rev[current]==UINT32_MAX)return -1;
 if(state[current]&&readRecord(f,paths[current],r,Action::Check,rev[current])!=1)return -1;
 const char* stage=paths[2];
 auto rc=pfs::remove(stage);
 if(rc!=FR_OK&&rc!=FR_NO_FILE)return -1;
 if(pfs::open(&f,stage,FA_WRITE|FA_CREATE_NEW)!=FR_OK)return -1;
 Header h;h.slot=uint16_t(r.slot);h.revision=rev[current]+1;
 bool ok=put(f,&h,sizeof h)&&put(f,&r.data,sizeof r.data)&&put(f,&r.atlas,sizeof r.atlas)&&
         put(f,r.areaName,sizeof r.areaName);
 ok=pfs::close(&f)==FR_OK&&ok;

 if(ok)ok=readRecord(f,stage,r,Action::Compare,h.revision)==1;
 if(!card())return -1;
 if(ok&&state[other])ok=pfs::remove(paths[other])==FR_OK;
 if(ok&&pfs::move(stage,paths[other])==FR_OK)return 1;
 pfs::remove(stage);return -1;
}

static int one(Request& r,bool sd){
 r.hasAtlas=false;r.generation=-1;
 if(!r.write)std::memset(r.areaName,0,sizeof r.areaName);
 if(sd){
  if(!pocketfiles::sd())return -1;
  auto* f=new(std::nothrow) pfs::File{};
  if(!f)return -1;
  int status=cardRecord(*f,r);
  delete f;
  if(status){r.hasAtlas=status==1;return status;}
 }

 if(r.write||r.automatic)return 0;
 char path[24];snprintf(path,sizeof path,"SignalLab/Room%c",'1'+r.slot);
 int state=pfs::objectState(path);
 if(state!=1)return state;
 size_t n=0;
 return pfs::load(path,&r.data,sizeof r.data,n)&&n==sizeof r.data&&r.data.valid()?1:-1;
}

static bool erase911(Request& r,bool sd){
 if(r.automatic||r.write||r.listing||r.slot<0||r.slot>=4||!pocketfiles::ready())return false;
 const char flash=pocketfiles::drive()[0];
 auto stable=[&]{return pocketfiles::ready()&&pocketfiles::drive()[0]==flash&&
                       sd==pocketfiles::sd()&&(!sd||card());};
 if(!stable()||one(r,sd)!=1||r.listedTag[r.slot]!=tag911(r)||
    std::memcmp(r.names[r.slot],r.areaName,sizeof r.areaName)||!stable())return false;

 char legacy[2][48]{};
 for(int i=0;i<2;i++){
  auto& name=legacy[i];
  snprintf(name,sizeof name,"%c:/Pocket/Data/Files/%c/SignalLab/Room%c",flash,"BA"[i],'1'+r.slot);
  auto rc=pfs::locate(name);
  if(rc==FR_NO_FILE){name[0]=0;continue;}
  if(rc!=FR_OK)return false;
  if(sd&&name[0]==flash){
   name[0]='0';
   if(pfs::locate(name)!=FR_NO_FILE)return false;
   name[0]=flash;
  }
 }
 char path[48];
 auto retire=[&](const char* file,bool required){
  if(!stable())return false;
  auto rc=pfs::remove(file);
  return rc==FR_OK||(!required&&(rc==FR_NO_PATH||rc==FR_NO_FILE));
 };
 if(sd){
  cardPath911(path,r.slot,2);
  if(!retire(path,false))return false;
 }
 for(auto& name:legacy)if(name[0]){
  if(!retire(name,true))return false;
  if(name[0]==flash)pocketfiles::refresh();
 }
 if(r.generation>=0){
  if(!sd)return false;
  cardPath911(path,r.slot,1-r.generation);
  if(!retire(path,false))return false;
  cardPath911(path,r.slot,r.generation);
  if(!retire(path,true))return false;
 }
 return stable()&&one(r,sd)==0&&stable();
}
static bool transfer(Request& r){
 const bool sd=pocketfiles::sd();
 if(r.erasing)return erase911(r,sd);
 if(!r.listing){
  if(r.slot<0||r.slot>4||r.automatic!=(r.slot==4)||(r.write&&!cleanName(r.areaName)))return false;
  if(sd&&!card())return false;
  return one(r,sd)==1&&(r.write||(sd==pocketfiles::sd()&&(!sd||card())));
 }
 if(r.write||r.automatic)return false;

 const int slot=r.slot;
 r.occupied=r.unreadable=0;
 std::memset(r.names,0,sizeof r.names);

 bool stable=!sd||card();
 for(int i=0;stable&&i<4;i++){
  r.slot=i;
  const int state=one(r,sd);
  if(state)r.occupied|=1u<<i;
  if(state<0)r.unreadable|=1u<<i;
  if(state>0){
   std::memcpy(r.names[i],r.areaName,sizeof r.areaName);
   r.listedTag[i]=tag911(r);
  }
  stable=sd==pocketfiles::sd();
 }
 if(!stable||(sd&&!card())){
  std::memset(r.names,0,sizeof r.names);
  r.occupied=r.unreadable=15;
 }
 r.slot=slot;r.hasAtlas=false;
 std::memset(r.areaName,0,sizeof r.areaName);
 return r.unreadable!=15;
}
}
