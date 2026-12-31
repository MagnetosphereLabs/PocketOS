struct Migration {
 Volume& src;
 Volume& dst;
 struct Level {
  Word first,current,offset;
  uint64_t out;
  Level* up;
 };
 Level* top=nullptr;
 Word next=0,left=0,allocated=0,mapBlock=Invalid,mapFiles=0;
 bool verify=false;
 Byte set[19*32]{},alias[32]{},claims[Sector]{};
 unsigned names=0;
 Migration(Volume& a,Volume& b):src(a),dst(b){}
 ~Migration(){
  while(top)popLevel();
  mbedtls_platform_zeroize(set,sizeof set);
 }
 void popLevel(){auto p=top;top=p->up;delete p;}
 bool emit(uint64_t pos,Byte* data,unsigned n){
  if(!verify)return dst.transfer(pos,data,n,true);
  while(n){
   const auto take=std::min<unsigned>(n,Page-pos%Page);
   if(!dst.get(Word(pos/Page))||memcmp(data,dst.clear+pos%Page,take))return false;
   pos+=take;data+=take;n-=take;
  }
  return true;
 }

 bool visit(Word c){
  if(!src.range(c)||!left)return false;
  --left;
  if(!(left&127))delay(1);
  if(verify)return true;
  const auto block=c/(Sector*8);
  if(block!=mapBlock){
   if(mapBlock!=Invalid){
    auto p=MapPages+mapBlock/(Page/Sector);
    if(!dst.get(p))return false;
    memcpy(dst.clear+(mapBlock%(Page/Sector))*Sector,claims,Sector);
    dst.dirty=true;
    mapFiles|=1u<<((p-MapPages)/PagesPerFile);
    if(!dst.get(MapPages+block/(Page/Sector)))return false;
    memcpy(claims,dst.clear+(block%(Page/Sector))*Sector,Sector);
   }
   mapBlock=block;
  }
  const Word bit=c%(Sector*8);
  if(marked(claims,bit))return false;
  mark(claims,bit);return true;
 }
 bool countAllocated(){
  const Word start=src.reserved();
  const Word count=std::min<Word>((src.clusters+129)/128,
       std::max(src.ranges.first[0]-start,src.ranges.first[1]-start-src.fats));
  for(Word s=0;s<count;++s){
   if(!(s&127))delay(1);
   if(!src.transfer(uint64_t(start+s)*Sector,src.fat,Sector)||
      !src.transfer(uint64_t(start+s+src.fats)*Sector,dst.fat,Sector))return false;
   for(Word k=s?0:2;k<128&&s*128+k<src.clusters+2;++k){
    const auto x=le32(src.fat+4*k)&0x0fffffff;
    if(x!=(le32(dst.fat+4*k)&0x0fffffff))return false;
    if(x)++allocated;
   }
  }
  src.cache=dst.cache=Invalid;
  return allocated!=0;
 }

 void unit(unsigned i,Word code){put16(set+66+(i/15)*32+(i%15)*2,code);}
 Word unit(unsigned i){return le16(set+66+(i/15)*32+(i%15)*2);}
 bool shortName(){
  names=0;
  for(unsigned i=0;i<11;++i){
   if(i==8&&alias[i]!=' ')unit(names++,'.');
   Byte c=alias[i];if(c==' ')continue;
   if(c<32||c>126)return false;
   if((alias[12]&(i<8?8:16))&&c>='A'&&c<='Z')c+=32;
   unit(names++,c);
  }
  return names!=0;
 }

 int entry(Level& dir,bool audit){
  memset(set,0,sizeof set);
  unsigned seq=0,parts=0;
  Byte check=0;
  for(;;){
   if(dir.current==Eoc)return parts?-1:0;
   if(!src.range(dir.current))return -1;
   if(!dir.offset&&audit&&!visit(dir.current))return -1;
   if(!src.transfer(src.startOf(dir.current)+dir.offset,alias,32))return -1;
   dir.offset+=32;
   if(dir.offset==src.spc*Sector){
    dir.current=src.link(dir.current);dir.offset=0;
    if(dir.current!=Eoc&&!src.range(dir.current))return -1;
   }
   if(!alias[0])return parts?-1:0;
   if(alias[0]==0xe5){if(parts)return -1;continue;}
   if(alias[11]==15){
    if(!parts){
     seq=parts=alias[0]&31;check=alias[13];
     if(!(alias[0]&64)||!parts||parts>20)return -1;
    }
    if(!seq||alias[0]!=(seq|(seq==parts?64u:0u))||alias[13]!=check||
       alias[12]||le16(alias+26))return -1;
    unsigned i=--seq*13;
    for(unsigned j:{1,3,5,7,9,14,16,18,20,22,24,28,30}){
     auto value=le16(alias+j);
     if(i<255)unit(i,value);else if(value&&value!=65535)return -1;
     ++i;
    }
    continue;
   }
   if((alias[11]&8)||alias[0]=='.'){
    if(parts)return -1;
    if(alias[0]=='.'&&(!(alias[11]&16)||
       (memcmp(alias,".          ",11)&&memcmp(alias,"..         ",11))))return -1;
    continue;
   }
   if(alias[11]&0xc0)return -1;
   if(parts){
    Byte sum=0;
    for(unsigned i=0;i<11;i++)sum=Byte((sum>>1)+(sum<<7)+alias[i]);
    if(seq||sum!=check)return -1;
    names=0;
    while(names<255&&unit(names))++names;
    if(!names||(names+12)/13!=parts)return -1;
   }else if(!shortName())return -1;
   for(unsigned i=0;i<names;++i){
    const auto ch=unit(i);
    if(ch<32||ch==65535||(ch<128&&strchr("/\\:*?\"<>|",int(ch))))return -1;
   }
   return 1;
  }
 }
 bool reserve(Word count,Word& first){
  if(count>dst.clusters+2-next)return false;
  first=count?next:0;
  next+=count;return true;
 }
 bool directory(Word input,Word& output,uint64_t& length,bool root){
  if(!src.range(input))return false;
  Level scan{input,input,0,0,nullptr};
  uint64_t slots=root?3:0;
  for(;;){
   int rc=entry(scan,true);
   if(rc<0)return false;
   if(!rc)break;
   slots+=2+(names+14)/15;
   if(slots>8388608)return false;
  }

  if(scan.current!=Eoc&&(!scan.offset||src.link(scan.current)!=Eoc))return false;
  const Word stride=dst.spc*Sector;
  const Word count=std::max<Word>(1,(slots*32+stride-1)/stride);
  length=uint64_t(count)*stride;
  if(!reserve(count,output))return false;
  for(Word i=0;i<count;++i){
   Byte linkBytes[4];put32(linkBytes,i+1==count?Eoc:output+i+1);
   if(!emit(uint64_t(dst.reserved())*Sector+4*(output+i),linkBytes,4))return false;
  }
  auto p=new(std::nothrow) Level{input,input,0,dst.startOf(output)+(root?96:0),top};
  if(!p)return false;
  top=p;return true;
 }
 bool file(Word c,Word len,Word& output){
  const auto size=dst.spc*Sector;
  if(!reserve(len?(len-1)/size+1:0,output))return false;
  if(!len)return c==0;
  uint64_t pos=dst.startOf(output);
  while(len){
   if(c<3||!visit(c))return false;
   const Word take=std::min<Word>(len,src.spc*Sector);
   for(Word off=0;off<take;){
    const auto p=src.startOf(c)+off;
    const Word n=std::min<Word>(Page-p%Page,take-off);

    const Word page=Word(p/Page);
    if(!src.get(page)||src.opened!=int(page/PagesPerFile)||
       !marked(src.present,page%PagesPerFile)||!emit(pos,src.clear+p%Page,n))return false;
    pos+=n;off+=n;
   }
   len-=take;c=src.link(c);
  }
  return c==Eoc;
 }
 void encode(Word first,uint64_t length){
  const unsigned count=(names+14)/15;
  set[0]=0x85;set[1]=1+count;set[4]=alias[11]&0x37;
  memcpy(set+8,alias+14,4);memcpy(set+12,alias+22,4);
  memcpy(set+18,alias+18,2);set[20]=alias[13];
  set[32]=0xc0;set[33]=length&&!(alias[11]&16)?3:1;set[35]=names;
  put32(set+52,first);
  for(unsigned i:{40,56}){put32(set+i,Word(length));put32(set+i+4,Word(length>>32));}
  uint16_t h=0;
  for(unsigned i=0;i<names;++i){
   const auto c=exUpper(unit(i));
   h=uint16_t(((h>>1)|(h<<15))+(c&255));
   h=uint16_t(((h>>1)|(h<<15))+(c>>8));
  }
  put16(set+36,h);
  for(unsigned i=names;i<count*15;++i)unit(i,0);
  for(unsigned i=0;i<count;++i)set[64+i*32]=0xc1;
  uint16_t sum=0;
  for(unsigned i=0;i<count+2;++i)sum=exChecksum(sum,set+32*i,!i);
  put16(set+2,sum);
 }
 bool pass(bool check){
  verify=check;next=dst.exRoot();left=allocated;
  Word start;uint64_t bytes;
  if(!directory(2,start,bytes,true))return false;
  while(top){
   auto parent=top;
   const Level before=*parent;
   int rc=entry(*parent,false);
   if(rc<0)return false;
   if(!rc){popLevel();continue;}
   const auto c=le16(alias+26)|((le16(alias+20)&4095u)<<16);
   const auto n=le32(alias+28);
   if(alias[11]&16){

    if(c<3||n)return false;
    if(!directory(c,start,bytes,false))return false;
    *parent=before;
    if(entry(*parent,false)!=1)return false;
   }else{
    bytes=n;if(!file(c,n,start))return false;
   }
   encode(start,bytes);
   const Word length=(set[1]+1)*32;
   if(!emit(parent->out,set,length))return false;
   parent->out+=length;
  }
  if(left)return false;

  Word bits=next-2;
  for(Word i=0;bits;i+=Sector){
   const Word step=std::min<Word>(bits,Sector*8),bytes=(step+7)/8;
   memset(set,255,bytes);
   if(step%8)set[bytes-1]=(1u<<(step%8))-1;
   if(!emit(dst.startOf(dst.exBitmap())+i,set,bytes))return false;
   bits-=step;
  }
  return true;
 }
};
bool migrateInto(Volume& dest){
 if(ex||!wide||!dest.ex||!dest.exMetadata())return false;
 auto m=new(std::nothrow) Migration{*this,dest};
 if(!m)return false;
 const bool ok=m->countAllocated()&&m->pass(false)&&finish()&&dest.sync()&&dest.finish();
 bool result=false;
 if(ok){
  page=missing=dest.page=dest.missing=Invalid;
  exInvalidate();dest.exInvalidate();
  result=m->pass(true)&&dest.exMetadata()&&dest.finish()&&finish();
 }
 const Word scratch=m->mapFiles;
 delete m;
 if(!result)return false;
 for(unsigned i=0;i<32;i++)if(scratch&(1u<<i)){
  const Word segment=MapPages/PagesPerFile+i;
  char fileName[48];dest.path(fileName,segment);
  if(!dest.openSegment(segment,false)||dest.opened!=int(segment)||
     !dest.finish()||!dest.medium()||f_unlink(fileName)!=FR_OK)return false;
 }
 return true;
}
