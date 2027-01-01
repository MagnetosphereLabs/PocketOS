#include "DisplayText.h"
#include "MusicAudio.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <memory>
#include <new>
#include <numeric>
#if defined(ARDUINO_ARCH_ESP32)
#include <esp_rom_tjpgd.h>
#include <esp_heap_caps.h>
#endif
#include <lgfx/utility/lgfx_pngle.h>
#define MINIMP3_NO_SIMD
#define MINIMP3_IMPLEMENTATION
#include "../third_party/music/minimp3.h"
#define DR_FLAC_IMPLEMENTATION
#define DR_FLAC_NO_STDIO
#define DR_FLAC_NO_OGG
#define DR_FLAC_NO_SIMD
#define DR_FLAC_BUFFER_SIZE 512
#define DR_FLAC_POCKET_IMPORT
#define DRFLAC_ASSERT(x) ((void)0)
#include "../third_party/music/dr_flac.h"

namespace pmusic::audio {
namespace {
using byte=uint8_t;
using u32=uint32_t;
using u64=uint64_t;
using std::min;
using std::max;
static unsigned be16(const byte *p){return (p[0]<<8)|p[1];}
static unsigned le16(const byte *p){return (p[1]<<8)|p[0];}
static u32 be24(const byte *p){return (u32(p[0])<<16)|be16(p+1);}
static u32 be32(const byte *p){return (u32(p[0])<<24)|be24(p+1);}
static u32 le32(const byte *p){return (u32(le16(p+2))<<16)|le16(p);}
static bool is(const byte *p,const char *s){return !memcmp(p,s,strlen(s));}
static u32 syncSafe(const byte *b){
 if(be32(b)&0x80808080)return UINT32_MAX;
 return (b[0]<<21)|(b[1]<<14)|(b[2]<<7)|b[3];
}
static bool get(const Reader& r,u32 pos,void* dst,size_t n){
 return r.read && pos<=r.size && n<=r.size-pos && (!n||r.read(r.ctx,pos,dst,n));
}
static int16_t sat(int x){return int16_t(std::clamp(x,-32768,32767));}
struct Artwork {
 u32 offset=0,size=0;
 bool png=false;
 void set(u32 at,u32 len,unsigned sig){
  bool isPng=sig==0x8950;
  if((!isPng&&sig!=0xffd8)||len<32||len>(isPng?1u:4u)*1024*1024)return;
  if(size&&(!png||isPng))return;
  offset=at;size=len;png=isPng;
 }
 const Reader* source=nullptr;
 Art *out=nullptr;
 unsigned side=0,left=0,top=0;
 using Jpeg=esp_rom_tjpgd_dec_t;
 static u32 read(void* ctx,byte *p,u32 want){
  auto& a=*static_cast<Artwork*>(ctx);
  u32 n=min(a.size,want);
  if(p&&(n>2048||!get(*a.source,a.offset,p,n)))return 0;
  a.offset+=n;a.size-=n;
  return n;
 }
 static u32 feed(Jpeg *d,byte *p,u32 want){return read(d->device,p,want);}
 static byte pack(unsigned r,unsigned g,unsigned b){
  return byte((r&224)|((g&224)>>3)|(b>>6));
 }
 unsigned written=0;
 static void row(void *ctx,u32 x,u32 y,uint_fast8_t div,size_t len,const byte *argb){
  auto& a=*static_cast<Artwork*>(ctx);
  if(div!=1||y<a.top||y>=a.top+a.side||x>=a.left+a.side||x+len<=a.left)return;

  auto start=[&](int i){return max(0,i*ArtSide/int(a.side)-1);};
  for(int j=start(int(y)-int(a.top));j<ArtSide;j++){
   unsigned b=a.top+((2*j+1)*a.side)/(2*ArtSide);
   if(b>y)break;
   if(b<y)continue;
   for(int i=start(int(x)-int(a.left));i<ArtSide;i++){
    unsigned c=a.left+((2*i+1)*a.side)/(2*ArtSide);
    if(c>=x+len)break;
    if(c<x)continue;
    const byte *p=argb+(c-x)*4;
    (*a.out)[j*ArtSide+i]=pack(p[1]*p[0]/255,p[2]*p[0]/255,p[3]*p[0]/255);
    a.written++;
   }
  }
 }
 bool renderPng(){

#if defined(ARDUINO_ARCH_ESP32)
  if(heap_caps_get_free_size(MALLOC_CAP_8BIT)<68*1024||
     heap_caps_get_largest_free_block(MALLOC_CAP_8BIT)<45*1024)return false;
#endif
  byte h[29];if(!get(*source,offset,h,sizeof h))return false;
  unsigned w=be32(h+16),height=be32(h+20);
  if(!w||!height||w>1024||height>1024||h[24]!=8||
       (h[25]!=2&&h[25]!=6)||h[26]||h[27]||h[28])return false;
  side=min(w,height);left=(w-side)/2;top=(height-side)/2;
  auto d=lgfx_pngle_new();
  if(!d)return false;
  bool success=lgfx_pngle_prepare(d,read,this)==0&&
     lgfx_pngle_get_width(d)==w&&lgfx_pngle_get_height(d)==height&&
     lgfx_pngle_decomp(d,row)==0&&written==sizeof(Art);
  lgfx_pngle_destroy(d);
  return success;
 }
 static u32 paint(Jpeg *d,void *raw,esp_rom_tjpgd_rect_t *box){
  auto& a=*static_cast<Artwork*>(d->device);
  auto pixels=static_cast<byte*>(raw);
  const unsigned w=unsigned(box->right)+1-box->left,h=unsigned(box->bottom)+1-box->top;
  if(!w||!h||w>16||h>16||!a.side)return 0;

  auto start=[&](int i){return std::max(0,i*ArtSide/int(a.side)-1);};
  for(int y=start(int(box->top)-int(a.top));y<ArtSide;y++){
   unsigned j=a.top+((2*y+1)*a.side)/(2*ArtSide);
   if(j>box->bottom)break;
   if(j<box->top)continue;
   for(int x=start(int(box->left)-int(a.left));x<ArtSide;x++){
    unsigned i=a.left+((2*x+1)*a.side)/(2*ArtSide);
    if(i>box->right)break;
    if(i<box->left)continue;
    const byte *p=pixels+3*((j-box->top)*w+i-box->left);
    (*a.out)[y*ArtSide+x]=pack(p[0],p[1],p[2]);
   }
  }
  return 1;
 }
 bool render(const Reader& r,Art *art){
  if(!art||!size)return false;
  source=&r;out=art;
  if(png)return renderPng();
  auto pool=std::unique_ptr<u32[]>(new(std::nothrow) u32[1024]);
  if(!pool)return false;
  Jpeg d{};
  if(esp_rom_tjpgd_prepare(&d,feed,pool.get(),4096,this)!=JDR_OK||
     !d.width||!d.height||d.width>4096||d.height>4096)return false;
  unsigned scale=0;
  while(scale<3&&min(d.width,d.height)>=(ArtSide*2u<<scale))scale++;
  unsigned w=d.width>>scale,h=d.height>>scale;
  side=min(w,h);left=(w-side)/2;top=(h-side)/2;
  memset(*out,0,sizeof(Art));
  return esp_rom_tjpgd_decomp(&d,paint,scale)==JDR_OK;
 }
};

static void text(char* dst,size_t cap,const byte *p,size_t n,byte enc=3){
 if(!dst||!n||enc>3)return;
 const bool wide=enc==1||enc==2;
 bool little=enc==1;
 if(wide&&n>=2&&(be16(p)==0xfeff||be16(p)==0xfffe)){
  little=p[0]==0xff;p+=2;n-=2;
 }else if(enc==3&&n>=3&&be24(p)==0xefbbbf){p+=3;n-=3;}
 size_t used=0;
 for(size_t i=0;i+(wide?1:0)<n&&used+1<cap;){
  unsigned c;
  if(enc==3){
   const char* base=reinterpret_cast<const char*>(p);
   const char* pos=base+i;
   c=displaytext::decode(pos,base+n);i=pos-base;
  }else if(wide){
   c=little?le16(p+i):be16(p+i);i+=2;
   if(c>=0xd800&&c<=0xdbff&&i+1<n){
    unsigned low=little?le16(p+i):be16(p+i);
    if(low>=0xdc00&&low<=0xdfff){c=0x10000+((c-0xd800)<<10)+(low-0xdc00);i+=2;}
   }
  }else c=p[i++];
  if(!c)break;
  c=c<=32?' ':displaytext::ascii(c);
  if(!c||(c==' '&&(!used||dst[used-1]==' ')))continue;
  dst[used++]=char(c);
 }
 while(used&&dst[used-1]==' ')used--;
 if(used)dst[used]=0;
}
template<size_t N> static void tag(char (&dst)[N],const byte *p,size_t n,byte enc=3){
 text(dst,N,p,n,enc);
}
struct Tags{
 Track *track;
 Artwork cover{};
 void picture(const Reader& r,u32 at,u32 n,bool v2){
  byte head[256];u32 m=min<u32>(n,sizeof head);
  if((cover.size&&!cover.png)||m<8||!get(r,at,head,m))return;
  u32 p=1;
  if(v2)p+=3;
  else{while(p<m&&head[p])++p;++p;}
  if(p>=m)return;
  ++p;
  u32 step=(head[0]==1||head[0]==2)?2:1;
  while(p+step<=m){
   bool done=step==2?!be16(head+p):!head[p];
   p+=step;
   if(done){if(p+2<=m)cover.set(at+p,n-p,be16(head+p));break;}
  }
 }
 u32 id3(const Reader& r,u32 base,u32 len){
  byte h[10];
  if(len<10||!get(r,base,h,10)||!is(h,"ID3"))return 0;
  byte version=h[3],flags=h[5];u32 bytes=syncSafe(h+6);
  if(bytes>len-10)return 0;
  u32 pos=base+10,end=pos+bytes;
  const u32 total=bytes+10+((version==4&&(flags&16)&&len-bytes>=20)?10:0);
  if(!track||version<2||version>4||(flags&0x80))return total;
  bool shortId=version==2;
  if(flags&0x40){
   if(shortId||bytes<4||!get(r,pos,h,4))return total;
   u32 skip=version==4?syncSafe(h):be32(h);
   if(skip>bytes)return total;
   if(version==3){if(bytes-skip<4)return total;skip+=4;}
   pos+=skip;
  }
  unsigned head=shortId?6:10;
  for(unsigned k=0;k<512&&head<=end-pos;k++){
   if(!get(r,pos,h,head)||!h[0])break;
   u32 n=shortId?be24(h+3):version==4?syncSafe(h+4):be32(h+4);
   pos+=head;if(!n||n>end-pos)break;
   if(shortId||!h[9]){
    if(is(h,shortId?"PIC":"APIC"))picture(r,pos,n,shortId);
    else if(h[0]=='T'){
     byte buf[160];u32 size=min<u32>(n,sizeof buf);
     if(get(r,pos,buf,size)){
      if(is(h,shortId?"TT2":"TIT2"))tag(track->title,buf+1,size-1,*buf);
      if(is(h,shortId?"TP1":"TPE1"))tag(track->artist,buf+1,size-1,*buf);
      if(is(h,shortId?"TAL":"TALB"))tag(track->album,buf+1,size-1,*buf);
     }
    }
   }
   pos+=n;
  }
  return total;
 }
};

struct Stream {
 Reader r;
 static constexpr u32 capacity=2048;
 std::unique_ptr<byte[]> cache{new(std::nothrow) byte[capacity]};
 u32 first=0,cached=0;
 bool fault=false;
 explicit Stream(const Reader& f):r(f){}
 const byte* at(u32 p,u32 n){
  if(!cache||n>capacity||p>r.size||n>r.size-p)return nullptr;
  if(p<first||p>first+cached||n>first+cached-p){

   const u32 keep=(p>=first&&p<first+cached)?first+cached-p:0;
   if(keep)memmove(cache.get(),cache.get()+(p-first),keep);
   first=p;cached=min<u32>(capacity,r.size-p);
   if(!get(r,p+keep,cache.get()+keep,cached-keep)){cached=0;fault=true;return nullptr;}
  }
  return cache.get()+(p-first);
 }
};
constexpr u32 codedFrames=992,codedBytes=512;
static const char magic[]="PMD1";

static constexpr int16_t msCoeff[7][2]={{256,0},{512,-256},{0,0},{192,64},
                                         {240,0},{460,-208},{392,-232}};
struct Desc {
 u32 start=0,end=0,samples=0,hz=0,channels=0,width=0,alignment=0,block=0;
 enum Encoding:byte {PCM,Float,ALaw,MuLaw,Ima,Ms,Mpeg,Lossless,Internal} encoding=PCM;
 byte format=0;
 bool big=false,sign8=false,tocValid=false;
 byte toc[100]{},header[4]{};
 u32 duration()const{return hz?u32((u64(samples)*1000+hz/2)/hz):0;}
 bool setSamples(u64 count){
  if(!count||count>UINT32_MAX||hz<4000||hz>192000||!channels||channels>2)return false;
  samples=u32(count);return duration()>0;
 }
 bool waveFmt(const byte* b,u32 n){
  if(n<16)return false;
  unsigned code=le16(b);
  if(code==0xfffe&&n>=40&&le16(b+16)>=22)code=le16(b+24);
  hz=le32(b+4);channels=le16(b+2);alignment=le16(b+12);
  unsigned bits=le16(b+14);
  if(!channels||channels>2||!alignment)return false;
  switch(code){
  case 1:if(bits!=8&&bits!=16&&bits!=24&&bits!=32)return false;break;
  case 2:
   if(bits!=4||n<50||alignment<7*channels||le16(b+16)<32||le16(b+20)!=7)return false;
   for(int i=0;i<14;i++)if(int16_t(le16(b+22+2*i))!=msCoeff[i/2][i%2])return false;
   encoding=Ms;block=le16(b+18);
   return block==2+((alignment-7*channels)*2)/channels;
  case 3:if(bits!=32&&bits!=64)return false;encoding=Float;break;
  case 6:case 7:if(bits!=8)return false;encoding=code==6?ALaw:MuLaw;break;
  case 17:
   if(bits!=4||n<20||alignment<8*channels||alignment%(channels*4))return false;
   encoding=Ima;block=le16(b+18);
   return block==1+(alignment/channels-4)*2;
  default:return false;
  }
  width=bits/8;
  return alignment==width*channels;
 }
 bool aiffFmt(const byte* b,u32 n,bool aifc){
  if(n<18||(aifc&&n<22))return false;
  channels=be16(b);samples=be32(b+2);
  u32 bits=be16(b+6);

  int exponent=int(be16(b+8))-16383;
  if(exponent<11||exponent>17||!(b[10]&0x80))return false;
  hz=be32(b+10)>>(31-exponent);
  sign8=big=true;
  if(aifc){
   const byte* c=b+18;
   if(is(c,"sowt"))big=false;
   else if(is(c,"fl32")||is(c,"FL32")){bits=32;encoding=Float;}
   else if(is(c,"fl64")||is(c,"FL64")){bits=64;encoding=Float;}
   else if(is(c,"ulaw")||is(c,"ULAW")){bits=8;encoding=MuLaw;}
   else if(is(c,"alaw")||is(c,"ALAW")){bits=8;encoding=ALaw;}
   else if(!is(c,"NONE")&&!is(c,"twos"))return false;
  }
  if(encoding==PCM&&bits!=8&&bits!=16&&bits!=24&&bits!=32)return false;
  width=bits/8;alignment=channels*width;
  return channels&&channels<=2&&samples;
 }
 void info(const Reader& r,u32 pos,u32 size,Track& t){
  byte buf[160];u32 end=pos+size;
  if(size<4||!get(r,pos,buf,4)||!is(buf,"INFO"))return;
  pos+=4;
  for(int i=0;i<64&&end-pos>=8;++i){
   byte h[8];if(!get(r,pos,h,8))break;
   u32 n=le32(h+4);pos+=8;
   u32 k=min<u32>(n,sizeof buf);
   if(n>end-pos||!get(r,pos,buf,k))break;
   if(is(h,"INAM"))tag(t.title,buf,k);
   if(is(h,"IART"))tag(t.artist,buf,k);
   if(is(h,"IPRD"))tag(t.album,buf,k);
   pos+=n;if((n&1)&&pos<end)++pos;
  }
 }
 bool chunked(const Reader& r,Tags& tags,bool aiff,bool aifc){
  format=aiff?AIFF:WAV;
  u32 pos=12,fact=0;bool have=false;
  for(unsigned i=0;i<1024&&r.size-pos>=8;i++){
   byte h[8],b[160];if(!get(r,pos,h,8))return false;
   u32 n=aiff?be32(h+4):le32(h+4);pos+=8;
   if(n>r.size-pos)return false;
   u32 k=min<u32>(n,sizeof b);
   if(is(h,aiff?"COMM":"fmt ")){
    if(have||!get(r,pos,b,k)||!(aiff?aiffFmt(b,k,aifc):waveFmt(b,k)))return false;
    have=true;
   }else if(is(h,aiff?"SSND":"data")&&!start){
    start=pos;end=start+n;
    if(aiff){
     if(n<8||!get(r,pos,b,8)||be32(b)>n-8)return false;
     start+=8+be32(b);
    }
   }else if(!aiff&&is(h,"fact")&&n>=4&&get(r,pos,b,4))fact=le32(b);
   else if(tags.track){
    if(is(h,"ID3 ")||is(h,"id3 "))tags.id3(r,pos,n);
    else if(!aiff&&is(h,"LIST"))info(r,pos,n,*tags.track);
    else if(aiff&&get(r,pos,b,k)){
     if(is(h,"NAME"))tag(tags.track->title,b,k);
     if(is(h,"AUTH"))tag(tags.track->artist,b,k);
    }
   }
   pos+=n;if((n&1)&&pos<r.size)++pos;
  }
  if(!have||!start||end<=start||!alignment)return false;
  u64 frames=(end-start)/alignment;
  if(encoding==Ima||encoding==Ms){
   frames*=block;
   if(fact&&fact<frames)frames=fact;
  }
  if(aiff&&samples>frames)return false;
  return setSamples(aiff?samples:frames);
 }
 void comments(const Reader& r,u32 pos,u32 size,Track& t){
  byte b[192];u32 end=pos+size;
  if(size<8||!get(r,pos,b,4)||le32(b)>size-8)return;
  pos+=4+le32(b);
  if(!get(r,pos,b,4))return;
  u32 count=min<u32>(128,le32(b));pos+=4;
  for(u32 j=0;j<count&&end-pos>=4;++j){
   if(!get(r,pos,b,4))return;
   u32 n=le32(b);pos+=4;
   u32 k=min<u32>(n,sizeof b);
   if(n>end-pos||!get(r,pos,b,k))return;
   for(u32 i=0;i<k&&b[i]!='=';i++)if(b[i]>='a'&&b[i]<='z')b[i]-=32;
   if(k>6&&is(b,"TITLE="))tag(t.title,b+6,k-6);
   if(k>7&&is(b,"ARTIST="))tag(t.artist,b+7,k-7);
   if(k>6&&is(b,"ALBUM="))tag(t.album,b+6,k-6);
   pos+=n;
  }
 }
 void picture(const Reader& r,u32 pos,u32 size,Tags& tags){
  byte b[8];u32 end=pos+size;
  if(size<32||!get(r,pos,b,8)||be32(b+4)>size-32)return;
  pos+=8+be32(b+4);
  if(!get(r,pos,b,4)||be32(b)>end-pos-24)return;
  pos+=20+be32(b);
  if(end-pos>=6&&get(r,pos,b,6)&&be32(b)<=end-pos-4)
   tags.cover.set(pos+4,be32(b),be16(b+4));
 }
 bool flac(const Reader& r,Tags& tags){
  byte b[38];
  if(!get(r,4,b,38)||(b[0]&127)||be24(b+1)!=34)return false;
  const byte *s=b+4;
  hz=be24(s+10)>>4;channels=1+((s[12]>>1)&7);
  u32 depth=1+((be16(s+12)>>4)&31);
  if(be16(s)<16||be16(s)>be16(s+2)||be16(s+2)*channels>9216||
     depth<8||depth>24||(s[13]&15)||!setSamples(be32(s+14)))return false;
  format=FLAC;encoding=Lossless;
  u32 pos=42;
  for(int i=0;!(b[0]&128);i++){
   if(i>=256||!get(r,pos,b,4))return false;
   pos+=4;u32 n=be24(b+1);
   if(n>r.size-pos)return false;
   if(tags.track){
    if((b[0]&127)==4)comments(r,pos,n,*tags.track);
    if((b[0]&127)==6)picture(r,pos,n,tags);
   }
   pos+=n;
  }
  return pos<r.size;
 }
 bool mpeg(Stream& s,Tags& tags);
 bool read(Stream& s,Tags& tags){
  byte h[16];if(!get(s.r,0,h,sizeof h))return false;
  if(is(h,"RIFF")&&is(h+8,"WAVE"))return chunked(s.r,tags,false,false);
  if(is(h,"FORM")&&(is(h+8,"AIFF")||is(h+8,"AIFC")))return chunked(s.r,tags,true,is(h+8,"AIFC"));
  if(is(h,"fLaC"))return flac(s.r,tags);
  if(!tags.track&&is(h,magic)){
   encoding=Internal;hz=le16(h+8);channels=1;
   return hz<=32000&&setSamples(le32(h+4))&&
      ((u64(samples)+codedFrames-1)/codedFrames)*codedBytes==s.r.size;
  }
  return mpeg(s,tags);
 }
};
static u32 frameSize(const byte *h){
 if(!h||!hdr_valid(h)||!HDR_GET_BITRATE(h))return 0;
 u32 bytes=hdr_frame_bytes(h,0)+hdr_padding(h);
 return bytes>=8&&bytes<=2048?bytes:0;
}
static bool sync(Stream& s,u32& p,u32 end,u32 limit,const byte *prototype){
 while(p<=end&&end-p>=8&&limit--){
  const byte *h=s.at(p,4);if(!h)return false;
  u32 n=frameSize(h);
  if(n&&n<=end-p&&(!prototype||hdr_compare(prototype,h))){
   byte head[4];memcpy(head,h,4);
   if(n==end-p)return true;
   const byte *next=s.at(p+n,4);
   if(next&&hdr_compare(head,next)&&frameSize(next))return true;
  }
  p++;
 }
 return false;
}
bool Desc::mpeg(Stream& s,Tags& tags){
 auto& r=s.r;
 byte footer[128];
 end=r.size;
 if(r.size>=128&&get(r,r.size-128,footer,128)&&is(footer,"TAG")){
  end-=128;
  if(tags.track){
   auto& t=*tags.track;
   tag(t.title,footer+3,30,0);tag(t.artist,footer+33,30,0);tag(t.album,footer+63,30,0);
  }
 }
 start=tags.id3(r,0,end);
 if(!sync(s,start,end,16384,nullptr))return false;
 const byte *h=s.at(start,4);if(!h)return false;
 u32 size=frameSize(h);
 if(!(h=s.at(start,size)))return false;
 memcpy(header,h,4);encoding=Mpeg;format=HDR_GET_LAYER(h);
 hz=hdr_sample_rate_hz(h);channels=HDR_IS_MONO(h)?1:2;
 u32 per=hdr_frame_samples(h);
 u32 x=4+(HDR_TEST_MPEG1(h)?(channels==2?32:17):(channels==2?17:9));
 if(format==MP3&&size>=x+12&&(is(h+x,"Xing")||is(h+x,"Info"))){
  const bool variable=is(h+x,"Xing");
  unsigned flags=be32(h+x+4);
  u32 n=be32(h+x+8);
  if((flags&1)&&n&&n<=(end-start)/8&&start+size<end){
   x+=12+(flags&2?4:0);
   if(variable&&(flags&4)&&size>=x+100&&std::is_sorted(h+x,h+x+100)){
    memcpy(toc,h+x,100);tocValid=true;
   }
   start+=size;
   return setSamples(u64(n)*per);
  }
 }
 if(format==MP3&&size>=54&&is(h+36,"VBRI")&&be32(h+50))
  return setSamples(u64(be32(h+50))*per);

 u32 p=start,n=0;
 while(n<24&&end-p>=8){
  const byte *f=s.at(p,4);u32 len=frameSize(f);
  if(!len||len>end-p||!hdr_compare(header,f))break;
  p+=len;n++;
 }
 if(!n||s.fault)return false;
 return setSamples(u64(end-start)*n*per/(p-start));
}

struct Dvi{
 int value=0,index=0;
 static constexpr int steps[89]={
  7,8,9,10,11,12,13,14,16,17,19,21,23,25,28,31,34,37,41,45,
  50,55,60,66,73,80,88,97,107,118,130,143,157,173,190,209,230,253,
  279,307,337,371,408,449,494,544,598,658,724,796,876,963,1060,
  1166,1282,1411,1552,1707,1878,2066,2272,2499,2749,3024,3327,
  3660,4026,4428,4871,5358,5894,6484,7132,7845,8630,9493,10442,
  11487,12635,13899,15289,16818,18500,20350,22385,24623,27086,29794,32767};
 int unpack(byte b){
  static constexpr int change[8]={-1,-1,-1,-1,2,4,6,8};
  int step=steps[index],d=step>>3;
  if(b&4)d+=step;
  if(b&2)d+=step>>1;
  if(b&1)d+=step>>2;
  index=std::clamp(index+change[b&7],0,88);
  return value=sat((b&8)?value-d:value+d);
 }
 byte pack(int sample){
  int err=sample-value;
  byte b=err<0?8:0;
  if(err<0)err=-err;
  int step=steps[index];
  if(err>=step){err-=step;b|=4;}
  step>>=1;
  if(err>=step){err-=step;b|=2;}
  if(err>=step/2)b|=1;
  unpack(b);
  return b;
 }
};
static void put16(byte *p,unsigned n){p[0]=byte(n);p[1]=byte(n>>8);}
static void put32(byte *p,u32 n){put16(p,n);put16(p+2,n>>16);}
static int pcm(const Desc& d,const byte *p){
 if(d.encoding==Desc::ALaw){
  unsigned v=*p^0x55,e=(v>>4)&7;
  int q=((int(v&15)<<4)+8+(e?256:0))<<(e?e-1:0);
  return (v&128)?q:-q;
 }
 if(d.encoding==Desc::MuLaw){
  unsigned v=*p^255;
  int q=((132+int((v&15)<<3))<<((v>>4)&7))-132;
  return (v&128)?-q:q;
 }
 if(d.encoding==Desc::Float){
  byte buf[8];for(unsigned j=0;j<d.width;j++)buf[j]=p[d.big?d.width-1-j:j];
  float f;
  if(d.width==8){double v;memcpy(&v,buf,8);f=float(v);}
  else memcpy(&f,buf,4);
  return std::isfinite(f)?sat(int(std::clamp(f,-1.0f,1.0f)*32768)):0;
 }
 if(d.width==1)return (d.sign8?int(int8_t(*p)):int(*p)-128)*256;
 return int16_t(d.big?be16(p):le16(p+d.width-2));
}
struct Flac {
 const Reader* input=nullptr;
 drflac* ptr=nullptr;
 u32 pos=0;
 int16_t buffer[128];
 unsigned at=0,used=0;
 bool fault=false;
 static size_t read(void* arg,void* dst,size_t n){
  auto& s=*static_cast<Flac*>(arg);
  n=min<size_t>(n,s.input->size-s.pos);
  if(!get(*s.input,s.pos,dst,n)){s.fault=true;return 0;}
  s.pos+=n;return n;
 }
 static drflac_bool32 seek(void* arg,int off,drflac_seek_origin whence){
  auto& s=*static_cast<Flac*>(arg);
  int64_t n=whence==DRFLAC_SEEK_SET?0:whence==DRFLAC_SEEK_CUR?s.pos:s.input->size;
  n+=off;
  if(n<0||n>s.input->size)return DRFLAC_FALSE;
  s.pos=u32(n);return DRFLAC_TRUE;
 }
 static drflac_bool32 tell(void* arg,drflac_int64* p){
  *p=static_cast<Flac*>(arg)->pos;return DRFLAC_TRUE;
 }
 static void* alloc(size_t size,void*){return size<=37*1024?malloc(size):nullptr;}
 static void* grow(void* a,size_t size,void*){return size<=37*1024?realloc(a,size):nullptr;}
 static void release(void* a,void*){free(a);}
 bool open(const Reader& r,const Desc& d){
  input=&r;
  drflac_allocation_callbacks ops{nullptr,alloc,grow,release};
  ptr=drflac_open(read,seek,tell,this,&ops);
  return ptr&&!fault&&ptr->channels==d.channels&&ptr->sampleRate==d.hz
    &&ptr->totalPCMFrameCount==d.samples;
 }
 ~Flac(){if(ptr)drflac_close(ptr);}
 bool next(int& sample){
  u32 ch=ptr->channels;
  if(at==used){
   at=0;
   used=unsigned(drflac_read_pcm_frames_s16(ptr,128/ch,buffer));
   if(!used||fault)return false;
  }
  auto p=buffer+ch*at++;
  sample=ch==1?p[0]:(int(p[0])+p[1])/2;
  return true;
 }
};
bool allocationFailed=false;
struct Mp {
 mp3dec_t codec{};
 u32 pos=0;
 unsigned skipped=0;
 std::unique_ptr<MpegFrame> own;
 int16_t* block=nullptr;
 unsigned out=0,used=0;
 bool failed=false;
 ~Mp(){
  if(pocket_mp3_workspace)delete[] pocket_mp3_workspace->syn;
  delete pocket_mp3_workspace;pocket_mp3_workspace=nullptr;
 }
 static Mp* create(MpegFrame* shared){
  using Row=float[2*32];
  std::unique_ptr<Row[]> syn(new(std::nothrow) Row[18+15]);
  if(!syn)return nullptr;
  std::unique_ptr<mp3dec_scratch_t> work(new(std::nothrow) mp3dec_scratch_t);
  if(!work)return nullptr;
  std::unique_ptr<Mp> decoder(new(std::nothrow) Mp);
  if(!decoder)return nullptr;
  static_assert(sizeof(MpegFrame)==sizeof(int16_t)*MINIMP3_MAX_SAMPLES_PER_FRAME);
  if(!shared){
   decoder->own.reset(new(std::nothrow) MpegFrame);
   if(!decoder->own)return nullptr;
   shared=decoder->own.get();
  }
  decoder->block=shared->pcm;
  work->syn=syn.release();
  pocket_mp3_workspace=work.release();
  return decoder.release();
 }
 bool refill(Stream& s,const Desc& d){
  used=out=skipped=0;

  for(int missing=0;missing<16&&d.end-pos>=8;missing++){
   const byte *h=s.at(pos,4);
   if(!h&&s.fault){failed=true;return false;}
   u32 n=frameSize(h);
   if(!n||!hdr_compare(d.header,h)){
    if(!sync(s,pos,d.end,4096,d.header))return false;
    n=frameSize(s.at(pos,4));
   }
   if(!n||n>d.end-pos)return false;
   const byte *p=s.at(pos,n);
   if(!p){failed=true;return false;}
   mp3dec_frame_info_t frame{};
   int count=mp3dec_decode_frame(&codec,p,n,block,&frame);
   pos+=n;
   if(count<=0){skipped+=hdr_frame_samples(d.header);continue;}
   if(unsigned(frame.hz)!=d.hz||count>1152||frame.channels<1||frame.channels>2){
    failed=true;return false;
   }
   if(frame.channels==2)
    for(int j=0;j<count;j++)block[j]=int16_t((int(block[2*j])+block[2*j+1])/2);
   out=0;used=count;
   return true;
  }
  return false;
 }
 bool open(Stream& s,const Desc& d,u32 ms){
  pos=d.start;
  if(!ms)return refill(s,d);

  const u32 per=hdr_frame_samples(d.header),target=u32(u64(ms)*d.hz/1000);
  const u32 seekFrame=target/per>6?target/per-6:0;
  u32 warm=target-seekFrame*per;
  if(seekFrame<=32){

   for(u32 i=0;i<seekFrame;i++){
    u32 len=frameSize(s.at(pos,4));
    if(!len||len>d.end-pos)return false;
    pos+=len;
   }
  }else{
   u32 head=seekFrame*per;
   u64 offset=u64(d.end-d.start)*head/d.samples;
   if(d.tocValid){
    unsigned pc=unsigned(u64(head)*10000/d.samples),j=min(99u,pc/100);
    unsigned a=d.toc[j],b=j<99?d.toc[j+1]:256;
    offset=u64(d.end-d.start)*(a*100+(b-a)*(pc%100))/25600;
   }

   if(offset>4)offset-=4;
   pos+=u32(min<u64>(offset,d.end-d.start));
   if(!sync(s,pos,d.end,8192,d.header))return false;
  }
  for(;;){
   if(!refill(s,d))return !failed&&!s.fault&&pos==d.end;

   warm-=min(warm,skipped);
   if(warm<used){out=warm;break;}
   warm-=used;
  }
  return true;
 }
};
struct Player {
 Stream s;
 Desc d{};
 std::unique_ptr<Flac> flac;
 std::unique_ptr<Mp> mp;
 Dvi ch[2]{},encoder{};
 struct Predictor {int prev,last,step,selector;} ms[2]{};
 u32 index=0,emitted=0,toWrite=0,outputHz=48000;
 int last=0,next=0;
 u32 phase=0,inStep=0,outStep=0;
 bool ready=false,tail=false,bad=false;
 explicit Player(const Reader& r):s(r){}
 bool open(bool converting,u32 ms,MpegFrame* shared){
  Tags nothing{nullptr};
  if(!d.read(s,nothing)||s.fault||ms>=d.duration())return false;
  if(!s.cache&&d.encoding!=Desc::Lossless)return false;
  if(converting)outputHz=min(d.hz,32000u);
  const u32 divisor=std::gcd(d.hz,outputHz);
  inStep=d.hz/divisor;outStep=outputHz/divisor;
  if(converting){
   if(d.encoding==Desc::Mpeg||d.encoding==Desc::Internal)return false;
   if(d.encoding==Desc::Lossless){
    s.cache.reset();
    flac.reset(new(std::nothrow) Flac);
    if(!flac||!flac->open(s.r,d))return false;
   }
   toWrite=u32((u64(d.samples)*outputHz+d.hz-1)/d.hz);
   return toWrite!=0;
  }
  if(d.encoding==Desc::Mpeg){
   mp.reset(Mp::create(shared));
   if(!mp){allocationFailed=true;return false;}
   return mp->open(s,d,ms);
  }
  if(d.encoding!=Desc::Internal)return false;
  u32 start=u32(u64(ms)*d.hz/1000);
  index=start-start%codedFrames;
  while(index<start){
   int v;
   if(!sample(v))return false;
  }
  return true;
 }
 bool ima(int& out){
  const u32 group=index/d.block,frame=index%d.block;
  const u32 base=d.start+d.alignment*group;
  int sum=0;
  for(u32 c=0;c<d.channels;c++){
   auto& lane=ch[c];
   if(!frame){
    auto p=s.at(base+c*4,4);if(!p||p[2]>88)return false;
    lane.value=int16_t(le16(p));lane.index=p[2];
   }else{
    u32 n=frame-1,byteIndex=(1+n/8)*d.channels*4+c*4+n%8/2;
    auto p=s.at(base+byteIndex,1);if(!p)return false;
    lane.unpack(byte(*p>>((n&1)*4)));
   }
   sum+=lane.value;
  }
  out=d.channels==1?sum:sum/2;return true;
 }
 bool microsoft(int& out){
  const u32 group=index/d.block,frame=index%d.block;
  const u32 base=d.start+d.alignment*group,n=d.channels;
  int sum=0;
  for(u32 c=0;c<n;c++){
   auto& a=ms[c];
   if(!frame){
    auto p=s.at(base,n*7);if(!p||p[c]>6)return false;
    a.selector=p[c];a.step=max(16,int(le16(p+n+2*c)));
    a.last=int16_t(le16(p+3*n+2*c));a.prev=int16_t(le16(p+5*n+2*c));
   }else if(frame>=2){
    u32 i=(frame-2)*n+c;
    auto p=s.at(base+7*n+i/2,1);if(!p)return false;
    int code=(i&1)?(*p&15):(*p>>4);
    int delta=(code>=8?code-16:code)*a.step;
    const auto *k=msCoeff[a.selector];
    int prediction=(a.last*k[0]+a.prev*k[1])/256;
    a.prev=a.last;a.last=sat(prediction+delta);
    static constexpr int factors[16]={230,230,230,230,307,409,512,614,
                                       768,614,512,409,307,230,230,230};
    a.step=std::clamp(a.step*factors[code]/256,16,0x1fffff);
   }
   sum+=frame?a.last:a.prev;
  }
  out=n==1?sum:sum/2;return true;
 }
 bool sample(int& out){
  if(mp){
   if(mp->out==mp->used&&!mp->refill(s,d)){bad=mp->failed||s.fault;return false;}
   out=mp->block[mp->out++];return true;
  }
  if(index>=d.samples)return false;
  if(flac){if(!flac->next(out)){bad=true;return false;}}
  else if(d.encoding==Desc::Internal){
   u32 at=index%codedFrames;
   const byte *p=s.at((index/codedFrames)*codedBytes,codedBytes);
   if(!p){bad=true;return false;}
   if(!at){
    if(!is(p,magic)||le32(p+4)!=d.samples||le16(p+8)!=d.hz||p[12]>88){bad=true;return false;}
    ch[0]={int16_t(le16(p+10)),p[12]};
   }
   out=ch[0].unpack(byte(p[16+at/2]>>((at&1)*4)));
  }else if(d.encoding==Desc::Ms){
   if(!microsoft(out)){bad=true;return false;}
  }else if(d.encoding==Desc::Ima){
   if(!ima(out)){bad=true;return false;}
  }else{
   const byte *p=s.at(d.start+index*d.alignment,d.alignment);
   if(!p){bad=true;return false;}
   int left=pcm(d,p);
   out=d.channels==2?(left+pcm(d,p+d.width))/2:left;
  }
  index++;return true;
 }

 bool pull(int& v){
  if(bad)return false;
  if(inStep==outStep)return sample(v);
  if(inStep>outStep){

   int64_t acc=0;
   unsigned need=inStep;
   while(need){
    if(!phase){
     if(!sample(last)){
      if(need==inStep||bad)return false;
      acc+=int64_t(last)*need;break;
     }
     phase=outStep;
    }
    unsigned n=min(phase,need);acc+=last*int(n);phase-=n;need-=n;
   }
   v=inStep<=65535?int(acc)/int(inStep):int(acc/int(inStep));
   return true;
  }
  if(!ready){
   if(!sample(last))return false;
   if(!sample(next)){tail=true;next=last;}
   ready=true;
  }
  if(phase>=outStep){
   if(tail)return false;
   int following=0;
   if(!sample(following)){
    if(bad)return false;
    tail=true;following=next;
   }
   phase-=outStep;last=next;next=following;
  }

  int delta=next-last;
  v=last+(delta<0?-int(u32(-delta)*phase/outStep):int(u32(delta)*phase/outStep));
  phase+=inStep;
  return !bad;
 }
};
static Player *live=nullptr;
}

bool inspect(const Reader& r,Track& t,Art* art){
 std::unique_ptr<Stream> s(new(std::nothrow) Stream(r));
 if(!s)return false;
 Desc d;Tags tags{&t};
 t.art=false;t.duration=0;t.format=0;
 if(!d.read(*s,tags)||s->fault||!d.format)return false;
 t.duration=d.duration();t.format=d.format;
 s.reset();
 if(art)t.art=tags.cover.render(r,art);
 return true;
}
void end(){
 delete live;live=nullptr;
}
static bool open(const Reader& r,bool convert,uint32_t ms,MpegFrame* shared=nullptr){
 end();
 allocationFailed=false;
 auto p=new(std::nothrow) Player(r);
 if(!p||(!convert&&!p->s.cache)){allocationFailed=true;delete p;return false;}
 if(!p->open(convert,ms,shared)){delete p;return false;}
 live=p;return true;
}
bool beginConversion(const Reader& r){return open(r,true,0);}
uint32_t convertedSize(){
 if(!live||!live->toWrite)return 0;
 return u32((u64(live->toWrite)+codedFrames-1)/codedFrames)*codedBytes;
}
int convertChunk(void* dst,int capacity){
 if(!live||!live->toWrite||!dst||capacity<int(codedBytes))return -1;
 auto& c=*live;
 int wrote=0;
 while(c.emitted<c.toWrite&&capacity-wrote>=int(codedBytes)){
  auto b=static_cast<byte*>(dst)+wrote;
  memset(b,0,codedBytes);memcpy(b,magic,4);
  put32(b+4,c.toWrite);put16(b+8,c.outputHz);
  u32 n=min(codedFrames,c.toWrite-c.emitted);
  for(u32 i=0;i<n;i++){
   int sample;
   if(!c.pull(sample))return -1;
   if(!i){
    if(!c.emitted)c.encoder.value=sample;
    put16(b+10,unsigned(c.encoder.value));b[12]=byte(c.encoder.index);
   }
   b[16+i/2]|=byte(c.encoder.pack(sample)<<((i&1)*4));
  }
  c.emitted+=n;wrote+=codedBytes;
 }
 return wrote;
}
bool begin(const Reader& r,uint32_t ms){return open(r,false,ms);}
bool begin(const Reader& r,uint32_t ms,MpegFrame& shared){return open(r,false,ms,&shared);}
bool memoryShort(){return allocationFailed;}
static int decodeInto(int16_t* mono,int samples,bool playback){
 if(!live||live->toWrite||!mono||samples<0)return -1;
 auto& c=*live;
 int i=0,v;
 while(i<samples&&c.pull(v))mono[i++]=int16_t(v);
 if(playback&&c.bad&&c.s.fault&&c.mp&&c.d.format==MP3&&c.inStep<=c.outStep){
  c.mp->failed=false;c.s.fault=false;c.bad=false;
  return i?i:-2;
 }
 return c.bad?-1:i;
}
int decode(int16_t* mono,int samples){return decodeInto(mono,samples,false);}
int decodePlayback(int16_t* mono,int samples){return decodeInto(mono,samples,true);}
}
