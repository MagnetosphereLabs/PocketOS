static void calcPlot(const Scene& c,const Op& o,int left,Color* tile,int y0,int y1){
 const auto* a=reinterpret_cast<const uint8_t*>(c.words+o.start);
 int L=max(6,left),R=min(min(234,left+15),6+int(o.ax));if(L>=R)return;
 int T=max(20,y0),B=min(113,y1);
 auto pixel=[&](int x,int y,Color color,int coverage=15){
  if(x<L||x>=R||y<T||y>=B||coverage<=0)return;
  Color& p=tile[15*y+x-left];p=coverage>=15?color:mix(p,color,coverage);
 };
 auto segment=[&](int x,int y,int u,int v,Color color){
  if(max(x,u)<L-1||min(x,u)>=R+1||min(y,v)>=B||max(y,v)<T||x==248||y==248||u==248||v==248)return;
  int dx=u-x,dy=v-y,n=max(abs(dx),abs(dy));if(!n){pixel(x,y,color);return;}
  int xx=x*256,yy=y*256,ax=dx*256/n,ay=dy*256/n;
  for(int i=0;i<=n;i++,xx+=ax,yy+=ay){
   if(abs(dx)>=abs(dy)){
    int f=(yy&255)>>4;pixel((xx+128)>>8,yy>>8,color,18-f);pixel((xx+128)>>8,(yy>>8)+1,color,3+f);
   }else{
    int f=(xx&255)>>4;pixel(xx>>8,(yy+128)>>8,color,18-f);pixel((xx>>8)+1,(yy+128)>>8,color,3+f);
   }
  }
 };
 for(int pos=0;pos+3<=o.ay;){
  int mode=a[pos],n=a[pos+2];Color col=a[pos+1]?o.c:c.accent;pos+=3;
  int stride=mode==6?2*n:mode==7||mode==3?4:mode==2||mode==4?2:1;
  if(pos+n*stride>o.ay)return;
  auto b=a+pos;pos+=n*stride;
  if(mode==0||mode==8){
   for(int x=max(7,L);x<=min(R,n+5);x++){
    int k=x-6;if(mode==8&&k%7>3)continue;
    segment(x-1,b[k-1]-7,x,b[k]-7,col);
   }
  }else if(mode==5){
   for(int x=L;x<R;x++){
    int k=x-6,lo=a[3+k]-7,hi=b[k]-7;if(lo==248||hi==248)continue;
    for(int y=max(T,min(lo,hi)+1);y<min(B,max(lo,hi));y++)pixel(x,y,col,(x+y)%6?3:6);
   }
  }else if(mode==6||mode==2){
   for(int k=0;k<(mode==6?n*n:n);k++){
    int x=b[2*k]-7,y=b[2*k+1]-7;
    if(k&&(mode==2||k%n))segment(b[2*k-2]-7,b[2*k-1]-7,x,y,col);
    if(mode==6&&k>=n)segment(b[2*(k-n)]-7,b[2*(k-n)+1]-7,x,y,o.c);
   }
  }else for(int i=0;i<n;i++){
   int x=b[i*stride]-7,y=b[i*stride+1]-7;
   if(mode==4){for(int j=-2;j<=2;j++)for(int k=-2;k<=2;k++)if(j*j+k*k<=5)pixel(x+j,y+k,col);}
   else if(mode==3)segment(x,y,b[4*i+2]-7,b[4*i+3]-7,col);
   else if(mode==7){
    for(int k=max(x,L);k<min(R,b[4*i+2]-6);k++)for(int j=max(T,b[4*i+3]-7);j<min(B,y);j++)pixel(k,j,col,10);
   }
  }
 }
}
