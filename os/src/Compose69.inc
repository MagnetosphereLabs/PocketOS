struct Compose69 {
 enum Step : B { Lookup, Pin, Verify, Generate, Agree, Prepared };
 struct Work {
  Step step=Lookup;
  U peer=0,started=0,epoch=0,bytes=0;
  B packet[130+65+72]{},point[65]{};
  Scalar67 scalar,shared;
  Secret auth;

  __attribute__((noinline)) bool advance(const Identity& me,const Secret& contact){
   switch(step){
   case Pin:
    if(contact.peer==peer)auth=contact;
    if(!auth.set(peer,packet,me,true))return false;
    step=Verify;return true;
   case Verify:
    if(!verifyInbox(peer,epoch,packet,packet+130,bytes-130))return false;
    step=Generate;return true;
   case Generate:{
    Pair p;
    if(!p.create(scalar.b)||!p.pub(point))return false;
    step=Agree;return true;
   }
   case Agree:{
    Pair p;
    if(!p.load(scalar.b)||!p.agree(packet+130,shared.b))return false;
    clear(scalar.b,sizeof scalar.b);
    step=Prepared;return true;
   }
   default:return false;
   }
  }
 };
 static_assert(sizeof(Work)<=456,"bounded private composition");
 Work* w=nullptr;
 U serial=0,wanted=0,edited=0,last=0;
 Compose69()=default;
 Compose69(const Compose69&)=delete;
 Compose69& operator=(const Compose69&)=delete;
 ~Compose69(){discard();}
 void discard(){
  delete w;w=nullptr;wanted=0;
 }
 void hint(U peer,bool active,U now){
  if(active){
   if(w&&w->peer!=peer)discard();
   wanted=peer;edited=now;
  }else if(wanted==peer){

   wanted=0;edited=now;
  }
 }
 void expire(U now){
  if(w&&(now-w->started>=12000||(!wanted&&now-edited>=300)))discard();

  if(wanted&&now-edited>=4200)discard();
 }
 static bool room(){
  constexpr auto caps=MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT;
  return heap_caps_get_free_size(caps)>=12*1024&&heap_caps_get_largest_free_block(caps)>=2048;
 }
 bool begin(U now){
  if(!wanted||w||(serial&&now-last<850))return false;
  if(!room()){wanted=0;return false;}
  w=new(std::nothrow) Work;
  if(!w){wanted=0;return false;}
  w->peer=wanted;w->started=last=now;
  if(!++serial)++serial;
  return true;
 }
 bool matches(U peer,U tag)const{
  return w&&w->step==Lookup&&peer==w->peer&&tag==serial;
 }
 void response(const Wire& h,const B* d,size_t n){
  if(!matches(h.peer,h.id))return;
  if(h.kind!=Key||!h.aux||n<130+65+8||n>sizeof w->packet){discard();return;}
  memcpy(w->packet,d,n);w->bytes=n;w->epoch=h.aux;w->step=Pin;
 }
 bool idle(const Identity& me,const Secret& contact){
  if(!wanted||!w||w->step==Lookup||w->step==Prepared)return false;
  if(!room()||!w->advance(me,contact))discard();
  return true;
 }

 bool take(const Identity& me,const Command& c,SessionKeys& keys){
  const bool used=finish(me,c,keys);
  discard();
  return used;
 }
private:
 __attribute__((noinline)) bool finish(const Identity& me,const Command& c,SessionKeys& keys){
  if(!w||!c.local||c.op!=Text||w->peer!=c.peer||w->step==Lookup)return false;
  while(w->step!=Prepared){
   if(!w->advance(me,keys.friendKey))return false;
   ntls50yield();
  }
  if(!w->auth.set(c.peer,w->packet,me,true))return false;
  Secret post;
  if(!finish67(w->shared.b,w->auth,Text,me.uid,c.peer,c.local,w->epoch,post)||
     !keys.box.wrap(true,Text,me.uid,c.peer,c.local,keys.senderWrap+65,post))return false;
  keys.epoch=w->epoch;keys.messageKey=post;keys.friendKey=w->auth;
  memcpy(keys.senderWrap,w->point,sizeof w->point);
  return true;
 }
};
