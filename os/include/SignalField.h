constexpr int legs98=8, perLeg98=16, probes98=legs98*perLeg98;
struct Probe98 {
 int8_t mean[bands]{};
 Profile spread{};
 int8_t rssi=-128;
 uint8_t x=0,y=0,tilt=0,turn=0,trust=0;
};
struct Class98 {
 uint8_t value[bands]{},scale[bands]{};
};
struct Atlas {
 uint32_t session=0,frames=0,link=0;
 uint16_t accepted[legs98]{};
 uint8_t format=0,n[legs98]{},completed=0;
 Probe98 point[legs98][perLeg98]{};

 Probe98 manual[8]{};
 uint8_t extra=0;
 int size(int l)const{return l==legs98?extra:n[l];}
 const Probe98& probe(int l,int j)const{return l==legs98?manual[j]:point[l][j];}

 int8_t quiet[bands]{},placed[3]{},baseDb=-128;
 uint8_t noise[bands]{},trained=0;
 Class98 area[5]{};
 int count()const{int s=0;for(auto a:n)s+=a;return s;}
 bool valid(const Map& m)const{
  if(extra>8||completed>legs98||(trained&&trained!=5))return false;
  int total=0;
  for(int i=0;i<legs98;i++){
   if(n[i]>perLeg98||(n[i]&&i>=completed))return false;
   for(int j=0;j<n[i];j++){
    auto& p=point[i][j];
    if(p.spread.quality()<5||!p.trust||p.rssi>=0||p.rssi==-128)return false;
    total+=p.spread.quality();
   }
  }
  for(int j=0;j<extra;j++){
   auto& p=manual[j];
   if(!total||p.spread.quality()<5||!p.trust||p.rssi>=0||p.rssi==-128)return false;
  }
  if(trained)for(auto& t:area)for(auto v:t.scale)if(!v)return false;
  return !total?!trained:(m.matches(link,format)&&m.path.n==4&&frames>=uint32_t(total));
 }
};
static_assert(sizeof(Atlas)<=4000,"bounded survey");
struct Step98 {
 uint32_t time=0;
 float x=0,y=0;
 uint8_t step=0;
};

struct Moments99 {
 int32_t total[bands]{};
 float energy[bands]{};
 uint32_t count=0;
};

struct Monitor911 {
 uint8_t sample[15][bands]{},floor[bands]{},scatter[bands]{};
 float block[bands]{},power[bands]{};
 int8_t mean[bands]{};
 int8_t strength=-128;
 uint8_t tilt=0,count=0,inBlock=0,fixes=0;
 uint32_t measured=0,lastMove=0,lastFix=0,lastStep=0,previous=0;
 float quietDb=0;uint16_t dbFrames=0;
 float lastX=0,lastY=0,lastZ=1,spin=0;
 int16_t x=-1,y=-1;
 float fastLimit=0,slowLimit=0;
 uint8_t votes=0;
 bool pending=false,carry=false,learning=false;
};
struct Route98 {
 Moments99 moments[perLeg98]{};
 Window samples{};
 int16_t dbSum=0;uint8_t dbCount=0;
 Walker stride{};
 Step98 path[perLeg98]{};
 uint32_t started=0,prev=0;
 float heading=0,dx=0,dy=0,spin=0,tilt=0;
 uint8_t leg=0;
 bool gap=false;
};
struct Field98 {
 uint8_t heat[16][24]{},evidence[16][24]{},weights[probes98+8]{};
 int px=-1,py=-1,rx=-1,ry=-1,radius=0;
 uint8_t trail[8][2]{};
 int tail=0;
 int candidateX=-1,candidateY=-1,hits=0,missing=0;
 uint32_t last=0;
 int8_t resting[bands]{};
 bool usable=false;

 uint8_t weight[bands]{};
 int8_t vx=0,vy=0;
};

struct Areas99 {
 enum Dialog : uint8_t {None,Pick,Label,ReplaceArea,DiscardArea,StartNew,DeleteArea};
 Dialog dialog=None;
 char current[17]{},edit[17]{},names[4][17]{};
 uint8_t occupied=0,unreadable=0;
 int8_t currentSlot=-1;
 uint32_t listedTag[4]{};
 bool fetching=false,saving=false,listed=false,submit=false;
 uint32_t since=0;
};
