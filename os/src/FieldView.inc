static void fieldView(State& r,ui::Scene& s,uint32_t now){
 using namespace ink;
 const auto& f=r.field;
 const bool carry=r.monitor.carry;
 const bool moving=r.csi&&r.active;
 const bool located=moving&&f.px>=0&&f.py>=0;

 int w=23,h=15;
 const int spanX=r.map.path.p[2].x,spanY=r.map.path.p[2].y;
 if(!r.relative&&spanX>0&&spanY>0){
  if(spanX*h>spanY*w)h=std::clamp((spanY*w+spanX/2)/spanX,9,15);
  else w=std::clamp((spanX*h+spanY/2)/spanY,12,23);
 }
 const int col=(28-w)/2,row=(17-h)/2;
 const int x0=3+5*col,y0=27+5*row;
 auto pixel=[&](int u,int v)->sigplot::Point{
  return {uint8_t(x0+(std::clamp(u,0,255)*5*w+127)/255),
          uint8_t(y0+(std::clamp(v,0,255)*5*h+127)/255)};
 };
 sigplot::Room plot{};
 plot.layer=2;plot.corners=4;
 plot.corner[0]=pixel(0,0);plot.corner[1]=pixel(255,0);
 plot.corner[2]=pixel(255,255);plot.corner[3]=pixel(0,255);

 if(moving){
  for(int j=0;j<=h;++j){
   int y=j*15*256/h,iy=std::min(14,y>>8),ty=y-iy*256;
   const auto& a=f.heat[iy];const auto& b=f.heat[iy+1];
   for(int i=0;i<=w;++i){
    int x=i*23*256/w,ix=std::min(22,x>>8),tx=x-ix*256;
    int top=a[ix]*(256-tx)+a[ix+1]*tx;
    int bottom=b[ix]*(256-tx)+b[ix+1]*tx;
    int level=(top*(256-ty)+bottom*ty+32768)>>16;
    plot.heat[row+j][col+i]=uint8_t(std::max(3,level));
   }
  }
 }
 const bool receiver=f.rx>=0&&f.ry>=0;
 if(receiver)plot.base=pixel(f.rx,f.ry);
 sigplot::draw(s,plot);

 if(located){
  const auto p=pixel(f.px,f.py);
  for(int i=std::clamp(int(f.tail),0,8)-1;i>=0;--i){
   auto q=pixel(f.trail[i][0],f.trail[i][1]);
   if(std::abs(int(q.x)-p.x)+std::abs(int(q.y)-p.y)<5)continue;
   s.dot(q.x,q.y,1,ui::mix(rgb(0x512e56),warm,15-2*i));
  }

  int phase=int(now%1280u)/5;
  int extent=std::min({5+4*std::clamp(int(f.radius),1,6),int(p.x)-3,
                       142-int(p.x),int(p.y)-27,112-int(p.y)});
  if(extent>5){
   int radius=5+(phase*(extent-5)+127)/255;
   s.arc(p.x,p.y,radius,1,0,360,ui::mix(warm,rgb(0x784065),phase/18));
  }
  s.dot(p.x,p.y,4,night);
  s.dot(p.x,p.y,3,ui::mix(warm,rgb(0xffec97),std::abs(phase-128)/9));
  s.dot(p.x,p.y,1,night);
 }
 if(receiver){
  auto marker=plot.base;
  s.dot(marker.x,marker.y,3,night);s.dot(marker.x,marker.y,2,blue);
  if(!moving)s.arc(marker.x,marker.y,4+int((now/310)%3),1,0,360,ui::mix(blue,night,8));
 }
 s.box(144,30,1,79,grid);
 const char* detail=!r.csi?"Waiting":!moving?"No motion":"Area unclear";
 if(located||(carry&&receiver)){
  static constexpr const char* areas[]={
   "Upper left","Top","Upper right","Left","Center","Right","Lower left","Bottom","Lower right"};
  int x=std::clamp(located?f.px:f.rx,0,255)*3/256,y=std::clamp(located?f.py:f.ry,0,255)*3/256;
  detail=areas[y*3+x];
 }
 if(carry&&!located&&!receiver)detail=r.csi?"Locating":"Waiting";
 s.text(151,36,carry&&!located?"You":!r.csi?"No data":moving?"Motion":"Quiet",ui::Bold,
        carry&&!located?blue:!r.csi?muted:moving?warm:green,85);
 s.text(151,54,detail,ui::Mini,located?ice:muted,85);
 char level[16];
 if(r.monitor.learning)snprintf(level,sizeof level,"%d s",std::max(0,26-r.quiet-r.check));
 else if(carry)std::strcpy(level,located?"Change":"Tracking");
 else if(r.csi)snprintf(level,sizeof level,"Level %d",std::clamp(int(r.level),0,100));
 else std::strcpy(level,"Level --");
 s.text(151,73,level,ui::Mini,ice,58);
 s.text(232,73,"20s",ui::Mini,muted,22,2);

 s.box(151,84,81,25,rgb(0x0c192a),3);
 const auto& history=r.history;
 for(int i=0;i<std::min(20,int(history.count));++i){
  const auto& q=history.ago(i);
  if(q.zone==History::Gap)continue;
  int v=std::min(100,int(q.score[2]));
  int height=1+(20*v+50)/100;
  s.box(228-i*4,107-height,3,height,ui::mix(blue,warm,15*v/100),1);
 }
}
