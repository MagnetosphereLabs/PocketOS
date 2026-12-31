constexpr int SongShards=64;
int shardOf(char drive,u32 id){
 return drive=='0'&&pocketfiles::sd()?int(id&(SongShards-1)):-1;
}
bool scanPath(char* path,char drive,int shard){
 if(shard==-1)snprintf(path,64,"%c:/Pocket/Data/Files/Music",drive);
 else if(shard<0||shard>=SongShards||drive!='0'||!pocketfiles::sd())return false;
 else snprintf(path,64,"%c:/Pocket/Data/M%02X",drive,unsigned(shard));
 return true;
}
void filePath(char* path,char drive,u32 id,bool stage=false,int shard=-2){
 if(!scanPath(path,drive,shard==-2?shardOf(drive,id):shard)){*path=0;return;}
 const size_t n=strlen(path);
 snprintf(path+n,64-n,"/%c%08lx",stage?'T':'S',(unsigned long)id);
}
bool parents(char drive,u32 id){
 auto folder=[](const char* path){
  FILINFO fi{};
  auto rc=pfs::info(path,&fi);
  if(rc==FR_NO_FILE&&pfs::mkdir(path)==FR_OK)rc=pfs::info(path,&fi);
  return rc==FR_OK&&(fi.fattrib&AM_DIR)&&!(fi.fattrib&(AM_SYS|AM_HID|AM_RDO));
 };
 int shard=shardOf(drive,id);
 char path[64];
 for(auto dir:{"","/Data","/Data/Files"}){
  if(shard>=0&&!strcmp(dir,"/Data/Files"))break;
  snprintf(path,sizeof path,"%c:/Pocket%s",drive,dir);
  if(!folder(path))return false;
 }
 return scanPath(path,drive,shard)&&folder(path);
}
