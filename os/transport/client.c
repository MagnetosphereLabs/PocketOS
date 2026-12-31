#include "../include/PocketHost.h"

#include "NetTls50.h"
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <sys/socket.h>
#include <time.h>
#include "esp_random.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "common.h"
#include "mbedtls/ssl.h"
#include "mbedtls/entropy.h"
#include "mbedtls/ctr_drbg.h"
#include "psa/crypto.h"
#include "mbedtls/platform.h"
#include "mbedtls/platform_util.h"
#include "ssl_misc.h"

#include "anchors.h"
#include "roots.inc"

typedef struct {
 mbedtls_ssl_context ssl;
 mbedtls_ssl_config cfg;
 mbedtls_x509_crt ca;
 int fd;
} Link;
typedef struct {
 Link *live;
 void *record;
 const char *problem;
 bool lending,compact,shortfall,tight;
} Slot;
static Slot service,web;
static mbedtls_ssl_session *cached;
static time_t expires;
static bool cachedCompact;

static unsigned taken;
static Slot *owner;
static void enter(Slot *s){
 while(__atomic_exchange_n(&taken,1,__ATOMIC_ACQUIRE))vTaskDelay(1);
 owner=s;
}
static void leave(void){
 owner=NULL;
 __atomic_store_n(&taken,0,__ATOMIC_RELEASE);
}
size_t ntls50inputBytes(bool compact){return MBEDTLS_SSL_IN_BUFFER_LEN-(compact?8192:0);}
bool ntls50publicOwner(void){return owner==&web;}
static size_t inputLength(const Slot *s){
 return ntls50inputBytes(s->compact)-(s->tight?4096:0);
}
size_t ntls50recordBytes(void){return inputLength(owner);}
static void *allocate(size_t n,size_t bytes){
 if(owner->record&&!owner->lending&&n==1&&bytes==ntls50recordBytes()){
  owner->lending=true;
  return memset(owner->record,0,bytes);
 }
 void *p=calloc(n,bytes);
 if(!p&&n&&bytes)owner->shortfall=true;
 return p;
}
static void relinquish(void *p){
 if(p&&p==owner->record){
  mbedtls_platform_zeroize(p,ntls50recordBytes());
  owner->lending=false;
 }else free(p);
}
static bool claim(Slot *s,bool small,bool tight){
 if(s->record||s->live)return false;
 s->compact=small;s->tight=tight;s->shortfall=false;s->problem=NULL;
 s->record=calloc(1,inputLength(s));
 if(!s->record)s->shortfall=true;
 return s->record!=NULL;
}
static bool reserve(Slot *s,bool small){return claim(s,small,false);}
bool ntls50webReserveTight(void){return claim(&web,true,true);}
bool ntls50reserve(bool small){return reserve(&service,small);}
bool ntls50webReserve(bool small){return reserve(&web,small);}
bool ntls50starved(void){return service.shortfall;}
bool ntls50webStarved(void){return web.shortfall;}
static void unreserve(Slot *s){
 if(!s->lending){free(s->record);s->record=NULL;}
}
void ntls50streaming(void){unreserve(&service);}
static const char *problem(const Slot *s){
 if(s->shortfall)return s==&web?"Not enough RAM for TLS":"Preparing connection";
 return s->problem?s->problem:"Secure connection failed";
}
const char *ntls50problem(void){return problem(&service);}
const char *ntls50webProblem(void){return problem(&web);}

static int signer(void*unused,const mbedtls_x509_crt* child,mbedtls_x509_crt** result){
 (void)unused;*result=NULL;
 for(size_t i=0;i<sizeof roots/sizeof *roots;i++){
  if(roots[i].len!=child->issuer_raw.len)continue;
  const unsigned char* der=bundle+roots[i].offset;
  if(memcmp(child->issuer_raw.p,der+roots[i].dn,roots[i].len))continue;
  if(!*result){
   *result=mbedtls_calloc(1,sizeof **result);
   if(!*result)return MBEDTLS_ERR_X509_ALLOC_FAILED;
   mbedtls_x509_crt_init(*result);
  }
  int rc=mbedtls_x509_crt_parse_der_nocopy(*result,der,roots[i].size);
  if(rc){
   mbedtls_x509_crt_free(*result);mbedtls_free(*result);*result=NULL;return rc;
  }
 }
 return 0;
}
int mbedtls_hardware_poll(void*ctx,unsigned char *buf,size_t len,size_t *olen){
 (void)ctx;esp_fill_random(buf,len);*olen=len;return 0;
}
static int randomBytes(void*ctx,unsigned char *buf,size_t n){esp_fill_random(buf,n);return 0;}
static int output(void *ctx,const unsigned char *buf,size_t len){
 int n=send(*(int*)ctx,buf,len,0);return n>=0?n:(errno==EAGAIN||errno==EINTR)?MBEDTLS_ERR_SSL_WANT_WRITE:-1;
}
static int input(void *ctx,unsigned char *buf,size_t len){
 int n=recv(*(int*)ctx,buf,len,0);return n>=0?n:(errno==EAGAIN||errno==EINTR)?MBEDTLS_ERR_SSL_WANT_READ:-1;
}
static int waitFor(int rc){return rc==MBEDTLS_ERR_SSL_WANT_READ||rc==MBEDTLS_ERR_SSL_WANT_WRITE;}
static void forget(void){
 if(cached){mbedtls_ssl_session_free(cached);free(cached);cached=NULL;}
}

static const char* cachedHost(void){return (const char*)(cached+1);}
bool ntls50forgetService(void){
 if(!cached)return true;
 if(__atomic_exchange_n(&taken,1,__ATOMIC_ACQUIRE))return false;
 owner=&service;
 forget();expires=0;
 leave();return true;
}
static void remember(void){
 const char *name=mbedtls_ssl_get_hostname(&service.live->ssl);
 if(!name||!*name){forget();return;}
 if(cached&&strcmp(cachedHost(),name))forget();
 if(!cached){
  size_t n=strlen(name)+1;
  cached=calloc(1,sizeof(*cached)+n);
  if(cached)memcpy(cached+1,name,n);
 }
 if(!cached)return;
 mbedtls_ssl_session_free(cached);mbedtls_ssl_session_init(cached);
 if(mbedtls_ssl_get_session(&service.live->ssl,cached))forget();
 else {expires=time(NULL)+600;cachedCompact=service.compact;}
}
static void closeLink(Slot *s){
 Link *l=s->live;
 if(!l)return;
 enter(s);
 mbedtls_ssl_free(&l->ssl);mbedtls_ssl_config_free(&l->cfg);
 mbedtls_x509_crt_free(&l->ca);free(l);s->live=NULL;
 leave();
}
void ntls50close(void){closeLink(&service);}
void ntls50webClose(void){closeLink(&web);}
void ntls50release(void){ntls50close();unreserve(&service);}
void ntls50webRelease(void){ntls50webClose();unreserve(&web);}

static bool setup(Slot *s,int fd,const char *name){
 static const int suites[]={MBEDTLS_SSL_CIPHERSUITES,0};
 static bool initialized;
 if(!initialized){
  if(mbedtls_platform_set_calloc_free(allocate,relinquish))return false;
  initialized=true;
 }
 if(psa_crypto_init()!=PSA_SUCCESS)return false;
 Link *l=s->live=calloc(1,sizeof(*l));
 if(!l){s->shortfall=true;return false;}
 l->fd=fd;
 mbedtls_ssl_init(&l->ssl);mbedtls_ssl_config_init(&l->cfg);mbedtls_x509_crt_init(&l->ca);
 if(mbedtls_ssl_config_defaults(&l->cfg,MBEDTLS_SSL_IS_CLIENT,MBEDTLS_SSL_TRANSPORT_STREAM,MBEDTLS_SSL_PRESET_DEFAULT))return false;
 mbedtls_ssl_conf_authmode(&l->cfg,MBEDTLS_SSL_VERIFY_REQUIRED);

 if(s==&service&&!strcmp(name,POCKET_SERVER_HOST)){
  if(mbedtls_x509_crt_parse_der_nocopy(&l->ca,anchor1,sizeof anchor1)||
     mbedtls_x509_crt_parse_der_nocopy(&l->ca,anchor2,sizeof anchor2))return false;
  mbedtls_ssl_conf_ca_chain(&l->cfg,&l->ca,NULL);
 }else{
  mbedtls_ssl_conf_ca_cb(&l->cfg,signer,NULL);
 }

 mbedtls_ssl_conf_tls13_enable_signal_new_session_tickets(&l->cfg,s==&service
     ?MBEDTLS_SSL_TLS1_3_SIGNAL_NEW_SESSION_TICKETS_ENABLED
     :MBEDTLS_SSL_TLS1_3_SIGNAL_NEW_SESSION_TICKETS_DISABLED);
 mbedtls_ssl_conf_rng(&l->cfg,randomBytes,NULL);
 mbedtls_ssl_conf_ciphersuites(&l->cfg,suites);
 if(!s->record||mbedtls_ssl_setup(&l->ssl,&l->cfg)||!s->lending||
    l->ssl.in_buf!=s->record||l->ssl.in_buf_len!=ntls50recordBytes()||
    mbedtls_ssl_set_hostname(&l->ssl,name))return false;
 mbedtls_ssl_set_bio(&l->ssl,&l->fd,output,input,NULL);
 if(s==&service){
  if(cached&&!strcmp(cachedHost(),name)&&cachedCompact==s->compact&&time(NULL)<expires&&time(NULL)>expires-610)mbedtls_ssl_set_session(&l->ssl,cached);
  forget();
 }
 return true;
}

#if MBEDTLS_VERSION_NUMBER != 0x03060800 || defined(MBEDTLS_SSL_RENEGOTIATION) || defined(MBEDTLS_SSL_EARLY_DATA) || defined(MBEDTLS_SSL_PROTO_DTLS)
#error Review public handshake ownership before changing the transport SDK or protocol modes
#endif
static void finishWebHandshake(mbedtls_ssl_context *ssl){
 if(!ssl->session||ssl->session_negotiate||
    mbedtls_ssl_conf_is_signal_new_session_tickets_enabled(ssl->conf))return;
 if(mbedtls_ssl_get_version_number(ssl)==MBEDTLS_SSL_VERSION_TLS1_3&&ssl->handshake){

  if(!ssl->transform_application||ssl->transform_in!=ssl->transform_application||
     ssl->transform_out!=ssl->transform_application)return;
  mbedtls_ssl_handshake_free(ssl);
  mbedtls_free(ssl->handshake);ssl->handshake=NULL;
  mbedtls_ssl_transform_free(ssl->transform_negotiate);
  mbedtls_free(ssl->transform_negotiate);ssl->transform_negotiate=NULL;
 }

 if(ssl->session->peer_cert){
  mbedtls_x509_crt_free(ssl->session->peer_cert);
  mbedtls_free(ssl->session->peer_cert);ssl->session->peer_cert=NULL;
 }
}
static bool openLink(Slot *s,int fd,const char *name,uint32_t timeout,bool (*cancel)(void*),void *ctx){
 closeLink(s);
 s->problem=NULL;s->shortfall=false;
 if(!name||!*name||!timeout)return false;
 if(time(NULL)<1640995200){s->problem="Sync the clock first";return false;}

 if(!s->record){
  if(s==&web){
   if(!ntls50webReserve(true)&&!ntls50webReserveTight())return false;
  }else if(!reserve(s,false))return false;
 }
 enter(s);
 bool ok=setup(s,fd,name);
 leave();
 if(!ok)goto fail;
 int64_t deadline=esp_timer_get_time()+1000LL*timeout;
 for(;;){
  if(cancel?cancel(ctx):ntls50cancelled())goto fail;
  enter(s);
  int rc=mbedtls_ssl_handshake_step(&s->live->ssl);
  bool done=mbedtls_ssl_is_handshake_over(&s->live->ssl);
  if(done&&mbedtls_ssl_get_verify_result(&s->live->ssl))rc=MBEDTLS_ERR_X509_CERT_VERIFY_FAILED;
  if(s==&web&&done&&!rc)finishWebHandshake(&s->live->ssl);
  if(s==&service&&done&&!rc&&mbedtls_ssl_get_version_number(&s->live->ssl)==MBEDTLS_SSL_VERSION_TLS1_2)remember();
  leave();
  if(rc&&!waitFor(rc)){
   if(rc==MBEDTLS_ERR_X509_CERT_VERIFY_FAILED)s->problem="Check clock or certificate";
   goto fail;
  }
  if(esp_timer_get_time()>=deadline){s->problem="Connection timed out";goto fail;}
  if(done)return true;
  ntls50yield();
 }
fail:closeLink(s);return false;
}
bool ntls50openService(int fd,const char *hostname,uint32_t timeout){
 return openLink(&service,fd,hostname,timeout,NULL,NULL);
}
bool ntls50open(int fd,uint32_t timeout){return ntls50openService(fd,POCKET_SERVER_HOST,timeout);}
bool ntls50webOpen(int fd,const char *host,uint32_t timeout,bool (*cancel)(void*),void *ctx){
 return cancel&&openLink(&web,fd,host,timeout,cancel,ctx);
}
static int writeLink(Slot *s,const void *data,size_t len){
 if(!s->live)return -1;
 enter(s);
 int n=mbedtls_ssl_write(&s->live->ssl,data,len>MBEDTLS_SSL_OUT_CONTENT_LEN?MBEDTLS_SSL_OUT_CONTENT_LEN:len);
 leave();
 return waitFor(n)?0:n<=0?-1:n;
}
static int readLink(Slot *s,void *data,size_t len){
 if(!s->live)return -1;
 enter(s);
 int n=mbedtls_ssl_read(&s->live->ssl,data,len);
 if(n==MBEDTLS_ERR_SSL_RECEIVED_NEW_SESSION_TICKET&&s==&service)remember();

 if(s==&web&&s->compact&&n==MBEDTLS_ERR_SSL_BAD_INPUT_DATA){
  const mbedtls_ssl_context *ssl=&s->live->ssl;
  if(ssl->in_left>=5&&ssl->in_hdr){
   size_t payload=((size_t)ssl->in_hdr[3]<<8)|ssl->in_hdr[4];
   size_t need=(size_t)(ssl->in_hdr-ssl->in_buf)+5+payload;
   if(need>ssl->in_buf_len&&need<=ntls50inputBytes(false)){
    leave();return NTLS50_LARGE_RECORD;
   }
  }
 }
 leave();
 return waitFor(n)||n==MBEDTLS_ERR_SSL_RECEIVED_NEW_SESSION_TICKET?0:n<=0?-1:n;
}
int ntls50send(const void *data,size_t len){return writeLink(&service,data,len);}
int ntls50recv(void *data,size_t len){return readLink(&service,data,len);}
int ntls50webSend(const void *data,size_t len){return writeLink(&web,data,len);}
int ntls50webRecv(void *data,size_t len){return readLink(&web,data,len);}
mbedtls_ms_time_t mbedtls_ms_time(void){return esp_timer_get_time()/1000;}
