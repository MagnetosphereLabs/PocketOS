namespace visuals {
#include "NimArt.inc"
constexpr int8_t wave[]={0,2,3,4,4,4,3,2,0,-2,-3,-4,-4,-4,-3,-2};
constexpr Color cream=rgb(0xfff5d7),navy=rgb(0x132e40),sea=rgb(0x176861),gold=rgb(0xffcf59);
}
const char* name(int k){
 static const char*const names[]={"Fig","Pepper","Miso","Bram","Mochi","Cloud","Ash","Snow","Sable","Roux","Frost","Fern","Penny","Pip","Ink","Moss","Flint","Reef"};
 return names[unsigned(k)%18];
}
const char* breed(int k){
 static const char*const breeds[]={"Ginger tabby","Tuxedo","Birman","Beagle","Corgi","Sheepdog","Timber wolf","Arctic wolf","Black wolf","Red fox","Arctic fox","Fennec","Cockatiel","Barn owl","Crow","Fern drake","Ember drake","Tide drake"};
 return breeds[unsigned(k)%18];
}
void pill(Scene& c,const char* text,int x,int y,bool active,int align){
 using namespace visuals;
 int w=std::min(236,width(text,Mini)+12);
 int lo=std::max(1,std::min(239-w,x-(align==1?w/2:align==2?w:0)));
 c.box(lo,y-8,w,16,active?sea:navy,6);
 c.text(lo+w/2,y,text,Mini,active?rgb(0xffefb2):cream,w-8,1);
}
void pet(Scene& c,int k,int x,int y,Pose pose,int timeMs,bool flip,int wear,int age,int scale){
 using namespace visuals;
 if(unsigned(k)>=18)return;
 unsigned t=unsigned(timeMs);
 int f=0;
 switch(pose){
 case Front:case Angle:case Side:{
  unsigned local=t+unsigned(k)*487;
  static const uint8_t ease[]={0,1,2,3,2,1};
  f=5*int(pose)+(local%3850<107?4:ease[local/265%6]);break;}
 case Walk:f=15+t/75%8;break;
 case Run:f=23+t/40%8;break;
 case Sleep:f=31+(t/500%4==3?1:t/500%4);break;
 case Eat:f=34+t/160%5;break;
 case Happy:f=39+(t/155%4==3?1:t/155%4);break;
 case Sad:f=42+t/420%2;break;
 case Paw:f=44+t/120%4;break;
 case Leap:f=48+t/145%2;break;
 }
 const int i=50*k+f;auto& img=petsheet[i];auto& a=petsheetAnchor[i];
 int ratio=(age<=3?6:age<30?7:8)*scale;
 int ox=flip?img.w-1-a[0]:a[0];
 if(pose!=Leap&&pose!=Sleep)c.box(x-2*ratio,y-1,4*ratio,3,rgb(0x354450),1);
 nimArt(c,img,x-(ox*ratio+4)/8,y-(a[1]*ratio+4)/8,flip,ratio);
 if(wear&&pose!=Sleep&&pose!=Eat&&pose!=Sad&&pose!=Run&&pose!=Walk&&pose!=Leap){
  int sig=flip?-1:1,face=pose==Side?10:pose==Front?6:7;
  int xx=x+sig*(face-6)*ratio/8,yy=y-15*ratio/8;
  if(wear==1){
   c.box(xx-7*ratio/8,yy,14*ratio/8,4*scale,rgb(0xd84845),2);
   c.box(xx-5*ratio/8,yy+scale,9*ratio/8,scale,gold);
  }else{
   int h=y-(int(img.h)-7)*ratio/8;
   c.line(xx-4*scale,h+scale,xx+3*scale,h-4*scale,rgb(0x235c45));
   c.box(xx-3*scale,h-4*scale,6*scale,4*scale,rgb(0x7ec858),2);
  }
 }
}
void room(Scene& c,const State& s){
 using namespace visuals;
 int p=s.phase;
 art(c,lodge[(s.d.home.layout&1)*6+p],0,0);
 art(c,glassPane[s.season*6+p],12,11);
 art(c,embers[s.t/98%14],164,43);
 int a=s.hour%12*60+s.minute;
 for(int i=0;i<2;i++){
  float rad=(i?s.minute*12:a)*.00872664626f;
  c.line(120,22,120+lroundf((i?7:5)*sinf(rad)),22-lroundf((i?7:5)*cosf(rad)),rgb(0x39172e));
 }
 int pend=120+wave[s.t/106%16]/2;
 c.line(120,34,pend,41,gold);c.dot(pend,41,2,gold);
 if(s.d.cleared){
  c.box(131,78,17,4,rgb(0xe3994b),1);c.box(135,75,9,3,gold,1);
  c.box(136,64,7,11,rgb(0x1da1ac),3);c.box(138,62,3,10,s.t%1300<650?rgb(0xb2ffff):rgb(0x79eae8),1);
 }
}
void meadow(Scene& c,const State& s,bool clean){
 using namespace visuals;
 const int i=s.season*6+s.phase;
 art(c,sky[s.phase],0,0);art(c,clean?lawn[i]:garden[i],0,0);
 if(!clean&&(s.phase==0||s.phase>=3)){
  for(int x:{177,197,212,217})c.box(x-1,63,3,5,gold,1);
  c.dot(187,51,2,gold);
 }
 for(unsigned k=0;k<6;k++){
  int x=(k*41+world[0].w+s.t/315+wave[(s.t/115+k*3)%16])%240;
  int y=(k*73+s.t/(56+8*k))%116;
  if(s.season==3||s.season==0)c.box(x,y,2,2,s.season?cream:rgb(0xffb9b7));
  else if(s.season==2)c.line(x,y,x+2,y+1,rgb(0xffbf42));
  else if(y>48&&s.t/400%3!=k%3)c.dot(x,y,1,gold);
 }
}
void atlas(Scene& c){art(c,visuals::world[0],0,0);}
void cave(Scene& c,int region,int timeMs){
 using namespace visuals;
 art(c,backdrop[region&7],0,0);
 for(int j=0;j<3;j++)c.box(19+j*104+wave[(unsigned(timeMs)/120+j)%16],92-(unsigned(timeMs)/58+19*j)%58,2,2,j==1?gold:cream);
}
void treasure(Scene& c,int x,int base,bool open){art(c,visuals::coffer[int(open)],x-18,base-27);}
void monster(Scene& c,int id,int x,int base,int t,int pose){
 using namespace visuals;
 unsigned beat=unsigned(t)/305%4;
 int n=(id&15)*6+(pose==0?int(beat==3?1:beat):std::min(3,pose)+2);
 art(c,beasts[n],x-beastsAnchor[n][0],base-beastsAnchor[n][1]);
}
