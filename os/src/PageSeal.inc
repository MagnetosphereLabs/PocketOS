namespace pageseal {
constexpr unsigned Size=4096;
struct Tag { uint8_t nonce[12], mac[16]; };
static uint8_t key[32];
static uint64_t sequence;
static uint8_t *scratch;
static mbedtls_gcm_context ctx;
bool initialize(){
 if(scratch)return true;
 uint8_t* p=(uint8_t*)malloc(Size);
 if(!p)return false;
 esp_fill_random(key,sizeof key);
 mbedtls_gcm_init(&ctx);
 if(mbedtls_gcm_setkey(&ctx,MBEDTLS_CIPHER_ID_AES,key,256)!=0){
  mbedtls_gcm_free(&ctx);free(p);return false;
 }
 scratch=p;return true;
}
bool crypt(bool enc,uint8_t* data,Tag &tag,uint32_t session,uint32_t owner,uint32_t page,bool metadata=false){
 if(!initialize())return false;
 uint32_t header[]={session,owner,page};
 uint8_t* aad=(uint8_t*)header;
 const unsigned aadBytes=sizeof header,length=metadata?480:Size;
 if(enc){
  if(sequence==UINT64_MAX)return false;
  ++sequence;memcpy(tag.nonce,&session,4);memcpy(tag.nonce+4,&sequence,8);
 }
 uint8_t *out=enc?scratch:data,*in=enc?data:scratch;
 if(enc)return mbedtls_gcm_crypt_and_tag(&ctx,MBEDTLS_GCM_ENCRYPT,length,tag.nonce,12,
    aad,aadBytes,in,out,16,tag.mac)==0;
 return mbedtls_gcm_auth_decrypt(&ctx,length,tag.nonce,12,aad,aadBytes,
    tag.mac,16,in,out)==0;
}

bool mapSeal(bool write,uint16_t* words,uint32_t session,uint32_t ownerKey,unsigned sector){
 constexpr unsigned payload=480,tagEnd=payload+sizeof(Tag);
 static_assert(15*256==payload*8 && tagEnd==508);
 if(!initialize())return false;
 auto* bytes=reinterpret_cast<uint8_t*>(words);
 auto* packed=scratch+1024;
 Tag seal{};
 unsigned at=0,bits=0;
 uint32_t window=0;
 if(write){
  for(unsigned i=0;i<256;++i){
   if(words[i]>4097)return false;
   window|=uint32_t(words[i])<<bits;bits+=15;
   while(bits>=8){packed[at++]=uint8_t(window);window>>=8;bits-=8;}
  }
 }else{
  for(unsigned i=tagEnd;i<512;++i)if(bytes[i])return false;
  memcpy(scratch,bytes,payload);memcpy(&seal,bytes+payload,sizeof seal);
 }
 if(!crypt(write,packed,seal,session,ownerKey,0x80000000u|sector,true))return false;
 if(write){
  memcpy(bytes,scratch,payload);memcpy(bytes+payload,&seal,sizeof seal);
  memset(bytes+tagEnd,0,512-tagEnd);
 }else{
  for(unsigned i=0;i<256;++i){
   while(bits<15){window|=uint32_t(packed[at++])<<bits;bits+=8;}
   words[i]=uint16_t(window&0x7fffu);window>>=15;bits-=15;
   if(words[i]>4097)return false;
  }
 }
 return true;
}
bool writeChecked(FILE* f,long at,uint8_t* src,uint32_t session,uint32_t owner,uint32_t page){
 Tag seal{},check{};
 if(!crypt(true,src,seal,session,owner,page)||fseek(f,at,SEEK_SET)||
    fwrite(scratch,1,Size,f)!=Size||fwrite(&seal,1,sizeof seal,f)!=sizeof seal||
    fflush(f)||fseek(f,at,SEEK_SET))return false;
 uint8_t readback[256];
 for(size_t i=0;i<Size;i+=sizeof readback)
  if(fread(readback,1,sizeof readback,f)!=sizeof readback||
     memcmp(readback,scratch+i,sizeof readback))return false;
 return fread(&check,1,sizeof check,f)==sizeof check&&!memcmp(&check,&seal,sizeof seal);
}
bool read(FILE* f,long at,uint8_t* dst,uint32_t session,uint32_t owner,uint32_t page){
 Tag seal{};
 if(!initialize()||fseek(f,at,SEEK_SET)||fread(scratch,1,Size,f)!=Size||
    fread(&seal,1,sizeof seal,f)!=sizeof seal||!crypt(false,dst,seal,session,owner,page)){
  memset(dst,0,Size);return false;
 }
 return true;
}
}
