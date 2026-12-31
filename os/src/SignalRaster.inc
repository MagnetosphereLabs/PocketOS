namespace sigplot {
namespace detail {
using ui::Color;
using ui::rgb;
using ui::mix;
using std::min;
using std::max;
constexpr Color white=rgb(0xf2f7ff),cyan=rgb(0x54dfff),mint=rgb(0x6ef4c8),
 peach=rgb(0xffbb6d),dim=rgb(0x7b92ac),grid=rgb(0x19283c),night=rgb(0x040913);
constexpr Color fire[]={rgb(0x8ef6ff),rgb(0x5fbeef),rgb(0x3085df),rgb(0x245ead),
 rgb(0x1e3a77),rgb(0x162651),rgb(0x0e1831),rgb(0x201b35),
 rgb(0x452b55),rgb(0x733868),rgb(0xae4168),rgb(0xdf5b62),
 rgb(0xf18654),rgb(0xffab51),rgb(0xffcf7e),rgb(0xfff4ac)};
constexpr Color land[]={rgb(0x182e66),rgb(0x2658b1),rgb(0x177d9f),rgb(0x1da89e),rgb(0x7bdda8),rgb(0xffda7a)};
constexpr Color variation[]={rgb(0x18204b),rgb(0x46449e),rgb(0x99459d),rgb(0xea537e),rgb(0xff9357),rgb(0xffdf81)};
constexpr Color terrain[]={rgb(0x141535),rgb(0x402f87),rgb(0x7448c4),rgb(0xa784ff),
 rgb(0x36bdea),rgb(0x6ef7e3),rgb(0xdbffa6),rgb(0xffc587)};
inline Color ramp(const Color *palette,int intervals,int t){
 int i=t*intervals;
 return mix(palette[i>>8],palette[(i>>8)+1],(i&255)>>4);
}
inline int nibble(const uint8_t* data,int i){return (data[i/2]>>((i&1)*4))&15;}

struct Strip {
 Color *p;
 int left,l,r,t,b;
 inline void put(int x,int y,Color c,int a=15)const{
  if(x<l||x>=r||y<t||y>=b||a<=0)return;
  Color& v=p[y*15+x-left];
  v=a>=15?c:mix(v,c,a);
 }
 void vertical(int x,int y,int stop,Color c,int a=15)const{
  if(x<l||x>=r)return;
  stop=min(b,stop);
  for(y=max(y,t);y<stop;++y){
   Color& v=p[y*15+x-left];
   v=a>=15?c:mix(v,c,a);
  }
 }

 void stroke(int x,int y,int u,int v,Color c,int strength=15,bool glow=false,bool dash=false)const{
  if(max(x,u)+2<l||min(x,u)-2>=r||max(y,v)+2<t||min(y,v)-2>=b)return;
  int dx=u-x,dy=v-y,n=max(std::abs(dx),std::abs(dy));
  if(!n){put(x,y,c,strength);return;}
  bool steep=std::abs(dy)>std::abs(dx);
  int m=steep?y:x,step=(steep?dy:dx)<0?-1:1;
  int z=(steep?x:y)*256,inc=(steep?dx:dy)*256/n;
  for(int i=0;i<=n;++i,m+=step,z+=inc){
   if(dash&&i%5>2)continue;
   int k=z>>8,f=(z&255)>>4;
   auto ink=[&](int off,int a){if(steep)put(k+off,m,c,a);else put(m,k+off,c,a);};
   if(glow){ink(-1,2);ink(2,2);}
   ink(0,strength*(15-f)/15+(glow?4:0));
   ink(1,strength*f/15+(glow?4:0));
  }
 }
 void disc(int x,int y,int radius,Color c,int a=15,bool ring=false)const{
  int limit=radius*radius;
  for(int i=max(l-x,-radius);i<=min(r-x-1,radius);++i){
   for(int j=max(t-y,-radius);j<=min(b-y-1,radius);++j){
    int d=i*i+j*j-limit;
    if(d>radius||(ring&&d<=-radius))continue;
    put(x+i,y+j,c,(d>radius/2|| (ring&&d< -radius/2))?(a+1)/2:a);
   }
  }
 }
 void beacon(int x,int y,int phase,Color c)const{

  int radius=48+(phase>>2),alpha=12-(phase>>4)*11/15;
  for(int i=max(-7,l-x);i<=min(7,r-x-1);++i){
   for(int j=max(-7,t-y);j<=min(7,b-y-1);++j){
    int d=std::abs((i*i+j*j)*256-radius*radius);
    if(d<32*radius)put(x+i,y+j,c,alpha-d*alpha/(32*radius));
   }
  }
  disc(x,y,3,night);disc(x,y,2,c);put(x,y,white);
 }
 void axes(int w,int h,int rows,int cols)const{
  for(int i=0;i<=rows;++i)
   for(int x=max(l,8);x<=min(r-1,8+w);++x)put(x,34+h*i/rows,grid);
  for(int j=0;j<=cols;++j)
   for(int y=34;y<34+h;y+=4)put(8+j*w/cols,y,rgb(0x33445b));
 }

 void under(int x,int y,int u,int v,int end,Color c)const{
  if(x>=u)return;
  for(int k=max(l,x);k<min(r,u);++k){
   int start=max(t,y+(v-y)*(k-x)/(u-x));
   for(int j=start;j<min(b,end);++j)put(k,j,c,(end-j+8)/12);
  }
 }
 void render(const Trace& q)const{
  axes(150,58,4,6);
  int n=min(201,int(q.count));
  if(!n)return;
  auto X=[&](int i){return n>1?8+(i*150+(n-1)/2)/(n-1):158;};
  auto Y=[&](int dbm){return min(91,max(34,92-(dbm-int(q.floor))*2));};
  int first=max(0,(l-11)*(n-1)/150),last=min(n-1,1+(r-5)*(n-1)/150);
  if(q.envelope){
   int width=q.sparse?1:5;
   for(int i=first;i<=last;i++){
    if(q.dbm[i]==-128)continue;
    int lo=91,hi=34;
    for(int j=max(0,i-width);j<=min(n-1,i+width);++j){
     if(q.dbm[j]==-128)continue;
     int y=Y(q.dbm[j]);
     lo=min(lo,y);hi=max(hi,y);
    }
    int a=i?(X(i-1)+X(i))/2+1:X(i),b0=i+1<n?(X(i+1)+X(i))/2:X(i);
    for(int x=max(a,l);x<=min(b0,r-1);++x)vertical(x,lo-1,hi+2,rgb(0x317787),4);
   }
  }
  for(int x=max(l,8);x<=min(158,r-1);++x)if((x-8)%5<2)put(x,Y(q.median),rgb(0x53798b));
  if(!q.sparse)for(int i=first;i<last;++i){
   if(q.dbm[i]!=-128&&q.dbm[i+1]!=-128)under(X(i),Y(q.dbm[i]),X(i+1),Y(q.dbm[i+1]),92,mint);
  }
  for(int i=first;i<=last;++i){
   if(q.dbm[i]==-128)continue;
   int x=X(i),y=Y(q.dbm[i]);
   if(i<last&&q.dbm[i+1]!=-128)
    stroke(x,y,X(i+1),Y(q.dbm[i+1]),q.sparse?rgb(0x649da8):mint,15,!q.sparse);
   if(q.sparse)disc(x,y,1,mint);else put(x,y,mint);
  }
  bool held=q.cursor<n;
  int k=held?q.cursor:n-1;
  if(held)vertical(X(k),34,93,peach,10);
  if(q.dbm[k]!=-128)beacon(X(k),Y(q.dbm[k]),q.phase,held?peach:mint);
 }
 void render(const Spectrum& q)const{
  axes(224,59,4,8);
  vertical(120,32,95,rgb(0x40516a));
  if(q.empty)return;
  auto X=[](int i){return 8+(i*224+25)/51;};
  auto Y=[](int v){return 93-(v*59+127)/255;};
  int first=max(0,(l-11)*51/224),last=min(51,1+(r-5)*51/224);
  Color c=q.stale?dim:cyan;
  auto gap=[&](int i){return q.missingPlusOne&&(i==25||i==26);};
  for(int i=first;i<last;++i)if(!gap(i))under(X(i),Y(q.value[i]),X(i+1),Y(q.value[i+1]),94,c);
  if(q.showRef)for(int i=first;i<last;++i){
   if(!gap(i))stroke(X(i),Y(q.ref[i]),X(i+1),Y(q.ref[i+1]),rgb(0xc29fff),14,false,true);
  }
  for(int i=first;i<last;++i)if(!gap(i))stroke(X(i),Y(q.value[i]),X(i+1),Y(q.value[i+1]),c,15,true);
  if(!q.stale){
   for(int i=first;i<=last;++i)if(!(i&1)&&!gap(i))put(X(i),Y(q.value[i]),white);
   if(q.cursor<52&&(!q.missingPlusOne||q.cursor!=26)){
    int x=X(q.cursor);
    vertical(x,34,94,peach,7);
    beacon(x,Y(q.value[q.cursor]),q.phase,peach);
   }
  }
 }
 void render(const Change& q)const{
  for(int x=max(l,8);x<min(r,200);++x){
   int k=(x-8)/4;
   for(int y=max(t,30);y<min(b,108);++y){
    int tone=25-(y-30)/3;
    p[15*y+x-left]=q.gap[k]?rgb(0x10192a):fire[nibble(q.data[k],tone)];
   }
  }
  for(int i=0;i<=4;++i)vertical(8+47*i,109,112,dim);
  for(int x=max(l,205);x<min(r,209);++x)
   for(int y=max(t,30);y<min(b,110);++y)p[15*y+x-left]=fire[15-(y-30)/5];
  if(q.cursor<48){
   int x=9+q.cursor*4;
   vertical(x,30,108,white,12);
   if(q.peak<26&&!q.gap[q.cursor])disc(x,31+3*(25-q.peak),4,white,15,true);
  }
 }
 void render(const Stability& q)const{
  axes(152,60,3,6);
  int count=min(120,int(q.count));
  auto Y=[&](int v){return 94-min(60,60*v/max(1,int(q.high)));};
  auto X=[&](int i){return 8+i*152/count;};
  for(int i=0;i<count;++i){
   int a=X(i),end=X(i+1);
   if(end<=l||a>=r)continue;
   int ms=q.ms[i];
   if(ms==65534)continue;
   if(end-a>2)--end;
   for(int x=max(a,l);x<min(end,r);++x){
    if(ms==65535){
     vertical(x,34,95,rgb(0x862039),7);vertical(x,95,98,rgb(0xff7b98));
    }else{
     for(int y=max(t,min(93,Y(ms)));y<min(94,b);y++){
      p[15*y+x-left]=ms>q.target?peach:mix(rgb(0x3978ef),cyan,(94-y)/4);
     }
    }
   }
  }
  for(int x=max(8,l);x<min(161,r);x++)if((x-8)%5<2)put(x,Y(q.target),peach);
  if(q.cursor<count)vertical(X(q.cursor),34,99,white);
 }

 void heat(const Room& q,int x,int lo,int hi)const{
  int col=(x-3)/5,u=(x-3)%5;
  for(int y=lo;y<hi;++y){
   int row=min(16,(y-27)/5),v=y-27-row*5;
   const auto *a=&q.heat[row][col],*d=&q.heat[row+1][col];
   int value;
   if(a[0]&&a[1]&&d[0]&&d[1]){
    int p0=a[0]*(5-u)+a[1]*u,p1=d[0]*(5-u)+d[1]*u;
    value=(p0*(5-v)+p1*v+12)/25;
   }else{
    value=(v<3?a:d)[u>=3];if(!value)continue;
   }
   Color c=ramp(q.layer==1?land:variation,5,value);
   if(value%32<2)c=mix(c,white,4);
   p[y*15+x-left]=c;
  }
 }
 void zones(const Room& q,int x,int lo,int hi)const{
  vertical(x,lo,hi,rgb(0x102333));
  for(int k=0;k<min(int(q.zones),8);++k){
   int level=q.score[k],radius=11+(level>>4),dx=x-int(q.zone[k].x);
   if(level<10||std::abs(dx)>radius)continue;
   int cy=q.zone[k].y,r2=radius*radius;
   Color c=q.winner==k?mint:q.winner<0?peach:cyan;
   int ripple=(q.phase*6)>>4;
   for(int y=max(lo,cy-radius);y<min(hi,cy+radius+1);++y){
    int dy=y-cy,d=dx*dx+dy*dy;
    if(d>=r2)continue;
    int alpha=((r2-d)*level)/(20*r2);
    for(int j=80+ripple;j<=radius*16;j+=96){
     int edge=std::abs(d*256-j*j);
     if(edge<32*j){alpha+=((level*(32*j-edge))/(32*j))>>5;break;}
    }
    put(x,y,c,alpha);
   }
  }
 }
 void render(const Room& q)const{
  int n=min(24,int(q.corners));
  for(int x=6;x<143;x+=10)for(int y=29;y<113;y+=10)put(x,y,rgb(0x20334b));
  if(!n)return;

  if(n>=3)for(int x=l;x<r;++x){
   uint8_t hit[24];int size=0;
   for(int i=0,j=n-1;i<n;j=i++){
    Point a=q.corner[j],d=q.corner[i];
    if((a.x>x)==(d.x>x))continue;
    int y=a.y+(x-a.x)*(d.y-a.y)/(d.x-a.x);
    int k=size++;
    while(k&&hit[k-1]>y){hit[k]=hit[k-1];--k;}
    hit[k]=uint8_t(y);
   }
   for(int i=1;i<size;i+=2){
    int lo=max(t,int(hit[i-1])),hi=min(b,int(hit[i]));
    if(lo>=hi)continue;
    if(q.layer==1||q.layer==2)heat(q,x,lo,hi);
    else if(q.layer==3)zones(q,x,lo,hi);
    else vertical(x,lo,hi,rgb(0x123c42),5);
   }
  }
  for(int i=1;i<n+(q.layer!=0);++i){
   Point a=q.corner[i-1],d=q.corner[i%n];
   stroke(a.x,a.y,d.x,d.y,q.layer?rgb(0xb2dae9):mint,15,!q.layer);
  }
  for(int i=0;i<min(48,int(q.samples));++i){
   auto a=q.sample[i];
   put(a.x,a.y,white);put(a.x+1,a.y,white,7);put(a.x,a.y+1,white,7);
  }
  if(!q.layer){
   for(int i=0;i<n-1;i++){
    auto a=q.corner[i];disc(a.x,a.y,2,night);disc(a.x,a.y,1,mint);
   }
   auto a=q.corner[n-1];beacon(a.x,a.y,q.phase,white);
  }
  if(q.best.x){
   int x=q.best.x,y=q.best.y;
   disc(x,y,6,rgb(0x182a40),15,true);disc(x,y,5,white,15,true);disc(x,y,1,night);
  }
  if(q.base.x&&q.ap.x)stroke(q.base.x,q.base.y,q.ap.x,q.ap.y,white,7,false,true);
  if(q.base.x){disc(q.base.x,q.base.y,3,cyan);disc(q.base.x,q.base.y,2,night);}
  if(q.ap.x)for(int i=-2;i<=2;++i)for(int j=-2;j<=2;++j){
   put(q.ap.x+i,q.ap.y+j,std::abs(i)==2||std::abs(j)==2?peach:night);
  }
 }

 void render(const Surface& q,int cs,int sn)const{
  if(cs<0||sn<0||cs>1024||sn>1024)return;
  for(int x=max(7,l);x<min(10,r);++x)
   for(int y=max(38,t);y<min(104,b);++y)put(x,y,ramp(terrain,7,(103-y)*255/65));
  if(r<=29||l>213)return;
  int sign=q.angle<0?-1:1;

  int depth=78*sn+45*cs;
  int pitch=min(q.steep?144:88,26*256*1024/max(1,depth));
  int u=(156*cs+102)/204,v=(90*sn+48)/96;
  int dy=156*sn*pitch/(51*1024),dz=90*cs*pitch/(24*1024);
  int X=(121<<8)-(51*u+24*v)/2,Y=(84<<8)-(51*dy+24*dz)/2;
  int height=(q.steep?26:30)*256/15;
  auto screenX=[&](int x){return sign>0?x:242-x;};
  auto gridline=[&](int x,int y,int dx,int sy){
   stroke(screenX((x+128)>>8),(y+128)>>8,screenX((x+dx+128)>>8),(y+sy+128)>>8,rgb(0x263353),12);
  };
  for(int i=0;i<=8;i++){
   gridline(X+24*v+(51*u*i)/8,Y+(51*dy*i)/8,-24*v,24*dz);
   gridline(X+(8-i)*3*v,Y+3*i*dz,51*u,51*dy);
  }
  int start=(sign>0?l:243-r)*256,end=(sign>0?r:243-l)*256;
  if(!u&&!v)return;
  auto sample=[&](int j,int i){return nibble(q.data[j],sign>0?i:51-i);};
  auto interpolate=[](int a,int d,int fraction,int width){
   return width?a+(d-a)*fraction/width:a;
  };
  for(int j=24;j>=0;--j){
   if(q.gap[j])continue;

   bool lone=j==24||q.gap[j+1];
   if(lone&&j&&!q.gap[j-1])continue;
   int x=X+j*v,y=Y+(23-j)*dz;
   if(x>=end+512||x+51*u+v<start-512)continue;
   int i=u?max(0,(start-512-x-v)/u-1):0;
   x+=u*i;y+=dy*i;
   for(;i<51&&x<end+512;++i,x+=u,y+=dy){

    int tone=sign>0?i:50-i;
    if((tone==25||tone==26)&&(q.missingPlusOne[j]||(!lone&&q.missingPlusOne[j+1])))continue;
    int c=sample(j,i+1),d=sample(j,i);
    if(lone){
     stroke(screenX((x+128)>>8),(y+dz-d*height+128)>>8,
            screenX((x+u+128)>>8),(y+dy+dz-c*height+128)>>8,
            j?ramp(terrain,7,70+(c+d)*6):rgb(0x95fbf8));
     continue;
    }
    int a=sample(j+1,i),b0=sample(j+1,i+1);
    int ya=y-a*height,yb=y+dy-b0*height,yc=y+dy+dz-c*height,yd=y+dz-d*height;
    int tint=(a+b0+c+d)*17/4;
    int light=min(255,max(0,tint+9+min(36,max(-36,(c-a)*7))));
    Color fill=q.mesh?mix(rgb(0x0d1630),rgb(0x243d61),light>>4):ramp(terrain,7,light);
    int stop=min(end,x+u+v);
    for(int k=max(start,(x+255)&~255);k<stop;k+=256){
     int f=k-x;
     int low=f<v?interpolate(yd,ya,f,v):interpolate(ya,yb,f-v,u);
     int high=f<u?interpolate(yd,yc,f,u):interpolate(yc,yb,f-u,v);
     vertical(screenX(k>>8),(min(low,high)+128)>>8,1+((max(low,high)+128)>>8),fill);
    }

    int x0=screenX((x+128)>>8),xa=screenX((x+v+128)>>8),xb=screenX((x+v+u+128)>>8);
    Color ridge=q.mesh?ramp(terrain,7,70+tint*185/255):rgb(0x0d173f);
    if(!q.mesh||j%2)stroke(xa,(ya+128)>>8,xb,(yb+128)>>8,ridge,q.mesh?15:(j%4==3?8:3));
    if(i%3==0)stroke(x0,(yd+128)>>8,xa,(ya+128)>>8,q.mesh?cyan:rgb(0x172744),q.mesh?8:5);
    if(!j)stroke(x0,(yd+128)>>8,screenX((x+u+128)>>8),(yc+128)>>8,rgb(0x95fbf8));
   }
  }
 }
};
}

static __attribute__((noinline)) void tile(const ui::Scene& s,const ui::Op& o,int left,ui::Color* p,int y0,int y1){
 if(o.start>s.used||o.ay<0||int(o.start)+o.ay>std::min(s.used,int(sizeof s.words)))return;
 int origin=left-o.x+o.ax;
 detail::Strip strip{p,origin,std::max(origin,int(o.ax)),std::min(origin+15,o.ax+o.w),
                     std::max(y0,int(o.y)),std::min(y1,o.y+o.h)};
 if(strip.l>=strip.r||strip.t>=strip.b)return;
 auto unpack=[&](auto& value){
  if(sizeof value!=size_t(o.ay))return false;
  std::memcpy(&value,s.words+o.start,sizeof value);
  return true;
 };
 switch(o.rad){
  case detail::signal:{Trace q;if(unpack(q))strip.render(q);break;}
  case detail::spectrum:{Spectrum q;if(unpack(q))strip.render(q);break;}
  case detail::change:{Change q;if(unpack(q))strip.render(q);break;}
  case detail::surface:{Surface q;if(unpack(q))strip.render(q,o.bx,o.by);break;}
  case detail::stability:{Stability q;if(unpack(q))strip.render(q);break;}
  case detail::room:{Room q;if(unpack(q))strip.render(q);break;}
 }
}
}
