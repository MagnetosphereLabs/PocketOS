constexpr unsigned WorldMs=680, ShowTotalMs=WorldMs*(Count/3);
int worldPoints(int i){return best(i*3)+best(i*3+1)+best(i*3+2);}
void celebration(Scene& c){
 const uint32_t t=g.clock;
 const int n=std::min(int(t/WorldMs),Count/3);
 const bool done=n==Count/3;
 const int f=done?0:t%WorldMs;
 int prior=0;
 for(int i=0;i<n;i++)prior+=worldPoints(i);
 const float a=std::min(f/395.f,1.f);
 const int increment=done?0:int(std::lround(worldPoints(n)*a*(2-a)));
 nest(c,6760);
 const int lift=t<260?int((260-t)*(260-t)/520):0;
 panel(c,13,8-lift,214,86);
 char buf[48];
 if(!done){
  const int pop=f<230?(230-f)*(230-f)/6400:0;
  c.text(120,22-lift-pop,Woods[n],Bold,Paper,192,1);
  std::snprintf(buf,sizeof buf,"+%d",increment);
  c.text(120,45-lift,buf,Hero,Gold,164,1);
  std::snprintf(buf,sizeof buf,"Total    %d",prior+increment);
  c.text(120,67-lift,buf,Nav,Teal,188,1);
  for(int i=0;i<Count/3;i++)c.box(34+i*13,80-lift,8,i==n?5:3,i<=n?Gold:rgb(0x5c5379),1);
 }else{
  c.text(120,22-lift,"Home together",Bold,Paper,180,1);
  std::snprintf(buf,sizeof buf,"%d pts",prior);
  c.text(120,45-lift,buf,Hero,Gold,180,1);
  const int count=bells();
  std::snprintf(buf,sizeof buf,"%d of %d bells",count,Count);
  c.text(120,65-lift,buf,Nav,Teal,172,1);
  c.text(120,82-lift,count==Count?"Gold collar unlocked!":"All 14 worlds complete",Mini,Paper,205,1);
  for(int i=0;i<8;i++){
   const int shift=(t/110+i*7)%15;
   if(shift<6)c.sprite(23+174*(i%2)+7*(i/4),18+14*(i/2)+shift/2,a::Spark);
  }
 }
 c.box(114,105,116,21,Ink,6);
 c.keys(172,115,done?"Enter = Levels":"Enter = Total",Paper,Gold,110);
}
void tale(uint32_t elapsed,uint32_t now){
 const auto old=g.clock;
 g.clock+=elapsed;
 auto cue=[&](unsigned at,int sound){if(old<at&&g.clock>=at)arcade::sound(sound);};
 if(g.mode==Morning){
  cue(1420,10);cue(1800,10);cue(3460,3);cue(4010,13);cue(4450,8);
  if(g.clock>=5200){start(18,now);g.arrival=true;}
 }else if(g.mode==Nest){
  cue(2080,10);cue(2530,22);cue(4030,10);cue(4860,21);
  if(g.clock>=7000){change(Finale,now);arcade::sound(21);}
 }else if(g.mode==Finale){
  constexpr int notes[]={21,22,23,24,22,23,24,25,23,24,25,26,27,28};
  unsigned n=g.clock/WorldMs;
  if(n!=old/WorldMs&&n<Count/3)arcade::sound(notes[n]);
  cue(ShowTotalMs,29);
  if(g.clock>=ShowTotalMs+3000)g.clock-=1650;
 }
}
