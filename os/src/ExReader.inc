struct ExWindow {
 Byte* bytes=nullptr;
 Word sector=Invalid;
 ~ExWindow(){delete[] bytes;}
} exWindow;
void exInvalidate(){exWindow.sector=cache=Invalid;}
bool exBit(Word c,bool& value){
 if(!range(c))return false;
 const Word bit=c-2;
 const Word sector=bit/(8*Sector);
 if(exWindow.sector!=sector){
  if(!exWindow.bytes)exWindow.bytes=new(std::nothrow) Byte[Sector];
  exWindow.sector=Invalid;
  if(!exWindow.bytes||!transfer(startOf(exBitmap())+uint64_t(sector)*Sector,
                              exWindow.bytes,Sector))return false;
  exWindow.sector=sector;
 }
 value=marked(exWindow.bytes,bit%(8*Sector));return true;
}
bool exAllocated(Word c){
 bool value=false;
 return exBit(c,value)&&value;
}
static uint64_t exQword(const Byte* p){
 return le32(p)|(uint64_t(le32(p+4))<<32);
}
bool exMetadata(){
 exInvalidate();
 if(!ex||!range(exRoot()))return false;

 for(Word i=0;i<12;++i){
  exInitial(fat,i);
  const Word p=i/(Page/Sector);
  if(!get(p))return false;
  const auto actual=clear+(i%(Page/Sector))*Sector;
  if(!i){
   if(actual[106]&1)return false;
   fat[106]=actual[106];fat[107]=actual[107];fat[112]=actual[112];
  }
  if(memcmp(actual,fat,Sector))return false;
 }

 if(!transfer(startOf(exRoot())+32,fat,64))return false;
 if(fat[0]!=0x81||fat[1]!=0||le32(fat+20)!=exBitmap()||
    exQword(fat+24)!=exBitmapBytes()||fat[32]!=0x82||
    le32(fat+36)!=0xe619d30d||le32(fat+52)!=exUpcase()||
    exQword(fat+56)!=5836)return false;
 for(Word c=exBitmap();c<=exRoot();++c){
  if(!exAllocated(c))return false;
  if(c!=exRoot()&&link(c)!=(c+1<exUpcase()?c+1:Eoc))return false;
 }
 return true;
}

struct ExEntry {
 uint64_t slots[19];
 Byte raw[32];
 Word first,count;
 uint64_t length,validLen;
 Byte parts;
 bool linear;
};
static size_t exPrefix(const char* s,size_t maximum){
 size_t n=std::min(maximum,strlen(s));
 while(n&&(Byte(s[n])&0xc0)==0x80)--n;
 return n;
}
static const char* exTail(const char* s,size_t count){
 const auto n=strlen(s);
 if(n<=count)return s;
 s+=n-count;
 while((Byte(*s)&0xc0)==0x80)++s;
 return s;
}
static uint16_t exChecksum(uint16_t sum,const Byte* d,bool primary){
 for(unsigned j=0;j<32;j++){
  if(primary&&(j==2||j==3))continue;
  sum=uint16_t(((sum>>1)|(sum<<15))+d[j]);
 }
 return sum;
}

void exAppend(size_t& n,Word c){
 if(n+4>=sizeof label){
  label[n]=0;
  const auto prefix=exPrefix(label,sizeof(label)-65);
  const auto tail=exTail(label,32);
  const size_t left=strlen(tail);
  memcpy(label+prefix,"...",3);
  memmove(label+prefix+3,tail,left);
  n=prefix+3+left;
 }
 if(c<128)label[n++]=char(c);
 else{
  if(c>=65536)label[n++]=char(0xf0|(c>>18));
  if(c>=2048)label[n++]=char((c>=65536?0x80:0xe0)|((c>>12)&63));
  label[n++]=char((c>=2048?0x80:0xc0)|((c>>6)&63));
  label[n++]=char(0x80|(c&63));
 }
}

int exSlot(Cursor& cur,Byte* raw,uint64_t& where,uint64_t& budget){
 if(cur.index>=spc*(Sector/32)){
  const Word next=cur.linear?(cur.remaining==1?Eoc:cur.current+1):link(cur.current);
  if(cur.remaining==1)return next==Eoc?0:-1;
  if(next==Eoc)return cur.remaining?-1:0;
  if(next<exFirstUser()||!range(next))return -1;
  if(cur.remaining)--cur.remaining;
  cur.current=next;cur.index=0;
 }
 if(!budget||aborting||!range(cur.current))return -1;
 if(!cur.index&&(!exAllocated(cur.current)||(used&&!claim(cur.current))))return -1;
 if(!(--budget&255)&&Word(millis()-tick)>=16){delay(1);tick=millis();}
 where=startOf(cur.current)+32*cur.index++;
 if(!transfer(where,raw,32))return -1;
 return raw[0]?1:0;
}
int exEntry(Cursor& cur,ExEntry& e,uint64_t& budget){
 for(;;){
  int result=exSlot(cur,e.raw,e.slots[0],budget);
  if(result!=1)return result;
  if(e.raw[0]!=0x85)continue;
  unsigned secondaries=e.raw[1];
  if(secondaries<2)return -1;
  auto sum=exChecksum(0,e.raw,true);
  Byte b[32];
  if(exSlot(cur,b,e.slots[1],budget)!=1||b[0]!=0xc0||!(b[1]&1)||!b[3])return -1;
  sum=exChecksum(sum,b,false);
  e.linear=b[1]&2;
  e.first=le32(b+20);
  e.length=exQword(b+24);
  e.validLen=exQword(b+8);
  const unsigned units=b[3],names=(units+14)/15;
  if(1+names>secondaries)return -1;
  e.parts=secondaries==1+names?Byte(secondaries+1):0;
  size_t n=0;
  Word highSurrogate=0;
  for(unsigned j=0;j<secondaries-1;++j){
   uint64_t at;
   if(exSlot(cur,b,at,budget)!=1)return -1;
   sum=exChecksum(sum,b,false);
   if(j>=names){
    if((b[0]&0xe0)!=0xe0)return -1;
    continue;
   }
   if(b[0]!=0xc1)return -1;
   e.slots[j+2]=at;
   for(unsigned k=0;k<15&&15*j+k<units;++k){
    Word code=le16(b+2+k*2);
    if(code<32||(code<=126&&strchr("/\\:*?\"<>|",int(code))))return -1;
    if(highSurrogate){
     if(code>=0xdc00&&code<0xe000)code=0x10000+((highSurrogate-0xd800)<<10)+code-0xdc00;
     else exAppend(n,0xfffd);
     highSurrogate=0;
    }
    if(code>=0xd800&&code<0xdc00){highSurrogate=code;continue;}
    exAppend(n,code>=0xdc00&&code<0xe000?0xfffd:code);
   }
  }
  if(sum!=le16(e.raw+2))return -1;
  if(highSurrogate)exAppend(n,0xfffd);
  label[n]=0;
  if((e.raw[4]&6)||!n||label[0]=='.'||!strcasecmp(label,"System Volume Information")||
     !strcasecmp(label,"$RECYCLE.BIN")||!strcasecmp(label,"__MACOSX"))continue;
  const auto stride=spc*Sector;
  if(e.validLen>e.length||e.length>uint64_t(clusters)*stride)return -1;
  e.count=e.length?Word((e.length-1)/stride+1):0;
  if(e.count){
   if(e.first<exFirstUser()||!range(e.first)||
      (e.linear&&e.count>clusters-(e.first-2)))return -1;
  }else if(e.first||e.linear)return -1;
  if((e.raw[4]&AM_DIR)&&(!e.count||e.validLen!=e.length||e.length%stride))return -1;
  if(!e.parts)e.raw[4]|=1;
  return 1;
 }
}

uint64_t exBudget=0;
bool exFrozen(){
 if(!exMetadata())return false;
 dir={exRoot(),0,0,false};
 exBudget=uint64_t(clusters)*spc*(Sector/32);
 return true;
}
bool exNextSong(Reader& out,char* name,size_t cap){
 static const char* const suffixes[]={".mp3",".mp2",".mp1",".wav",".wave",".aif",".aiff",".aifc",".flac"};
 auto bad=[](){return fail("Invalid music volume");};
 ExEntry e;
 while(!aborting){
  int rc=exEntry(dir,e,exBudget);
  if(rc<0)return bad();
  if(!rc){
   if(!depth)return false;
   if(!pop())return bad();
   continue;
  }
  if(e.raw[4]&AM_DIR){
   if(depth>=clusters||!storeCursor(depth,dir,true))return bad();
   ++depth;
   dir={e.first,0,e.count,e.linear};
   continue;
  }

  if(!e.length||e.validLen!=e.length||e.length>UINT32_MAX)continue;
  const char* suffix=strrchr(label,'.');
  bool accept=false;
  if(suffix)for(auto ext:suffixes)if(!strcasecmp(ext,suffix)){accept=true;break;}
  if(!accept)continue;
  const auto ext=strlen(suffix);
  if(cap<=ext+1)return bad();
  const auto prefix=exPrefix(label,std::min<size_t>(cap-1-ext,suffix-label));
  memcpy(name,label,prefix);memcpy(name+prefix,suffix,ext+1);
  contiguous=e.linear;
  if(!valid(e.first,Word(e.length))){name[0]=0;return bad();}
  song={e.first,0};size=Word(e.length);
  out={size,this,readTrack};return true;
 }
 return false;
}
