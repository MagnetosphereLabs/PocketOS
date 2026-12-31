#pragma once
#include <stdint.h>
#include <stddef.h>
#include <cstring>
#include <strings.h>
namespace filepolicy {
inline bool fits(uint64_t total,uint64_t free,uint64_t bytes,uint32_t cluster){
 if(!cluster||!total||free>total||bytes>free)return false;

 uint64_t alloc=(bytes+cluster-1)/cluster*cluster;
 return alloc<=free && free-alloc>=(total+9)/10;
}
inline bool note(const char* name){
 size_t n=strlen(name);
 return n>=10 && n<=30 && name[4]=='-' && strspn(name,"0123456789")==4 &&
    strspn(name+5,"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_")==n-9 &&
    !strcasecmp(name+n-4,".txt");
}
inline bool app(const char* name){
 size_t n=strlen(name);
 return n>=5 && n<=64 && !strcasecmp(name+n-4,".pvm") &&
     strspn(name,"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 _-")==n-4;
}
inline bool score(const char* name){
 return !strcasecmp(name,"ScoreA.dat")||!strcasecmp(name,"ScoreB.dat")||!strcasecmp(name,"ScoreC.dat");
}
inline bool goodText(const uint8_t* bytes,size_t n){
 while(n--){unsigned c=*bytes++;if(c!='\n' && (c<32||c>126))return false;}
 return true;
}
}
