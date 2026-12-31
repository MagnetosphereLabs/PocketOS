constexpr Color cream=rgb(0xfff8d6),white=rgb(0xffffff),navy=rgb(0x192c4c),
                gold=rgb(0xffdc62),aqua=rgb(0x6ef0dd);
struct Sky { Color zenith,horizon,disc; };
constexpr Sky skies[]={
 {rgb(0x49bbf8),rgb(0xfff6b1),rgb(0xffe573)},
 {rgb(0x428de4),rgb(0xb3fff5),rgb(0xffefad)},
 {rgb(0x178b9a),rgb(0xddf7ba),rgb(0xf4ffbd)},
 {rgb(0x497db8),rgb(0xf6f4ee),rgb(0xffe1a2)},
 {rgb(0x5b4696),rgb(0xffae86),rgb(0xffdf93)},
 {rgb(0x9d8cf1),rgb(0xffe7b4),rgb(0xfff6c8)}
};
int bob(unsigned t){
 constexpr int8_t wave[]={0,1,2,3,4,4,3,2,1,0,-1,-2,-3,-4,-4,-3,-2,-1};
 return wave[t%18];
}
void ribbon(Scene& c,const Ribbon& r,const NimImage*const* tiles){
 const int w=tiles[0]->w;
 int x=-r.offset/96;
 for(int i=0;i<3&&x<240;++i,x+=w)art(c,*tiles[r.worlds[i]],x,135-tiles[0]->h);
}
void landscape(Scene& c){
 auto& a=run();
 const unsigned k=a.world();
 const unsigned next=k==5&&!a.endless?k:(k+1)%6;
 const auto l=skies[k],r=skies[next];
 const int blend=!a.count?0:std::clamp((int(a.cleared%Leg)-9)*5+active().progress(5),0,15);
 c.bg=mix(l.zenith,r.zenith,blend);
 c.surface(-1,-1,242,137,1,c.bg,mix(l.horizon,r.horizon,blend),c.bg);
 const int sunY=33+bob(a.frames/24);
 c.dot(205,sunY,14,mix(l.disc,r.disc,blend));
 c.dot(205,sunY,11,cream);
 if(k==4){
  for(int i=0;i<13;++i){
   const int x=(21+i*87)%234,y=7+(i*37)%56;
   if((a.frames/14+i)%7==0)c.sprite(x-4,y-4,star);
   else c.box(x,y,1,1,white);
  }
 }
 const NimImage& cloud=*mist[k>=4?1:k==2?2:0];
 for(int i=0;i<3;++i){
  const int x=(376+i*107-int((a.air/96)%322))%322-74;
  art(c,cloud,x,i==1?6:i==2?50:27,i==0);
 }
 ribbon(c,a.far,hills);
 ribbon(c,a.near,grove);
}
void mark(Scene& c,int x,int y,int w,const char* label,Face f=Mini,Color col=white){
 c.box(x-w/2,y-8,w,16,navy,6);
 c.text(x,y,label,f,col,w-4,1);
}
void toggle(Scene& c,int x,int y,bool selected){
 c.text(x,y,selected?"Endless":"Trail",Nav,cream,68,1);
 for(int d:{-1,1}){
  const int arrow=x+38*d;
  c.line(arrow,y,arrow-4*d,y-4,gold);
  c.line(arrow,y,arrow-4*d,y+4,gold);
 }
}
void portraitAt(Scene& c,int x,int y){
 const auto& a=run();
 const bool title=a.phase==Title;
 const unsigned t=a.frames;

 constexpr int blink=12,rest=13,sing=14,folded=15;
 constexpr uint8_t cycle[]={0,0,1,2,3,4,5,6,6,7,8,8,9,10,10,11};
 int pose=title?cycle[(t/2)%16]:a.phase==Fallen?rest:a.phase==Home?sing:folded;
 if(title&&pose==6&&t/32%6==5)pose=blink;
 art(c,*portrait[pose],x-37,y-32);
}
void title(Scene& c){
 const auto& a=run();
 const int y=57+bob(a.frames/4);
 art(c,logo,108,4);
 c.sprite(89,13,star);
 c.sprite(194,31,star);
 portraitAt(c,61,y);
 c.sprite(95,y-14,berry);
 c.sprite(25,y+21,star);
 char b[24];
 std::snprintf(b,sizeof b,"Best %u",unsigned(best(a.selected)));
 c.text(151,53,b,Nav,navy,130,1);
 c.surface(96,65,110,25,12,rgb(0x29496b),navy,rgb(0x375374));
 toggle(c,151,77,a.selected);
 c.box(93,97,116,29,navy,10);
 c.surface(95,98,112,24,8,cream,gold,white);
 c.box(101,102,17,16,navy,4);
 c.text(110,110,"A",Nav,cream,16,1);
 c.text(125,110,"=",Mini,navy,11,1);
 c.text(165,110,"Flap to fly",Nav,navy,72,1);
}
void tally(Scene& c,int x,unsigned count){
 char b[12];
 if(count>999)std::snprintf(b,sizeof b,"%uk",std::min(99u,count/1000));
 else std::snprintf(b,sizeof b,"%u",count);
 c.text(x,98,b,Mini,cream,21);
}
void results(Scene& c){
 const auto& a=run();
 c.surface(86,2,152,131,12,rgb(0x203d60),rgb(0x101c36),rgb(0x2c5270));
 mark(c,43,14,44,"Pip",Nav,gold);
 portraitAt(c,43,55);
 if(a.phase==Fallen){
  c.sprite(11,23,star);
  c.sprite(57,23,star);
 }else if(a.phase==Home)c.sprite(65,28,feather);
 char b[24];
 c.box(4,89,78,19,navy,7);
 c.sprite(8,93,berry);
 tally(c,21,a.berries);
 c.sprite(44,91,feather);
 tally(c,60,a.feathers);
 std::snprintf(b,sizeof b,"%s %u",a.endless?"Endless":"Trail",a.world()+1);
 mark(c,43,120,78,b);
 const auto centered=[&](int y,const char* s,Face f,Color color){
  c.text(163,y,s,f,color,140,1);
 };
 if(a.phase==Restart){
  centered(21,"Restart?",Hero,white);
  centered(46,"Replace this run",Nav,cream);
  centered(64,"Esc = Cancel",Mini,arcade_menu::soft);
 }else{
  arcade_menu::results(c,a.phase==Paused?"Paused":a.phase==Home?"Trail clear!":
                         a.record?"New best!":"Flight over",a.score,best(a.endless),gold);
 }
 if(a.checkpoint.visible()){
  const unsigned t=a.checkpoint.frame%16;
  constexpr uint8_t beat[]={0,1,3,5,6,7,9,10};
  if(a.checkpoint.busy())toggle(c,163,86,a.selected);
  a.checkpoint.lane(c,162,a.checkpoint.busy()?112:101,navy,white,aqua,
                    *birdArt[beat[t%8]],bob(t)/2);
  return;
 }
 if(a.phase==Paused)centered(86,"R = Restart    Esc = Exit",Mini,cream);
 else toggle(c,163,86,a.selected);
 arcade_menu::action(c,98,102,132,a.phase==Paused?"A = Resume":
                     a.phase==Restart?"Enter = Restart":"A = Retry",aqua);
}
void obstacle(Scene& c,const Gate& g){
 const int x=g.column()-14;
 const Sprite& upper=*high[g.world()];
 c.sprite(x,g.center-g.half+1-upper.h,upper,g.mirror,1,1,true);
 c.sprite(x,g.center+g.half,*low[g.world()],!g.mirror);
}
void play(Scene& c){
 auto& a=run();
 const int wind=active().wind;
 if(wind){
  for(unsigned i=0;i<6;++i){
   const int x=(319+i*87-int((a.air/6)%270))%270-25;
   const int y=(169+int(i)*33+wind*int((a.frames/2)%135))%135;
   c.line(x,y,x+16,y-4*wind,white);
   c.line(x+6,y+2,x+12,y+2-wind,cream);
  }
 }
 for(int i=0;i<a.count;++i){
  const Gate& g=a.gates[i];
  const int x=g.column(),y=g.center;
  if(x<-15||x>=255)continue;
  obstacle(c,g);
  if(g.item==Berry)c.sprite(x-5,y-5,berry);
  if(g.item==Feather){
   c.sprite(x-7,y-7,feather);
   const int side=a.frames/12%2?1:-1;
   c.sprite(x-4+side*10,y-4-side*6,star);
  }
 }
 const int y=(a.bird.y+Unit/2)/Unit;
 if(a.flash){
  for(int i=0;i<4;++i){
   const int r=24-int(a.flash);
   const int dx=r*(i%2?-1:1)/2,dy=(i<2?-r:r)/2;
   if(a.flash>=6)c.sprite(X+dx-4-r,a.pickupY+dy-4,star);
   else c.box(X+dx-r,a.pickupY+dy,2,2,cream);
  }
 }
 const unsigned t=a.flapAge;

 constexpr uint8_t flight[]={0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,6,7,7,7,8,8,8,9,9,9,10,10};
 const int pose=t<sizeof flight?flight[t]:11;
 if(t<8){
  c.box(X-16-int(t),y+4,6,1,white);
  c.box(X-19-int(t),y+1,3,1,cream);
 }
 char b[24];
 std::snprintf(b,sizeof b,"%u",unsigned(a.score));
 const Face scoreFace=a.score>99999?Mini:Nav;
 const int w=width(b,scoreFace)+12;
 mark(c,3+w/2,11,w,b,scoreFace);
 if(combo(a.chain)>1){
  std::snprintf(b,sizeof b,"x%d",combo(a.chain));
  mark(c,15+w,11,23,b,Mini,gold);
 }
 if(a.banner){
  const char* name=names[a.world()];
  const int offset=std::min(0,int(a.banner)-8)*3;
  int room=width(name,Mini)+14;
  mark(c,std::min(139,196-room/2),11+offset,room,name,Mini,cream);
 }
 c.box(199,3,38,16,navy,6);
 if(a.endless&&a.cleared>9999)std::snprintf(b,sizeof b,"%uk",std::min(999u,a.cleared/1000));
 else if(a.endless)std::snprintf(b,sizeof b,"%u",a.cleared);
 else std::snprintf(b,sizeof b,"%u/6",a.world()+1);
 c.text(218,10,b,Mini,cream,35,1);
 c.box(203,15,30,2,rgb(0x375374));
 c.box(203,15,int((a.cleared%Leg*30+active().progress(30))/Leg),2,gold);
 if(a.flash&&a.gain){
  const int lift=a.pickupY-14-(24-int(a.flash))/2;
  std::snprintf(b,sizeof b,"+%d",a.gain);
  c.text(X+16,lift+1,b,Mini,white,38);
  c.text(X+16,lift,b,Mini,navy,38);
 }
 c.sprite(X-12,y-11,*birdArt[pose]);
}
void paint(Scene& c){
 landscape(c);
 switch(run().phase){
 case Title:title(c);break;
 case Flight:play(c);break;
 default:results(c);break;
 }
}
