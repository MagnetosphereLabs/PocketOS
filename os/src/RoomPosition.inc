static void predict911(State& r){
 auto& m=r.monitor;
 uint32_t dt=m.measured-m.previous;
 if(!m.previous||dt>950){m.previous=0;return;}
 bool step=m.lastStep&&int32_t(m.measured-m.lastStep)>=-40&&int32_t(m.measured-m.lastStep)<=540;
 float span=std::clamp(.11f+dt*.0008f+(step?.46f:0.f),.16f,1.3f);
 auto pass=[&](int n,int rows,float meters,int stride){
  float scale=meters/((n-1)*span);
  int radius=std::clamp(int(2.5f/scale+.5f),1,n-1);
  uint16_t kernel[24];
  for(int j=0;j<=radius;j++)kernel[j]=uint16_t(256.f/(1.f+.5f*j*j*scale*scale));
  for(int line=0;line<rows;line++){
   uint8_t out[24]{};
   for(int i=0;i<n;i++){
    int peak=0;
    for(int j=std::max(0,i-radius);j<=std::min(n-1,i+radius);j++){
     int val=stride==1?r.cache[line][j]:r.cache[j][line];
     peak=std::max(peak,val*kernel[std::abs(i-j)]);
    }
    out[i]=uint8_t(peak>>8);
   }
   for(int i=0;i<n;i++)(stride==1?r.cache[line][i]:r.cache[i][line])=out[i];
  }
 };
 const auto& spanCm=r.map.path.p[2];
 pass(24,16,r.relative?5.f:std::max(1.f,spanCm.x*.01f),1);
 pass(16,24,r.relative?4.f:std::max(1.f,spanCm.y*.01f),0);
}

static bool selfPower911(const State& r,float* out){
 const auto& a=r.atlas;const auto& m=r.monitor;const auto& f=r.field;
 if(m.learning||m.fixes<2||m.lastFix!=m.measured||f.rx<0||m.spin>58.f)return false;
 float mass=0;int hits=0;
 for(int l=0;l<legs98;l++)for(int j=0;j<a.n[l];j++){
  const auto& p=a.point[l][j];
  int d2=distance98(f.rx,f.ry,p.x,p.y);
  if(d2>=50*50)continue;
  float w=p.trust*(1-d2/2500.f);
  for(int k=0;k<bands;k++){
   float q=p.spread.band(k);
   float floor=m.floor[k]/32.f;
   out[k]+=w*std::max(0.f,q*q-floor*floor);
  }
  mass+=w;hits++;
 }
 if(hits<2||mass<60)return false;
 for(int k=0;k<bands;k++)out[k]*=(1.4f+.012f*m.spin)/mass;
 return true;
}
