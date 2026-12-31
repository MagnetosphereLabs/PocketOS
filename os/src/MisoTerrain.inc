void bank(Scene& c,int r,int x,int y,int tiles){
 if(tiles>=2)c.sprite(x,y,*land::Bank[r],false,tiles/2);
 if(tiles%2)c.sprite(x+(tiles-1)*32,y,*land::Half[r]);
}
void crosswind(Scene& c,const Pad& p,int i,int cam){
 const auto m=stepAt(i).mark;
 if(m!=Updraft&&m!=Tailwind&&m!=Headwind)return;
 int left=p.x+p.w-38-cam;
 int width=g.pads[i+1].x-cam+4-left;
 for(int j=0;j<5;j++){
  int f=int(g.time/10+35*j)%87;
  int x=m==Updraft?left+9+(j*19)%(width-9):left+width*(m==Tailwind?f:87-f)/87;
  int y=m==Updraft?p.y-5-f*3/4:p.y-12-(j*11)%49+wave(g.time+280*j,1230,5);
  c.sprite(x-4,y-5,(g.time/160+j)%2?land::Petal0:land::Petal1,m==Headwind);
 }
}
void newSurface(Scene& c,int region,int cam,int i){
 const auto& p=g.pads[i];const auto& s=stepAt(i);
 const int r=region-6,x=p.x-cam,y=p.y,m=x+p.w/2;
 const uint32_t time=g.time+i*541;
 switch(s.kind){
 case Earth:case Reef:
  if(s.mark==Straw){
   bank(c,r,x,y+17,s.tiles);
   c.sprite(x,y,land::Bale,false,s.tiles);
   if(g.foot==i&&g.land)for(int j=0;j<4;j++){
    c.box(roundPos(g.x)-cam+(j&1?1:-1)*(12+j+6-g.land/15),y-6-j*2,3,1,Gold);
   }
  }else if(s.kind==Reef){

   if(deck(i)){
    bank(c,r,x,y,s.tiles);
    c.sprite(x,sea(g.time)-2,*land::Surf[g.time/184%4],false,s.tiles);
   }
  }else{
   bank(c,r,x,y,s.tiles);
   if(s.mark!=Secret&&s.mark!=Loft){
    int edge=(i%2||i+1==g.count)?x+2:x+p.w-28;
    c.sprite(edge,y-19,*land::Edge[r],i%2);
   }
  }
  if(i==0)c.sprite(x+65,y-16,a::Post);
  if(i+1==g.count)c.sprite(x+p.w-63,y-14,a::Bed);
  crosswind(c,p,i,cam);
  break;
 case Awning:
  c.sprite(x,y,land::Canvas);
  if(p.timer&&p.timer<200)c.line(x+3,y+7,x+60,y+7,rgb(0xffcc8d));
  break;
 case Wheel:{
  const int u=p.base-cam+32,v=s.y+16;
  c.box(u-6,v,12,136-v,rgb(0x54314b));
  c.box(u-4,v,3,136-v,rgb(0xb96849));
  c.sprite(u-21,v-21,*land::Hub[11-(time%3360)*12/560%12]);
  c.line(u,v,m,y+5,rgb(0x492738));
  c.line(u+1,v,m+1,y+5,rgb(0xf4bc62));
  c.sprite(x,y,*land::Plank[r],false,s.tiles);
  break;
 }
 case Sling:
  for(int j:{-1,1}){
   int u=p.base-cam+32+j*19;
   c.line(u,0,m+j*27,y+4,rgb(0x37243d));
   c.line(u+1,0,m+j*27+1,y+4,rgb(0xe2ad78));
  }
  c.sprite(x,y,*land::Plank[r],false,s.tiles);
  c.box(x+3,y+8,58,6,rgb(0x532f42));
  c.box(x+5,y+9,54,3,rgb(0xad6145));break;
 case Lily:
  c.sprite(x,y,land::Leaf);
  if(p.timer&&p.timer<550)c.sprite(m-16,y+5,*ripples[p.timer/185%3]);
  break;
 case Shard:
  if(deck(i))c.sprite(x,y,*land::Gem[p.timer<380?0:p.timer<760?1:2]);
  else for(int j=0;j<5;j++){
   int pos=p.timer<1790?(p.timer-1170)*(p.timer-1170)/3000:std::min(17,(2550-p.timer)/20);
   c.sprite(x+5+j*12,y+pos+(j%2)*4,a::Spark);
  }
  break;
 case Boat:c.sprite(x,y,land::Skiff);break;
 default:c.sprite(x,y,*land::Plank[r],false,s.tiles);break;
 }
 if(s.mark==Chime)c.sprite(m-13,y-19,land::Edge3);
 if(shelves(i)){
  const auto pt=perch(p);const int xx=pt.x-cam,yy=pt.y;
  if(!r&&s.mark==Secret){
   c.sprite(xx-24,yy-27,land::Attic);
   c.box(xx-20,yy+7,40,y-yy-7,rgb(0xb45c45));
   c.box(xx-18,yy+7,36,y-yy-7,rgb(0xe99864));
  }
  if(r==3){
   c.sprite(xx-32,yy,land::Gem0);
   if(s.mark==Chime&&g.echo<1100)c.sprite(xx-2,yy-6+wave(g.time,600,3),a::Spark);
  }else{
   c.sprite(xx-32,yy,*land::Plank[r],false,2);
   if(s.mark==Secret&&r!=0)c.sprite(xx-28,yy-19,*land::Edge[r]);
  }
 }
}
void shore(Scene& c,int region,int cam){
 uint32_t t=g.time;
 if(region==11){
  int edge=sea(t);
  for(int k=0;k<6;k++)if(g.born[k]&&t-g.born[k]<1080&&g.printY[k]+5<edge){
   c.sprite(g.prints[k]-cam-3,g.printY[k]+1+k%2,land::Print);
  }
 }else if(region==8||region==12){
  c.sprite(-cam%32,region==8?118:122,*land::Wake[t/191%4],false,9);
 }
}
