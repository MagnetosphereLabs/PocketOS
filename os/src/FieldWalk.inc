static constexpr uint8_t routeX98[]={0,255,255,0,0,255};
static constexpr uint8_t routeY98[]={0,0,255,255,0,255};
static constexpr int lastWalk911=4;
#include "RoomSamples.inc"
static void startLeg98(State& r,int leg,uint32_t now){
 new(&r.route) Route98{};
 auto& w=r.route;w.leg=leg;w.started=w.stride.start=now;
 w.samples.cut(now);
 if(r.archiving)log98::mark(now,leg);
}
static void survey98(State& r,uint32_t now){
 new(&r.atlas) Atlas{};new(&r.field) Field98{};
 r.atlas.session=now?now:1;r.disk=0;r.canSave=false;r.readyPending=false;r.queueSave=r.partialLog=false;
 r.archiving=true;log98::start(now,r.atlas.session);
 startLeg98(r,0,now);
}
static void endJournal98(State& r,bool keep){
 if(r.archiving)log98::finish(keep);
 r.archiving=false;
}
static void walkMotion98(State& r,const sensors::Snapshot& s,uint32_t now,bool gap){
 auto& w=r.route;uint32_t dt=w.prev?now-w.prev:0;w.prev=now;
 float mag2=s.ax*s.ax+s.ay*s.ay+s.az*s.az;
 float spin=s.gx*s.gx+s.gy*s.gy+s.gz*s.gz;
 if(gap||dt>160||!s.available||!std::isfinite(mag2)||!std::isfinite(spin)||
    mag2<.16f||mag2>3.f||spin>490000){
  w.gap=true;w.stride.gap();return;
 }
 float mag=sqrtf(mag2),x=s.ax/mag,y=s.ay/mag,z=s.az/mag;

 float up=s.upX*s.upX+s.upY*s.upY+s.upZ*s.upZ;
 if(s.calibrated&&up>.81f&&up<1.21f){
  float k=1.f/sqrtf(up);x=s.upX*k;y=s.upY*k;z=s.upZ*k;
 }
 float yaw=-(s.gx*x+s.gy*y+s.gz*z);
 if(fabsf(yaw)>2.f)w.heading=turn(w.heading+yaw*(dt*.001f));
 w.spin=std::max(w.spin,sqrtf(spin));
 w.tilt=acosf(std::clamp(z,-1.f,1.f))/deg;

 float vertical=x*s.ax+y*s.ay+z*s.az;
 float gait=.75f*mag+.25f*vertical;
 if(w.stride.step(now,gait)){
  w.dx+=cosf(w.heading*deg);w.dy+=sinf(w.heading*deg);
 }
}
static void merge99(Route98& w,Probe98* points,int to,int from){
 auto& x=w.moments[to];auto& y=w.moments[from];
 auto& p=points[to];const auto& q=points[from];

 for(auto* a:{&x,&y})if(a->count>1000000u){
  for(int k=0;k<bands;k++){a->total[k]/=2;a->energy[k]*=.5f;}
  a->count/=2;
 }
 const unsigned n=x.count+y.count;if(!n)return;
 float share=float(y.count)/n;
 auto blend=[&](int a,int b){return int(lroundf(a+share*(b-a)));};
 p.trust=uint8_t(blend(p.trust,q.trust));p.tilt=uint8_t(blend(p.tilt,q.tilt));
 p.rssi=int8_t(blend(p.rssi,q.rssi));p.turn=std::max(p.turn,q.turn);
 p.spread={};p.spread.bytes[6]=uint8_t(std::min(15u,n)<<4);
 for(int k=0;k<bands;k++){
  x.total[k]+=y.total[k];x.energy[k]+=y.energy[k];
  p.mean[k]=int8_t(std::clamp(int(lroundf(float(x.total[k])/n)),-128,127));
  p.spread.encode(k,sqrtf(x.energy[k]/n)*.125f);
 }
 x.count=n;

 if(to){
  auto& a=w.path[to];auto& b=w.path[from];
  auto lo=std::min(a.time,b.time);
  a.time=lo+uint32_t((a.time-lo)*(1-share)+(b.time-lo)*share+.5f);
  a.x+=(b.x-a.x)*share;a.y+=(b.y-a.y)*share;
  a.step=uint8_t(blend(a.step,b.step));
 }
}
static void sample98(State& r,uint32_t now){
 auto& w=r.route;auto& v=w.samples;auto& a=r.atlas;
 const int l=w.leg;
 if(l>=legs98||!v.n)return;
 int strength=w.dbCount?int(lroundf(float(w.dbSum)/w.dbCount)):r.dbm;
 if(!a.link||a.link!=v.id||v.fmt!=a.format||strength<=-128||strength>=0||
    v.n<5||v.last-v.first<140||int32_t(now-v.last)>145){v.cut(now);return;}
 Probe98 p{};
 Moments99 pool{};pool.count=v.n;
 for(int k=0;k<bands;k++){
  pool.total[k]=v.sums[k];
  float avg=float(v.sums[k])/v.n;
  pool.energy[k]=std::max(0.f,float(v.squares[k])-avg*v.sums[k]);
  p.mean[k]=int8_t(lroundf(avg));
 }
 auto mid=v.first+(v.last-v.first)/2;
 p.spread=v.take(now,r.map);
 if(!p.spread.quality())return;
 p.rssi=int8_t(strength);
 p.tilt=uint8_t(std::clamp(int(w.tilt),0,180));
 p.turn=uint8_t(std::min(255,int(w.spin)));
 float weight=std::min(1.f,p.spread.quality()/8.f)/(1.f+.0035f*p.turn);
 p.trust=uint8_t(std::clamp(int(255*weight),32,255));w.spin=0;
 auto& n=a.n[l];auto q=a.point[l];
 if(n==perLeg98){

  int remove=1;float best=1.e19f;
  for(int j=1;j+1<n;j++){
   float diff=0;
   for(int k=0;k<bands;k++){
    diff+=std::abs(2*q[j].mean[k]-q[j-1].mean[k]-q[j+1].mean[k])*.025f;
    diff+=fabsf(2*q[j].spread.band(k)-q[j-1].spread.band(k)-q[j+1].spread.band(k))*.15f;
   }
   float span=float(w.path[j+1].time-w.path[j-1].time);
   float cost=(span+100.f)*(1.f+std::min(2.f,diff/bands))*(.65f+q[j].trust*.002f);
   if(cost<best){best=cost;remove=j;}
  }
  auto gapCost=[&](int j){
   float delta=0;
   for(int k=0;k<bands;k++)delta+=std::abs(q[remove].mean[k]-q[j].mean[k])*.125f+
     fabsf(q[remove].spread.band(k)-q[j].spread.band(k));
   auto x=w.path[j].time,y=w.path[remove].time;
   return (100.f+std::max(x,y)-std::min(x,y))*(1+delta/bands);
  };
  int near=gapCost(remove-1)<=gapCost(remove+1)?remove-1:remove+1;
  merge99(w,q,near,remove);
  for(int j=remove;j+1<n;j++){
   w.path[j]=w.path[j+1];q[j]=q[j+1];w.moments[j]=w.moments[j+1];
  }
  n--;
 }
 w.path[n]={mid-w.started,w.dx,w.dy,w.stride.steps};
 w.moments[n]=pool;q[n++]=p;
}

static void feed98(State& r,uint32_t t,uint32_t id,uint8_t fmt,const int8_t* packet,
                   int dbm,const sensors::Snapshot& s){
 r.window.feed(t,id,fmt,packet);
 if((r.page==Watching||r.page==Listening)&&r.fitted&&r.quickMap&&
    r.link==id&&r.format==fmt&&r.map.matches(id,fmt)){
  monitorFeed911(r,t,id,fmt,packet,dbm,s);
 }
 bool walking=r.page==QuickWalk||r.page==Traverse;
 if(!walking&&!r.archiving)return;
 if(r.page==Cancel)return;
 auto& a=r.atlas;auto& w=r.route;
 if(!id||!fmt||(r.map.csiFmt&&fmt!=r.map.csiFmt)||(r.map.link&&id!=r.map.link)||int32_t(t-w.started)<0)return;
 if(!a.link){a.link=id;a.format=fmt;}
 if(id!=a.link||fmt!=a.format)return;
 if(r.archiving)log98::append(t,walking?w.leg:r.page==Listening?9:8,w.stride.steps,dbm,packet,s);
 if(!walking||w.leg>=legs98)return;
 if(!r.map.link)r.map.link=id;
 if(!r.map.csiFmt)r.map.csiFmt=fmt;
 a.frames++;if(a.accepted[w.leg]<65535)a.accepted[w.leg]++;
 feedBurst911(w,t,id,fmt,packet,dbm);
 if(w.samples.n>=9||w.samples.last-w.samples.first>=440)sample98(r,t);
}
static void closeLeg98(State& r,uint32_t now){
 auto& w=r.route;auto& a=r.atlas;const int l=w.leg;
 if(l>lastWalk911)return;

 auto& v=w.samples;
 if(v.n&&(v.n<5||v.last-v.first<140)&&a.n[l]&&v.id==a.link&&v.fmt==a.format&&
    v.first-w.started-w.path[a.n[l]-1].time<680&&int32_t(now-v.last)<=145){
  int j=a.n[l]-1;auto& q=a.point[l][j];auto& group=w.moments[j];
  unsigned n=group.count+v.n;
  float share=float(v.n)/n;
  if(w.dbCount)q.rssi=int8_t(lroundf(q.rssi+share*(float(w.dbSum)/w.dbCount-q.rssi)));
  q.spread={};q.spread.bytes[6]=uint8_t(std::min(15u,n)<<4);
  for(int k=0;k<bands;k++){
   float mean=float(v.sums[k])/v.n;
   float gap=mean-float(group.total[k])/group.count;
   group.energy[k]+=std::max(0.f,float(v.squares[k])-mean*v.sums[k])+gap*gap*share*group.count;
   group.total[k]+=v.sums[k];
   q.mean[k]=int8_t(lroundf(float(group.total[k])/n));
   q.spread.encode(k,sqrtf(group.energy[k]/n)*.125f);
  }
  group.count=n;v.cut(now);
 }
 sample98(r,now);
 float dx=int(routeX98[l+1])-routeX98[l],dy=int(routeY98[l+1])-routeY98[l];
 const float len2=w.dx*w.dx+w.dy*w.dy;
 const float side=std::max(1.f,float(r.map.path.p[2].x))/std::max(1.f,float(r.map.path.p[2].y));
 bool guided=l>=4&&!w.gap&&w.stride.steps>=3&&len2>.40f*w.stride.steps*w.stride.steps;
 float span=std::max(1u,now-w.started);
 const float steps=w.stride.steps;
 float prev=0;
 for(int j=0;j<a.n[l];j++){
  auto& q=a.point[l][j];auto& path=w.path[j];
  float t=std::clamp(path.time/span,0.f,1.f);

  float f=steps>=2?.28f*t+.72f*path.step/steps:t,sideways=0;
  if(guided){
   float along=(path.x*w.dx+path.y*w.dy)/len2;
   float off=(w.dx*path.y-w.dy*path.x)/len2;
   f=.45f*f+.55f*along;
   sideways=std::clamp(off,-.2f,.2f)*.75f;
  }
  f=prev=std::clamp(f,prev,1.f);
  float x=routeX98[l]+dx*f-dy*sideways/std::clamp(side,.4f,2.5f);
  float y=routeY98[l]+dy*f+dx*sideways*std::clamp(side,.4f,2.5f);
  q.x=uint8_t(std::clamp(int(lroundf(x)),0,255));
  q.y=uint8_t(std::clamp(int(lroundf(y)),0,255));
  if(w.gap||steps<2)q.trust=uint8_t(q.trust*3/4);
 }
 a.completed=l+1;
}
static void startAcross98(State& r,int leg,uint32_t now){
 startLeg98(r,leg,now);go(r,Traverse,now);
}
static void endAcross98(State& r,uint32_t now,bool mark){
 int leg=r.route.leg;
 if(mark){
  closeLeg98(r,now);

 }else if(leg<legs98){

  r.atlas.n[leg]=0;
 }
 go(r,Summary,now);r.autoWatch=r.map.matches(identity(),format());
 r.cacheLayer=0;r.modified=true;
 if(r.archiving)log98::mark(now,8);
 if(!r.autoWatch||!r.archiving){endJournal98(r,true);r.queueSave=r.atlas.count()>0;}
}
