constexpr int MaxKeys=48;
int nanoKeys[MaxKeys]{},nanoCount=0,nanoHead=0;

struct Clip { char bytes[8193]{}; };
native04::Block<Clip> clipboard{native04::Nano};
struct Nano {
 static constexpr int Limit=8192, Rows=H-2;
 enum Mode { Text, Search, Write, Exit } mode=Text;
 char data[Limit+1]{}, path[PATHLEN]{}, notice[W+1]{};
 char input[81]{}, query[81]{};

 char smallCut[160]{};
 bool longCut=false;
 unsigned char original[32]{};
 int len=0,pos=0,top=0,preferred=-1,inputAt=0;
 bool exists=false,changed=false,crlf=false;
 const char* leaf()const{return strrchr(path,'/')+1;}
 void say(const char *s){snprintf(notice,sizeof notice,"%s",s);}
 bool fail(const char *s){say(s);return false;}

 bool load(char *src){
   strcpy(path,src);
   if(!writableHome(path))return fail("Edit files under /home");
   if(check(path,New,false,true))return true;
   if(!check(path,Movable,false,true))return fail("Missing or protected path");
   std::unique_ptr<pfs::File> f(new(std::nothrow) pfs::File{});
   if(!f)return fail("Low memory");
   if(pfs::open(f.get(),path,FA_READ)!=FR_OK)return fail("Cannot open file");
   UINT got=0;
   bool ok=pfs::read(f.get(),data,sizeof data,&got)==FR_OK;
   if(pfs::close(f.get())!=FR_OK || !ok)return fail("Read failed");
   if(got>Limit)return fail("Too large (8 KiB limit)");
   len=got;
   bool hasNewline=false;
   for(int i=0;i<len;i++){
     unsigned char c=data[i];
     if(c=='\r'&&data[i+1]=='\n'){
       if(!hasNewline)crlf=true;
       continue;
     }
     if(c=='\n'){hasNewline=true;continue;}
     if(c!='\t'&&(c<32||c>126))return fail("Requires plain ASCII text");
   }
   if(!hash(original))return fail("Read check failed");
   exists=true;
   return true;
 }
 bool hash(unsigned char *out)const{
   return mbedtls_sha256_ret(reinterpret_cast<const unsigned char*>(data),len,out,0)==0;
 }

 static bool matches(pfs::File& f,const char *name,const unsigned char *expected){
   if(pfs::open(&f,name,FA_READ)!=FR_OK)return false;
   mbedtls_sha256_context sha;
   mbedtls_sha256_init(&sha);
   bool ok=mbedtls_sha256_starts_ret(&sha,0)==0;
   unsigned char block[384],digest[32];
   unsigned total=0;
   while(ok){
     UINT n=0;
     ok=pfs::read(&f,block,sizeof block,&n)==FR_OK;
     if(!ok||!n)break;
     total+=n;
     ok=total<=Limit && mbedtls_sha256_update_ret(&sha,block,n)==0;
   }
   if(pfs::close(&f)!=FR_OK)ok=false;
   ok=ok&&mbedtls_sha256_finish_ret(&sha,digest)==0&&!memcmp(digest,expected,32);
   mbedtls_sha256_free(&sha);
   return ok;
 }
 bool save(const char* name){
   mode=Text;
   if(!component(name))return fail("Invalid filename");
   const int prefix=int(leaf()-path);
   if(prefix+strlen(name)>=PATHLEN)return fail("Path too long");
   char target[PATHLEN];
   memcpy(target,path,prefix);strcpy(target+prefix,name);
   const bool same=!strcasecmp(target,path);
   if(same)strcpy(target,path);
   bool replace=same&&exists;
   bool spilling=false;
   if(!replace&&!place(target,len))return fail("Internal full. Insert SD");
   if(!check(target,replace?Movable:New,false,true))
     return fail(replace?"Path changed. ^O Save as":"Taken or protected name");
   std::unique_ptr<pfs::File> f(new(std::nothrow) pfs::File{});
   if(!f)return fail("Low memory. Try again");
   unsigned char proposed[32];
   if(!hash(proposed))return fail("Save check failed");
   if(replace&&!matches(*f,target,original))return fail("File changed. ^O Save as");
   if(replace&&!memcmp(proposed,original,32)){
     changed=false;say("Saved  ^X=Exit");return true;
   }
#if POCKET_PRIVATE_FILES
   if(replace&&target[0]==flashDisk){
     FILINFO old{};
     if(pfs::info(target,&old)!=FR_OK)return fail("Check original file");
     if(!pfs::fitsRewrite(old.fsize,len)){
       if(!place(target,len)||target[0]==flashDisk||!check(target,New,false,true))
         return fail("Internal full. Insert SD");

       spilling=true;replace=false;
     }
   }
#endif

   char stage[PATHLEN+14],backup[PATHLEN+14];
   int stagePrefix=prefix;
#if POCKET_PRIVATE_FILES

   if(stagePrefix+12>154)stagePrefix=sizeof BASE;
#endif
   memcpy(stage,target,stagePrefix);memcpy(backup,target,stagePrefix);
   unsigned nonce=esp_random()&0x0fffffff;
   snprintf(stage+stagePrefix,14,"E%07X.TMP",nonce);
   snprintf(backup+stagePrefix,14,"E%07X.BAK",nonce);
   if(!strcasecmp(target,stage)||!strcasecmp(target,backup))
     return fail("Retry save");
   if(pfs::open(f.get(),stage,FA_CREATE_NEW|FA_WRITE)!=FR_OK)
     return fail("Check drive. Draft kept");
   UINT n=0;
   bool ok=pfs::write(f.get(),data,len,&n)==FR_OK&&n==unsigned(len)&&pfs::sync(f.get())==FR_OK;
   if(pfs::close(f.get())!=FR_OK)ok=false;
   if(!ok||!matches(*f,stage,proposed)){
     pfs::remove(stage);
     return fail("Write failed. Draft kept");
   }
   if(replace){
     if(!check(target,Movable,false,true)||!matches(*f,target,original)){
       pfs::remove(stage);return fail("File changed. ^O Save as");
     }

     if(pfs::move(target,backup)!=FR_OK){
       pfs::remove(stage);return fail("Rename failed. Draft kept");
     }
   }
   if(pfs::move(stage,target)!=FR_OK){
     if(replace&&pfs::move(backup,target)!=FR_OK){
       snprintf(notice,sizeof notice,"Original in %s",backup+stagePrefix);
       return false;
     }
     pfs::remove(stage);
     return fail("Save failed. Draft kept");
   }
   if(!matches(*f,target,proposed)){
     if(replace)snprintf(notice,sizeof notice,"Original in %s",backup+stagePrefix);
     else say("Verify failed. Check SD");
     return false;
   }
   if(spilling&&(!check(path,Movable,false,true)||!matches(*f,path,original)||pfs::remove(path)!=FR_OK)){
     pfs::remove(target);
     return fail("Original kept. Try again");
   }
   strcpy(path,target);exists=true;changed=false;
   memcpy(original,proposed,32);
   if(replace&&pfs::remove(backup)!=FR_OK)
     snprintf(notice,sizeof notice,"Saved. Kept %s",backup+stagePrefix);
   else say("Saved  ^X=Exit");
   return true;
 }

 int prev(int at)const{return at<=0?0:at>=2&&data[at-2]=='\r'?at-2:at-1;}
 int next(int at)const{return at>=len?len:at+(data[at]=='\r'?2:1);}
 int start(int at)const{while(at>0&&data[at-1]!='\n')--at;return at;}
 int end(int at)const{while(at<len&&data[at]!='\n'&&data[at]!='\r')++at;return at;}
 int row(int at)const{return at-(at-start(at))%W;}
 int above(int base)const{
   if(!base)return -1;
   return data[base-1]=='\n'?row(prev(base)):base-W;
 }
 int below(int base)const{
   int tail=end(base);
   if(tail-base>=W)return base+W;
   return tail<len?next(tail):-1;
 }
 void vertical(int step,int times){
   int base=row(pos);
   if(preferred<0)preferred=pos-base;
   for(int i=0;i<times;i++){
     int target=step<0?above(base):below(base);
     if(target<0)break;
     base=target;
   }
   pos=std::min(end(base),base+preferred);
 }
 bool insert(const char* bytes,int n){
   if(len+n>Limit)return fail("8 KiB full. Cut to edit");
   memmove(data+pos+n,data+pos,len-pos+1);
   memcpy(data+pos,bytes,n);
   pos+=n;len+=n;changed=true;
   return true;
 }
 void removeRange(int a,int b){
   if(a==b)return;
   memmove(data+a,data+b,len-b+1);pos=a;len-=b-a;changed=true;
 }
 void cutLine(){
   int a=start(pos),b=next(end(pos));
   if(a==b){say("No line here");return;}
   const bool large=unsigned(b-a)>=sizeof smallCut;
   if(large&&!clipboard.ready()){say("Low memory. Line kept");return;}
   char* out=large?clipboard.get()->bytes:smallCut;
   memcpy(out,data+a,b-a);out[b-a]=0;longCut=large;
   if(!large&&clipboard.exists())clipboard.reset();
   removeRange(a,b);say("Line cut   ^U=Paste");
 }
 void prompt(Mode m,const char* s){
   mode=m;strcpy(input,s);inputAt=strlen(input);
 }
 void find(){
   mode=Text;
   if(!*input)return;
   const int n=strlen(input);
   bool again=!strcmp(input,query);strcpy(query,input);
   for(int i=0;i<=len;i++){
     int at=(pos+i+(again?1:0))%(len+1);
     if(at+n<=len&&!strncasecmp(data+at,input,n)){
       if(at<pos)say("Wrapped to start");
       pos=at;return;
     }
   }
   say("No match");
 }
 bool promptKey(int k){
   if(k==27||k==3){mode=Text;return true;}
   if(mode==Exit){
     if(k=='y'||k=='Y'||k==19)return !save(leaf());
     if(k=='n'||k=='N')return false;
     return true;
   }
   int n=strlen(input);
   if(k==13||k==10){
     if(mode==Search)find();else save(input);
   }else if(k==1||k==HOMEKEY)inputAt=0;
   else if(k==5||k==ENDKEY)inputAt=n;
   else if(k==LEFT&&inputAt)--inputAt;
   else if(k==RIGHT&&inputAt<n)++inputAt;
   else if(k==21){input[0]=0;inputAt=0;}
   else if((k==8||k==127)&&inputAt){
     memmove(input+inputAt-1,input+inputAt,n-inputAt+1);--inputAt;
   }else if(k==DELKEY&&inputAt<n)memmove(input+inputAt,input+inputAt+1,n-inputAt);
   else if(k>=32&&k<127&&n<80){
     memmove(input+inputAt+1,input+inputAt,n-inputAt+1);
     input[inputAt++]=char(k);
   }
   return true;
 }
 bool key(int k){
   notice[0]=0;
   if(mode!=Text)return promptKey(k);
   if(k==UP||k==DOWN||k==PGUP||k==PGDN){
     vertical(k==UP||k==PGUP?-1:1,k==UP||k==DOWN?1:Rows);
     return true;
   }
   preferred=-1;
   if(k==LEFT)pos=prev(pos);
   else if(k==RIGHT)pos=next(pos);
   else if(k==1||k==HOMEKEY)pos=start(pos);
   else if(k==5||k==ENDKEY)pos=end(pos);
   else if(k==8||k==127)removeRange(prev(pos),pos);
   else if(k==DELKEY||k==4)removeRange(pos,next(pos));
   else if(k==19)save(leaf());
   else if(k==15)prompt(Write,leaf());
   else if(k==23)prompt(Search,query);
   else if(k==11)cutLine();
   else if(k==21){
     const auto* cut=longCut?clipboard.get()->bytes:smallCut;
     if(*cut)insert(cut,strlen(cut));else say("Cut a line with ^K");
   }else if(k==24||k==27){
     if(!changed)return false;
     mode=Exit;
   }else if(k==13||k==10)insert(crlf?"\r\n":"\n",crlf?2:1);
   else if((k>=32&&k<127)||k==9){char c=char(k);insert(&c,1);}
   return true;
 }
 void render(Snapshot& out){
   out.editor=true;
   const int current=row(pos);
   int lineNo=1;
   for(int i=0;i<pos;i++)lineNo+=(data[i]=='\n');
   char coord[16];
   int digits=snprintf(coord,sizeof coord,"%d:%d",lineNo,pos-start(pos)+1);
   int room=W-digits-3;
   const char* name=leaf();
   int hidden=std::max(0,int(strlen(name))-room);
   snprintf(out.lines[0],W+1,"%c %-*.*s %s",changed?'*':exists?' ':'+',room,room,name+hidden,coord);
   if(hidden)out.lines[0][2]='<';

   top=row(std::min(top,pos));
   int base=top;
   for(int i=1;i<Rows&&base<current;i++)base=below(base);
   if(base<current){
     top=current;
     for(int i=1;i<Rows&&top>0;i++)top=above(top);
   }
   base=top;
   for(int i=1;i<=Rows&&base>=0;i++){
     int n=std::min(W,end(base)-base);
     for(int j=0;j<n;j++){
       char c=data[base+j];
       out.lines[i][j]=c=='\t'?'>':c;
     }
     if(base==current){out.cursorX=pos-base;out.cursorY=i;}
     base=below(base);
   }
   char* footer=out.lines[H-1];
   if(mode==Exit)strcpy(footer,"Save? Y=Yes  N=No  Esc=Back");
   else if(mode==Search||mode==Write){
     const char* label=mode==Search?"Find ":"File ";
     int skipped=std::max(0,inputAt+int(strlen(label))-W+1);
     snprintf(footer,W+1,"%s%.*s",label,W-int(strlen(label)),input+skipped);
     out.cursorX=int(strlen(label))+inputAt-skipped;out.cursorY=H-1;
   }else strcpy(footer,*notice?notice:"^S=Save   ^W=Find   ^X=Exit");
 }
};

struct EditorBlock: native04::Block<Nano> {
 EditorBlock():Block(native04::Nano){}
 explicit operator bool()const{return exists();}
 Nano* operator->()const{return get();}
 Nano& operator*()const{return *get();}
 void close(){if(clipboard.exists())clipboard.reset();reset();}
};
EditorBlock nano;
bool nanoOpen(char* path){
 if(!nano.ready())return false;
 if(!nano->load(path)){error(nano->notice);nano.close();}
 else if(cancel)nano.close();
 return true;
}
