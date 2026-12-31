#pragma once
#include <stdint.h>
#include <sys/time.h>
#include <esp_sleep.h>
#include <esp_timer.h>
#include <esp_private/esp_clk.h>
#include <soc/rtc.h>

namespace sleepclock {
constexpr uint32_t Q = 1u << 19;
constexpr uint32_t Samples = 512;

constexpr int64_t MinCorrectionUs = 30000000LL;
inline bool stablePeriod(uint32_t p) { return p >= 11*Q && p <= 20*Q; }

inline int64_t correction(uint64_t ticks, uint32_t entry, uint32_t exit, int64_t elapsed) {
    if (!stablePeriod(entry) || !stablePeriod(exit) ||
        elapsed < MinCorrectionUs || elapsed > 32LL*86400*1000000 ||
        !ticks || ticks > 300000000000ULL) return 0;
    const uint32_t spread = entry > exit ? entry-exit : exit-entry;
    if (spread > entry/20) return 0;

    const int64_t measured = (ticks * (entry+exit) + Q) / (2*Q);
    const int64_t delta = measured - elapsed;
    if (delta < -elapsed/20 || delta > elapsed/20) return 0;
    return delta;
}

inline int64_t wallUs() {
    timeval tv{};
    if (gettimeofday(&tv, nullptr) != 0 || tv.tv_sec < 1640995200 || tv.tv_sec >= 2145916800) return 0;
    return int64_t(tv.tv_sec) * 1000000 + tv.tv_usec;
}

using WakeTest = bool (*)();

inline void (*onMaintenance)()=nullptr;

inline WakeTest onPower=nullptr;
constexpr uint64_t MotionPeriodUs = 1000000;
struct Hooks {
    uint64_t (*until)() = nullptr;
    WakeTest engage = nullptr;
    WakeTest healthy = nullptr;
    int (*release)(bool) = nullptr;
    WakeTest key = nullptr;

    bool requireKeys = false;
};
struct Calibration {
    uint32_t period=0;
    int64_t wall=0,mono=0;
    uint64_t tick=0;
    void capture(uint32_t p){
        period=p;wall=wallUs();mono=esp_timer_get_time();tick=rtc_time_get();
    }

    void sample(){
        if(!period || esp_timer_get_time()-mono<300000000LL ||
           rtc_clk_slow_freq_get()!=RTC_SLOW_FREQ_8MD256)return;
        int64_t after=wallUs(), elapsed=esp_timer_get_time()-mono;
        uint64_t ticks=(rtc_time_get()-tick)&((1ULL<<48)-1);
        uint32_t p=rtc_clk_cal(RTC_CAL_RTC_MUX,Samples);
        if(!stablePeriod(p))return;
        if(after&&wall&&after-wall>=elapsed-250000&&after-wall<=elapsed+250000){
            const int64_t err=correction(ticks,period,p,after-wall);
            const int64_t corrected=wallUs()+err;
            if((err>1000||err< -1000)&&corrected>=1640995200000000LL&&corrected<2145916800000000LL){
                timeval tv{};tv.tv_sec=corrected/1000000;tv.tv_usec=corrected%1000000;
                settimeofday(&tv,nullptr);
            }
        }
        capture(p);
    }
};

inline esp_err_t sleepWindows(WakeTest active,WakeTest poll,Hooks h,Calibration* cal=nullptr){
    bool ulp=active&&active()&&h.engage&&h.release&&h.healthy&&h.engage();
    if(h.requireKeys&&!ulp)return esp_err_t(-1);
    bool first=true;
    auto stop=[&](bool fault=false){if(!ulp)return 0;ulp=false;return h.release(fault);};
    for(;;){
        const uint64_t due=h.until?h.until():UINT64_MAX;

        if(due<=200000){stop();return ESP_OK;}
        const bool fallback=!ulp&&active&&poll&&active();
        const uint64_t interval=ulp?(first?1500000:30000000):fallback?MotionPeriodUs:UINT64_MAX;

        uint64_t delay=interval;
        if(h.until && cal && delay>302000000ULL)delay=302000000ULL;
        if(onPower && delay>30000000ULL)delay=30000000ULL;
        const bool event=due!=UINT64_MAX && due-180000<=delay;
        if(event)delay=due-180000;
        const bool timed=delay!=UINT64_MAX;
        if(timed){
            const esp_err_t e=esp_sleep_enable_timer_wakeup(delay);
            if(e!=ESP_OK){stop();return e;}
        }
        const esp_err_t rc=esp_light_sleep_start();
        const auto reason=rc==ESP_OK&&timed?esp_sleep_get_wakeup_cause():ESP_SLEEP_WAKEUP_EXT1;
        const esp_err_t cleanup=timed?esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_TIMER):ESP_OK;
        if(rc!=ESP_OK||cleanup!=ESP_OK){stop();return rc!=ESP_OK?rc:cleanup;}
        if((h.key&&h.key())||reason==ESP_SLEEP_WAKEUP_EXT1||!timed){stop();return ESP_OK;}
        if(reason!=ESP_SLEEP_WAKEUP_TIMER){
            if(stop()<0){
                if(h.requireKeys)return esp_err_t(-1);
                continue;
            }
            return ESP_OK;
        }
        if(event || (onPower&&onPower())){stop();return ESP_OK;}
        if(ulp){
            if(!h.healthy()){
                if(stop(true)>0)return ESP_OK;
                if(h.requireKeys)return esp_err_t(-1);
            }
            first=false;
        }else if(fallback&&poll())return ESP_OK;
        if(h.until&&cal)cal->sample();

        if(h.until&&onMaintenance&&h.until()>1000000ULL)onMaintenance();
    }
}
inline esp_err_t start(WakeTest active = nullptr, WakeTest poll = nullptr, Hooks h = {}) {
    static_assert(RTC_CLK_CAL_FRACT == 19, "Check RTC period representation");

    if (rtc_clk_slow_freq_get() != RTC_SLOW_FREQ_RTC) return sleepWindows(active,poll,h);
    const bool wasFast = rtc_clk_8m_enabled(), wasDivider = rtc_clk_8md256_enabled();
    const uint32_t previous = esp_clk_slowclk_cal_get();
    if (previous < 4*Q || previous > 11*Q) return sleepWindows(active,poll,h);

    rtc_clk_8m_enable(true, true);
    const uint32_t entry = rtc_clk_cal(RTC_CAL_8MD256, Samples);
    if (!stablePeriod(entry) || !rtc_clk_8md256_enabled()) {
        rtc_clk_8m_enable(wasFast, wasDivider);
        return sleepWindows(active,poll,h);
    }
    rtc_clk_slow_freq_set(RTC_SLOW_FREQ_8MD256);
    if (rtc_clk_slow_freq_get() != RTC_SLOW_FREQ_8MD256) {
        rtc_clk_slow_freq_set(RTC_SLOW_FREQ_RTC);
        if (rtc_clk_slow_freq_get() == RTC_SLOW_FREQ_RTC) rtc_clk_8m_enable(wasFast, wasDivider);
        return sleepWindows(active,poll,h);
    }

    esp_clk_slowclk_cal_set(entry);
    Calibration window;window.capture(entry);
    const esp_err_t result = sleepWindows(active,poll,h,&window);
    const int64_t before=window.wall,mono=window.mono;
    const uint64_t startTick=window.tick;
    const uint64_t ticks = (rtc_time_get()-startTick) & ((1ULL<<48)-1);
    const int64_t elapsed = esp_timer_get_time()-mono;
    const int64_t after = wallUs();
    const bool unchanged = rtc_clk_slow_freq_get() == RTC_SLOW_FREQ_8MD256;
    const uint32_t exit = result == ESP_OK && unchanged && elapsed >= MinCorrectionUs
        ? rtc_clk_cal(RTC_CAL_RTC_MUX, Samples) : 0;

    rtc_clk_slow_freq_set(RTC_SLOW_FREQ_RTC);
    if (rtc_clk_slow_freq_get() != RTC_SLOW_FREQ_RTC) return result;
    esp_clk_slowclk_cal_set(previous);
    rtc_clk_8m_enable(wasFast, wasDivider);

    if (!before || !after || after-before < elapsed-250000 || after-before > elapsed+250000)
        return result;
    const int64_t delta = correction(ticks, window.period, exit, after-before);
    if (delta < -1000 || delta > 1000) {
        const int64_t current = wallUs();
        const int64_t adjusted = current + delta;
        if (current >= after && current-after < 250000 && adjusted >= 1640995200000000LL &&
            adjusted < 2145916800000000LL) {
            timeval tv{};
            tv.tv_sec = adjusted/1000000;
            tv.tv_usec = adjusted%1000000;
            settimeofday(&tv, nullptr);
        }
    }
    return result;
}
}
