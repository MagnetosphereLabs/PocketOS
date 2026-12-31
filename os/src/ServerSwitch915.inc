struct Change915 {
 unsigned slot;
 uint32_t since;
 bool activate,replace,stopped,committed;
 char target[hosts915::Limit+1];
};
static Change915* pendingHost=nullptr;
bool hostBusy(){return pendingHost!=nullptr;}
bool requestHost(unsigned slot,const char* target,bool activate){
 if(hostBusy()||slot>=hosts915::Slots||!target||!root||!root->ui||
    view().screen!=Servers||strnlen(target,hosts915::Limit+1)>hosts915::Limit)return false;
 if(root->call.stage||voice50::active()||root->parkedCall||contacts::busy()||
    contacts::control.waiting()||messageTrip.pending){toast("Finish current activity");return false;}
 auto next=new(std::nothrow) Change915{};
 if(!next){toast("Try again in a moment");return false;}
 next->slot=slot;next->activate=activate;next->since=now;
 next->replace=slot==hosts915::active()||activate;
 copy(next->target,sizeof next->target,target);
 pendingHost=next;root->failed=false;dirty=true;
 return true;
}
static void release915(){

 root->restore.batch.reset();root->restore.output.reset();
 root->info.reset();root->out.reset();root->posts.reset();
 for(auto& leaf:root->leaves)leaf.reset();
 contacts::state.reset();
}
static bool retired915(){
 for(auto& leaf:root->leaves)if(leaf.exists())return false;
 return !root->restore.batch.exists()&&!root->restore.output.exists()&&
  !root->info.exists()&&!root->out.exists()&&!root->posts.exists()&&!contacts::state.exists();
}
static void finish915(bool ok,const char* problem=nullptr){
 const auto slot=pendingHost->slot;
 const bool replace=pendingHost->replace;
 const bool stopped=pendingHost->stopped;
 delete pendingHost;pendingHost=nullptr;
 if(stopped)net50::resumeService();
 if(root&&root->ui&&app(page.p)&&view().screen==Servers){
  if(ok&&replace){
   auto& v=view();
   memset(&v,0,sizeof v);
   if(!net50::registered())inviteForm();
   else server915::done(v,hosts915::active(),true);
  }else server915::done(view(),slot,ok);
 }
 dirty=true;lastKey=now;
 if(problem)toast(problem);
}
static void tickHost915(){
 auto& task=*pendingHost;
 if(profile.full&&now-root->drawAt>=33){dirty=true;root->drawAt=now;}

 if(now-task.since<40)return;
 if(!task.replace){
  bool ok=hosts915::commit(task.slot,task.target,false);
  finish915(ok,ok?nullptr:"Cannot save server");return;
 }
 if(!task.stopped){
  if(contacts::state.exists()){
   if(!contacts::state.ready()){
    if(now-task.since>5000)finish915(false,"Address Book is busy");
    return;
   }
   auto& card=*contacts::state.get();
   if(card.modified||card.mode==contacts::TypingField){
    contacts::state.park();finish915(false,"Finish contact edit first");return;
   }
  }

  if(root->shot.phase.load()||root->changed){
   root->saveAt=now;flush();
   if(root->failed||now-task.since>10000){finish915(false,"Check message storage");return;}
   if(root->shot.phase.load()||root->changed)return;
  }
  if(root->receipt){net50::receipt(true);root->receipt=false;}
  if(!net50::stopService())return;
  task.stopped=true;
  root->flight=0;root->online=false;
 }
 if(!task.committed){
  if(!hosts915::commit(task.slot,task.target,task.activate)){
   finish915(false,"Cannot save server");return;
  }
  task.committed=true;
  root->pinned=root->loaded=root->indexed=false;
  root->messages=root->missed=0;
  contacts::control={};contacts::refreshProfiles=true;
  unreadNotice.clear();bannerRequest=0;requestOnHome=false;messageTrip={};
  if(deskNotice.kind!=DeskNotice::Charging)deskNotice={};
  else deskNotice.visiblePeer=deskNotice.visibleOrdinal=0;
  release915();
 }
 if(!retired915())return;

 root->restore.~Restore();new(&root->restore) Restore{};
 root->typing={};root->cue={};root->call={};
 root->owner=root->postPeer=root->sentAt=root->retryAt=root->saveAt=root->chirpAt=0;
 root->limit=root->lastIO=root->routePeer=root->linkPeer=root->reportPeer=root->invitation=0;
 root->route=List;root->postPage=-1;
 root->waiting=root->more=root->mailReminder=root->receipt=root->failed=false;
 root->deferred=root->parkedCall=root->readsPending=false;
 root->shot.bit=0;root->shot.ok=false;root->shot.bytes=0;
 memset(root->shot.path,0,sizeof root->shot.path);
 memset(root->trail,0,sizeof root->trail);
 finish915(true);
}
