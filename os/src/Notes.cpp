#include "Notes.h"
#include "SharedJobs.h"
#include "Native.h"
#include "PShell.h"
#include "Storage.h"
#include "FilePolicy.h"
#if defined(ARDUINO) || defined(POCKET_DUAL_NOTES)
#include "Files.h"
#endif
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <strings.h>
#include <cerrno>
#include <atomic>
#include <algorithm>
#include <dirent.h>
#include <sys/stat.h>
#ifdef ARDUINO
#include <Arduino.h>
#include <ff.h>
#include "UserFiles.h"
#include <memory>
#include <new>
#else
#include <fcntl.h>
#include <unistd.h>
#endif
#ifndef POCKET_NOTE_ROOT
#define POCKET_NOTE_ROOT "/sd/Pocket/Data/Notes"
#endif
#ifndef POCKET_FLASH_NOTES
#define POCKET_FLASH_NOTES "/flash/Pocket/Data/Notes"
#endif
namespace notes {
namespace {
constexpr int Limit=2048, TextWidth=213, Rows=4, MaxNotes=64;
constexpr uint32_t QuietMs=2000;
enum View {Library,Editor,Replace,ExitEditor,Conflict,ConfirmDelete,ChooseType};

enum ListMode : uint8_t {Document,NameList,AddItem,EditItem,CheckItems,DeleteItem,ResetItems};
ListMode listMode=Document;
enum Direct : uint8_t {None,NewDocument,NewList};
Direct direct=None;
bool requestedList=false;
constexpr char Header[]="#PocketOS Checklist 1\n";
constexpr int HeaderLen=sizeof(Header)-1;
struct ListCursor {
    int16_t row=-1,first=0,tickRow=-1;
    uint32_t tickAt=0,savedAt=0;
    bool showSaved=false;
};
enum Job {Save, Browse, Load, SaveThenSwitch, SaveThenList, SaveAsNew, InspectDelete, Remove};
std::atomic<bool> pending{false};
Job activeJob=Browse;
View view=Library;
char notice[48]{},title[31]{},requested[31]{};
int len=0,caret=0,goal=-1,selected=0;

static_assert(Limit<INT16_MAX);
int16_t top=0,layoutCaret=-1,layoutStart=0;
bool dirty=false,libraryError=false,discard=false,waitingForCard=false;

char savedName[31]{};
uint32_t frameMs=0,editedAt=0;
bool opened=false,queued=false,saving=false,saveAgain=false,exitAfterSave=false;

bool titleFlash=false,requestedFlash=false,savedFlash=false;
bool flashReady(){
#if defined(ARDUINO) || defined(POCKET_DUAL_NOTES)
    return pocketfiles::ready();
#else
    return false;
#endif
}
bool newOnFlash(size_t bytes){
#if defined(ARDUINO) || defined(POCKET_DUAL_NOTES)
#if defined(ARDUINO)
    return flashReady()&&pfs::onFlash(bytes);
#else
    return flashReady()&&pocketfiles::room(bytes);
#endif
#else
    (void)bytes;return false;
#endif
}
void changedFlash(){
#if defined(ARDUINO) || defined(POCKET_DUAL_NOTES)
    pocketfiles::refresh();
#endif
}
bool canUse(bool flash){return flash?flashReady():storage::mounted();}
const char* vfsRoot(bool flash){return flash?POCKET_FLASH_NOTES:POCKET_NOTE_ROOT;}
struct Entry {char name[31];bool flash;};

int total=0,highest=0;

struct Preview {char name[31],text[101];bool flash;};
struct Book {
    char draft[Limit+1]{},original[Limit+1]{};
    Entry entries[MaxNotes]{};
    Preview previews[2]{};
    ListCursor list{};
};
struct Frozen {char bytes[Limit+1]{};bool checklist=false;};
native04::Block<Book> book{native04::Notes};
native04::Block<Frozen> transfer{native04::Notes};
bool emergencyTried=false;
uint8_t deferredAllocations=0;

void cache(const char* name,const char* data,bool flash){
    if(flash!=book.get()->previews[0].flash||strcmp(name,book.get()->previews[0].name))book.get()->previews[1]=book.get()->previews[0];
    strcpy(book.get()->previews[0].name,name);book.get()->previews[0].flash=flash;
    int i=0;
    for(;i<100&&data[i];++i){
        unsigned char ch=data[i];
        book.get()->previews[0].text[i]=(ch=='\n'||(ch>=32&&ch<=126))?char(ch):' ';
    }
    book.get()->previews[0].text[i]=0;
}
void readable(char (&path)[160],const char* leaf,bool flash);
#if POCKET_PRIVATE_FILES
const char* fatRoot(bool flash);
bool readPrivate(const char* path,char* text,unsigned limit,unsigned& got){
    std::unique_ptr<pfs::File> f(new(std::nothrow) pfs::File{});
    if(!f||pfs::open(f.get(),path,FA_READ)!=FR_OK)return false;
    bool ok=pfs::read(f.get(),text,limit,&got)==FR_OK;
    return pfs::close(f.get())==FR_OK&&ok;
}
#endif
void readLatest(){
    book.get()->previews[0]={};book.get()->previews[1]={};
    for(int i=std::min(2,total)-1;i>=0;--i){
        char path[160],line[101]{};
        readable(path,book.get()->entries[i].name,book.get()->entries[i].flash);
#if POCKET_PRIVATE_FILES
        unsigned n=0;
        if(readPrivate(path,line,100,n)&&n)cache(book.get()->entries[i].name,line,book.get()->entries[i].flash);
#else
        auto f=fopen(path,"rb");if(!f)continue;
        size_t n=fread(line,1,100,f);
        if(n&&!ferror(f))cache(book.get()->entries[i].name,line,book.get()->entries[i].flash);
        fclose(f);
#endif
    }
}
void tell(const char* s){snprintf(notice,sizeof notice,"%s",s);}
bool listName(const char* leaf){return leaf&&strlen(leaf)>=10&&leaf[5]=='_';}
bool listData(const char* data){
    if(strncmp(data,Header,HeaderLen))return false;

    data+=HeaderLen;
    while(auto e=strchr(data,'\n')){
        if(strncmp(e+1,"[ ] ",4)&&strncmp(e+1,"[x] ",4))return false;
        data=e+5;
    }
    return true;
}
void clearDraft(){
    listMode=Document;
    book.get()->list={};
    len=caret=top=0;goal=-1;layoutCaret=-1;
    book.get()->draft[0]=book.get()->original[0]=notice[0]=title[0]=0;
    titleFlash=false;dirty=queued=false;view=Editor;
}
void startDraft(){
    clearDraft();
    if(requestedList){
        listMode=NameList;
        strcpy(book.get()->draft,Header);
        caret=len=HeaderLen;
    }
}
bool validName(const char* name){return filepolicy::note(name);}

void remember(const char* name,bool flash){
    int id=0;for(int i=0;i<4;i++)id=id*10+name[i]-'0';
    highest=std::max(id,highest);
    int i=total;
    while(i&&strcmp(book.get()->entries[i-1].name,name)<0){
        if(i<MaxNotes)book.get()->entries[i]=book.get()->entries[i-1];
        --i;
    }
    if(i<MaxNotes){
        strcpy(book.get()->entries[i].name,name);book.get()->entries[i].flash=flash;
        if(total<MaxNotes)++total;
    }
}

bool missing(const char* leaf,bool flash){
#if POCKET_PRIVATE_FILES
    char path[160];snprintf(path,sizeof path,"%s/%s",fatRoot(flash),leaf);
    FILINFO info{};
    return pfs::info(path,&info)==FR_NO_FILE;
#else
    char path[160];snprintf(path,sizeof path,"%s/%s",vfsRoot(flash),leaf);
    struct stat attr{};
    return stat(path,&attr)!=0&&errno==ENOENT;
#endif
}
void readable(char (&path)[160],const char* leaf,bool flash){
#if POCKET_PRIVATE_FILES
    snprintf(path,sizeof path,"%s/%s%s",fatRoot(flash),leaf,missing(leaf,flash)?".PBK":"");
#else
    snprintf(path,sizeof path,"%s/%s%s",vfsRoot(flash),leaf,missing(leaf,flash)?".PBK":"");
#endif
}
bool scanVolume(bool flash){
#if POCKET_PRIVATE_FILES
    pfs::Directory d{};
    auto rc=pfs::scan(&d,fatRoot(flash));
    if(rc!=FR_OK)return rc==FR_NO_FILE||rc==FR_NO_PATH;
#else
    DIR* d=opendir(vfsRoot(flash));
    if(!d)return errno==ENOENT;
#endif
    bool ok=true;

    for(int n=0;;n++){
#if POCKET_PRIVATE_FILES
        FILINFO entry{};
        if(pfs::next(&d,&entry)!=FR_OK){ok=false;break;}
        if(!entry.fname[0])break;
        if(n>=512){ok=false;break;}
        if(entry.fattrib&(AM_DIR|AM_HID|AM_SYS|AM_RDO))continue;
        const char* name=entry.fname;
#else
        errno=0;auto item=readdir(d);
        if(!item){ok=errno==0;break;}
        if(n>=512){ok=false;break;}
        const char* name=item->d_name;
#endif
        if(validName(name))remember(name,flash);
        else{
            size_t bytes=strlen(name);
            if(bytes<14||bytes>=sizeof(Entry::name)+4||strcasecmp(name+bytes-4,".PBK"))continue;
            char leaf[31];memcpy(leaf,name,bytes-4);leaf[bytes-4]=0;
            if(validName(leaf)&&missing(leaf,flash))remember(leaf,flash);
        }
    }
#if POCKET_PRIVATE_FILES
    return pfs::finish(&d)==FR_OK&&ok;
#else
    return closedir(d)==0&&ok;
#endif
}
bool scan(){
    total=highest=0;
    return (!flashReady()||scanVolume(true))&&(!storage::mounted()||scanVolume(false));
}
void makeName(char (&out)[31],const char* text,bool checklist){
    char slug[22]{};
    if(checklist)text+=HeaderLen;
    int w=0;
    for(int i=0;text[i]&&w<21;i++){
        const char c=text[i];
        if(c=='\n'&&w)break;
        if((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9'))slug[w++]=c;
        else if(w&&slug[w-1]!='-')slug[w++]='-';
    }
    if(w&&slug[w-1]=='-')slug[--w]=0;
    if(checklist)snprintf(out,sizeof out,"%04u-_%.20s.txt",unsigned(highest+1)%10000u,w?slug:"Checklist");
    else snprintf(out,sizeof out,"%04u-%.21s.txt",unsigned(highest+1)%10000u,w?slug:"Note");
}

const char* fatRoot(bool flash){
#ifdef ARDUINO
    if(!flash||(!storage::mounted()&&!strcmp(pocketfiles::drive(),"0:")))return "0:/Pocket/Data/Notes";
    if(!strcmp(pocketfiles::drive(),"1:"))return "1:/Pocket/Data/Notes";
    return nullptr;
#else
    return vfsRoot(flash);
#endif
}
enum State {Absent,Regular,Protected};
State state(const char* path){
#ifdef ARDUINO
    FILINFO info{};
    auto rc=pfs::info(path,&info);
    if(rc==FR_NO_FILE)return Absent;
    if(rc!=FR_OK||(info.fattrib&(AM_DIR|AM_HID|AM_SYS|AM_RDO))||
            strcasecmp(info.fname,strrchr(path,'/')+1))return Protected;
#else
    struct stat attr{};
    if(lstat(path,&attr))return errno==ENOENT?Absent:Protected;
    if(!S_ISREG(attr.st_mode)||!(attr.st_mode&S_IWUSR))return Protected;
#endif
    return Regular;
}
bool prepare(const char* root,bool create=true){
    if(!root)return false;
#ifdef ARDUINO
    FILINFO info{};
    char pocket[]="0:/Pocket",data[]="0:/Pocket/Data";
    pocket[0]=data[0]=root[0];
    const char* dirs[]={pocket,data,root};
    for(auto path:dirs){
        FRESULT rc=pfs::info(path,&info);
        if(rc==FR_NO_FILE&&create){
            if(pfs::mkdir(path)!=FR_OK)return false;
            rc=pfs::info(path,&info);
        }
        if(rc!=FR_OK || !(info.fattrib&AM_DIR) || (info.fattrib&(AM_HID|AM_SYS|AM_RDO))
                || strcasecmp(info.fname,strrchr(path,'/')+1))return false;
    }
    return true;
#else
    if(create&&mkdir(root,0700)!=0&&errno!=EEXIST)return false;
    struct stat attr{};
    return lstat(root,&attr)==0&&S_ISDIR(attr.st_mode);
#endif
}

__attribute__((noinline)) bool matches(const char* path,const char* text){
    char bytes[128];
    const int size=strlen(text);
    bool ok=true;
#ifdef ARDUINO
    std::unique_ptr<pfs::File> handle(new(std::nothrow) pfs::File{});
    if(!handle)return false;
    auto& file=*handle;
    if(pfs::open(&file,path,FA_READ)!=FR_OK)return false;
#if POCKET_PRIVATE_FILES
    ok=pfs::size(&file)==unsigned(size);
#else
    ok=f_size(&file)==unsigned(size);
#endif
    for(int off=0;ok&&off<size;off+=sizeof bytes){
        UINT n=std::min<int>(sizeof bytes,size-off),got=0;
        ok=pfs::read(&file,bytes,n,&got)==FR_OK&&got==n&&!memcmp(text+off,bytes,n);
    }
    return pfs::close(&file)==FR_OK&&ok;
#else
    auto file=fopen(path,"rb");if(!file)return false;
    for(int off=0;ok&&off<size;off+=sizeof bytes){
        size_t n=std::min<int>(sizeof bytes,size-off);
        ok=fread(bytes,1,n,file)==n&&!memcmp(text+off,bytes,n);
    }
    ok=ok&&fgetc(file)==EOF&&!ferror(file);
    return fclose(file)==0&&ok;
#endif
}
bool erase(const char* path){
#ifdef ARDUINO
    return pfs::remove(path)==FR_OK;
#else
    return unlink(path)==0;
#endif
}
bool move(const char* src,const char* dst){
#ifdef ARDUINO
    return pfs::move(src,dst)==FR_OK;
#else
    return link(src,dst)==0&&unlink(src)==0;
#endif
}
__attribute__((noinline)) bool stage(char (&temp)[160],const char* text,const char* root){
    const int size=strlen(text);
#ifdef ARDUINO
    snprintf(temp,sizeof temp,"%s/N%07x.TMP",root,unsigned(esp_random()&0xfffffffU));
    std::unique_ptr<pfs::File> handle(new(std::nothrow) pfs::File{});
    if(!handle)return false;
    auto& file=*handle;
    if(pfs::open(&file,temp,FA_CREATE_NEW|FA_WRITE)!=FR_OK)return false;
    UINT put=0;
    bool ok=pfs::write(&file,text,size,&put)==FR_OK&&put==unsigned(size)&&pfs::sync(&file)==FR_OK;
    if(pfs::close(&file)!=FR_OK)ok=false;
#else
    snprintf(temp,sizeof temp,"%s/NXXXXXX.TMP",root);
    int file=mkstemps(temp,4);if(file<0)return false;
    bool ok=write(file,text,size)==size&&fsync(file)==0;
    if(close(file))ok=false;
#endif
    if(!ok)erase(temp);
    return ok;
}
enum SaveResult {Saved,Changed,Failed,KeptBackup,Full,InvalidDirectory,NeedsCard};
SaveResult outcome=Failed;
SaveResult publish(const char* leaf,bool update,const char* text=book.get()->draft,bool flash=false){
    if(!canUse(flash))return NeedsCard;
    const char* root=fatRoot(flash);
    if(!validName(leaf)||!prepare(root))return Failed;
    char dest[160],backup[160],temp[160];
    snprintf(dest,sizeof dest,"%s/%s",root,leaf);
    snprintf(backup,sizeof backup,"%s/%s.PBK",root,leaf);
    State main=state(dest),old=state(backup);
    bool recovered=update&&main==Absent&&old==Regular;
    const char* src=recovered?backup:dest;
    if(update){
        if((!recovered&&main!=Regular)||!matches(src,book.get()->original))return Changed;
        if(!recovered&&old!=Absent)return KeptBackup;
    }else if(main!=Absent||old!=Absent)return Failed;
    if(!stage(temp,text,root))return Failed;
    if(!matches(temp,text)){erase(temp);return Failed;}

    if(update){
        if(state(src)!=Regular||!matches(src,book.get()->original)){erase(temp);return Changed;}
        if(!recovered&&!move(dest,backup)){erase(temp);return Failed;}
    }
    if(!move(temp,dest)){
        if(update&&!recovered)move(backup,dest);
        erase(temp);
        return Failed;
    }
    if(update)erase(backup);
    if(flash)changedFlash();
    return Saved;
}
bool readText(char (&incoming)[Limit+1]){
    char path[160];
    readable(path,requested,requestedFlash);
#if POCKET_PRIVATE_FILES
    unsigned got=0;
    if(!readPrivate(path,incoming,sizeof incoming,got)){tell("Cannot open. Draft kept.");return false;}
    int n=int(got);
    bool ok=n<=Limit;
#else
    auto f=fopen(path,"rb");if(!f){tell("Cannot open. Draft kept.");return false;}
    int n=int(fread(incoming,1,sizeof incoming,f));
    bool ok=n<=Limit&&!ferror(f);
    if(fclose(f)!=0)ok=false;
#endif
    for(int i=0;ok&&i<n;i++){
        unsigned char b=incoming[i];
        if((b<32||b>126)&&b!='\n')ok=false;
    }
    if(!ok){tell("Unsupported file. Draft kept.");return false;}
    incoming[n]=0;
    return true;
}
__attribute__((noinline)) void loadNote(){
    char incoming[Limit+1];
    if(!readText(incoming))return;
    clearDraft();strcpy(book.get()->draft,incoming);len=strlen(book.get()->draft);
    if(listName(requested)&&listData(incoming)){
        listMode=CheckItems;
        book.get()->list.row=strchr(incoming+HeaderLen,'\n')?0:-1;
    }
    titleFlash=requestedFlash;strcpy(title,requested);strcpy(book.get()->original,book.get()->draft);cache(title,book.get()->draft,titleFlash);
}
void openRequested(){

    view=Library;
    selected=dirty?1:0;
    if(!requested[0])startDraft();
    else loadNote();
}
void removeNote(bool confirm){

    view=Library;discard=false;
    const char* root=fatRoot(requestedFlash);
    if(!canUse(requestedFlash)||!validName(requested)||!prepare(root,false)){tell("Check Notes folder");return;}
    char path[160],backup[160];
    snprintf(path,sizeof path,"%s/%s",root,requested);
    snprintf(backup,sizeof backup,"%s/%s.PBK",root,requested);
    if(state(backup)!=Absent){tell("Check the .PBK file first");return;}
    if(state(path)!=Regular){tell("Cannot delete this note");return;}
    if(!confirm){
        if(readText(transfer.get()->bytes))view=ConfirmDelete;
        return;
    }
    if(!matches(path,transfer.get()->bytes)){tell("Note changed. R to refresh");return;}
    if(!erase(path)){tell("Could not delete note");return;}
    if(requestedFlash)changedFlash();
    if(requestedFlash==titleFlash&&!strcasecmp(requested,title)){clearDraft();view=Library;}
    libraryError=!scan();
    if(libraryError)total=0;
    else readLatest();
    selected=std::min(selected,total+int(dirty));
    tell(libraryError?"Deleted. R to refresh":"Note deleted");
}
SaveResult saveBytes(char (&leaf)[31],bool update,const char* text,bool checklist){

    if(!update||libraryError)libraryError=!scan();
    if(libraryError)return InvalidDirectory;
    if(!update&&highest>=9999)return Full;
    if(update)strcpy(leaf,title);else makeName(leaf,text,checklist);
    savedFlash=update?titleFlash:newOnFlash(strlen(text));
    return publish(leaf,update,text,savedFlash);
}
void commit(Job job,bool update,const char* text,SaveResult result){
    switch(result){
    case NeedsCard:tell("Insert SD. Draft kept.");return;
    case InvalidDirectory:total=0;selected=dirty?1:0;tell("Check Notes folder");return;
    case Full:tell("Archive notes on PC first");return;
    case Changed:discard=queued=false;dirty=true;view=Conflict;return;
    case KeptBackup:tell("Move the old .PBK file first");return;
    case Failed:tell("Save failed. Draft kept.");return;
    case Saved:break;
    }
    const char* leaf=savedName;
    titleFlash=savedFlash;
    if(!update)remember(leaf,titleFlash);
    cache(leaf,text,titleFlash);
    strcpy(title,leaf);strcpy(book.get()->original,text);dirty=strcmp(book.get()->draft,book.get()->original)!=0;
    if(!dirty)queued=false;
    if(job==SaveThenSwitch){openRequested();return;}
    view=job==SaveThenList?Library:Editor;
    selected=0;
    for(int i=0;i<total;i++)if(titleFlash==book.get()->entries[i].flash&&!strcmp(title,book.get()->entries[i].name)){selected=i+1;break;}
    if(!dirty&&listMode==Document)snprintf(notice,sizeof notice,"Saved  /  Note %.4s",title);
    if(!dirty&&job==Save&&listMode!=Document){
        auto& list=book.get()->list;
        list.showSaved=true;list.savedAt=frameMs;
    }
}
void work(Job job){
    if(job==Load){openRequested();return;}
    if(job==InspectDelete||job==Remove){removeNote(job==Remove);return;}
    if(job==Browse){
        libraryError=!scan();
        if(libraryError){total=0;selected=dirty?1:0;tell("Check Notes folder");return;}
        readLatest();selected=(dirty||total)?1:0;return;
    }
    const bool update=title[0]&&job!=SaveAsNew;
    if(job==Save){

        outcome=saveBytes(savedName,update,transfer.get()->bytes,transfer.get()->checklist);
        return;
    }
    commit(job,update,book.get()->draft,saveBytes(savedName,update,book.get()->draft,listMode!=Document));
}
void finishSave(){
    saving=false;
    commit(Save,title[0],transfer.get()->bytes,outcome);
    if(outcome==Saved&&dirty&&saveAgain){queued=true;editedAt=frameMs-QuietMs;}
    if(view==Editor&&exitAfterSave){
        if(dirty){discard=false;view=ExitEditor;}
        else view=Library;
    }
    saveAgain=exitAfterSave=false;
#if POCKET_SHARED_IO
    transfer.reset();
#endif
}
void begin(Job job){
    if(!storage::ready()||(!flashReady()&&!storage::mounted())){
        if(job==InspectDelete||job==Remove)tell("No storage. Nothing deleted.");
        else if(job!=Browse)tell("Draft kept in RAM.");
        return;
    }
#if !POCKET_SHARED_IO
    if(PShell::working()){
        if(job==Browse)libraryError=true;
        tell("Terminal busy. R = Refresh");return;
    }
#endif
    if(job==Save||job==SaveThenSwitch||job==SaveThenList||job==SaveAsNew){
        queued=false;
        if((!len||(listMode!=Document&&len==HeaderLen))&&!title[0]){tell("Type something first");return;}
        if(!dirty){tell("Already saved");return;}
    }
    if((job==Save||job==InspectDelete||job==Remove)&&!transfer.ready()){

        if(job==Save&&view==Editor&&dirty&&deferredAllocations<10){
            ++deferredAllocations;
            queued=true;editedAt=frameMs-(QuietMs-175);
            emergencyTried=false;
            return;
        }
        tell(job==Save?"Draft kept. Try again.":"Nothing deleted. Try again.");
        return;
    }
    deferredAllocations=0;
    if(job==Save){
        strcpy(transfer.get()->bytes,book.get()->draft);
        transfer.get()->checklist=listMode!=Document;
        saving=true;
    }
    waitingForCard=false;
    activeJob=job;pending=true;
#if POCKET_SHARED_IO
    if(!storage04::jobs.post(storage04::Note,[](void*){
        work(activeJob);
        pending=false;
    })){
        if(job==Browse)libraryError=true;
        tell("Low memory. Draft kept.");pending=saving=false;
    }
#else
    work(job);pending=false;if(job==Save)finishSave();
#endif
}
void request(const char* leaf,bool flash=false,bool checklist=false){
    requestedList=checklist;

    strcpy(requested,leaf);requestedFlash=flash;
    if(dirty){discard=false;view=Replace;}
    else if(!leaf[0])startDraft();
    else begin(Load);
}
void returnToLibrary(){
    view=Library;
    selected=dirty?1:0;
    if(!dirty&&title[0])
        for(int i=0;i<total;i++)if(titleFlash==book.get()->entries[i].flash&&!strcmp(title,book.get()->entries[i].name)){selected=i+1;break;}
}
void labelFor(char (&out)[31],const char* name){
    strcpy(out,name+5+int(listName(name)));out[strlen(out)-4]=0;
    for(char* p=out;*p;p++)if(*p=='-')*p=' ';
}
void shorten(char (&out)[31],ui::Face f,int width){
    ui::ellipsize(out,out,f,width);
}

struct Row {int start,end,next;};
static uint8_t advance[128]{};
static int8_t cachedFace=-1;
void metrics(bool round){
    ui::Face face=round?ui::Round:ui::Body;
    if(face==cachedFace)return;
    for(int i=32;i<127;i++){
        char text[]={char(i),0};
        advance[i]=std::max(1,ui::width(text,face));
    }
    cachedFace=face;goal=-1;layoutCaret=-1;
}
int pixels(int from,int to){
    int width=0;
    for(int i=from;i<to;i++)width+=advance[unsigned(book.get()->draft[i])];
    return width;
}
Row line(int start){
    if(cachedFace<0)metrics(false);
    int end=start,used=0,word=0;
    while(end<len&&book.get()->draft[end]!='\n'){
        int w=advance[unsigned(book.get()->draft[end])];
        if(used+w>TextWidth){
            if(word>start)end=word;
            return {start,end,end};
        }
        used+=w;
        if(book.get()->draft[end++]==' ')word=end;
    }
    return {start,end,end+1};
}

int locate(bool scroll=false,int* above=nullptr){
    if(scroll&&layoutCaret==caret)return layoutStart;
    uint16_t recent[Rows];
    int at=0,count=0;
    for(;;){
        recent[count%Rows]=at;
        int next=line(at).next;
        if(next>caret)break;
        ++count;at=next;
    }
    if(above&&count)*above=recent[(count-1)%Rows];
    if(scroll){
        int i=std::max(0,count+1-Rows);
        if(top<=at)while(i<count&&recent[i%Rows]<top)++i;
        top=recent[i%Rows];
        layoutCaret=caret;layoutStart=at;
    }
    return at;
}
void vertical(bool down){
    int prev=0,start=locate(false,&prev);
    if(goal<0)goal=pixels(start,caret);
    Row row=line(start);
    if(down){
        if(row.next>len)return;
        row=line(row.next);
    }else{
        if(!start)return;
        row=line(prev);
    }
    int x=0;
    caret=row.start;
    while(caret<row.end&&caret+1<row.next){
        const int w=advance[unsigned(book.get()->draft[caret])];
        if(x+w/2>goal)break;
        x+=w;++caret;
    }
}
void markEdited(){
    layoutCaret=-1;
    dirty=!(listMode!=Document&&len==HeaderLen&&!title[0])&&strcmp(book.get()->draft,book.get()->original)!=0;
    queued=dirty||saving;editedAt=frameMs;deferredAllocations=0;
}

struct Span {int begin,end;};
int listCount(int* checked=nullptr){
    int n=0,done=0;
    const char* p=book.get()->draft+HeaderLen;
    while(auto e=strchr(p,'\n')){
        ++n;
        done+=e[2]=='x';
        p=e+5;
    }
    if(checked)*checked=done;
    return n;
}
Span field(int row){
    const char* text=book.get()->draft;
    const char* p=text+HeaderLen;
    while(row-->=0){
        const char* next=strchr(p,'\n');
        if(!next)return {len,len};
        p=next+5;
    }
    return {int(p-text),int(p-text+strcspn(p,"\n"))};
}
void listBack(){
    auto& s=book.get()->list;
    discard=false;
    listMode=CheckItems;
    const int count=listCount();
    s.row=std::min<int>(s.row,count-1);
    caret=0;
}
void addItem(){
    auto& s=book.get()->list;
    s.tickRow=-1;
    s.row=listCount();
    caret=len;
    listMode=AddItem;
}
void listKey(int k){
    using namespace PShell;
    auto& s=book.get()->list;
    s.showSaved=false;
    char* text=book.get()->draft;
    const int count=listCount();
    const Span focus=field(s.row);
    if(listMode==ResetItems||listMode==DeleteItem){
        if(k==LEFT||k==RIGHT)discard=k==RIGHT;
        if(k!=13)return;
        if(discard){
            if(listMode==ResetItems){
                for(int i=HeaderLen;i<len;i++)if(text[i]=='\n')text[i+2]=' ';
            }else{
                memmove(text+focus.begin-5,text+focus.end,len-focus.end+1);
                len-=focus.end-focus.begin+5;
            }
            markEdited();
            s.tickRow=-1;
        }
        listBack();
        return;
    }
    if(listMode==CheckItems){
        if(k==UP){if(s.row>=0)--s.row;return;}
        if(k==DOWN){if(s.row<count-1)++s.row;return;}
        if(k=='n'||k=='N'||(!count&&k==13)){addItem();return;}
        if(k=='e'||k=='E'||(s.row<0&&k==13)){
            listMode=s.row<0?NameList:EditItem;
            caret=focus.end;
            return;
        }
        if((k=='r'||k=='R')&&count){
            int done=0;listCount(&done);
            if(done){listMode=ResetItems;discard=false;}
            return;
        }
        if(s.row<0)return;
        if(k==8||k==DELKEY){listMode=DeleteItem;discard=false;return;}
        if(k==13||k==' '||k=='a'||k=='A'){
            char& mark=text[focus.begin-3];
            mark=mark=='x'?' ':'x';
            s.tickAt=frameMs;s.tickRow=s.row;
            markEdited();
        }
        return;
    }
    const bool fresh=listMode==AddItem&&s.row==count;
    if(k==13){
        if(listMode==NameList&&!count){
            if(len==HeaderLen){tell("Name your checklist");return;}
            addItem();
        }else if(listMode==AddItem&&!fresh)addItem();
        else listBack();
        return;
    }
    if(k==LEFT){if(caret>focus.begin)--caret;return;}
    if(k==RIGHT){if(caret<focus.end)++caret;return;}
    if(k==1){caret=focus.begin;return;}
    if(k==5){caret=focus.end;return;}
    if(k==8||k==DELKEY){
        if(k==8){if(caret<=focus.begin)return;--caret;}
        if(caret>=focus.end)return;
        memmove(text+caret,text+caret+1,len-caret);
        --len;

        if(listMode==AddItem&&focus.end-focus.begin==1){
            len-=5;caret=len;text[len]=0;
        }
    }else if(k>=32&&k<127){
        if(len+(fresh?6:1)>Limit){tell("Checklist full");return;}
        if(fresh){
            memcpy(text+len,"\n[ ] ",5);
            len+=5;caret=len;text[len]=0;
        }
        memmove(text+caret+1,text+caret,len-caret+1);
        text[caret++]=char(k);
        ++len;
    }else return;
    markEdited();
}
void checkmark(ui::Scene& c,int x,int y,int step,ui::Color bg){
    using namespace ui;
    auto ink=mix(c.muted,c.accent,step);
    c.box(x,y-6,13,13,ink,4);
    if(step<15)c.box(x+1,y-5,11,11,mix(bg,c.accent,step),3);
    if(!step)return;
    const auto tick=mix(bg,c.focus,step);
    int a=std::min(3,(step+1)/2),b=std::max(0,(step-5)*5/10);
    for(int j=0;j<2;j++){
        c.line(x+2,y-1+j,x+2+a,y-1+a+j,tick);
        if(b)c.line(x+5,y+2+j,x+5+b,y+2-b+j,tick);
    }
}
void drawChoice(ui::Scene& c){
    using namespace ui;
    c.text(120,35,"New note",Bold,c.fg,220,1);
    for(int i=0;i<2;i++){
        int x=10+113*i;
        bool pick=int(requestedList)==i;
        auto ink=pick?c.accent:c.muted;
        auto card=pick?mix(c.bg,c.accent,2):c.plate;
        c.surface(x,50,107,60,10,card,mix(card,c.bg,3),pick?ink:card);
        if(i){
            checkmark(c,x+34,66,15,card);
            c.box(x+51,63,22,2,ink,1);c.box(x+51,68,16,2,ink,1);
        }else{
            for(int j=0;j<3;j++)c.box(x+39,60+5*j,j==2?19:29,2,ink,1);
        }
        c.text(x+53,91,i?"Checklist":"Document",Body,pick?ink:c.fg,99,1);
    }
    c.hint("< > = Choose    A/Enter = Select");
}
void listText(ui::Scene& c,Span part,int x,int y,int room,bool edit,bool heading,
              ui::Color ink,const char* placeholder,uint32_t now,bool center=false){
    using namespace ui;
    int from=part.begin;
    Face face=heading&&!edit?(c.round?RoundBold:Bold):(c.round?Round:Body);
    if(edit){
        int dx=0;
        from=caret;
        while(from>part.begin&&dx+advance[unsigned(book.get()->draft[from-1])]<=room-4)
            dx+=advance[unsigned(book.get()->draft[--from])];
        if(now%900<630)c.box(x+dx-1,y-7,2,14,c.accent,1);
    }
    if(part.begin==part.end){c.text(x+(edit?5:0),y,placeholder,Body,c.muted,room-5,center);return;}
    char buf[64];
    const int cap=std::min(63,part.end-from);
    memcpy(buf,book.get()->draft+from,cap);
    buf[cap]=0;
    if(!edit)ellipsize(buf,buf,face,room);
    c.text(x,y,buf,face,ink,room,center);
}
void drawChecklist(ui::Scene& c,uint32_t now,bool smooth){
    using namespace ui;
    metrics(c.round);
    auto& s=book.get()->list;
    int done=0,count=listCount(&done);
    const bool adding=listMode==AddItem,typing=listMode==EditItem||adding;
    const bool newRow=adding&&s.row==count;
    const int rows=count+int(newRow);
    if(listMode==DeleteItem||listMode==ResetItems){
        const bool remove=listMode==DeleteItem;
        c.text(120,43,remove?"Delete item?":"Uncheck all items?",Bold,c.fg,220,1);
        listText(c,field(remove?s.row:-1),120,64,210,false,false,c.muted,"Checklist",now,true);
        auto alert=remove?rgb(c.focus==rgb(0xffffff)?0xb33329:0xff8d80):c.accent;
        c.box(12,77,104,29,discard?c.plate:c.accent,8);
        c.box(123,77,104,29,discard?alert:c.plate,8);
        c.text(64,91,"Cancel",Nav,discard?c.fg:c.focus,100,1);
        c.text(175,91,remove?"Delete":"Reset",Nav,discard?c.focus:c.fg,100,1);
        c.hint("< > = Choose    A/Enter = Confirm");return;
    }
    if(s.row<0)c.box(6,25,228,21,mix(c.bg,c.accent,3),7);
    char ratio[20];snprintf(ratio,sizeof ratio,"%d / %d",done,count);
    int right=229-width(ratio,Mini);
    if(dirty||saving)c.dot(right-8,35,2,c.accent);
    else if(s.showSaved&&now-s.savedAt<750)checkmark(c,right-19,35,15,c.bg);
    else s.showSaved=false;
    listText(c,field(-1),11,35,right-36,listMode==NameList,true,
        s.row<0?c.accent:c.fg,"Checklist name",now);
    c.text(229,35,ratio,Mini,done==count&&count?c.accent:c.muted,68,2);
    const int age=int(std::min(160u,now-s.tickAt));
    const int progress=smooth?15-(160-age)*(160-age)*15/25600:15;
    int scaled=15*done;
    if(s.tickRow>=0&&s.tickRow<count&&progress<15)
        scaled+=(book.get()->draft[field(s.tickRow).begin-3]=='x'?-1:1)*(15-progress);
    c.box(10,47,220,2,c.plate,1);
    if(scaled>0&&count)c.box(10,47,std::max(2,220*scaled/(15*count)),2,c.accent,1);
    s.first=std::clamp<int>(s.first,std::max(0,s.row-2),std::max<int>(0,s.row));
    s.first=std::min<int>(s.first,std::max(0,rows-3));
    for(int j=s.first;j<std::min<int>(rows,s.first+3);j++){
        bool pick=s.row==j;
        int y=60+21*(j-s.first);
        auto span=field(j);
        const bool checked=j<count&&book.get()->draft[span.begin-3]=='x';
        int t=j==s.tickRow?progress:15;
        if(!checked)t=15-t;
        Color fill=pick?mix(c.bg,c.accent,3):c.bg;
        if(pick)c.box(6,y-10,225,20,fill,7);
        if(j==count){
            c.box(11,y-1,12,2,c.accent,1);c.box(16,y-6,2,12,c.accent,1);
        }else checkmark(c,11,y,t,fill);
        listText(c,span,31,y,194,typing&&pick,false,mix(c.fg,c.muted,t),
                 j==count?"New item":"Empty item",now);
    }
    if(rows>3)c.box(234,52+48*s.first/(rows-3),2,10,c.muted,1);
    if(!rows)c.text(120,79,listMode==NameList?"Enter a name to start":"Add your first item",
                       Body,c.muted,215,1);
    if(saving)c.hint("Saving...");
    else if(notice[0])c.hint(notice);
    else if(listMode==NameList)c.hint(count?"Enter = Done    Ctrl+S = Save":"Enter = Add item    Esc = Back");
    else if(typing)c.hint(adding?"Enter = Next    Esc = Done":"Enter = Done    Ctrl+S = Save");
    else if(s.row<0)c.hint(done?"E = Rename    R = Reset    N = Add":"E = Rename    N = Add");
    else c.hint("A/Enter = Toggle    E = Edit    N = Add");
}

void drawEditor(ui::Scene& c,uint32_t now){
    using namespace ui;
    metrics(c.round);
    const int start=locate(true);
    char buf[TextWidth+1],label[31]{};
    if(title[0])snprintf(label,sizeof label,"Note %.4s",title);
    if(dirty||saving)c.dot(13,37,3,c.accent);
    c.text((dirty||saving)?22:11,38,title[0]?label:"New note",Nav,c.accent,137);
    snprintf(buf,sizeof buf,"%d / %d",len,Limit);
    c.text(229,38,buf,Mini,c.muted,68,2);
    if(len)c.box(165,47,64,2,c.plate,1);
    if(len)c.box(165,47,std::max(2,64*len/Limit),2,c.accent,1);
    int at=top;
    for(int i=0;at<=len&&i<Rows;i++){
        Row r=line(at);int y=57+16*i;
        memcpy(buf,book.get()->draft+at,r.end-at);buf[r.end-at]=0;
        c.text(12,y,buf,Body,c.fg,TextWidth);
        if(!len)c.text(19,y,"Start typing...",Body,c.muted);
        if(at==start&&now%900<630)c.box(11+pixels(start,caret),y-7,2,15,c.accent,1);
        at=r.next;
    }
    if(top||at<=len)c.box(233,52+48*top/std::max(len,1),2,10,c.muted,1);
    if(saving){
        c.text(120,124,"Saving...",Mini,c.accent,228,1);
    }else if(notice[0]){
        c.text(120,124,notice,Mini,c.accent,228,1);
    }else{
        bool done=title[0]&&!dirty;
        if(done)c.hint("Arrows = Move    Esc = Back");
        else c.hint("Ctrl+S = Save    Arrows = Move    Esc = Back");
    }
}

struct Focus{
    int pick=-1,old=-1,dir=0,offset=0;
    uint32_t when=0;
    void reset(){pick=old=-1;offset=dir=0;}
    void move(int n,int count,uint32_t now,bool smooth){
        if(!smooth||pick<0||pick>=count){reset();pick=n;return;}
        if(pick!=n){
            old=pick;pick=n;when=now;
            dir=pick>old?1:-1;
            if(count>2&&std::abs(pick-old)==count-1)dir=-dir;
        }
        int rem=170-int(std::min(170u,now-when));
        offset=dir*(204*rem*rem*rem/4913000);
        if(!offset)old=-1;
    }
} focus;
void readLine(char (&out)[31],const char*& data){
    data+=strspn(data," \n");
    size_t n=strcspn(data,"\n");
    size_t take=std::min<size_t>(n,30);
    memcpy(out,data,take);out[take]=0;
    data+=n<=30?n:take;
}
void sheet(ui::Scene& c,int which,int x){
    using namespace ui;
    const Color ink=c.accent;
    bool fresh=which==0,isDraft=dirty&&which==1;
    auto fill=mix(c.bg,ink,4);
    c.surface(x,34,196,76,11,fill,mix(c.bg,ink,1),mix(c.bg,ink,9));
    if(fresh){
        c.icon(x+15,54,4,36);
        char count[32]{};
        if(waitingForCard)strcpy(count,"Checking...");
        else if(!flashReady()&&!storage::mounted())strcpy(count,"Offline draft");
        else if(libraryError)strcpy(count,"R = Refresh");
        else if(!total)strcpy(count,"No saved notes");
        else snprintf(count,sizeof count,"%d saved",total);
        c.text(x+68,60,"New note",Hero,c.fg,118);
        c.text(x+69,85,count,Nav,ink,118);
        return;
    }
    const int index=which-int(dirty)-1;
    const char* name=isDraft?"":book.get()->entries[index].name;
    const char* data=isDraft?book.get()->draft:"";
    if(!isDraft)for(const auto& p:book.get()->previews)if(p.flash==book.get()->entries[index].flash&&!strcmp(p.name,name)){data=p.text;break;}
    char head[31]{},body[31]{},meta[24]{},slot[24]{};
    const bool list=isDraft?listMode!=Document:listName(name);
    if(list&&!strncmp(data,Header,HeaderLen)){
        data+=HeaderLen;
        auto n=strcspn(data,"\n");
        memcpy(head,data,std::min<size_t>(n,30));
        data+=n;
        if(*data&&strlen(data)>=5){data+=5;readLine(body,data);}
        if(!head[0])strcpy(head,"Checklist");
        if(!body[0])strcpy(body,"Checklist");
    }else{readLine(head,data);readLine(body,data);}
    if(isDraft){
        strcpy(meta,"DRAFT");snprintf(slot,sizeof slot,"%d / 2048",len);
        if(!head[0])strcpy(head,"Untitled");
        if(!body[0])strcpy(body,"Unsaved changes");
    }else{
        bool duplicate=false;
        for(int i=0;i<total;i++)if(i!=index&&!strcasecmp(book.get()->entries[i].name,name)){duplicate=true;break;}
        snprintf(meta,sizeof meta,"%s   %.4s",duplicate?(book.get()->entries[index].flash?"Internal":"microSD"):list?"LIST":"NOTE",name);
        snprintf(slot,sizeof slot,"%d  /  %d",index+1,total);
        if(!head[0])labelFor(head,name);
        if(!body[0])snprintf(body,sizeof body,"%.30s",list?"Checklist":name);
    }

    c.box(x+13,34,11,17,ink);
    for(int i=0;i<5;i++){
        c.line(x+13+i,51,x+13+i,55-i,ink);
        c.line(x+23-i,51,x+23-i,55-i,ink);
    }
    c.text(x+32,48,meta,Mini,ink,97);
    c.text(x+183,48,slot,Mini,c.muted,74,2);
    shorten(head,c.round?RoundBold:Bold,170);
    c.text(x+13,71,head,Bold,c.fg,170);
    shorten(body,Mini,170);
    c.text(x+13,93,body,Mini,c.muted,170);
}
void drawLibrary(ui::Scene& c,uint32_t now,bool smooth){
    using namespace ui;
    int count=total+int(dirty)+1,pick=std::clamp(selected,0,count-1);
    focus.move(pick,count,now,smooth);
    if(count>1){
        for(int i=0;i<2;i++){
            const int x=i?185:7;
            c.surface(x,42,48,60,10,c.plate,mix(c.bg,c.accent,2),mix(c.bg,c.accent,4));
        }
    }
    if(focus.old>=0&&focus.old<count)sheet(c,focus.old,22+focus.offset-204*focus.dir);
    sheet(c,pick,22+focus.offset);
    if(count>1){
        for(int side:{-1,1}){
            int x=120+106*side;
            c.line(x,72,x-4*side,68,c.fg);c.line(x,72,x-4*side,76,c.fg);
        }
    }
    c.hint(notice[0]?notice:count==1?"A / Enter = Select":"< > = Browse       A / Enter = Select");
}

}
bool busy(){return saving||pending.load();}
bool ready(){

    if(!book.ready())return false;
    return !transfer.exists()||transfer.ready();
}
void park(){

    if(!book.exists()||busy()||direct!=None||(queued&&dirty&&view==Editor))return;
    if(transfer.exists()){
        if(view==ConfirmDelete)transfer.park();
        else transfer.reset();
    }
    book.park();
}
bool emergencySave(){
    if(pending.load())return false;
    if(saving)finishSave();
    if(!dirty)return true;
    if(emergencyTried||!ready()||view==Conflict)return false;
    emergencyTried=true;
    begin(Save);
    return !busy()&&!dirty;
}
bool unsaved(){return dirty;}
bool editing(){
    if(!saving&&pending.load())return false;
    return view==Editor&&(listMode==Document||listMode==NameList||listMode==EditItem||listMode==AddItem);
}
void create(bool checklist){
    if(busy()){direct=checklist?NewList:NewDocument;return;}
    if(!ready())return;

    if(!opened)waitingForCard=true;
    opened=true;
    focus.reset();
    request("",false,checklist);
}
bool checklist(const char* name){
    if(busy()||dirty||view==Conflict||view==Replace||strlen(name)>66||!ready())return false;
    create(true);
    if(view!=Editor||listMode!=NameList)return false;
    if(*name){
        strcpy(book.get()->draft+len,name);
        len+=strlen(name);caret=len;
        markEdited();addItem();
    }
    return true;
}
void tick(uint32_t now,bool canSave){
    frameMs=now;emergencyTried=false;
    if(pending.load())return;
    if(saving)finishSave();
    if(direct!=None){
        const auto target=direct;
        direct=None;

        if(view!=Conflict)create(target==NewList);
    }
    if(!canSave||!queued||view!=Editor||!dirty||now-editedAt<QuietMs)return;

    if(!storage::ready())return;
#if !POCKET_SHARED_IO
    if(PShell::working())return;
#endif
    queued=false;
    begin(Save);
}
void open(){
    if(busy()||!ready())return;
    opened=true;
    focus.reset();view=Library;notice[0]=0;selected=dirty?1:0;
    total=0;libraryError=discard=false;
    waitingForCard=!storage::ready();
    if(!waitingForCard)begin(Browse);
}
void resume(){
    if(busy()||!ready())return;
    if(!opened){open();return;}
    focus.reset();discard=false;
    if(view==ConfirmDelete){notice[0]=0;view=Library;}
    if(view==Editor&&(listMode==DeleteItem||listMode==ResetItems))listMode=CheckItems;
}
bool back(){
    if(!busy()&&view==ChooseType){view=Library;return true;}
    if((saving||!pending.load())&&view==Editor&&listMode!=Document&&listMode!=CheckItems){
        notice[0]=0;
        if(listMode==NameList&&len==HeaderLen&&!title[0]&&!saving)returnToLibrary();
        else listBack();
        return true;
    }
    if(saving){exitAfterSave=true;return true;}
    if(busy())return true;
    notice[0]=0;
    if(view==Editor){
        if(dirty){discard=false;view=ExitEditor;}else returnToLibrary();
        return true;
    }
    if(view==ExitEditor||view==Conflict){discard=false;view=Editor;return true;}
    if(view==Replace){discard=false;selected=1;view=Library;return true;}
    if(view==ConfirmDelete){discard=false;view=Library;return true;}
    return false;
}
void key(int k){
    if(saving){
        if(k==19){saveAgain=true;return;}
        exitAfterSave=false;
    }else if(busy())return;
    notice[0]=0;
    using namespace PShell;
    if(view==ChooseType){
        if(k==LEFT||k==UP)requestedList=false;
        if(k==RIGHT||k==DOWN)requestedList=true;
        if(k==13)request("",false,requestedList);
        return;
    }
    if(view==ConfirmDelete){
        if(k==LEFT||k==RIGHT)discard=k==RIGHT;
        if(k==13){
            if(!discard)view=Library;
            else if(!requested[0]){clearDraft();discard=false;view=Library;selected=total?1:0;}
            else {discard=false;begin(Remove);}
        }
        return;
    }
    if(view==Conflict){
        if(k==LEFT||k==RIGHT)discard=k==RIGHT;
        if(k==13){
            if(discard){discard=false;begin(SaveAsNew);}
            else view=Editor;
        }
        return;
    }
    if(view==Replace||view==ExitEditor){

        if(k==LEFT||k==RIGHT){discard=k==RIGHT;return;}
        if(k=='s'||k=='S'||k==19||(k==13&&!discard)){
            discard=false;begin(view==ExitEditor?SaveThenList:SaveThenSwitch);
        }else if(k=='d'||k=='D')discard=true;
        else if(k==13&&discard){
            discard=false;
            if(view==ExitEditor){
                dirty=false;returnToLibrary();
                clearDraft();view=Library;
            }else if(requested[0])begin(Load);
            else startDraft();
        }
        return;
    }
    if(view==Library){
        int last=total+int(dirty);
        selected=std::clamp(selected,0,last);
        if(k==UP||k==DOWN||k==LEFT||k==RIGHT)
            selected=(selected+last+1+((k==UP||k==LEFT)?-1:1))%(last+1);
        else if(k=='r'||k=='R')notes::open();
        else if(k==19&&dirty&&selected==1)begin(SaveThenList);
        else if((k==8||k==DELKEY)&&selected){
            discard=false;
            if(dirty&&selected==1){requested[0]=0;view=ConfirmDelete;}
            else{
                const Entry& entry=book.get()->entries[selected-1-int(dirty)];
                strcpy(requested,entry.name);requestedFlash=entry.flash;
                if(dirty&&requestedFlash==titleFlash&&!strcasecmp(requested,title))tell("Save or discard your draft first");
                else begin(InspectDelete);
            }
        }
        else if(k==13&&!selected){requestedList=false;view=ChooseType;}
        else if(k=='n'||k=='N')request("");
        else if(k==13){
            if(dirty&&selected==1)view=Editor;
            else{const Entry& entry=book.get()->entries[selected-1-int(dirty)];request(entry.name,entry.flash);}
        }
        return;
    }
    if(k==19){begin(Save);return;}
    if(listMode!=Document){listKey(k);return;}
    if(k==UP||k==DOWN){vertical(k==DOWN);return;}
    goal=-1;
    if(k==LEFT){if(caret)--caret;return;}
    if(k==RIGHT){if(caret<len)++caret;return;}
    if(k==1){caret=locate();return;}
    if(k==5){Row r=line(locate());caret=std::min(r.end,r.next-1);return;}
    if(k==8||k==DELKEY){
        if(k==8){if(!caret)return;--caret;}
        if(caret==len)return;
        memmove(book.get()->draft+caret,book.get()->draft+caret+1,len-caret);--len;
    }else if(k==13||(k>=32&&k<127)){
        if(len==Limit){tell("Note full. Ctrl+S to save");return;}
        memmove(book.get()->draft+caret+1,book.get()->draft+caret,len-caret+1);
        book.get()->draft[caret++]=k==13?'\n':char(k);
        ++len;
    }else return;
    markEdited();
}
void draw(ui::Scene& c,uint32_t now,bool smooth){
    using namespace ui;

    if(!busy()&&waitingForCard&&view==Library&&storage::ready()){
        waitingForCard=false;
        begin(Browse);
    }
    if(busy()&&!saving){
        c.text(120,79,activeJob==Browse?"Reading library...":activeJob==Load?"Opening...":
               activeJob==InspectDelete?"Checking note...":activeJob==Remove?"Deleting...":"Saving...",
               Bold,c.accent,220,1);return;
    }
    if(view==ChooseType){drawChoice(c);return;}
    if(view==Editor){
        focus.reset();
        if(listMode==Document)drawEditor(c,now);else drawChecklist(c,now,smooth);
        return;
    }
    if(view==ConfirmDelete){
        const bool file=requested[0];
        char question[32]="Discard this draft?";
        if(file)snprintf(question,sizeof question,"Delete note %.4s?",requested);
        c.text(120,44,question,Bold,c.fg,222,1);
        char first[31]{};
        const char* text=file?transfer.get()->bytes:book.get()->draft;
        if((file?listName(requested):listMode!=Document)&&!strncmp(text,Header,HeaderLen))text+=HeaderLen;
        readLine(first,text);
        if(!first[0]&&file)labelFor(first,requested);
        shorten(first,Mini,220);
        c.text(120,64,first[0]?first:"Unsaved changes",Mini,c.muted,220,1);
        const Color alert=rgb(c.focus==rgb(0xffffff)?0xb33329:0xff8d80);
        c.box(12,77,104,29,discard?c.plate:c.accent,8);
        c.box(123,77,104,29,discard?alert:c.plate,8);
        c.text(64,91,"Cancel",Nav,discard?c.fg:c.focus,100,1);
        c.text(175,91,file?"Delete":"Discard",Nav,discard?c.focus:c.fg,100,1);
        c.hint(notice[0]?notice:"< > = Choose    A/Enter = Confirm");return;
    }
    if(view==Replace||view==ExitEditor||view==Conflict){
        bool conflict=view==Conflict;
        c.text(120,44,conflict?"Note changed on disk":"Save changes?",Bold,c.fg,222,1);
        const char* subtitle=conflict?"Keep both or return to your draft":view==ExitEditor?
            "Before returning to your notes":requested[0]?"Before opening that note":"Before starting a new note";
        c.text(120,64,subtitle,Mini,c.muted,220,1);
        Color alert=conflict?c.accent:rgb(c.focus==rgb(0xffffff)?0xb33329:0xff8d80);
        c.box(12,77,104,29,discard?c.plate:c.accent,8);
        c.box(123,77,104,29,discard?alert:c.plate,8);
        c.text(64,91,conflict?"Go back":"Save",Nav,discard?c.fg:c.focus,100,1);
        c.text(175,91,conflict?"Save as new":"Discard",Nav,discard?c.focus:c.fg,100,1);
        c.hint(notice[0]?notice:"< > = Select    Enter = OK    Esc = Back");return;
    }
    drawLibrary(c,now,smooth);
}
}
