#pragma once
#include <cstdint>

#include <M5Unified.h>
#include <driver/gpio.h>
#if defined(BOARD_ID) && ((BOARD_ID + 0) > 0)
#error "A fixed BOARD_ID disables Cardputer family detection"
#endif

namespace pocketboard {
enum class Model : uint8_t { Unknown, Classic, Adv };
inline Model model=Model::Unknown;
inline bool probeDisplay(){

 gpio_set_direction(GPIO_NUM_46,GPIO_MODE_INPUT);
 gpio_pulldown_en(GPIO_NUM_46);
 if(!M5.Display.init())return false;
 const auto board=M5.Display.getBoard();
 return board==m5::board_t::board_M5Cardputer||board==m5::board_t::board_M5CardputerADV;
}
inline void detect(){
 const auto board=M5.getBoard();
 model=board==m5::board_t::board_M5Cardputer?Model::Classic:
       board==m5::board_t::board_M5CardputerADV?Model::Adv:Model::Unknown;
}
inline bool supported(){return model!=Model::Unknown;}
inline bool detected(){return supported();}
inline bool classic(){return model==Model::Classic;}
inline bool adv(){return model==Model::Adv;}
}
