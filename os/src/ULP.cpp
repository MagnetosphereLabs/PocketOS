// Espressif ESP-IDF v4.4.7, ulp_riscv.c and sleep_modes.c (Apache-2.0).
#include "ULP.h"
#include "Depletion.h"
#include "ULPImage.h"
#include <cstring>
#include <initializer_list>
#include <esp_attr.h>
#include <esp_rom_sys.h>
#include <esp_sleep.h>
#include <esp_private/esp_clk.h>
#include <driver/rtc_io.h>
#include <soc/rtc.h>
#include <soc/rtc_cntl_reg.h>
#include <soc/rtc_io_reg.h>
#include <soc/sens_reg.h>
#include <soc/soc.h>
#include <esp_idf_version.h>

#if !CONFIG_IDF_TARGET_ESP32S3 || ESP_IDF_VERSION != ESP_IDF_VERSION_VAL(4,4,7)
#error Check ULP clock and sleep trigger integration for this ESP-IDF release
#endif

namespace {
constexpr uint32_t irqClear=RTC_CNTL_COCPU_INT_CLR | RTC_CNTL_COCPU_TRAP_INT_CLR | RTC_CNTL_ULP_CP_INT_CLR;
constexpr uint32_t pinMask=(3u << (8+RTC_GPIO_ENABLE_S));
static_assert(pinMask==(3u<<18) && sizeof(ulpImage)<=ULP_GUARD && ULP_RESERVED==0x1c00);
static_assert(RTC_CNTL_COCPU_CTRL_REG-DR_REG_RTCCNTL_BASE==0x104 &&
              RTC_GPIO_IN_REG-DR_REG_RTCIO_BASE==0x24);
constexpr uintptr_t slow=0x50000000u;
auto *const box=reinterpret_cast<ULPMail*>(slow+ULP_MAIL);
auto *const guard=reinterpret_cast<volatile uint32_t*>(slow+ULP_GUARD);
DRAM_ATTR volatile uint32_t active=0;
uint32_t pad8,pad9,drv8,drv9;
const char* health="Ready";
inline void syncMem(){__asm__ volatile("memw" ::: "memory");}

bool claim(){

    REG_SET_BIT(SENS_SAR_PERI_CLK_GATE_CONF_REG,SENS_IOMUX_CLK_EN);
    pad8=REG_READ(RTC_IO_TOUCH_PAD8_REG);
    pad9=REG_READ(RTC_IO_TOUCH_PAD9_REG);
    drv8=REG_READ(RTC_GPIO_PIN8_REG);
    drv9=REG_READ(RTC_GPIO_PIN9_REG);
    REG_WRITE(RTC_GPIO_ENABLE_W1TC_REG,pinMask);
    REG_WRITE(RTC_GPIO_OUT_W1TC_REG,pinMask);
    for(auto p:{GPIO_NUM_8, GPIO_NUM_9}){
        if(rtc_gpio_hold_dis(p)!=ESP_OK || rtc_gpio_init(p)!=ESP_OK ||
           rtc_gpio_set_direction(p,RTC_GPIO_MODE_INPUT_ONLY)!=ESP_OK ||
           rtc_gpio_pullup_en(p)!=ESP_OK || rtc_gpio_pulldown_dis(p)!=ESP_OK)return false;
    }
    REG_CLR_BIT(RTC_IO_TOUCH_PAD8_REG,RTC_IO_TOUCH_PAD8_SLP_SEL);
    REG_CLR_BIT(RTC_IO_TOUCH_PAD9_REG,RTC_IO_TOUCH_PAD9_SLP_SEL);
    REG_SET_BIT(RTC_GPIO_PIN8_REG,RTC_GPIO_PIN8_PAD_DRIVER);
    REG_SET_BIT(RTC_GPIO_PIN9_REG,RTC_GPIO_PIN9_PAD_DRIVER);
    esp_rom_delay_us(16);
    return (REG_READ(RTC_GPIO_IN_REG)&pinMask)==pinMask;
}

bool release(){
    REG_SET_BIT(SENS_SAR_PERI_CLK_GATE_CONF_REG,SENS_IOMUX_CLK_EN);
    REG_WRITE(RTC_GPIO_ENABLE_W1TC_REG,pinMask);
    esp_rom_delay_us(5);

    constexpr uint32_t data=1u<<18,clock=1u<<19;
    const bool ok=(REG_READ(RTC_GPIO_IN_REG)&pinMask)==pinMask;
    if(!ok){
        auto highClock=[clock](){
            REG_WRITE(RTC_GPIO_ENABLE_W1TC_REG,clock);
            for(unsigned i=0;i<40;++i){
                esp_rom_delay_us(5);
                if(REG_READ(RTC_GPIO_IN_REG)&clock)return true;
            }
            return false;
        };
        if(highClock()){
            for(unsigned i=0;i<9 && !(REG_READ(RTC_GPIO_IN_REG)&data);++i){
                REG_WRITE(RTC_GPIO_ENABLE_W1TS_REG,clock);
                esp_rom_delay_us(5);
                if(!highClock())break;
            }
            REG_WRITE(RTC_GPIO_ENABLE_W1TS_REG,clock);
            esp_rom_delay_us(5);
            REG_WRITE(RTC_GPIO_ENABLE_W1TS_REG,data);
            esp_rom_delay_us(5);
            highClock();
            REG_WRITE(RTC_GPIO_ENABLE_W1TC_REG,pinMask);
            esp_rom_delay_us(5);
        }
    }
    REG_WRITE(RTC_IO_TOUCH_PAD9_REG,pad9);
    REG_WRITE(RTC_IO_TOUCH_PAD8_REG,pad8);
    REG_WRITE(RTC_GPIO_PIN8_REG,drv8);
    REG_WRITE(RTC_GPIO_PIN9_REG,drv9);
    return ok;
}
void haltTimer(){
    REG_CLR_BIT(RTC_CNTL_ULP_CP_TIMER_REG, RTC_CNTL_ULP_CP_SLP_TIMER_EN);
    esp_rom_delay_us(80);
}
void launch(uint32_t period){

    REG_SET_BIT(RTC_CNTL_COCPU_CTRL_REG,RTC_CNTL_COCPU_SHUT_RESET_EN |
        RTC_CNTL_COCPU_CLK_FO | RTC_CNTL_COCPU_SEL | RTC_CNTL_COCPU_DONE_FORCE |
        RTC_CNTL_COCPU_CLKGATE_EN);
    REG_SET_FIELD(RTC_CNTL_ULP_CP_TIMER_1_REG,RTC_CNTL_ULP_CP_TIMER_SLP_CYCLE,period);
    REG_CLR_BIT(RTC_CNTL_ULP_CP_TIMER_REG,RTC_CNTL_ULP_CP_GPIO_WAKEUP_ENA | RTC_CNTL_ULP_CP_PC_INIT);
    REG_CLR_BIT(RTC_CNTL_ULP_CP_CTRL_REG,RTC_CNTL_ULP_CP_FORCE_START_TOP);
    REG_SET_BIT(RTC_CNTL_ULP_CP_TIMER_REG,RTC_CNTL_ULP_CP_SLP_TIMER_EN);
    REG_CLR_BIT(RTC_CNTL_COCPU_CTRL_REG,RTC_CNTL_COCPU_SEL);
    esp_rom_delay_us(40);
    REG_WRITE(RTC_CNTL_INT_CLR_REG,irqClear);
}
}

extern "C" uint32_t __real_rtc_sleep_start(uint32_t,uint32_t,uint32_t);
extern "C" uint32_t IRAM_ATTR __wrap_rtc_sleep_start(uint32_t wake,uint32_t reject,uint32_t fpu){
    if(active){
        REG_WRITE(RTC_CNTL_INT_CLR_REG,irqClear);
        wake|=RTC_COCPU_TRIG_EN | RTC_COCPU_TRAP_TRIG_EN;
    }
    return __real_rtc_sleep_start(wake,reject,fpu);
}

namespace pocketulp {
const char *status(){return health;}
uint32_t beats(){return active?box->heartbeat:0;}
int result(){
    if(!active || box->magic!=ULP_MAGIC || box->bytes!=sizeof(*box) ||
       *guard!=ULP_SENTINEL || (REG_READ(RTC_CNTL_INT_RAW_REG)&RTC_CNTL_COCPU_TRAP_INT_RAW))return -1;
    const int r=box->outcome;
    return (r==0 || r==1)?r:-1;
}
bool start(const RaiseState &state){
    if(active)return false;
    health="ULP clock";

    const uint32_t slowPeriod=esp_clk_slowclk_cal_get();
    if(!slowPeriod)return false;
    const uint32_t ticks=((uint64_t(RAISE_PERIOD)*1000 << RTC_CLK_CAL_FRACT)+slowPeriod/2)/slowPeriod;
    if(ticks<5000 || ticks>50000 ||
       esp_sleep_pd_config(ESP_PD_DOMAIN_RTC_SLOW_MEM,ESP_PD_OPTION_ON)!=ESP_OK)return false;
    haltTimer();
    auto *image=reinterpret_cast<void*>(slow);
    std::memset(image,0,ULP_RESERVED);
    std::memcpy(image,ulpImage,sizeof(ulpImage));
    syncMem();
    if(std::memcmp(image,ulpImage,sizeof(ulpImage))){health="ULP load";return false;}
    box->motion=state;
    box->bytes=sizeof(*box);
    *guard=ULP_SENTINEL;
    box->magic=ULP_MAGIC;
    syncMem();
    if(!claim()){release();health="ULP bus";return false;}
    active=1;
    health="ULP armed";
    launch(ticks);
    return true;
}

int stop(RaiseState &state){
    if(!active)return -1;
    box->stop=1;
    syncMem();
    haltTimer();

    for(unsigned i=0;box->busy && i<2000;++i)esp_rom_delay_us(20);
    const bool stalled=box->busy!=0;
    int r=result();
    if(stalled || esp_sleep_get_wakeup_cause()==ESP_SLEEP_WAKEUP_COCPU_TRAP_TRIG)r=-1;

    REG_SET_BIT(RTC_CNTL_COCPU_CTRL_REG, RTC_CNTL_COCPU_SHUT_RESET_EN | RTC_CNTL_COCPU_DONE);
    esp_rom_delay_us(80);
    REG_SET_BIT(RTC_CNTL_COCPU_CTRL_REG, RTC_CNTL_COCPU_SEL);
    REG_CLR_BIT(RTC_CNTL_COCPU_CTRL_REG,RTC_CNTL_COCPU_CLK_FO | RTC_CNTL_COCPU_CLKGATE_EN);
    REG_WRITE(RTC_CNTL_INT_CLR_REG,irqClear);
    syncMem();
    if(!release())r=-1;
    if(r>=0)state=box->motion;
    box->magic=0;
    active=0;
    health=r<0?"ULP fault":"ULP OK";
    return r;
}
}

#include "CellMail.h"
#include "MatrixMail.h"
#include <driver/adc.h>
#include <esp_adc_cal.h>
#include <esp_private/esp_sleep_internal.h>
extern "C" {
#include <hal/adc_hal.h>
}

extern "C" esp_err_t adc1_rtc_mode_acquire(void);
extern "C" uint32_t get_calibration_offset(adc_ll_num_t,adc_channel_t);

namespace pocketulp {
namespace {
static_assert(CELL_CHECK==int(ULP_MAIL) && sizeof(cellImage)<=ULP_GUARD &&
              sizeof(CellMail)<=ULP_RESERVED-ULP_MAIL);
static_assert(SENS_SAR_MEAS1_CTRL2_REG==0x6000880c &&
              SENS_SAR_SLAVE_ADDR1_REG==0x60008840 && SENS_MEAS1_START_SAR==BIT(17) &&
              SENS_MEAS1_DONE_SAR==BIT(16) && SENS_SAR1_EN_PAD_S==19 &&
              SENS_SARADC_MEAS_STATUS_S==22 && ADC1_GPIO10_CHANNEL==ADC1_CHANNEL_9);
auto *const gauge=reinterpret_cast<CellMail*>(slow+CELL_CHECK);

static_assert(MATRIX_MAIL>=CELL_CHECK+sizeof(CellMail)&&
              MATRIX_MAIL+sizeof(MatrixMail)<=ULP_RESERVED&&sizeof(matrixImage)<=ULP_GUARD);
static_assert(RTC_IO_TOUCH_PAD0_REG+4*15==RTC_IO_XTAL_32P_PAD_REG &&
              RTC_IO_X32P_SLP_SEL==RTC_IO_TOUCH_PAD0_SLP_SEL &&
              RTC_GPIO_OUT_W1TS_REG-DR_REG_RTCIO_BASE==4 &&
              RTC_GPIO_OUT_W1TC_REG-DR_REG_RTCIO_BASE==8 &&
              RTC_GPIO_OUT_DATA_S==10 && RTC_GPIO_IN_NEXT_S==10 &&
              RTC_CNTL_TIME_UPDATE==BIT(31) &&
              RTC_CNTL_TIME_UPDATE_REG-DR_REG_RTCCNTL_BASE==12 &&
              RTC_CNTL_TIME_LOW0_REG-DR_REG_RTCCNTL_BASE==16);
auto *const keys=reinterpret_cast<MatrixMail*>(slow+MATRIX_MAIL);
constexpr gpio_num_t keyPins[]={GPIO_NUM_7,GPIO_NUM_6,GPIO_NUM_5,GPIO_NUM_4,GPIO_NUM_3,
                               GPIO_NUM_15,GPIO_NUM_13,GPIO_NUM_8,GPIO_NUM_9,GPIO_NUM_11};
uint32_t lastSweep=0;
static void freeMatrix(bool cold){
    REG_SET_BIT(SENS_SAR_PERI_CLK_GATE_CONF_REG,SENS_IOMUX_CLK_EN);
    REG_WRITE(RTC_GPIO_ENABLE_W1TC_REG,MATRIX_SELECT<<RTC_GPIO_ENABLE_S);
    for(auto pin:keyPins){
        const bool output=(MATRIX_SELECT&BIT(pin))!=0;
        rtc_gpio_hold_dis(pin);
        rtc_gpio_pullup_dis(pin);
        rtc_gpio_deinit(pin);

        gpio_set_direction(pin,!cold&&output?GPIO_MODE_OUTPUT:GPIO_MODE_INPUT);
        if(!cold&&!output)gpio_pullup_en(pin);
    }
}
static bool claimMatrix(bool cold,uint32_t period){
    REG_SET_BIT(SENS_SAR_PERI_CLK_GATE_CONF_REG,SENS_IOMUX_CLK_EN);
    REG_WRITE(RTC_GPIO_OUT_W1TC_REG,MATRIX_SELECT<<RTC_GPIO_OUT_DATA_S);
    for(auto pin:keyPins){
        const bool output=(MATRIX_SELECT&BIT(pin))!=0;
        if(rtc_gpio_hold_dis(pin)!=ESP_OK || rtc_gpio_init(pin)!=ESP_OK ||
           rtc_gpio_pulldown_dis(pin)!=ESP_OK ||
           (output?rtc_gpio_pullup_dis(pin):rtc_gpio_pullup_en(pin))!=ESP_OK ||
           rtc_gpio_set_direction(pin,output?RTC_GPIO_MODE_OUTPUT_ONLY:RTC_GPIO_MODE_INPUT_ONLY)!=ESP_OK){
            freeMatrix(cold);return false;
        }
        REG_CLR_BIT(RTC_IO_TOUCH_PAD0_REG+4*pin,RTC_IO_TOUCH_PAD0_SLP_SEL);
        if(output)REG_CLR_BIT(RTC_GPIO_PIN0_REG+4*pin,RTC_GPIO_PIN0_PAD_DRIVER);
    }
    keys->period=period;
    keys->last=cold?uint32_t(rtc_time_get()):0;
    keys->waitRelease=cold;
    keys->previous=cold?UINT32_MAX:0;
    keys->magic=MATRIX_MAGIC;
    syncMem();
    return true;
}
static uint32_t scanPeriod(uint32_t us){
    if(!us)return 0;
    const uint32_t ticks=uint32_t(((uint64_t(MATRIX_SCAN_US)<<RTC_CLK_CAL_FRACT)+us/2)/us);
    return ticks>=100&&ticks<=4000?ticks:0;
}
static bool loadImage(bool matrix){
    haltTimer();
    auto *image=reinterpret_cast<void*>(slow);
    const uint32_t *src=matrix?matrixImage:cellImage;
    const size_t size=matrix?sizeof(matrixImage):sizeof(cellImage);
    std::memset(image,0,ULP_RESERVED);
    std::memcpy(image,src,size);
    syncMem();
    if(std::memcmp(image,src,size))return false;
    gauge->bytes=sizeof(CellMail);
    *guard=ULP_SENTINEL;
    return true;
}
static void stopCore(){
    REG_SET_BIT(RTC_CNTL_COCPU_CTRL_REG,RTC_CNTL_COCPU_SHUT_RESET_EN|RTC_CNTL_COCPU_DONE);
    esp_rom_delay_us(80);
    REG_SET_BIT(RTC_CNTL_COCPU_CTRL_REG,RTC_CNTL_COCPU_SEL);
    REG_CLR_BIT(RTC_CNTL_COCPU_CTRL_REG,RTC_CNTL_COCPU_CLK_FO|RTC_CNTL_COCPU_CLKGATE_EN);
    REG_WRITE(RTC_CNTL_INT_CLR_REG,irqClear);
    syncMem();
}
constexpr auto ch=ADC1_CHANNEL_9;
static bool setupADC(esp_adc_cal_characteristics_t &cal){
    if(adc1_config_width(ADC_WIDTH_BIT_12)!=ESP_OK ||
       adc1_config_channel_atten(ch,ADC_ATTEN_DB_12)!=ESP_OK)return false;

    esp_adc_cal_characterize(ADC_UNIT_1,ADC_ATTEN_DB_12,ADC_WIDTH_BIT_12,3600,&cal);
    return true;
}
static uint32_t calibrated(int mv,esp_adc_cal_characteristics_t &cal){
    unsigned lo=0,hi=4095;
    while(lo<hi){
        unsigned mid=(lo+hi)/2;
        if(2*esp_adc_cal_raw_to_voltage(mid,&cal)<unsigned(mv))lo=mid+1;
        else hi=mid;
    }
    return lo;
}
}
static bool startKeyboard(bool cold){
    const uint32_t ticks=scanPeriod(esp_clk_slowclk_cal_get());
    if(active || !ticks ||
       esp_sleep_pd_config(ESP_PD_DOMAIN_RTC_SLOW_MEM,ESP_PD_OPTION_ON)!=ESP_OK ||
       !loadImage(true)||!claimMatrix(cold,0))return false;
    gauge->magic=MATRIX_MAGIC;
    lastSweep=0;
    syncMem();
    active=3;
    launch(ticks);
    return true;
}
bool startKeys(){return startKeyboard(false);}
bool guardKeys(){return startKeyboard(true);}
bool keyPressed(){
    return active==3&&keys->magic==MATRIX_MAGIC&&keys->pressed==1;
}
bool keysHealthy(){
    const uint32_t n=gauge->heartbeat;
    const bool ok=active==3 && keys->magic==MATRIX_MAGIC && gauge->magic==MATRIX_MAGIC &&
        gauge->outcome==0 && *guard==ULP_SENTINEL && n!=lastSweep;
    lastSweep=n;
    return ok;
}
int stopKeys(bool fault){
    if(active!=3)return -1;
    gauge->stop=1;
    syncMem();
    haltTimer();
    for(unsigned i=0;gauge->busy && i<200;++i)esp_rom_delay_us(20);
    const bool failed=fault||gauge->busy||gauge->magic!=MATRIX_MAGIC||
                      keys->magic!=MATRIX_MAGIC||*guard!=ULP_SENTINEL||gauge->outcome||
                      esp_sleep_get_wakeup_cause()==ESP_SLEEP_WAKEUP_COCPU_TRAP_TRIG;
    stopCore();
    const bool pressed=keyPressed();
    keys->magic=gauge->magic=0;
    active=0;
    freeMatrix(false);
    return pressed?1:failed?-1:0;
}
int batteryMv(){
    esp_adc_cal_characteristics_t cal{};
    if(!setupADC(cal))return 0;
    adc1_get_raw(ch);
    uint32_t sum=0,low=4095,high=0;
    for(int i=0;i<7;++i){
        const int raw=adc1_get_raw(ch);
        if(raw<=0 || raw>=4095)return 0;
        if(unsigned(raw)<low)low=raw;
        if(unsigned(raw)>high)high=raw;
        sum+=raw;
    }
    return 2*esp_adc_cal_raw_to_voltage((sum-low-high+2)/5,&cal);
}
bool armBattery(uint32_t failedBoots,const CableHistory& cable,bool matrix){
    const uint32_t us=esp_clk_slowclk_cal_get();
    if(active || !us)return false;
    const uint64_t cycles=((10000000ull<<RTC_CLK_CAL_FRACT)+us/2)/us;
    if(cycles<100000||cycles>RTC_CNTL_ULP_CP_TIMER_SLP_CYCLE_V ||
       esp_sleep_pd_config(ESP_PD_DOMAIN_RTC_SLOW_MEM,ESP_PD_OPTION_ON)!=ESP_OK)return false;
    esp_adc_cal_characteristics_t cal{};
    if(!setupADC(cal))return false;
    const uint32_t ticks=matrix?scanPeriod(us):uint32_t(cycles);
    if(!ticks||!loadImage(matrix))return false;
    gauge->skip=3u*(failedBoots<4?failedBoots:4);
    gauge->threshold=calibrated(critical::Resume,cal);
    gauge->span=gauge->threshold-calibrated(critical::Resume-400,cal);
    gauge->cable=cable;
    gauge->step=calibrated(critical::Resume+critical::ChargeRise,cal)-gauge->threshold;
    gauge->noise=calibrated(critical::Resume+critical::AllowedDip,cal)-gauge->threshold;
    if(gauge->threshold<200||gauge->threshold>=4095||!gauge->noise)return false;
    *guard=ULP_SENTINEL;
    gauge->magic=CELL_MAGIC;
    syncMem();
    adc_hal_set_calibration_param(ADC_NUM_1,get_calibration_offset(ADC_NUM_1,ADC_CHANNEL_9));
    if(matrix&&!claimMatrix(true,uint32_t(cycles)))return false;
    if(adc1_rtc_mode_acquire()!=ESP_OK){
        if(matrix)freeMatrix(true);
        return false;
    }

    esp_sleep_enable_adc_tsens_monitor(true);
    active=2;
    launch(ticks);
    return true;
}
ChargeCheck stopBattery(bool matrix){
    ChargeCheck r;

    haltTimer();
    gauge->stop=1;
    syncMem();
    for(unsigned i=0;i<200 && gauge->busy;++i)esp_rom_delay_us(20);
    stopCore();

    const bool scanner=keys->magic==MATRIX_MAGIC &&
        (gauge->magic==MATRIX_MAGIC||gauge->magic==CELL_MAGIC);
    if(matrix||scanner)freeMatrix(true);
    esp_sleep_enable_adc_tsens_monitor(false);
    syncMem();
    const bool intact=gauge->bytes==sizeof(CellMail) &&
          !gauge->busy && *guard==ULP_SENTINEL && gauge->heartbeat &&
          gauge->outcome>=0 &&
          esp_sleep_get_wakeup_cause()!=ESP_SLEEP_WAKEUP_COCPU_TRAP_TRIG;
    r.healthy=intact && !gauge->errors && gauge->magic==CELL_MAGIC;
    if(matrix){
        r.healthy=r.healthy && scanner;
        r.key=intact && scanner && keys->pressed==1;
    }
    if(matrix||scanner)keys->magic=0;
    r.confirmed=r.healthy && gauge->outcome==1 && gauge->valid>=3;
    r.rise=r.confirmed&&gauge->history;
    r.raw=gauge->previous;
    r.notice=r.healthy && gauge->notice==1 && gauge->cable.on==1;
    if(r.healthy)r.cable=gauge->cable;
    gauge->magic=0;
    active=0;
    return r;
}
}
