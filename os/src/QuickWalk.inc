static bool quickRelative(const Map& m){
 const auto& p=m.path;
 return p.n==4&&p.square&&p.leg[sides-1].yaw==0x5157&&p.leg[sides-1].length==0x524c;
}
static void startQuickWalk(State& r,uint32_t now){
 r.areas={};
 const bool feet=r.map.feet;
 new(&r.map) Map{};r.map.feet=feet;
 r.fitted=r.modified=r.relative=r.walking=false;
 r.fit=Good;r.cacheLayer=0;r.press=0;
 r.walk={};r.walk.start=now;r.tip={};
 r.link=identity();r.stamp=stamp();r.display=now-360;
 r.window.cut(now);std::fill_n(r.fingerprint,samples-8,0u);
 survey98(r,now);go(r,QuickWalk,now);
}

static void quickReading(State& r,int dbm,uint32_t now,bool corner){
 auto& m=r.map;
 const uint32_t at=stamp(),link=identity(),elapsed=at-r.walk.start;
 if(!link||(m.link&&link!=m.link)||dbm>=0||dbm<=-128||r.stamp==at||
    now-at>500||elapsed>now-r.walk.start||(!corner&&now-r.display<360))return;
 if(m.count>=samples-8){
  int drop=-1,lowest=0;
  for(int i=1;i+1<m.count;++i){
   const auto& a=m.sample[i-1];const auto& b=m.sample[i];const auto& c=m.sample[i+1];
   if(a.edge!=b.edge||b.edge!=c.edge)continue;
   const uint32_t span=r.times[i+1]-r.times[i-1];
   int gap=int(std::min(60000u,span));
   int cost=gap+120*std::min(24,std::abs(2*int(b.rssi)-a.rssi-c.rssi));

   if(b.csi.quality()){
    bool left=a.csi.quality(),right=c.csi.quality();
    if(!left&&!right)cost+=2600;
    else{
     float estimate=left?a.csi.level():c.csi.level();
     if(left&&right&&span)
      estimate+=(c.csi.level()-estimate)*float(r.times[i]-r.times[i-1])/span;
     cost+=240+int(400.f*std::min(6.f,fabsf(b.csi.level()-estimate)));
    }
   }
   if(drop<0||cost<lowest){drop=i;lowest=cost;}
  }
  if(drop<0)return;
  for(int i=drop;i+1<m.count;++i){
   m.sample[i]=m.sample[i+1];r.times[i]=r.times[i+1];r.fingerprint[i]=r.fingerprint[i+1];
  }
  --m.count;
 }
 r.display=now;r.stamp=at;m.link=link;
 r.times[m.count]=elapsed;
 m.sample[m.count++]={r.tip,int8_t(dbm),0,1,m.path.n,r.walk.steps,r.window.take(now,m)};
 r.fingerprint[m.count-1]=r.window.shape;
}
static void tickQuickWalk(State& r,const sensors::Snapshot& s,uint32_t now,int dbm,bool gap){
 if(r.page!=QuickWalk||r.map.path.n>=4)return;
 auto& w=r.walk;
 if(gap||!s.available)w.gap();
 else if(w.step(now,sqrtf(s.ax*s.ax+s.ay*s.ay+s.az*s.az)))pointTip(r);
 quickReading(r,dbm,now,false);
}
static void markQuickWalk(State& r,uint32_t now){
 auto& m=r.map;auto& p=m.path;auto& w=r.walk;
 if(r.page!=QuickWalk||p.n>=4)return;
 quickReading(r,r.dbm,now,true);closeLeg98(r,now);
 r.window.cut(now);
 const int edge=p.n;

 const uint32_t span=std::max(1u,now-w.start);
 for(int i=int(m.count)-1;i>=0&&m.sample[i].edge==edge;--i){
  auto& q=m.sample[i];
  float progress=r.times[i]/float(span);
  if(w.steps>=2)progress=(progress+2.f*q.step/w.steps)/3.f;
  q.step=uint8_t(std::clamp(int(lroundf(progress*255)),0,255));
 }
 static constexpr int16_t directions[4]={0,900,1800,-900};
 p.leg[edge]={directions[edge],0,w.steps};
 auto a=p.p[edge];
 int cm=w.steps*p.stride;
 p.p[edge+1]=point(a.x+(edge==0?cm:edge==2?-cm:0),
                    a.y+(edge==1?cm:edge==3?-cm:0));
 r.tip=p.p[++p.n];w={};w.start=now;
 if(p.n<4){
  w.heading=directions[p.n]*.1f;startLeg98(r,p.n,now);
  go(r,QuickWalk,now);
  return;
 }

 p.stride/=2;
 for(int axis=0;axis<2;++axis){
  int a=p.leg[axis].steps,b=p.leg[axis+2].steps;
  const int count=a&&b?a+b:2*std::max(a,b);
  if(count<4||a==80||b==80||
     (a&&b&&std::abs(a-b)>std::max(2,count/4)))r.relative=true;
  p.leg[axis].steps=p.leg[axis+2].steps=uint8_t(count);
 }
 if(r.relative){

  for(int i=0;i<4;i++)p.leg[i].steps=12;
  p.leg[sides-1]={0x5157,0x524c,0};
 }
 for(int i=0;i<m.count;++i){
  auto& q=m.sample[i];
  q.step=uint8_t((int(q.step)*p.leg[q.edge].steps+127)/255);
 }
 if(!r.relative)p.leg[sides-1]={0x5157,0x4553,0};
 r.fit=p.trace(true);m.project();r.tip={};r.fitted=true;changed(r);
 if(r.atlas.frames&&m.matches(identity(),format()))startAcross98(r,4,now);
 else{endJournal98(r,r.atlas.frames!=0);go(r,Summary,now);r.autoWatch=m.profiles()>0;r.queueSave=r.atlas.count()>0;}
}
