namespace disk {
namespace {
enum Cmd:uint8_t {List,Read,Write};
struct Job {
 Song song;
 char labels[Projects][17]{};
 Cmd op=List;
 int index=0;
 bool ok=true;
};
static std::atomic<Job*> mailbox{},reply{};
static std::atomic<bool> activeJob{false},ignore{false};
static void dispose(Job* j){
 if(!j)return;
 volatile uint8_t* v=reinterpret_cast<volatile uint8_t*>(j);
 for(size_t n=0;n<sizeof(*j);n++)v[n]=0;
 delete j;
}
static bool request(Cmd op,const Song& p,int slot,const char* name){
 if(busy()||reply.load()||slot<0||slot>=Projects)return false;
 auto* j=new(std::nothrow) Job;
 if(!j)return false;
 if(op==Write){
  j->song=p;
  snprintf(j->song.name,sizeof(j->song.name),"%s",name);
 }
 j->op=op;j->index=op==List?0:slot;
 ignore=false;mailbox.store(j);return true;
}
static void dismiss(){ignore=true;dispose(reply.exchange(nullptr));}
static int transfer(Job& j){
 char name[32];snprintf(name,sizeof name,"Studio/Track%02u",unsigned(j.index+1));
 if(j.op==Write)return j.song.valid()&&pfs::store(name,&j.song,sizeof(Song))?1:-1;
 int exists=pfs::objectState(name);
 if(exists<=0)return exists;
 size_t n=0;
 return pfs::load(name,&j.song,sizeof(Song),n)&&n==sizeof(Song)&&j.song.valid()?1:-1;
}
}
bool busy(){return mailbox.load()||activeJob.load();}
void service(){
 if(!mailbox.load())return;
 activeJob=true;auto* j=mailbox.exchange(nullptr);
 if(!j){activeJob=false;return;}
 if(ignore.load()&&j->op!=Write){dispose(j);activeJob=false;return;}
 const int r=transfer(*j);
 if(j->op==List){
  if(r<0)j->labels[j->index][0]=1;
  else if(r>0)memcpy(j->labels[j->index],j->song.name,sizeof j->song.name);
  if(++j->index<Projects&&!ignore.load()){mailbox.store(j);activeJob=false;return;}
 }else j->ok=r>0;
 reply.store(j);
 if(ignore.load())dispose(reply.exchange(nullptr));
 activeJob=false;
}
}
