#pragma once
#include <stdint.h>
#include <cstdio>
#include <cstring>
#include <cmath>
#include <cstdarg>
namespace calc86 {

struct Env { double ans=0; bool degrees=false, complexMode=false; };
template<size_t N> inline void copy(char (&dst)[N],const char* s) { size_t n=strnlen(s,N-1);memmove(dst,s,n);dst[n]=0; }
struct Step {char title[31],expr[100],why[88];};
struct Answer {
 char title[32]{},value[160]{},detail[118]{},decimal[96]{},plot[160]{};
 char units[6][48]{};
 Step steps[6]{};
 double number=NAN;
 uint8_t count=0,nunits=0;
 bool error=false,approx=false;
 void set(const char* v,const char* t="Answer",const char* d=""){copy(value,v);copy(title,t);copy(detail,d);}
 void step(const char* t,const char* e,const char* w=""){if(count>=6)return;auto& s=steps[count++];copy(s.title,t);copy(s.expr,e);copy(s.why,w);}
 void unit(const char* v){if(nunits<6)copy(units[nunits++],v);}
 bool fail(const char* v,const char* d=""){error=true;set(v,"Check input",d);return true;}
};
double eval(const char* expr,const Env& env,double x=0,double y=0,double z=0);
bool advanced(const char*, Answer&,const Env&);
bool everyday(const char*, Answer&,const Env&);
bool solver(const char*, Answer&,const Env&);
}
namespace calc86 { bool aborted();void cancelWork(bool); }
