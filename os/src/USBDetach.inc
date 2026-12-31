#include <device/dcd.h>
#include <device/usbd_pvt.h>
#include <soc/usb_struct.h>
#include <soc/usb_reg.h>

namespace pmusic::usb {
namespace {

std::atomic<uint32_t> detachAck{};
void detachFence(void* token){
 detachAck.store(uint32_t(reinterpret_cast<uintptr_t>(token)));
}
bool drainDetachedUSB(){
 static uint32_t token=0;

 vTaskDelay(2);

 for(unsigned i=0;tud_task_event_ready();++i){
  if(i==100)return false;
  vTaskDelay(1);
 }
 if(!++token)++token;

 dcd_event_bus_reset(0,TUSB_SPEED_FULL,false);
 usbd_defer_func(detachFence,reinterpret_cast<void*>(uintptr_t(token)),false);
 for(unsigned i=0;i<100;++i){
  if(detachAck.load()==token)return !tud_task_event_ready();
  vTaskDelay(1);
 }
 return false;
}

bool detachFifoIdle(){
 constexpr uint32_t busy=USB_RXFFLSH|USB_TXFFLSH|USB_CSFTRST|USB_PIUFSSFTRST;
 for(unsigned i=0;i<8192;++i)if(!(USB0.grstctl&busy))return true;
 return false;
}

void prepareDiskEndpoints(){
 if(USB0.daintmsk!=(USB_INEPMSK0|USB_OUTEPMSK0))return;
 auto& in=USB0.in_ep_reg[1];
 auto& out=USB0.out_ep_reg[1];
 if(!(in.diepctl&USB_D_EPENA1)){
  USB0.dtknqr4_fifoemptymsk=USB0.dtknqr4_fifoemptymsk&~(1u<<1);
  in.diepctl=0;
  in.dieptsiz=0;
  in.diepint=in.diepint&~USB_D_TXFEMP1;
 }
 if(!(out.doepctl&USB_EPENA1)){
  out.doepctl=0;
  out.doeptsiz=0;
  out.doepint=uint32_t(out.doepint);
 }
}
bool clearDetachedEndpoints(){
 if(!(USB0.dctl&USB_SFTDISCON)||!detachFifoIdle())return false;
 USB0.dtknqr4_fifoemptymsk=0;

 static_assert(unsigned(USB_IN_EP_NUM)==unsigned(USB_OUT_EP_NUM));
 for(unsigned n=1;n<USB_IN_EP_NUM;++n){
  auto& in=USB0.in_ep_reg[n];
  auto& out=USB0.out_ep_reg[n];
  if(in.diepctl&USB_D_EPENA1)in.diepctl=in.diepctl|USB_DI_SNAK1|USB_D_EPDIS1;
  if(out.doepctl&USB_EPENA1)out.doepctl=out.doepctl|USB_DO_SNAK1|USB_EPDIS1;
 }

 dcd_edpt_close_all(0);

 USB0.grstctl=(16u<<USB_TXFNUM_S)|USB_TXFFLSH;
 if(!detachFifoIdle())return false;
 USB0.grstctl=USB_RXFFLSH;
 if(!detachFifoIdle())return false;
 for(unsigned n=0;n<USB_IN_EP_NUM;++n){
  auto& in=USB0.in_ep_reg[n];
  auto& out=USB0.out_ep_reg[n];
  if(n){in.dieptsiz=0;out.doeptsiz=0;}

  in.diepint=in.diepint&~USB_D_TXFEMP1;
  out.doepint=uint32_t(out.doepint);
 }
 USB0.dctl=USB0.dctl|USB_CGOUTNAK|USB_CGNPINNAK;
 return true;
}

bool resetDetachedUSB(){
 if(!(USB0.dctl&USB_SFTDISCON))return false;

 const uint32_t cfg=USB0.gahbcfg;
 if(!(cfg&USB_GLBLLNTRMSK))return false;
 USB0.gahbcfg=cfg&~USB_GLBLLNTRMSK;
 const bool ok=drainDetachedUSB()&&clearDetachedEndpoints();
 USB0.gahbcfg=cfg;
 return ok;
}
}
}
