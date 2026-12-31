static void moveFix911(State& r,uint32_t now){
 auto& m=r.monitor;auto& f=r.field;
 int x=0,y=0,width=0;
 if(!match98(r,true,x,y,width)){
  m.fixes=0;
  if(int32_t(now-m.lastFix)>1100)f.rx=f.ry=-1;
  return;
 }
 if(!m.fixes||m.measured-m.lastFix>960||distance98(m.x,m.y,x,y)>72*72){
  m.fixes=1;m.x=x;m.y=y;
 }else{
  m.x=(m.x+2*x+1)/3;m.y=(m.y+2*y+1)/3;
  m.fixes=uint8_t(std::min(5,int(m.fixes)+1));
 }
 m.lastFix=m.measured;
 if(m.fixes>=2){f.rx=m.x;f.ry=m.y;}
 else if(f.rx>=0&&distance98(f.rx,f.ry,x,y)>80*80)f.rx=f.ry=-1;
}
static void moveStart911(State& r,DSP& d,uint32_t now){
 auto& a=r.monitor;
 a.carry=true;a.learning=false;a.votes=0;a.fixes=0;a.lastMove=now;a.lastStep=0;a.spin=0;
 a.previous=0;a.lastFix=0;a.pending=false;a.count=a.inBlock=0;
 std::fill_n(a.block,bands,0.f);
 r.route.samples.cut(now);r.route.stride={};r.route.stride.start=now;
 r.active=r.csi=r.readyPending=false;r.level=0;r.disturbed=0;
 miss98(r.field,true);
 d.gap();r.serial=d.serial;r.started=now;
}
static void roam911(State& r,DSP& d,const sensors::Snapshot& s,uint32_t now,float mag2,float spin){
 auto& a=r.monitor;auto& f=r.field;
 float dx=s.ax-a.lastX,dy=s.ay-a.lastY,dz=s.az-a.lastZ;
 a.lastX=s.ax;a.lastY=s.ay;a.lastZ=s.az;
 a.spin=std::max(a.spin,sqrtf(spin));
 if(r.route.stride.steps==80)r.route.stride.steps=0;
 bool step=r.route.stride.step(now,sqrtf(mag2));
 if(step)a.lastStep=now;
 bool moving=step||spin>45.f||fabsf(mag2-1)>.105f||dx*dx+dy*dy+dz*dz>.0028f;
 if(moving){
  if(a.learning)moveStart911(r,d,now);
  a.lastMove=now;
 }

 if(!a.learning&&now-a.lastMove>=3000){
  a.learning=true;a.dbFrames=0;r.quiet=r.check=0;a.votes=0;a.count=a.inBlock=0;a.pending=false;
  std::fill_n(a.block,bands,0.f);
  r.route.samples.cut(now);r.active=false;miss98(f,true);
  r.poseX=s.ax;r.poseY=s.ay;r.poseZ=s.az;r.poseYaw=s.heading;
  r.havePose=s.calibrated&&!s.unreliable;
  d.resetRoom();r.serial=0;r.started=now;
 }
 if(a.learning){
  float x=s.ax-r.poseX,y=s.ay-r.poseY,z=s.az-r.poseZ;
  if(x*x+y*y+z*z>.024f||d.unstable){moveStart911(r,d,now);return;}
  if(d.qualified){
   storeQuiet98(r,d);watchLive(r,d,now);
   return;
  }
  r.quiet=d.progress;r.check=d.checked;
 }
 bool second=d.serial!=r.serial;
 if(second){
  if(!d.valid||d.serial!=r.serial+1||a.learning){
   miss98(f,true);r.active=false;a.fixes=0;a.previous=0;a.votes=0;
  }else{

   bool hit=d.fast>a.fastLimit||d.slow>a.slowLimit;
   a.votes=uint8_t(((a.votes<<1)|int(hit))&7);
  }
  r.serial=d.serial;r.started=now;
 }
 if(int32_t(now-a.measured)>760||int32_t(now-a.measured)<-40){
  r.active=r.csi=false;f.rx=f.ry=-1;a.pending=false;a.fixes=0;a.previous=0;miss98(f,true);
 }else if(a.pending){
  a.pending=false;r.csi=true;
  if(!a.learning)moveFix911(r,now);

  r.active=!a.learning&&d.valid&&(a.votes&1)&&(a.votes&6);
  updateField98(r,d,now);
  r.active=f.px>=0;r.level=r.active?std::clamp(int(20*std::max(d.fast/std::max(.01f,a.fastLimit),
                                       d.slow/std::max(.01f,a.slowLimit))),1,100):0;
  a.spin=0;
 }
 if(second){
  r.model.scores[2]=uint8_t(r.level);
  r.history.add(now,r.active?int(History::Uncertain):int(History::Gap),r.model);
 }
}
