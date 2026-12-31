static_assert(PartBytes==Page*PagesPerFile);
bool snapshotInbox(Frozen& frozen){
 if(!inbox||!inbox->keys||phase.load()!=3||aborting||driveMode())return false;
 frozen.sectors=inbox->sectors;frozen.id=inbox->id;
 memcpy(frozen.seed,inbox->keys->data,32);
 return true;
}
bool resumeInbox(const Frozen& frozen){
 if(inbox||phase||driveMode()||!storage::mounted()||!pocketfiles::sd()||frozen.sectors<4096)return false;
 storage::usbSession(true);
 aborting=false;requested=false;unloaded=false;countBytes(0);issue="";phase=1;
 inbox=new(std::nothrow) Inbox;
 if(!inbox)return fail("Memory busy");
 auto& v=*inbox;
 v.card=true;v.drive='0';v.serial=1;
 v.exLayout(uint64_t(frozen.sectors)*Sector);v.id=frozen.id;
 v.keys=new(std::nothrow) Stage::Keys;

 if(!v.sectors||!v.keys||!vault50::passwordRandom(v.keys->spill,32)||
    !v.cleanup(false,true))return fail("Cannot resume import");
 memcpy(v.keys->data,frozen.seed,32);
 if(!v.frozen())return fail("Cannot resume import");
 phase=3;return true;
}
bool extent(Span& out){
 if(!inbox||!inbox->keys||!inbox->linearRun||phase.load()!=3||aborting)return false;
 const auto start=inbox->startOf(le32(reinterpret_cast<const Byte*>(inbox->label)));
 const Word a=(start+PartBytes-1)/PartBytes,b=(start+inbox->size)/PartBytes;
 if(a>=b||b>MapPages/PagesPerFile)return false;
 out={a,b-a,Word(uint64_t(a)*PartBytes-start)};
 return true;
}
bool partKey(Word index,Byte* out){
 return inbox&&inbox->keys&&index<MapPages/PagesPerFile&&phase.load()==3&&!aborting&&
        inbox->keys->derive(index,out);
}

Word verifyPages(Word p){
 if(!inbox||!inbox->keys||phase.load()!=3||aborting||p>=MapPages)return 0;
 auto& v=*inbox;
 const Word i=p/PagesPerFile,slot=p%PagesPerFile;
 if(!v.seal()||!v.openSegment(i,false)||v.opened!=int(i))return 0;
 v.page=Invalid;
 constexpr Word base=sizeof Signature+64+28;
 if(!slot){
  if(f_size(&v.file)!=base+PagesPerFile*sizeof(Packet))return 0;
  for(auto b:v.present)if(b!=255)return 0;
  if(!v.scratch){
   if(ESP.getFreeHeap()>=16*1024&&ESP.getMaxAllocHeap()>=4*1024)
    v.scratch=new(std::nothrow) Byte[Page];
  }
 }
 if(!v.scratch||slot==PagesPerFile-1)
  return v.position(p,false)&&v.packet(p,v.clear,Page,false)?Page:0;
 if(!v.position(p,false,2))return 0;
 auto buf=reinterpret_cast<Byte*>(&v.wire);
 constexpr unsigned len=2*sizeof(Packet),shift=base%4;
 UINT n=0;
 if(v.checked([&]{return f_read(&v.file,buf+shift,len,&n);})!=FR_OK||n!=len)return 0;
 memmove(buf,buf+shift,len);
 for(unsigned j=0;j<2;j++)if(!v.decrypt(v.wire.part[j],p+j,v.scratch,Page))return 0;
 return Page*2;
}
void endVerification(){if(inbox&&!driveMode())inbox->releaseBurst();}
void partPath(char* name,Word id,Word i){
 memset(name,0,64);
 snprintf(name,64,"0:/Pocket/Data/M%02X/%08X/%04X.MUS",unsigned(id&63),unsigned(id),unsigned(i));
}
static bool parked(){
 if(!inbox||!inbox->keys||phase.load()!=3||aborting)return false;
 auto& v=*inbox;
 v.releaseBurst();
 if(!v.sync()||!v.finish()||!v.medium())return false;
 v.page=v.missing=Invalid;
 return true;
}
bool adopt(const Span& run,Word id,Word i){
 if(i>=run.count||!parked())return false;
 char src[48],dst[64];
 inbox->path(src,run.first+i);partPath(dst,id,i);
 if(!i){
  auto slash=strrchr(dst,'/');*slash=0;

  if(f_mkdir(dst)!=FR_OK)return false;
  *slash='/';
 }
 return f_rename(src,dst)==FR_OK;
}

bool detachDuplicate(FIL& extra,const FIL& live){
#if defined(FF_DEFINED) && FF_DEFINED==86604
 const auto fs=live.obj.fs;
 if(!fs||fs!=extra.obj.fs||extra.obj.id!=live.obj.id||fs->fs_type>FS_FAT32||
    (extra.dir_sect==live.dir_sect&&extra.dir_ptr==live.dir_ptr)||
    live.obj.sclust<2||live.obj.sclust>=fs->n_fatent||!f_size(&live)||
    extra.obj.sclust!=live.obj.sclust||f_size(&extra)!=f_size(&live)||
    f_tell(&extra)!=0||extra.err||live.err||!(extra.flag&FA_WRITE))return false;
 UINT put=0;

 if(f_write(&extra,"",0,&put)!=FR_OK||put)return false;
 extra.obj.sclust=0;extra.obj.objsize=0;
 return f_sync(&extra)==FR_OK;
#else
 (void)extra;(void)live;
 return false;
#endif
}
static bool restoreAlias(const char* dst,const char* src){
 FIL extra{},live{};
 if(f_open(&live,src,FA_READ)!=FR_OK)return false;
 bool ok=false;
 if(f_open(&extra,dst,FA_READ|FA_WRITE)==FR_OK){
  ok=f_size(&live)==sizeof Signature+92+PagesPerFile*sizeof(Packet)&&
     (!f_size(&extra)||detachDuplicate(extra,live));
  if(f_close(&extra)!=FR_OK)ok=false;
 }
 if(f_close(&live)!=FR_OK||!ok||!inbox->medium())return false;
 FILINFO info{};
 return f_stat(dst,&info)==FR_OK&&!info.fsize&&f_unlink(dst)==FR_OK;
}

bool rollback(const Span& run,Word id){
 if(!run.count)return true;
 if(!parked())return false;
 char src[48],dst[64];
 for(Word i=0;i<run.count;i++){
  if(!inbox->medium()||aborting)return false;
  inbox->path(src,run.first+i);partPath(dst,id,i);
  FILINFO fi{};
  auto rc=f_stat(dst,&fi);
  if(rc==FR_NO_FILE||rc==FR_NO_PATH){
   if(f_stat(src,&fi)!=FR_OK)return false;
   continue;
  }
  if(rc!=FR_OK||fi.fattrib&(AM_DIR|AM_HID|AM_SYS|AM_RDO))return false;
  rc=f_stat(src,&fi);
  if(rc==FR_OK){
   if(!restoreAlias(dst,src))return false;
  }else if(rc!=FR_NO_FILE||f_rename(dst,src)!=FR_OK)return false;
  if(!(i%16))delay(1);
 }
 *strrchr(dst,'/')=0;
 auto rc=f_unlink(dst);
 return rc==FR_OK||rc==FR_NO_PATH||rc==FR_NO_FILE;
}
