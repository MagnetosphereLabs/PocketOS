int orbit(uint32_t time,int period,int radius){
 int h=period/2,x=int(time%period),s=x<h?1:-1;
 x%=h;
 return s*((4*radius*x*(h-x)+h*h/2)/(h*h));
}
int sea(uint32_t t){return 112+orbit(t,6600,11);}
bool shelves(int i){
 auto m=stepAt(i).mark;
 return m==Secret||m==Loft||stepAt(i).kind==Reef||(m==Chime&&g.echo);
}
bool deck(int i){
 const auto &p=g.pads[i];auto s=stepAt(i).kind;
 if(s==Shard)return p.timer<1170;
 if(s==Lily)return p.timer<1490;
 if(s==Reef)return sea(g.time)>p.y;
 return true;
}
bool secure(Surface s){return s==Earth||s==Ice||s==Branch;}
int arcX(Surface s,uint32_t t){
 return s==Wheel?orbit(t,3360,12):orbit(t,2800,14);
}
void movePads(){
 for(int i=0;i<g.count;i++){
  Pad& p=g.pads[i];
  const Step& s=stepAt(i);
  const uint32_t t=g.time+i*541;
  p.wasY=p.y;
  switch(s.kind){
   case Float:p.x=p.base+wave(t,2600,8);break;
   case Lift:p.y=s.y+wave(t,2180,8);break;
   case Wheel:p.x=p.base+arcX(s.kind,t);p.y=s.y+orbit(t+840,3360,12);break;
   case Sling:{
    const int dx=arcX(s.kind,t);
    p.x=p.base+dx;p.y=s.y-(dx*dx+48)/96;break;
   }
   case Boat:p.y=s.y+orbit(t,2350,4);p.x=p.base+orbit(t+620,3400,5);break;
   case Lily:
    p.y=s.y+std::min({22,p.timer/69,(2940-p.timer)/18});
    break;
   case Awning:p.y=s.y+(p.timer>0&&p.timer<100?std::min(p.timer,100-p.timer)/10:0);break;
   default:break;
  }
 }
}
void surfaces(){
 if(g.level<18)return;
 if(g.echo>0){
  if(g.echo<=Quantum&&g.foot>=0&&stepAt(g.foot).mark==Chime&&g.y<g.pads[g.foot].y)g.echo=500;
  decay(g.echo);
 }
 decay(g.glide);decay(g.drops);
 for(int i=0;i<g.count;i++){
  Pad& p=g.pads[i];auto kind=stepAt(i).kind;
  if(!p.timer)continue;
  p.timer+=Quantum;
  if(p.timer>=(kind==Lily?2940:kind==Shard?2550:550))p.timer=0;
 }
}
int wind(){

 if(g.leap||g.hurt||g.foot>=0)return 0;
 for(int i=0;i<g.count-1;i++){
  const auto m=stepAt(i).mark;
  if(m!=Updraft&&m!=Headwind&&m!=Tailwind)continue;
  const Pad& p=g.pads[i];
  if(g.x<p.x+p.w-38||g.x>g.pads[i+1].x+4||g.y>p.y+7)continue;
  if(m==Updraft){if(g.y>47)g.vy-=Dt*205;}

  if(!g.windmill){arcade::sound(19);g.windmill=true;}
  return m==Tailwind?28:m==Headwind?-17:0;
 }
 return 0;
}
void takeoff(int from){
 if(from<0||g.level<18)return;
 const auto s=stepAt(from).kind;
 if(s==Sling||s==Wheel){
  const uint32_t t=g.time+541*from;
  const int dx=arcX(s,t+100)-arcX(s,t+((s==Wheel?3360:2800)-100));
  g.vx+=std::clamp(dx*3,-24,24);g.glide=140;
 }
}
void touch(int i,bool dash){
 auto& p=g.pads[i];
 switch(stepAt(i).kind){
  case Lily:case Shard:
   if(!p.timer){
    p.timer=Quantum;
    arcade::sound(stepAt(i).kind==Lily?17:18);
   }
   break;
  case Awning:
   p.timer=Quantum;g.recoil=dash;break;
  case Wheel:case Boat:case Sling:arcade::sound(16);break;
  case Earth:
   if(stepAt(i).mark==Straw)arcade::sound(20);
   else if(g.level/3==11){arcade::sound(20);g.drops=490;}
   else if(g.level/3==12)arcade::sound(16);
   break;
  default:break;
 }
}
