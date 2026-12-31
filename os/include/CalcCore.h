#pragma once
#include "CalcMath.h"
#include <new>
namespace calc86 {
struct Program {
 double constants[26]; uint8_t code[128]; uint8_t length=0,nval=0,vars=0; bool degrees=false;
 bool compile(const char*,const Env&);
 bool quadraticXY(double (&coeff)[6]) const;
 double run(double x=0,double y=0,double z=0) const;
};
struct Def { char id[12]{},arg=0,rhs[82]{}; };
struct Book {Env env; Def lines[8];};
bool quick(const char*,Answer&,Book&);
void compute(const char*,Answer&,Book&);
bool graphInput(const char*,Answer&,const Env&);
void numeric(Answer&, double,const char* title="Result",bool fractions=true);
void simplifyNumber(char* buf,size_t n,double x);
}
namespace calc86 {bool grouping(const char*,char (&a)[160],char (&b)[160]);}
namespace calc86 {bool variables(const char*,char (&vars)[3]);}
