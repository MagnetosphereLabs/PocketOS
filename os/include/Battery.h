#pragma once
#include <algorithm>
#include <cstdint>
#include "Depletion.h"

namespace cell {
inline int estimate(int mv){

 struct Point{int16_t mv,level;};

 static constexpr Point curve[]={{critical::Empty,0},{critical::FinalWarning,5},
  {critical::Resume,10},{3660,24},{3720,39},{3780,54},{3860,67},{3950,79},{4030,91},
  {4110,96},{4150,99},{4180,100}};
 if(mv<=curve[0].mv)return 0;
 Point a=curve[0];
 for(auto b:curve){

  if(mv<=b.mv)return std::max(1,a.level+((mv-a.mv)*(b.level-a.level)+(b.mv-a.mv)/2)/(b.mv-a.mv));
  a=b;
 }
 return 100;
}
inline int median(int a,int b,int c){return std::max(std::min(a,b),std::min(c,std::max(a,b)));}

struct HostResume {
 bool verify=false,haveFrame=false;
 uint16_t frame=0;
 uint32_t next=0;
 template<class Read> bool live(uint32_t now,bool wake,bool ready,Read read){
  if(wake){verify=true;haveFrame=false;}
  if(!ready){verify=haveFrame=false;return false;}
  if(!verify)return true;
  if(haveFrame&&int32_t(now-next)<0)return false;
  uint16_t value=read();
  if(haveFrame&&value!=frame){verify=false;return true;}
  next=now+(haveFrame?125:12);frame=value;haveFrame=true;
  return false;
 }
};

struct DischargeTrend {
 uint32_t start=0,sum=0;
 uint16_t count=0,lo=0,hi=0,last=0,older=0,top=0,mid=0;
 bool resting=false,falling=false;
 void observe(uint32_t t,int mv,bool atRest){
  constexpr uint32_t span=180000;
  if(resting!=atRest||t-start>2*span){*this={};resting=atRest;}
  if(count&&t-start>=span){

   if(count>=3){
    const unsigned n=count-2,inside=sum-lo-hi;
    const int center=int((inside+n/2)/n);
    const int low=std::max(int(lo),center-6),high=std::min(int(hi),center+6);
    const int v=int((inside+low+high+count/2)/count);
    if(last){
     const int upper=std::max(v,int(last)),avg=(v+last+1)/2;

     if(v+15<=older){mid=0;top=uint16_t(v);falling=false;}
     else if(avg>top)top=uint16_t(avg);
     if(avg>top-4){mid=0;falling=false;}
     else if(!mid&&upper<=top-6)mid=uint16_t(avg);
     else if(mid&&upper<=mid-7&&upper<=top-14)falling=true;
    }
    older=last;last=uint16_t(v);
   }else {older=last=top=mid=0;falling=false;}
   count=0;
  }
  if(!count){start=t;lo=hi=uint16_t(mv);sum=0;}
  lo=std::min(lo,uint16_t(mv));hi=std::max(hi,uint16_t(mv));
  if(count<65535){sum+=unsigned(mv);++count;}
 }
 bool lost(int raw,int filtered)const{
  return falling&&std::max(raw,filtered)<=top-10;
 }
};

struct Recovery {
 uint32_t saved=0,held=0;
 uint16_t mv[12]{},reference=0;
 uint8_t count=0,pos=0;
 int center()const{
  if(!count)return 0;
  uint16_t sorted[12];
  std::copy_n(mv,count,sorted);
  std::sort(sorted,sorted+count);
  return sorted[(count-1)/2];
 }
 void observe(uint32_t t,int v,int before,bool alarm,bool gap,int rest){
  if(reference&&t-held>=60000)reference=0;
  if(gap){count=pos=0;before=rest;}

  if(!reference){
   const int base=count>=3?center():before;
   if(alarm||(base&&v<=base-18)){
    reference=uint16_t(base?base:v);held=t;
   }
  }
  if(alarm)held=t;
  if(!count||t-saved>=5000){
   saved=t;mv[pos]=uint16_t(v);pos=(pos+1)%12;
   if(count<12)++count;
  }
 }
};
static_assert(sizeof(Recovery)<=36,"voltage history RAM budget");
struct Gauge {
 Recovery recovery;
 DischargeTrend trend;
 int voltage=0,percent=-1,prior=0,older=0;
 uint8_t supply=0;
 bool host=false,checkCable=false;

 uint8_t indicator()const{return checkCable?0:supply;}
 uint32_t last=0,moved=0,edge=0,noUsb=0,plateauAt=0,stableAt=0,rested=0;
 int pre=0,bias=0,plateau=0,baseline=0,peak=0;
 uint32_t riseAt=0,proofAt=0;
 int riseFrom=0,proofV=0,postStep=0;
 uint16_t candidatePeak=0;
 uint8_t higher=0,wakeChecks=0;
 uint16_t sleepPrior=0,sleepPeak=0,risePeak=0,transitionFrom=0;

 static constexpr int StrongStep=70;
 uint8_t sag=0;
 uint8_t lowCount=0,criticalCount=0,oneCount=0,reconcile=0;
 bool rising=false;
 uint8_t minGain=20;
 uint8_t samples=0,absent=0,dip=0;
 bool credible=false;
 uint16_t restStart=0;

 bool attachedStep()const{return pre>0&&bias>=44;}

 void restingSample(int raw){
  if(!critical::valid(raw)){sleepPrior=0;return;}
  sleepPeak=std::max(sleepPeak,std::min(sleepPrior,uint16_t(raw)));
  sleepPrior=uint16_t(raw);
 }
 void source(bool connected,uint32_t now,int v,int previous){
  checkCable=false;transitionFrom=0;trend={};recovery={};
  supply=connected?1:0;
  pre=previous;edge=moved=stableAt=now;
  baseline=peak=proofV=postStep=v;plateau=0;dip=higher=0;rising=false;proofAt=now;
  bias=connected?std::clamp(v-previous,0,120):0;
  if(connected&&!previous)bias=55;
 }
 void sample(uint32_t now,int raw,bool usb,bool steadyLoad,bool waking=false,bool alarm=false){
  if(waking&&host&&!usb)checkCable=true;
  if(raw<2500||raw>4550){
   oneCount=0;
   if(samples&&uint32_t(now-last)>30000){*this=Gauge{};}
   return;
  }
  const uint32_t dt=now-last;
  const bool gap=samples&&dt>12000;
  const int restedPeak=sleepPeak;

  const int latestRest=sleepPeak?std::min(sleepPrior,sleepPeak):
                       restStart?std::min(sleepPrior,restStart):sleepPrior;

  const int gapFrom=std::max(voltage,restStart?int(restStart):baseline);
  sleepPrior=sleepPeak=restStart=0;
  if(gap||!steadyLoad||supply)sag=0;
  if(gap||waking){wakeChecks=4;higher=0;}
  const bool first=samples==0;
  int old=voltage;

  if(first||(gap&&dt>=24000)||usb||host||supply)transitionFrom=0;
  else if(!steadyLoad&&!transitionFrom&&credible)
   transitionFrom=uint16_t(rising?riseFrom:std::max(baseline,old));
  last=now;
  if(first||gap){

   if(first||!supply)peak=raw;
   voltage=baseline=prior=older=raw;plateau=0;
   stableAt=rested=now;samples=1;absent=dip=lowCount=criticalCount=oneCount=0;rising=false;
   if(first)source(usb,now,raw,0);

   if(gap){
    moved=now;credible=false;

    if(steadyLoad&&!supply&&!usb&&raw<=gapFrom-40)baseline=gapFrom;

    reconcile=uint8_t(std::min(100u,dt/24000u));
    if(host&&!usb)checkCable=true;

    if(supply)peak=std::max(peak,restedPeak-24);
    if(!host&&!usb&&!supply&&raw>gapFrom+50&&raw>=restedPeak-56){

     rising=true;minGain=40;riseAt=now;riseFrom=gapFrom;risePeak=restedPeak;
    }
   }
  } else {
   if(samples<255)++samples;

   const int observed=median(older,prior,raw);
   older=prior;prior=raw;
   int diff=observed-old;
   voltage=diff>26||diff< -26?observed:old+(diff+(diff>0?2:-2))/4;
  }
  if(usb){
   if(!host)trend={};
   checkCable=false;absent=dip=0;host=true;
   if(!supply)source(true,now,voltage,std::max(rising?riseFrom:old,int(recovery.reference)));
  }else if(host){
   if(!absent){noUsb=now;absent=1;}
   if(now-noUsb>=3000){
    host=false;absent=0;checkCable=false;

    if(supply&&(!attachedStep()||voltage<pre+20||voltage<peak-15))
     source(false,now,voltage,old);
   }
  }

  if(!steadyLoad){
   stableAt=now;baseline=voltage;
   if(!reconcile)rising=false;
  }else if(transitionFrom){

   if(!rising&&std::min(raw,voltage)>=transitionFrom+StrongStep)
    baseline=transitionFrom;
   transitionFrom=0;
  }
  if(!host&&!supply){
   recovery.observe(now,voltage,old,alarm,gap,latestRest);
   if(rising&&riseFrom<recovery.reference){rising=false;stableAt=now;}
  }
  if(!host&&steadyLoad&&!supply){
   if(!rising){

    if(voltage>baseline-40)sag=0;
    if((voltage<baseline-6||now-stableAt>180000)&&
       (voltage>baseline-40||++sag>=4)){
     baseline=voltage;stableAt=now;sag=0;
    }

    baseline=std::max(baseline,int(recovery.reference));

    if(voltage>=baseline+44||(now-stableAt>=60000&&voltage>=baseline+24)){
     minGain=voltage>=baseline+44?40:20;
     rising=true;riseAt=now;riseFrom=baseline;risePeak=0;
    }
   }else if(voltage<riseFrom+minGain||voltage<int(risePeak)-56){
    rising=false;baseline=voltage;stableAt=now;
   }else if(raw<riseFrom+minGain){

    rising=false;baseline=riseFrom;stableAt=now;
   }else if(now-riseAt>=1800){
    source(true,now,voltage,riseFrom);
   }
  }

  if(supply&&samples>=3&&voltage>peak){
   candidatePeak=uint16_t(higher?std::min(int(candidatePeak),voltage):voltage);
   if(++higher>=4){peak=candidatePeak;higher=0;}
  }else higher=0;
  if(!host&&supply){

   if(!steadyLoad&&!trend.resting)trend={};
   if(steadyLoad&&now-rested>=20000)trend.observe(now,voltage,false);
   const int drop=peak-voltage;

   const bool taperDrop=supply==2&&drop>18;
   if((drop>32||taperDrop) && (samples>=3||raw<peak-32)){

    const int required=drop<=32?12:(wakeChecks||voltage<=critical::Empty+10)?2:4;
    if(++dip>=required)source(false,now,voltage,old);
   }else dip=0;
   if(supply&&trend.lost(raw,voltage))source(false,now,voltage,old);
   if(voltage>proofV+9){proofV=voltage;proofAt=now;}

   if(supply&&!attachedStep()&&voltage<4140&&voltage-postStep<50&&now-proofAt>=240000)
    source(false,now,voltage,old);
  }
  if(wakeChecks)--wakeChecks;
  if(supply){
   uint32_t age=now-edge;
   if(age<=6500){
    postStep=std::max(postStep,voltage);
    if(pre)bias=std::max(bias,std::clamp(voltage-pre,0,120));
   }

   bool high=voltage>=4150;
   bool climbing=voltage>=4105&&voltage-postStep>=50;
   if((!high&&!climbing)||!steadyLoad)plateau=0;
   else if(!plateau||voltage-plateau>10||plateau-voltage>10){
    plateau=voltage;plateauAt=now;
   }else if(supply==1&&now-plateauAt>=(high?180000u:480000u)){
    supply=2;percent=100;moved=now;
   }
   if(supply==2&&voltage<4080)supply=1;
  }
  int adjusted=voltage;
  if(supply)adjusted-=bias*std::clamp(4190-voltage,0,60)/60;
  int target=estimate(adjusted);
  if(supply==1)target=std::min(99,target);
  if(supply==2)target=100;
  if(!supply&&raw<=critical::Resume+10&&target<=10){if(lowCount<3)++lowCount;}
  else lowCount=0;
  if(lowCount&&target<=5&&raw<=critical::FinalWarning+10){if(criticalCount<3)++criticalCount;}
  else criticalCount=0;

  if(!supply&&raw>critical::Empty&&estimate(raw)==1){
   if(oneCount<3)++oneCount;
  }else oneCount=0;
  if(first){percent=target;return;}
  if(samples<3)return;
  credible=true;

  if(supply&&(absent||dip))return;

  if(reconcile&&steadyLoad&&now-rested>=4500){
   if(target>percent&&(supply||target>=percent+10))
    percent=std::min({target,percent+reconcile,supply==2?100:99});
   reconcile=0;
  }
  if((lowCount&&lowCount<3)||(criticalCount&&criticalCount<3))return;
  if(lowCount==3) {

   percent=oneCount==3?1:std::min(percent,target);moved=now;
  } else if(!supply&&recovery.reference&&target>10&&
            (alarm||voltage<int(recovery.reference)-6)){

   return;
  } else if(now-rested<=14000&&percent-target>=4&&!host){
   percent=target;moved=now;
  } else if(now-edge>=8000){
   if(target<percent&&now-moved>=(supply?45000u:6000u)){
    --percent;moved=now;
   } else if(target>percent&&now-moved>=(supply?30000u:120000u)){
    ++percent;moved=now;
   }
  }
  if(supply==1&&percent>=100)percent=99;
 }
};
struct Warnings {
 bool ten=false,five=false,one=false,recovering=false,visible=false,recoverFive=false;
 bool recoveringOne=false,desk=false;
 uint32_t recoveredOne=0;
 uint32_t recovered=0,shown=0,recoveredFive=0;
 uint8_t level=0;
 bool finalAlert()const{return visible&&level==1;}
 bool glance()const{return visible&&desk;}
 static constexpr uint32_t deskSpan=14000,deskRamp=320;
 uint32_t duration()const{return level==1?6000u:desk?deskSpan:3800u;}
 bool animating(uint32_t now)const{
  const uint32_t span=level==1?280:desk?deskRamp:220;
  return visible&&(now-shown<span||now-shown>=duration()-span);
 }
 bool due(int percent)const{
  if(percent<=0||percent>10)return false;
  return percent==1?!one:percent<=5?!five:!ten;
 }

 bool update(uint32_t now,const Gauge& g,bool canShow,bool screenOff=false){
  if(!g.credible||g.supply||!canShow||now-shown>=duration())visible=false;
  if(!g.credible||g.percent<0){recovering=recoverFive=recoveringOne=false;return false;}

  if(g.supply&&g.percent>=4){
   if(!recoveringOne){recoveringOne=true;recoveredOne=now;}
   if(now-recoveredOne>=60000)one=false;
  }else recoveringOne=false;
  if(g.percent>=8){
   if(!recoverFive){recoverFive=true;recoveredFive=now;}
   if(now-recoveredFive>=60000)five=one=false;
  }else recoverFive=false;
  if(g.percent>=14){
   if(!recovering){recovering=true;recovered=now;}
   if(now-recovered>=60000)ten=five=one=false;
  }else recovering=false;
  if(g.supply||g.rising||!canShow||g.percent>10||g.lowCount<3||
     (g.percent<=5&&g.criticalCount<3))return false;
  if(g.percent==1&&g.oneCount<3)return false;
  if(due(g.percent)){
   if(g.percent==1)one=true;
   level=uint8_t(g.percent);ten=true;if(g.percent<=5)five=true;

   desk=screenOff&&level!=1;
   shown=now;visible=true;return true;
  }
  return false;
 }
};

struct RestCheck {
 uint32_t since=0;
 uint8_t band=0;
 bool requested=false,checking=false,first=false,high=false,recharged=false;

 uint16_t lastRest=0;
 uint32_t highSince=0;
 uint16_t plugBaseline=0,previousRest=0;
 bool probe(uint32_t t,int raw,Warnings& w,Gauge& g,bool watchCable=false){

  int prior=g.sleepPrior?int(g.sleepPrior):g.voltage;
  if(!g.supply){
   if(lastRest)prior=lastRest;
   else if(!g.credible)prior=std::max(prior,g.baseline);

   if(!lastRest&&g.rising&&prior>=g.riseFrom+44)prior=g.riseFrom;
   if(lastRest&&previousRest){

    if(prior<=previousRest-40 ||
       (prior>previousRest && prior<previousRest+55 && raw>prior && raw>=previousRest+Gauge::StrongStep))
     prior=previousRest;
   }
  }

  if(!g.sleepPrior&&critical::valid(raw))
   g.restStart=uint16_t((lastRest||(watchCable&&raw>=prior+55))?prior:raw);
  if(g.supply&&!g.host&&critical::valid(raw))g.trend.observe(t,raw,true);
  previousRest=lastRest;
  lastRest=critical::valid(raw)?uint16_t(raw):0;
  g.restingSample(raw);
  plugBaseline=0;
  if(watchCable&&g.samples&&critical::valid(raw)&&critical::valid(prior)&&
     raw>critical::Empty&&(g.supply?raw<=prior-55:raw>=prior+55)){
   if(!g.supply)plugBaseline=uint16_t(prior);
   requested=true;return true;
  }

  if(critical::valid(raw)&&raw>=3660){
   if(!high){high=true;highSince=t;}
   if(uint32_t(t-highSince)>=60000){
    w.ten=w.five=w.one=false;band=0;
    recharged=true;
    if(g.supply)g.peak=std::max(g.peak,3660);
   }
  }else high=false;
  if(raw<=critical::Empty||!critical::valid(raw))return false;
  const int pct=estimate(raw);
  if(!w.due(pct))return false;
  if(recharged&&raw<=critical::Resume){

   if(g.percent>=0&&g.percent<=10)g={};
   recharged=false;
  }
  const uint8_t tier=pct<=1?1:pct<=5?5:10;

  if(band&&tier>=band){
   if(uint32_t(t-since)<90000)return false;
   if(g.supply&&raw>=g.peak-32&&uint32_t(t-since)<600000)return false;
  }
  since=t;band=tier;requested=true;return true;
 }
 void corroborate(uint32_t t,int raw,Gauge& g){
  const int from=plugBaseline;

  if(!from||!checking||!critical::valid(raw)||g.host||g.supply||
     std::min(raw,g.voltage)<from+44)return;

  if(!g.rising||g.riseFrom<from){
   g.rising=true;g.minGain=40;g.riseAt=t;g.riseFrom=from;g.risePeak=0;
  }
 }
 bool resume(bool quiet,uint32_t now){
  const bool take=requested&&quiet;
  requested=false;
  if(take){since=now;checking=first=true;}
  return take;
 }
 void finish(bool blank,bool showing,uint32_t t){
  if(!blank||showing||uint32_t(t-since)>=5200)checking=false;
  if(!checking)plugBaseline=0;
  if(!blank||showing){band=0;high=recharged=false;lastRest=previousRest=0;}
 }
};
}
