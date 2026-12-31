#include "Virtual.h"
#include "MusicLibrary.h"
#include "USBRoom.h"
#include "Native.h"
#include <algorithm>
#include <atomic>
#include <mbedtls/gcm.h>
#include "Storage.h"
#include "SharedJobs.h"
#include "PocketScheduler.h"
#include "Files.h"
#include "FilePolicy.h"
#include "Arcade.h"
#include <stdio.h>
#include <ctype.h>
#include <string.h>
#include <stdlib.h>
#include <errno.h>
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>
#include <inttypes.h>
#include <new>
#include <strings.h>

#include "USBDrive.h"
#include <Arduino.h>
#include <esp_timer.h>
#include <esp_heap_caps.h>
#include <esp_system.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/queue.h>

#ifndef POCKET_MOUNT
#define POCKET_MOUNT "/sd"
#endif
#define VM_ROOT POCKET_MOUNT "/Pocket"
#define VM_STORE VM_ROOT "/Swap"

#include "PageSeal.inc"
namespace PocketVM {
namespace {
constexpr uint32_t Page = 4096, Segments = 512, PagesPerSegment = 4096;
constexpr uint64_t Limit = uint64_t(Page) * PagesPerSegment * Segments;
constexpr int MaxApps = 8, MaxFrames = 12;
constexpr unsigned MaxCode=80, TextPool=288;
static_assert(Limit == 8589934592ULL, "8 GiB logical space");

static constexpr uint32_t RecordBytes=Page+sizeof(pageseal::Tag);
struct Stats { uint32_t faults=0, writes=0, hits=0; };

struct Segment { uint32_t owner; uint16_t pages; uint16_t spare; };
struct Frame {
  uint8_t* bytes=nullptr;
  uint32_t tag=0;
  uint16_t owner=0;
  bool recent=false, dirty=false;
};
struct PageStore {
  Segment seg[Segments]={};
  Frame cache[MaxFrames];
  Stats stats;
  uint32_t committedPages=0;
  std::atomic<unsigned> skipped{0},recoveries{0};
  uint8_t frames=0, hand=0;
  bool grow=true,cleaning=false;
  uint32_t session=0;
  FILE *fp=nullptr;
  int16_t fileNo=-1,mapNo=-1;
  uint16_t map[256]={};

  int16_t repairFile=-1,repairSector=-1;
  bool sd=false,broken=false,detached=false,relocating=false;
  const char *error=nullptr;
  static constexpr uint32_t Header=512, Data=Header+PagesPerSegment*2;
  static constexpr uint32_t Reserved=UINT32_MAX;
  bool ioFailure() {
    error="Retrying microSD";
    broken=true;
    return false;
  }
  bool closeFile() {
    mapNo=fileNo=-1;
    FILE* old=fp;
    fp=nullptr;
    return !old || fclose(old)==0 || ioFailure();
  }
  void forgetClean() {
    for(unsigned i=0;i<frames;i++)if(!cache[i].dirty)cache[i].owner=0;
  }

  bool cardReady(bool retry=false) {
    if(!sd||(!retry&&(detached||broken)))return false;
    bool same=true;
    same=retry?storage::recoverCard():storage::sameCard();
    if(!same){detached=true;error="Check microSD card";return false;}
    if(detached||broken) {
      if(!closeFile())return false;
      forgetClean();
      broken=detached=false;
      if(repairFile>=0){
        if(!openSegment(repairFile,false)||!writeMap(repairSector))return ioFailure();
        repairFile=-1;
      }
      error=nullptr;
    }
    return true;
  }

  static constexpr char localError[]="Check swap file";
  bool invalidPage() {
    error=localError;
    if(fp&&cardReady())closeFile();
    forgetClean();
    return false;
  }
  static int attributes(const char* path,struct stat& st) {
    return stat(path,&st);
  }
  static bool directory(const char* path) {
    struct stat st;
    if(attributes(path,st)==0)return S_ISDIR(st.st_mode);
    return errno==ENOENT && (mkdir(path,0755)==0 ||
        (errno==EEXIST&&attributes(path,st)==0&&S_ISDIR(st.st_mode)));
  }
  static uint32_t ownerKey(uint16_t owner,uint32_t page) {
    return uint32_t(owner*Segments+page/PagesPerSegment);
  }
  bool openSegment(int n,bool fresh) {
    if (broken || detached || !sd) return false;
    if (!fresh && fileNo==n && fp) return true;
    if (!closeFile()) return false;
    char path[120];
    snprintf(path,sizeof(path),VM_STORE "/VM%03d.PGS",n);
    uint32_t block[Header/4]={0};
    const uint32_t id1=0x504F434B, id2=0x56503141;
    struct stat st;
    if(attributes(path,st)==0){

      if(!S_ISREG(st.st_mode)||st.st_size<Data)return fresh?false:invalidPage();
      fp=fopen(path,"r+b");
      if(!fp){
        if(fresh&&(errno==EACCES||errno==EISDIR))return false;
        return ioFailure();
      }
      const bool full=fread(block,1,Header,fp)==Header;
      if(!full&&ferror(fp))return ioFailure();
      bool valid=full&&block[0]==id1&&block[1]==id2&&block[2]==unsigned(n)
          &&block[4]>=Segments&&block[4]<Segments*65536u;
      for(unsigned i=5;valid&&i<Header/4;i++)valid=block[i]==0;
      if(!valid||(!fresh&&(block[3]!=session||block[4]!=seg[n].owner))){
        if(!fresh)return invalidPage();
        closeFile();return false;
      }

      if(fresh&&fseek(fp,0,SEEK_SET))return ioFailure();
    }else if(errno==ENOENT){
      if(!fresh)return invalidPage();

      fp=fopen(path,"w+bx");
      if(!fp)return errno==EEXIST?false:ioFailure();
    }else return ioFailure();
    fileNo=n;
    if(fresh){
      block[0]=id1;block[1]=id2;block[2]=n;
      block[3]=session;block[4]=seg[n].owner;
      if(fwrite(block,1,Header,fp)!=Header)return ioFailure();
      for(unsigned i=0;i<16;++i)
        if(!writeMap(i,true))return ioFailure();
      if(fflush(fp))return ioFailure();
    }
    return true;
  }
  int segment(uint16_t owner,uint32_t page,bool create) {
    uint32_t id=ownerKey(owner,page);
    for(unsigned i=0;i<Segments;++i)if(seg[i].owner==id)return int(i);
    if(!create||broken||detached||!sd)return -1;
    if(!directory(VM_ROOT)||!directory(VM_STORE)){ioFailure();return -1;}

    unsigned probes=0;
    for(unsigned n=0;n<Segments&&probes<4;n++){
      if(seg[n].owner)continue;
      ++probes;
      seg[n]={id,0,0};
      if(openSegment(n,true))return int(n);
      seg[n]={};
      if(broken||detached)return -1;
      seg[n].owner=Reserved;
      ++skipped;relocating=true;
    }
    error=probes==4?"Finding swap space":"Workspace full";
    return -1;
  }
  bool getMap(int n,uint32_t page) {
    if (!openSegment(n,false)) return false;
    int sector=int((page%PagesPerSegment)/256);
    if(sector==mapNo) return true;
    if (fseek(fp,long(Header+sector*512),SEEK_SET)!=0 ||
        fread(map,1,sizeof(map),fp)!=sizeof(map)) return ioFailure();
    if(!pageseal::mapSeal(false,map,session,seg[n].owner,sector))return invalidPage();
    mapNo=sector;
    return true;
  }
  bool writeMap(int sector,bool blank=false) {
    uint16_t encoded[256]{};
    if(!blank)memcpy(encoded,map,sizeof encoded);
    if(!pageseal::mapSeal(true,encoded,session,seg[fileNo].owner,sector))return false;
    if(blank)return fwrite(encoded,1,sizeof encoded,fp)==sizeof encoded;
    long at=long(Header+sector*512);
    return !fseek(fp,at,SEEK_SET)&&fwrite(encoded,1,sizeof encoded,fp)==sizeof encoded&&
           !fflush(fp)&&!fseek(fp,at,SEEK_SET)&&
           fread(pageseal::scratch,1,sizeof encoded,fp)==sizeof encoded&&
           !memcmp(encoded,pageseal::scratch,sizeof encoded);
  }
  bool save(Frame& f) {
    if(!f.dirty) return true;
    if(!cardReady())return false;
    int n=segment(f.owner,f.tag,true);
    if(n<0 || !getMap(n,f.tag)) return false;
    uint16_t& slot=map[f.tag%256];
    const bool append=slot==0;
    if(slot>unsigned(seg[n].pages)+1||(slot&&slot-1==seg[n].spare) ||
       (append&&seg[n].pages==PagesPerSegment))return invalidPage();

    const unsigned index=seg[n].spare;
    if(index>seg[n].pages||!pageseal::writeChecked(fp,long(Data+index*RecordBytes),
          f.bytes,session,f.owner,f.tag))return ioFailure();
    const uint16_t previous=slot;
    slot=uint16_t(index+1);
    bool published=writeMap(mapNo);
    if(!published||!cardReady()){
      slot=previous;
      repairFile=n;repairSector=mapNo;
      return ioFailure();
    }

    if(append){seg[n].spare=++seg[n].pages;++committedPages;}
    else seg[n].spare=uint16_t(previous-1);
    ++stats.writes;
    if(relocating){++recoveries;relocating=false;}
    error=nullptr;f.dirty=false;
    return true;
  }
  bool restore(Frame& f,uint16_t owner,uint32_t page) {
    int n=segment(owner,page,false);
    if(n<0) {memset(f.bytes,0,Page);return true;}
    if(!cardReady())return false;
    if(!getMap(n,page)) return false;
    unsigned slot=map[page%256];
    if(slot>unsigned(seg[n].pages)+1||(slot&&slot-1==seg[n].spare))return invalidPage();
    if(!slot) {memset(f.bytes,0,Page);return true;}
    if(!pageseal::read(fp,long(Data+(slot-1)*RecordBytes),f.bytes,session,owner,page))
      return ferror(fp)?ioFailure():invalidPage();
    return true;
  }
  bool reclaimOne(bool write) {
    if(frames<=1)return false;
    for(unsigned pass=0;pass<(write?2:1);++pass)for(unsigned i=0;i<frames;i++){
      if(cache[i].dirty&&(!pass||!save(cache[i])))continue;
      free(cache[i].bytes);cache[i]=cache[--frames];cache[frames]={};hand=0;return true;
    }
    return false;
  }
  void trimClean(){
    while(frames>2&&reclaimOne(false)){}
    grow=true;
  }
  unsigned frameLimit() const {
    unsigned cap=MaxFrames;
#ifdef POCKET_NATIVE_PAGING
    if(native04::driverPending())return 1;
    cap=std::min(cap,native04::cacheLimit());
#endif
    return std::max(1u,cap);
  }
  static unsigned spareFrames(){
    constexpr size_t reserve=48*1024+128;
    const size_t available=heap_caps_get_free_size(MALLOC_CAP_8BIT|MALLOC_CAP_INTERNAL);
    return available>reserve?(available-reserve)/Page:0;
  }
  bool addFrame(){
    const unsigned cap=frameLimit();
    if(frames>=cap||(frames&&!spareFrames()))return false;
    void *buf=heap_caps_malloc(Page,MALLOC_CAP_8BIT|MALLOC_CAP_INTERNAL);
    if(!buf){grow=false;return false;}
    cache[frames++].bytes=(uint8_t*)buf;
    grow=frames<cap;
    return true;
  }

  bool ensureFrames(){
    if(frames||addFrame())return true;
    error="Workspace unavailable";return false;
  }
  Frame *acquire(uint16_t owner,uint32_t page) {
    if(!frames&&!ensureFrames()) return nullptr;
    int pick=-1;
    for(unsigned i=0;i<frames;++i) {
      Frame& f=cache[i];
      if(f.owner==owner && f.tag==page) {f.recent=true;++stats.hits;return &f;}
      if(!f.owner)pick=i;
    }
    ++stats.faults;

    if(pick<0&&grow&&addFrame())pick=frames-1;
    if(pick>=0)hand=(pick+1)%frames;
    else{

      int dirty=-1;
      for(unsigned i=0;i<2*frames;++i) {
        unsigned at=hand;
        hand=(hand+1)%frames;
        Frame& f=cache[at];
        if(f.recent) {f.recent=false;continue;}
        if(!f.dirty) {pick=int(at);break;}
        if(dirty<0) dirty=int(at);
      }
      if(pick<0) pick=dirty;
    }
    if(pick<0) {error="No cache frame";return nullptr;}
    Frame& f=cache[pick];
    if(!save(f)) return nullptr;
    f.owner=0;
    if(!restore(f,owner,page)) return nullptr;
    f.owner=owner; f.recent=true; f.tag=page;
    return &f;
  }
  bool word(uint16_t owner,uint64_t offset,uint64_t& value,bool write) {
    if(!owner || owner>MaxApps || offset>Limit-4 || (offset&3)) {
      error="Invalid memory address";return false;
    }
    Frame *f=acquire(owner,uint32_t(offset/Page));
    if(!f) return false;
    uint8_t *p=f->bytes+(offset%Page);
    uint32_t old;
    memcpy(&old,p,4);
    if(!write) value=old;
    else if(uint32_t(value)!=old) {
      uint32_t next=uint32_t(value);
      memcpy(p,&next,4);
      f->dirty=true;
    }
    return true;
  }

  void cleanOne() {
    if(!frames || !sd || broken) return;
    unsigned clean=0;
    for (unsigned i=0;i<frames;i++) clean+=!cache[i].dirty;
    if(!cleaning&&clean>frames/4)return;

    const unsigned cap=grow?frameLimit():frames;
    const unsigned spare=cap>frames?std::min(cap-frames,spareFrames()):0;
    const unsigned capacity=frames+spare;
    clean+=spare;
    if(clean<=capacity/4) cleaning=true;
    if(clean>=(capacity+1)/2) cleaning=false;
    if(!cleaning) return;
    for(unsigned i=0;i<2*frames;i++) {
      Frame& f=cache[(hand+i)%frames];
      if(!f.dirty) continue;
      if(f.recent) {f.recent=false;continue;}
      save(f);return;
    }
  }
  void release(uint16_t owner) {
    for(unsigned i=0;i<frames;i++) if(cache[i].owner==owner) {
      cache[i].owner=0;cache[i].dirty=false;
    }
    for(unsigned n=0;n<Segments;n++) if(seg[n].owner/Segments==owner) {
      if(fileNo==int(n)&&cardReady())closeFile();
      if(repairFile==int(n))repairFile=-1;
      committedPages-=seg[n].pages;
      seg[n]={};
    }
  }
  uint32_t used() const {return committedPages*(Page/1024);}
};
PageStore store;

enum class Op:uint8_t {
  Set, Add, Sub, Mul, Div, Mod, Load, Save, Move,
  Inc, Dec, Time, Random, Text, Num, Watch, Wait, Jump, Zero, Nonzero,
  Button, Poll, Input, Stop, Clear
};
struct Ins {
  Op op;
  uint8_t x,y,hi;
  uint32_t imm;
};
static_assert(sizeof(Ins)==8,"fixed instruction footprint");

struct Program {
  Ins code[MaxCode];
  char text[TextPool];
  unsigned num=0, chars=0;
  char title[24]={};
  bool literal(Ins& op,const char *s) {
    size_t n=strlen(s)+1;
    if(n>40 || n>TextPool-chars) return false;
    memcpy(text+chars,s,n);op.imm=chars;
    chars+=n;return true;
  }
};
struct Process {
  Program *program=nullptr;
  uint64_t reg[8]={};
  uint32_t wake=0;
  uint16_t pc=0;
  uint8_t retries=0;
  static_assert(MaxCode<UINT16_MAX);
  char lines[5][40]={};
  char pending=0;
  bool stopped=false,sleeping=false,waiting=false;
  const char *state="Ready";
  void stop(const char *reason) {state=reason;stopped=true;}
  void rewind() {
    Program *p=program;
    *this=Process{};
    program=p;
  }
};
struct Label {char name[16];uint8_t at;};
char *space(char *p) {while(*p==' '||*p=='\t') ++p;return p;}
char *token(char *&p) {
  p=space(p);
  char *start=p;
  while(*p && *p!=' ' && *p!='\t') ++p;
  if(*p) *p++=0;
  return start;
}
bool regArg(char*& p,uint8_t& dest) {
  char *s=token(p);
  if(s[0]<'a' || s[0]>'h' || s[1]) return false;
  dest=uint8_t(*s-'a');return true;
}
bool rowArg(char*& p,uint8_t& dest) {
  char *s=token(p);
  if(s[0]<'0' || s[0]>'4' || s[1]) return false;
  dest=uint8_t(*s-'0');return true;
}
bool numArg(char*& p,Ins& i,uint64_t limit) {
  char *s=token(p); char *end=nullptr;
  if(!*s||*s=='-') return false;
  errno=0;
  uint64_t val=strtoull(s,&end,0);
  if(*end||errno||val>limit) return false;
  i.imm=uint32_t(val);i.hi=uint8_t(val>>32);
  return true;
}
bool compile(Program& p,char *src) {
  Label labels[24];
  unsigned nlabels=0;
  char* refs[MaxCode]={};
  char *next=src;
  while(*next) {
    char *line=next;
    while(*next && *next!='\r' && *next!='\n') {
      if(*next!='\t' && (*next<32 || *next>126)) return false;
      ++next;
    }
    if(*next) *next++=0;
    char* s=space(line);
    if(!*s||*s=='#') continue;
    char* cmd=token(s);
    if(!p.title[0]) {
      s=space(s);
      if(strcmp(cmd,"pocket")||!*s||strlen(s)>=sizeof(p.title)) return false;
      strcpy(p.title,s);continue;
    }
    if(*cmd==':') {
      if(nlabels>=24 || !cmd[1] || strlen(cmd+1)>=16 || *space(s)) return false;
      for(unsigned j=0;j<nlabels;++j) if(!strcmp(labels[j].name,cmd+1)) return false;
      strcpy(labels[nlabels].name,cmd+1);
      labels[nlabels++].at=p.num;
      continue;
    }
    if(p.num>=MaxCode) return false;
    Ins i={};
    static const struct {const char *name;Op op;const char *format;} ops[]={
       {"set",Op::Set,"xi"},{"add",Op::Add,"xy"},{"sub",Op::Sub,"xy"},
       {"mul",Op::Mul,"xy"},{"div",Op::Div,"xy"},{"mod",Op::Mod,"xy"},
       {"load",Op::Load,"xy"},{"save",Op::Save,"xy"},{"move",Op::Move,"xy"},
       {"inc",Op::Inc,"x"},{"dec",Op::Dec,"x"},{"time",Op::Time,"x"},
       {"random",Op::Random,"x"},{"text",Op::Text,"rt"},{"num",Op::Num,"ryt"},
       {"watch",Op::Watch,"ry"},{"wait",Op::Wait,"w"},{"jump",Op::Jump,"l"},
       {"zero",Op::Zero,"xl"},{"nonzero",Op::Nonzero,"xl"},
       {"button",Op::Button,"kl"},{"poll",Op::Poll,""},{"input",Op::Input,""},
       {"stop",Op::Stop,""},{"clear",Op::Clear,""}
    };
    const char *fmt=nullptr;
    for(const auto &o:ops) if(!strcmp(cmd,o.name)) {i.op=o.op;fmt=o.format;break;}
    if(!fmt) return false;
    while(*fmt) {
      switch(*fmt++) {
        case 'x': if(!regArg(s,i.x)) return false;break;
        case 'y': if(!regArg(s,i.y)) return false;break;
        case 'r': if(!rowArg(s,i.x)) return false;break;
        case 'i': if(!numArg(s,i,Limit)) return false;break;
        case 'w': if(!numArg(s,i,3600000)) return false;break;
        case 'k': {char* k=token(s);if(!*k||k[1])return false;i.x=*k;break;}
        case 't': s=space(s);if(!p.literal(i,s))return false;s+=strlen(s);break;
        case 'l': refs[p.num]=token(s);break;
      }
    }
    if(*space(s)) return false;
    p.code[p.num++]=i;
  }
  for(unsigned j=0;j<p.num;++j) if(refs[j]) {
    unsigned k=0;
    while(k<nlabels && strcmp(labels[k].name,refs[j]))++k;
    if(k==nlabels || labels[k].at>=p.num) return false;
    p.code[j].imm=labels[k].at;
  }
  return p.num>0 && p.title[0];
}

uint32_t nowMs(){return millis();}
uint32_t random32(){return esp_random();}

void run(Process& task,uint8_t id) {
  if(task.stopped) return;
  const uint32_t start=nowMs();
  if(task.sleeping && int32_t(start-task.wake)<0) return;
  task.sleeping=false;
  task.state="Running";
  Program& p=*task.program;
  auto &r=task.reg;

  for(unsigned budget=0;budget<160;budget++) {
    if(budget && nowMs()!=start) return;
    if(task.pc>=p.num) {task.stop("Finished");return;}
    const Ins& i=p.code[task.pc++];
    uint8_t x=i.x,y=i.y;
    switch(i.op) {
      case Op::Set:r[x]=(uint64_t(i.hi)<<32)|i.imm; break;
      case Op::Add:r[x]+=r[y];break;
      case Op::Sub:r[x]-=r[y];break;
      case Op::Mul:r[x]*=r[y];break;
      case Op::Div: if(!r[y]) {task.stop("Division by zero");return;} r[x]/=r[y];break;
      case Op::Mod: if(!r[y]) {task.stop("Division by zero");return;} r[x]%=r[y];break;
      case Op::Move:r[x]=r[y];break;
      case Op::Inc:++r[x];break;
      case Op::Dec:if(r[x]) --r[x];break;
      case Op::Load:
      case Op::Save:
        if(!store.word(id,r[y],r[x],i.op==Op::Save)) {

          if((store.broken||store.detached)&&task.retries<8){
            --task.pc;
            task.state="Retrying microSD";
            task.wake=start+(100u<<std::min(3u,unsigned(task.retries++)));
            task.sleeping=true;
          }else task.stop(store.error?store.error:"Page error");
          return;
        }
        task.retries=0;
        break;
      case Op::Time:r[x]=start;break;
      case Op::Random:r[x]=random32();break;
      case Op::Text:snprintf(task.lines[x],40,"%s",p.text+i.imm);break;
      case Op::Num: {
        auto prefix=p.text+i.imm;
        snprintf(task.lines[x],40,"%s%s%" PRIu64,prefix,*prefix?" ":"",r[y]);break;
      }
      case Op::Watch: {
        uint32_t tenths=uint32_t(r[y])/100;
        snprintf(task.lines[x],40,"%02u:%02u.%u",unsigned(tenths/600),
                 unsigned((tenths/10)%60),unsigned(tenths%10));
        break;
      }
      case Op::Wait:task.wake=start+i.imm;task.sleeping=true;return;
      case Op::Jump:task.pc=i.imm;break;
      case Op::Zero:if(!r[x]) task.pc=i.imm;break;
      case Op::Nonzero:if(r[x]) task.pc=i.imm;break;
      case Op::Button:if(uint8_t(r[7])==x) task.pc=i.imm;break;
      case Op::Poll:
      case Op::Input:
        if(!task.pending && i.op==Op::Input) {
          task.waiting=true;--task.pc;task.state="Ready";return;
        }
        task.waiting=false;
        r[7]=uint8_t(task.pending);
        task.pending=0;break;
      case Op::Stop:task.stop("Finished");return;
      case Op::Clear:memset(task.lines,0,sizeof(task.lines));break;
    }
  }
}

bool appFile(const char *name){return filepolicy::app(name);}
#ifdef POCKET_NATIVE_PAGING

struct Image {Program program;Process process;};
struct GuestSlot {
 native04::Block<Image> memory{native04::Guest};
 char title[24]{};
 bool restart=false;
 bool load(){
  if(!memory.ready())return false;
  auto& image=*memory.get();
  image.process.program=&image.program;
  if(restart){image.process.rewind();restart=false;}
  return true;
 }
 Process& task(){return memory.get()->process;}
 void park(){
  task().program=nullptr;
  memory.park();
 }
};
GuestSlot slots[MaxApps];
#else
Process tasks[MaxApps];
#endif
int numApps=0;

bool nextSnapshot(Snapshot& s,const Snapshot& prior,int active,const Process* guest) {
  const bool busy=guest&&!guest->stopped&&!guest->waiting;
  const char* status=guest?guest->state:store.sd?"Workspace ready":"No card";
  const uint32_t cache=4*store.frames,used=store.used();
  if(prior.active==active&&prior.faults==store.stats.faults&&prior.hits==store.stats.hits&&
     prior.writes==store.stats.writes&&prior.cacheKiB==cache&&prior.usedKiB==used&&
     prior.busy==busy&&!strcmp(prior.status,status)&&
     (!guest||!memcmp(prior.lines,guest->lines,sizeof prior.lines)))return false;
  s={};
  s.active=active;s.busy=busy;
  s.faults=store.stats.faults;s.hits=store.stats.hits;
  s.writes=store.stats.writes;s.cacheKiB=cache;s.usedKiB=used;
  if(guest)memcpy(s.lines,guest->lines,sizeof s.lines);
  snprintf(s.status,sizeof(s.status),"%s",status);
  return true;
}
int foreground=-1,requestedGuest=-1;
char deferredKey=0;
portMUX_TYPE mux=portMUX_INITIALIZER_UNLOCKED;
Snapshot published{};
QueueHandle_t events=nullptr;
struct Event {char type;int value;};
void publish() {
  Snapshot s;
  if(!nextSnapshot(s,published,foreground,foreground>=0?&slots[foreground].task():nullptr))return;
  portENTER_CRITICAL(&mux);
  published=s;
  portEXIT_CRITICAL(&mux);
}
void addProgram(char *src) {
  if(numApps>=MaxApps) return;
#ifdef POCKET_NATIVE_PAGING
  auto& slot=slots[numApps];
  if(!slot.load())return;
  Program* p=slot.task().program;
  if(!compile(*p,src)){slot.memory.reset();return;}
  for(int i=0;i<numApps;++i)
    if(!strcasecmp(slots[i].title,p->title)){slot.memory.reset();return;}
  memcpy(slot.title,p->title,sizeof slot.title);
  slot.park();
#else
  auto* p=new(std::nothrow) Program{};
  if(!p) return;
  if(!compile(*p,src)) {delete p;return;}
  for(int i=0;i<numApps;++i)
    if(!strcasecmp(tasks[i].program->title,p->title)) {delete p;return;}
  tasks[numApps].program=p;
#endif
  portENTER_CRITICAL(&mux);
  ++numApps;
  portEXIT_CRITICAL(&mux);
}
void discover(const char* folder) {
  DIR *dir=opendir(folder);
  if(!dir) return;
  char *src=static_cast<char*>(malloc(4097));
  if(src) {

    for(int n=0;n<96 && numApps<MaxApps;++n) {
      struct dirent *entry=readdir(dir);
      if(!entry) break;
      if(!appFile(entry->d_name)) continue;
      char path[140];
      if(snprintf(path,sizeof(path),"%s/%.64s",folder,entry->d_name)>=int(sizeof(path)))continue;
      FILE *in=fopen(path,"rb");
      if(!in) continue;
      size_t size=fread(src,1,4097,in);
      bool ok=size>0 && size<=4096 && !ferror(in) && !memchr(src,0,size);
      fclose(in);
      if(ok) {src[size]=0;addProgram(src);}
    }
    free(src);
  }
  closedir(dir);
}
void handle(const Event& e) {
  if(e.type=='a') {

    if(requestedGuest>=0)slots[requestedGuest].memory.park();
    if(foreground>=0) {
      slots[foreground].task().pending=0;
      slots[foreground].park();
      store.trimClean();
    }
    foreground=-1;
    deferredKey=0;
    requestedGuest=(e.value>=0 && e.value<numApps)?e.value:-1;
  } else if(e.type=='r' && e.value>=0 && e.value<numApps) {
    store.release(e.value+1);
    if(foreground==e.value)slots[e.value].task().rewind();
    else slots[e.value].restart=true;
  } else if(e.type=='k'&&requestedGuest>=0) {
    deferredKey=char(e.value);
  } else if(e.type=='k' && foreground>=0) {
    slots[foreground].task().pending=char(e.value);
    if(!slots[foreground].task().retries)slots[foreground].task().sleeping=false;
  }
}
void worker(void *) {
  arcade::begin(store.sd);

  if(pocketfiles::ready())discover("/flash/Pocket/apps");
  if(store.sd)discover(VM_ROOT "/apps");
  publish();
  auto& jobs=storage04::jobs;
  using Policy=PocketScheduler::Work;
  Policy policy{};
  auto& bus=PocketScheduler::signals;
  auto clockUs=[](){return uint32_t(esp_timer_get_time());};
  uint32_t lastSpare=0,lastClean=0;
  for(;;) {
    Event e;
    bool idle=foreground<0 || slots[foreground].task().stopped || slots[foreground].task().waiting ||
              (slots[foreground].task().sleeping && int32_t(slots[foreground].task().wake-nowMs())>0);

    auto ticks=idle&&!pmusic::lib::busy()&&!pdrive::busy()&&!jobs.pending()&&!native04::urgent()?pdMS_TO_TICKS(10):1;
    if(events){
      if(xQueueReceive(events,&e,ticks?ticks:1)==pdTRUE)handle(e);
    }else vTaskDelay(ticks?ticks:1);
    if(jobs.barrier([]{return native04::sync();}))continue;
    const uint32_t start=clockUs(),at=nowMs();
    const bool drain=jobs.phase.load()!=storage04::Queue::Open;

    const bool spare=drain||(!bus.audio(at)&&PocketAudio::risk(start)<2&&
       ((bus.slack(start)>3800&&(PocketScheduler::load.read()&3u)<2)||at-lastSpare>=120));
    if(spare)lastSpare=at;

    if(!drain&&pmusic::lib::busy())pmusic::lib::service();
    if(!drain&&pdrive::busy())pdrive::service();
    native04::service(spare);
    if(requestedGuest>=0&&slots[requestedGuest].load()){
      foreground=requestedGuest;requestedGuest=-1;
      if(deferredKey){slots[foreground].task().pending=deferredKey;if(!slots[foreground].task().retries)slots[foreground].task().sleeping=false;}
      deferredKey=0;
    }
    unsigned mask=arcade::flushReady()?Policy::slotMask(Policy::arcade):0;
    for(unsigned i=0;i<storage04::Count;++i)
      if(jobs.slots[i].load())mask|=Policy::slotMask(i);
    policy.dispatch(bus,mask,at,start,drain,clockUs,[&](unsigned k){
      if(k==Policy::arcade)arcade::flush();
      else jobs.take(storage04::Kind(k));
    });
    if(foreground>=0) {
      run(slots[foreground].task(),foreground+1);
      if(spare&&(clockUs()-start<3500||at-lastClean>=120)){
        store.cleanOne();lastClean=at;
      }
    }
    publish();
  }
}
void post(char type,int n) {
  if(!events) return;
  Event e{type,n};
  if(!xQueueSend(events,&e,0) && type!='k') {

    xQueueReset(events);xQueueSend(events,&e,0);
  }
}
}

void begin(bool sdReady) {
  if(events) return;
  store.sd=sdReady;
  store.session=esp_random();
  portENTER_CRITICAL(&mux);
  published.active=-1;
  portEXIT_CRITICAL(&mux);
  events=xQueueCreate(16,sizeof(Event));
  native04::begin(sdReady);
}
void serve(){worker(nullptr);}
int testIndex(){return -1;}
int count() {
  portENTER_CRITICAL(&mux);
  int n=numApps;
  portEXIT_CRITICAL(&mux);
  return n;
}
const char* name(int i) {return i>=0 && i<count()?slots[i].title:"";}

void saveScores(){
  if(events){Event e{'s',0};xQueueSend(events,&e,0);}
}
void wakeUSB(){

  if(events){Event e{'u',0};xQueueSend(events,&e,0);}
}
void select(int i){post('a',i);}
void key(char k){post('k',k);}
void reset(int i){post('r',i);}
bool running() {
  portENTER_CRITICAL(&mux);
  bool busy=published.busy;
  portEXIT_CRITICAL(&mux);
  return busy;
}
bool selected() {
  portENTER_CRITICAL(&mux);
  bool active=published.active>=0;
  portEXIT_CRITICAL(&mux);
  return active;
}
Snapshot snapshot() {
  portENTER_CRITICAL(&mux);
  Snapshot s=published;
  portEXIT_CRITICAL(&mux);
  return s;
}
}

uint64_t usbroom::available(uint64_t freeBytes,uint32_t clusterBytes) {
  if(clusterBytes<512||(clusterBytes&(clusterBytes-1)))return 0;
  const uint64_t mask=clusterBytes-1;
  auto allocation=[mask](unsigned records){
    return (PocketVM::PageStore::Data+uint64_t(records)*PocketVM::RecordBytes+mask)&~mask;
  };

  uint64_t reserve=PocketVM::Segments*allocation(PocketVM::PagesPerSegment+1);
  const auto& vm=PocketVM::store;
  if(vm.sd&&!vm.detached&&!vm.broken)for(const auto& s:vm.seg) {

    if(s.owner<PocketVM::Segments||s.owner>=PocketVM::Segments*65536u||
       !s.pages||s.pages>PocketVM::PagesPerSegment||s.spare>s.pages)continue;

    reserve-=allocation(s.pages+(s.spare<s.pages));
  }
  return freeBytes>reserve?freeBytes-reserve:0;
}

#ifdef POCKET_NATIVE_PAGING
#include "Native.inc"
#endif
