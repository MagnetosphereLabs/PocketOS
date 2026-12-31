#pragma once

#include <cstring>
#include <initializer_list>
#include <cstdint>
namespace quick90 {
enum Kind:uint8_t {None,Countdown,Watch,Alarm,Remind,List,Call,Chat,Volume,Light,Remote,Lab,Sky,Memo,Math,Graph,Invalid};
struct Command {
 Kind kind=None;
 int value=0;
 int8_t option=0;
 uint8_t days=0;
 char text[67]{};
 const char* label=nullptr;
};
inline bool digit(char c){return c>='0'&&c<='9';}
inline bool eq(const char* a,const char* b){return !strcmp(a,b);}
inline bool starts(const char* a,const char* b){return !strncmp(a,b,strlen(b));}
inline void skip(const char*& s){while(*s==' ')++s;}
inline int number(const char*& s){
 if(!digit(*s))return -1;
 int n=0;
 while(digit(*s)){if(n>=100000)return -1;n=n*10+*s++-'0';}
 return n;
}
inline int duration(const char* s){
 int result=0;
 do {
  skip(s);
  int n=number(s);
  if(n<0||n>604800)return -1;
  if(*s=='-'||*s==' ')++s;
  if(!*s&&n<=10080&&!result)return n*60;
  auto unit=[&](const char* name){if(!starts(s,name))return false;s+=strlen(name);return true;};
  int scale=unit("hours")||unit("hour")||unit("hrs")||unit("hr")||unit("h")?3600:
   unit("minutes")||unit("minute")||unit("mins")||unit("min")||unit("m")?60:
   unit("seconds")||unit("second")||unit("secs")||unit("sec")||unit("s")?1:0;
  if(!scale||n>(604800-result)/scale)return -1;
  result+=n*scale;
  skip(s);if(starts(s,"and ")&&s[4])s+=4;
 }while(*s);
 return result;
}
inline bool clock(const char* s,Command& out){
 if(starts(s,"tomorrow ")){s+=9;out.option=1;}
 if(starts(s,"at "))s+=3;
 int h=number(s),m=0;
 if(h<0||h>=24)return false;
 if(*s==':'){
  const char* first=++s;
  m=number(s);if(s-first!=2||m<0||m>=60)return false;
 }
 skip(s);
 if(starts(s,"am")||starts(s,"pm")||starts(s,"a.m.")||starts(s,"p.m.")){
  if(!h||h>12)return false;
  h=h%12+(*s=='p'?12:0);s+=s[1]=='.'?4:2;skip(s);
 }
 if(*s){
  if(out.option)return false;
  if(eq(s,"tomorrow"))out.option=1;
  else if(eq(s,"weekdays"))out.days=31;
  else if(eq(s,"weekends"))out.days=96;
  else if(eq(s,"daily")||eq(s,"every day"))out.days=127;
  else return false;
 }
 out.value=h*60+m;return true;
}
inline Command parse(const char* input){
 Command out;
 char key[67],orig[67];int n=0;
 for(;*input;input++){
  char c=*input;
  if(c==' '&&(!n||key[n-1]==' '))continue;
  if(n==66)return out;
  orig[n]=c;key[n++]=c>='A'&&c<='Z'?c+32:c;
 }
 if(n&&key[n-1]==' ')--n;
 key[n]=orig[n]=0;
 if(!n)return out;
 auto finish=[&](Kind k,const char* label){out.kind=k;out.label=label;return out;};
 auto name=[&](const char* p,int count=-1){
  auto src=orig+(p-key);if(count<0)count=strlen(src);
  memcpy(out.text,src,count);out.text[count]=0;
 };
 struct Alias {const char* word;Kind k;int value;const char* label;int opt=0;};
 static constexpr Alias map[]={
  {"ir",Remote,2,"Infrared"},{"ir remote",Remote,2,"Infrared"},{"universal remote",Remote,2,"Infrared"},
  {"infrared",Remote,2,"Infrared"},{"infrared remote",Remote,2,"Infrared"},
  {"presentation",Remote,1,"Presentation"},{"presentation mode",Remote,1,"Presentation"},{"slides",Remote,1,"Presentation"},
  {"keyboard",Remote,0,"Keyboard"},{"bluetooth keyboard",Remote,0,"Bluetooth keyboard",1},
  {"usb keyboard",Remote,0,"USB keyboard",2},{"mouse",Remote,3,"Mouse"},
  {"stopwatch",Watch,0,"Stopwatch"},{"start stopwatch",Watch,0,"Start stopwatch",1},
  {"timer",Countdown,0,"Timer"},{"alarms",Alarm,-1,"Alarms"},{"alarm",Alarm,-1,"Alarms"},
  {"checklist",List,0,"New checklist"},{"voice memo",Memo,0,"Voice Memos"},{"recorder",Memo,0,"Voice Memos"},
  {"spectrum",Lab,0,"Spectrum"},{"waveform",Lab,1,"Waveform"},{"spectrogram",Lab,2,"Spectrogram"},
  {"frequency",Lab,3,"Frequency"},{"sound level",Lab,4,"Sound level"},{"tone",Lab,5,"Tone"},
  {"tone generator",Lab,5,"Tone generator"},{"sweep",Lab,6,"Sweep"},{"noise",Lab,7,"Noise"},
  {"moon",Sky,0,"Moon phase",2},{"moon phase",Sky,0,"Moon phase",2},
  {"moon tomorrow",Sky,1,"Moon tomorrow",2},{"moon phases",Sky,0,"Moon phase",2},
  {"sunrise",Sky,0,"Sunrise"},{"sunset",Sky,0,"Sunset",1},{"sunrise today",Sky,0,"Sunrise"},
  {"sunset today",Sky,0,"Sunset",1},{"sunrise tomorrow",Sky,1,"Tomorrow's sunrise"},
  {"sunset tomorrow",Sky,1,"Tomorrow's sunset",1},{"tomorrow sunset",Sky,1,"Tomorrow's sunset",1},
  {"tomorrow sunrise",Sky,1,"Tomorrow's sunrise"}
 };
 for(auto& a:map)if(eq(key,a.word)){out.value=a.value;out.option=a.opt;return finish(a.k,a.label);}
 const char* s=key;
 if(starts(s,"set "))s+=4;
 if(starts(s,"volume ")||starts(s,"brightness ")){
  bool light=*s=='b';s+=light?11:7;
  if(starts(s,"to "))s+=3;
  out.value=number(s);if(*s=='%')++s;
  if(*s||out.value<int(light)||out.value>100)return finish(Invalid,light?"Use 1 to 100":"Use 0 to 100");
  return finish(light?Light:Volume,light?"Set brightness":"Set volume");
 }
 if(starts(s,"a timer "))s+=2;
 if(starts(s,"timer ")||(n>6&&eq(key+n-6," timer"))){
  if(starts(s,"timer ")){s+=6;if(starts(s,"for "))s+=4;}
  else {key[n-6]=0;if(starts(s,"a "))s+=2;}
  out.value=duration(s);
  if(out.value<=0||out.value>5999)return finish(Invalid,out.value>5999?"Maximum is 99:59":"Try 15 min timer");
  return finish(Countdown,"Start timer");
 }
 if(starts(s,"wake me up ")||starts(s,"wake me ")||starts(s,"alarm ")||starts(s,"an alarm ")){
  s+=starts(s,"wake me up ")?11:starts(s,"wake me ")?8:starts(s,"an alarm ")?9:6;
  if(starts(s,"for "))s+=4;
  if(!clock(s,out))return finish(Invalid,"Try alarm 7:30 am");
  return finish(Alarm,"Review alarm");
 }
 if(starts(key,"remind me to ")){
  const char* title=key+13;const char* split=nullptr;bool relative=false;
  for(auto p=title;*p;p++)if(starts(p," at ")||starts(p," in ")){split=p;relative=p[1]=='i';}
  if(!split||split==title)return finish(Invalid,"Add a time");
  if(relative){
   out.value=duration(split+4);out.option=2;
   if(out.value<=0||out.value%60)return finish(Invalid,"Use whole minutes");
  }else if(!clock(split+4,out)||out.days)return finish(Invalid,"Try at 6 pm");
  int size=split-title;
  if(!relative&&size>9&&!strncmp(split-9," tomorrow",9)){size-=9;out.option=1;}
  if(size>55)return finish(Invalid,"Shorten the title");
  name(title,size);return finish(Remind,"Review reminder");
 }
 if(starts(key,"checklist ")){name(key+10);return finish(List,"New checklist");}
 if(starts(key,"call ")){name(key+5);return finish(Call,"Review call");}
 if(starts(key,"message ")){name(key+8);return finish(Chat,"Open conversation");}
 if(starts(key,"graph ")||starts(key,"plot ")){name(key+(key[0]=='g'?6:5));return finish(Graph,"Graph");}
 for(const char* lead:{"calculate ","calc ","convert ","solve "})if(starts(key,lead)){
  name(key+strlen(lead));return finish(Math,"Calculate");
 }
 if((strpbrk(key,"0123456789")&&(strpbrk(key,"+-*/^%=!()")||strstr(key," to ")||strstr(key," in ")||
      strstr(key," plus ")||strstr(key," minus ")||strstr(key," of ")||starts(key,"increase ")||starts(key,"decrease ")))||
     (strchr(key,'(')&&strchr(key,')'))||strchr(key,'=')){
  name(key);return finish(Math,"Calculate");
 }
 return out;
}
}
