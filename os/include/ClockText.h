#pragma once
#include <cstdio>
#include <ctime>
#include <cstddef>

namespace clocktext {
inline const char* month(unsigned oneBased){
 static constexpr char names[][4]={"Jan","Feb","Mar","Apr","May","Jun","Jul","Aug","Sep","Oct","Nov","Dec"};
 return oneBased>=1&&oneBased<=12?names[oneBased-1]:"???";
}

inline void timeLabel(char* out,unsigned hour,unsigned minute,bool h24,bool pad=false){
 unsigned h=h24?hour:(hour+11)%12+1;
 if(h24||pad||h>=10)*out++=char('0'+h/10);
 *out++=char('0'+h%10);*out++=':';
 *out++=char('0'+minute/10);*out++=char('0'+minute%10);
 if(!h24){*out++=' ';*out++=hour<12?'A':'P';*out++='M';}
 *out=0;
}
inline void dateLabel(char* dst,size_t cap,const struct tm& t,bool dayFirst){
 const auto* m=month(t.tm_mon+1);
 if(dayFirst)std::snprintf(dst,cap,"%02d %s %04d",t.tm_mday,m,1900+t.tm_year);
 else std::snprintf(dst,cap,"%s %02d, %04d",m,t.tm_mday,1900+t.tm_year);
}
}
