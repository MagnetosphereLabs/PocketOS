#pragma once
#include <atomic>
#include <tusb.h>
#include <device/dcd.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <soc/usb_struct.h>
#include <soc/usb_reg.h>
#include <soc/usb_wrap_struct.h>
#include <soc/usb_wrap_reg.h>
#include <hal/usb_hal.h>

namespace usbstart {
static std::atomic<uint32_t> activity{};

static bool detach(){
    if(!tud_disconnect())return false;
    auto conf=USB_WRAP.otg_conf.val;
    if(!(conf&USB_WRAP_PHY_SEL)){
        constexpr uint32_t pulls=USB_WRAP_DP_PULLUP|USB_WRAP_DP_PULLDOWN|
                                  USB_WRAP_DM_PULLUP|USB_WRAP_DM_PULLDOWN;
        USB_WRAP.otg_conf.val=(conf&~pulls)|USB_WRAP_PAD_PULL_OVERRIDE;
    }
    return true;
}
static bool attach(bool recovering=false){
    if(recovering&&(USB0.dctl&USB_SFTDISCON)){
        usb_hal_context_t internal{};
        usb_hal_init(&internal);
    }
    if(USB0.dctl&USB_SFTDISCON)USB0.dcfg=USB0.dcfg&~USB_DEVADDR_M;

    if(!USB_WRAP.otg_conf.phy_sel)USB_WRAP.otg_conf.pad_pull_override=0;
    return tud_connect();
}

class FirstAttach {
    uint32_t seen=0,frame=0,address=0,line=0;
    TickType_t since=0,quiet=0;
    bool armed=false,observed=false,paused=false,pending=false,connection=false;
    static bool inFlight(){
        constexpr uint32_t events=USB_USBRST|USB_RESETDET|USB_ENUMDONE|USB_RXFLVI|
                                  USB_IEPINT|USB_OEPINT|USB_WKUPINT;
        return tud_task_event_ready()||(USB0.gintmsk&USB0.gintsts&events);
    }
    bool changed()const{
        return activity.load()!=seen||tud_connected()!=connection||
               (USB0.dcfg&USB_DEVADDR_M)!=address||(USB0.dsts&USB_SOFFN_M)!=frame;
    }
public:
    void start(){
        pending=false;quiet=0;
        armed=tud_inited()&&!tud_mounted();
        if(!armed)return;
        seen=activity.load();
        const uint32_t bus=USB0.dsts;
        frame=bus&USB_SOFFN_M;line=bus&USB_DEVLNSTS_M;
        address=USB0.dcfg&USB_DEVADDR_M;
        connection=tud_connected();
        observed=connection||address!=0;
        paused=tud_suspended();
        since=xTaskGetTickCount();
    }

    void cancel(){armed=pending=false;quiet=0;}
    void resume(bool force=false){
        if(!quiet)return;
        if(!tud_inited()){cancel();return;}
        const auto now=xTaskGetTickCount();
        const bool active=tud_mounted()||tud_suspended()||changed();
        const bool busy=inFlight();
        if(!active&&!busy&&!force&&TickType_t(now-since)<quiet)return;
        quiet=0;since=now;
        if(active||busy||!(USB0.dctl&USB_SFTDISCON)){
            if(!USB_WRAP.otg_conf.phy_sel)USB_WRAP.otg_conf.pad_pull_override=0;
            if(USB0.dctl&USB_SFTDISCON)tud_connect();
            if(active)observed=true;
        }else if(!usbstart::attach(true))usbstart::attach();
        line=USB0.dsts&USB_DEVLNSTS_M;
        if(tud_mounted())cancel();
    }
    void stop(){resume(true);cancel();}
    bool silent()const{return armed&&!observed;}
    bool canRetry()const{
        if(!armed||quiet||!pending||!tud_inited()||tud_mounted()||tud_suspended()||inFlight())return false;
        const uint32_t bus=USB0.dsts;
        if((bus&USB_DEVLNSTS_M)!=line||(observed&&(bus&USB_SUSPSTS)))return false;
        return !changed()&&!tud_mounted();
    }
    bool release(){
        if(!silent()||!canRetry())return false;
        pending=false;since=xTaskGetTickCount();
        if(!usbstart::detach())return false;
        quiet=pdMS_TO_TICKS(1600);
        return true;
    }
    bool replug(){
        if(!silent()||!tud_inited()||tud_mounted()||tud_suspended()||inFlight()||changed())return false;
        if(!quiet){
            line=USB0.dsts&USB_DEVLNSTS_M;
            pending=true;
            if(!release())return false;
        }
        since=xTaskGetTickCount();
        quiet=pdMS_TO_TICKS(5000);
        return true;
    }
    bool stalled(){
        if(!armed||quiet)return false;
        pending=false;
        if(!tud_inited()||tud_mounted()){cancel();return false;}
        const auto now=xTaskGetTickCount();
        const uint32_t bus=USB0.dsts, current=activity.load(), addr=USB0.dcfg&USB_DEVADDR_M;
        const bool link=tud_connected();
        const bool progress=current!=seen||link!=connection||addr!=address||(bus&USB_SOFFN_M)!=frame;
        const bool edge=(bus&USB_DEVLNSTS_M)!=line;
        if(progress)observed=true;
        seen=current;connection=link;address=addr;frame=bus&USB_SOFFN_M;line=bus&USB_DEVLNSTS_M;
        if(tud_suspended()||((connection||address)&&(bus&USB_SUSPSTS))){
            paused=true;since=now;return false;
        }
        if(paused||progress||edge||inFlight()){
            paused=false;since=now;return false;
        }
        if(TickType_t(now-since)<pdMS_TO_TICKS(observed?8000:1800))return false;
        if((bus&USB_SUSPSTS)&&!connection&&!address)observed=false;
        pending=true;
        return canRetry();
    }
};
}

extern "C" void IRAM_ATTR tud_event_hook_cb(uint8_t port,uint32_t id,bool isr){
    if(!port&&isr&&(id==DCD_EVENT_BUS_RESET||id==DCD_EVENT_SETUP_RECEIVED||
                    id==DCD_EVENT_RESUME))++usbstart::activity;
}
