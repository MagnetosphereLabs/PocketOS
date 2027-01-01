struct Parts {
 usb::Span span{};
 static constexpr u32 Page=2048,Pages=usb::PartBytes/Page,Packet=28+Page;
 static constexpr char Signature[]="Pocket Music scratch 1";
 static constexpr u32 Base=sizeof Signature+28+Pages/8;
 static_assert(Pages==512&&Packet%4==0);

 struct Segment {
  FIL file{};
  mbedtls_gcm_context aes;
  u32 index=UINT32_MAX;
  Segment(){mbedtls_gcm_init(&aes);}
  Segment(const Segment&)=delete;
  ~Segment(){close();mbedtls_gcm_free(&aes);}
  bool close(){
   if(index==UINT32_MAX)return true;
   index=UINT32_MAX;
   return f_close(&file)==FR_OK;
  }
  bool fetch(void* data,UINT len){
   UINT n=0;
   return f_read(&file,data,len,&n)==FR_OK&&n==len;
  }
  bool decrypt(const u8* wire,u8* clear,u32 n,u32 aad){
   return !mbedtls_gcm_auth_decrypt(&aes,n,wire,12,reinterpret_cast<const u8*>(&aad),
                                    sizeof aad,wire+12,16,wire+28,clear);
  }
  bool open(pfs::File& manifest,u32 keyOffset,const char* name,u32 i,u32 absolute,u8* sector=nullptr){
   if(!close()||!cardOK()||uint64_t(keyOffset)+32ull*(i+1)>pfs::size(&manifest))return false;
   alignas(4) u8 key[32];
   // ESP32-S3 GCM retains per-key state. Start fresh for each music segment.
   mbedtls_gcm_free(&aes);mbedtls_gcm_init(&aes);
   const bool valid=pfs::seek(&manifest,keyOffset+32*i)==FR_OK&&readAll(manifest,key,sizeof key)&&
                    !mbedtls_gcm_setkey(&aes,MBEDTLS_CIPHER_ID_AES,key,256);
   mbedtls_platform_zeroize(key,sizeof key);
   if(!valid)return false;
   const auto rc=sector?f_open_window(&file,name,FA_READ,sector,512):f_open(&file,name,FA_READ);
   if(rc!=FR_OK)return false;
   index=absolute;
   char magic[sizeof Signature];
   alignas(4) u8 map[Pages/8],wire[28+sizeof map];
   if(f_size(&file)!=Base+Pages*Packet||!fetch(magic,sizeof magic)||
      memcmp(magic,Signature,sizeof magic)||!fetch(wire,sizeof wire))return false;
   if(!decrypt(wire,map,sizeof map,UINT32_MAX-index))return false;
   for(auto b:map)if(b!=0xff)return false;
   return true;
  }
 };

 struct Ready:Segment {
  alignas(4) u8 sector[512];
  std::unique_ptr<Ready> next;
  ~Ready(){close();}
 };
 struct Window:Segment {
  alignas(4) u8 clear[Page];
  alignas(4) u8 sector[512];
  static_assert(sizeof(audio::MpegFrame)>=Packet+Base%4);
  std::unique_ptr<audio::MpegFrame> frame{new(std::nothrow) audio::MpegFrame};
  u32 cached=UINT32_MAX;
  std::unique_ptr<Ready> ready;
  bool smallReads=false;
  void stage(pfs::File& manifest,u32 id,u32 keyOffset,const usb::Span& span){
   if(!span.count||span.count>8||index==UINT32_MAX||ready)return;
   for(u32 i=0;i<span.count;++i){
    if(index==span.first+i)continue;
#ifdef POCKET_NATIVE_PAGING
    if(ESP.getFreeHeap()<12288+sizeof(Ready))break;
#endif
    std::unique_ptr<Ready> next(new(std::nothrow) Ready);
    if(!next)break;
    char path[64];usb::partPath(path,id,i);
    if(!next->open(manifest,keyOffset,path,i,span.first+i,next->sector))break;
    next->next=std::move(ready);
    ready=std::move(next);
   }
  }
  void invalidate(){
   ready.reset();close();cached=UINT32_MAX;
   mbedtls_platform_zeroize(clear,sizeof clear);
   mbedtls_gcm_free(&aes);mbedtls_gcm_init(&aes);
  }
  ~Window(){
   close();mbedtls_platform_zeroize(clear,sizeof clear);
   if(frame)mbedtls_platform_zeroize(frame.get(),sizeof *frame);
  }
  bool load(pfs::File& manifest,u32 id,u32 keyOffset,u32 i,u32 absolute,u32 slot){
   const u32 page=absolute*Pages+slot;
   if(cached==page)return true;
   Segment* source=this;
   if(index!=absolute){
    for(auto item=ready.get();item;item=item->next.get()){
     if(item->index==absolute){source=item;break;}
    }
    if(source==this){
     char path[64];usb::partPath(path,id,i);
     if(!open(manifest,keyOffset,path,i,absolute,sector))return false;
    }
   }
   const u32 target=Base+slot*Packet;
   auto& stream=source->file;
   if(f_tell(&stream)!=target&&(f_lseek(&stream,target)!=FR_OK||f_tell(&stream)!=target))return false;

   u8* buf=reinterpret_cast<u8*>(frame.get());
   if(smallReads){
    for(u32 off=0;off<Packet;off+=512)
     if(!source->fetch(buf+Base%4+off,std::min(512u,Packet-off)))return false;
   }else if(!source->fetch(buf+Base%4,Packet))return false;
   memmove(buf,buf+Base%4,Packet);
   if(!source->decrypt(buf,clear,Page,page))return false;
   cached=page;
   return true;
  }
 };
 std::unique_ptr<Window> window;
 void close(){window.reset();}
 bool prepare(){
  if(!window)window.reset(new(std::nothrow) Window);
  if(window&&window->frame)return true;
  close();return false;
 }
 bool read(pfs::File& manifest,u32 id,u32 keyOffset,u32 off,void* dst,size_t n){
  if(!manifest.active||manifest.writing||manifest.failed||!vault50::key()||
     !id||!span.count||span.count>UINT32_MAX/usb::PartBytes||
     span.first>(1u<<30)/Pages-span.count||
     off>span.count*usb::PartBytes||n>span.count*usb::PartBytes-off)return false;
  if(!n)return true;
  if(!dst||!prepare())return false;
  for(size_t done=0;done<n;){
   const u32 i=off/usb::PartBytes,slot=(off%usb::PartBytes)/Page,at=off%Page;
   if(!window->load(manifest,id,keyOffset,i,span.first+i,slot)){
    window->invalidate();
    window->smallReads=true;
    if(done)mbedtls_platform_zeroize(dst,done);
    return false;
   }
   const auto take=std::min<size_t>(Page-at,n-done);
   memcpy(static_cast<u8*>(dst)+done,window->clear+at,take);
   done+=take;off+=take;
  }
  return true;
 }
};

bool eraseParts(pfs::File& manifest,const Header& h,const usb::Span& span,Yield& tick){
 const u32 keys=dataOffset(h)+sizeof span;
 char path[64];
 usb::partPath(path,h.track.id,0);
 *strrchr(path,'/')=0;
 FILINFO fi{};
 auto rc=f_stat(path,&fi);
 if(rc==FR_NO_FILE||rc==FR_NO_PATH)return true;
 if(rc!=FR_OK||!(fi.fattrib&AM_DIR)||(fi.fattrib&(AM_HID|AM_SYS|AM_RDO))||
    strcasecmp(fi.fname,strrchr(path,'/')+1))return false;
 Parts::Segment segment;
 for(u32 i=0;i<span.count;++i){
  if(!tick.check())return false;
  usb::partPath(path,h.track.id,i);
  rc=f_stat(path,&fi);
  if(rc==FR_NO_FILE)continue;
  if(rc!=FR_OK||(fi.fattrib&(AM_DIR|AM_HID|AM_SYS|AM_RDO))||
     strcasecmp(fi.fname,strrchr(path,'/')+1)||
     !segment.open(manifest,keys,path,i,span.first+i)||!segment.close()||
     !cardOK()||f_unlink(path)!=FR_OK)return false;
 }
 *strrchr(path,'/')=0;
 FF_DIR dir{};
 if(f_opendir(&dir,path)!=FR_OK)return false;
 rc=f_readdir(&dir,&fi);
 if(f_closedir(&dir)!=FR_OK||rc!=FR_OK)return false;

 return fi.fname[0]||(cardOK()&&f_unlink(path)==FR_OK);
}
bool eraseTrack(const char* path,u32 id,bool tombstone=false,Yield* cooperate=nullptr){
 if(!path||!id)return false;
 char live[64],dead[64];
 filePath(live,'0',id);
 strcpy(dead,live);strrchr(dead,'/')[1]='D';
 if(tombstone){

  if(strcasecmp(path,dead)||!cardOK())return false;
  FILINFO fi{};
  const auto rc=pfs::info(live,&fi);
  if(rc==FR_OK)return dropDuplicate(dead,live);
  if(rc!=FR_NO_FILE)return false;
 }

 std::unique_ptr<pfs::File> file(new(std::nothrow) pfs::File{});
 if(!file)return false;
 auto& manifest=*file;
 Header h{};
 usb::Span span{};
 if(!tombstone){
  if(pfs::open(&manifest,path,FA_READ)!=FR_OK)return false;
  const bool valid=header(manifest,h,&span)&&h.track.id==id;
  if(pfs::close(&manifest)!=FR_OK||!valid)return false;
  if(h.magic==Magic)return pfs::remove(path)==FR_OK;
  if(h.magic!=Mapped||strcasecmp(path,live)||!cardOK()||pfs::move(live,dead)!=FR_OK)return false;
 }

 bool ok=pfs::open(&manifest,dead,FA_READ)==FR_OK;
 if(ok){
  Yield local;
  ok=header(manifest,h,&span)&&h.magic==Mapped&&h.track.id==id&&
     cardOK()&&eraseParts(manifest,h,span,cooperate?*cooperate:local);
  if(pfs::close(&manifest)!=FR_OK)ok=false;
 }
 if(ok)ok=cardOK()&&pfs::remove(dead)==FR_OK;
 return !tombstone||ok;
}
