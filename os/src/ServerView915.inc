namespace server915 {
enum Panel {Choose,NewDomain,EditDomain,Add,Move,Use,Remove,Details};
static constexpr unsigned Max=hosts915::Limit;
static const char* host(unsigned index){
 const char* s=index<4?hosts915::name(index):nullptr;
 return s?s:"";
}
struct Rows {
 int count=1,add=-1;
 uint8_t slots[4]{};
 Rows(){
  for(int i=1;i<4;++i){
   if(*host(i))slots[count++]=i;
   else if(add<0)add=i;
  }
  if(add>=0)slots[count++]=add;
 }
 int index(int slot)const{
  for(int i=0;i<count;++i)if(slots[i]==slot)return i;
  return 0;
 }
 int pitch()const{return count==2?32:count==3?24:19;}
 int focus(View& v)const{
  int target=pitch()*index(v.row);
  if(!profile.full||!v.listMotion||now-v.listAt>=ListTime)return target;
  int t=int(ListTime-(now-v.listAt)),den=int(ListTime*ListTime);
  int delta=(v.focusFrom-target)*t*t;
  return target+(delta+(delta<0?-den/2:den/2))/den;
 }
};
static void panel(View& v,Panel p){
 v.option=p;v.status[0]=0;v.listMotion=false;v.changed=false;
 v.at=now;dirty=true;
}
static void choose(View& v,unsigned slot){
 v.row=slot<4&&*host(slot)?slot:hosts915::active();
 v.input[0]=0;v.pos=0;
 panel(v,Choose);
}

static constexpr size_t Reserve=sizeof(View::input)-net50::InviteMax-1;
static_assert(Reserve>Max,"Domain and pending invite must never overlap");
static void enter(View& v){
 char pending[net50::InviteMax+1]{};
 const int pos=v.pos;
 if(v.screen==Invite)copy(pending,sizeof pending,v.input);
 screen(Servers);
 copy(v.input+Reserve,sizeof pending,pending);
 memset(pending,0,sizeof pending);
 v.wrap=pos;
 choose(v,hosts915::active());
}
bool typing(View& v){
 return v.screen==Servers&&(v.option==NewDomain||v.option==EditDomain);
}
bool back(View& v){
 if(v.screen!=Servers)return false;
 if(hostBusy())return true;
 if(v.option==Choose){
  const Screen from=v.previous;
  const bool restore=from==Invite;
  int pos=v.wrap;
  if(from==MyProfile&&net50::registered()){
   if(!root->pinned&&!pin())return false;
   screen(MyProfile);
  }
  else inviteForm();
  if(restore&&v.screen==Invite){
   copy(v.input,Reserve,v.input+Reserve);
   v.pos=std::clamp(pos,0,int(strlen(v.input)));
  }
  memset(v.input+Reserve,0,net50::InviteMax+1);
 }else if(v.option==Add||v.option==Move){
  panel(v,v.option==Add?NewDomain:EditDomain);
 }else{
  panel(v,Choose);v.pos=0;v.input[0]=0;
 }
 return true;
}
void done(View& v,unsigned slot,bool ok){
 if(v.screen!=Servers){
  v.screen=Servers;v.previous=MyProfile;
  memset(v.input,0,sizeof v.input);
 }
 if(!ok&&(v.option==Move||v.option==Add)){
  panel(v,v.option==Move?EditDomain:NewDomain);
  return;
 }
 choose(v,slot);
}
static void edit(View& v,bool adding){
 if(!v.row)return;
 copy(v.input,Max+1,adding?"":host(v.row));
 v.pos=int(strlen(v.input));
 panel(v,adding?NewDomain:EditDomain);
}
static void review(View& v){
 char domain[Max+1]{};
 if(!hosts915::normalize(v.input,domain)){
  copy(v.status,sizeof v.status,"Enter a domain like chat.example.org");
  return;
 }
 for(int i=0;i<4;++i){
  if(strcmp(domain,host(i)))continue;
  if(i==v.row&&v.option==EditDomain){choose(v,i);return;}
  copy(v.status,sizeof v.status,"That server is already saved");return;
 }
 copy(v.input,Max+1,domain);v.pos=int(strlen(domain));
 panel(v,v.option==NewDomain?Add:Move);
}
bool key(View& v,int k){
 if(v.screen!=Servers){
  if(!v.busy&&((v.screen==MyProfile&&(k=='s'||k=='S'))||
               ((v.screen==Invite||v.screen==RateLimit)&&k==9))){
   enter(v);return true;
  }
  return false;
 }
 if(hostBusy())return true;
 dirty=true;
 if(typing(v)){
  if(k==13)review(v);
  else{
   v.status[0]=0;
   typeKey(v,k,Max);
  }
  return true;
 }
 if(v.option==Choose){
  const Rows rows;
  int step=k==UP||k==LEFT?-1:k==DOWN||k==RIGHT?1:0;
  const bool adding=v.row==rows.add;
  if(step){
   int i=rows.index(v.row);
   const auto dest=std::clamp(i+step,0,rows.count-1);
   if(dest!=i){
    v.focusFrom=rows.focus(v);v.listMotion=profile.full;
    v.listAt=lastSlide=now;v.row=rows.slots[dest];
   }
  }else if(k=='n'||k=='N'){
   if(rows.add<0)toast("All four servers saved");
   else{v.row=rows.add;edit(v,true);}
  }else if(k==13){
   if(adding)edit(v,true);
   else panel(v,v.row==hosts915::active()?Details:Use);
  }else if(k=='e'||k=='E'||k==DELKEY||k==8){
   if(!v.row)toast("MG Labs is permanent");
   else if(!adding){
    if(k=='e'||k=='E')edit(v,false);
    else panel(v,Remove);
   }
  }
  return true;
 }
 if(k!=13||now-v.at<280)return true;
 if(v.option==Details){panel(v,Choose);return true;}
 if(v.option==Use||v.option==Move||v.option==Add||v.option==Remove){
  const bool activate=v.option==Use||v.option==Add||(v.option==Move&&v.row==hosts915::active());
  const char* target=v.option==Use?host(v.row):v.option==Remove?"":v.input;

  if(activate||v.row==hosts915::active())memset(v.input+Reserve,0,net50::InviteMax+1);

  requestHost(v.row,target,activate);
 }
 return true;
}

static void compact(int x,int y,const char* label,Color ink,int room){
 if(width(label,Nav)<=room){scene.text(x,y,label,Nav,ink,room);return;}
 if(width(label,Mini)<=room){scene.text(x,y,label,Mini,ink,room);return;}
 char row[Max+4];
 const auto end=ui::fitSuffix(label,strlen(label),Mini,room/2);
 int n=ui::fitPrefix(label,Mini,room-end.pixels-width("...",Mini));
 snprintf(row,sizeof row,"%.*s...%s",n,label,end.first);
 scene.text(x,y,row,Mini,ink,room);
}
static void list(View& v){
 auto& c=scene;
 const Rows rows;
 const int pitch=rows.pitch(),dy=glide(v.at)/5;
 const int first=77-(rows.count-1)*pitch/2+dy;
 c.text(10+glide(v.at),31,"Servers",Nav,c.accent);
 c.text(230,31,"Messages & Phone",Mini,c.muted,139,2);
 const int focus=rows.focus(v);
 for(int i=0;i<rows.count;++i){
  const int id=rows.slots[i];
  const bool active=id==hosts915::active(),adding=id==rows.add;
  int y=first+i*pitch,weight=std::max(0,15-std::abs(i*pitch-focus)*15/pitch);
  int h=(pitch-3)/2;
  Color fill=mix(c.bg,c.accent,weight);
  Color ink=weight>=8?c.focus:c.fg;
  Color accent=weight>=8?c.focus:c.accent;
  if(weight)c.box(6,y-h,228,2*h+1,fill,std::min(8,h));
  if(adding){
   c.box(15,y-1,10,2,accent,1);c.box(19,y-5,2,10,accent,1);
   c.text(33,y,"Add server",Nav,ink);
  }else{
   c.arc(20,y,6,1,0,360,active?accent:mix(fill,ink,8));
   if(active)c.dot(20,y,3,accent);
   if(id)compact(33,y,host(id),ink,active?148:190);
   else{
    c.text(33,y,"MG Labs",Nav,ink,66);
    c.text(105,y,host(0),Mini,weight>=8?ink:c.muted,77);
   }
   if(active)c.text(225,y,"Active",Mini,accent,40,2);
  }
 }
 if(v.row==rows.add)c.hint("Enter = Add    Esc = Back");
 else if(!v.row)c.hint(hosts915::active()?"Enter = Switch    Esc = Back":"Enter = Details    Esc = Back");
 else c.hint(v.row==hosts915::active()?"Enter = Info   E = Edit   Del = Remove":
                                       "Enter = Use    E = Edit   Del = Remove");
}
static void form(View& v){
 auto& c=scene;
 c.text(11+glide(v.at),36,v.option==NewDomain?"Add server":"Edit server",Bold,c.fg);
 c.text(229,36,"HTTPS",Mini,c.accent,55,2);
 contacts::fieldLine(67,v.input,"chat.example.org",true,v.pos);
 center(99,*v.status?v.status:"Domain only, without https://",Mini,*v.status?contacts::warning():c.muted);
 c.hint("Enter = Review    Esc = Back");
}
static void confirm(View& v){
 auto& c=scene;
 bool remove=v.option==Remove,move=v.option==Move,add=v.option==Add,details=v.option==Details;
 const char* domain=move||add?v.input:host(v.row);
 const char* heading=remove?"Remove server?":move?"Trust new domain?":add?"Add and switch?":details?"Active server":"Switch server?";
 const char* note=remove?"Forgets this profile on this device":
                  move?"Uses this identity at the new domain":
                  add?"Creates a separate local profile":
                  details?"Used for Messages and Phone":"Your other profiles stay saved";
 int count=0;
 const int shift=glide(v.at)/2;
 c.text(120+shift,31,heading,Bold,remove?contacts::warning():c.fg,219,1);
 if(width(domain,Nav)<=208){
  c.surface(9,50+shift,222,29,10,mix(c.plate,c.accent,2),c.plate,mix(c.plate,c.accent,6));
  c.text(120,64+shift,domain,Nav,c.accent,208,1);
 }else{

  const char* p=domain;
  while(*p){p+=ui::fitPrefix(p,Mini,228);count++;}
  int y=count==6?44:65-(count-1)*5+shift/3;
  char line[Max+1];
  for(p=domain;*p;y+=10){
   int n=ui::fitPrefix(p,Mini,228);
   memcpy(line,p,n);line[n]=0;p+=n;
   c.text(120,y,line,Mini,c.accent,228,1);
  }
 }
 if(count>=6){
  center(107,remove&&v.row==hosts915::active()?"Forgets profile, returns to MG Labs":note,Mini,c.muted);
 }else if(remove&&v.row==hosts915::active()){
  center(96,note,Mini,c.muted);center(108,"Switches back to MG Labs",Mini,c.muted);
 }else center(101,note,Mini,c.muted);
 c.hint(remove?"Enter = Remove    Esc = Cancel":move?"Enter = Trust    Esc = Edit":
        add?"Enter = Add    Esc = Edit":details?"Esc = Back":"Enter = Switch    Esc = Cancel");
}
bool draw(View& v){
 if(v.screen!=Servers)return false;
 if(hostBusy()){
  spinner(120,54);
  center(82,v.option==Remove?"Removing server":v.option==Move?"Saving server":"Switching server",Nav,scene.fg);
 }else if(v.option==Choose)list(v);
 else if(typing(v))form(v);
 else confirm(v);
 return true;
}
}
