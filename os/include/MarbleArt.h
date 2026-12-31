#pragma once
#include "Paint.h"
#include "MarbleWorld.h"

namespace marble {
namespace art {
inline void ball(ui::Scene& c,int x,int y,int radius,int skin,int phase,int height,bool ghost,int fx=0,int fy=0){
 if(c.n>=100||radius<1||radius>60)return;
 int top=y-height-radius;
 c.ops[c.n++]={int16_t(x-radius),int16_t(top),int16_t(2*radius+3),
   int16_t(2*radius+4+height),uint16_t(ghost),uint16_t(phase&255),17,uint8_t(skin),
   int16_t(radius),int16_t(height),int16_t(fx),int16_t(fy)};
}
inline void prop(ui::Scene& c,int cell,int kind,int world,int detail,int frame) {
 if(c.n>=100)return;

 c.ops[c.n++]={int16_t(cx(cell)-6),int16_t(cy(cell)-8),12,15,
  uint16_t(kind),uint16_t(frame),18,uint8_t(world),int16_t(detail),0,0,0};
}
}
inline void orb(ui::Scene& c,int x,int y,int radius,int skin,int phase=0){
 art::ball(c,x,y,radius,skin,phase,0,false);
}
inline void board(ui::Scene& c,const World& w,int skin,int ghostX=-1,int ghostY=-1,int ghostZ=0){
 static_assert(Cols==19&&Rows==10&&Cell==12);
 if(c.n>=100||c.filled+Count>int(sizeof c.cells))return;
 auto* map=c.cells+c.filled;
 std::memcpy(map,w.cells,Count);
 c.ops[c.n++]={0,11,240,124,0,uint16_t(c.filled),16,w.world,Cols,Rows,0,0};
 c.filled+=Count;
 const int tick=w.ticks&0x7fffffff;
 int span=-1;
 for(int i=0;i<Count;i++){
  const auto t=tile(w,i);
  int detail=0,frame=0;
  switch(t){
   case Floor:case Start:case Ice:case Snow:continue;
   case Hole:
    if(!w.broken||(w.fallen[0]!=i&&(w.broken<2||w.fallen[1]!=i)))continue;

    map[i]&=15;break;
   case Crack:
    map[i]&=15;
    if(w.last==i)frame=w.fall?5:std::min(4,w.crackAge/10);
    break;
   case Exit:detail=w.locked;frame=(tick/13)&7;break;
   case Crystal:

    map[i]&=15;frame=((w.ticks/12u+unsigned(i))&7u);break;
   case Pad:detail=!w.locked;break;
   case Gate:
    detail=int(open(w,i))|((direction(w,i)&1)<<1)|(w.detail[i]&12);
    if(timed(w,i)){

     unsigned phase=(w.ticks+unsigned(i)*17u)%200u;
     frame=phase<116?(phase>=88?1:0):2+(phase-116)/14;
    }
    break;
   case Flag:detail=w.checkpoint==i;break;
   case Belt:detail=w.detail[i];frame=(tick/6)%5;break;
   case Bumper:if(w.world==2||w.world==5)frame=(tick/7)&3;break;
   case Magnet:detail=(tick/160)&1;frame=(tick/10)&7;break;
   case Ramp:
    detail=w.detail[i];if((detail&8)&&i==w.last)frame=std::clamp(int(w.z+.5f),0,3);
    break;
   case Bridge:span=i;continue;
  }
  art::prop(c,i,t,w.world,detail,frame);
 }
 const int x=int(w.x),y=int(w.y),z=std::clamp(int(w.z+.5f),0,std::max(0,y-14));
 const bool showGhost=ghostX>=0&&ghostX<240&&ghostY>=14&&ghostY<135;
 auto echo=[&](){art::ball(c,ghostX,ghostY,3,0,0,std::clamp(ghostZ,0,ghostY-14),true);};
 auto marble=[&](){
  const int r=w.fall?std::min(3,(int(w.fall)+5)/16):3;

  int fx=int((w.x-x)*8),fy=int((w.y-y)*8);
  art::ball(c,x,y,r,skin,(x*8+fx)*2+y*8+fy,z,false,fx,fy);
 };
 if(showGhost&&!ghostZ)echo();
 if(!w.deck&&z==0)marble();
 if(span>=0)art::prop(c,span,Bridge,w.world,0,0);
 if(showGhost&&ghostZ)echo();
 if(w.deck||z>0)marble();
}
}
