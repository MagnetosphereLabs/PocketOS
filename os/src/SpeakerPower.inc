namespace audio {
constexpr unsigned primeMs=112;
constexpr int16_t quiet[primeMs*sourceHz/1000]={};
static_assert(sizeof(quiet)/sizeof(quiet[0])*3%block==0);
static bool powered=false;
static bool codecWrite(uint8_t reg,uint8_t value){
 if(!pocketboard::adv()||M5.getBoard()!=m5::board_t::board_M5CardputerADV)return false;
 for(unsigned i=0;i<3;++i)
  if(M5.In_I2C.writeRegister8(0x18,reg,value,100000))return true;
 return false;
}
static void waitFrom(uint32_t t,unsigned span){
 const uint32_t delta=millis()-t;
 if(delta<span)delay(span-delta);
}
static bool isolate(){
 if(pocketboard::classic())return true;

 const bool digital=codecWrite(0x09,0x4c);
 const bool converter=codecWrite(0x31,0x60);
 const bool low=codecWrite(0x32,0x00);
 return digital&&converter&&low;
}
struct Prime {uint32_t start;bool playing;};
static Prime prime(bool alarm=false){
 powered=false;started=false;score=Score::Idle;
 if(M5.Mic.isRunning())return {millis(),false};
 M5.Speaker.setVolume(0);
 if((!profile.volume&&!alarm)||!isolate())return {millis(),false};

 const bool playing=M5.Speaker.playRaw(quiet,sizeof(quiet)/sizeof(*quiet),
                                        sourceHz,false,1,0,false);
 return {millis(),playing};
}

struct Ramp {
 uint32_t origin=0,stageAt=0;
 uint8_t stage=0;
 void begin(Prime p){origin=stageAt=p.start;stage=p.playing?1:0;}
 bool busy()const{return stage!=0;}
 void fail(){
  isolate();M5.Speaker.end();stage=0;powered=false;
 }
 void tick(){
  const uint32_t elapsed=millis()-origin,dt=millis()-stageAt;
  if(stage&&pocketboard::classic()){
   if(M5.Speaker.isPlaying(0)){
    if(elapsed>=primeMs+24)fail();
    return;
   }
   powered=true;stage=0;M5.Speaker.setVolume(255);return;
  }
  switch(stage){
   case 1:
    if(dt<8)return;
    if(!(codecWrite(0x00,0x80)&&codecWrite(0x01,0xb5)&&codecWrite(0x02,0x18)&&
         isolate()&&codecWrite(0x37,0x18)&&codecWrite(0x0d,0x01)&&
         codecWrite(0x12,0x00)&&codecWrite(0x13,0x10)&&codecWrite(0x31,0x68)))return fail();
    break;
   case 2:
    if(dt<4)return;
    if(!codecWrite(0x31,0x60)||!codecWrite(0x09,0x0c))return fail();
    break;
   case 3:
    if(elapsed<76||dt<24)return;
    if(M5.Speaker.isPlaying(0)){
     if(elapsed>=primeMs+24)fail();
     return;
    }
    if(!codecWrite(0x31,0x00))return fail();
    break;
   case 4:
    if(dt<2)return;
    if(!codecWrite(0x32,0xbf))return fail();
    break;
   case 5:
    if(dt<36)return;
    powered=true;stage=0;M5.Speaker.setVolume(255);return;
   default:return;
  }
  stageAt=millis();++stage;
 }
} ramp;
static void settle(Prime p,unsigned displayMs=0){
 ramp.begin(p);
 while(ramp.busy()){ramp.tick();if(ramp.busy())delay(1);}
 waitFrom(p.start,displayMs);
}
static bool ensurePower(bool alarm=false){
 if(powered&&M5.Speaker.isRunning())return true;
 if(M5.Mic.isRunning())return false;
 prepare();settle(prime(alarm));
 return powered;
}
static bool powerDown(){
 if(M5.Mic.isRunning())return false;
 M5.Speaker.setVolume(0);

 if(powered&&pocketboard::adv()){
  const bool low=codecWrite(0x32,0x00);
  delay(36);
  if(!isolate()&&!isolate()){
   powered=false;started=false;
   return false;
  }
  if(!low)delay(36);
  delay(4);
 }
 M5.Speaker.end();powered=false;started=false;score=Score::Idle;return true;
}
}
