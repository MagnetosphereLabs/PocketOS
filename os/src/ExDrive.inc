bool absent(const char* pathName){
 FILINFO st{};
 return f_stat(pathName,&st)==FR_NO_FILE;
}
bool clearStage(){
 if(!medium()||!absent(exKeyPath))return false;
 uint64_t n=0,high=0;
 ex=true;
 if(absent(stagePath))return allocation(n,high,false)&&!n;
 dirty=false;page=missing=Invalid;changed=false;
 if(!loadKey(false,true)||!allocation(n,high,false,true)||!medium()||
    f_unlink(stagePath)!=FR_OK)return false;
 page=missing=Invalid;
 exInvalidate();fault=nullptr;
 return true;
}
bool exClean(){
 Byte flags[2];
 return transfer(106,flags,2)&&!(le16(flags)&6);
}
bool prepareEx(bool create){
 if(!exSpan(exMax))return stopped("Check drive size");
 blankRanges(ranges);
 uint64_t allocated=0,highest=0;
 if(create&&!allocation(allocated,highest,false))return stopped("Check drive storage");
 if(!exMetadata())return stopped("Check exFAT drive");
 if(!create)return true;

 const auto want=std::max(space.logical(space.budget+allocated),highest)/Sector;
 const auto minimum=std::max<Word>(4096,data+(exFirstUser()-1)*spc);
 Word span=std::min<uint64_t>(exMax,std::max<uint64_t>(minimum,want));
 Word next=(span-data)/spc;
 const Word covered=(ranges.first[1]-data)*(8*Sector);
 for(Word c=std::min(clusters,covered)+1;allocated&&c>next+1;){
  bool owned;
  if(!exBit(c,owned))return stopped("Check allocation map");
  if(owned){span=data+(c-1)*spc;break;}
  const Word bit=c-2;
  if(!(bit%32768))delay(1);

  c-=exWindow.bytes[(bit/8)%Sector]?1:1+bit%8;
 }
 page=Invalid;exInvalidate();
 return exSpan(span);
}
bool exRemove(const ExEntry& e){
 if(!e.parts||(e.raw[4]&AM_RDO))return stopped("File is read-only");
 if(!exClean())return stopped("Eject on the computer first");

 for(Word i=0,c=e.first;i<e.count;++i){
  if(c<exFirstUser()||!exAllocated(c))return false;
  if(!e.linear){
   c=link(c);
   if(i+1==e.count?c!=Eoc:!range(c))return false;
  }else ++c;
  if(!(i%2048))delay(1);
 }

 for(Word j=0;j<e.parts;j++){
  Byte b=Byte(j==0?5:j==1?0x40:0x41);
  if(!transfer(e.slots[j],&b,1,true))return false;
 }
 if(!sync())return false;
 for(Word i=0,c=e.first;i<e.count;++i){
  const Word next=e.linear?c+1:link(c);
  if(!exAllocated(c))return false;
  const Word bit=c-2;
  exWindow.bytes[(bit/8)%Sector]&=Byte(~(1u<<(bit%8)));
  if(!e.linear){
   Byte zero[4]{};
   if(!transfer(uint64_t(reserved())*Sector+c*4,zero,4,true))return false;
   cache=Invalid;
  }
  if(i+1==e.count||(next-2)/(8*Sector)!=exWindow.sector){
   const auto pos=startOf(exBitmap())+uint64_t(exWindow.sector)*Sector;
   if(!transfer(pos,exWindow.bytes,Sector,true))return false;
  }
  c=next;
  if(!(i%2048))delay(1);
 }
 exInvalidate();
 return sync();
}
struct ExLevel {Cursor cur;char prefix[22];};
bool exList(pdrive::State& s,Target* targets,Word removeIndex){
 struct Parents {
  ExLevel* stack=nullptr;
  unsigned level=0,limit=0;
  ~Parents(){delete[] stack;}
 } path;
 ExLevel here{{exRoot(),0,0,false},{}};
 uint64_t budget=uint64_t(clusters)*spc*(Sector/32);
 Word index=0;
 ExEntry e;
 for(;;){
  int rc=exEntry(here.cur,e,budget);
  if(rc<0)return false;
  if(!rc){
   if(!path.level)return removeIndex==Invalid;
   here=path.stack[--path.level];continue;
  }
  if(e.raw[4]&AM_DIR){
   if(e.first==here.cur.current||path.level>=clusters)return false;
   for(unsigned i=0;i<path.level;i++)if(e.first==path.stack[i].cur.current)return false;
   if(path.level==path.limit){
    if(path.limit>=65536)return false;
    const auto n=path.limit?2*path.limit:4;
    auto up=new(std::nothrow) ExLevel[n];
    if(!up)return false;
    if(path.limit)memcpy(up,path.stack,path.limit*sizeof *up);
    delete[] path.stack;path.stack=up;path.limit=n;
   }
   path.stack[path.level++]=here;
   here.cur={e.first,0,e.count,e.linear};
   snprintf(here.prefix,sizeof here.prefix,"%.*s/",int(exPrefix(label,20)),label);
   continue;
  }
  if(index==removeIndex&&removeIndex!=Invalid){
   if(index<s.first||index-s.first>=4)return false;
   const auto& saved=targets[index-s.first];
   if(saved.at!=e.slots[0]||memcmp(saved.raw,e.raw,32))return stopped("Files changed. Refresh the list.");
   return exRemove(e);
  }
  if(removeIndex==Invalid&&index>=s.first){
   if(s.count>=4){s.more=true;return true;}
   auto& token=targets[s.count];token.at=e.slots[0];memcpy(token.raw,e.raw,32);
   auto& row=s.rows[s.count++];
   row.size=e.length;
   size_t n=strlen(label);
   if(n+strlen(here.prefix)<sizeof row.name)snprintf(row.name,sizeof row.name,"%s%s",here.prefix,label);
   else if(n<sizeof row.name)strcpy(row.name,label);
   else snprintf(row.name,sizeof row.name,"%.*s...%s",int(exPrefix(label,47)),label,exTail(label,21));
  }
  if(++index==Invalid)return false;
 }
}
