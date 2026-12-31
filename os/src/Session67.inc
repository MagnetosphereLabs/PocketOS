struct Scalar67 {
 B b[32]{};
 ~Scalar67(){clear(b,sizeof b);}
};
static bool mac67(const B* key,const void* data,size_t n,B* out){
 return !mbedtls_md_hmac(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256),key,32,(const B*)data,n,out);
}
static bool equal67(const B* a,const B* b){
 unsigned diff=0;for(unsigned i=0;i<32;++i)diff|=a[i]^b[i];return !diff;
}

static bool finish67(const B* shared,const Secret& auth,
                     U purpose,U sender,U receiver,U local,U epoch,Secret& out){
 if(!auth.peer)return false;
 Scalar67 prk;
 const U info[]={0x37365350u,purpose,sender,receiver,local,epoch,1};
 if(!mac67(auth.key,shared,32,prk.b)||!mac67(prk.b,info,sizeof info-3,out.key))return false;
 out.peer=auth.peer;
 return true;
}
__attribute__((noinline)) static bool derive67(const B* priv,const B* point,const Secret& auth,
                          U purpose,U sender,U receiver,U local,U epoch,Secret& out){
 if(!auth.peer)return false;
 Scalar67 shared;
 {
  Pair p;
  if(!p.load(priv)||!p.agree(point,shared.b))return false;
 }
 return finish67(shared.b,auth,purpose,sender,receiver,local,epoch,out);
}
static bool tokenDigest(U uid,U epoch,const B* point,B* hash){
 constexpr char label[]="PocketOS inbox 67";
 constexpr size_t n=sizeof label-1;
 B binding[n+8+65];
 memcpy(binding,label,n);memcpy(binding+n,&uid,4);memcpy(binding+n+4,&epoch,4);
 memcpy(binding+n+8,point,65);
 return digest(binding,sizeof binding,hash);
}
__attribute__((noinline)) static bool verifyInbox(U uid,U epoch,const B* auth,const B* data,size_t n){
 if(!epoch||n<65+8||n>65+72||data[0]!=4||auth[0]!=4)return false;
 B hash[32];if(!tokenDigest(uid,epoch,data,hash))return false;
 mbedtls_ecdsa_context ctx;mbedtls_ecdsa_init(&ctx);
 bool ok=!mbedtls_ecp_group_load(&ctx.grp,MBEDTLS_ECP_DP_SECP256R1)&&
     !mbedtls_ecp_point_read_binary(&ctx.grp,&ctx.Q,auth,65)&&
     !mbedtls_ecp_check_pubkey(&ctx.grp,&ctx.Q)&&
     !mbedtls_ecdsa_read_signature(&ctx,hash,32,data+65,n-65);
 mbedtls_ecdsa_free(&ctx);return ok;
}
struct Inbox67 {
 Secret history;
 Scalar67 inbox;
 U epoch=0;
 bool publishing=false;

 __attribute__((noinline)) bool load(U uid,U gen,B* data,size_t n){
  if((gen&&n!=60)||(!gen&&n)||!uid)return false;
  if(!history.peer){
   if(!vault50::historyKey67(history.key))return false;
   history.peer=uid;
  }
  if(!gen)return !epoch;
  if(gen<epoch)return false;
  if(gen==epoch)return true;
  if(!history.box(false,240,uid,uid,gen,0,data,inbox.b,32))return false;
  epoch=gen;return true;
 }
 __attribute__((noinline)) bool prepare(const Identity& me,B* dst,unsigned& n){
  if(epoch==UINT32_MAX||publishing)return false;
  Scalar67 scalar;B hash[32];
  {
   Pair ephemeral;
   if(!ephemeral.create(scalar.b)||!ephemeral.pub(dst+60))return false;
  }
  if(!history.box(true,240,me.uid,me.uid,epoch+1,0,dst,scalar.b,32)||
     !tokenDigest(me.uid,epoch+1,dst+60,hash))return false;
  ntls50yield();
  Pair p;size_t used=0;
  if(!p.load(me.sign)||mbedtls_ecdsa_write_signature(&p.k,MBEDTLS_MD_SHA256,hash,32,dst+125,&used,rng,nullptr))return false;
  n=125+used;publishing=true;return true;
 }
 bool wrap(bool seal,U kind,U from,U to,U local,B* envelope,Secret& key){
  if(!history.peer||!history.box(seal,192+kind,from,to,local,0,envelope,key.key,32))return false;
  key.peer=history.peer==from?to:from;
  return true;
 }
 __attribute__((noinline)) bool start(const Identity& me,const Command& job,const Secret& auth,U gen,
                                     const B* packet,size_t n,B* envelope,Secret& out){
  if(n<130||!verifyInbox(job.peer,gen,packet,packet+130,n-130))return false;
  ntls50yield();
  Scalar67 ephemeral;
  {Pair p;if(!p.create(ephemeral.b)||!p.pub(envelope))return false;}
  ntls50yield();
  return derive67(ephemeral.b,packet+130,auth,job.op,me.uid,job.peer,job.local,gen,out)&&
         wrap(true,job.op,me.uid,job.peer,job.local,envelope+65,out);
 }

 __attribute__((noinline)) bool open(U flag,U kind,U from,U to,U local,const Secret& auth,
                                    B*& data,size_t& n,Secret& key){
  if(!flag){key=auth;return true;}
  if(flag==2){
   if(n<60||!wrap(false,kind,from,to,local,data,key))return false;
   data+=60;n-=60;return true;
  }
  if(flag!=4||!epoch||to!=history.peer||n<69)return false;
  U gen;memcpy(&gen,data,4);
  if(gen!=epoch||data[4]!=4||!derive67(inbox.b,data+4,auth,kind,from,to,local,gen,key))return false;
  data+=69;n-=69;return true;
 }
};

struct Call67 {
 Scalar67 own;
 Secret session,tx,rx;
 U txBlock=UINT32_MAX,rxBlock=UINT32_MAX;
 void reset(){
  clear(own.b,32);
  session=Secret{};tx=Secret{};rx=Secret{};
  txBlock=rxBlock=UINT32_MAX;
 }
 static bool helloMac(const Secret& auth,U from,U to,U call,const B* pub,B* mac){
  const U fields[]={0x37364350,from,to,call};
  B data[sizeof fields+65];
  memcpy(data,fields,sizeof fields);memcpy(data+sizeof fields,pub,65);
  return mac67(auth.key,data,sizeof data,mac);
 }
 __attribute__((noinline)) bool start(const Secret& auth,U self,U id,B* data){
  reset();
  Pair p;
  return p.create(own.b)&&p.pub(data)&&helloMac(auth,self,auth.peer,id,data,data+65);
 }
 __attribute__((noinline)) bool accept(const Secret& auth,U self,U id,B* data){
  B check[32];
  if(!id||data[0]!=4||!helloMac(auth,auth.peer,self,id,data,check)||!equal67(check,data+65))return false;
  if(!derive67(own.b,data,auth,Audio,std::min(self,auth.peer),std::max(self,auth.peer),id,0,session))return false;
  txBlock=rxBlock=UINT32_MAX;
  return true;
 }
 bool frame(bool sending,U self,U call,U seq,B* encoded,B* pcm){
  if(!session.peer)return false;
  auto& key=sending?tx:rx;
  U& previous=sending?txBlock:rxBlock;
  const U from=sending?self:session.peer,to=sending?session.peer:self,block=(seq&0xffffffu)/1500;
  if(block!=previous){
   const U info[]={0x37364150,from,to,call,block};
   if(!mac67(session.key,info,sizeof info,key.key))return false;
   key.peer=session.peer;previous=block;
  }
  return key.box(sending,Audio,from,to,call,seq,encoded,pcm,324);
 }
};
