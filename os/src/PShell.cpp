#include "PShell.h"
#ifdef ARDUINO
#include "Files.h"
#endif
#include <Arduino.h>
#include "SharedJobs.h"
#include "Native.h"
#include <memory>
#include <new>
#include <ff.h>
#include "UserFiles.h"
#include <mbedtls/sha256.h>
#include <algorithm>
#include <atomic>
#include <cstring>
#include <cstdarg>
#include <strings.h>

namespace PShell {
namespace {

constexpr int W=28, H=7, ROWS=72, MAXLINE=108, HISTORY=6, PATHLEN=152;
char BASE[]="0:/Pocket/Home";
bool haveSD=true;
char flashDisk=0;
const char* driveName(const char* path){return path[0]==flashDisk?"flash":"sd";}
const char *const commands[]={
 "help","clear","history","pwd","cd","ls","echo","mkdir","touch","cat",
 "less","nano","cp","mv","rm","grep","free","df","uptime","uname","ps","top"
};
portMUX_TYPE mux=portMUX_INITIALIZER_UNLOCKED;
bool enabled=false,initializing=false;
std::atomic<bool> paused{false};
void submitWork();
Snapshot frame{};

constexpr uint32_t LoadingDelayMs=180;
uint32_t busySince=0;
bool pendingOutput=false;
void startBusy(){
 frame.busy=true;
 busySince=millis();
 pendingOutput=true;
}
std::atomic<bool> cancel(false), more(false);
bool online=false, completing=false, paging=false, submitted=false;

struct ReadState {
 char path[PATHLEN]{},data[256]{},line[168]{};
 uint32_t size=0,offset=0;
 int at=0,used=0,n=0,emit=-1;
 bool eof=false;
};
struct History {
 char output[ROWS][W+1]{}, history[HISTORY][MAXLINE+1]{};
 ReadState reader{};
};
native04::Block<History> console{native04::Terminal};
char edit[MAXLINE+1]{};
int head=0, count=0, back=0, cursor=0, histories=0, recall=0;
char cwd[PATHLEN]="0:/";
char command[MAXLINE+1]{}, draft[MAXLINE+1]{};
const char* filter=nullptr;
int pagelines=0;

void push(const char *s, int n) {
 n=n>W?W:n;
 memcpy(console.get()->output[head],s,n);
 console.get()->output[head][n]=0;
 head=(head+1)%ROWS;
 if(count<ROWS) ++count;
}

void refresh(bool busy,bool pagePrompt=false) {
 int bottom=H-1;
 frame.cursorX=frame.cursorY=-1;
 memset(frame.lines,0,sizeof frame.lines);
 if(busy) {
   strcpy(frame.lines[bottom],pagePrompt?"Space = More   q = Quit":"Loading...   Ctrl+C = Stop");
 } else if(back) {
   snprintf(frame.lines[bottom],W+1,"Scrollback -%d   PgDn",back);
 } else {
   char prompt[W+MAXLINE+2];
   const char *leaf=strrchr(cwd,'/')+1;
   if(!*leaf) leaf=driveName(cwd);
   else if(!strcasecmp(cwd,BASE)) leaf="~";
   int start=snprintf(prompt,sizeof prompt,"%.9s $ ",leaf);
   snprintf(prompt+start,sizeof prompt-start,"%s",edit);
   int at=start+cursor;
   int offset=at<W ? 0 : at-W+1;
   snprintf(frame.lines[bottom],W+1,"%.*s",W,prompt+offset);
   frame.cursorX=at-offset; frame.cursorY=bottom;
 }
 for(int i=0; i<bottom && i+back<count; ++i)
   memcpy(frame.lines[bottom-i-1],console.get()->output[(head+ROWS-back-i-1)%ROWS],W+1);
 frame.editor=false;
 frame.busy=busy;
 pendingOutput=false;
 ++frame.revision;
}

void row(const char *s, int n) {
 if(cancel) return;
 portENTER_CRITICAL(&mux);
 push(s,n);
 bool stop=paging && ++pagelines>=H-1;

 if(stop){
   more=false;
   paused=true;
   refresh(true,true);
 }else pendingOutput=true;
 portEXIT_CRITICAL(&mux);
}
void print(const char *s) {
 if(filter && !strstr(s,filter)) return;
 do {
   int n=strlen(s); if(n>W)n=W;
   row(s,n);
   s+=n;
 } while(*s && !cancel);
}
void format(const char *fmt,...) {
 char buf[200];va_list ap;va_start(ap,fmt);
 vsnprintf(buf,sizeof buf,fmt,ap);va_end(ap);print(buf);
}
void error(const char *s) {
 filter=nullptr;
 print(s);
}
bool component(const char *s) {
 size_t len=strlen(s);
 if(!len || len>80 || *s=='.' || *s==' ' || s[len-1]=='.' || s[len-1]==' ')return false;
 for(;*s;++s) if(*s<32 || *s>126 || strchr("~:/\\*?\"<>|",*s)) return false;
 return true;
}
bool allowed(const FILINFO& f) {
 return !(f.fattrib & (AM_HID|AM_SYS)) && component(f.fname);
}
bool under(const char* p,const char* base){
 size_t n=strlen(base);
 return strncasecmp(p,base,n)==0 && (!p[n]||p[n]=='/');
}

bool resolve(const char *input,char *path) {
 if(!online) { error("Card offline"); return false; }
 if(!input || !*input) {error("Empty path");return false;}
 const bool automatic=!under(input,"/sd");
 if(under(input,"/flash")){error("Use /home");return false;}
 if(*input=='/'||under(input,"~")){
   strcpy(path,BASE);
   if(under(input,"/sd")){
    if(!haveSD||!flashDisk||flashDisk=='0'){error("Card offline");return false;}
    path[0]='0';input+=3;
   }else if(under(input,"/home"))input+=5;
   else if(under(input,"~"))input+=1;
 }else strcpy(path,cwd);
 if(!under(path+1,BASE+1)){error("Home unavailable");return false;}
 while(*input) {
   if(*input=='/') {++input; continue;}
   size_t n=strcspn(input,"/");
   if(n>80){error("Name too long");return false;}
   char part[81];memcpy(part,input,n);part[n]=0;input+=n;
   if(!strcmp(part,"."))continue;
   if(!strcmp(part,"..")) {
     char *last=strrchr(path,'/');
     if(strlen(path)>sizeof(BASE)-1)last[0]=0;else if(*input){error("Outside home");return false;}
     continue;
   }
   if(!component(part)){error("Unsupported file name");return false;}
   if(strlen(path)+1+n>=PATHLEN){error("Path too long");return false;}
   if(path[3])strcat(path,"/");
   strcat(path,part);
 }
 if(automatic && haveSD && flashDisk && path[0]==flashDisk && under(path,BASE) && path[sizeof BASE-1]=='/'){
#if POCKET_PRIVATE_FILES
   auto located=pfs::locate(path);
   if(located!=FR_OK&&located!=FR_NO_FILE){error("Check storage");return false;}
#else
   FILINFO f{};
   if(pfs::info(path,&f)==FR_NO_FILE){
     path[0]='0';
     if(pfs::info(path,&f)!=FR_OK)path[0]=flashDisk;
   }
#endif
 }
 if(!under(path+1,BASE+1)){error("Outside home");return false;}
 return true;
}
enum Access { Existing, New, Movable };
bool writableHome(const char* path){
 return (path[0]==flashDisk || (haveSD&&path[0]=='0')) &&
         under(path+1,BASE+1) && path[sizeof BASE-1]=='/';
}

bool place(char* path,size_t bytes){
#if POCKET_PRIVATE_FILES
 return writableHome(path)&&pfs::place(path,bytes);
#elif defined(ARDUINO)
 if(path[0]==flashDisk&&!pfs::onFlash(bytes)){
   if(!haveSD||!writableHome(path))return false;

   char copy[PATHLEN];strcpy(copy,path);copy[0]='0';
   for(char* name=copy+3,*end=strchr(name,'/');end;name=end+1,end=strchr(name,'/')){
     *end=0;
     FILINFO info{};auto rc=pfs::info(copy,&info);
     if(rc==FR_NO_FILE&&pfs::mkdir(copy)==FR_OK)rc=pfs::info(copy,&info);
     if(rc!=FR_OK||!(info.fattrib&AM_DIR)||(info.fattrib&AM_RDO)||!allowed(info)||strcasecmp(name,info.fname))return false;
     *end='/';
   }
   path[0]='0';
 }
#endif
 return true;
}

bool check(char *path, Access mode, bool directory=false, bool quiet=false) {
 if(mode!=Existing && !writableHome(path)) {
   if(!quiet)error("Write below /home only"); return false;
 }
 if(!path[3]) {
   if(!directory&&!quiet)error("Expected a file");
   return directory;
 }
 char *p=path+3;
 while(*p) {
   if(cancel)return false;
   char *slash=strchr(p,'/');
   if(slash)*slash=0;
   FILINFO info{};
   FRESULT result=pfs::info(path,&info);
   bool ok=result==FR_OK && allowed(info) && !strcasecmp(info.fname,p);
   if(slash)*slash='/';
   if(!slash && mode==New) {
     if(result==FR_NO_FILE)return true;
     if(!quiet)error("Exists or inaccessible");
     return false;
   }
   if(!ok || ((info.fattrib&AM_DIR)!=0)!=(slash!=nullptr || directory) ||
      (mode!=Existing && (info.fattrib&AM_RDO))) {
      if(!quiet)error("Missing, protected or type");
      return false;
   }
   if(!slash) break;
   p=slash+1;
 }
 return true;
}

#include "Nano.inc"

enum class Flow {Idle,Read,Copy,List,Tab,OpenEditor};
Flow flow=Flow::Idle;
uint32_t editorStart=0;
std::unique_ptr<pfs::File> srcFile,dstFile;
struct Directory {
 pfs::Directory dir{};
 bool skipPrivate=false,detailed=false,directory=false;
 int matches=0,prefix=0;
 char result[96]{};
};
std::unique_ptr<Directory> listing;
void list(char *path,bool detailed=false){
 if(!check(path,Existing,true))return;
 std::unique_ptr<Directory> start(new(std::nothrow) Directory{});
 if(!start){error("Low memory");return;}
 if(pfs::scan(&start->dir,path,path[0]==flashDisk)!=FR_OK){error("Can't open directory");return;}
 start->skipPrivate=!strcasecmp(path,"0:/Pocket");
 start->detailed=detailed;
 listing=std::move(start);flow=Flow::List;
}
void offer(Directory& d,const char* s,bool directory){
 const char* leaf=edit+d.prefix;
 if(strncasecmp(s,leaf,strlen(leaf))||strlen(s)>80||strpbrk(s," '"))return;
 if(!d.matches){strcpy(d.result,s);d.directory=directory;}
 else{
   size_t k=0;
   while(d.result[k]&&s[k]&&!strncasecmp(d.result+k,s+k,1))++k;
   d.result[k]=0;
 }
 ++d.matches;
}
void finishCompletion(Directory& d){
 if(!d.matches||cancel)return;
 if(d.matches==1)strcat(d.result,d.directory?"/":" ");
 if(d.prefix+strlen(d.result)>MAXLINE)return;
 strcpy(edit+d.prefix,d.result);cursor=strlen(edit);
}
void stepList(){
 auto& d=*listing;
 FILINFO info{};
 for(unsigned i=0;i<16&&!cancel;++i){
   auto rc=pfs::next(&d.dir,&info);
   if(rc!=FR_OK||!info.fname[0]){
     if(rc!=FR_OK)error("Directory read failed");
     else if(flow==Flow::Tab)finishCompletion(d);
     break;
   }
   if(allowed(info)&&!(d.skipPrivate&&(!strcasecmp(info.fname,"swap")||!strcasecmp(info.fname,"system")))){
     bool folder=info.fattrib&AM_DIR;
     if(flow==Flow::Tab)offer(d,info.fname,folder);
     else if(d.detailed)format("%8lu %s%s",(unsigned long)info.fsize,info.fname,folder?"/":"");
     else format("%s%s",info.fname,folder?"/":"");
   }
   if(i==15)return;
 }
 pfs::finish(&d.dir);listing.reset();flow=Flow::Idle;
}
void readFile(char *path){
 if(!check(path,Existing))return;
 auto& r=console.get()->reader;
 r=ReadState{};
 strcpy(r.path,path);
 FILINFO info{};
 if(pfs::info(path,&info)!=FR_OK){error("Cannot read file");return;}
 r.size=info.fsize;flow=Flow::Read;
}
bool reopenRead(ReadState& r){
 FILINFO info{};
 if(pfs::info(r.path,&info)!=FR_OK||info.fsize!=r.size){error("File changed");return false;}
 std::unique_ptr<pfs::File> f(new(std::nothrow) pfs::File{});
 if(!f){error("Low memory");return false;}
 if(pfs::open(f.get(),r.path,FA_READ)!=FR_OK){error("Cannot read file");return false;}
 if(r.offset&&pfs::seek(f.get(),r.offset)!=FR_OK){pfs::close(f.get());error("Seek failed");return false;}
 srcFile=std::move(f);return true;
}
void stepRead(){
 auto& r=console.get()->reader;
 unsigned chunks=0;
 while(!cancel){
   if(r.emit>=0){
     int n=std::min(W,r.used-r.emit);
     row(r.line+r.emit,n);r.emit+=n;
     if(r.emit>=r.used){r.used=0;r.emit=-1;}
     if(paused.load()){

       if(srcFile){pfs::close(srcFile.get());srcFile.reset();}
       return;
     }
     continue;
   }
   if(r.eof)break;
   if(r.at==r.n){
     if(chunks++>=3)return;
     if(!srcFile&&!reopenRead(r))break;
     UINT got=0;
     if(pfs::read(srcFile.get(),r.data,sizeof r.data,&got)!=FR_OK){error("Read failed");break;}
     r.offset+=got;r.at=0;r.n=got;
     if(!got){r.eof=true;if(!r.used)break;}
   }
   if(!r.eof){
     unsigned char ch=r.data[r.at++];
     if(ch=='\r')continue;
     if(ch!='\n'){
       if(ch=='\t')ch=' ';
       r.line[r.used++]=(ch>=32&&ch<127)?ch:'.';
       if(r.used<int(sizeof r.line)-1)continue;
     }
   }
   r.line[r.used]=0;
   if(filter&&!strstr(r.line,filter))r.used=0;
   else r.emit=0;
 }
 if(srcFile){pfs::close(srcFile.get());srcFile.reset();}
 r=ReadState{};flow=Flow::Idle;
}
void stepCopy(){
 bool ok=true;
 for(int i=0;i<4&&!cancel;i++){
   char block[512];UINT n=0,sent=0;
   if(pfs::read(srcFile.get(),block,sizeof block,&n)!=FR_OK){ok=false;break;}
   if(!n)break;
   if(pfs::write(dstFile.get(),block,n,&sent)!=FR_OK||sent!=n){ok=false;break;}
   if(i==3)return;
 }
 pfs::close(srcFile.get());
 if(pfs::close(dstFile.get())!=FR_OK||!ok||cancel)error("Partial file. Check card.");
 srcFile.reset();dstFile.reset();flow=Flow::Idle;
}
void createFile(char *path,const char *data, char *source=nullptr) {
 if(!check(path,New))return;
#ifdef ARDUINO
 if(path[0]==flashDisk){
   FILINFO info{};
   if(source&&(!check(source,Existing)||pfs::info(source,&info)!=FR_OK))return;
   if(!place(path,source?info.fsize:strlen(data))){error("Internal full. Insert SD");return;}
   if(path[0]!=flashDisk&&!check(path,New))return;
 }
#endif

 std::unique_ptr<pfs::File> in(source?new(std::nothrow) pfs::File{}:nullptr);
 std::unique_ptr<pfs::File> out(new(std::nothrow) pfs::File{});
 if(!out||(source&&!in)){error("Low memory");return;}
 if(source && (!check(source,Existing)||pfs::open(in.get(),source,FA_READ)!=FR_OK)){
   error("Can't read source");return;
 }
 if(pfs::open(out.get(),path,FA_WRITE|FA_CREATE_NEW)!=FR_OK){
   if(source)pfs::close(in.get());
   error("Create failed"); return;
 }
 if(source){
   srcFile=std::move(in);dstFile=std::move(out);flow=Flow::Copy;
   return;
 }
 UINT n=strlen(data),sent=0;
 bool ok=pfs::write(out.get(),data,n,&sent)==FR_OK&&sent==n;
 if(pfs::close(out.get())!=FR_OK||!ok)error("Partial file. Check card.");
}

void moveFile(char *src,char *dst,bool trash) {
 if(!check(src,Movable))return;
 if(trash) {
   if(under(src+1,":/Pocket/Home/Trash")){error("Already in Trash");return;}
   strcpy(dst,"0:/Pocket/Home/Trash");dst[0]=src[0];
   if(!check(dst,Existing,true,true)){
     if(!check(dst,New)||pfs::mkdir(dst)!=FR_OK){error("Trash unavailable");return;}
   }
   strcat(dst,strrchr(src,'/'));
 }
 if(src[0]!=dst[0]){error("Use cp across drives");return;}
 if(!check(dst,New))return;
 if(pfs::move(src,dst)!=FR_OK)error("Move failed");
 else if(trash)print("Moved to ~/Trash");
}

void complete() {

 if(cursor!=(int)strlen(edit)||strpbrk(edit,"\"'\\"))return;
 const char *token=strrchr(edit,' ');token=token?token+1:edit;
 const char *leaf=strrchr(token,'/');leaf=leaf?leaf+1:token;
 if(token==edit){
   Directory d{};
   for(auto s:commands)offer(d,s,false);
   finishCompletion(d);return;
 }
 char path[PATHLEN],base[MAXLINE+2]{};
 if(token==leaf)strcpy(base,".");
 else memcpy(base,token,leaf-token);
 if(!resolve(base,path)||!check(path,Existing,true))return;
 list(path);
 if(flow==Flow::List){listing->prefix=int(leaf-edit);flow=Flow::Tab;}
}

void execute() {

 char* words[14]; int argc=0;
 char *r=command,*w=command;
 char *redirect=nullptr;
 while(*r){
   while(*r==' ')++r;
   if(!*r)break;
   if(*r=='|'||*r=='>') {
     char op=*r++;
     while(*r==' ')++r;
     if(!argc||!*r){error("Missing argument");return;}
     if(op=='|'){
       if(strncmp(r,"grep ",5)){error("Use: command | grep text");return;}
       r+=5;while(*r==' ')++r;
       filter=r;
     } else redirect=r;
     size_t n=strlen(r);
     if(n>=2 && (*r=='\''||*r=='"')&&r[n-1]==*r){
       r[n-1]=0;
       if(filter)filter=r+1;else redirect=r+1;
     }
     break;
   }
   if(argc>=14){error("Too many words");return;}
   words[argc++]=w;
   char quote=0;
   while(*r){
     char ch=*r;
     if(!quote && (ch==' '||ch=='|'||ch=='>')) break;
     ++r;
     if(ch=='\\'&&quote!='\''&&*r){*w++=*r++;continue;}
     if(quote && quote==ch)quote=0;
     else if(!quote&&(ch=='\''||ch=='"'))quote=ch;
     else *w++=ch;
   }
   if(quote){error("Unclosed quote");return;}
   if(*r==' ')++r;
   else if(*r && w==r){error("Space before | or >");return;}
   *w++=0;
 }
 if(!argc)return;
 const char *cmd=words[0],*a=argc>1?words[1]:"",*b=argc>2?words[2]:"";
 auto is=[cmd](const char *s){return !strcmp(cmd,s);};
 char first[PATHLEN],second[PATHLEN];
 if(redirect&&!is("echo")){error("Use: echo text > file");return;}
 if(filter && !(is("ls")||is("cat")||is("echo")||is("help")||is("history"))){
   error("Try: cat file | grep word"); return;
 }
 if(is("help")){
   print("cd pwd ls [-l] cat less");
   print("nano file  ^S=Save  ^X=Exit");
   print("mkdir cp mv touch rm");
   print("echo words > file");
   print("grep text file / history");
   print("df free ps uptime uname");
   print("clear / Tab / Ctrl+C");
   print("Home: /home   Card: /sd");
   print("rm moves to ~/Trash");
 } else if(is("clear")){
   portENTER_CRITICAL(&mux);
   head=count=0;
   portEXIT_CRITICAL(&mux);
 } else if(is("history")){
   for(int i=0;i<histories;++i)format("%d %s",i+1,console.get()->history[i]);
 } else if(is("pwd"))format("/%s%s",(!flashDisk||cwd[0]==flashDisk)?"home":"sd",cwd+sizeof(BASE)-1);
 else if(is("uname"))print("Pocket OS / ESP32-S3");
 else if(is("uptime"))format("%lus",(unsigned long)(millis()/1000u));
 else if(is("ps")||is("top")){
   format("%u tasks / %u MHz",(unsigned)uxTaskGetNumberOfTasks(),(unsigned)getCpuFrequencyMhz());
   format("Heap %u KiB",(unsigned)(ESP.getFreeHeap()/1024));
 } else if(is("free")){
   format("Heap free %u KiB",(unsigned)(ESP.getFreeHeap()/1024));
   format("Low water %u KiB",(unsigned)(ESP.getMinFreeHeap()/1024));
   format("Max block %u KiB",(unsigned)(ESP.getMaxAllocHeap()/1024));
 } else if(is("df")){
   if(!online)error("Storage offline");
#ifdef ARDUINO
   if(flashDisk){
     auto f=pocketfiles::usage();
     if(f.valid)format("/flash  %lu KiB free",(unsigned long)(f.free>>10));
   }
#endif
   if(haveSD){
     FF_DIR dir{};
     if(f_opendir(&dir,"0:/")!=FR_OK)error("Card unavailable");
     else {

       FATFS* fs=dir.obj.fs;
       uint64_t capacity=uint64_t(fs->n_fatent-2)*fs->csize;
#if FF_MAX_SS != FF_MIN_SS
       capacity*=fs->ssize;
#else
       capacity*=FF_MAX_SS;
#endif
       f_closedir(&dir);
       format("/sd  %lu MiB total",(unsigned long)(capacity>>20));
     }
   }
 } else if(is("echo")){
   char msg[MAXLINE+2]{};
   for(int i=1;i<argc;++i){if(i>1)strcat(msg," ");strcat(msg,words[i]);}
   if(!redirect)print(msg);
   else if(resolve(redirect,first))createFile(first,strcat(msg,"\n"));
 } else if(is("ls")&&argc<=3){
   bool detail=!strcmp(a,"-l");
   if(!detail && argc>2){error("ls [-l] [directory]");return;}
   const char *src=detail?b:a;
   if(resolve(*src?src:".",first))list(first,detail);
 } else if(is("cd")&&argc<=2){
   if(resolve(argc>1?a:"~",first)&&check(first,Existing,true))strcpy(cwd,first);
 } else if(is("grep")&&argc==3){
   filter=a;
   if(resolve(b,first))readFile(first);
 } else if((is("cat")||is("less"))&&argc==2){
   if(resolve(a,first)) {
     portENTER_CRITICAL(&mux);paging=is("less");pagelines=0;portEXIT_CRITICAL(&mux);
     readFile(first);
   }
 } else if(is("nano")){
   if(argc!=2)error("Usage: nano file");
   else if(resolve(a,first)){
     strcpy(console.get()->reader.path,first);
     editorStart=millis();flow=Flow::OpenEditor;
   }
 } else if(is("touch")&&argc==2){
   if(resolve(a,first))createFile(first,"");
 } else if(is("mkdir")&&argc==2){
   if(resolve(a,first)&&check(first,New)&&(!place(first,0)||pfs::mkdir(first)!=FR_OK))error("mkdir failed");
 } else if(is("cp")&&argc==3){
   if(resolve(a,first)&&resolve(b,second))createFile(second,"",first);
 } else if(is("mv")&&argc==3){
   if(resolve(a,first)&&resolve(b,second))moveFile(first,second,false);
 } else if(is("rm")&&argc==2){
   if(resolve(a,first))moveFile(first,second,true);
 } else error("Check command / type help");
}

void homeDirectory(){
 if(!online)return;
 char path[PATHLEN]="0:/Pocket";path[0]=BASE[0];
 for(int step=0;step<2;++step){
   if(step)strcpy(path,BASE);
   if(check(path,Existing,true,true))continue;
   FILINFO info{};
   if(pfs::info(path,&info)!=FR_NO_FILE||pfs::mkdir(path)!=FR_OK||!check(path,Existing,true,true)){
     error("Home unavailable");return;
   }
 }
 if(haveSD&&flashDisk&&flashDisk!='0'){
   char other[sizeof BASE];strcpy(other,BASE);other[0]='0';
   char dir[]="0:/Pocket";if(check(dir,Existing,true,true)||pfs::mkdir("0:/Pocket")==FR_OK)pfs::mkdir(other);
 }
 strcpy(cwd,BASE);
}

int waitingKey=-1;
uint32_t waitingAt=0;
constexpr int SaveForSleep=1024;
bool service() {
 int k=-1;
 portENTER_CRITICAL(&mux);
 if(paused.load()){
   if(!more&&!cancel){portEXIT_CRITICAL(&mux);return false;}
   paused=false;pagelines=0;startBusy();
 }
 if(waitingKey>=0)k=waitingKey;
 else if(nanoCount){
   k=nanoKeys[nanoHead];
   nanoHead=(nanoHead+1)%MaxKeys; --nanoCount;
 }else if(submitted)submitted=false;
 else if(flow==Flow::Idle&&!initializing){portEXIT_CRITICAL(&mux);return false;}
 portEXIT_CRITICAL(&mux);
 if(initializing){homeDirectory();initializing=false;}
 else if(k>=0){
   const bool mayExit=(nano->mode==Nano::Text&&!nano->changed&&(k==24||k==27))||
                      (nano->mode==Nano::Exit&&(k=='n'||k=='N'||k=='y'||k=='Y'||k==19));
   const bool needClip=nano->mode==Nano::Text&&nano->longCut&&(k==21||k==11);
   const bool restored=(!mayExit||console.ready())&&(!needClip||clipboard.ready());
   if(!restored){
     if(waitingKey<0){waitingAt=millis();waitingKey=k;}
     if(!native04::snapshot().unavailable&&millis()-waitingAt<2500u)return true;

     nano->say(needClip?"Clipboard unavailable":"Check SD. Editor kept");
   }else if(k==SaveForSleep)nano->save(nano->leaf());
   else if(!nano->key(k))nano.close();
   waitingKey=-1;
 }else if(flow==Flow::Idle){
   if(completing)complete();
   else execute();
 }
 if(flow==Flow::Read)stepRead();
 else if(flow==Flow::Copy)stepCopy();
 else if(flow==Flow::List||flow==Flow::Tab)stepList();
 else if(flow==Flow::OpenEditor){

   if(!cancel&&!nanoOpen(console.get()->reader.path)){
     if(millis()-editorStart<2000u)return true;
     error("Low memory");
   }
   flow=Flow::Idle;
 }
 if(flow!=Flow::Idle)return true;
 Snapshot next{};
 if(nano){
   nano->render(next);

   if(clipboard.exists())clipboard.park();
   console.park();
 }
 portENTER_CRITICAL(&mux);
 if(nano){
   next.revision=frame.revision+1;
   next.busy=nanoCount>0;
   frame=next;
 }else{
   nanoHead=nanoCount=0;
   if(cancel)push("^C",2);
   paging=false;
   filter=nullptr;
   refresh(false);
 }
 portEXIT_CRITICAL(&mux);
 return true;
}
void dispatch(void*){

 if(!service())return;
 portENTER_CRITICAL(&mux);
 bool again=frame.busy&&(!paused.load()||more||cancel);
 portEXIT_CRITICAL(&mux);
 if(again)submitWork();
}
void submitWork(){
#if POCKET_SHARED_IO
 storage04::jobs.post(storage04::Shell,dispatch);
#endif
}
}

void begin(bool sdReady){
 portENTER_CRITICAL(&mux);
 if(enabled){portEXIT_CRITICAL(&mux);return;}
 haveSD=sdReady;
#ifdef ARDUINO
 if(pocketfiles::ready()){flashDisk=pocketfiles::drive()[0];BASE[0]=flashDisk;cwd[0]=flashDisk;}
#endif
 online=sdReady||flashDisk;
 enabled=true;
 portEXIT_CRITICAL(&mux);
}
bool ready(){

 portENTER_CRITICAL(&mux);
 bool active=frame.busy&&!paused.load(), started=enabled, editor=frame.editor;
 portEXIT_CRITICAL(&mux);
 if(active)return true;
 if(!started)return false;
 if(editor)return nano.ready();
 const bool fresh=!console.exists();
 if(!console.ready())return false;
 if(fresh){
   portENTER_CRITICAL(&mux);
   push("Pocket shell   /   help",23);
   refresh(false);startBusy();initializing=true;
   portEXIT_CRITICAL(&mux);
   submitWork();
 }
 return true;
}
void park(){
 portENTER_CRITICAL(&mux);

 bool available=!frame.busy||(paused.load()&&!more&&!cancel);
 portEXIT_CRITICAL(&mux);
 if(!available)return;
 if(console.exists())console.park();
 if(nano)nano.park();
 if(clipboard.exists())clipboard.park();
}
bool emergencySave(){
 if(!editing()){

   portENTER_CRITICAL(&mux);
   bool running=frame.busy&&!paused.load();
   if(running)cancel=true;
   portEXIT_CRITICAL(&mux);
   return !running;
 }
 if(working()||!ready())return false;
 if(!nano||!nano->changed)return true;

 static bool tried=false;
 if(!tried){tried=true;key(SaveForSleep);}
 return false;
}

static void refreshPending(){
 if(frame.busy&&!frame.editor&&pendingOutput&&uint32_t(millis()-busySince)>=LoadingDelayMs)
   refresh(true);
}
bool working(){
 portENTER_CRITICAL(&mux);
 refreshPending();
 const bool value=frame.busy;
 portEXIT_CRITICAL(&mux);
 return value;
}
Snapshot snapshot(){
 portENTER_CRITICAL(&mux);
 refreshPending();
 Snapshot snap=frame;
 portEXIT_CRITICAL(&mux);
 return snap;
}

bool editing(){
 portENTER_CRITICAL(&mux);
 bool result=frame.editor;
 portEXIT_CRITICAL(&mux);
 return result;
}

void key(int k){
 if(k==16)k=PGUP;else if(k==14)k=PGDN;
 bool submit=false;
 portENTER_CRITICAL(&mux);
 if(!enabled){portEXIT_CRITICAL(&mux);return;}
 if(frame.editor){
   if(nanoCount<MaxKeys && k>=0){
     nanoKeys[(nanoHead+nanoCount++)%MaxKeys]=k;
     frame.busy=true;
     submit=true;
   }
   portEXIT_CRITICAL(&mux);
   if(submit)submitWork();
   return;
 }
 if(frame.busy) {
   if(k==3||(paging&&k=='q'))cancel=true;
   if(paging&&(k==' '||k==10||k==13))more=true;
   bool resume=paused.load()&&(more||cancel);
   portEXIT_CRITICAL(&mux);
   if(resume)submitWork();
   return;
 }
 if(k==PGUP||k==PGDN) {
   back+=(k==PGUP?H-1:1-H);
   if(back>count-H+1)back=count-H+1;
   if(back<0)back=0;
 } else {
   back=0;
   int len=strlen(edit);
   if(k==9||k==10||k==13){
     completing=k==9;
     if(!completing) {
       char prompt[W+MAXLINE+3];
       const char *leaf=strrchr(cwd,'/')+1;
       if(!*leaf)leaf=driveName(cwd);
       else if(!strcasecmp(cwd,BASE))leaf="~";
       int n=snprintf(prompt,sizeof prompt,"%.9s $ %s",leaf,edit);
       for(int i=0;i<n;i+=W)push(prompt+i,n-i);
       if(len && (!histories||strcmp(console.get()->history[histories-1],edit))) {
         if(histories==HISTORY) {
           memmove(console.get()->history,console.get()->history+1,sizeof(console.get()->history[0])*(HISTORY-1));--histories;
         }
         strcpy(console.get()->history[histories++],edit);
       }
       recall=histories;
       strcpy(command,edit);edit[0]=0;cursor=0;
     }
     cancel=false;submit=true;
   } else if(k==UP||k==DOWN){
     if(recall==histories)strcpy(draft,edit);
     if(k==UP&&recall>0)--recall;
     if(k==DOWN&&recall<histories)++recall;
     strcpy(edit,recall==histories?draft:console.get()->history[recall]);
     cursor=strlen(edit);
   } else if(k==LEFT&&cursor) --cursor;
   else if(k==RIGHT&&cursor<len) ++cursor;
   else if(k==HOMEKEY||k==1)cursor=0;
   else if(k==ENDKEY||k==5)cursor=len;
   else if(k==3||k==21){edit[0]=0;cursor=0;recall=histories;}
   else if((k==8||k==127)&&cursor){
     memmove(edit+cursor-1,edit+cursor,len-cursor+1); --cursor;
   } else if(k==DELKEY&&cursor<len){
     memmove(edit+cursor,edit+cursor+1,len-cursor);
   } else if(k>=32 && k<=126 && len<MAXLINE){
     memmove(edit+cursor+1,edit+cursor,len-cursor+1);edit[cursor++]=(char)k;
   }
 }
 submitted=submit;
 if(submit)startBusy();
 else refresh(false);
 portEXIT_CRITICAL(&mux);
 if(submit)submitWork();
}
}
