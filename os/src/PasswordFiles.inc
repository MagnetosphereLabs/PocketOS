namespace disk {
struct Index {
 uint32_t version=1,id[Pages]{};
 bool empty()const{for(auto x:id)if(x)return false;return true;}
};
struct Summary {
 char label[33]{};
 bool otp=false,password=false;
};
struct Catalog {
 Summary rows[Capacity]{};
 uint16_t missing=0;
 int freeSlot()const{
  for(int i=0;i<Capacity;i++)if(!(missing&(1u<<(i/PerPage)))&&!rows[i].label[0])return i;
  return -1;
 }
};
enum Op:Byte{List,Read,Write,Delete};
struct Request {
 Op op;
 int slot;
 bool replace=false,ok=false;
 Entry entry{};
 Catalog* catalog=nullptr;
 Index index{};
};
static std::atomic<Request*> inbox{},reply{};
static std::atomic<bool> pending{false},ignore{false};
template<class T> static void dispose(T* p){if(p){clear(*p);delete p;}}
static void release(Request* j){if(j){dispose(j->catalog);dispose(j);}}
bool busy(){return pending.load();}
static bool submit(Op op,int slot=0,const Entry* item=nullptr,bool replace=false){
 if(slot<0||slot>=Capacity||busy()||reply.load())return false;
 auto j=new(std::nothrow) Request;
 if(!j)return false;
 j->op=op;j->slot=slot;j->replace=replace;
 if(item)j->entry=*item;
 if(op==List&&!(j->catalog=new(std::nothrow) Catalog)){release(j);return false;}
 ignore=false;pending=true;inbox.store(j);return true;
}
static void cancel(){ignore=true;release(reply.exchange(nullptr));}
static bool guarded(){return vault50::usable()&&vault50::protectedBoot();}
static bool loadIndex(Index& d){
 return !vault50::passwordLockRequired()||
   (secret50::get(vault50::passwordBook,&d,sizeof d)&&d.version==1);
}
static bool saveIndex(const Index& d){
 const auto key=vault50::passwordBook;
 if(d.empty())return secret50::erase(key)&&!vault50::passwordLockRequired();
 Index read{};
 return secret50::put(key,&d,sizeof d)&&secret50::get(key,&read,sizeof read)&&!memcmp(&d,&read,sizeof d);
}
static bool save(const char* path,const Sheet& s){
 return pfs::store(path,&s,sizeof s);
}
static bool load(const char* path,Sheet& s){
 size_t n=0;
 return pfs::load(path,&s,sizeof s,n)&&n==sizeof s;
}
static uint32_t newID(){uint32_t id;esp_fill_random(&id,sizeof id);return id;}
static void summarize(Summary& dst,const Entry& item){
 memcpy(dst.label,item.label,sizeof dst.label);
 dst.otp=item.otp.length!=0;dst.password=item.password[0]!=0;
}

static bool transfer(Request& j,Sheet& s){
 const int group=j.slot/PerPage,pos=j.slot%PerPage;
 auto& id=j.index.id[group];
 char path[32];snprintf(path,sizeof path,"Passwords/Sheet%02d",group);
 s.group=Byte(group);
 if(id){
  if(!load(path,s)||s.id!=id||!s.valid(group)){
   if(j.op!=List)return false;
   j.catalog->missing|=1u<<group;
   return true;
  }
 }else if(j.op==List)return true;
 else if(j.op!=Write||j.replace)return false;
 if(j.op==List){
  if(!s.used){id=0;return saveIndex(j.index);}
  for(int i=0;i<PerPage;i++)if(s.used&(1u<<i))
   summarize(j.catalog->rows[j.slot+i],s.item[i]);
  return true;
 }
 const bool exists=s.used&(1u<<pos);
 if(j.op==Read){
  if(exists)j.entry=s.item[pos];
  return exists;
 }
 if(j.op==Write){
  if(exists!=j.replace||!j.entry.valid())return false;
  if(!id){
   s.id=newID();
   if(!s.id||!save(path,s))return false;
   id=s.id;
   if(!saveIndex(j.index))return false;
  }
  s.item[pos]=j.entry;s.used|=Byte(1u<<pos);
 }else{
  if(!exists)return false;
  clear(s.item[pos]);s.used&=Byte(~(1u<<pos));
 }
 if(!save(path,s))return false;
 if(!s.used){id=0;return saveIndex(j.index);}
 return true;
}
void service(){
 if(!inbox.load())return;
 auto j=inbox.exchange(nullptr);
 if(!j){pending=false;return;}
 const bool scanning=j->op==List;
 if(ignore&&(scanning||j->op==Read)){release(j);pending=false;return;}
 if(guarded()&&((scanning&&j->slot)||loadIndex(j->index))){
  auto s=new(std::nothrow) Sheet;
  if(s){j->ok=transfer(*j,*s);dispose(s);}
 }else j->ok=false;
 if(scanning&&j->ok&&!ignore&&(j->slot+=PerPage)<Capacity){
  j->ok=false;inbox.store(j);return;
 }
 reply.store(j);
 if(ignore)release(reply.exchange(nullptr));
 pending=false;
}
}
