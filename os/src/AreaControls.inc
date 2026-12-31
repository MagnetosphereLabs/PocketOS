static void dialog99(State& r,Areas99::Dialog what,uint32_t now){
 r.areas.dialog=what;r.areas.since=now;r.toast=nullptr;
}
static void areas99(State& r,bool saving,uint32_t now){
 auto& a=r.areas;
 a.fetching=true;a.saving=saving;a.listed=a.submit=false;
 a.occupied=a.unreadable=0;std::memset(a.names,0,sizeof a.names);
 std::memcpy(a.edit,a.current,sizeof a.edit);
 r.slot=0;dialog99(r,saving?Areas99::Label:Areas99::Pick,now);
}
static void newArea99(State& r,uint32_t now){
 if(r.pending||r.queueSave||r.archiving||busy()){flash(r,"Finishing save",now);return;}
 if(r.modified&&r.areas.dialog!=Areas99::StartNew){
  dialog99(r,Areas99::StartNew,now);return;
 }
 startQuickWalk(r,now);r.quickMap=true;
}
static void listed99(State& r,const Request& j,uint32_t now){
 auto& a=r.areas;
 if(!a.dialog)return;
 if(!j.ok){
  a.dialog=Areas99::None;a.submit=false;flash(r,"Check microSD",now);return;
 }
 a.occupied=j.occupied;a.unreadable=j.unreadable;a.listed=true;
 std::memcpy(a.names,j.names,sizeof a.names);
 std::memcpy(a.listedTag,j.listedTag,sizeof a.listedTag);
 if(!a.saving&&a.occupied){
  while(r.slot<3&&!(a.occupied&(1u<<r.slot)))++r.slot;
 }
}
static void deleted911(State& r,const Request& j,uint32_t now){
 auto& a=r.areas;
 if(!j.ok){

  areas99(r,false,now);flash(r,"Delete failed",now);return;
 }
 const int slot=j.slot;
 if(a.currentSlot==slot){

  a.currentSlot=-1;r.disk=0;
  std::memset(a.current,0,sizeof a.current);std::memset(a.edit,0,sizeof a.edit);
 }
 a.occupied&=~(1u<<slot);a.listedTag[slot]=0;
 std::memset(a.names[slot],0,sizeof a.names[slot]);
 if(a.occupied){
  for(int i=0;i<4;++i){
   r.slot=(r.slot+1)%4;
   if(a.occupied&(1u<<r.slot))break;
  }
 }else r.slot=0;
 dialog99(r,Areas99::Pick,now);flash(r,"Area deleted",now);
}
static const char* title99(const State& r,int slot){
 if(r.areas.unreadable&(1u<<slot))return "Unavailable";
 if(!(r.areas.occupied&(1u<<slot)))return "Empty";
 if(*r.areas.names[slot])return r.areas.names[slot];
 static const char* legacy[]={"Room 1","Room 2","Room 3","Room 4"};
 return legacy[slot];
}
static bool sameLabel99(const char* x,const char* y){
 auto lower=[](char c){return c>='A'&&c<='Z'?c+32:int(c);};
 while(*x&&lower(*x)==lower(*y)){x++;y++;}
 return *x==*y;
}
static void serviceAreas99(State& r,uint32_t now){
 auto& a=r.areas;
 if(!a.dialog||r.pending||r.archiving||r.queueSave||busy())return;
 if(a.fetching){
  a.fetching=false;
  if(!request(r,false,false,true)){a.dialog=Areas99::None;flash(r,"Storage busy",now);}
  return;
 }
 if(!a.submit||!a.listed)return;
 a.submit=false;
 if(a.dialog==Areas99::Label){
  int freeSlot=-1;
  for(int i=0;i<4;i++){
   if(a.unreadable&(1<<i))continue;
   if(a.occupied&(1<<i)){
    if(sameLabel99(a.edit,title99(r,i))){
     r.slot=i;dialog99(r,Areas99::ReplaceArea,now);return;
    }
   }else if(freeSlot<0)freeSlot=i;
  }
  if(freeSlot<0){r.slot=0;dialog99(r,Areas99::Pick,now);return;}
  r.slot=freeSlot;
 }
 if(a.unreadable&(1<<r.slot)){flash(r,"Check microSD",now);return;}
 if(a.dialog==Areas99::DeleteArea){
  if(!a.saving&&(a.occupied&(1u<<r.slot))&&!request(r,false,false,false,true))
   flash(r,"Storage busy",now);
 }else if(!request(r,a.saving))flash(r,"Storage busy",now);
}
static void keyArea99(State& r,int k,uint32_t now){
 auto& a=r.areas;
 if(k==27){
  if(r.pending&&!r.autoJob&&!a.fetching&&a.listed)return;
  a.submit=false;
  if(a.dialog==Areas99::ReplaceArea)dialog99(r,Areas99::Label,now);
  else if(a.dialog==Areas99::DiscardArea||a.dialog==Areas99::DeleteArea)dialog99(r,Areas99::Pick,now);
  else dialog99(r,a.dialog==Areas99::Pick&&a.saving?Areas99::Label:Areas99::None,now);
  return;
 }
 if(r.pending&&a.listed)return;
 if(a.dialog==Areas99::StartNew){if(k==13)newArea99(r,now);return;}
 if(a.dialog==Areas99::Label){
  int n=int(std::strlen(a.edit));
  if(k==8||k==127){if(n)a.edit[n-1]=0;a.submit=false;return;}
  if(k!=13){
   if(k>=32&&k<=126&&n<16&&(n||k!=' ')){a.edit[n]=char(k);a.edit[n+1]=0;a.submit=false;}
   return;
  }
  while(n&&a.edit[n-1]==' ')a.edit[--n]=0;
  if(!n){flash(r,"Type an area name",now);return;}
 }else{
  if(!a.listed)return;
  if(a.dialog==Areas99::Pick){
   int step=(k==DOWN||k==RIGHT)-(k==UP||k==LEFT);
   if(step){
    for(int j=0;j<4;++j){
     r.slot=(r.slot+step+4)%4;
     if(a.occupied&(1<<r.slot))break;
    }
    a.since=now;return;
   }
   if(!a.saving&&(k=='n'||k=='N'||(!a.occupied&&k==13))){newArea99(r,now);return;}
   bool erase=!a.saving&&(k=='d'||k=='D');
   if(!erase&&k!=13)return;
   if(a.unreadable&(1<<r.slot)){flash(r,"Check microSD",now);return;}
   if(!(a.occupied&(1<<r.slot))){flash(r,"No saved area",now);return;}
   if(erase){dialog99(r,Areas99::DeleteArea,now);return;}
   if(a.saving||r.modified){
    dialog99(r,a.saving?Areas99::ReplaceArea:Areas99::DiscardArea,now);return;
   }
  }else if(k!=13)return;
 }
 a.submit=true;serviceAreas99(r,now);
}
