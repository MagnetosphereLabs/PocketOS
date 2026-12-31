static void restoreDrop(uint32_t delay=0){
 auto& r=root->restore;
 r.batch.reset();r.output.reset();r.token=r.peer=0;r.publishing=false;
 r.retry=delay?now+delay:0;
}
static void restoreNext(){
 auto& r=root->restore;
 r.after=r.peer;restoreDrop();
}
static void restoreFailure(const char* message=nullptr){
 if(message&&!root->locked&&app(page.p))toast(message);
 restoreDrop(message?15000:1200);
}
static bool restoreWrite(RestoreBatch& b,const Post& row){
 if(b.count>=100)return true;
 auto& page=*root->restore.output.get();
 if(!b.count){
  b.at=row.at;
  copy(b.preview,sizeof b.preview,row.audio?"Voice message":row.body);
 }
 if(row.own)b.sent=std::max(b.sent,row.id);
 unsigned index=99-b.count++;
 page.rows[index%5]=row;
 if(index%5)return true;
 if(!save(page,'R',root->restore.peer,index/5))return false;
 memset(&page,0,sizeof page);return true;
}

static bool restoreMerge(RestoreBatch& b,Person& p,const Post* item){
 while(b.left&&b.count<100){
  Post* old=postAt(p,b.left-1);
  if(!old||!old->id)return false;
  if(item&&old->id<item->id)break;
  if(!restoreWrite(b,*old))return false;
  --b.left;
  if(item&&old->id==item->id)return true;
 }
 return !item||restoreWrite(b,*item);
}
static void restoreMail(const Log& row){
 auto& h=info();
 unsigned at=0;
 for(unsigned j=0;j<h.nlog;++j){
  auto& old=h.log[j];
  if(old.id==row.id&&old.peer==row.peer&&old.type>=Mailbox)return;
  if(old.at>row.at||(old.at==row.at&&old.id>row.id))at=j+1;
 }
 if(at>=RecentLimit)return;
 if(h.nlog<RecentLimit)++h.nlog;
 memmove(&h.log[at+1],&h.log[at],(h.nlog-at-1)*sizeof(Log));
 h.log[at]=row;changed();
}
static void restoreEvent(const net50::Event& e){
 auto& r=root->restore;
 if(!r.token||e.peer!=r.peer||e.local!=r.token)return;
 if(e.kind==net50::Error){
  if(!strcmp(e.text,"Friend approval needed")||!strcmp(e.text,"Contact unavailable")){
   restoreNext();return;
  }
  if(!strcmp(e.text,"Contact key changed")||!strcmp(e.text,"Unreadable message")){

   r.partial=true;
   if(!root->locked)toast(e.text);
   restoreNext();return;
  }
  restoreFailure();return;
 }
 if(e.kind==net50::Restored){
  r.token=0;
  auto p=person(e.peer,true);
  if(!p){restoreFailure("Can't load contacts");return;}
  if(p->recovered()){restoreNext();return;}
  if(*p->fingerprint&&strcmp(p->fingerprint,e.text)){
   r.partial=true;
   if(!root->locked)toast("Contact key changed");
   restoreNext();return;
  }
  bool wasHidden=p->relation!=Approved;
  if(wasHidden||strcmp(p->username,e.name)||!*p->fingerprint){
   p->relation=Approved;p->request=0;
   copy(p->username,sizeof p->username,e.name);
   copy(p->fingerprint,sizeof p->fingerprint,e.text);
   contacts::refreshProfiles=true;
   changed(p);
  }
  if(wasHidden&&p->unread)bulletin(*p,DeskNotice::Text);
  if(wasHidden)for(unsigned i=0;i<info().nlog;++i){
   auto& l=info().log[i];
   if(l.peer==p->id&&l.type==Mailbox&&l.unread){bulletin(*p,DeskNotice::Mail);break;}
  }
  if(!r.batch.ready()||!r.output.ready()){
   restoreDrop(900);native04::pressure(8192);return;
  }
  auto& b=*r.batch.get();
  b.before=UINT32_MAX;b.original=b.left=p->next;
  if(b.left>100)b.left=0;
  return;
 }
 auto p=person(r.peer);
 auto batch=r.batch.get();
 if(!p||p->relation!=Approved||!batch||p->next!=batch->original){
  restoreFailure();return;
 }
 auto& b=*batch;
 if(e.kind==net50::Archived){
  if(b.rowsIn==4||!e.id||e.retry>1||e.op<net50::Text||e.op>net50::Voicemail||
     (b.before!=UINT32_MAX&&e.id>=b.before)||
     (b.rowsIn&&e.id<=b.rows[b.rowsIn-1].id)){restoreFailure();return;}
  auto& row=b.rows[b.rowsIn++];
  row.id=e.id;row.at=e.time;row.own=e.retry;
  row.audio=e.op==net50::Text?0:e.op==net50::Voice?1:2;
  row.local=row.audio?unique():0;
  copy(row.body,sizeof row.body,e.text);
  return;
 }
 if(e.kind!=net50::Success||e.id!=(b.rowsIn?b.rows[0].id:0)||b.scanned+b.rowsIn>100){
  restoreFailure();return;
 }
 r.token=0;b.before=e.id;b.scanned+=b.rowsIn;
 for(unsigned n=b.rowsIn;n;--n){
  auto& row=b.rows[n-1];
  if(row.audio==2){
   if(b.mails<RecentLimit)b.mail[b.mails++]={p->id,row.id,row.at,row.local,
    uint32_t(std::clamp(atoi(row.body),1,60)),uint8_t(row.own?LeftMail:Mailbox),0,1};
  }else if(b.original<100&&!restoreMerge(b,*p,&row)){
   restoreFailure("Check message storage");return;
  }
 }
 bool last=b.rowsIn<4||b.scanned==100;
 b.rowsIn=0;
 if(!last)return;
 if(b.original<100&&(!restoreMerge(b,*p,nullptr)||
     (b.count%5&&!save(*r.output.get(),'R',p->id,(100-b.count)/5)))){
  restoreFailure("Check message storage");return;
 }

 for(unsigned j=0;j<b.mails;++j)restoreMail(b.mail[j]);
 r.publishing=true;
}
static void restoreStep(){
 auto& r=root->restore;
 if(!net50::connected()||root->call.stage||voice50::active()){
  if(r.peer)restoreDrop(300);
  return;
 }
 if(r.token){
  if(now-r.started>=16500)restoreFailure();
  return;
 }
 if(blank&&!r.peer)return;
 if((r.retry&&int32_t(now-r.retry)<0)||root->flight||root->receipt||
    root->shot.phase.load()||root->changed||net50::pending()||
    (root->ui&&app(page.p)&&view().busy))return;
 if(!r.initialized){
  if(!vault50::afterIdentityReset()){r.done=true;return;}
  if(!pin())return;
  uint32_t complete=0;
  if(!load(complete,'J',0,0,true)){restoreFailure("Check message storage");return;}
  if(!complete){
   const uint32_t building=~root->owner;
   if(!save(building,'J')){restoreFailure("Check message storage");return;}
  }
  r.initialized=true;
  if(complete==root->owner){r.done=true;return;}
 }
 if(!pin())return;
 if(!r.peer){
  if(!vault50::nextPeer(r.after,r.peer)){restoreFailure("Check stored contacts");return;}
  if(!r.peer){
   if(!r.partial&&!save(root->owner,'J')){restoreFailure("Check message storage");return;}
   r.done=true;dirty=true;return;
  }
  auto p=person(r.peer);
  if(r.peer==root->owner||(p&&p->recovered())){restoreNext();return;}
 }
 auto b=r.batch.get();
 if(b){
  auto p=person(r.peer);
  if(!p||p->relation!=Approved||p->next!=b->original){restoreFailure();return;}
  if(r.publishing){
   if(b->count>p->next){
    p->layout=uint8_t(128+(100-b->count)%100);
    p->next=b->count;p->at=b->at;p->sentThrough=std::max(p->sentThrough,b->sent);
    copy(p->preview,sizeof p->preview,b->preview);
    root->postPage=-1;
    if(root->ui&&view().peer==p->id)view().shown=0;
    changed(p);
   }
   restoreNext();return;
  }
 }
 uint32_t token=unique();
 if(!command(net50::History,r.peer,b?b->before:0,token)){r.retry=now+250;return;}
 r.started=now;r.token=token;r.retry=0;
}
