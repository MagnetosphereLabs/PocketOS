#pragma once

#include <algorithm>
#include <cstring>
#include <strings.h>
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <fcntl.h>
#include <sys/socket.h>
#ifdef ESP_PLATFORM
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#else
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <unistd.h>
#endif

namespace net50::http {

template<class Waiting>
bool connectTcp(int& fd,const sockaddr* addr,socklen_t len,uint32_t end,
                Waiting waiting,bool noDelay,int pollUs=40000){
 if(!waiting(end))return false;
 fd=::socket(AF_INET,SOCK_STREAM,0);
 if(fd<0||fcntl(fd,F_SETFL,O_NONBLOCK)<0)return false;
 if(noDelay){
  int on=1;setsockopt(fd,IPPROTO_TCP,TCP_NODELAY,&on,sizeof on);
 }
 if(!::connect(fd,addr,len))return waiting(end);
 if(errno!=EINPROGRESS)return false;
 while(waiting(end)){
  timeval timeout{0,pollUs};fd_set w;FD_ZERO(&w);FD_SET(fd,&w);
  int rc=::select(fd+1,nullptr,&w,nullptr,&timeout);
  if(rc<0&&errno!=EINTR)return false;
  if(rc<=0)continue;
  int code=0;socklen_t size=sizeof code;
  return !getsockopt(fd,SOL_SOCKET,SO_ERROR,&code,&size)&&!code&&waiting(end);
 }
 return false;
}

template<class Waiting,class Send>
bool writeAll(const uint8_t* data,size_t n,uint32_t end,Waiting waiting,Send sendBytes){
 while(n&&waiting(end)){
  int k=sendBytes(data,n);
  if(k<0||size_t(k)>n)return false;
  if(!k){
#ifdef ESP_PLATFORM
   vTaskDelay(1);
#else
   usleep(1000);
#endif
   continue;
  }
  data+=k;n-=k;
 }
 return !n;
}

template<class Next>
int line(char* dst,unsigned capacity,unsigned& total,unsigned limit,Next next,bool truncate=false){
 if(!capacity)return -1;
 unsigned n=0;
 for(;;){
  int c=next();
  if(c<0||++total>limit)return -1;
  if(c=='\n')break;
  if(c=='\r')continue;
  if(n+1<capacity)dst[n++]=char(c);
  else if(!truncate)return -1;
 }
 dst[n]=0;return int(n);
}

inline bool visible(const char* url){
 if(!url||!*url)return false;
 for(auto p=url;*p;++p)
  if((unsigned char)*p<33||(unsigned char)*p>126||strchr("\\\"<>#",*p))return false;
 return true;
}
struct Address {
 char host[128]{};
 const char* path=nullptr;
 unsigned port=0;
 bool secure=false;
 bool parse(const char* s){
  if(!visible(s))return false;
  secure=!strncasecmp(s,"https://",8);
  if(!secure&&strncasecmp(s,"http://",7))return false;
  s+=secure?8:7;
  unsigned len=0;
  while(*s&&*s!=':'&&*s!='/'&&*s!='?'){
   char c=*s++;
   if(len>=sizeof host-1||!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||
       (c>='0'&&c<='9')||c=='.'||c=='-'))return false;
   host[len++]=c;
  }
  if(!len||host[0]=='.'||host[len-1]=='.')return false;
  host[len]=0;
  port=secure?443:80;
  if(*s==':'){
   ++s;port=0;
   while(*s>='0'&&*s<='9'){
    port=port*10+*s++-'0';
    if(port>65535)return false;
   }
   if(!port)return false;
  }
  if(*s&&*s!='/'&&*s!='?')return false;
  path=s;return true;
 }
 bool redirect(const char* to,char* dst,unsigned capacity)const{
  if(!visible(to))return false;
  auto scheme=secure?"https":"http";
  int n=-1;
  if(!strncmp(to,"//",2))n=snprintf(dst,capacity,"%s:%s",scheme,to);
  else if(to[0]=='/')n=snprintf(dst,capacity,"%s://%s:%u%s",scheme,host,port,to);
  else if(!strncasecmp(to,"https://",8)||(!secure&&!strncasecmp(to,"http://",7)))
   n=snprintf(dst,capacity,"%s",to);
  else if(!strchr(to,':')){
   const char* end=strchr(path,'?');if(!end)end=path+strlen(path);
   while(end!=path&&end[-1]!='/')--end;
   int count=end-path;
   n=snprintf(dst,capacity,"%s://%s:%u%.*s%s",scheme,host,port,count?count:1,count?path:"/",to);
  }
  return n>=0&&unsigned(n)<capacity;
 }
};

template<class Pipe> struct Response{
 Pipe& pipe;
 explicit Response(Pipe& p):pipe(p){}
 char location[512]{};
 uint8_t raw[768]{};
 unsigned at=0,count=0,chunk=0,total=0;
 bool chunked=false,needEnd=false,eof=false;
 int byte(){
  if(eof)return -1;
  if(at==count){
   int n=pipe.recv(raw,sizeof raw);
   if(n<=0||unsigned(n)>sizeof raw){eof=true;return -1;}
   at=0;count=unsigned(n);
  }
  return raw[at++];
 }
 bool line(char* buf,unsigned capacity){
  return net50::http::line(buf,capacity,total,16384,[this](){
   int c=byte();return c?c:-1;
  })>=0;
 }
 static bool number(const char* s,unsigned base,unsigned& val){
  val=0;unsigned digits=0;
  for(;*s&&*s!=';'&&*s!=' ';++s){
   int ch=*s;
   unsigned d=ch>='0'&&ch<='9'?unsigned(ch-'0'):ch>='a'&&ch<='f'?unsigned(ch-'a'+10):
      ch>='A'&&ch<='F'?unsigned(ch-'A'+10):16u;
   if(d>=base||val>0x0fffffffu)return false;
   val=val*base+d;++digits;
  }
  return digits>0;
 }
 template<class Extra> __attribute__((noinline)) int headers(Extra extra,bool allowIcy=false){
  char buf[1024];
  if(!line(buf,sizeof buf)||(strncmp(buf,"HTTP/1.",7)&&(!allowIcy||strncmp(buf,"ICY ",4))))return 0;
  char* status=strchr(buf,' ');unsigned code=0;
  if(!status||!number(status+1,10,code)||code>599)return 0;
  while(line(buf,sizeof buf)){
   if(!*buf)return code;
   char* value=strchr(buf,':');if(!value)continue;
   *value++=0;while(*value==' '||*value=='\t')++value;
   if(!strcasecmp(buf,"location")){
    if(strlen(value)>=sizeof location)return 0;
    strcpy(location,value);
   }else if(!strcasecmp(buf,"transfer-encoding")){
    if(strcasecmp(value,"chunked"))return 0;
    chunked=true;
   }else if(!strcasecmp(buf,"content-encoding")){
    if(strcasecmp(value,"identity"))return 0;
   }else if(!extra(buf,value))return 0;
  }
  return 0;
 }
 int body(){
  if(eof)return -1;
  if(chunked){
   if(!chunk){
    char size[64];total=0;
    if(needEnd&&(byte()!='\r'||byte()!='\n'))return -1;
    if(!line(size,sizeof size)||!number(size,16,chunk))return -1;
    if(!chunk){eof=true;return -1;}
    needEnd=true;
   }
   --chunk;
  }
  return byte();
 }

 unsigned buffered(uint8_t* dst,unsigned cap){
  unsigned n=std::min(cap,count-at);
  if(chunked)n=std::min(n,chunk);
  if(n){
   memcpy(dst,raw+at,n);at+=n;
   if(chunked)chunk-=n;
  }
  return n;
 }
};

template<class Pipe>
__attribute__((noinline)) bool get(Pipe& pipe,const Address& a,const char* accept,const char* extra=""){
 char req[768];
 int n=snprintf(req,sizeof req,
  "GET %s%s HTTP/1.1\r\nHost: %s:%u\r\nUser-Agent: PocketOS/1.0-Beta-1 (Cardputer ADV)\r\nAccept: %s\r\nAccept-Encoding: identity\r\nConnection: close\r\n%s\r\n",
  a.path[0]=='/'?"":"/",a.path,a.host,a.port,accept,extra);
 return n>0&&size_t(n)<sizeof req&&pipe.send(req);
}
}
