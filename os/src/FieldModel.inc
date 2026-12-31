static int cell98(int x,int n){return (x*(n-1)+127)/255;}
static int offset98(int x,int n){return (x*255+(n-1)/2)/(n-1);}
static bool support98(const Atlas& a){
 int sides=0,total=0;
 for(int i=0;i<legs98;++i){
  if(i<4&&a.n[i]>=2)++sides;
  total+=a.n[i];
 }

 return sides>=3&&total>=8;
}
static int distance98(int x,int y,int u,int v){
 return (x-u)*(x-u)+(y-v)*(y-v);
}

static float aboveFloor911(float energy,const Monitor911& m,int k){

 float quiet=(m.floor[k]+.75f*m.scatter[k])*(1.f/32);
 return sqrtf(std::max(0.f,energy-quiet*quiet));
}
static void metric99(const Atlas& a,Field98& f,const DSP& d,const Monitor911& m){
 float total=0,sum[bands]{},second[bands]{};
 for(int l=0;l<=legs98;l++)for(int j=0;j<a.size(l);j++){
  auto& p=a.probe(l,j);
  float w=(p.trust/255.f)/a.size(l);
  total+=w;
  for(int k=0;k<bands;k++){
   float q=p.spread.band(k);float t=std::min(6.f,aboveFloor911(q*q,m,k));
   sum[k]+=w*t;second[k]+=w*t*t;
  }
 }
 total=std::max(total,.01f);
 for(int k=0;k<bands;k++){
  float avg=sum[k]/total;
  float sigma=sqrtf(std::max(0.f,second[k]/total-avg*avg));
  float floor=.18f+.03125f*(m.floor[k]+2*m.scatter[k])+std::min(3.f,d.noiseDb(k))+.25f*std::min(3.f,d.baselineDb(k));
  float quality=(.08f+sigma)/(.08f+sigma+floor+.35f*avg);
  f.weight[k]=uint8_t(std::clamp(int(35+220*quality),35,255));
 }
}

static float similarity99(const ::signal94::room::Profile& p,const Field98& f,
                           const float* v,float mean,float norm,float mass,const Monitor911& m){
 float sum=0,e=0,dot=0;
 for(int k=0;k<bands;k++){
  float q=p.band(k),b=aboveFloor911(q*q,m,k),w=f.weight[k]*(1.f/255);
  sum+=w*b;e+=w*b*b;dot+=w*b*v[k];
 }
 float var=e-sum*sum/mass;
 if(var<.003f*mass||var<.08f*e)return 0;
 return std::clamp((dot-sum*mean)/sqrtf(var*norm),0.f,1.f);
}
static void reference98(const DSP& d,int8_t* dst){
 for(int k=0;k<bands;k++){
  int sum=0;
  for(int t=0;t<4;t++)sum+=d.reference[4*k+t];
  dst[k]=int8_t(lroundf(.25f*sum));
 }
}
static float placement98(const Probe98& p,const int8_t* ref,int dbm,int tilt){
 float diff=0,weight=0;
 for(int k=0;k<bands;k++){
  float e=fabsf(float(ref[k]-p.mean[k]))*.125f;

  float w=1.f/(1.f+.5f*std::min(5.f,p.spread.band(k)));

  diff+=w*std::min(20.f,e<2?e*e:4.f*(e-1.f));weight+=w;
 }
 float d=diff/weight+.036f*std::min(25,std::abs(dbm-int(p.rssi)))+
  .003f*std::min(90,std::abs(tilt-int(p.tilt)));
 return 1.f/(1.f+.36f*d);
}
#include "RoomPosition.inc"

static void pool911(const Atlas& a,Field98& f){
 for(int row=0;row<16;row++){
  float support[24]{},sum[24]{},peak[24]{};
  int y=offset98(row,16);
  for(int l=0;l<=legs98;l++)for(int j=0;j<a.size(l);j++){
   const auto& p=a.probe(l,j);
   const int dy=y-p.y;
   if(std::abs(dy)>=72)continue;
   int mid=cell98(p.x,24);
   float score=f.weights[l*perLeg98+j]*(1.f/255);
   float quality=(.35f+.65f*p.trust/255.f)*(.6f+.4f*p.spread.quality()/15.f);
   for(int i=std::max(0,mid-7);i<=std::min(23,mid+7);i++){
    int dx=offset98(i,24)-p.x;
    float k=1.f-(dx*dx+dy*dy)*(1.f/5184);
    if(k<=0)continue;
    float w=quality*k*k;
    float v=w*k*k*score*score;
    support[i]+=w;sum[i]+=v;peak[i]=std::max(peak[i],v);
   }
  }
  for(int i=0;i<24;i++){
   float more=sum[i]-peak[i];
   float weight=support[i]>0&&more>.012f?
     sqrtf(sum[i]/support[i])*std::min(1.f,more*7.f):0;
   f.evidence[row][i]=uint8_t(std::clamp(int(weight*255+.5f),0,255));
  }
 }
}
static bool match98(State& r,bool resting,int& u,int& v,int& width){
 auto& a=r.atlas;auto& f=r.field;
 auto& m=r.monitor;
 const bool carried=m.carry;
 const int8_t* ref=carried?m.mean:f.resting;
 int tilt=carried?m.tilt:int(acosf(std::clamp(r.poseZ,-1.f,1.f))/deg);
 int db=carried?m.strength:m.dbFrames?int(lroundf(m.quietDb)):r.dbm;
 float live[bands]{},sum=0,energy=0,mass=0,raw=0,rawSum=0;
 if(!resting&&carried&&!selfPower911(r,live))return false;
 for(int k=0;k<bands;k++){
  if(!resting){
   float sigma=sqrtf(m.power[k]);rawSum+=sigma;raw+=m.power[k];
  }
  float e=resting?ref[k]*.125f:aboveFloor911(m.power[k]-live[k],m,k);
  float w=resting?1.f:f.weight[k]*(1.f/255);
  live[k]=e;sum+=w*e;energy+=w*e*e;mass+=w;
 }

 if(mass<=0||(!resting&&rawSum*rawSum>.98f*bands*raw))return false;
 float norm=energy-sum*sum/mass;
 if(norm<(resting?2.f:carried?.45f:.04f)||norm<energy*(carried&&!resting?.16f:.08f)||
    (resting&&db<=-128))return false;
 int used=0;
 for(int l=0;l<=legs98;l++)for(int j=0;j<a.size(l);j++){
  auto& p=a.probe(l,j);
  float sim=resting?placement98(p,ref,db,tilt):similarity99(p.spread,f,live,sum/mass,norm,mass,m);
  if(!resting&&carried&&distance98(f.rx,f.ry,p.x,p.y)<68*68)sim=0;
  float merit=resting?sim:sim*sim;
  f.weights[l*perLeg98+j]=uint8_t(merit*merit*(200.f+.215f*p.trust));
  used+=f.weights[l*perLeg98+j]>=55;
 }
 if(used<2)return false;
 pool911(a,f);
 if(carried&&resting)predict911(r);
 int high=0,x=0,y=0;
 for(int j=0;j<16;j++)for(int i=0;i<24;i++){
  int w=f.evidence[j][i];
  if(carried&&resting){

   int prior=m.previous?r.cache[j][i]:255;
   w=w*(320+prior)/575;
  }
  f.evidence[j][i]=uint8_t(w);
  if(w>high){x=offset98(i,24);y=offset98(j,16);high=w;}
 }
 if(carried&&resting){
  r.cacheLayer=0;
  if(high>=76){
   for(int j=0;j<16;j++)for(int i=0;i<24;i++)
    r.cache[j][i]=uint8_t(255*f.evidence[j][i]/high);
   m.previous=m.measured;
  }else m.previous=0;
 }
 if(high<(resting?88:carried?160:128))return false;

 uint32_t component[16]{};
 component[cell98(y,16)]=1u<<cell98(x,24);
 for(int sweep=0;sweep<40;sweep++){
  bool changed=false;
  for(int row=0;row<16;row++){
   int j=(sweep&1)?15-row:row;
   uint32_t border=component[j]|(j?component[j-1]:0)|(j<15?component[j+1]:0);
   if(!border)continue;
   uint32_t mask=(border|(border<<1)|(border>>1))&~component[j]&0xffffffu;
   while(mask){
    int i=__builtin_ctz(mask);mask&=mask-1;
    if(2*f.evidence[j][i]>high){component[j]|=1u<<i;changed=true;}
   }
  }
  if(!changed)break;
 }
 int competitor=0,weight=0,cx=0,cy=0,cells=0;
 float second=0;
 for(int j=0;j<16;j++)for(int i=0;i<24;i++){
  int q=f.evidence[j][i],xx=offset98(i,24),yy=offset98(j,16);
  if(!(component[j]&(1u<<i))){competitor=std::max(competitor,q);continue;}
  int w=q-high/2;
  weight+=w;cx+=w*xx;cy+=w*yy;second+=float(w)*(xx*xx+yy*yy);cells++;
 }
 if(!weight||competitor>high*.78f||cells>126)return false;
 float mx=float(cx)/weight,my=float(cy)/weight;
 float spread=sqrtf(std::max(0.f,second/weight-mx*mx-my*my));
 if(spread>68.f)return false;
 int xx=cell98(int(mx),24),yy=cell98(int(my),16);
 if(!(component[yy]&(1u<<xx)))return false;
 u=int(mx);v=int(my);width=std::clamp(1+int(spread/14)+2*competitor/high+(high<160),2,6);
 return true;
}
static void storeQuiet98(State& r,const DSP& d){
 auto& a=r.atlas;
 reference98(d,a.quiet);
 for(int k=0;k<bands;k++)a.noise[k]=uint8_t(std::clamp(int(d.baselineDb(k)*32+.5f),0,255));
 a.baseDb=int8_t(r.monitor.dbFrames?lroundf(r.monitor.quietDb):r.dbm);
 a.placed[0]=int8_t(100*r.poseX);a.placed[1]=int8_t(100*r.poseY);a.placed[2]=int8_t(100*r.poseZ);
}
static void locate98(State& r,const DSP& d){
 new(&r.field) Field98{};
 auto& f=r.field;auto& a=r.atlas;
 if(!r.fitted||!r.quickMap||r.verified||!r.map.matches(r.link,r.format)||
    a.link!=r.link||a.format!=r.format||!support98(a))return;
 f.usable=true;reference98(d,f.resting);metric99(a,f,d,r.monitor);
 int rad=0;match98(r,true,f.rx,f.ry,rad);
}
static void miss98(Field98& f,bool gap){
 f.px=f.py=f.candidateX=f.candidateY=-1;f.hits=0;
 if(gap||++f.missing>=3){f.tail=0;f.last=0;f.vx=f.vy=0;}
 std::memset(f.heat,0,sizeof f.heat);
}
static void updateField98(State& r,DSP& d,uint32_t now){
 auto& f=r.field;
 if(!f.usable)return;
 if(!r.active||!d.valid||(!r.monitor.carry&&d.score<=1)){miss98(f,!d.valid);return;}
 int x=0,y=0,radius=3;
 if(!match98(r,false,x,y,radius)){miss98(f,false);return;}

 bool near=f.hits&&distance98(x,y,f.candidateX,f.candidateY)<72*72;
 if(!near){
  f.hits=0;f.candidateX=x;f.candidateY=y;f.vx=f.vy=0;
 }else{
  auto correct=[](int& position,int8_t& velocity,int observation){
   int prediction=position+velocity;
   int delta=observation-prediction;
   position=std::clamp(prediction+(delta*3+(delta>=0?2:-2))/4,0,255);
   velocity=int8_t(std::clamp((3*int(velocity)+delta)/4,-36,36));
  };
  correct(f.candidateX,f.vx,x);correct(f.candidateY,f.vy,y);
 }
 f.hits=std::min(6,f.hits+1);
 int needed=r.monitor.carry?4:3;
 if(f.tail&&!r.relative&&now-f.last<7000){
  float dx=(x-int(f.trail[0][0]))*(r.map.path.p[2].x/25500.f);
  float dy=(y-int(f.trail[0][1]))*(r.map.path.p[2].y/25500.f);
  if(hypotf(dx,dy)>1.6f+.0028f*(now-f.last))needed+=2;
 }
 f.missing=0;
 if(f.hits<needed){f.px=f.py=-1;std::memset(f.heat,0,sizeof f.heat);return;}
 f.px=f.candidateX;f.py=f.candidateY;f.radius=radius;
 for(int j=0;j<16;j++)for(int i=0;i<24;i++){
  int fresh=f.evidence[j][i];
  if(distance98(offset98(i,24),offset98(j,16),x,y)>120*120)fresh/=4;
  f.heat[j][i]=uint8_t(f.hits==needed?fresh:(3*fresh+f.heat[j][i])/4);
 }
 if(f.tail&&now-f.last>7000)f.tail=0;
 if(!f.tail||distance98(x,y,f.trail[0][0],f.trail[0][1])>16*16){
  f.tail=std::min(8,f.tail+1);
  for(int i=f.tail-1;i;i--)std::memcpy(f.trail[i],f.trail[i-1],2);
 }
 f.trail[0][0]=uint8_t(f.px);f.trail[0][1]=uint8_t(f.py);f.last=now;
}
