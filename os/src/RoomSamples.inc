static void feedBurst911(Route98& w,uint32_t t,uint32_t link,uint8_t fmt,
                         const int8_t* packet,int dbm){
 auto& v=w.samples;
 if(!packet||(v.after&&int32_t(t-v.after)<0)||(v.id&&v.last==t))return;
 v.feed(t,link,fmt,packet);
 if(v.n==1){w.dbSum=0;w.dbCount=0;}
 if(dbm>-128&&dbm<0&&w.dbCount<64){w.dbSum+=dbm;++w.dbCount;}
}
static void monitorFeed911(State& r,uint32_t t,uint32_t id,uint8_t fmt,
                            const int8_t* packet,int dbm,const sensors::Snapshot& s){
 auto& w=r.route;auto& a=r.monitor;auto& v=w.samples;
 feedBurst911(w,t,id,fmt,packet,dbm);
 if(v.n<9&&v.last-v.first<440)return;
 if(v.n<5||v.last-v.first<140||!w.dbCount){v.cut(t);return;}
 a.strength=int8_t(lroundf(float(w.dbSum)/w.dbCount));
 float g=s.ax*s.ax+s.ay*s.ay+s.az*s.az;
 if(g>.16f&&g<3.f&&std::isfinite(g))
  a.tilt=uint8_t(acosf(std::clamp(s.az/sqrtf(g),-1.f,1.f))/deg);
 const bool learn=r.page==Listening||a.learning;
 if(learn){

  if(!a.dbFrames)a.quietDb=a.strength;
  float delta=float(w.dbSum)/w.dbCount-a.quietDb;
  a.dbFrames=uint16_t(std::min(4096,int(a.dbFrames)+w.dbCount));
  a.quietDb+=std::clamp(delta,-9.f,9.f)*w.dbCount/a.dbFrames;
 }
 for(int k=0;k<bands;k++){
  float mean=float(v.sums[k])/v.n;
  a.mean[k]=int8_t(lroundf(mean));

  float power=std::max(0.f,float(v.squares[k])/v.n-mean*mean)*(1.f/64);
  a.power[k]=power;
  if(learn)a.block[k]+=power;
 }
 if(learn&&++a.inBlock==5){
  for(int k=0;k<bands;k++){
   a.sample[a.count%15][k]=uint8_t(std::min(255.f,32.f*sqrtf(a.block[k]/5)+.5f));
   a.block[k]=0;
  }
  a.inBlock=0;
  if(++a.count>=240)a.count=15;
 }
 a.measured=t;a.pending=true;v.cut(t);
}

static void finishQuiet911(Monitor911& a){
 if(a.inBlock&&a.count<15){
  for(int k=0;k<bands;k++)a.sample[a.count][k]=uint8_t(std::min(255.f,32.f*sqrtf(a.block[k]/a.inBlock)+.5f));
  ++a.count;
 }
 int n=std::min(15,int(a.count));
 for(int k=0;k<bands;k++){
  uint8_t row[15];
  if(n<4){a.floor[k]=a.scatter[k]=0;continue;}
  for(int i=0;i<n;i++)row[i]=a.sample[i][k];
  a.floor[k]=median(row,n);
  for(int i=0;i<n;i++)row[i]=uint8_t(std::abs(int(row[i])-a.floor[k]));
  a.scatter[k]=median(row,n);
 }
 a.pending=false;a.count=a.inBlock=0;a.learning=a.carry=false;
 a.fixes=0;a.lastFix=a.previous=a.lastStep=0;a.spin=0;
 std::fill_n(a.block,bands,0.f);
}
