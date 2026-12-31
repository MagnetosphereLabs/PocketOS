#pragma once
#include "Arcade.h"
#include "Paint.h"

namespace arcade_menu {
struct Checkpoint {
 enum Stage : uint8_t { Ready, Chime, Showing, Problem };
 Stage stage=Ready;
 int16_t action=0;
 uint32_t since=0,frame=0;
 static constexpr unsigned FrameMs=30,Frames=16;
 bool busy()const{return stage==Chime||stage==Showing;}
 bool visible()const{return stage!=Ready;}
 void begin(unsigned game){
  action=0;frame=0;stage=Chime;
  arcade::checkpoint(game);
 }
 void queue(int key){if(!action)action=int16_t(key);}
 bool advance(unsigned game,uint32_t now){
  if(!busy())return false;
  const auto result=arcade::status(game);
  if(result==arcade::Save::Failed||result==arcade::Save::Idle){
   stage=Problem;action=0;return true;
  }

  if(stage==Chime){
   if(result==arcade::Save::Staged)return false;
   stage=Showing;since=now;frame=0;return true;
  }
  const uint32_t count=(now-since)/FrameMs;
  if(result==arcade::Save::Saved&&count>=Frames){stage=Ready;return true;}
  if(frame==count)return false;
  frame=count;return true;
 }
 bool resolve(unsigned game,bool retry,bool skip){
  if(stage!=Problem)return false;
  if(retry){
   arcade::retry(game);stage=Chime;frame=0;
  }else if(skip)stage=Ready;
  return true;
 }
 void resume(unsigned game){

  action=0;
  if(visible()&&arcade::status(game)==arcade::Save::Saved)stage=Ready;
 }
 void lane(ui::Scene& c,int center,int y,ui::Color plate,ui::Color ink,
           ui::Color accent,const ui::Sprite& mascot,int lift=0)const{
  if(stage==Problem){
   c.text(center,y-12,"Save failed",ui::Nav,accent,140,1);
   c.text(center,y+2,"Enter = Retry",ui::Mini,ink,140,1);
   c.text(center,y+16,"S = Skip    Esc = Exit",ui::Mini,ink,144,1);
   return;
  }
  if(stage!=Showing)return;
  const int halfHeight=mascot.h<24?16:18;
  c.box(center-66,y-halfHeight,132,2*halfHeight,plate,8);
  c.sprite(center-38-mascot.w/2,y-mascot.h/2-lift,mascot);
  c.text(center-12,y,"Saving",ui::Nav,ink,56);
  constexpr int hop[]={0,1,3,4,3,1,0};
  for(unsigned n=0;n<3;++n){
   const unsigned t=(frame+Frames-3*n)%Frames;
   const int bounce=t<7?hop[t]:0;
   c.box(center+34+6*n,y+2-bounce,3,3,bounce?accent:ink,1);
  }
 }
};
}
