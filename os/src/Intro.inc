namespace opening {
static float curve(int ms,int from,int to){
 const float u=clamp((ms-from)/float(to-from),0.f,1.f);
 return u*u*(3.f-2.f*u);
}
static int px(float v){return int(lroundf(v));}
static int16_t i16(float v){return int16_t(px(v));}

static inline int wave(int phase){
 int t=phase&511;
 int h=(t*(512-t)+128)>>8;
 return phase&512?-h:h;
}

static void fabric(const Op&o,int left,Color* p,Color bg,Color fg){
 Color shades[32];
 for(int k=0;k<32;k++)shades[k]=k<16?mix(bg,o.c,k):mix(o.c,fg,k-16);
 for(int col=0;col<15;++col){
  const int x=left+col,u=o.rad?239-x:x;
  const int ahead=int(o.start)-u*16;
  if(ahead<-160)continue;
  const int fall=clamp((ahead+160)/8,0,64);
  const int amp=o.ay;
  const int a=wave(4*u+o.ax);
  const int b=wave(3*u+o.bx);
  const int mid=67*16+((a*amp+b*(amp/3))>>8);
  const int fold=(wave(5*u+o.bx+220)*o.by)>>8;
  const int first=mid-fold/2,second=mid+fold/2;
  const int half=max(8,abs(fold)/2);
  const int spec=clamp(144-abs(ahead-60),0,144);
  const int str=fall*int(o.h);
  if(!str)continue;
  const int low=max(0,(mid-half-118)/16),high=min(134,(mid+half+118)/16);
  for(int y=low;y<=high;++y){
   const int v=y*16,d=abs(v-first),s=abs(v-second);
   const int halo=max(0,106-d);
   int level=(halo*halo>>11)+max(0,24-d)*10/16+max(0,19-s)*6/16;
   if(v>min(first,second)&&v<max(first,second))
    level+=max(0,half*2-d)*5/(half*2);
   if(spec>0)level+=max(0,spec-d*2)*20/144;
   level=min(31,(level*str+2048)>>12);
   if(!level)continue;
   auto &dst=p[y*15+col];
   auto ink=shades[level];

   if(bg>fg?ink<dst:ink>dst)dst=ink;
  }
 }
}
}
void Scene::intro(const char* name,unsigned elapsed){
 using namespace opening;
 const int ms=int(min(elapsed,introMs));
 if(ms>=3200){boot(name,1.f-curve(ms,4090,introMs));return;}
 constexpr char product[]="PocketOS";
 constexpr int gap=9;
 const int anchor=(240-markSide-gap-width(product,Word))/2;
 const float glide=curve(ms,1430,2320);
 const float rise=curve(ms,740,1290);
 const int x=102+px((anchor-102)*glide);
 const int y=67+px(14*(1-rise)-3*curve(ms,930,1170)+3*curve(ms,1170,1430)-15*glide);
 const float bloom=curve(ms,390,850)*(1.f-curve(ms,900,2220));
 if(bloom>0.f)glow(x+18,y,mix(bg,accent,px(13*bloom)));
 const float amount=curve(ms,0,300)*(1.f-curve(ms,1130,1980));
 const float shape=1.f-.86f*curve(ms,700,1840);
 if(amount>0.f&&n<=98){
  for(int back=1;back>=0;--back){

   const Color hue=back?mix(accent,rgb(0x8180ff),9):accent;
   ops[n++]={0,0,240,i16((back?45:64)*amount),hue,
    uint16_t(max(0,px(16*(ms-back*42)*.183f))),9,uint8_t(back),
    i16(100+back*460-ms*.54f),i16((back?305:355)*shape),
    i16(322+back*260+ms*.51f),i16((back?196:252)*shape)};
  }
 }
 if(ms>=740){
  const int a=px(15*curve(ms,740,1110));
  if(a&&n<100){
   brand(x,y-markSide/2,a);
   auto &mark=ops[n-1];

   mark.ay=i16(15*sleeveSteps*(1.f-curve(ms,960,1530)));

   if(ms>=985&&ms<1570)mark.ax=int16_t(1+(ms-985)*80/585);
   if(ms>=2160&&ms<2490)mark.ax=int16_t(1+(ms-2160)*80/330);
  }
 }
 if(ms>=1740){
  int pos=x+markSide+gap;
  for(int k=0;product[k];++k){
   const char c[2]={product[k],0};
   const float letter=curve(ms,1740+k*69,2160+k*69);
   if(letter>0.f){
    const int distance=abs(ms-(2440+k*69));
    const Color tone=mix(fg,accent,px(11*(1-curve(distance,0,235))));
    text(pos+px(5*(1-letter)),y+px(12*(1-letter)),c,Word,mix(bg,tone,px(15*letter)));
   }
   pos+=glyph(Word,product[k]).adv;
  }
 }
 const float greet=curve(ms,2530,3170);
 if(greet>0.f){
  char s[50];snprintf(s,sizeof(s),"Welcome%s%.19s",name[0]?", ":"",name);
  text(120,88+px(9*(1-greet)),s,Body,mix(bg,muted,px(15*greet)),225,1);
 }
}
