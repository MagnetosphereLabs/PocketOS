#include <soc/usb_struct.h>
#include <soc/usb_reg.h>

extern "C" void __real_dcd_edpt_stall(uint8_t,uint8_t);

namespace pmusic::usb {
namespace {

template<class Register>
bool stallWait(Register& reg,uint32_t bits,bool set=true){
 for(unsigned i=0;i<8192;++i)if(bool(reg&bits)==set)return true;
 return false;
}

void stallDiskIn(){
 auto& ep=USB0.in_ep_reg[1];
 uint32_t ctl=ep.diepctl;
 if(!(ctl&USB_D_USBACTEP1))return;
 if(ctl&USB_D_EPENA1){

  ep.diepctl=ctl|USB_DI_SNAK1;
  const bool nak=stallWait(ep.diepint,USB_D_INEPNAKEFF1);
  if(nak)ep.diepint=USB_D_INEPNAKEFF1;
  ctl=ep.diepctl;
  if(!(ctl&USB_D_USBACTEP1))return;
  if(ctl&USB_D_EPENA1){
   if(!nak&&!(ctl&USB_D_NAKSTS1)){
    ep.diepctl=ctl|USB_DI_SNAK1|USB_D_STALL1;
    return;
   }
   ep.diepctl=ctl|USB_DI_SNAK1|USB_D_STALL1|USB_D_EPDIS1;
   if(!stallWait(ep.diepint,USB_D_EPDISBLD1))return;
   ep.diepint=USB_D_EPDISBLD1;
  }
 }
 ctl=ep.diepctl;
 if(!(ctl&USB_D_USBACTEP1)||(ctl&USB_D_EPENA1))return;
 ep.diepctl=ctl|USB_DI_SNAK1|USB_D_STALL1;

 USB0.dtknqr4_fifoemptymsk=USB0.dtknqr4_fifoemptymsk&~(1u<<1);
 ep.dieptsiz=0;

 if(((ctl&USB_D_TXFNUM1_M)>>USB_D_TXFNUM1_S)!=1)return;
 constexpr uint32_t fifo=1u<<USB_TXFNUM_S;
 constexpr uint32_t busy=USB_RXFFLSH|USB_TXFFLSH|USB_CSFTRST|USB_PIUFSSFTRST;
 if(!stallWait(USB0.grstctl,busy,false))return;
 USB0.grstctl=fifo|USB_TXFFLSH;

 if(stallWait(USB0.grstctl,busy,false)&&
    (USB0.grstctl&(busy|USB_TXFNUM_M))==fifo)USB0.grstctl=0;
}

void stallDiskOut(){
 auto& ep=USB0.out_ep_reg[1];
 uint32_t ctl=ep.doepctl;
 if(!(ctl&USB_USBACTEP1))return;
 if(!(ctl&USB_EPENA1)){
  ep.doepctl=ctl|USB_STALL1;
  ep.doeptsiz=0;
  return;
 }
 const bool hold=USB0.dctl&USB_GOUTNAKSTS;
 if(!hold)USB0.dctl=USB0.dctl|USB_SGOUTNAK;
 const bool nak=hold||stallWait(USB0.gintsts,USB_GOUTNAKEFF);
 ctl=ep.doepctl;
 if(ctl&USB_USBACTEP1){
  const bool disable=nak&&(ctl&USB_EPENA1);
  ep.doepctl=ctl|USB_STALL1|(disable?USB_EPDIS1:0u);
  if(disable&&stallWait(ep.doepint,USB_EPDISBLD1))ep.doepint=USB_EPDISBLD1;

  if(!(ep.doepctl&USB_EPENA1))ep.doeptsiz=0;
 }

 if(!hold)USB0.dctl=(USB0.dctl&~USB_SGOUTNAK)|USB_CGOUTNAK;
}
}
}

extern "C" void __wrap_dcd_edpt_stall(uint8_t port,uint8_t address){
 if(port||!pmusic::usb::blocks.load()||(address!=0x01&&address!=0x81)){
  __real_dcd_edpt_stall(port,address);
  return;
 }
 if(address==0x81)pmusic::usb::stallDiskIn();
 else pmusic::usb::stallDiskOut();
}
