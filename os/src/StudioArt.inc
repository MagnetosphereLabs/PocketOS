namespace art {
using ui::rgb;
using ui::Color;
template<int W,int H> struct Raster {
 uint8_t bits[(W+1)/2*H]{};
 constexpr void put(int x,int y,int c){
  uint8_t& v=bits[y*((W+1)/2)+x/2];
  v=(x&1)?(v&240)|c:(v&15)|(c<<4);
 }
 constexpr ui::Sprite image(const Color* pal)const{return {W,H,bits,pal};}
};
template<int w,int h,bool black>constexpr auto keyTexture(){
 Raster<w,h> img;
 for(int y=0;y<h;y++)for(int x=0;x<w;x++){
  int edge=x<w-1-x?x:w-1-x,bot=h-1-y;
  int slope=y<3?1:y<9?2:y<h/3?3:y<h-11?4:5;
  if(bot<3&&edge+bot<2)continue;
  if(bot==0)slope=9;
  else if(bot<4)slope=8;
  else if(bot==4)slope=7;
  else if(!edge)slope=x?8:6;
  else if(bot==5)slope=6;
  else if(black&&edge==1)slope=x>3?2:5;
  img.put(x,y,slope);
 }
 return img;
}
constexpr Color ivory[]={0,rgb(0x9c9d9b),rgb(0xd2d3cc),rgb(0xe4e5dd),rgb(0xf2f1e8),rgb(0xfaf9f2),rgb(0xffffff),rgb(0xe3e3da),rgb(0xa2a9b1),rgb(0x626974)};
constexpr Color mint[]={0,rgb(0x228884),rgb(0x38bbb2),rgb(0x53dccb),rgb(0x6af9da),rgb(0x97ffe4),rgb(0xbaffe7),rgb(0x60e1c8),rgb(0x2b918e),rgb(0x195a66)};
constexpr Color ebony[]={0,rgb(0x050910),rgb(0x111623),rgb(0x1a2230),rgb(0x212b39),rgb(0x2e3949),rgb(0x535d6c),rgb(0x151b2a),rgb(0x10141f),rgb(0x080910)};
constexpr Color teal[]={0,rgb(0x123745),rgb(0x144756),rgb(0x165260),rgb(0x087e7e),rgb(0x15a29a),rgb(0x4fedd7),rgb(0x0d7a80),rgb(0x15666c),rgb(0x043e46)};
constexpr auto wKey=keyTexture<24,84,false>();
constexpr auto cap=keyTexture<7,84,false>();
constexpr auto endCap=cap.image(ivory);
constexpr auto bKey=keyTexture<15,46,true>();
constexpr ui::Sprite whiteKey[]={wKey.image(ivory),wKey.image(mint)};
constexpr ui::Sprite blackKey[]={bKey.image(ebony),bKey.image(teal)};
constexpr Color chrome[]={0,rgb(0x070d17),rgb(0x8996a5),rgb(0xe8ffff),rgb(0x344254),rgb(0x17263b),rgb(0x8e9aaa),
 rgb(0xc0c6ca),rgb(0xd8dcdb),rgb(0xebece6),rgb(0xfbf9e9),rgb(0x6a7284),rgb(0xb6b9bf)};
constexpr Color navy[]={0,rgb(0x070d17),rgb(0x8996a5),rgb(0xe8ffff),rgb(0x344254),rgb(0x17263b),rgb(0x111827),
 rgb(0x192339),rgb(0x24304a),rgb(0x303e59),rgb(0x3e516b),rgb(0x13212f),rgb(0x344259)};
constexpr Color bronze[]={0,rgb(0x160f0e),rgb(0xb78342),rgb(0xfdda7f),rgb(0xc18937),rgb(0xf6d391),rgb(0xb27232),
 rgb(0xd4903d),rgb(0xecaf51),rgb(0xf6c66c),rgb(0xffde8d),rgb(0xac5b29),rgb(0xc58637)};
constexpr Color lit[]={0,rgb(0x0e2e30),rgb(0xa3ffe9),rgb(0xffffff),rgb(0x43ddc7),rgb(0x14999c),rgb(0x2db3a9),
 rgb(0x37d7c6),rgb(0x67f7d7),rgb(0x8bffe1),rgb(0xbcfff0),rgb(0x26847d),rgb(0x39dbc4)};
template<int R,bool metal>struct Drum{
 static constexpr int sq(int a){return a*a;}
 static constexpr auto texture(){
  Raster<2*R+1,2*R+1> img;
  for(int y=-R;y<=R;y++)for(int x=-R;x<=R;x++){
   int dist=sq(x)+sq(y);
   if(dist>R*R+R/2)continue;
   int ax=x<0?-x:x,ay=y<0?-y:y;
   int sum=x+y;
   int ink=sum<-R/2?10:sum<2?9:sum<R/2?8:7;
   if(metal){
    int glint=ax>ay?ax-ay:ay-ax;
    ink=glint<=1?10:glint<=R/4?9:glint<=R/2?7:8;
    if(dist<sq(R/2))ink-=1;
    if(dist>sq(R-3))ink=7;
   }else{
    if(dist>=sq(R-5))ink-=1;
    if(dist>=sq(R-4))ink=5;
    if(dist>=sq(R-3))ink=4;
    bool pin=(!ax||!ay||ax==ay)&&dist>=sq(R-4)&&dist<sq(R);
    if(pin)ink=3;
    if(R==24&&sq(x-9)+sq(y-10)<12)ink=1;
   }
   if(dist>=sq(R-2))ink=sum>0?2:3;
   if(dist>=sq(R-1))ink=1;
   img.put(x+R,y+R,ink);
  }
  return img;
 }
 static constexpr auto img=texture();
 static constexpr ui::Sprite sprites[]={
  img.image(metal?bronze:R==24?navy:chrome),img.image(lit)
 };
};
constexpr Color lights[]={0,rgb(0x283549),rgb(0x35465e),rgb(0x52e3c1),rgb(0x27aca0),rgb(0xffce74),rgb(0xce7431)};
struct CellGroup{

 static constexpr auto pads(int n){
  Raster<42,7> img;
  for(int pad=0;pad<4;pad++){
   int state=n%3;n/=3;
   for(int y=0;y<7;y++)for(int x=0;x<9;x++)
    if((x>0&&x<8)||(y>0&&y<6))
     img.put(pad*11+x,y,state?2*state+(y==6?2:1):pad?1:2);
  }
  return img;
 }
 template<int... N>static constexpr auto tiles(std::integer_sequence<int,N...>){
  struct Data{Raster<42,7> img[81];};
  return Data{{pads(N)...}};
 }
};
constexpr auto groups=CellGroup::tiles(std::make_integer_sequence<int,81>{});
template<int... N>constexpr auto gallery(std::integer_sequence<int,N...>){
 struct Images{ui::Sprite sprites[81];};
 return Images{{groups.img[N].image(lights)...}};
}
constexpr auto cells=gallery(std::make_integer_sequence<int,81>{});
}
