#include "MisoStoryArt.inc"
inline void morning(Scene& c,uint32_t t){
 namespace s=story;
 constexpr const Sprite* curtain[]={&s::Drape0,&s::Drape1,&s::Drape2,&s::Drape1};
 const int ms=int(t);
 const auto prog=[&](int start,int dur){return std::clamp((ms-start)/float(dur),0.f,1.f);};
 const auto smooth=[](float f){return f*f*(3-2*f);};
 c.bg=Ink;
 c.sprite(95,7,s::Village);
 c.sprite(0,0,s::Room);
 c.sprite(88,6,*curtain[t/270%4],true);
 for(int i=0;i<8;i++){
  int y=(ms/53+i*29)%78;
  int x=117+i*21%96-y*2/3+wave(t+217*i,2100,3);
  if(y<70&&(t/210+i)%5<3)c.box(x,47+y,1,1,rgb(0xffefac));
 }
 c.sprite(48,103,a::Bed);
 if(ms>=350&&ms<3420){
  if(ms<1230){
   float f=prog(350,880),p=1-(1-f)*(1-f);
   bird(c,211-int(54*p),32+int(43*f+7*f*(1-f)),t,true);
  }else if(ms<2750){
   bool sing=(ms>=1420&&ms<1570)||(ms>=1800&&ms<1950);
   c.sprite(148,67-(sing?1:0),sing?s::Chirp:s::Perch,ms<2530);
  }else{
   float f=prog(2750,670);
   bird(c,157+int(62*f),75-int(38*f+40*f*(1-f)),t);
  }
 }
 const Sprite* cat=&a::Nap0;
 int x=64,y=109;
 if(ms<1540){
  cat=(t/495)%2?&a::Nap0:&a::Nap1;
  if(ms<1050)c.sprite(x+9,y-22-(t/103)%8,a::Doze);
 }else if(ms<1710)cat=&a::Low0;
 else if(ms<1850)cat=&a::Sit6;
 else if(ms<2810)cat=(ms>2150&&ms<2240)?&a::Sit6:&a::Sit7;
 else if(ms<3460){
  float f=prog(2810,650);
  x+=int(f*f*49);y+=int(4*std::min(1.f,4*f));
  cat=ms<3010?&a::Low1:running[(x-64)/3%8];
 }else if(ms<4010){
  float f=prog(3460,550);
  x=113+int(f*40);y=113-int(33*f+98*f*(1-f));
  cat=f<.57f?&a::Jump0:&a::Fall0;
 }else if(ms<4450){
  x=153;y=80;
  cat=ms<4130?&a::Land0:ms<4330?&a::Sit7:&a::Low1;
 }else{
  float f=prog(4450,500);
  x=153+int(f*80);y=80-int(25*f+50*f*(1-f));
  cat=f<.58f?&a::Jump1:&a::Leap1;
 }

 c.sprite(x-16,y-23,dressed(*cat));
 if(x>198)c.sprite(217,10,s::Edge);
 c.sprite(191,6,*curtain[(t/220+1)%4]);
 if(ms>4990)c.luminance=uint8_t(255*(1-smooth(prog(4990,210))));
 else if(ms<250)c.luminance=uint8_t(255*smooth(prog(0,250)));
}
inline void nest(Scene& c,uint32_t t){
 namespace s=story;
 constexpr const Sprite* beams[]={&s::Beam0,&s::Beam1,&s::Beam2,&s::Beam3,&s::Beam4,
                                  &s::Beam5,&s::Beam6,&s::Beam7,&s::Beam8};
 const int ms=int(t);
 const auto prog=[&](int start,int dur){return std::clamp((ms-start)/float(dur),0.f,1.f);};
 c.bg=Ink;
 c.sprite(0,0,s::Bay);
 int j=(ms+450)%2800;
 if(j<1800)c.sprite(55,10,*beams[j/200]);
 for(int i=0;i<13;i++){
  int y=69+i*7%21+i%3;
  int x=147+wave(t+527*i,2350+i*53,4+i);
  c.box(x,y,2+(i+t/330)%6,1,(t/320+i)%3?rgb(0x8caecd):Paper);
 }
 for(int i=0;i<4;i++)if((t/163+i*3)%11==0)c.sprite(85+i*28,12+i*17%21,a::Spark);
 if(ms>=400&&ms<1850){

  float f=prog(400,1450);
  int x=20+int(166*f+142*f*(1-f));
  int y=4+int(81*f-36*f*(1-f))+int(wave(t,500,2)*(1-f));
  bird(c,x,y,t);
 }
 c.sprite(0,0,s::Loft);
 c.sprite(57,104,a::Bed);
 if(ms>=1850){
  bool sing=(ms>=2080&&ms<2270)||(ms>=4030&&ms<4160);
  c.sprite(176,78-(sing?1:0),sing?s::Chirp:s::Perch,true);
 }
 for(int i=0;i<3;i++){
  const int age=ms-1560-i*148;
  const bool call=age>805&&age<1900&&((age-805)/180)%2==0;
  int rise=age<0?0:age<240?age/40:age<2600?6:age<2960?6-(age-2600)/90:2;
  c.sprite(144+i*10,78-rise-(call?2:0),call?s::Call:s::Peep,i==0);
 }
 c.sprite(138,79,s::Nest);
 if(ms>=1000){
  const int x=-16+int(89*prog(1000,1800));
  const int y=114-int(4*prog(2430,240));
  const Sprite* cat=nullptr;
  if(ms<2800)cat=walking[((ms-1000)/65)%8];
  else if(ms<4310)cat=ms>3560&&ms<3680?&a::Sit6:&a::Sit7;
  else if(ms<4630)cat=ms<4480?&a::Sit9:&a::Sit6;
  else if(ms<4860)cat=&a::Low0;
  else cat=((ms-4860)/540)%2?&a::Nap0:&a::Nap1;
  c.sprite(x-16,y-23,dressed(*cat));
  if(ms>=5150)for(int i=0;i<2;i++){
   int age=(ms-5150)-i*520;
   if(age>=0&&age%1600<1000)c.sprite(x+8+age%1600/170,y-20-age%1600/90,a::Doze);
  }
 }
 if(ms<230)c.luminance=uint8_t(255*prog(0,230));
}
