#pragma once
#include "Calendar.h"
#include <algorithm>
#include <cstdio>
#include <cstddef>
#include <cstring>

namespace diary {
constexpr int Capacity=96, First=18993, Last=24836;
constexpr int End=(Last+1)*1440;
enum Repeat:uint8_t { Once, Daily, Alternate, Weekly, Monthly, Yearly, Custom };
struct Date {int y,m,d;};
inline int ordinal(int y,int m,int d){
 int n=First+d-1;
 for(int i=2022;i<y;i++)n+=365+calendar::leap(i);
 for(int i=1;i<m;i++)n+=calendar::monthDays(y,i);
 return n;
}
inline Date date(int day){
 int y=2022,m=1,t=day-First;
 while(t>=365+calendar::leap(y)){t-=365+calendar::leap(y);++y;}
 while(m<12&&t>=calendar::monthDays(y,m)){t-=calendar::monthDays(y,m);++m;}
 return {y,m,t+1};
}
inline int shift(int day,int months){
 Date d=date(day);
 int ix=(d.y-2022)*12+d.m-1+months;
 if(ix<0||ix>=192)return day;
 int y=2022+ix/12,m=1+ix%12;
 return ordinal(y,m,std::min(d.d,calendar::monthDays(y,m)));
}
struct Item {
 char name[56]{};
 int32_t last=0, snooze=0;
 uint16_t day=0, minute=540;
 uint8_t repeat=Once, period=3, tone=1, plays=1;
 uint8_t event=0, lead=0, reserved[2]{};
 uint32_t sum=0;
 uint32_t check()const{
  uint32_t h=0x46310461;auto p=reinterpret_cast<const uint8_t*>(this);
  for(unsigned i=0;i<offsetof(Item,sum);i++)h=(h^p[i])*16777619u;
  return h;
 }
 bool valid()const{
  if(sum!=check()||name[55]||!name[0]||day<First||day>Last||minute>=1440||repeat>Custom||
     !period||period>99||tone>4||!plays||plays>5||event>1||lead>5||last<0||last>=End||snooze<0||snooze>End+5)return false;
  for(char ch:name)if(ch&&(ch<32||ch>126))return false;
  return true;
 }
 int advance()const{
  constexpr int times[]={0,0,5,15,30,60};
  return event?times[lead]:0;
 }
 int step()const{return repeat==Weekly?7:repeat==Alternate?2:repeat==Custom?period:1;}

 int at(int target)const{
  if(target<=day)return day;
  if(target>Last||!repeat)return Last+1;
  if(repeat==Monthly||repeat==Yearly){
   auto a=date(day),b=date(target);
   int delta=(b.y-a.y)*12+(repeat==Monthly?b.m-a.m:0);
   int result=shift(day,delta);
   if(result>=target)return result;
   result=shift(day,delta+(repeat==Yearly?12:1));
   return result>=target?result:Last+1;
  }
  return std::min(Last+1,day+((target-day+step()-1)/step())*step());
 }
 bool occurs(int target)const{return at(target)==target&&target<=Last;}
 int next(int from)const{
  if(event&&!lead)return End;
  if(snooze)return snooze;
  int delta=minute-advance();
  int floor=std::max(from,int(last)+1);
  int d=at((floor-delta+1439)/1440);
  return d>Last?End:d*1440+delta;
 }
};
static_assert(sizeof(Item)==80,"New key version required");
}
