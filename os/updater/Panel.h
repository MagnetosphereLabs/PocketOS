// Inter Bold (SIL Open Font License 1.1).
#pragma once

#include <stdint.h>
#include <string.h>
#include <driver/gpio.h>
#include <driver/periph_ctrl.h>
#include <esp_rom_gpio.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <soc/ledc_struct.h>
#include <soc/spi_struct.h>
#include <soc/gpio_sig_map.h>

namespace panel {
namespace {
constexpr int W=240,H=135,Band=15;
alignas(4) uint16_t strip[W*Band];
int base;
constexpr gpio_num_t sclk=GPIO_NUM_36,mosi=GPIO_NUM_35,cs=GPIO_NUM_37,
                     rst=GPIO_NUM_33,dc=GPIO_NUM_34,light=GPIO_NUM_38,go=GPIO_NUM_0;
bool running;
void output(gpio_num_t pin,int v){
    gpio_reset_pin(pin);
    gpio_set_level(pin,v);
    gpio_set_direction(pin,GPIO_MODE_OUTPUT);
}
void backlight(){

    periph_module_enable(PERIPH_LEDC_MODULE);
    LEDC.conf.apb_clk_sel=1;
    auto &timer=LEDC.timer_group[0].timer[0].conf;
    timer.val=0;
    timer.clock_divider=80000;
    timer.duty_resolution=8;
    timer.low_speed_update=1;
    timer.rst=1;timer.rst=0;
    auto &ch=LEDC.channel_group[0].channel[0];
    ch.conf0.val=0;ch.conf1.val=0;
    ch.hpoint.val=0;ch.duty.val=96u<<4;
    ch.conf1.duty_num=1;ch.conf1.duty_cycle=1;
    ch.conf0.sig_out_en=1;
    ch.conf1.duty_start=1;
    ch.conf0.low_speed_update=1;
    esp_rom_gpio_connect_out_signal(light,LEDC_LS_SIG_OUT0_IDX,false,false);
}
void send(const uint8_t* p,int len){

    auto* hw=&GPSPI3;
    while(len>0 && running){
        int n=len>64?64:len;
        hw->dma_conf.buf_afifo_rst=1;hw->dma_conf.buf_afifo_rst=0;
        hw->ms_dlen.ms_data_bitlen=n*8-1;
        for(int i=0;i<n;i+=4){
            uint32_t word=0;
            memcpy(&word,p+i,n-i>=4?4:n-i);
            hw->data_buf[i/4]=word;
        }
        unsigned limit=120000;
        hw->cmd.update=1;
        while(hw->cmd.update)if(!--limit){running=false;return;}
        hw->cmd.usr=1;
        while(hw->cmd.usr)if(!--limit){running=false;return;}
        p+=n;len-=n;
    }
}
void cmd(uint8_t op,const uint8_t* data=nullptr,int n=0){
    gpio_set_level(dc,0);send(&op,1);
    gpio_set_level(dc,1);send(data,n);
}
void window(int y){

    const uint8_t cols[]={0,40,1,23};
    const uint8_t rows[]={0,uint8_t(53+y),0,187};
    gpio_set_level(cs,0);
    cmd(0x2a,cols,4);cmd(0x2b,rows,4);cmd(0x2c);
}
void submit(){
    for(auto &v:strip)v=__builtin_bswap16(v);
    send(reinterpret_cast<const uint8_t*>(strip),sizeof strip);
}
void finish(){gpio_set_level(cs,1);}
bool pressed(){return !gpio_get_level(go);}
uint32_t stamp(){return uint32_t(esp_timer_get_time()/1000);}

struct Glyph {uint16_t pos;int8_t x,y;uint8_t w,h,adv;};
struct Font {const uint8_t *px;const Glyph *g;int middle;};
#include "../src/Atlas.inc"
constexpr uint16_t sky=0x75ff,white=0xf7df,muted=0xae1c,track=0x21c9;
void pixel(int x,int y,uint16_t ink){
    if(unsigned(x)<W && unsigned(y-base)<Band) strip[(y-base)*W+x]=ink;
}
const Glyph& letter(unsigned char ch){return g0[(ch>=32 && ch<=126?ch:63)-32];}
void label(const char *s,int y,uint16_t ink,int mid=W/2){
    if(y+10<base||y-10>=base+Band)return;
    int width=0;
    for(auto p=s;*p;p++)width+=letter(*p).adv;
    int x=mid-width/2;
    for(;*s;s++){
        const auto& g=letter(*s);
        for(int j=0;j<g.h;j++)for(int i=0;i<g.w;i++){
            int k=j*g.w+i;
            unsigned a=p0[g.pos+k/2];
            a=(k&1)?a&15:a>>4;
            if(!a)continue;
            unsigned c=a==15?ink:((((ink>>11)*a+7)/15)<<11) |
                (((((ink>>5)&63)*a+7)/15)<<5) | (((ink&31)*a+7)/15);
            pixel(x+g.x+i,y+4+g.y+j,c);
        }
        x+=g.adv;
    }
}
void icon(int middle=24){
    if(base>45)return;
    for(int y=-17;y<=17;y++)for(int x=-17;x<=17;x++){
        int r=x*x+y*y;
        if(r>17*17)continue;
        int ax=x<0?-x:x;
        bool arrow=(ax<=1&&y>=-9&&y<=2)||(ax<=6&&y+ax>=2&&y+ax<=4);
        bool tray=(ax<=9&&(y>=8&&y<=9))||(ax>=8&&ax<=9&&y>=4&&y<=7);
        pixel(120+x,middle+y,(tray||arrow)?sky:(r>16*16?0x126c:0x08c5));
    }
}
void meter(int pct){
    if(base<90)return;
    for(int x=-91;x<=91;x++)for(int y=-2;y<=2;y++){
        if((x==-91||x==91)&&(y==-2||y==2))continue;
        pixel(120+x,99+y,100*(x+91)<183*pct?sky:track);
    }
    char value[5]={'1',char('0'+(pct/10)%10),char('0'+pct%10),'%',0};
    label(value+(pct==100?0:pct>=10?1:2),117,sky);
}
}

inline void begin(){
    output(light,0);output(cs,1);output(rst,0);output(dc,1);
    output(sclk,0);output(mosi,0);
    gpio_reset_pin(go);gpio_set_direction(go,GPIO_MODE_INPUT);
    gpio_set_pull_mode(go,GPIO_PULLUP_ONLY);
    periph_module_enable(PERIPH_SPI3_MODULE);
    periph_module_reset(PERIPH_SPI3_MODULE);
    GPSPI3.slave.val=0;GPSPI3.user.val=0;
    GPSPI3.clk_gate.clk_en=1;
    GPSPI3.clk_gate.mst_clk_active=1;
    GPSPI3.clk_gate.mst_clk_sel=1;
    GPSPI3.dma_conf.val=0;
    GPSPI3.dma_conf.tx_seg_trans_clr_en=1;
    GPSPI3.dma_conf.rx_seg_trans_clr_en=1;
    GPSPI3.misc.ck_idle_edge=0;
    GPSPI3.clock.val=0;
    GPSPI3.clock.clkcnt_n=1;
    GPSPI3.clock.clkcnt_l=1;
    GPSPI3.user.usr_mosi=1;
    esp_rom_gpio_connect_out_signal(sclk,SPI3_CLK_OUT_IDX,false,false);
    esp_rom_gpio_connect_out_signal(mosi,SPI3_D_OUT_IDX,false,false);
    running=true;
    vTaskDelay(pdMS_TO_TICKS(10)+1);gpio_set_level(rst,1);
    vTaskDelay(pdMS_TO_TICKS(120)+1);
    gpio_set_level(cs,0);cmd(0x11);gpio_set_level(cs,1);
    vTaskDelay(pdMS_TO_TICKS(130)+1);
    gpio_set_level(cs,0);
    const uint8_t fmt=0x55,rotation=0x64;
    cmd(0x3a,&fmt,1);cmd(0x36,&rotation,1);cmd(0x21);cmd(0x13);
    window(0);memset(strip,0,sizeof strip);
    for(int i=0;i<H;i+=Band)submit();
    cmd(0x29);finish();backlight();
}

inline bool back(){
    static uint32_t changed;
    static bool wasDown=false,armed=false,held=false,started=false;
    uint32_t now=stamp();bool down=pressed();
    if(!started||down!=wasDown){changed=now;wasDown=down;started=true;return false;}
    if(now-changed<28)return false;
    if(down){if(armed)held=true;return false;}
    armed=true;
    if(!held)return false;
    held=false;return true;
}

inline void render(const char* title,const char* detail,int percent=-1){
    static char lastTitle[48],lastDetail[48];
    static int old=-3;
    if(percent>100)percent=100;
    bool same=old>=0&&percent>=0&&!strcmp(title,lastTitle)&&!strcmp(detail,lastDetail);
    if(same&&old==percent)return;
    if(!same){
        strncpy(lastTitle,title,sizeof lastTitle-1);
        strncpy(lastDetail,detail,sizeof lastDetail-1);
    }
    const bool invite=percent<0 && !strcmp(detail,"Press \"Connect & update\"");
    old=percent;
    base=same?90:0;
    window(base);
    for(;base<H;base+=Band){
        memset(strip,0,sizeof strip);
        if(invite){
            icon(20);
            label(title,49,white);
            label(detail,71,muted);
            label("then connect the USB-C cable",88,muted);
        }else{
            icon();
            label(title,56,white);
            label(detail,77,muted);
            if(percent>=0)meter(percent);
        }
        if(percent==-1)label("Press G0 to return to PocketOS",116,sky);
        else if(percent==-2)label(invite?"Keep USB-C connected":"Reconnect USB-C",116,sky);
        submit();
    }
    finish();
}
}
