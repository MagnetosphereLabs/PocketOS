namespace disk {
struct Blob {
 uint32_t magic=0x314d494e;
 uint32_t size=sizeof(Save);
 Save data{};
};
static_assert(std::is_trivially_copyable<Blob>::value && sizeof(Blob)<640,"save budget");
constexpr size_t previousSize=offsetof(Save,extraMeals);
static_assert(previousSize==424 && offsetof(Blob,data)==8 && sizeof(Blob)==440,"compatible Nimori save layout");
static bool readSize(Blob& file,size_t bytes){
 if(file.magic!=0x314d494e)return false;
 if(bytes==sizeof(Blob))return file.size==sizeof(Save);

 if(bytes!=offsetof(Blob,data)+previousSize || file.size!=previousSize)return false;
 for(auto& count:file.data.extraMeals)count=0;
 file.size=sizeof(Save);
 return true;
}
struct Packet {
 Blob file;
 bool load;
 bool error;
 explicit Packet(bool read):load(read),error(false){}
};
static std::atomic<Packet*> queued{nullptr},reply{nullptr};
static std::atomic<bool> active{false},failure{false},reading{false};
bool busy(){return queued.load()!=nullptr||active.load();}
static void dispose(Packet* p){
 if(!p)return;
 volatile uint8_t* v=reinterpret_cast<volatile uint8_t*>(&p->file);
 for(unsigned i=0;i<sizeof(p->file);i++)v[i]=0;
 delete p;
}
static void dismiss(){

 if(reading.exchange(false))dispose(reply.exchange(nullptr));
}

static Packet* spare=nullptr;
static void reserve(Packet* q){
 dispose(spare);
 spare=q;
 if(spare)*spare=Packet(false);
}
static bool submit(const Save* save,bool leaving=false){
 if(!save&&busy())return false;
 Packet* q=nullptr;
 if(save&&leaving&&spare){q=spare;spare=nullptr;}
 else q=new(std::nothrow) Packet(!save);
 if(!q)return false;
 if(save)q->file.data=*save;
 reading=!save;
 dispose(reply.exchange(nullptr));
 dispose(queued.exchange(q));
 return true;
}
void service(){
 if(!queued.load())return;
 active=true;
 Packet* q=queued.exchange(nullptr);
 if(q){
  constexpr const char* slot="Nimori/Home";
  if(q->load){
   size_t bytes=0;
   int exists=pfs::objectState(slot);
   q->error=exists<0||(exists>0&&(!pfs::load(slot,&q->file,sizeof(Blob),bytes)||!readSize(q->file,bytes)));
  }else q->error=!pfs::store(slot,&q->file,sizeof(Blob));
  if(q->load){
   dispose(reply.exchange(q));
   if(!reading.load())dispose(reply.exchange(nullptr));
  }
  else{
   failure=q->error;
   if(q->error)dispose(reply.exchange(q));
   else dispose(q);
  }
 }
 active=false;
}
}
