struct Receipt {
 usb::Frozen disk{};
 usb::Span span{};
 u32 seq=0,ordinal=0,added=0,skipped=0,id=0;
 char drive=0;
 u8 version=1,pad[2]{};
 ~Receipt(){mbedtls_platform_zeroize(this,sizeof *this);}
 bool valid()const{
  if(!seq||version!=1||disk.sectors<4096||added>ordinal||
     uint64_t(added)+skipped>UINT32_MAX/2)return false;
  if(!id)return !drive&&!span.count;
  return (drive=='0'||drive=='1')&&(!span.count||
   (drive=='0'&&span.count<=4095&&span.first<=(disk.sectors/2048) &&
    span.count<=disk.sectors/2048-span.first&&span.head<usb::PartBytes));
 }
};
struct Recovery {
 Receipt rec{};
 u32 replay=0;
 bool ongoing=false;
 static const char* slot(u32 seq){
  return (seq&1)?"0:/Pocket/Data/M00/JobA":"0:/Pocket/Data/M00/JobB";
 }
 static bool drop(u32 seq){
  auto rc=pfs::remove(slot(seq));
  return rc==FR_OK||rc==FR_NO_PATH||rc==FR_NO_FILE;
 }
 static int read(u32 seq,Receipt& r){
  pfs::File f{};
  auto rc=pfs::open(&f,slot(seq),FA_READ);
  if(rc==FR_NO_PATH||rc==FR_NO_FILE)return 0;
  if(rc!=FR_OK)return -1;
  bool ok=pfs::size(&f)==sizeof r&&readAll(f,&r,sizeof r)&&r.valid()&&((seq^r.seq)&1)==0;
  return pfs::close(&f)==FR_OK&&ok?1:-1;
 }
 int lookup(){
  Receipt a,b;
  int x=read(1,a),y=read(0,b);
  if(x<0&&!y){

   FILINFO fi{};
   if(pfs::info(slot(1),&fi)==FR_DISK_ERR&&!fi.fsize&&!strncmp(fi.fname,"P67F",4)&&
      cardOK()&&drop(1))return 0;
  }
  if(x!=1&&y!=1)return x<0||y<0?-1:0;
  rec=x==1&&(y!=1||a.seq>b.seq)?a:b;
  replay=rec.added+rec.skipped;
  ongoing=true;return 1;
 }

 bool detached(){
  FILINFO fi{};
  const char folder[26]="0:/Pocket/Swap/MusicUSB";
  auto rc=f_stat(folder,&fi);
  if((rc!=FR_NO_PATH&&rc!=FR_NO_FILE)||!cardOK())return false;
  if(rec.id&&rec.span.count){
   char live[64];filePath(live,'0',rec.id);
   rc=pfs::info(live,&fi);
   if(rc==FR_NO_FILE){
    char temp[64];filePath(temp,'0',rec.id,true);
    pfs::File f{};
    if(pfs::open(&f,temp,FA_READ)==FR_OK){
     Header h{};usb::Span run{};Yield tick;
     bool ok=header(f,h,&run)&&h.track.id==rec.id&&!memcmp(&run,&rec.span,sizeof run)&&
             eraseParts(f,h,run,tick);
     if(pfs::close(&f)!=FR_OK||!ok)return false;
    }
   }else if(rc!=FR_OK)return false;
  }
  return clear();
 }
 bool save(Receipt& r){
  if(!cardOK()||!r.valid()||!drop(r.seq))return false;
  pfs::File f{};
  if(pfs::open(&f,slot(r.seq),FA_CREATE_NEW|FA_WRITE)!=FR_OK)return false;
  bool ok=writeAll(f,&r,sizeof r);
  Receipt check;
  if(pfs::close(&f)!=FR_OK||!ok||read(r.seq,check)!=1||memcmp(&r,&check,sizeof r))return false;
  rec=r;ongoing=true;return true;
 }
 bool start(u32 ordinal){
  Receipt first;
  if(!usb::snapshotInbox(first.disk))return true;
  first.seq=1;first.ordinal=ordinal;
  return parents('0',64)&&save(first);
 }
 bool select(const Import& job,const State& s){
  if(!ongoing)return true;
  Receipt r=rec;
  ++r.seq;r.span=job.run;r.id=job.h.track.id;r.drive=job.stage[0];
  r.ordinal=job.h.ordinal-1;r.added=s.added;r.skipped=s.skipped;
  return save(r);
 }
 bool clear(){
  if(ongoing&&(!cardOK()||!drop(rec.seq^1)||!drop(rec.seq)))return false;
  rec=Receipt{};replay=0;ongoing=false;return true;
 }

 int resolve(){
  if(!rec.id)return 0;
  if(rec.drive=='1'&&(!pocketfiles::ready()||flash()!='1'))return -1;
  char path[64];filePath(path,rec.drive,rec.id);
  pfs::File f{};
  auto rc=pfs::open(&f,path,FA_READ);
  if(rc==FR_OK){
   Header h{};usb::Span run{};
   bool published=header(f,h,&run)&&h.track.id==rec.id&&h.ordinal==rec.ordinal+1&&
                  !memcmp(&run,&rec.span,sizeof run);
   if(pfs::close(&f)!=FR_OK||!published)return -1;
   char extra[64];filePath(extra,rec.drive,rec.id,true);
   return dropDuplicate(extra,path)?1:-1;
  }
  if(rc!=FR_NO_FILE||!usb::rollback(rec.span,rec.id))return -1;
  filePath(path,rec.drive,rec.id,true);
  rc=pfs::remove(path);
  return rc==FR_OK||rc==FR_NO_FILE?0:-1;
 }
};
