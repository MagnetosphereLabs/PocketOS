namespace tuner {
namespace pitch {
constexpr int rate=16000, length=2048, hop=448, maxLag=620;
constexpr float tau=6.28318530718f;
struct Analyzer {

 float y[length]{},filter[8]{},quality[196]{};
 float dc=0;
 int count=0;
 float periodicity=0;
 bool overload=false;
 unsigned clips=0;
 void reset(){
  dc=0;count=0;periodicity=0;clips=0;overload=false;
  std::fill_n(filter,8,0.f);
 }
 float corr(int lag,int stride,float energy)const{
  const float* x=y+maxLag;
  const float* z=x-lag;
  float xy=0,zz=0;
  for(int i=0;i<length-maxLag;i+=stride){
   xy+=x[i]*z[i];zz+=z[i]*z[i];
  }

  return xy/sqrtf(energy*zz+1.f);
 }
 static float vertex(float a,float b,float c){
  float q=2*b-a-c;
  return q>.000001f?std::clamp((c-a)*.5f/q,-.5f,.5f):0.f;
 }
 float energy(int stride)const{
  float sum=0;
  for(int i=maxLag;i<length;i+=stride)sum+=y[i]*y[i];
  return sum;
 }

 float refine(float lag)const{
  constexpr int span=1366,delta=length-span;
  if(lag>span/3.75f)return lag;
  const float step=tau/lag;
  const float ca=cosf(2*step),sa=sinf(2*step);
  constexpr float cw=.999957625f,sw=.00920600f;
  float rx=1,ry=0,wx=1,wy=0;
  float px=0,py=0,qx=0,qy=0,aa=0,bb=0;
  for(int i=0;i<span;i+=2){
   const float a=y[i],b=y[i+delta],w=1-wx;
   px+=a*w*rx;py-=a*w*ry;qx+=b*w*rx;qy-=b*w*ry;
   aa+=a*a*w;bb+=b*b*w;
   const float u=rx*ca-ry*sa;
   ry=rx*sa+ry*ca;rx=u;
   const float v=wx*cw-wy*sw;
   wy=wx*sw+wy*cw;wx=v;
  }

  if(px*px+py*py<aa*span*.018f||qx*qx+qy*qy<bb*span*.018f)return lag;
  float error=atan2f(qy*px-qx*py,px*qx+py*qy)/tau-delta/lag;
  error-=roundf(error);
  return fabsf(error)<.025f?delta/(delta/lag+error):lag;
 }
 float estimate(){
  periodicity=0;
  float last=0;
  for(int i=length-256;i<length;i++)last+=y[i]*y[i];
  if(last<256.f*18*18)return 0;
  const float e2=energy(2),e4=energy(4);
  if(e2<200000||last<.002f*e2)return 0;

  constexpr int split=52, n=split+(maxLag-split)/4;
  static_assert(n<196);
  auto lagOf=[](int i){return i<=split?i:split+4*(i-split);};
  for(int i=4;i<=split;i++)quality[i]=corr(i,2,e2);
  for(int i=split+1;i<=n;i++)quality[i]=corr(lagOf(i),4,e4);
  float best=.736f;
  int candidate=0;
  for(int i=5;i<n;i++){
   float a=quality[i-1],b=quality[i],c=quality[i+1];
   if(b<a||b<=c||b<.6f)continue;
   if(i==split)a=quality[split-4];
   float value=b+.25f*vertex(a,b,c)*(c-a);

   if(value>best){best=value;candidate=i;}
  }
  if(!candidate)return 0;
  for(int i=5;i<candidate;i++){
   float a=quality[i-1],b=quality[i],c=quality[i+1];
   if(b<a||b<=c||b<.6f)continue;
   if(i==split)a=quality[split-4];
   if(b+.25f*vertex(a,b,c)*(c-a)>=best-.043f){candidate=i;break;}
  }
  periodicity=best;
  float period=lagOf(candidate);

  for(int k=1;k*period<maxLag-4;k*=2){
   int target=int(k*period+.5f),p=target;
   float b=corr(p,2,e2);
   for(int j=target-2;j<=target+2;j++){
    if(j==target)continue;
    float v=corr(j,2,e2);
    if(v>b){b=v;p=j;}
   }
   if(b<.58f)break;
   float a=corr(p-1,2,e2),c=corr(p+1,2,e2);
   if(a>b||c>b)break;
   float refined=(p+vertex(a,b,c))/k;
   if(k>1&&fabsf(refined-period)>.025f*period)break;
   period=refined;
  }

  if(period>145.f&&periodicity<.9995f){
   int p=int(period+.5f),span=std::min(int(period/42),maxLag-p);
   if(span>=2){
    float e=energy(1),l=corr(p-span,1,e),m=corr(p,1,e),r=corr(p+span,1,e);
    if(l<m&&r<m)period=p+span*vertex(l,m,r);
   }
  }
  float f=rate/refine(period);
  return f>=26.f&&f<=2200.f?f:0;
 }

 bool add(int16_t raw,float& hz){
  if(!count)dc=raw;
  dc+=(raw-dc)*.0047f;

  float x=raw-dc;
  for(float& tap:filter){const float in=x;x=(x+tap)*.5f;tap=in;}
  y[count++]=x;
  if(raw>=32650||raw<=-32650)++clips;
  if(count<length)return false;
  overload=clips>12;clips=0;
  hz=estimate();
  std::memmove(y,y+hop,(length-hop)*sizeof(float));count-=hop;
  return true;
 }
};
}
}
