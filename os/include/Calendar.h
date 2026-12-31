#pragma once
#include <stdint.h>
#include <time.h>
#include <string.h>

namespace calendar {
inline bool leap(int y){return !(y%4) && (y%100 || !(y%400));}
inline int monthDays(int y,int m){
    static constexpr int n[]={31,28,31,30,31,30,31,31,30,31,30,31};
    return m>=1 && m<=12 ? n[m-1]+(m==2 && leap(y)) : 0;
}
inline int decimal(const char* s,int count){
    int v=0;
    while(count--){if(*s<'0'||*s>'9')return -1;v=v*10+*s++-'0';}
    return v;
}
inline bool parse(const char *s,time_t prior,bool trusted,int offset,time_t &result){
    const size_t n=strlen(s);
    int y,m,d,h,mins;
    if(n==12){
        y=decimal(s,4);m=decimal(s+4,2);d=decimal(s+6,2);
        h=decimal(s+8,2);mins=decimal(s+10,2);
    }else if(trusted && (n==4 || (n==5&&s[2]==':'))){
        const time_t local=prior+60*offset;
        tm t{};if(!gmtime_r(&local,&t))return false;
        y=t.tm_year+1900;m=t.tm_mon+1;d=t.tm_mday;
        h=decimal(s,2);mins=decimal(s+n-2,2);
    }else return false;
    if(y<2022||y>2037||m<1||m>12||d<1||d>monthDays(y,m)||
       h<0||h>=24||mins<0||mins>=60||offset< -720||offset>840)return false;
    int days=d-1;
    for(int j=1970;j<y;j++)days+=365+leap(j);
    for(int j=1;j<m;j++)days+=monthDays(y,j);
    const int64_t utc=(int64_t(days)*1440+h*60+mins-offset)*60;
    if(utc<1640995200LL||utc>=2145916800LL)return false;
    result=time_t(utc);
    return true;
}
}
