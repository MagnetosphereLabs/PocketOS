#include "MusicLibrary.h"
#include "MusicAudio.h"
#include "MusicUSB.h"
#include "Native.h"
#include "UserFiles.h"
#include "Vault50.h"
#include "Storage.h"
#include <Arduino.h>
#include <M5Unified.h>
#include <esp_random.h>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <strings.h>
#include <new>
#include <memory>
#define PM_WRITE_ONCE
#include <mbedtls/gcm.h>
#include <mbedtls/platform_util.h>
#include "MusicPlaylists.inc"
namespace pocket::music {bool ready();}
#ifdef PM_WRITE_ONCE
namespace pmusic::usb {bool detachDuplicate(FIL&,const FIL&);}
#endif
namespace pmusic::lib {
namespace {
using u32=uint32_t;
using u8=uint8_t;
constexpr int Channel=PlaybackChannel, Frames=1536;
constexpr u32 Magic=0x314d5350;
constexpr char ResumeKey[]="Player/Resume";
enum Action:u8 {Page,Names,Play,Pause,Resume,Skip,Seek,Shuffle,Repeat,Create,Rename,Erase,Add,Remove,Move,Connect,Cancel};
struct Command {
 Action action;
 int a,b;
 u32 id;
 bool alpha,shuffle;
 char name[33];
};
constexpr unsigned Slots=6;
portMUX_TYPE mux=portMUX_INITIALIZER_UNLOCKED;
struct Lock {
 Lock(){portENTER_CRITICAL(&mux);}
 ~Lock(){portEXIT_CRITICAL(&mux);}
};
Command pending[Slots]{};
unsigned head=0,len=0;
bool wanted=false,working=false,needsOpen=false,closing=false,low=false,aborted=false;
State* latest=nullptr;
Art* cover=nullptr;
u32 coverID=0;
bool post(Action cmd,int a=0,int b=0,u32 id=0,bool alpha=false,bool sh=false,const char* name=nullptr){
 Command c{cmd,a,b,id,alpha,sh,{}};
 if(name){
  if(!*name||strlen(name)>=sizeof c.name)return false;
  for(unsigned i=0;name[i];i++)if((unsigned char)name[i]<32)return false;
  strcpy(c.name,name);
 }
 Lock lock;
 if(!wanted)return false;
 if((cmd==Page||cmd==Names)&&len&&pending[(head+len-1)%Slots].action==cmd){
  pending[(head+len-1)%Slots]=c;
  return true;
 }
 if(len==Slots){
  if(cmd!=Pause)return false;
  len=0;
 }
 pending[(head+len++)%Slots]=c;
 if(latest)latest->pending=true;
 return true;
}
void artwork(u32 id,Art* image){
 Art* old;
 {
  Lock lock;
  old=cover;cover=image;coverID=image?id:0;
 }
 if(old&&old!=image)delete[] reinterpret_cast<u8*>(old);
}
Art* thumbnail(){return reinterpret_cast<Art*>(new(std::nothrow) u8[sizeof(Art)]);}
bool cardOK(){
 if(!pocketfiles::sd()||!storage::mounted())return false;

 if(usb::state()==3&&!usb::driveMode())return usb::verifyCard();
 return storage::sameCard();
}
char flash(){return pocketfiles::ready()?pocketfiles::drive()[0]:'0';}
template<size_t N> void text(char (&dst)[N],const char* s){
 const size_t n=std::min(strlen(s),N-1);
 memcpy(dst,s,n);dst[n]=0;
}
#include "MusicShards.inc"
bool readAll(pfs::File& file,void* out,size_t n){
 UINT got=0;
 return pfs::read(&file,out,n,&got)==FR_OK&&got==n;
}
bool writeAll(pfs::File& file,const void* in,size_t n){
 UINT sent=0;
 return pfs::write(&file,in,n,&sent)==FR_OK&&sent==n;
}
struct Header {
 u32 magic,ordinal,bytes;
 Track track;
};
static_assert(sizeof(Header)<256);
u32 dataOffset(const Header& h){return sizeof(Header)+(h.track.art?sizeof(Art):0);}
constexpr u32 Mapped=0x324d5350;
u32 storedSize(const Header& h,const usb::Span& r){
 return dataOffset(h)+(h.bytes-r.count*usb::PartBytes)+(r.count?sizeof r+32*r.count:0);
}
bool header(pfs::File& file,Header& h,usb::Span* out=nullptr){
 if(!readAll(file,&h,sizeof h)||(h.magic!=Magic&&h.magic!=Mapped))return false;
 usb::Span r{};
 if(h.magic==Mapped){
  if(!readAll(file,&r,sizeof r)||!r.count||r.count>4095||
     r.first>(1u<<21)-r.count||r.head>=usb::PartBytes||r.head>h.bytes||
     (h.bytes-r.head)/usb::PartBytes!=r.count||h.track.format!=audio::MP3)return false;
 }
 const auto& t=h.track;
 if(out)*out=r;
 return t.id&&h.ordinal&&h.bytes&&t.duration&&t.format>=audio::MP3&&t.format<=audio::FLAC&&
  t.title[0]&&!t.title[64]&&!t.album[48]&&!t.artist[48]&&
  (r.count?storedSize(h,r):uint64_t(h.bytes)+dataOffset(h))==pfs::size(&file);
}
struct Bookmark {
 u32 magic=Magic,id=0,ms=0,listKey=0;
 u8 alpha=0,shuffle=0,repeat=0,pad=0;
};
#include "MusicCatalog.inc"
#ifdef PM_WRITE_ONCE

bool dropDuplicate(const char* extra,const char* live){
 FILINFO info{};
 auto rc=pfs::info(extra,&info);
 if(rc==FR_NO_FILE)return true;
 if(rc==FR_DISK_ERR&&!info.fsize&&!strncmp(info.fname,"P67F",4))
  return pfs::remove(extra)==FR_OK;
 if(rc!=FR_OK||(*extra=='0'&&pocketfiles::sd()&&!cardOK()))return false;
 std::unique_ptr<pfs::File[]> files(new(std::nothrow) pfs::File[2]{});
 if(!files)return false;
 auto& a=files[0];auto& b=files[1];
 if(pfs::open(&a,extra,FA_READ|FA_WRITE)!=FR_OK)return false;
 bool ok=false;
 if(pfs::open(&b,live,FA_READ)==FR_OK){
  ok=a.domain==b.domain&&!memcmp(a.id,b.id,sizeof a.id)&&
     !memcmp(a.revision,b.revision,sizeof a.revision)&&
     f_lseek(&a.raw,0)==FR_OK&&usb::detachDuplicate(a.raw,b.raw);
  if(pfs::close(&b)!=FR_OK)ok=false;
 }
 if(pfs::close(&a)!=FR_OK||!ok)return false;
 return pfs::remove(extra)==FR_OK;
}
#include "MusicParts.inc"
#endif
struct SongFile {
#ifdef PM_WRITE_ONCE
 Parts parts;
#endif
 u32 id=0;
 char drive=0;
 int8_t shard=0;
 bool card=false,blocked=false,streaming=false;
 u8 domain=0,token[12]{},version[12]{},failures=0;
 u32 bytes=0,resumeAt=0,failedAt=0;
 pfs::File file{};
 u32 offset=0;
 Reader reader{};
 ~SongFile(){if(file.active)pfs::close(&file);}
 bool fetch(u32 off,void* dst,size_t n){
  auto& f=*this;
#ifdef PM_WRITE_ONCE
  const auto& run=f.parts.span;
  if(run.count){
   const u32 end=run.head+run.count*usb::PartBytes;
   auto out=static_cast<u8*>(dst);
   size_t left=n;
   while(left){
    const bool part=off>=run.head&&off<end;
    auto take=off>=end?left:std::min<size_t>(left,(part?end:run.head)-off);
    const u32 edge=off<end?off:off-run.count*usb::PartBytes;
    bool ok=part?f.parts.read(f.file,f.id,f.offset,off-run.head,out,take):
       pfs::seek(&f.file,f.offset+run.count*32+edge)==FR_OK&&pfs::readMusic(f.file,out,take);
    if(!ok){memset(dst,0,n);return false;}
    off+=take;out+=take;left-=take;
   }
   return true;
  }
#endif
  return pfs::seek(&f.file,f.offset+off)==FR_OK&&pfs::readMusic(f.file,dst,n);
 }
 bool recover(u32 off,void* dst,size_t n){
  if(!failures)failedAt=millis();
  bool stop=false;
  char name[64];filePath(name,drive,id,false,shard);
  const u32 started=millis();
  for(unsigned attempt=0;attempt<(streaming?1u:3u);attempt++){
#ifdef PM_WRITE_ONCE
   if(parts.window)parts.window->invalidate();
   if(!vault50::key()){stop=true;break;}
#endif
   if(file.active)pfs::close(&file);
   if(card!=(drive=='0'&&pocketfiles::sd())||u32(millis()-started)>1500){stop=true;break;}
   if(card){
    if(!storage::mounted()){stop=true;break;}
#ifdef PM_WRITE_ONCE
    if((failures||attempt)?!storage::recoverCard():!storage::sameCard())continue;
#else
    if(!storage::sameCard())continue;
#endif
   }
   if(pfs::open(&file,name,FA_READ)!=FR_OK)continue;
   if(file.domain!=domain||file.bytes!=bytes||memcmp(token,file.id,sizeof token)||
      memcmp(version,file.revision,sizeof version)){stop=true;break;}
   Header h{};usb::Span span{};
   if(!header(file,h,&span))continue;
   if(h.track.id!=id||h.bytes!=reader.size||offset!=dataOffset(h)+(span.count?sizeof span:0)){stop=true;break;}
#ifdef PM_WRITE_ONCE
   if(span.head!=parts.span.head||span.count!=parts.span.count||span.first!=parts.span.first){stop=true;break;}
#endif
   if(fetch(off,dst,n)){failures=0;return true;}
  }
  if(file.active)pfs::close(&file);
  blocked=stop||!streaming||++failures>=4||u32(millis()-failedAt)>1800;
  if(!blocked){
   resumeAt=millis()+(40u<<(failures-1));
#ifdef POCKET_NATIVE_PAGING
   if(ESP.getFreeHeap()<16*1024)native04::pressure(20*1024);
#endif
  }
  memset(dst,0,n);return false;
 }
 static bool read(void* ctx,u32 off,void* dst,size_t n){
  auto& f=*static_cast<SongFile*>(ctx);
  if(off>f.reader.size||n>f.reader.size-off||(!dst&&n))return false;
  if(!n)return true;
  if(f.blocked){memset(dst,0,n);return false;}
  return (!f.failures&&f.fetch(off,dst,n))||f.recover(off,dst,n);
 }
 bool start(u32 ms){
#ifdef PM_WRITE_ONCE
  if(parts.window){
   u8 sample=0;
   if(!read(this,parts.span.head,&sample,1))return false;
   return audio::begin(reader,ms,*parts.window->frame);
  }
#endif
  return audio::begin(reader,ms);
 }
 bool open(const Song& s,Track& track,bool image,bool* shortMemory=nullptr){
  if(s.drive=='0'&&pocketfiles::sd()&&!cardOK())return false;
  char name[64];filePath(name,s.drive,s.id,false,s.shard);
  Header h{};
  usb::Span run{};
  auto rc=pfs::open(&file,name,FA_READ);
  if(rc==FR_NOT_ENOUGH_CORE&&shortMemory)*shortMemory=true;
  if(rc!=FR_OK||!header(file,h,&run)||h.track.id!=s.id)return false;
  id=s.id;drive=s.drive;shard=s.shard;card=drive=='0'&&pocketfiles::sd();blocked=false;
  domain=file.domain;bytes=file.bytes;
  memcpy(token,file.id,sizeof token);memcpy(version,file.revision,sizeof version);
  track=h.track;offset=dataOffset(h);reader={h.bytes,this,read};
  if(run.count){
#ifdef PM_WRITE_ONCE
   if(s.drive!='0'||!pocketfiles::sd())return false;
   parts.span=run;offset+=sizeof run;
   if(!image&&!parts.prepare()){
    if(shortMemory)*shortMemory=true;
    return false;
   }
#else
   return false;
#endif
  }
  if(image){
   Art* art=track.art?thumbnail():nullptr;
   if(art&&!readAll(file,art,sizeof(Art))){delete[] reinterpret_cast<u8*>(art);art=nullptr;}
   track.art=art;artwork(s.id,art);
  }
  return true;
 }
};
struct Audio {
 SongFile song;
 std::unique_ptr<int16_t[]> pcm[2];

 std::unique_ptr<int16_t[]> lead;
 int prepared=0;
 int fill(int16_t* dst){
#ifdef PM_WRITE_ONCE
  if(song.streaming){
   const int n=audio::decodePlayback(dst,Frames);
   return n==-2&&!song.failures&&!song.blocked?-1:n;
  }
#endif
  return audio::decode(dst,Frames);
 }
 int next=0,frames[2]{};
 uint64_t samples=0;
 bool eof=false;
};
struct Import {
 Reader reader{};
 pfs::File file{};
 pfs::MusicStream stream;
 Header h{};
 char name[256]{};
 char stage[64]{},final[64]{};
 alignas(4) u8 data[1024];
 usb::Span run{};
 u32 processed=0,adopted=0,keyIndex=0;
 bool publishing=false,inspected=false;
 bool converting=false,verify=false,created=false;
 ~Import(){
#ifdef PM_WRITE_ONCE
  if(run.count)usb::endVerification();
#endif
  if(converting)audio::end();
  stream.cancel(file);
  if(file.active)pfs::close(&file);
  if(created)pfs::remove(stage);
 }
};
#ifdef PM_WRITE_ONCE
#include "MusicRecovery.inc"
#endif
struct Engine {
#ifdef PM_WRITE_ONCE
 Recovery recovery;
 bool restoring=false,blocked=false,checkedInbox=false;
 void initialize(){
  if(!pocketfiles::sd()||!storage::mounted()){reload();return;}
  int rc=cardOK()?recovery.lookup():-1;
  if(!rc){reload();return;}
  if(rc>0&&recovery.detached()){
   say("Interrupted transfer. Send again.");reload();return;
  }
  if(rc<0||!usb::resumeInbox(recovery.rec.disk)){
   if(rc>0&&!usb::driveMode()&&usb::state())usb::keepInbox();
   blocked=true;say("Check card and reopen Music");reload();return;
  }
  restoring=checkedInbox=usbOpen=true;
  ordinal=recovery.rec.ordinal;
  view.added=recovery.rec.added;view.skipped=recovery.rec.skipped;
  view.usb=3;view.step=1;view.loading=false;
 }
 void preserve(){
  delete import;import=nullptr;
  if(usbOpen)usb::keepInbox();
  usbOpen=false;blocked=true;view.usb=4;view.step=0;
  say("Check card and reopen Music");reload();
 }
#endif
 State view{},published{};
 bool indexGood=true,markDirty=false,loaded=false;
 Catalog* cat=nullptr;
 Scan* scan=nullptr;
 lists::Store* lists=nullptr;
 ShuffleOrder shuffleOrder{};
 int cursor=0;
 Audio* player=nullptr;
 Import* import=nullptr;
 u32 primeAt=0,ordinal=0;
 u32 retryAt=0,pressureAt=0;
 u8 retries=0;
 bool usbOpen=false;
 void say(const char* s){text(view.status,s);}
 void oom(){say("Low memory. Close another app.");}
 void listError(){
  const char* error=lists?lists->error():nullptr;
  say(error&&*error?error:"Playlist unavailable. Check storage.");
 }
 bool valid(int i)const{return i>=0&&i<=view.listCount;}
 void title(){
  view.listName[0]=0;
  if(!view.list||!indexGood)return;
  int local=view.list-view.listFirst-1;
  if(local>=0&&local<Rows)text(view.listName,view.lists[local]);
  else if(!lists->label(view.list,view.listName))listError();
 }
 void names(int at){
  view.listCount=indexGood?lists->count():0;
  view.listFirst=std::clamp(at,0,std::max(0,view.listCount-Rows));
  memset(view.lists,0,sizeof view.lists);
  for(int j=0;j<Rows&&j+view.listFirst<view.listCount;++j)
   if(!lists->label(view.listFirst+j+1,view.lists[j])){listError();break;}
  title();
  if(lists)lists->release();
 }
 void release(bool save=false){
  if(lists){lists->end();delete lists;lists=nullptr;}
  delete scan;scan=nullptr;
  if(cat&&save&&loaded)cat->save();
  delete cat;cat=nullptr;
 }

 Sequence* order(int i,bool alpha){
  if(!cat||!valid(i)||(i&&!indexGood))return nullptr;
  for(auto q:{&cat->a,&cat->b})if(q->list==i&&q->alpha==alpha)return q;

  bool keepA=cat->playing==&cat->a||(!cat->playing&&cat->a.list>=0&&
             (cat->b.list<0||(cat->a.list==0&&cat->b.list>0)));
  auto& out=keepA?cat->b:cat->a;
  int n=i?lists->length(i):cat->ids.count;
  if(n<0){listError();return nullptr;}
  if(!out.start(alpha?Sort::Name:i?Sort::Custom:Sort::Added,n,cat->ids.chunk)){oom();return nullptr;}
  auto failed=[&]()->Sequence*{
   out.reset();say("Check storage for music index");return nullptr;
  };

  u32 members[Sequence::Run];
  const bool alternate=cat->ids.drive&&!(cat->ids.drive=='0'&&pocketfiles::sd());
  for(int j=0;j<n;j++){
   if(!cat->cooperate.check())return failed();
   Song s{};int pos=j;
   if(!i){
    if(!cat->ids.get(j,s))return failed();
   }else{
    if(alternate&&j%Sequence::Run==0){
     cat->ids.park();
     for(int k=0;k<std::min(n-j,Sequence::Run);++k){
      members[k]=lists->song(i,j+k);
      if(!members[k]){out.reset();listError();return nullptr;}
     }
     lists->release();
    }
    auto id=alternate?members[j%Sequence::Run]:lists->song(i,j);
    if(!id){out.reset();listError();return nullptr;}
    pos=cat->ids.find(id,s);
    if(pos==-1)continue;
    if(pos<0)return failed();
   }
   if(!out.append(s,pos))return failed();
  }
  lists->release();cat->ids.park();
  Stamp stamp=cat->saved;stamp.kind=u32(out.by);
  if(!out.finish(cat->cooperate,i?nullptr:&stamp))return failed();
  out.list=i;out.alpha=alpha;return &out;
 }
 void refresh(){
  if(!valid(view.list))view.list=0;
  title();
  auto q=order(view.list,view.alpha);
  view.count=q?q->count:0;
  view.first=std::clamp(view.first,0,std::max(0,view.count-Rows));
  for(int k=0;k<Rows;++k){
   auto& row=view.rows[k];row={};
   if(view.first+k>=view.count)continue;
   Song s{};
   if(!q->get(view.first+k,s)){say("Cannot read music index");break;}
   row.id=s.id;row.duration=s.duration;text(row.title,s.title);
  }
 }
 void bookmark(){
  if(!markDirty||!loaded)return;
  Bookmark b{};
  b.id=view.current.id;b.ms=view.position;
  if(view.playingList&&valid(view.playingList))b.listKey=lists->key(view.playingList);
  if(lists)lists->release();
  b.alpha=view.playingAlpha;b.shuffle=view.shuffle;b.repeat=view.repeat;
  if(pfs::store(ResumeKey,&b,sizeof b))markDirty=false;
  else say("Cannot save resume point");
 }
 void position(Sequence* q,int pos,bool mixed){
  cat->playing=q;
  view.playingList=q->list;view.playingAlpha=q->alpha;view.shuffle=mixed;
  if(mixed)shuffleOrder.reset(q->count,pos);
  cursor=mixed?0:pos;
 }
 void restore(){
  Bookmark b{};size_t n=0;
  if(!pfs::load(ResumeKey,&b,sizeof b,n)||n!=sizeof b||b.magic!=Magic)return;
  view.repeat=b.repeat<=2?b.repeat:0;view.shuffle=b.shuffle;
  if(!b.id)return;
  int i=indexGood&&b.listKey?lists->number(b.listKey):0;
  Song s{};
  auto q=order(i,b.alpha);
  int at=q?q->find(b.id,s,&cat->cooperate):-1;
  if(at<0&&i){
   q=order(0,b.alpha);at=q?q->find(b.id,s,&cat->cooperate):-1;
  }
  if(at<0)return;
  SongFile f;
  if(f.open(s,view.current,true)){
   view.position=b.ms>=view.current.duration?0:b.ms;
   position(q,at,b.shuffle);
  }
 }
 void failed(){
  release();loaded=view.loading=false;view.count=0;
  say("Free space for music index");
 }
 void reload(){
  release();loaded=false;view.loading=true;
  cat=new(std::nothrow) Catalog;
  scan=new(std::nothrow) Scan;
  lists=new(std::nothrow) lists::Store;
  if(!cat||!scan||!lists){release();view.loading=false;oom();return;}
  indexGood=lists->begin();
  if(!indexGood)listError();
  names(view.listFirst);
  cat->cooperate.owner=this;
  cat->cooperate.hook=[](void* ctx){
   auto self=static_cast<Engine*>(ctx);
   if(self->player&&self->view.playing)self->pump(false);
  };
  lists->onSlice([](void* ctx){return static_cast<Yield*>(ctx)->check();},&cat->cooperate);
  if(!cat->begin())failed();
 }
 void scanStep(){
  auto& s=*scan;
  if(s.phase<2){
   char d=s.phase?'0':flash();
   if(!s.dir.active){
    char path[64];
    if((!s.phase&&!pocketfiles::ready())||(s.phase&&!cardOK())||!scanPath(path,d,s.shard)){
     ++s.phase;s.shard=-1;return;
    }
    auto rc=pfs::scan(&s.dir,path);
    if(rc!=FR_OK){
     if(rc!=FR_NO_PATH&&rc!=FR_NO_FILE)s.corrupt=true;
     ++s.shard;return;
    }
   }
   for(int pass=0;pass<4;pass++){
    auto rc=pfs::next(&s.dir,&s.fi);
    if(rc!=FR_OK||!s.fi.fname[0]){
     if(rc!=FR_OK)s.corrupt=true;
     pfs::finish(&s.dir);++s.shard;return;
    }
    const char* name=s.fi.fname;
    if(strlen(name)!=9||strspn(name+1,"0123456789abcdefABCDEF")!=8)continue;
    u32 id=strtoul(name+1,nullptr,16);
#ifdef PM_WRITE_ONCE
    if(name[0]=='D'&&id&&s.shard>=0&&shardOf(d,id)==s.shard){
     char path[64];filePath(path,d,id,false,s.shard);strrchr(path,'/')[1]='D';
     if(!eraseTrack(path,id,true))s.corrupt=true;
     continue;
    }
#endif
    if(name[0]=='T'){
     char path[64];filePath(path,d,id,true,s.shard);
#ifdef PM_WRITE_ONCE
     char live[64];filePath(live,d,id,false,s.shard);
     FILINFO fi{};auto rc=pfs::info(live,&fi);
     if(rc==FR_OK){
      if(!dropDuplicate(path,live))s.corrupt=true;
     }else if(rc!=FR_NO_FILE||pfs::remove(path)!=FR_OK)s.corrupt=true;
#else
     pfs::remove(path);
#endif
     continue;
    }
    if(name[0]!='S'||!id||(s.shard>=0&&shardOf(d,id)!=s.shard))continue;
    if(cat->reuse){s.stamp.record(id,d,s.shard,s.dir.id);continue;}
    if(pfs::openListed(&s.file,&s.dir)!=FR_OK){s.corrupt=true;continue;}
    Header h{};
    bool ok=header(s.file,h);
    if(pfs::close(&s.file)!=FR_OK||!ok||h.track.id!=id){
     s.corrupt=true;continue;
    }
    Song song{id,h.ordinal,h.track.duration,d,int8_t(s.shard),{}};
    text(song.title,h.track.title);
    if(!cat->ids.append(song)){failed();return;}
    s.stamp.record(id,d,s.shard,s.dir.id);
    s.stamp.last=std::max(s.stamp.last,h.ordinal);
   }
   return;
  }
  if(cat->reuse&&(!s.stamp.matches(cat->saved)||s.corrupt)){

   cat->reuse=false;cat->discardViews();s.phase=0;s.shard=-1;s.stamp={};
   if(!cat->ids.start(Sort::Id))failed();
   return;
  }
  if(!cat->reuse&&!cat->ids.finish(cat->cooperate,&s.stamp)){failed();return;}
  if(!cat->reuse)cat->saved=s.stamp;
  ordinal=cat->saved.last;
  cat->ids.park();
  if(s.corrupt)say("Some tracks could not be read");
  delete scan;scan=nullptr;
  loaded=true;view.loading=false;
  refresh();restore();
 }
 Audio* retiring=nullptr;
 bool reap(){
  if(!retiring)return true;
  if(M5.Speaker.isPlaying(Channel))return false;
  delete retiring;retiring=nullptr;
  return true;
 }
 void halt(){
  if(player){

   M5.Speaker.stop(Channel);
   audio::end();
#ifdef PM_WRITE_ONCE
   player->song.parts.close();
#endif
   if(player->song.file.active)pfs::close(&player->song.file);
   retiring=player;player=nullptr;reap();
  }
  view.playing=false;
 }
 void forget(){
  halt();view.current={};view.playingList=0;view.position=0;
  if(cat)cat->playing=nullptr;
  cursor=0;markDirty=true;
  artwork(0,nullptr);
 }
 void prime(){
  primeAt=millis();retries=0;
  view.playing=true;markDirty=true;
 }
 bool choose(int item){
  halt();
  auto q=cat->playing;
  if(!q||item<0||item>=q->count)return false;
  int k=view.shuffle?shuffleOrder.at(item,q->count):item;
  SongFile f;Song s{};
  bool found=q->get(k,s);q->park();
  if(!found||!f.open(s,view.current,true)){
   forget();say("Track unavailable. Check storage.");return false;
  }
  cursor=item;view.position=0;prime();return true;
 }
 void start(u32 id,int i,bool alpha,bool mix){
  auto q=order(i,alpha);
  if(!q)return;
  if(!q->count){say("No tracks here");return;}
  Song s{};
  int pos=id?-1:0;
  if(id&&view.list==i&&view.alpha==alpha){
   for(int k=0;k<Rows;k++){
    int at=view.first+k;
    if(view.rows[k].id==id&&q->get(at,s)&&s.id==id){pos=at;break;}
   }
  }
  if(pos<0)pos=q->find(id,s,&cat->cooperate);
  if(pos<0){say("Track unavailable");return;}
  position(q,id||!mix?pos:-1,mix);choose(cursor);
 }
 void advance(int delta,bool finished=false){
  auto q=cat->playing;
  if(!q||!q->count)return;
  int pos=cursor+delta;
  if(finished&&view.repeat==2)pos=cursor;
  if(pos>=q->count){
   if(finished&&!view.repeat){
    halt();view.position=0;markDirty=true;say("Playback complete");return;
   }
   pos=0;
   if(view.shuffle){
    int before=shuffleOrder.at(cursor,q->count);
    shuffleOrder.reset(q->count);
    if(q->count>1&&before==shuffleOrder.at(0,q->count))++shuffleOrder.offset;
   }
  }
  if(pos<0)pos=q->count-1;
  choose(pos);
 }

 struct Feed {
  UBaseType_t previous=uxTaskPriorityGet(nullptr);
  Feed(){if(previous<3)vTaskPrioritySet(nullptr,3);}
  ~Feed(){if(previous<3)vTaskPrioritySet(nullptr,previous);}
 };
 void deferPlayback(){
  audio::end();delete player;player=nullptr;
  const u32 t=millis();
  if(!retries)pressureAt=t;
  if(t-pressureAt>=3500||retries>=18){
   halt();say("Not enough memory for playback");return;
  }
  if(++retries==3&&view.current.art){
   artwork(0,nullptr);view.current.art=false;
  }
#ifdef POCKET_NATIVE_PAGING
  u32 target=64*1024;
  if(retries>1&&ESP.getMaxAllocHeap()>=12*1024)
   target=std::max<u32>(target,ESP.getFreeHeap()+4096);
  native04::pressure(target);
#endif
  retryAt=t+60*std::min(4,int(retries));
 }
 void playbackFailure(){
  halt();say("Cannot read audio");
 }
 void pump(bool advanceTrack=true){
  if(!view.playing||!reap())return;
  if(!player){
   if(retries&&int32_t(millis()-retryAt)<0)return;
   if(!pocket::music::ready()){
    if(u32(millis()-primeAt)>=2500){halt();say("Audio busy");}
    return;
   }
   Song s{};
   if(cat->ids.find(view.current.id,s)<0){forget();say("Track unavailable");return;}
   cat->ids.park();
   player=new(std::nothrow) Audio;
   if(!player){deferPlayback();return;}
   bool shortMemory=false;
   if(!player->song.open(s,view.current,false,&shortMemory)){
    if(shortMemory){deferPlayback();return;}
    halt();say("Track unavailable. Check storage.");return;
   }
   view.current.art=coverID==s.id;
   if(!player->song.start(view.position)){
#ifdef POCKET_NATIVE_PAGING
    if(audio::memoryShort()){deferPlayback();return;}
#endif
    playbackFailure();return;
   }
   for(auto& block:player->pcm){
    block.reset(new(std::nothrow) int16_t[Frames]);
    if(!block){deferPlayback();return;}
   }
   retries=0;
   pressureAt=millis()-250;
   player->samples=uint64_t(view.position)*48;

   if(ESP.getFreeHeap()>=16*1024)
    player->lead.reset(new(std::nothrow) int16_t[Frames]);
#ifdef PM_WRITE_ONCE
   auto& song=player->song;
   song.streaming=view.current.format==audio::MP3;
   if(song.parts.window)song.parts.window->stage(song.file,song.id,song.offset,song.parts.span);
#endif

  }
  Audio& a=*player;
  auto queued=M5.Speaker.isPlaying(Channel);
  if(!a.prepared&&(a.song.blocked||a.song.failures)){
   if(a.song.blocked){if(!queued)playbackFailure();return;}
   a.lead.reset();
   if(int32_t(millis()-a.song.resumeAt)<0)return;
  }
#ifdef POCKET_NATIVE_PAGING
  if(view.current.format==audio::MP3&&!a.eof&&!a.prepared&&u32(millis()-pressureAt)>=250){
   pressureAt=millis();
   if(ESP.getFreeHeap()<8*1024){
    a.lead.reset();
    native04::pressure(16*1024);
   }
  }
#endif
  if(queued>=2){
   if(!a.eof&&a.lead&&!a.prepared){
    [[maybe_unused]] Feed feeding;
    a.prepared=a.fill(a.lead.get());
    if(a.prepared==-2){a.prepared=0;return;}
    if(!a.prepared)a.eof=true;
   }
   return;
  }

  auto elapsed=a.samples;
  if(queued)elapsed-=std::min(elapsed,uint64_t(a.frames[a.next^1]));
  view.position=std::min(u32(elapsed/48),view.current.duration);
  if(!a.eof){
   [[maybe_unused]] Feed feeding;
   int count=a.prepared;
   auto pcm=a.pcm[a.next].get();
   if(count>0&&count<=Frames)memcpy(pcm,a.lead.get(),count*sizeof(int16_t));
   if(!count)count=a.fill(pcm);
   a.prepared=0;
   if(count==-2)return;
   if(count<0||count>Frames){playbackFailure();return;}
   if(count){
    if(!M5.Speaker.playRaw(pcm,count,48000,false,1,Channel,false)){
     halt();say("Playback interrupted");return;
    }
    a.frames[a.next]=count;a.next^=1;a.samples+=count;
    return;
   }
   a.eof=true;
  }
  if(!queued&&advanceTrack)advance(1,true);
 }
 void reorder(){
  if(!view.current.id)return;
  auto q=order(view.playingList,view.playingAlpha);
  Song s{};
  int at=q?q->find(view.current.id,s,&cat->cooperate):-1;
  if(at<0){forget();return;}
  position(q,at,view.shuffle);
 }
 void editLists(const Command& c){
  if(!indexGood){say("Playlist data unavailable");return;}
  int i=c.a;
  if(c.action!=Create&&(i<1||!valid(i)))return;
  if(c.action==Create){
   if(!lists->create(c.name)){listError();return;}
   names(lists->count()-Rows);say("Playlist created");
  }else if(c.action==Rename){
   if(!lists->rename(i,c.name)){listError();return;}
   names(view.listFirst);say("Playlist renamed");
  }else{
   if(!lists->erase(i)){listError();return;}
   for(auto q:{&cat->a,&cat->b}){
    if(q->list==i){if(cat->playing==q)cat->playing=nullptr;q->reset();}
    else if(q->list>i)--q->list;
   }
   if(view.list==i){view.list=0;view.first=0;}
   else if(view.list>i)--view.list;
   if(view.playingList==i){view.playingList=0;reorder();markDirty=true;}
   else if(view.playingList>i)--view.playingList;
   names(view.listFirst);refresh();say("Playlist deleted");
  }
 }
 void invalidate(int i){
  for(auto q:{&cat->a,&cat->b})if(i<0||q->list==i){
   if(cat->playing==q)cat->playing=nullptr;
   q->reset();
  }
  if(i<0||view.playingList==i)reorder();
  if(i<0||view.list==i)refresh();
 }
 void change(const Command& c){
  if(!indexGood||!valid(c.a)||!c.a)return;
  Song s{};
  if(c.action==Add){
   if(cat->ids.find(c.id,s)<0){say("Track unavailable");return;}
   cat->ids.park();
   if(!lists->add(c.a,c.id)){listError();return;}
  }else if(c.action==Remove){
   if(!lists->remove(c.a,c.id)){listError();return;}
  }else{
   int at=lists->find(c.a,c.id),n=lists->length(c.a);
   if(at<0||n<0){listError();return;}
   int other=at;
   for(;;){
    other+=c.b<0?-1:1;
    if(other<0||other>=n)return;
    auto id=lists->song(c.a,other);
    if(!id){listError();return;}
    int pos=cat->ids.find(id,s);
    if(pos==-2){say("Check storage");return;}
    if(pos>=0)break;
   }
   cat->ids.park();
   if(!lists->swap(c.a,at,other)){listError();return;}
  }
  invalidate(c.a);
  say(c.action==Add?"Added to playlist":c.action==Move?"Order updated":"Removed from playlist");
 }
 void destroy(u32 id){
  Song s{};
  int at=cat->ids.find(id,s);
  if(at<0){say("Track unavailable");return;}
  cat->ids.park();
  if(s.drive=='0'&&pocketfiles::sd()&&!cardOK()){say("Check microSD");return;}
  if(view.current.id==id)halt();
  char path[64];filePath(path,s.drive,id,false,s.shard);
#ifdef PM_WRITE_ONCE
  if(!eraseTrack(path,id,false,&cat->cooperate)){say("Track delete failed");return;}
#else
  if(pfs::remove(path)!=FR_OK){say("Track delete failed");return;}
#endif

  bool clean=true;
  for(int i=1;i<=view.listCount;i++){
   if(!cat->cooperate.check()){clean=false;break;}
   if(lists->find(i,id)<0){
    if(*lists->error())clean=false;
   }else if(!lists->remove(i,id))clean=false;
  }
  if(view.current.id==id)forget();
  if(pocketfiles::ready()&&s.drive==flash())pocketfiles::refresh();
  lists->release();
  if(!cat->ids.drop(at,cat->cooperate)){
   halt();bookmark();forget();reload();return;
  }
  invalidate(-1);say(clean?"Track deleted":"Deleted. Check playlists.");
 }
 void connectHost(){
#ifdef PM_WRITE_ONCE
  if(blocked){view.usb=4;say("Check card and reopen Music");return;}
  checkedInbox=restoring=false;
#endif
  halt();bookmark();release();
  artwork(0,nullptr);view.current={};view.position=0;
  loaded=false;view.usb=1;view.received=view.added=view.skipped=view.progress=0;
  view.list=view.first=0;view.step=0;
 }
 void finishHost(bool failed){
#ifdef PM_WRITE_ONCE

  if(recovery.ongoing&&!recovery.clear()){preserve();return;}
#endif
  view.step=0;
  delete import;import=nullptr;
  if(failed){
   const char* why=usb::error();
   say(why&&*why?why:"Transfer unavailable");
  }else if(!view.skipped)
   say(view.added?"Music imported":"No audio files found");
  if(usbOpen)usb::end();
  usbOpen=false;
  if(pocketfiles::ready())pocketfiles::refresh();
  view.usb=failed?4:0;
  reload();
 }

 bool fresh(u32& id){
  id=esp_random();if(!id)id=1;
  const bool card=cardOK();
  for(;;){
   if(!id)++id;
   bool used=false;
   for(int p=0;p<3;p++){
    if(p?!card:!pocketfiles::ready())continue;
    char name[64];filePath(name,p?'0':flash(),id,false,p==2?-2:-1);
    FILINFO fi{};auto rc=pfs::info(name,&fi);
    if(rc==FR_OK){used=true;break;}
    if(rc!=FR_NO_FILE&&rc!=FR_NO_PATH)return false;
   }
#ifdef PM_WRITE_ONCE
   if(!used&&card){
    char part[64];filePath(part,'0',id);strrchr(part,'/')[1]='D';
    FILINFO pending{};
    auto status=pfs::info(part,&pending);
    if(status==FR_OK){++id;continue;}
    if(status!=FR_NO_FILE&&status!=FR_NO_PATH)return false;
    usb::partPath(part,id,0);*strrchr(part,'/')=0;
    FILINFO info{};auto rc=f_stat(part,&info);
    if(rc==FR_OK)used=true;
    else if(rc!=FR_NO_FILE&&rc!=FR_NO_PATH)return false;
   }
#endif
   if(!used)return true;
   ++id;
   Lock lock;if(closing||aborted)return false;
  }
 }
 bool stageSong(Import& job){
  auto& t=job.h.track;
  if(!fresh(t.id)){say("Check music storage");return false;}
  if(char* dot=strrchr(job.name,'.'))*dot=0;
  text(t.title,job.name[0]?job.name:"Untitled");
  for(auto& c:t.title)if(c&&uint8_t(c)<32)c=' ';
  struct Preview {
   Art* pixels=thumbnail();
   void release(){delete[] reinterpret_cast<u8*>(pixels);pixels=nullptr;}
   ~Preview(){release();}
  } preview;
  if(!audio::inspect(job.reader,t,preview.pixels)||!t.duration||!t.format||t.format>audio::FLAC){
   say("Unsupported or damaged audio");return false;
  }
  if(!t.title[0])text(t.title,"Untitled");
  if(!preview.pixels)t.art=false;
  if(!t.art)preview.release();
  job.h.magic=Magic;job.h.ordinal=ordinal+1;
  job.h.bytes=job.reader.size;
  if(t.format>audio::MP1){
   if(!audio::beginConversion(job.reader)){

    if(t.format!=audio::FLAC){say("Unsupported format or low memory");return false;}
    bool retry=t.art;
    preview.release();t.art=false;
    if(!retry||!audio::beginConversion(job.reader)){
     say("FLAC block too large or unsupported");return false;
    }
   }
   job.converting=true;job.h.bytes=audio::convertedSize();
  }
  const uint64_t total=uint64_t(dataOffset(job.h))+job.h.bytes;
  if(!job.h.bytes||!job.h.ordinal||pfs::footprint(total)>UINT32_MAX){
   say("Unsupported track length");return false;
  }
  filePath(job.final,flash(),t.id);
  if(!pfs::place(job.final,size_t(total))){
   say("No space. Check microSD.");return false;
  }
#ifdef PM_WRITE_ONCE
  if(recovery.ongoing&&job.final[0]=='0'&&pocketfiles::sd()&&
     !job.converting&&t.format==audio::MP3&&usb::extent(job.run))job.h.magic=Mapped;
#endif
  if(job.final[0]=='0'&&pocketfiles::sd()&&
     !usbroom::fits(pfs::footprint(storedSize(job.h,job.run)))){
   say("No space. Check microSD.");return false;
  }
  const char drive=job.final[0];
  filePath(job.final,drive,t.id);
  if((drive=='0'&&pocketfiles::sd()&&!cardOK())||!parents(drive,t.id)){
   say("Check music storage");return false;
  }
  filePath(job.stage,drive,t.id,true);
#ifdef PM_WRITE_ONCE
  if(!recovery.select(job,view)){blocked=true;return false;}
#endif
  if(pfs::open(&job.file,job.stage,FA_WRITE|FA_CREATE_NEW)!=FR_OK){
   say("Cannot create track");return false;
  }
  job.created=true;
  if(!writeAll(job.file,&job.h,sizeof job.h)||
     (job.run.count&&!writeAll(job.file,&job.run,sizeof job.run))||
     (t.art&&!writeAll(job.file,preview.pixels,sizeof(Art)))){
   say("Insufficient storage");return false;
  }
  view.step=t.art?2:3;
  return true;
 }

 int copySong(Import& j){
#ifdef PM_WRITE_ONCE
  if(j.publishing){
   if(j.adopted<j.run.count){
    if(!usb::adopt(j.run,j.h.track.id,j.adopted))return -1;
    // Verify the moved segment with the saved key and a fresh playback reader.
    Parts::Segment part;
    char path[64];usb::partPath(path,j.h.track.id,j.adopted);
    if(!part.open(j.file,dataOffset(j.h)+sizeof j.run,path,j.adopted,
                  j.run.first+j.adopted,j.data)||!part.close())return -1;
    ++j.adopted;return 0;
   }
   if(pfs::close(&j.file)!=FR_OK||!cardOK())return -1;
   j.created=false;
   if(pfs::move(j.stage,j.final)!=FR_OK)return -1;
   view.progress=100;return 1;
  }
  if(j.keyIndex<j.run.count){
   u8 key[32]{};
   bool ok=usb::partKey(j.run.first+j.keyIndex,key)&&writeAll(j.file,key,sizeof key);
   mbedtls_platform_zeroize(key,sizeof key);
   if(!ok)return -1;
   ++j.keyIndex;return 0;
  }
#endif
  view.step=j.converting&&!j.verify?4:3;
  if(j.verify){
   u32 size=pfs::size(&j.file);
   auto n=std::min<u32>(size-j.processed,sizeof j.data);
   if(n&&!j.stream.read(j.file,j.data,n))return -1;
   j.processed+=n;
   view.progress=80+int(uint64_t(j.processed)*(j.run.count?19:20)/size);
   if(j.processed<size)return 0;
   if(pfs::close(&j.file)!=FR_OK||
      (j.stage[0]=='0'&&pocketfiles::sd()&&!cardOK()))return -1;
   view.step=5;
   if(j.run.count){
    j.stream.cancel(j.file);
    if(pfs::open(&j.file,j.stage,FA_READ)!=FR_OK)return -1;
    j.publishing=true;j.verify=false;return 0;
   }
   j.created=false;
   if(pfs::move(j.stage,j.final)!=FR_OK){j.publishing=true;return -1;}
   return 1;
  }
  const u32 left=j.h.bytes-j.processed;
  int n=std::min<u32>(left,sizeof j.data);
#ifdef PM_WRITE_ONCE
  if(j.run.count&&j.processed>=j.run.head&&
     j.processed-j.run.head<j.run.count*usb::PartBytes){
   const u32 page=j.run.first*512+(j.processed-j.run.head)/2048;
   n=usb::verifyPages(page);
   if(!n)return -1;
   if(j.processed+n==j.run.head+j.run.count*usb::PartBytes)usb::endVerification();
  }else
#endif
  {
   if(j.run.count&&j.processed<j.run.head)n=std::min<u32>(n,j.run.head-j.processed);
   if(j.converting){
    n=audio::convertChunk(j.data,std::min(n,512));
    if(n<=0||unsigned(n)>left||n>512)return -1;
   }else if(!j.reader.read(j.reader.ctx,j.processed,j.data,n))return -1;
   if(!j.stream.write(j.file,j.data,n))return -1;
  }
  j.processed+=n;
  view.progress=int(uint64_t(j.processed)*80/j.h.bytes);
  if(j.processed<j.h.bytes)return 0;
  if(j.converting){audio::end();j.converting=false;}
  if(!j.stream.finish(j.file))return -1;
  if(pfs::close(&j.file)!=FR_OK||pfs::open(&j.file,j.stage,FA_READ)!=FR_OK||
     pfs::size(&j.file)!=storedSize(j.h,j.run))return -1;
  j.processed=0;j.verify=true;
  return 0;
 }
 void transfer(){
  if(!reap())return;
  if(!usbOpen){
   if(usb::driveMode())return;
   usbOpen=true;
   if(!usb::begin()){finishHost(true);return;}
  }
  usb::service();
  view.received=usb::received();view.usb=usb::state();view.hostReady=usb::hostReady();view.receiving=usb::receiving();
  if(view.usb==1||view.usb==2)return;
  if(view.usb!=3){finishHost(true);return;}
#ifdef PM_WRITE_ONCE
  if(!checkedInbox){
   if(!recovery.start(ordinal)){preserve();return;}
   checkedInbox=true;
  }
#endif
  if(!import){
   view.step=1;
   import=new(std::nothrow) Import;
   if(!import){
#ifdef PM_WRITE_ONCE
    if(recovery.ongoing){preserve();return;}
#endif
    ++view.skipped;oom();finishHost(false);return;
   }
   if(!usb::next(import->reader,import->name,sizeof import->name)){
#ifdef PM_WRITE_ONCE
    if(restoring&&(recovery.replay||recovery.rec.id)){preserve();return;}
#endif
    finishHost(usb::state()==4);return;
   }
   view.progress=0;
#ifdef PM_WRITE_ONCE
   if(restoring){
    if(recovery.replay){--recovery.replay;delete import;import=nullptr;return;}
    restoring=false;
    const int state=recovery.resolve();
    if(state<0){preserve();return;}
    if(state){++ordinal;++view.added;delete import;import=nullptr;return;}
   }
#endif
   return;
  }
  if(!import->inspected){
   if(!stageSong(*import)){
#ifdef PM_WRITE_ONCE
    if(blocked){preserve();return;}
#endif
    ++view.skipped;delete import;import=nullptr;
   }else import->inspected=true;
   return;
  }

  const u32 began=millis();
  int rc=0;
  for(unsigned i=0;i<8;++i){
   if(i){
    if(u32(millis()-began)>=6)break;
    Lock lock;if(closing||aborted)return;
   }
   const bool verifying=import->verify;
   rc=copySong(*import);
   if(rc||import->verify!=verifying||
      (verifying&&pfs::size(&import->file)-import->processed<=sizeof import->data))break;
  }
  if(!rc)return;
  if(rc>0){++view.added;++ordinal;}
  else{
#ifdef PM_WRITE_ONCE
   if(import->publishing){preserve();return;}
#endif
   ++view.skipped;say("Check audio and free space");
  }
  delete import;import=nullptr;
 }
 void abort(){
  if(view.usb>0&&view.usb<4){
#ifdef PM_WRITE_ONCE
   if(recovery.ongoing&&(restoring||(import&&import->publishing)||!recovery.clear())){
    preserve();return;
   }
#endif
   delete import;import=nullptr;
   if(usbOpen)usb::end();
   usbOpen=false;view.usb=0;say("Transfer cancelled");reload();
  }else if(view.usb==4)view.usb=0;
 }
 void dispatch(const Command& c){
  if(c.action==Cancel){abort();return;}
  if(!loaded||!cat||view.usb)return;
  say("");
  switch(c.action){
   case Names:names(c.a);break;
   case Page:view.list=c.a;view.first=c.b;view.alpha=c.alpha;refresh();break;
   case Play:start(c.id,c.a,c.alpha,c.shuffle);break;
   case Pause:halt();break;
   case Resume:if(view.current.id&&!view.playing)prime();break;
   case Skip:advance(c.a<0?-1:1);break;
   case Seek:
    if(view.current.id){
     bool was=view.playing;halt();
     view.position=std::min(c.id,view.current.duration-1);
     markDirty=true;
     if(was)prime();
    }
    break;
   case Shuffle:view.shuffle=c.shuffle;reorder();markDirty=true;break;
   case Repeat:view.repeat=std::clamp(c.a,0,2);markDirty=true;break;
   case Create:case Rename:case Erase:editLists(c);break;
   case Remove:if(!c.a){destroy(c.id);break;}[[fallthrough]];
   case Add:case Move:change(c);break;
   case Connect:connectHost();break;
   case Cancel:break;
  }
 }
 bool shutdown(){
  halt();
  delete import;import=nullptr;
  if(usbOpen){
#ifdef PM_WRITE_ONCE
   if(recovery.ongoing)usb::keepInbox();else
#endif
   usb::end();
   usbOpen=false;
  }
  if(!reap())return false;
  if(lists)lists->onSlice(nullptr,nullptr);
  bookmark();
  release(true);
  artwork(0,nullptr);return true;
 }
};
Engine* engine=nullptr;
}
bool open(){
 Lock lock;
 if(wanted)return true;
 wanted=true;needsOpen=true;low=false;
 return true;
}
void close(){
 bool cancelUSB;
 {
  Lock lock;
  cancelUSB=latest&&latest->usb;
  wanted=false;needsOpen=false;closing=true;head=len=0;
 }
 if(cancelUSB)usb::cancel();
}
bool snapshot(State& dst){
 Lock lock;
 if(!wanted)return false;
 if(latest&&!closing){dst=*latest;return true;}
 if(low){dst={};text(dst.status,"Low memory. Reopen Music.");return true;}
 return false;
}
bool column(u32 id,int x,u8* pixels,int n){
 if(x<0||x>=ArtSide||!pixels||n<ArtSide||!id)return false;
 Lock lock;
 if(!wanted||closing||id!=coverID||!cover)return false;
 for(int i=0;i<ArtSide;++i)pixels[i]=(*cover)[i*ArtSide+x];
 return true;
}
bool names(int first){return post(Names,first);}
bool page(int i,int at,bool alpha){return post(Page,i,at,0,alpha);}
bool play(u32 id,int i,bool alpha,bool shuffle){return post(Play,i,0,id,alpha,shuffle);}
bool pause(){return post(Pause);}
bool resume(){return post(Resume);}
bool skip(int d){return post(Skip,d);}
bool seek(u32 ms){return post(Seek,0,0,ms);}
bool shuffle(bool on){return post(Shuffle,0,0,0,false,on);}
bool repeat(int mode){return post(Repeat,mode);}
bool create(const char* s){return s&&post(Create,0,0,0,false,false,s);}
bool rename(int i,const char* s){return s&&post(Rename,i,0,0,false,false,s);}
bool erase(int i){return post(Erase,i);}
bool add(int i,u32 id){return post(Add,i,0,id);}
bool remove(int i,u32 id){return post(Remove,i,0,id);}
bool move(int i,u32 id,int d){return post(Move,i,d,id);}
bool connect(){return post(Connect);}
void eject(){if(!usb::driveMode())usb::eject();}
bool canRetry(){return !usb::driveMode()&&usb::canRetry();}
bool retry(){return !usb::driveMode()&&usb::retry();}
void cancel(){
 usb::cancel();
 Lock lock;
 if(wanted){aborted=true;head=len=0;}
}
bool busy(){
 Lock lock;
 return working||len||closing||needsOpen||aborted;
}
void service(){
 bool stop,init,abort;
 Command cmd{};bool command=false;
 {
  Lock lock;
  stop=closing;init=needsOpen&&!stop;abort=aborted;aborted=false;
  if(init)needsOpen=false;
  if(!stop&&!init&&!abort&&len&&engine&&!engine->scan){
   cmd=pending[head];head=(head+1)%Slots;--len;command=true;
  }
  working=true;
 }
 if(stop){
  if(engine&&!engine->shutdown())return;
  {Lock lock;latest=nullptr;closing=false;working=false;}
  delete engine;engine=nullptr;return;
 }
 if(init){
  engine=new(std::nothrow) Engine;
  if(engine){
#ifdef PM_WRITE_ONCE
   engine->initialize();
#else
   engine->reload();
#endif
  }
 }
 if(!engine){
  Lock lock;low=true;working=false;len=0;return;
 }
 auto& e=*engine;
 if(abort)e.abort();
 else if(e.scan)e.scanStep();
 else if(command){

  if(e.player&&e.view.playing&&(cmd.action==Page||cmd.action==Names))e.pump(false);
  e.dispatch(cmd);
 }
 if(e.cat&&!e.scan){
  if(e.lists)e.lists->release();
  e.cat->park();
 }
 if(e.usbOpen||(e.view.usb==1&&!command))e.transfer();
 else if(e.view.playing)e.pump();
 else e.reap();
 {
  Lock lock;
  e.published=e.view;e.published.pending=len>0;latest=&e.published;
  working=e.scan||e.view.playing||e.retiring||e.usbOpen||e.view.usb==1;
 }
}
}
