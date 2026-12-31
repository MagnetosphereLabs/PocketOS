namespace marbleArt {
using namespace ::marble;
constexpr int bound(int x,int n){return x<0?0:x>n?n:x;}
constexpr Color blend(Color a,Color b,int t){
 t=bound(t,32);
 return Color((((a>>11)*(32-t)+(b>>11)*t+16)>>5)<<11 |
  ((((a>>5)&63)*(32-t)+((b>>5)&63)*t+16)>>5)<<5 |
  (((a&31)*(32-t)+(b&31)*t+16)>>5));
}

struct Glass {Color crest,sky,band,foot,edge;};
constexpr Glass glass[]={
 {rgb(0xf5ffff),rgb(0x8ec9ff),rgb(0x1e3157),rgb(0x98caef),rgb(0x435979)},
 {rgb(0xfff8aa),rgb(0xffc135),rgb(0x9b4007),rgb(0xffb123),rgb(0xbd6104)},
 {rgb(0xb799eb),rgb(0x39326e),rgb(0x070b1e),rgb(0x63465e),rgb(0x9292ce)},
 {rgb(0xc4ffdb),rgb(0x26eaa1),rgb(0x005855),rgb(0x7dffc2),rgb(0x218e82)},
 {rgb(0xfffeec),rgb(0xffe7ed),rgb(0x9392cf),rgb(0xffd5b2),rgb(0xbc9ba1)},
 {rgb(0xffb6e7),rgb(0xb36ef4),rgb(0x202453),rgb(0x437dea),rgb(0x775fbf)},
 {rgb(0xfff39c),rgb(0xff7737),rgb(0xaa1426),rgb(0xffb423),rgb(0xfb4224)},
 {rgb(0xffffff),rgb(0xd9fbff),rgb(0x3279c6),rgb(0x8decff),rgb(0x6bc9eb)},
 {rgb(0xfffab1),rgb(0x6dfca7),rgb(0x6159c8),rgb(0xff569b),rgb(0x40dfff)},
 {rgb(0xc9e0ff),rgb(0x767de5),rgb(0x12194e),rgb(0x56a9ee),rgb(0x3f60af)}
};

constexpr Color shade(int x,int y,int skin,int roll=0){
 const auto& g=glass[skin];
 int r=x*x+y*y;
 int curve=y-4+r/320;
 Color c=0;
 if(curve<0)c=blend(g.crest,g.sky,36+curve/2+x/5);
 else c=blend(g.band,g.foot,curve-4+x/8);
 if(skin==5&&(x*7+y*11+1300+roll)%47==0)c=g.crest;
 if(skin==6&&(x+2*y-x*y/15+512+roll)%32<4)c=g.foot;
 if(skin==7&&(x-y*2+330+roll)%44<6)c=g.crest;
 if(skin==8&&x>0)c=blend(c,rgb(0x4adaff),x/2);
 if(skin==9&&unsigned(y+x*(roll-64)/78+3)<7)c=rgb(0x63ffec);
 if(r>2400)c=blend(c,g.edge,(r-2400)/45);
 if(y>37&&r>2370&&r<3260)c=blend(c,g.crest,19);
 const int d=(x+22)*(x+22)+(y+29)*(y+29);
 if(d<540)c=blend(c,0xffff,41-d/14);
 if((x-9)*(x-9)+(y+43)*(y+43)<28)c=0xffff;
 if(r>3660)c=blend(c,x+y<0?g.crest:g.edge,25);
 return c;
}

constexpr Color iconPixel(int x,int y){
 int r=x*x+y*y;
 Color c=blend(rgb(0x364baf),rgb(0x0c123c),(y+112)/7);
 if(r<14200)c=blend(c,rgb(0x387be6),(14200-r)/530);
 int ax=x<0?-x:x,ay=y<0?-y:y;
 if(ax<=86&&ay<=86&&ax+ay<155){
  if(ay>=69&&ax<=68)
   c=y>=0?(y>=81?rgb(0xcd6727):rgb(0xffcc64)):(y<-83?rgb(0xffeca5):rgb(0xea8e35));
  if(ax>=69&&ay<=68)
   c=ax>=81?rgb(0xb65220):ax<73?rgb(0xffe690):rgb(0xffa944);
  if(ax>=61&&ay>=61){
   c=ax+ay<130?rgb(0xffe29d):rgb(0xffac46);
   int bolt=(ay-70)*(ay-70)+(ax-70)*(ax-70);
   if(bolt<21)c=rgb(0x814138);
  }
  if(ay>65&&ax<14)c=rgb(0x161c50);
  if(ax>65&&ay<14)c=rgb(0x161c50);
 }
 if(r<3620)c=rgb(0x0a103a);
 if(r<3136)c=shade(x*64/56,y*64/56,0);
 return c;
}
template<int N>struct Emblem{
 IconRow row[N]{};
 Color pix[N*N]{};
 constexpr Emblem(){
  for(int y=0;y<N;y++){
   row[y]={uint16_t(y*N),0xffff};
   for(int x=0;x<N;x++){
    int a=(2*x+1-N)*112/N,b=(2*y+1-N)*112/N;
    int h=64/N;
    pix[y*N+x]=blend(blend(iconPixel(a-h,b-h),iconPixel(a+h,b-h),16),
                      blend(iconPixel(a-h,b+h),iconPixel(a+h,b+h),16),16);
   }
  }
 }
};
constexpr Emblem<38> small{};
constexpr Emblem<56> large{};
constexpr IconImage smallIcon={small.row,small.pix,nullptr,nimMask38Rows,nimMask38Edge};
constexpr IconImage largeIcon={large.row,large.pix,nullptr,nimMask56Rows,nimMask56Edge};

struct Strip {
 Color* p;int left,lo,hi;
 inline void dot(int x,int y,Color ink)const{
  if(unsigned(x-left)<15&&y>=lo&&y<hi)p[y*15+(x-left)]=ink;
 }
 inline void tint(int x,int y,Color ink,int strength)const{
  if(unsigned(x-left)<15&&y>=lo&&y<hi){
   auto& px=p[y*15+(x-left)];px=blend(px,ink,strength);
  }
 }
 inline void row(int x,int y,int w,Color ink)const{
  if(y<lo||y>=hi)return;
  int i=std::max(left,x),j=std::min(left+15,x+w);
  if(i<j)std::fill_n(p+y*15+(i-left),j-i,ink);
 }
 inline void col(int x,int y,int h,Color ink)const{
  if(unsigned(x-left)<15)for(int i=std::max(y,lo);i<std::min(y+h,hi);i++)p[i*15+x-left]=ink;
 }
};
void sphere(const Strip& s,const Op& op){
 const int r=op.ax,x=op.x+r,y=op.y+r,z=op.ay;
 int skin=op.rad<10?op.rad:0;
 const int aa=r*r,inner=aa-r,outer=aa+r;
 if(!op.c)for(int j=0;j<=r+1;++j){
  for(int i=-r;i<=r;++i)if(i*i+(j-r/2)*(j-r/2)*3<=aa)
   s.tint(x+i+1,y+j+1+z,rgb(0x050211),z>0?10:17);
 }
 if(r==3&&!op.c){

  int travel=op.start&63;
  int flash=(travel<32?travel:63-travel)-16;
  for(int j=-3;j<=4;++j)for(int i=-3;i<=4;++i){
   int u=8*i-op.bx,v=8*j-op.by,d=u*u+v*v;
   if(d>=940)continue;
   Color color=shade(u*2,v*2,skin,op.start/2);
   if((u+9)*(u+9)+(v+10)*(v+10)<44)color=0xffff;
   if((u-flash)*(u-flash)+(v-10)*(v-10)<31)color=glass[skin].crest;
   if(d>435)color=blend(color,rgb(0x0b1024),(d-435)/6);
   if(d<595)s.dot(x+i,y+j,color);
   else s.tint(x+i,y+j,color,(940-d)/11);
  }
  return;
 }
 const int step=op.start<128?op.start:255-op.start;
 const int ix=(step-64)*r/100;
 for(int j=std::max(s.lo-y,-r);j<=std::min(s.hi-y-1,r);++j){
  for(int i=std::max(-r,s.left-x);i<=std::min(r,s.left+14-x);++i){
   const int d=i*i+j*j;
   if(d>outer)continue;
   if(op.c){
    s.tint(x+i,y+j,rgb(0xa3ffff),d>=inner?23:6);continue;
   }
   Color c=shade(i*64/r,j*64/r,skin,step);
   if(r<=4){

    if(d>=inner)c=i+j<0?glass[skin].crest:rgb(0x0d142d);
    if(i==-1&&j==-1)c=0xffff;
    if(i==ix&&j==1)c=glass[skin].foot;
   }else{
    const int sparkle=(i-ix)*(i-ix)+(j-r/3)*(j-r/3);
    if(sparkle<=aa/32)c=blend(c,glass[skin].crest,16-340*sparkle/aa);
    if(d>inner){s.tint(x+i,y+j,c,16*(outer-d)/r);continue;}
   }
   s.dot(x+i,y+j,c);
  }
 }
}

struct Finish {
 Color ground,grain,shade,edge,top,rim,face,base,stud;
};
constexpr Finish finish[]={
 {rgb(0x9b5834),rgb(0xca7d48),rgb(0x4c291e),rgb(0x401d19),rgb(0xffbc61),rgb(0xffedab),rgb(0xb26229),rgb(0x35203a),rgb(0xf0ac45)},
 {rgb(0x3075a1),rgb(0x64bed8),rgb(0x0f385c),rgb(0x17487a),rgb(0xabfaff),rgb(0xffffff),rgb(0x6dcfe9),rgb(0x123568),rgb(0xadf9ff)},
 {rgb(0x353c50),rgb(0x656377),rgb(0x1b142e),rgb(0x251422),rgb(0xffb559),rgb(0xffe6a0),rgb(0xa35834),rgb(0x252342),rgb(0xffce73)},
 {rgb(0x246553),rgb(0x639367),rgb(0x123b38),rgb(0x142f33),rgb(0xa7c47f),rgb(0xdef4a3),rgb(0x527851),rgb(0x193c3d),rgb(0xe2cb82)},
 {rgb(0x402367),rgb(0x925cd0),rgb(0x1c1543),rgb(0x351f54),rgb(0xb28aff),rgb(0xe7dcff),rgb(0x6853bf),rgb(0x1e1848),rgb(0x82fffa)},
 {rgb(0x502b37),rgb(0x925045),rgb(0x1e1424),rgb(0x190e1c),rgb(0xf8813f),rgb(0xffda6a),rgb(0xb83627),rgb(0x230d24),rgb(0xffbd28)},
 {rgb(0x101b40),rgb(0x274692),rgb(0x050b23),rgb(0x192855),rgb(0x36b4ce),rgb(0x8bffef),rgb(0x2665b8),rgb(0x081b3e),rgb(0xb7f4ff)}
};
constexpr int FloorW=48,FloorH=24;

constexpr Color texel(int theme,int x,int y){
 const auto& f=finish[theme];
 int i=x%12,j=y%12,a=x%24,b=y/6,c=(i+j)%6;
 Color color=f.ground;
 switch(theme){
  case 0:{
   int joint=(x+(y/6)*12)%48;
   int d=(x+7*y)%24-12;int t=(y*7+x/8+d*d/23)%11;
   color=blend(f.ground,f.grain,t+3*b);
   if(y%6==0)color=blend(color,f.shade,11);
   if(!joint)color=blend(color,f.shade,15);
   break;
  }
  case 1:{
   int l=(i+2*j)%12;
   color=blend(f.ground,f.grain,(a+y<=24?10:3)+(l>6?5:1));
   if((x-y+24)%24==7||((x+y)%24==3&&i>4))color=blend(color,f.rim,6);
   break;
  }
  case 2:
   color=blend(f.ground,f.grain,(y/12+x/12)%2?4:7);
   if(!i||!j)color=blend(f.ground,f.shade,19);
   else if(i==1||j==1)color=blend(color,f.grain,16);
   else if((i==3||i==10)&&(j==3||j==10))color=f.shade;
   break;
  case 3:{
   int k=(x+12*(y/6))%24;
   color=blend(f.ground,f.grain,(x/6*5+b*13+i*j/9)%14);
   if(!k||!(j%6))color=blend(color,f.shade,16);
   if((j%6==1&&k>16)||(k==1&&j<4))color=blend(color,f.grain,16);
   break;
  }
  case 4:
   color=blend(f.ground,f.grain,(12-((x+y)%24>=12?(x+y)%24-12:12-(x+y)%24))+(i<j?0:6));
   if(!c&&a<=12)color=blend(color,f.grain,4);
   break;
  case 5:
   color=blend(f.ground,f.grain,(i-j+12)%6<2?12:2);
   if(!i||!j)color=f.shade;
   if(i>=4&&i<=8&&j>=4&&j<=8&&!(j&1)){
    color=blend(f.shade,f.grain,8);
    if(x/12==(y<12?1:3))color=i==6?rgb(0xcb4a1f):rgb(0x9a3418);
   }
   break;
  case 6:
   color=blend(f.ground,f.grain,(x/12+y/12)%2?2:6);
   if(!i||!j)color=blend(f.ground,f.grain,10);
   if((x==19&&y==7)||(x==3&&y==16)||(x==40&&y==19))color=blend(f.ground,f.rim,17);
   break;
 }
 return color;
}
struct Texture{
 Color pix[FloorH][FloorW]{};
 constexpr Texture(int theme){
  for(int y=0;y<FloorH;++y)for(int x=0;x<FloorW;++x)pix[y][x]=texel(theme,x,y);
 }
};
constexpr Texture floorTile[]={0,1,2,3,4,5,6};
constexpr Color night=rgb(0x0b1024),metal=rgb(0x8495b1),light=rgb(0xeaffff),
               brass=rgb(0xffcb5b),mint=rgb(0x54ffd0),red=rgb(0xff4753);
void socket(const Strip& s,int x,int y,Color edge,Color inner){

 for(int j=-4;j<=4;j++){
  int a=std::abs(j),r=a==4?1:a==3?3:4;
  s.row(x-r,y+j,2*r+1,j<=0?blend(edge,night,13):edge);
  if(a<4){int k=a==3?1:a==2?2:3;s.row(x-k,y+j,2*k+1,inner);}
 }
}
void substrate(const Strip& s,const uint8_t* map,int theme){
 const auto& f=finish[theme];
 const int l=s.left,r=l+15;

 int x0=l%FloorW,w=std::min(FloorW-x0,15);
 for(int y=std::max(11,s.lo);y<s.hi;y++){
  const auto* texture=floorTile[theme].pix[(y+12)%FloorH];
  auto* dst=s.p+y*15;
  std::memcpy(dst,texture+x0,w*2);
  if(w<15)std::memcpy(dst+w,texture,(15-w)*2);
 }
 int a=std::max(0,(l-8)/Cell),b=std::min(Cols,(r+7)/Cell);
 int c=std::max(0,(s.lo-15)/Cell),d=std::min(Rows,(s.hi+2)/Cell);
 for(int j=c;j<d;++j)for(int i=a;i<b;++i){
  int x=12+i*Cell,y=18+j*Cell;
  switch(Tile(map[i+j*Cols]>>4)){
   case Hole:
    socket(s,x,y,f.rim,rgb(0x0d0917));s.row(x-1,y-3,3,0);break;
   case Start:
    for(int j=-3;j<=3;++j)for(int i=-3;i<=3;++i){
     int v=i*i+j*j;if(v>=8&&v<=12)s.tint(x+i,y+j,light,17);
    }break;
   case Ice:case Snow:{
    bool ice=Tile(map[i+j*Cols]>>4)==Ice;
    for(int u=-5;u<6;u++){
     s.row(x-5,y+u,11,ice?rgb(0x74d9ef):rgb(0xddeffc));
     if(ice){s.dot(x-u,y+u,rgb(0xcfffff));if(u>0)s.dot(x-u+3,y+u,rgb(0xaaf0ff));}
     else if((u&3)==0){s.dot(x+u,y+1,0xffff);s.dot(x-u+1,y-2,rgb(0xb1d1eb));}
    }break;
   }
   default:break;
  }
 }

 for(int j=c;j<d;j++)for(int i=a;i<b;i++){
  int k=i+j*Cols;if(!(map[k]&8))continue;
  int x=6+i*Cell,y=12+j*Cell;
  s.col(x+2,y,Cell,blend(f.shade,f.ground,22));
  s.col(x+1,y,Cell,blend(f.shade,f.ground,8));
  s.col(x,y-1,Cell+1,f.top);
  s.col(x-1,y-1,Cell+1,f.rim);
  if(j+1<Rows&&!(map[k+Cols]&8)){
   s.row(x-1,y+11,2,f.face);s.row(x-1,y+12,2,f.edge);
  }
 }
 for(int j=c;j<d;j++)for(int i=a;i<b;i++){
  if(!(map[i+j*Cols]&1))continue;
  int x=6+i*Cell,y=12+j*Cell;

  int side=(map[i+j*Cols]&8)?1:0;
  int end=(map[i+j*Cols]&2)?1:0;
  s.row(x+side,y+2,Cell-end-side,blend(f.shade,f.ground,8));
  s.row(x-1,y+1,Cell+2,f.face);
  s.row(x-1,y,Cell+2,f.top);
  s.row(x-1,y-1,Cell+2,f.rim);
 }

 s.row(4,131,232,f.rim);s.row(4,132,232,f.top);
 s.row(4,133,232,f.face);s.row(4,134,232,f.edge);
 for(int sign:{1,-1}){
  if((sign>0&&l>6)||(sign<0&&r<=233))continue;
  int base=sign>0?0:239;
  auto X=[&](int x){return base+x*sign;};
  for(int x=0;x<5;x++)s.col(X(x),11,124,x==0?f.edge:x==1?f.face:f.base);
  s.col(X(5),11,123,f.rim);s.col(X(6),11,123,f.top);
  for(int y:{14,131}){
   s.row(X(2)-(sign<0?2:0),y,3,f.stud);
   s.dot(X(3),y-1,f.rim);s.dot(X(3),y+1,f.face);
   s.dot(X(3),y,f.base);
  }
 }
}

void mechanism(const Strip& s,const Op& o){
 const auto& f=finish[o.rad];
 int x=o.x+6,y=o.y+8,t=o.ax,h=o.start;
 switch(o.c){
  case Hole:case Crack:{
   if(o.c==Hole||h==5){
    socket(s,x,y,f.rim,rgb(0x0d0917));s.row(x-1,y-3,3,0);break;
   }

   const Color rim=h>=4?red:h>=2?brass:light;
   for(int k=-4;k<=4;k++){
    int j=k>=1?k-2:k+1;
    s.dot(x+k,y+j-1,rim);s.dot(x+k,y+j,night);
   }
   s.row(x-3,y+2,3,night);s.dot(x-4,y+3,night);
   s.row(x+1,y-2,2,night);s.dot(x+3,y-3,night);
   if(h>=1){s.dot(x+4,y-4,rim);s.dot(x-4,y+4,rim);}
   if(h>=2){s.col(x+1,y+1,4,night);s.col(x-1,y-4,4,night);}
   if(h>=3){s.row(x-4,y-4,3,rim);s.row(x+2,y+4,3,rim);}
   if(h>=4){s.col(x+4,y-2,4,red);s.col(x-4,y-1,4,red);}
   break;
  }
  case Exit:{

   socket(s,x,y,rgb(0xffb016),rgb(0x9c3903));
   s.row(x-1,y-4,3,rgb(0xfff47d));
   s.row(x-2,y-3,5,brass);s.row(x-2,y+3,5,0xfffb);
   for(int j=-2;j<=2;j++){
    int r=std::abs(j)==2?2:3;
    s.dot(x-r,y+j,brass);s.dot(x+r,y+j,rgb(0xffe941));
    s.dot(x-4,y+j,j<0?rgb(0xffdd1e):brass);
    s.dot(x+4,y+j,j<1?brass:rgb(0xff9818));
   }
   if(t){
    s.row(x-1,y-2,3,night);s.col(x-1,y-2,2,night);s.col(x+1,y-2,2,night);
    s.row(x-2,y,5,night);s.row(x-2,y+1,5,night);s.row(x-2,y+2,5,night);s.dot(x,y+1,brass);
   }else{
    s.row(x-1,y-2,3,rgb(0x69300d));s.row(x-1,y+2,3,rgb(0xffad08));
    constexpr int dx[]={0,3,4,3,0,-3,-4,-3},dy[]={-4,-3,0,3,4,3,0,-3};
    int u=dx[h],v=dy[h];
    s.row(x+u-1,y+v,3,light);s.col(x+u,y+v-1,3,light);
    s.tint(x+u/2,y+v/2,light,19);
   }break;
  }
  case Crystal:{
   s.row(x-1,y+4,3,f.shade);

   for(int j=-4;j<=3;j++){
    int r=j<0?j+4:3-j;
    s.row(x-r,y+j,2*r+1,rgb(0x181849));if(!r)continue;
    s.row(x-r+1,y+j,r,j<0?rgb(0x78fffc):rgb(0x11d7e9));
    s.row(x+1,y+j,r-1,j<0?rgb(0x08d7f7):rgb(0x226ed4));
   }
   s.dot(x-1,y-1,light);
   if(!h){s.row(x-2,y-2,3,light);s.col(x-1,y-3,3,light);}
   break;
  }
  case Pad:{
   socket(s,x,y,brass,night);Color p=t?mint:brass;
   s.row(x-1,y-2,3,p);s.row(x-1,y+2,3,p);
   s.dot(x-2,y-1,p);s.dot(x-2,y,p);s.dot(x-2,y+1,p);
   s.col(x+2,y-1,3,p);s.dot(x,y,p);
   break;
  }
  case Gate:{
   bool opened=t&1,vertical=t&2;
   if(t&8){

    Color lamp=opened?(h==1?brass:mint):red;
    int length=opened?9:h==2?4:h==3?1:h==7?3:0;
    for(int u=-4;u<=4;u++)for(int v=-4;v<=4;v++){
     Color color=night;
     if(u+4<length)color=(u%3?f.top:f.face);
     if(v==-4||v==4)color=((u+3)%3)?metal:lamp;
     if(!opened&&std::abs(v)==std::abs(u)&&std::abs(v)<3)color=red;
     s.dot(x+(vertical?u:v),y+(vertical?v:u),color);
    }
    break;
   }
   for(int a=-4;a<=4;++a)for(int b=-1;b<=1;b++){
    int dx=vertical?b:a,dy=vertical?a:b;
    if(opened&&std::abs(a)<3)continue;
    auto color=opened?(h==1?brass:mint):(t&4)?red:brass;
    if(std::abs(a)==4)color=metal;
    if(!opened&&((a+8-b)&2))color=night;
    s.dot(x+dx,y+dy,color);
   }break;
  }
  case Flag:{
   s.row(x-3,y+3,6,f.shade);s.row(x-3,y+2,5,metal);
   s.col(x-2,y-4,7,light);s.col(x-1,y-1,3,night);
   auto ink=t?mint:rgb(0xffac22);
   s.row(x-1,y-4,5,ink);s.row(x-1,y-3,4,ink);s.row(x-1,y-2,3,ink);s.row(x-1,y-1,2,ink);break;
  }
  case Belt:{
   bool water=o.rad==3;bool boost=t&8;
   for(int j=-4;j<=4;j++)for(int i=-3;i<=3;i++){
    int k=(4+int(h)-j-std::abs(i)+5)%5;
    auto col=water?(k==0?rgb(0x7bdcff):rgb(0x2680bb)):
     k==0?(boost?mint:brass):(std::abs(i)==3?metal:night);
    switch(t&3){
     case 0:s.dot(x+i,y-j,col);break;
     case 1:s.dot(x+j,y+i,col);break;
     case 2:s.dot(x+i,y+j,col);break;
     case 3:s.dot(x-j,y+i,col);break;
    }
   }break;
  }
  case Bumper:{
   bool gear=o.rad==2||o.rad==5;
   if(gear){
    constexpr int8_t dx[]={4,4,4,3,2,1,0,-1,-2,-3,-4,-4};
    constexpr int8_t dy[]={0,1,2,3,4,4,4,4,4,3,2,1};
    for(int k=h;k<12;k+=4)for(int i:{-1,1}){
     int x0=x+i*dx[k],y0=y+i*dy[k];
     s.row(x0-1,y0,3,brass);s.col(x0,y0-1,3,brass);
    }
   }
   socket(s,x,y,gear?brass:light,gear?rgb(0x802f21):red);
   s.row(x-1,y-2,3,gear?brass:light);s.dot(x-2,y-1,light);
   if(gear){s.row(x-1,y,3,metal);s.dot(x,y,night);}break;
  }
  case Magnet:{
   Color n=t?red:mint;int b=h%4;
   for(int i=-1;i<=1;i++){s.col(x-3+i,y-2,5,red);s.col(x+3+i,y-2,5,rgb(0x479cff));}
   s.row(x-4,y-3,3,light);s.row(x+2,y-3,3,light);
   s.row(x-3,y+2,7,metal);s.row(x-2,y+3,5,metal);
   int q=y+(t?-b:b-3);
   s.dot(x,q,n);s.dot(x-1,q+(t?1:-1),n);s.dot(x+1,q+(t?1:-1),n);break;
  }
  case Ramp:case Bridge:{
   const bool raised=o.c==Bridge;
   const bool lift=t&8;
   for(int i=0;i<12;i++){
    int high=(t&3)==1?i:11-i;
    int v=raised?3:lift?h:high/4;
    int j=y-v;
    if(raised||lift)s.col(x+i-6,y-4,10,blend(f.shade,night,10));
    auto deck=raised?f.top:blend(f.ground,f.top,13+high);
    s.col(x+i-6,j-3,8,deck);
    if(raised&&(i%3==0))s.col(x+i-6,j-3,8,blend(deck,f.edge,12));
    s.dot(x+i-6,j-4,lift?mint:light);
    s.dot(x+i-6,j+3,f.edge);
    s.dot(x+i-6,j+4,f.face);
    if(!raised&&(high==4||high==7)){
     s.dot(x+i-6,j-1,night);s.dot(x+i-6,j+1,night);
    }
    if(!raised&&(high==5||high==8))s.dot(x+i-6,j,night);
   }break;
  }
 }
}

void tile(const Op& op,const uint8_t* cells,int left,Color* p,int y0,int y1){
 if(op.x>=left+15||op.x+op.w<=left)return;
 const Strip s{p,left,y0,y1};
 if(op.type==16)substrate(s,cells+op.start,op.rad);
 else if(op.type==17)sphere(s,op);
 else mechanism(s,op);
}
}
