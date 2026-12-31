static Point nextReading(const State& r){
 const auto& m=r.map;const auto& p=m.path;
 Frame f(p);
 Point best=p.p[0];
 float high=-1;
 auto consider=[&](Point a){
  if(!p.inside(a))return;
  float gap=1.e10f;
  for(int i=0;i<m.count;i++)gap=std::min(gap,range2(a,m.sample[i].position));

  float clearance=1.e10f;
  for(int i=0;i<p.n;i++){
   Point u=p.p[i],v=p.p[i+1];
   float x=v.x-u.x,y=v.y-u.y;
   float t=std::clamp(((a.x-u.x)*x+(a.y-u.y)*y)/std::max(1.f,x*x+y*y),0.f,1.f);
   float dx=a.x-u.x-x*t,dy=a.y-u.y-y*t;
   clearance=std::min(clearance,dx*dx+dy*dy);
  }
  float rank=m.count?gap*(.05f+.95f*std::min(1.f,clearance/1225.f)):clearance;
  if(rank>high){best=a;high=rank;}
 };
 const float dx=(f.xmax-f.xmin)/13.f,dy=(f.ymax-f.ymin)/13.f;
 consider(f.world(72,69));
 for(int y=0;y<13;y++)for(int x=0;x<13;x++)
  consider(point(f.xmin+(x+.5f)*dx,f.ymin+(y+.5f)*dy));

 if(high<=0)for(int i=0;i<p.n;i++){
  auto a=p.p[i],b=p.p[i+1];
  consider(a);consider(point(.5f*(a.x+b.x),.5f*(a.y+b.y)));
 }
 for(int pass=0;pass<2;pass++){
  auto a=best;float scale=pass?.0625f:.25f;
  for(int j=-2;j<=2;j++)for(int i=-2;i<=2;i++)
   consider(point(a.x+dx*i*scale,a.y+dy*j*scale));
 }
 return best;
}

static void insights(State& r,ui::Scene& s,uint32_t now){
 using namespace ink;
 const auto& m=r.map;const auto& p=m.path;
 Frame f(p);sigplot::Room g{};
 g.layer=3;g.phase=uint8_t(now/5);
 for(int j=0;j<p.n;j++)g.corner[g.corners++]=f.screen(p.p[j]);
 int high=-1,low=-1,steady=-1,swing=-1,rank=-1024;
 for(int i=0;i<m.count;i++){
  const auto& a=m.sample[i];
  g.sample[g.samples++]=f.screen(a.position);
  if(high<0||a.rssi>m.sample[high].rssi)high=i;
  if(low<0||a.rssi<m.sample[low].rssi)low=i;
  if(a.count<7)continue;

  int score=int(a.rssi)-2*a.mad;
  if(score>rank||(score==rank&&steady>=0&&a.mad<m.sample[steady].mad)){
   steady=i;rank=score;
  }
  if(swing<0||a.mad>m.sample[swing].mad)swing=i;
 }
 int pick=r.row==2?swing:r.row==1?steady:high;
 if(pick>=0){
  g.zone[0]=g.sample[pick];g.score[0]=200;g.zones=1;
  g.winner=r.row==2?-1:0;
  if(r.row==0&&high!=low){
   g.zone[1]=g.sample[low];g.score[1]=165;g.zones=2;
  }
 }
 sigplot::draw(s,g);
 s.box(144,30,1,79,grid);
 auto line=[&](int y,const char* msg,ui::Color c,bool bold=false){
  auto face=bold&&ui::width(msg,ui::Bold)<=85?ui::Bold:ui::Mini;
  s.text(151,y,msg,face,c,85);
 };
 if(pick<0){
  line(37,m.count?"Walk data":"Room ready",ice);
  line(58,"Add a point",green);
  line(79,"to compare",muted);
  line(98,m.count?"stability":"reception",muted);
  return;
 }
 auto pin=[&](int i,ui::Color c){
  auto a=g.sample[i];
  s.dot(a.x,a.y,4,night);s.dot(a.x,a.y,3,c);s.dot(a.x,a.y,1,night);
 };
 const auto& a=m.sample[pick];
 char b[30];
 if(!r.row&&m.count>1){
  int change=a.rssi-m.sample[low].rssi;
  if(change)pin(low,blue);
  pin(high,green);
  line(36,"Difference",muted);
  snprintf(b,sizeof b,"%d dB",change);line(54,b,ice,true);
  snprintf(b,sizeof b,"High %d",a.rssi);line(76,b,green);
  snprintf(b,sizeof b,"Low %d",m.sample[low].rssi);line(97,b,blue);
 }else{
  pin(pick,r.row==2?warm:green);
  snprintf(b,sizeof b,"Point %d",pick+1);line(36,b,muted);
  if(r.row==2){
   snprintf(b,sizeof b,"%d dB",a.mad);line(54,b,warm,true);
   line(76,"Typical drift",ice);
   snprintf(b,sizeof b,"%d dBm",a.rssi);line(97,b,muted);
  }else{
   snprintf(b,sizeof b,"%d dBm",a.rssi);line(54,b,green,true);
   if(a.count>=7){
    snprintf(b,sizeof b,"%d dB spread",a.mad);line(76,b,ice);
    snprintf(b,sizeof b,"%d readings",a.count);line(97,b,muted);
   }else{
    line(76,"One point",ice);line(97,"Add another",muted);
   }
  }
 }
}
