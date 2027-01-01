#include "Cap914.h"
#include "../third_party/sx126x/sx126x.h"
#include "../third_party/sx126x/sx126x_hal.h"
#include <Arduino.h>
#include <M5Unified.h>
#include <utility/PI4IOE5V6408_Class.hpp>
#include <SPI.h>
#include <esp_wifi.h>
#include <esp_random.h>
#include <cstring>
#include <new>

namespace cap914 {
namespace {
constexpr int Select=5, Busy=6, Irq=4, Reset=3, SdSelect=12;
enum class Kind:uint8_t {Empty,Panel,Cap};
Kind kind=Kind::Empty;
bool checked=false;

class SelectDevice {
  int cs;
public:
  SelectDevice(int pin,uint32_t hz):cs(pin){
    SPI.beginTransaction(SPISettings(hz,MSBFIRST,SPI_MODE0));

    SPI.transfer(0xff);
    digitalWrite(cs,LOW);
  }
  ~SelectDevice(){
    digitalWrite(cs,HIGH);

    if(cs==Busy)delayMicroseconds(15);
    SPI.endTransaction();
  }
};

void burst(const uint8_t* op,size_t n){
  alignas(4) uint8_t block[64]{};
  while(n){
    size_t count=n>sizeof block?sizeof block:n;
    memcpy(block,op,count);
    SPI.writeBytes(block,count);
    n-=count;op+=count;
  }
}
bool idle(){
  uint32_t t=micros();
  while(digitalRead(Busy)){
    if(uint32_t(micros()-t)>24000)return false;
    delayMicroseconds(12);
  }
  return true;
}
void deselect(int cs){
  digitalWrite(cs,HIGH);
  pinMode(cs,OUTPUT);
  digitalWrite(cs,HIGH);
}
bool resetRadio(){
  pinMode(Reset,OUTPUT);
  digitalWrite(Reset,LOW);delay(2);
  digitalWrite(Reset,HIGH);delay(6);
  return idle();
}
bool present(){
  uint8_t ver[6]{};
  if(!resetRadio()||sx126x_read_register(nullptr,0x0320,ver,sizeof ver)!=SX126X_STATUS_OK)return false;

  return !memcmp(ver,"SX126",5)&&(ver[5]=='1'||ver[5]=='2');
}
int sample(uint8_t op){
  SelectDevice pulse(Busy,1000000);
  SPI.transfer(op);
  uint16_t v=uint16_t(SPI.transfer(0))<<8;
  v|=SPI.transfer(0);
  return (v&0x8007)?-1:v>>3;
}
bool hasPanel(){

  if(digitalRead(Busy)==LOW)return false;
  pinMode(15,INPUT_PULLDOWN);delayMicroseconds(40);
  const bool driven=digitalRead(15);
  pinMode(15,INPUT);
  if(driven)return false;
  digitalWrite(Busy,HIGH);pinMode(Busy,OUTPUT_OPEN_DRAIN);
  digitalWrite(Busy,HIGH);gpio_pullup_en(gpio_num_t(Busy));

  sample(0x87); delay(3);
  uint8_t valid=0;
  for(int i=0;i<3;i++){
    sample(0x87);int low=sample(0x87);
    sample(0xF7);int high=sample(0xF7);
    if(low>=200&&low<3500&&high<=4000&&high-low>=30&&high-low<1000)++valid;
  }
  sample(0x90);
  if(valid<2){pinMode(Busy,INPUT_PULLUP);return false;}
  deselect(Busy);return true;
}
}
void early(){
  pinMode(Select,INPUT_PULLUP);pinMode(Busy,INPUT_PULLUP);
}
void identify(bool mounted,bool manualPanel){
  if(checked)return;
  checked=true;
  if(M5.getBoard()!=m5::board_t::board_M5CardputerADV)return;

  bool own=false;
  if(!SPI.bus()){
    if(mounted)return;
    deselect(SdSelect);
    SPI.begin(40,39,14,12);
    if(!SPI.bus())return;
    own=true;
  }
  uint8_t id=0;
  const auto probe=[](uint8_t& v){return M5.In_I2C.readRegister(0x43,1,&v,1,100000);};
  const bool answered=probe(id)||probe(id);
  if(answered){

    if((id&0xe0)==0xa0){
      m5::PI4IOE5V6408_Class exp(0x43,400000,&M5.In_I2C);
      pinMode(Busy,INPUT);pinMode(Irq,INPUT);
      deselect(Select);
      if(exp.begin()&&exp.setDirection(0,true)&&exp.setHighImpedance(0,false)&&exp.digitalWrite(0,true)){
        delay(4);
        if(present()||present()){
          kind=Kind::Cap;
          sx126x_set_sleep(nullptr,SX126X_SLEEP_CFG_COLD_START);delay(1);
          return;
        }
        pinMode(Reset,INPUT);
      }
    }
  }else if(manualPanel){

    pinMode(Busy,INPUT_PULLUP);delayMicroseconds(50);
    if(digitalRead(Busy)==HIGH){
      pinMode(Busy,INPUT_PULLDOWN);delayMicroseconds(50);
      const bool released=digitalRead(Busy)==LOW;
      pinMode(Busy,INPUT_PULLUP);delayMicroseconds(50);
      if(released&&digitalRead(Busy)==HIGH){
        kind=Kind::Panel;return;
      }
    }
  }else if(hasPanel()){
    kind=Kind::Panel;return;
  }

  early();
  if(own)SPI.end();
}
bool radio(){return kind==Kind::Cap;}
bool display(){return kind==Kind::Panel;}
uint8_t regionHint(){

  wifi_ap_record_t ap{};
  if(esp_wifi_sta_get_ap_info(&ap)!=ESP_OK)return 0;
  const auto cc=ap.country.cc;
  auto is=[cc](const char* s){return cc[0]==s[0]&&cc[1]==s[1];};
  if(is("US")||is("CA"))return 1;
  if(is("AU")||is("NZ"))return 3;
  constexpr char other[]="BR KR JP SG TW TH RU PH";
  for(size_t i=0;i+1<sizeof(other);i+=3)if(is(other+i))return 5+i/3;
  constexpr char eu[]="AT BE BG HR CY CZ DK EE FI FR DE GR HU IE IT LV LT LU MT NL PL PT RO SK SI ES SE GB UK CH NO IS LI";
  for(size_t i=0;i+1<sizeof(eu);i+=3)
    if(cc[0]==eu[i]&&cc[1]==eu[i+1])return 2;
  return 0;
}
}

extern "C" {
sx126x_hal_status_t sx126x_hal_reset(const void*){
  return cap914::resetRadio()?SX126X_HAL_STATUS_OK:SX126X_HAL_STATUS_ERROR;
}
sx126x_hal_status_t sx126x_hal_wakeup(const void*){
  {cap914::SelectDevice select(5,4000000);SPI.transfer(0xC0);SPI.transfer(0);}
  return cap914::idle()?SX126X_HAL_STATUS_OK:SX126X_HAL_STATUS_ERROR;
}
sx126x_hal_status_t sx126x_hal_write(const void*,const uint8_t* op,uint16_t n,const uint8_t* data,uint16_t len){
  if(!cap914::idle())return SX126X_HAL_STATUS_ERROR;
  {cap914::SelectDevice select(5,4000000);
   cap914::burst(op,n);
   if(len)cap914::burst(data,len);}

  delayMicroseconds(2);
  return SX126X_HAL_STATUS_OK;
}
sx126x_hal_status_t sx126x_hal_read(const void*,const uint8_t* op,uint16_t n,uint8_t* data,uint16_t len){
  if(!cap914::idle())return SX126X_HAL_STATUS_ERROR;
  cap914::SelectDevice select(5,4000000);
  cap914::burst(op,n);
  if(len){

    alignas(4) uint8_t buf[256];
    if(len>sizeof buf)return SX126X_HAL_STATUS_ERROR;
    SPI.transferBytes(nullptr,buf,len);
    memcpy(data,buf,len);
  }
  return SX126X_HAL_STATUS_OK;
}
}

namespace cap914 {
namespace {
constexpr uint16_t Events=SX126X_IRQ_RX_DONE|SX126X_IRQ_TX_DONE|SX126X_IRQ_CRC_ERROR|SX126X_IRQ_HEADER_ERROR|SX126X_IRQ_TIMEOUT;
constexpr uint16_t Cad=SX126X_IRQ_CAD_DONE|SX126X_IRQ_CAD_DETECTED;
constexpr uint16_t Activity=SX126X_IRQ_PREAMBLE_DETECTED|SX126X_IRQ_HEADER_VALID;

struct Profile {
  const char *name,*freq;
  uint32_t khz;
  uint8_t sf,bw,cr,path;
};
constexpr Profile profiles[]={
  {"USA",           "910.525 MHz",910525, 7,SX126X_LORA_BW_062,5,1},
  {"EU / UK narrow","869.618 MHz",869618, 8,SX126X_LORA_BW_062,8,1},
  {"EU / UK legacy","869.525 MHz",869525,11,SX126X_LORA_BW_250,5,1},
  {"AU narrow CR7", "916.575 MHz",916575, 7,SX126X_LORA_BW_062,7,2},
  {"AU narrow CR8", "916.575 MHz",916575, 7,SX126X_LORA_BW_062,8,1},
  {"Australia mid", "915.075 MHz",915075, 9,SX126X_LORA_BW_125,5,2},
  {"Australia",     "915.800 MHz",915800,10,SX126X_LORA_BW_250,5,2},
  {"New Zealand",   "917.375 MHz",917375, 7,SX126X_LORA_BW_062,5,2},
  {"Netherlands",   "869.618 MHz",869618, 7,SX126X_LORA_BW_062,5,1},
  {"Portugal",      "869.618 MHz",869618, 7,SX126X_LORA_BW_062,6,2},
  {"Czechia",       "869.432 MHz",869432, 7,SX126X_LORA_BW_062,5,2},
  {"NZ Gisborne",   "917.375 MHz",917375,11,SX126X_LORA_BW_250,5,1},
  {"Vietnam",       "920.250 MHz",920250, 8,SX126X_LORA_BW_062,5,1},
  {"Costa Rica",    "910.525 MHz",910525,11,SX126X_LORA_BW_125,5,1},
  {"PhillyMesh",    "902.250 MHz",902250,11,SX126X_LORA_BW_500,5,1},
  {"Canada",        "910.525 MHz",910525, 7,SX126X_LORA_BW_062,5,3},
  {"Hungary",       "869.618 MHz",869618, 7,SX126X_LORA_BW_062,5,2},
  {"Slovakia",      "869.618 MHz",869618, 7,SX126X_LORA_BW_062,5,2},
  {"NL / Limburg",  "869.618 MHz",869618, 8,SX126X_LORA_BW_062,8,2},
  {"Switzerland",   "869.618 MHz",869618, 8,SX126X_LORA_BW_062,8,1},
  {"Thailand",      "921.000 MHz",921000, 7,SX126X_LORA_BW_062,5,1},
  {"Vietnam legacy","920.250 MHz",920250,11,SX126X_LORA_BW_250,5,1},
};

struct Region {
  const char* name;
  uint32_t lo,hi;
  uint8_t power;
  bool duty10;
};
constexpr Region regions[]={
  {"US",       902000,928000,12,false},
  {"EU_868",   869400,869650,12,true},
  {"ANZ",      915000,928000,12,false},
  {"EU_N_868", 869400,869650,12,true},
  {"BR_902",   902000,907500,12,false},
  {"KR",       920000,923000,12,false},
  {"JP",       920500,923500,10,false},
  {"SG_923",   917000,925000,12,false},
  {"TW",       920000,925000,12,false},
  {"TH",       920000,925000,12,true},
  {"RU",       868700,869200,12,false},
  {"PH_868",   868000,869400,11,false}
};
constexpr uint8_t NarrowRegion=4,NarrowSlow=10;
struct Modem {
  const char* name;
  uint8_t sf,bw,cr;
};
constexpr Modem modems[]={
  {"LongFast",   11,SX126X_LORA_BW_250,5},
  {"LongTurbo",  11,SX126X_LORA_BW_500,8},
  {"LongMod",    11,SX126X_LORA_BW_125,8},
  {"MediumSlow", 10,SX126X_LORA_BW_250,5},
  {"MediumFast",  9,SX126X_LORA_BW_250,5},
  {"MediumTurbo", 9,SX126X_LORA_BW_500,5},
  {"ShortSlow",   8,SX126X_LORA_BW_250,5},
  {"ShortFast",   7,SX126X_LORA_BW_250,5},
  {"ShortTurbo",  7,SX126X_LORA_BW_500,5},
  {"NarrowSlow",  8,SX126X_LORA_BW_062,6},
  {"NarrowFast",  7,SX126X_LORA_BW_062,6}
};
uint32_t width(uint8_t m){

  return m>=NarrowSlow?83300u:sx126x_get_lora_bw_in_hz(sx126x_lora_bw_t(modems[m-1].bw));
}
}
uint8_t regionCount(){return sizeof(regions)/sizeof(*regions);}
const char* regionName(uint8_t r){return r&&r<=regionCount()?regions[r-1].name:"";}
uint8_t modemCount(){return sizeof(modems)/sizeof(*modems);}
const char* modemName(uint8_t m){return m&&m<=modemCount()?modems[m-1].name:"";}
uint8_t defaultModem(uint8_t r){
  if(!r||r>regionCount())return 0;
  if(r==NarrowRegion)return NarrowSlow;

  return autoSlot(r,1,nullptr)?1:5;
}
uint16_t slots(uint8_t r,uint8_t m){
  if(!r||r>regionCount()||!m||m>modemCount()||(r==NarrowRegion)!=(m>=NarrowSlow))return 0;
  const auto& plan=regions[r-1];
  const uint32_t top=plan.hi>923000u?923000u:plan.hi;
  return (top-plan.lo)*1000u/width(m);
}
uint16_t autoSlot(uint8_t r,uint8_t m,const char* channel){
  const uint16_t available=slots(r,m);
  if(!available)return 0;
  if(r==NarrowRegion)return 1;
  const auto& plan=regions[r-1];
  const uint32_t step=width(m);
  const uint32_t count=((plan.hi-plan.lo)*1000u+step/2)/step;
  if(!channel||!*channel)channel=modemName(m);
  uint32_t hash=5381;
  while(*channel)hash=hash*33u+uint8_t(*channel++);
  const uint16_t slot=1+hash%count;

  return slot<=available?slot:0;
}
uint32_t freqHz(uint8_t r,uint8_t m,uint16_t slot){
  if(!slot||slot>slots(r,m))return 0;
  const uint32_t step=width(m);
  return regions[r-1].lo*1000u+(slot-1)*step+step/2;
}

namespace {
enum class Sense:uint8_t {Idle,Backoff,Scan,Receiving,Clear};
struct Air {
  uint32_t txAt,lastRead,activityAt,senseAt,healthAt;
  sx126x_mod_params_lora_t mod;
  uint16_t txTimeout,preambleMs,payloadMs,backoff;
  uint8_t slotMs,cw,activity;
  int8_t signal,snr,result;
  Sense sense;
  bool tx,waiting,duty10,tastic;
};
Air* air=nullptr;

uint32_t gateAt=0,gateWait=0;
constexpr bool ok(sx126x_status_t s){return s==SX126X_STATUS_OK;}
sx126x_pkt_params_lora_t packet(uint8_t n){

  uint16_t symbols=!air->tastic&&air->mod.sf<=8?32:16;
  return {symbols,SX126X_LORA_PKT_EXPLICIT,n,true,false};
}
bool listen(){
  auto rx=packet(255);
  air->tx=false;
  air->activity=0;
  air->sense=Sense::Idle;
  return ok(sx126x_set_lora_pkt_params(nullptr,&rx))&&
    ok(sx126x_clear_irq_status(nullptr,SX126X_IRQ_ALL))&&
    ok(sx126x_set_rx_with_timeout_in_rtc_step(nullptr,SX126X_RX_CONTINUOUS));
}
bool rxHealthy(){
  sx126x_chip_status_t status{};
  sx126x_errors_mask_t errors=0;
  return ok(sx126x_get_status(nullptr,&status))&&status.chip_mode==SX126X_CHIP_MODE_RX&&
         ok(sx126x_get_device_errors(nullptr,&errors))&&
         !(errors&(SX126X_ERRORS_XOSC_START|SX126X_ERRORS_PLL_LOCK|SX126X_ERRORS_PLL_CALIBRATION|SX126X_ERRORS_IMG_CALIBRATION));
}
bool setupAir(uint32_t hz,uint8_t sf,uint8_t bandwidth,uint8_t cr,bool tastic,bool duty10,int8_t power){

  const sx126x_pa_cfg_params_t pa={0x04,0x07,0x00,0x01};
  const bool eu=hz<900000000u;
  air->tastic=tastic;
  air->duty10=duty10;
  air->cw=3;
  air->mod={sx126x_lora_sf_t(sf),sx126x_lora_bw_t(bandwidth),sx126x_lora_cr_t(cr-4),0};
  const uint32_t bw=sx126x_get_lora_bw_in_hz(air->mod.bw);
  const uint32_t sym=1u<<sf;
  air->mod.ldro=sym*1000u>=16u*bw;

  auto maxPkt=packet(255);
  auto slow=air->mod;slow.cr=SX126X_LORA_CR_4_8;
  air->preambleMs=((maxPkt.preamble_len_in_symb+13u)*sym*1000u+bw-1)/bw+8;
  air->payloadMs=sx126x_get_lora_time_on_air_in_ms(&maxPkt,&slow)+8;

  if(tastic)air->slotMs=(45000u*sym/bw+76)/10;

  const uint8_t peak=sf==11?25:sf==10?24:sf==9&&bw!=500000?23:sf==7&&bw==500000?21:22;

  const sx126x_cad_params_t cad={SX126X_CAD_04_SYMB,peak,10,SX126X_CAD_RX,
                                 uint32_t(air->preambleMs)*64};
  const uint16_t irqs=Events|Activity|(tastic?Cad:0);
  if(!present()||
   !ok(sx126x_set_standby(nullptr,SX126X_STANDBY_CFG_RC))||
   !ok(sx126x_set_reg_mode(nullptr,SX126X_REG_MODE_LDO))||
   !ok(sx126x_set_dio3_as_tcxo_ctrl(nullptr,SX126X_TCXO_CTRL_3_0V,320))||
   !ok(sx126x_clear_device_errors(nullptr))||
   !ok(sx126x_cal(nullptr,SX126X_CAL_ALL))||
   !ok(sx126x_cal_img(nullptr,eu?0xD7:0xE1,eu?0xDB:0xE9))||
   !ok(sx126x_set_dio2_as_rf_sw_ctrl(nullptr,true))||

   !ok(sx126x_set_rx_tx_fallback_mode(nullptr,SX126X_FALLBACK_STDBY_XOSC))||
   !ok(sx126x_set_pkt_type(nullptr,SX126X_PKT_TYPE_LORA))||
   !ok(sx126x_set_rf_freq(nullptr,hz))||
   !ok(sx126x_cfg_tx_clamp(nullptr))||
   !ok(sx126x_set_pa_cfg(nullptr,&pa))||
   !ok(sx126x_set_ocp_value(nullptr,0x38))||
   !ok(sx126x_set_tx_params(nullptr,power,SX126X_RAMP_200_US))||
   !ok(sx126x_set_buffer_base_address(nullptr,0,0))||

   !ok(sx126x_cfg_rx_boosted(nullptr,true))||
   !ok(sx126x_set_lora_mod_params(nullptr,&air->mod))||
   !ok(sx126x_set_lora_sync_word(nullptr,tastic?0x2b:0x12))||
   (tastic&&!ok(sx126x_set_cad_params(nullptr,&cad)))||
   !ok(sx126x_set_dio_irq_params(nullptr,irqs,irqs,0,0))||!listen()||!idle())return false;
  air->healthAt=millis();
  return rxHealthy();
}
}
uint8_t presetCount(){return sizeof(profiles)/sizeof(*profiles);}
static_assert(sizeof(profiles)/sizeof(*profiles)==MeshPresets,"Check saved MeshCore presets");
static constexpr uint8_t meshCodes[]={SX126X_LORA_BW_062,SX126X_LORA_BW_125,SX126X_LORA_BW_250,SX126X_LORA_BW_500};
MeshTune meshPreset(uint8_t preset){
  if(!preset||preset>presetCount())return {};
  const auto& p=profiles[preset-1];
  for(uint8_t i=0;i<4;i++)if(meshCodes[i]==p.bw)return {p.khz,p.sf,i,p.cr,0};
  return {};
}
bool meshRange(uint8_t preset,uint8_t bw,uint32_t& first,uint32_t& last){
  if(!preset||preset>presetCount()||bw>=4)return false;
  const auto center=profiles[preset-1].khz;
  const uint32_t low=center<900000?869400:center>=920000?920000:center>=915000?915000:902000;
  const uint32_t high=preset==1?928000u:(center<900000?869650u:923000u);
  const uint32_t edge=(MeshWidths[bw]+1999u)/2000u;
  first=low+edge;last=high-edge;
  return first<=last;
}
bool validMesh(uint8_t preset,const MeshTune& tune){
  uint32_t first,last;
  return meshRange(preset,tune.bw,first,last)&&tune.khz>=first&&tune.khz<=last&&
         tune.sf>=5&&tune.sf<=12&&tune.cr>=5&&tune.cr<=8&&!tune.reserved;
}
uint8_t meshPathWidth(uint8_t p){return p&&p<=presetCount()?profiles[p-1].path:1;}
const char* presetName(uint8_t p){return p&&p<=presetCount()?profiles[p-1].name:"";}
const char* presetFreq(uint8_t p){return p&&p<=presetCount()?profiles[p-1].freq:"";}
uint8_t meshHint(){
  wifi_ap_record_t ap{};
  if(esp_wifi_sta_get_ap_info(&ap)!=ESP_OK)return 0;
  const auto cc=ap.country.cc;
  auto is=[cc](const char* s){return cc[0]==s[0]&&cc[1]==s[1];};
  if(is("US"))return 1;
  if(is("AU"))return 4;
  if(is("NZ"))return 8;
  if(is("NL"))return 9;
  if(is("PT"))return 10;
  if(is("CZ"))return 11;
  if(is("VN"))return 13;
  if(is("CR"))return 14;
  if(is("CA"))return 16;
  if(is("HU"))return 17;
  if(is("SK"))return 18;
  if(is("CH"))return 20;
  if(is("TH"))return 21;
  constexpr char eu[]="AT BE BG HR CY DK EE FI FR DE GR IE IT LV LT LU MT PL RO SI ES SE GB UK NO IS LI";
  for(size_t i=0;i+1<sizeof(eu);i+=3)if(is(eu+i))return 2;
  return 0;
}
void end(){
  if(!air)return;
  sx126x_set_standby(nullptr,SX126X_STANDBY_CFG_RC);
  sx126x_set_sleep(nullptr,SX126X_SLEEP_CFG_COLD_START);
  delay(1);
  delete air;air=nullptr;
}
static bool openAir(uint32_t hz,uint8_t sf,uint8_t bw,uint8_t cr,bool tastic,bool duty10,int8_t power){
  if(!radio())return false;
  end();
  air=new(std::nothrow) Air{};
  if(!air)return false;
  if(!setupAir(hz,sf,bw,cr,tastic,duty10,power)){end();return false;}
  return true;
}
bool beginTastic(uint8_t region,uint8_t modem,uint16_t slot){
  const uint32_t hz=freqHz(region,modem,slot);
  if(!hz)return false;
  const auto& r=regions[region-1];
  const auto& m=modems[modem-1];
  return openAir(hz,m.sf,m.bw,m.cr,true,r.duty10,r.power);
}
bool beginMesh(uint8_t preset){
  if(!preset||preset>presetCount())return false;
  const Profile& p=profiles[preset-1];
  const bool duty10=p.khz<900000||preset==21;
  return openAir(p.khz*1000u,p.sf,p.bw,p.cr,false,duty10,12);
}
bool beginMesh(uint8_t preset,const MeshTune& tune){
  if(!validMesh(preset,tune))return false;
  const bool duty10=profiles[preset-1].khz<900000||preset==21;
  return openAir(tune.khz*1000u,tune.sf,meshCodes[tune.bw],tune.cr,false,duty10,12);
}
int txStatus(){return !air?-1:air->tx?0:air->result?1:-1;}
bool healthy(){return air!=nullptr;}
int rssi(){return air?air->signal:0;}
int snr(){return air?air->snr:0;}
uint32_t holdMs(){
  const uint32_t elapsed=millis()-gateAt;
  if(elapsed>=gateWait)gateWait=0;
  return gateWait?gateWait-elapsed:0;
}
uint32_t packetMs(unsigned bytes){
  if(!air||!bytes||bytes>255)return 0;
  auto tx=packet(uint8_t(bytes));
  return sx126x_get_lora_time_on_air_in_ms(&tx,&air->mod);
}
namespace {

bool idleIrq(){
  sx126x_irq_mask_t pending=0;
  if(!ok(sx126x_get_irq_status(nullptr,&pending))||pending==0xffff){end();return false;}
  return !(pending&(Events|Activity|Cad));
}
void backOff(){
  if(air->sense!=Sense::Idle&&air->cw<8)++air->cw;
  air->sense=Sense::Idle;
}
bool stopRx(){

  const bool timed=air->sense==Sense::Scan||air->sense==Sense::Receiving;
  return ok(sx126x_set_standby(nullptr,SX126X_STANDBY_CFG_XOSC))&&
         (!timed||ok(sx126x_handle_rx_done(nullptr)));
}
void restartRx(){
  if(!stopRx()){end();return;}
  backOff();
  if(!listen())end();
}
}
bool ready(){
  if(!air||air->tx||air->waiting||air->activity||holdMs()||digitalRead(Irq))return false;
  if(!air->tastic)return true;
  const uint32_t now=millis();
  const uint32_t elapsed=now-air->senseAt;
  switch(air->sense){
    case Sense::Scan:
    case Sense::Receiving:return false;
    case Sense::Clear:
      if(elapsed<=air->slotMs+35u)return true;

      air->sense=Sense::Idle;
      break;
    case Sense::Backoff:
      if(elapsed<air->backoff||!idleIrq())return false;

      if(!ok(sx126x_set_standby(nullptr,SX126X_STANDBY_CFG_XOSC))||
         !ok(sx126x_set_cad(nullptr))){end();return false;}
      air->sense=Sense::Scan;air->senseAt=millis();
      return false;
    case Sense::Idle:break;
  }
  air->sense=Sense::Backoff;
  air->senseAt=now;
  air->backoff=(1u+(esp_random()&((1u<<air->cw)-1)))*air->slotMs;
  return false;
}
bool send(const uint8_t* data,size_t n){
  if(!data||!n||n>255||!ready()||!idleIrq())return false;
  auto tx=packet(uint8_t(n));
  const uint32_t duration=packetMs(n);
  air->txTimeout=duration+duration/2+25;
  if(!ok(sx126x_set_standby(nullptr,SX126X_STANDBY_CFG_XOSC))||
     !ok(sx126x_set_lora_pkt_params(nullptr,&tx))||
     !ok(sx126x_write_buffer(nullptr,0,data,uint8_t(n)))||
     !ok(sx126x_clear_irq_status(nullptr,SX126X_IRQ_ALL))||
     !ok(sx126x_set_tx(nullptr,air->txTimeout))){end();return false;}
  air->tx=true;
  air->result=0;
  air->cw=3;
  air->sense=Sense::Idle;
  air->txAt=millis();
  gateAt=air->txAt;
  gateWait=(duration+2u)*(air->duty10?10u:1u)+10u;
  return true;
}
void poll(uint32_t now){
  if(!air||air->waiting)return;

  const bool expired=air->tx&&int32_t(now-air->txAt)>air->txTimeout+200;
  const bool scan=air->sense==Sense::Scan;
  const bool following=air->sense==Sense::Receiving;
  const int32_t elapsed=int32_t(now-air->senseAt);
  const bool stalled=(scan&&elapsed>air->slotMs+50)||
                     (following&&elapsed>air->preambleMs+air->payloadMs+50);
  if(!expired&&!stalled&&!digitalRead(Irq)&&uint32_t(now-air->lastRead)<(scan?air->slotMs:120u))return;
  air->lastRead=now;
  sx126x_irq_mask_t bits=0;
  if(!ok(sx126x_get_irq_status(nullptr,&bits))||bits==0xffff){end();return;}
  if(air->tx){
    if((bits&(SX126X_IRQ_TX_DONE|SX126X_IRQ_TIMEOUT))||expired){
      air->result=(bits&SX126X_IRQ_TX_DONE)&&!(bits&SX126X_IRQ_TIMEOUT);
      if(!air->result){restartRx();return;}
      if(!listen())end();
    }
    return;
  }

  if(bits&(SX126X_IRQ_CRC_ERROR|SX126X_IRQ_HEADER_ERROR|SX126X_IRQ_TIMEOUT)){
    restartRx();return;
  }
  if(bits&SX126X_IRQ_RX_DONE){
    if(!stopRx()){end();return;}
    backOff();air->waiting=true;
    return;
  }
  if(scan&&(bits&Cad)){
    if(!(bits&(SX126X_IRQ_CAD_DETECTED|Activity))){

      if(!listen()){end();return;}
      air->sense=Sense::Clear;air->senseAt=millis();
      return;
    }
    if(!ok(sx126x_clear_irq_status(nullptr,bits&Cad))){end();return;}
    air->sense=Sense::Receiving;
    air->senseAt=now;
  }else if(stalled){
    restartRx();return;
  }

  const uint16_t retired=bits&(SX126X_IRQ_TX_DONE|(scan?0:Cad));
  if(retired&&!ok(sx126x_clear_irq_status(nullptr,retired))){end();return;}
  const bool header=bits&SX126X_IRQ_HEADER_VALID;
  const uint8_t stage=header?2:bits&SX126X_IRQ_PREAMBLE_DETECTED?1:0;
  if(stage!=air->activity){air->activity=stage;air->activityAt=now;}
  if(stage){
    if(air->sense==Sense::Backoff||air->sense==Sense::Clear)backOff();
    if(uint32_t(now-air->activityAt)>(header?air->payloadMs:air->preambleMs)){

      if(!ok(sx126x_clear_irq_status(nullptr,bits&Activity))){end();return;}
      air->activity=0;
    }
  }else if(!scan&&!following&&
           ((retired&Cad)||int32_t(now-air->healthAt)>=4000)){

    air->healthAt=now;
    if(!rxHealthy())end();
  }
}
size_t receive(uint8_t* data,size_t capacity){
  if(!air||!air->waiting)return 0;
  air->waiting=false;
  sx126x_rx_buffer_status_t info{};
  sx126x_pkt_status_lora_t stats{};
  size_t n=0;
  bool crc=true;
  sx126x_lora_cr_t cr{};
  if(!ok(sx126x_get_rx_buffer_status(nullptr,&info))||
     !ok(sx126x_get_lora_pkt_status(nullptr,&stats))||
     !ok(sx126x_get_lora_params_from_header(nullptr,&cr,&crc))){end();return 0;}
  if(crc&&data&&info.pld_len_in_bytes<=capacity&&info.pld_len_in_bytes){
    n=info.pld_len_in_bytes;
    if(!ok(sx126x_read_buffer(nullptr,info.buffer_start_pointer,data,uint8_t(n)))){end();return 0;}
    air->signal=stats.rssi_pkt_in_dbm;air->snr=stats.snr_pkt_in_db;
  }
  if(!listen())end();
  return n;
}
}
