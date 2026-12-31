#include "Mirror914.h"
#include <Arduino.h>
#include <SPI.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/queue.h>
#include <atomic>
#include <cstring>
#include <new>
namespace screen {void mirrorSignal();}

namespace mirror914 {

struct Wiring {
 uint8_t dc,rst,bl,spiMode,landscape;
 bool invert;
};
namespace {
constexpr unsigned cs=5,pwm=2;
constexpr Wiring panels[]={
 {15,13,3,SPI_MODE0,0,false},
 { 6, 3,0,SPI_MODE0,0x28,false},
 { 6, 3,0,SPI_MODE0,0x68,false},
 {15,13,0,SPI_MODE0,0xe8,false},
 { 6, 3,4,SPI_MODE3,0x60,true}
};
static_assert(sizeof panels/sizeof *panels==Waveshare+1);

constexpr uint32_t modeBits=3,rotate=1<<9,native=1<<10,fit=1<<11,st=1<<12,slow=1<<13;
constexpr uint32_t pauseBit=1<<14,levels=255u<<15,epoch=1<<23,fields=pauseBit-1;
uint32_t pack(Settings s){
 return (s.mode<=2?s.mode:0)|((s.brightness<=100?s.brightness:0)<<2)
      | (s.rotation?rotate:0)|(s.scale==2?native:s.scale==1?fit:0)|(s.controller?st:0)|(s.slow?slow:0);
}
bool enabled(uint32_t c){return !(c&pauseBit)&&(c&levels)&&(c&modeBits)!=1;}
uint32_t serial(uint32_t c){return 1+(c>>23);}
uint8_t brightness(uint32_t c){
 int p=(c>>2)&127;
 if(!p)return uint8_t((c&levels)>>15);
 int a=10+3*p/10,b=3+(p*p*252)/10000;
 return uint8_t(b>a?b:a);
}
}
struct Block {
 uint32_t stamp;
 uint8_t col,y,w,h;
 bool whole;

 alignas(4) uint16_t pixels[20*32];
};
constexpr int count=3;
namespace {
static_assert(sizeof(Block)*count<3900,"EXT copy ring exceeds its budget");
constexpr int edge(int y,bool fitImage){return fitImage?(y*4+1)/3:(y*16+4)/9;}
void prepare(Block& out,uint32_t stamp,uint32_t cfg,int col,int top,int end,const uint16_t* p){
 const bool raw=cfg&native,fitImage=cfg&fit;
 out.stamp=stamp;out.col=col;
 out.w=raw?15:20;out.y=raw?52+top:(fitImage?30:0)+edge(top,fitImage);
 out.h=raw?end-top:edge(end,fitImage)-edge(top,fitImage);
 out.whole=false;
 p+=top*15;
 if(raw){
  std::memcpy(out.pixels,p,(end-top)*30);
  return;
 }

 uint16_t* q=out.pixels;
 for(int y=top;y<end;++y){
  auto row=q;
  for(unsigned k=0;k<5;k++,q+=4,p+=3){
   q[0]=p[0];q[1]=q[2]=p[1];q[3]=p[2];
  }
  if(fitImage?(y%3==1):(y%9!=2&&y%9!=6)){std::memcpy(q,row,40);q+=20;}
 }
}

struct Transaction {
 const uint8_t dc;
 Transaction(const Wiring& panel,unsigned hz):dc(panel.dc){
  SPI.beginTransaction(SPISettings(hz,MSBFIRST,panel.spiMode));
  digitalWrite(cs,LOW);
 }
 ~Transaction(){digitalWrite(cs,HIGH);SPI.endTransaction();}
 void cmd(uint8_t id){digitalWrite(dc,LOW);SPI.write(id);digitalWrite(dc,HIGH);}
 void window(int x,int y,int w,int h){
  cmd(0x2a);SPI.write32((uint32_t(x)<<16)|(x+w-1));
  cmd(0x2b);SPI.write32((uint32_t(y)<<16)|(y+h-1));
  cmd(0x2c);
 }
};
void command(const Wiring& panel,uint8_t id){
 Transaction io(panel,10000000);
 io.cmd(id);
}
void setupController(const Wiring& panel,bool isSt){

 Transaction io(panel,10000000);
 if(isSt){
  io.cmd(0xb7);SPI.write(0x35);
  io.cmd(0xbb);SPI.write(0x28);
  io.cmd(0xc0);SPI.write(0x0c);
  io.cmd(0xc2);SPI.write(1);SPI.write(0xff);
  io.cmd(0xc3);SPI.write(0x10);
  io.cmd(0xc4);SPI.write(0x20);
  io.cmd(0xd0);SPI.write(0xa4);SPI.write(0xa1);
 }else{
  io.cmd(0xc0);SPI.write(0x23);
  io.cmd(0xc1);SPI.write(0x10);
  io.cmd(0xc5);SPI.write(0x3e);SPI.write(0x28);
  io.cmd(0xc7);SPI.write(0x86);
  io.cmd(0xb1);SPI.write(0);SPI.write(0x18);
  io.cmd(0xb6);SPI.write(0x08);SPI.write(0x82);SPI.write(0x27);
  io.cmd(0x26);SPI.write(1);
 }
 io.cmd(0x3a);SPI.write(0x55);
 const bool invert=panel.landscape?panel.invert:isSt;
 io.cmd(invert?0x21:0x20);
 io.cmd(0x13);
}
void orient(const Wiring& panel,uint32_t cfg){
 Transaction io(panel,10000000);
 io.cmd(0x36);

 const uint8_t scan=panel.landscape?panel.landscape:((cfg&st)?0x68:0x28);
 SPI.write(uint8_t(scan^((cfg&rotate)?0xc0:0)));
}
unsigned hz(uint32_t cfg){return cfg&slow?20000000u:40000000u;}
void send(const Wiring& panel,const Block& b,uint32_t cfg){
 Transaction io(panel,hz(cfg));
 io.window(b.col*b.w+(b.w==15?40:0),b.y,b.w,b.h);
 SPI.writeBytes(reinterpret_cast<const uint8_t*>(b.pixels),b.w*b.h*2u);
}
}

struct Link {
 explicit Link(const Wiring& wiring):panel(wiring){}
 const Wiring& panel;
 TaskHandle_t worker=nullptr;
 QueueHandle_t freeQ=nullptr,readyQ=nullptr;
 Block blocks[count];
 std::atomic<uint32_t> desired{0},installed{0},visible{0},paused{0};
 std::atomic<bool> retry{false};

 uint32_t writing=0;
 uint16_t debt=0;
 int64_t deadline=0;
 bool late=false;
 uint8_t first=0,next=0;

 uint32_t serialNow=0,layout=0;
 uint16_t need=0xffff;
 bool awake=false,initialized=false;
 int last=-1;

 uint32_t change(uint32_t mask,uint32_t bits){
  auto old=desired.load();
  for(;;){
   if(mask==levels&&(old&pauseBit))return old;
   auto next=(old&~mask)|(bits&mask);
   if(old==next)return old;
   if(((old^next)&(pauseBit|rotate|native|fit|st|slow))||enabled(old)!=enabled(next))next+=epoch;
   if(desired.compare_exchange_weak(old,next)){
    xTaskNotifyGive(worker);
    return next;
   }
  }
 }
 void light(int level){
  if(panel.bl&&level!=last){ledcWrite(pwm,level);last=level;}
 }
 bool still(uint32_t stamp){return stamp==serial(desired.load());}
 bool clearMargin(uint32_t cfg,int x,int y,int w,int h){
  static constexpr uint32_t black[32]={};
  const int batch=640/w;
  while(h>0){
   if(!still(serial(cfg)))return false;
   const int rows=h>batch?batch:h;
   Transaction io(panel,hz(cfg));
   io.window(x,y,w,rows);
   for(unsigned left=2*w*rows;left;){
    unsigned n=left>sizeof black?sizeof black:left;
    SPI.writeBytes(reinterpret_cast<const uint8_t*>(black),n);
    left-=n;
   }
   y+=rows;h-=rows;
  }
  return true;
 }
 void apply(uint32_t cfg){
  const auto id=serial(cfg);
  if(serialNow!=id){
   installed.store(0);visible.store(0);light(0);
   if(!enabled(cfg)){
    if(awake){
     command(panel,0x28);command(panel,0x10);awake=false;
     delay(120);
    }
    serialNow=id;
    if(cfg&pauseBit)paused.store(id);
    return;
   }
   paused.store(0);
   const bool reset=!initialized||((cfg^layout)&st);
   if(reset){
    digitalWrite(panel.rst,LOW);delay(10);digitalWrite(panel.rst,HIGH);delay(125);
    setupController(panel,cfg&st);
    awake=false;initialized=true;
   }else if(awake&&!panel.bl)command(panel,0x28);
   if(!awake){command(panel,0x11);delay(125);awake=true;}
   if(!still(id)){initialized=false;return;}
   orient(panel,cfg);

   const int top=cfg&native?52:cfg&fit?30:0,end=cfg&native?187:cfg&fit?210:240;
   if(!clearMargin(cfg,0,0,320,top)||!clearMargin(cfg,0,end,320,240-end))return;
   if((cfg&native)&&(!clearMargin(cfg,0,top,40,135)||!clearMargin(cfg,280,top,40,135)))return;
   layout=cfg;serialNow=id;need=0xffff;
   installed.store(id);
   screen::mirrorSignal();
  }
  if(visible.load()==id)light(brightness(cfg));
 }
 void drain(){
  for(;;){
   const auto cfg=desired.load();
   apply(cfg);
   if(cfg!=desired.load())continue;
   Block* b;
   if(!xQueueReceive(readyQ,&b,0))break;
   if(b->stamp==installed.load()&&enabled(cfg)){
    send(panel,*b,cfg);
    if(b->whole){
     need&=~(1u<<b->col);
     if(!need&&visible.load()!=b->stamp&&still(b->stamp)){
      command(panel,0x29);visible.store(b->stamp);
      light(brightness(desired.load()));
      if((cfg&modeBits)==2)screen::mirrorSignal();
     }
    }
   }
   xQueueSend(freeQ,&b,0);
  }
  if(retry.exchange(false)&&installed.load())screen::mirrorSignal();
 }
 static void run(void* data){
  auto& link=*static_cast<Link*>(data);
  for(;;){
   ulTaskNotifyTake(pdTRUE,portMAX_DELAY);
   link.drain();
  }
 }
};
static std::atomic<Link*> active{nullptr};
bool start(Settings s,uint8_t profile){
 if(profile>Waveshare||active.load()||!SPI.bus())return false;
 const auto& panel=panels[profile];
 auto l=new(std::nothrow) Link(panel);
 if(!l)return false;
 l->desired.store(pack(s));
 l->freeQ=xQueueCreate(count,sizeof(Block*));
 l->readyQ=xQueueCreate(count,sizeof(Block*));
 if(l->freeQ&&l->readyQ&&(!panel.bl||ledcSetup(pwm,12000,8)>0)){
  for(auto& block:l->blocks){auto p=&block;xQueueSend(l->freeQ,&p,0);}
  if(xTaskCreatePinnedToCore(Link::run,"EXT",3072,l,1,&l->worker,1)==pdPASS){
   digitalWrite(cs,HIGH);pinMode(cs,OUTPUT);digitalWrite(cs,HIGH);
   pinMode(panel.dc,OUTPUT);digitalWrite(panel.dc,HIGH);

   pinMode(panel.rst,OUTPUT);digitalWrite(panel.rst,panel.bl?HIGH:LOW);
   if(panel.bl){l->light(0);ledcAttachPin(panel.bl,pwm);}
   active.store(l);screen::mirrorSignal();
   return true;
  }
 }
 if(l->freeQ)vQueueDelete(l->freeQ);
 if(l->readyQ)vQueueDelete(l->readyQ);
 delete l;return false;
}
void configure(Settings s){
 if(auto l=active.load()){l->change(fields,pack(s));screen::mirrorSignal();}
}
bool suspend(uint32_t timeoutMs){
 auto l=active.load();
 if(!l)return true;
 const auto id=serial(l->change(pauseBit|levels,pauseBit));
 const auto start=millis();
 while(l->paused.load()!=id){
  if(uint32_t(millis()-start)>=timeoutMs)return false;
  delay(1);
 }
 return true;
}
void resume(){
 if(auto l=active.load())l->change(pauseBit,0);
}
Frame frame(uint8_t light){
 auto l=active.load();
 Frame f{nullptr,0,light};
 if(!l)return f;
 const auto cfg=l->change(levels,uint32_t(light)<<15);
 const auto id=serial(cfg);
 if(!light||!enabled(cfg)||id!=l->installed.load())return f;
 if((cfg&modeBits)==2&&id==l->visible.load())f.internal=0;
 if(l->writing!=id){l->writing=id;l->debt=0xffff;l->next=0;}

 l->first=l->next;l->next=0;
 f.repair=l->debt&(0xffffu<<l->first);f.link=l;l->late=false;
 l->deadline=0;
 return f;
}
void copy(const Frame& f,int col,int top,int bottom,const uint16_t* p){
 auto& l=*f.link;
 auto cfg=l.desired.load();
 if(serial(cfg)!=l.writing)return;
 if(col<l.first){l.debt|=1u<<col;return;}
 if(!l.deadline)l.deadline=esp_timer_get_time()+(cfg&slow?86000:49000);
 bool full=top==0&&bottom==135;
 while(top<bottom&&!l.late){
  Block* b;

  if(!xQueueReceive(l.freeQ,&b,0)){
   if(esp_timer_get_time()>=l.deadline||!xQueueReceive(l.freeQ,&b,pdMS_TO_TICKS(4))){
    l.late=true;l.next=col;
    break;
   }
  }
  int end=top+(cfg&native?42:cfg&fit?24:18);
  if(end>bottom)end=bottom;
  prepare(*b,l.writing,cfg,col,top,end,p);
  b->whole=full&&end==135;
  xQueueSend(l.readyQ,&b,0);
  xTaskNotifyGive(l.worker);
  top=end;
 }
 if(top==bottom)l.debt&=~(1u<<col);
 else l.debt|=1u<<col;
}
void finish(const Frame& f){
 auto& l=*f.link;
 if(l.debt&&l.still(l.writing)){l.retry.store(true);xTaskNotifyGive(l.worker);}
}
}
