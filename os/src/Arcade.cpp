#include "Arcade.h"
#include "Nimori.h"
#include "Marble.h"
#include "Studio.h"
#include "Calculator.h"
#include "Memos.h"
namespace pocket::signalLab::room {bool busy();void service();}
namespace pocket::passwords::disk {bool busy();void service();}
#include "Virtual.h"
#include "Files.h"
#include "Prism.h"
#include <atomic>
#include <cstddef>
#include <type_traits>
#include <cstring>
#include <strings.h>
#include <memory>
#include <new>
#include <ff.h>
#include "UserFiles.h"

namespace arcade {
namespace {
char Pack[]="0:/Pocket/Data/Arcade/Bricks.txt";
char Temp[]="0:/Pocket/Data/Arcade/Bricks.PKT";
char Trips[][40]={"0:/Pocket/Data/Arcade/TrailA.dat","0:/Pocket/Data/Arcade/TrailB.dat",
 "0:/Pocket/Data/Arcade/TrailC.dat"};
char Slots[][40]={"0:/Pocket/Data/Arcade/ScoreA.dat",
 "0:/Pocket/Data/Arcade/ScoreB.dat","0:/Pocket/Data/Arcade/ScoreC.dat"};

bool haveSD=false;
char internalDrive=0;
void volume(char drive){
 Pack[0]=Temp[0]=drive;
 for(auto& file:Trips)file[0]=drive;
 for(auto& file:Slots)file[0]=drive;
}
std::atomic<uint32_t> highs[3]{};
std::atomic<bool> loaded{false},online{false},pending{false},working{false};
uint8_t levels[12*50/4];
enum State {Absent,File,Blocked};
State inspect(const char* path){
 FILINFO info{};
 auto rc=pfs::info(path,&info);
 if(rc==FR_NO_FILE)return Absent;
 if(rc!=FR_OK || (info.fattrib&(AM_HID|AM_DIR|AM_SYS|AM_RDO)) ||
    strcasecmp(info.fname,strrchr(path,'/')+1))return Blocked;
 return File;
}
bool directory(const char* path,bool create=true){
 FILINFO info{};
 auto rc=pfs::info(path,&info);
 if(rc==FR_NO_FILE&&create){
  pfs::mkdir(path);
  rc=pfs::info(path,&info);
 }
 return rc==FR_OK&&(info.fattrib&AM_DIR)&&!(info.fattrib&(AM_HID|AM_SYS|AM_RDO))
     &&!strcasecmp(info.fname,strrchr(path,'/')+1);
}

int readBytes(const char *path,void *dest,unsigned limit){
 std::unique_ptr<pfs::File> f(new(std::nothrow) pfs::File{});
 if(!f||pfs::open(f.get(),path,FA_READ)!=FR_OK)return -1;
 UINT n=0;
 bool ok=pfs::read(f.get(),dest,limit,&n)==FR_OK;
 return pfs::close(f.get())==FR_OK&&ok?int(n):-1;
}
bool create(const char *path,const void *data,unsigned size){
 std::unique_ptr<pfs::File> f(new(std::nothrow) pfs::File{});
 if(!f||pfs::open(f.get(),path,FA_WRITE|FA_CREATE_NEW)!=FR_OK)return false;
 UINT put=0;
 bool ok=pfs::write(f.get(),data,size,&put)==FR_OK&&put==size&&pfs::sync(f.get())==FR_OK;
 ok=pfs::close(f.get())==FR_OK&&ok;
 if(!ok)pfs::remove(path);
 return ok;
}
bool seed(){
 char text[672],check[673];
 int n=0;
 for(int stage=0;stage<12;stage++){
  uint8_t cells[50]{};
  prism::defaults(stage,cells);
  for(int i=0;i<50;i++){
   text[n++]=".#+"[cells[i]];
   if(i%10==9)text[n++]='\n';
  }
  text[n++]='\n';
 }
 if(!create(Temp,text,n))return false;
 if(readBytes(Temp,check,sizeof check)==n&&!memcmp(text,check,n)&&pfs::move(Temp,Pack)==FR_OK)return true;
 pfs::remove(Temp);
 return false;
}
bool loadPack(bool allowSeed){
 State state=inspect(Pack);
 if(state==Blocked||(state==Absent&&(!allowSeed||!seed())))return false;
 char text[745];
 int n=readBytes(Pack,text,sizeof text),p=0;
 if(n<1||n>=int(sizeof text))return false;
 auto line=[&](){
  if(p<n&&text[p]=='\r')++p;
  return p<n&&text[p++]=='\n';
 };
 for(int level=0;level<12;level++){
  int solid=0,core=0;
  for(int i=0;i<50;i++){
   if(p>=n)return false;
   char c=text[p++];
   if(c!='.'&&c!='#'&&c!='+')return false;

   const unsigned at=level*50+i;
   auto& byte=levels[at/4];
   if(!(at&3))byte=0;
   byte|=(c=='+'?2:c=='#'?1:0)<<(2*(at&3));
   solid+=c!='.';core+=c=='+';
   if(i%10==9&&!(level==11&&i==49&&p==n)&&!line())return false;
  }
  if(!solid||core>8)return false;
  if((level<11||p<n)&&!line())return false;
 }
 return p==n;
}
struct Record {
 char magic[8]={'P','O','C','K','R','E','C','1'};
 uint32_t seq=0,scores[3]{},hash=0;
 uint32_t checksum()const{
  uint32_t h=2166136261u;
  auto raw=reinterpret_cast<const uint8_t*>(this);
  for(unsigned i=0;i<24;i++)h=(h^raw[i])*16777619u;
  return h;
 }
};
static_assert(sizeof(Record)==28,"Record format");
bool getRecord(const char* path,Record& r){
 uint8_t raw[sizeof(Record)+1];
 if(readBytes(path,raw,sizeof raw)!=int(sizeof r))return false;
 memcpy(&r,raw,sizeof r);
 return !memcmp(r.magic,"POCKREC1",8)&&r.seq&&r.hash==r.checksum();
}

template<class T> bool rewrite(const char* path,const T& prior,const T& next){
 std::unique_ptr<pfs::File> f(new(std::nothrow) pfs::File{});
 if(!f||pfs::open(f.get(),path,FA_WRITE|FA_READ)!=FR_OK)return false;
 uint8_t raw[sizeof(T)+1];UINT n=0;
 bool ok=pfs::read(f.get(),raw,sizeof raw,&n)==FR_OK&&n==sizeof prior&&!memcmp(raw,&prior,n)
   &&pfs::seek(f.get(),0)==FR_OK&&pfs::write(f.get(),&next,sizeof next,&n)==FR_OK
   &&n==sizeof next&&pfs::sync(f.get())==FR_OK;
 return pfs::close(f.get())==FR_OK&&ok;
}

constexpr unsigned PipSlot=trail::Keys, DiskWords=PipSlot+2;
constexpr int TimeSlot=trail::Score+trail::Released;
constexpr int StyleSlot=TimeSlot+trail::Released, FlightSlot=StyleSlot+1;
constexpr int LiveWords=FlightSlot+2;
template<unsigned Size,char Version> struct ProgressFile {
 char magic[8]={'P','O','C','K','T','R','L',Version};
 uint32_t seq=0,words[Size]{},hash=0;
 uint32_t checksum()const{
  auto p=reinterpret_cast<const uint8_t*>(this);
  uint32_t v=2166136261u;
  for(unsigned i=0;i<sizeof(*this)-4;++i)v=(v^p[i])*16777619u;
  return v;
 }
};
using LegacyTrip=ProgressFile<48,'1'>;
using Trip=ProgressFile<DiskWords,'2'>;
static_assert(sizeof(LegacyTrip)==208 && sizeof(Trip)==1072);
static_assert(std::is_trivially_copyable<LegacyTrip>::value && std::is_trivially_copyable<Trip>::value);

struct TripRead {Trip data; uint8_t sentinel;};
static_assert(offsetof(TripRead,sentinel)==sizeof(Trip));
std::atomic<uint32_t> progress[LiveWords]{};

enum class TripState:uint32_t {Idle,Staged,Queued,Claimed,Saved,Failed};
std::atomic<TripState> tripsByGame[2]{{TripState::Idle},{TripState::Idle}};
bool awaiting(TripState state){
 return tripsByGame[0].load()==state||tripsByGame[1].load()==state;
}
bool transition(unsigned i,TripState from,TripState to){
 return tripsByGame[i].compare_exchange_strong(from,to);
}
enum class Verification {Failed,Unchanged,Written};

bool uncertainWrite=false;
int slotOf(unsigned game,unsigned key){
 if(game==4 && key<2)return FlightSlot+key;
 if(game!=3)return -1;
 if(key<trail::Score+trail::Released)return int(key);
 if(key>=trail::Time && key<trail::Time+trail::Released)return TimeSlot+key-trail::Time;
 return key==trail::Collar?StyleSlot:-1;
}
unsigned diskSlot(int slot){
 if(slot<TimeSlot)return slot;
 if(slot<StyleSlot)return trail::Time+(slot-TimeSlot);
 return trail::Collar+(slot-StyleSlot);
}
bool combine(int slot,uint32_t value){
 auto& dest=progress[slot];
 uint32_t prior=dest.load();
 for(;;){

  uint32_t result=slot>=int(trail::Bell)&&slot<int(trail::Score)?prior|value:
   slot>=TimeSlot&&slot<StyleSlot&&value&&prior?std::min(prior,value):std::max(prior,value);
  if(prior==result)return false;
  if(dest.compare_exchange_weak(prior,result))return true;
 }
}
int readTrip(int i,TripRead& raw){
 const int n=readBytes(Trips[i],&raw,sizeof(Trip)+1);
 const Trip& t=raw.data;
 if(n==int(sizeof(Trip))&&!memcmp(t.magic,"POCKTRL2",8)&&t.seq&&t.checksum()==t.hash)return n;
 if(n==int(sizeof(LegacyTrip))){
  LegacyTrip prev{};
  memcpy(static_cast<void*>(&prev),&raw,sizeof prev);
  if(!memcmp(prev.magic,"POCKTRL1",8)&&prev.seq&&prev.checksum()==prev.hash)return n;
 }
 return 0;
}
void upgrade(Trip& t){
 LegacyTrip prev{};
 memcpy(static_cast<void*>(&prev),&t,sizeof prev);
 t=Trip{};t.seq=prev.seq;
 t.words[0]=prev.words[19]||prev.words[37]?18:std::min(prev.words[0],17u);
 t.words[trail::Bell]=prev.words[1]&0x3ffffu;
 for(int i=0;i<18;i++){
  t.words[trail::Score+i]=prev.words[2+i];
  t.words[trail::Time+i]=prev.words[20+i];
 }
 t.words[PipSlot]=prev.words[38];t.words[PipSlot+1]=prev.words[39];
}

bool replaceTrip(int i,const Trip& prior,unsigned bytes,const Trip& next,TripRead& raw){
 std::unique_ptr<pfs::File> f(new(std::nothrow) pfs::File{});
 if(!f||pfs::open(f.get(),Trips[i],FA_WRITE|FA_READ)!=FR_OK)return false;
 UINT n=0;
 bool ok=pfs::read(f.get(),&raw,bytes+1,&n)==FR_OK&&n==bytes&&!memcmp(&raw,&prior,n)
   &&pfs::seek(f.get(),0)==FR_OK&&pfs::write(f.get(),&next,sizeof next,&n)==FR_OK
   &&n==sizeof next&&pfs::sync(f.get())==FR_OK;
 return pfs::close(f.get())==FR_OK&&ok;
}
Verification trips(bool save,bool allocate=true){
 Trip latest{};
 TripRead raw{};
 Trip& t=raw.data;

 std::unique_ptr<Trip> prior;
 int empty=-1,oldest=-1,good=0;
 unsigned oldBytes=0;
 for(int i=0;i<3;++i){
  const State s=inspect(Trips[i]);
  if(s==Absent&&empty<0){empty=i;if(allocate)prior.reset();}
  if(s!=File)continue;
  const int bytes=readTrip(i,raw);
  if(!bytes)continue;
  ++good;
  if(save && (empty<0||!allocate) && (allocate||bytes==int(sizeof t)) &&
      (oldest<0||t.seq<prior->seq)){
   if(!prior)prior.reset(new(std::nothrow) Trip{});
   if(prior){oldest=i;oldBytes=bytes;memcpy(prior.get(),&t,bytes);}
  }
  if(bytes==int(sizeof(LegacyTrip)))upgrade(t);
  if(t.seq>latest.seq)latest=t;
  for(int k=0;k<LiveWords;++k)combine(k,t.words[diskSlot(k)]);
 }
 if(!save)return Verification::Unchanged;
 bool changed=false;
 for(int k=0;k<LiveWords;++k){
  const uint32_t v=progress[k].load();
  uint32_t& target=latest.words[diskSlot(k)];
  changed|=target!=v;target=v;
 }

 if(!changed&&!uncertainWrite)return good||empty>=0?Verification::Unchanged:Verification::Failed;
 const bool add=allocate&&empty>=0;

 if(latest.seq==UINT32_MAX||(!add&&(good<2||oldest<0||prior->seq>=latest.seq)))return Verification::Failed;
 latest.seq++;latest.hash=latest.checksum();
 const int i=add?empty:oldest;
 uncertainWrite=true;
 const bool written=add?create(Trips[i],&latest,sizeof latest):replaceTrip(i,*prior,oldBytes,latest,raw);
 if(!written||readTrip(i,raw)!=int(sizeof t)||memcmp(&t,&latest,sizeof t))return Verification::Failed;
 uncertainWrite=false;
 return Verification::Written;
}
bool raise(int id,uint32_t value){
 uint32_t prior=highs[id].load();
 while(value>prior)if(highs[id].compare_exchange_weak(prior,value))return true;
 return false;
}
bool records(bool save,bool allocate=true){
 Record prior[3]{},next{};
 int empty=-1,oldest=-1,good=0;
 uint32_t saved[3]{};
 for(int i=0;i<3;i++){
  auto state=inspect(Slots[i]);
  if(state==Absent&&empty<0)empty=i;
  if(state!=File||!getRecord(Slots[i],prior[i]))continue;
  ++good;
  if(oldest<0||prior[i].seq<prior[oldest].seq)oldest=i;
  next.seq=std::max(next.seq,prior[i].seq);
  for(int k=0;k<3;k++)saved[k]=std::max(saved[k],prior[i].scores[k]);
 }
 for(int k=0;k<3;k++){raise(k,saved[k]);next.scores[k]=highs[k].load();}
 if(!save||!memcmp(saved,next.scores,sizeof saved)||next.seq==UINT32_MAX)return false;
 next.seq++;next.hash=next.checksum();

 if(allocate&&empty>=0)return create(Slots[empty],&next,sizeof next);
 return good>=2&&rewrite(Slots[oldest],prior[oldest],next);
}
bool prepare(char drive,bool create){
 char first[]="0:/Pocket",second[]="0:/Pocket/Data";
 first[0]=second[0]=drive;
 volume(drive);
 if(!directory(first,create)||!directory(second,create))return false;
 char folder[]="0:/Pocket/Data/Arcade";folder[0]=drive;
#if POCKET_PRIVATE_FILES
 if(!directory(folder,create))return false;
#else
 char legacy[]="0:/Pocket/Data/Bricks.txt";legacy[0]=drive;
 if(!directory(folder,create||inspect(legacy)!=Absent))return false;
 if(inspect(Pack)==Absent&&inspect(legacy)!=Absent)pfs::move(legacy,Pack);
#endif
 return true;
}
bool scoresDir(char drive,bool create){
 char path[]="0:/Pocket/Data/Arcade";
 path[0]=drive;
 return directory(path,create);
}
}

void begin(bool sd){
 working.store(true);
 haveSD=sd;
 const char* drive=pocketfiles::drive();
 internalDrive=pocketfiles::ready()&&(!strcmp(drive,"1:")||(!sd&&!strcmp(drive,"0:")))?drive[0]:0;
 const bool local=internalDrive&&pfs::onFlash(672+sizeof(Record));

 bool pack=false,available=false;
 if(sd&&prepare('0',!local)){
  pack=loadPack(!internalDrive);
  if(scoresDir('0',!local)){records(false);trips(false);available=true;}
 }
 if(internalDrive&&prepare(internalDrive,local)){
  if(!pack)pack=loadPack(local);
  if(scoresDir(internalDrive,local)){records(false);trips(false);available=true;}
  if(local)pocketfiles::refresh();
 }

 if(!pack&&!local&&internalDrive&&sd&&prepare('0',true))pack=loadPack(true);
 loaded.store(pack);online.store(available);
 working.store(false);
 flush();
}
static bool petIO(){
 return pocket::passwords::disk::busy()||nimori::disk::busy()||marble::disk::busy()||studio::disk::busy()||pocket::signalLab::room::busy()||calc86::disk::busy()||voice50::memoIO::busy();
}
bool flushReady(){return petIO()||pending.load()||awaiting(TripState::Queued);}
void flush(){
 if(!flushReady())return;
 if(marble::disk::busy()){marble::disk::service();return;}
 if(pocket::passwords::disk::busy()){pocket::passwords::disk::service();return;}
 if(studio::disk::busy()){studio::disk::service();return;}
 if(calc86::disk::busy()){calc86::disk::service();return;}
 if(pocket::signalLab::room::busy()){pocket::signalLab::room::service();return;}
 if(voice50::memoIO::busy()){voice50::memoIO::service();return;}
 if(petIO()){nimori::disk::service();return;}
 working.store(true);
 const bool claimed[]={transition(0,TripState::Queued,TripState::Claimed),
                       transition(1,TripState::Queued,TripState::Claimed)};
 if(claimed[0]||claimed[1]){
  const bool local=internalDrive&&pfs::onFlash(sizeof(Trip));
  const char drive=local||!haveSD?internalDrive:'0';
  Verification result=Verification::Failed;
  if(online.load()&&drive&&prepare(drive,local||haveSD)&&scoresDir(drive,local||haveSD))
   result=trips(true,local||haveSD);
  if(result==Verification::Written&&drive==internalDrive)pocketfiles::refresh();
  const auto done=result==Verification::Failed?TripState::Failed:TripState::Saved;
  for(unsigned i=0;i<2;++i)if(claimed[i])transition(i,TripState::Claimed,done);
 }
 if(pending.exchange(false)&&online.load()){

  const bool local=internalDrive&&pfs::onFlash(sizeof(Record));
  if(local||haveSD){
   const char drive=local?internalDrive:'0';
   if(prepare(drive,true)&&scoresDir(drive,true)&&records(true)&&local)pocketfiles::refresh();
  }else if(internalDrive&&prepare(internalDrive,false)&&scoresDir(internalDrive,false)){

   records(true,false);
  }
 }
 working.store(false);
}
void checkpoint(unsigned game){
 if(game==3||game==4)tripsByGame[game-3].store(TripState::Staged);
}
Save status(unsigned game){
 if(game!=3&&game!=4)return Save::Idle;
 switch(tripsByGame[game-3].load()){
 case TripState::Staged:return online.load()?Save::Staged:Save::Failed;
 case TripState::Queued:case TripState::Claimed:return Save::Writing;
 case TripState::Saved:return Save::Saved;
 case TripState::Failed:return Save::Failed;
 default:return Save::Idle;
 }
}
void retry(unsigned game){
 if(game==3||game==4)transition(game-3,TripState::Failed,TripState::Staged);
}
bool staged(){return online.load()&&awaiting(TripState::Staged);}
bool busy(){
 return petIO()||working.load()||(online.load()&&(pending.load()||awaiting(TripState::Queued)||
        awaiting(TripState::Claimed)||awaiting(TripState::Staged)));
}
void commit(){
 if(!online.load())return;
 bool wake=false;
 for(unsigned i=0;i<2;++i)if(transition(i,TripState::Staged,TripState::Queued))wake=true;
 if(wake)PocketVM::saveScores();
}
uint32_t stat(unsigned game,unsigned key){
 int slot=slotOf(game,key);
 if(slot<0)return 0;
 const uint32_t v=progress[slot].load();
 return slot==StyleSlot?v&1u:v;
}
void save(unsigned game,unsigned key,uint32_t value){
 int slot=slotOf(game,key);
 if(slot==StyleSlot){
  if(value>1)return;
  auto& dest=progress[slot];
  uint32_t prior=dest.load();
  do{
   if((prior&1u)==value||prior==UINT32_MAX)return;
  }while(!dest.compare_exchange_weak(prior,prior+1));

  checkpoint(game);commit();return;
 }
 if(slot<0||!combine(slot,value))return;
 checkpoint(game);
}
uint32_t best(int game){return unsigned(game)<3?highs[game].load():0;}
void submit(int game,uint32_t score){
 if(unsigned(game)>=3||!raise(game,score))return;
 pending.store(true);
 if(online.load())PocketVM::saveScores();
}
void bricks(int level,uint8_t *out,unsigned count){
 if(unsigned(level)>=12||!out||count!=50||!loaded.load())return;
 for(unsigned i=0,at=level*50;i<50;++i,++at)out[i]=(levels[at/4]>>(2*(at&3)))&3;
}
}
