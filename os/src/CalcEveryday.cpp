#include "CalcCore.h"
#include <initializer_list>
#include <cctype>
#include <cstdlib>
#include <strings.h>

namespace calc86 {
namespace {
constexpr double piVal = 3.14159265358979323846;

template<size_t N, class... T> void fmt(char (&s)[N],const char *pattern,T... args) {
    snprintf(s,N,pattern,args...);
}
bool letter(char c){ return isalpha((unsigned char)c)!=0; }
bool digit(char c){ return isdigit((unsigned char)c)!=0; }
bool eq(const char *a,const char *b){return !strcasecmp(a,b);}
template<class T> T *skip(T *s){ while(*s==' ') ++s; return s; }
char *trim(char *s) {
    s=skip(s);
    size_t n=strlen(s);
    while(n&&s[n-1]==' ') s[--n]=0;
    return s;
}

bool take(const char *&s,const char *word) {
    const char *p=skip(s);
    size_t n=strlen(word);
    if(strncasecmp(p,word,n)||(letter(word[n-1])&&letter(p[n]))) return false;
    s=skip(p+n);
    return true;
}
char *cutWord(char *s,const char *word) {
    for(char *p=s;*p;++p) {
        if(p!=s&&letter(*word)&&letter(p[-1])) continue;
        const char *rest=p;
        if(take(rest,word)&&*rest) { *p=0; trim(s); return const_cast<char *>(rest); }
    }
    return nullptr;
}
bool readNum(const char *&s,double &v) {
    const char *p=skip(s);
    if(*p=='$') p=skip(p+1);
    char *end;
    double d=strtod(p,&end);
    if(p==end||!std::isfinite(d)) return false;
    s=skip(end); v=d;
    return true;
}
bool rounded(double v,int figures=10) {
    char text[40]; fmt(text,"%.*g",figures,v);
    return fabs(v-strtod(text,nullptr))>fabs(v)*1e-13;
}
bool fraction(double n,char *out,size_t len,int maxDen=500) {
    if(fabs(n)>1e8||!std::isfinite(n)) return false;
    for(int d=1;d<=maxDen;d++) {
        double k=round(n*d);
        if((k!=0||n==0)&&fabs(k-n*d)<=fabs(k)*8e-15) {
            if(d==1) snprintf(out,len,"%.0f",k);
            else snprintf(out,len,"%.0f/%d",k,d);
            return true;
        }
    }
    return false;
}

int split(char *s,char **items,int cap) {
    int count=0,depth=0;
    char *start=s;
    for(char *p=s;;p++) {
        if(*p=='('||*p=='[') depth++;
        if(*p==')'||*p==']') depth--;
        if(depth<0) return -1;
        if((*p==','&&!depth)||!*p) {
            if(count==cap||depth) return -1;
            bool end=!*p;
            *p=0; items[count++]=trim(start);
            if(!items[count-1][0]) return -1;
            if(end) return count;
            start=p+1;
        }
    }
}
char *inside(char *s,const char *name,char left='(',char right=')') {
    const char *p=s;
    if(*name&&!take(p,name)) return nullptr;
    if(*p!=left) return nullptr;
    char *end=s+strlen(s)-1;
    if(*end!=right) return nullptr;
    *end=0;
    return trim(const_cast<char *>(p+1));
}

#include "CalcEverydayMoney.inc"
#include "CalcEverydayUnits.inc"
#include "CalcEverydayGeometry.inc"
}

bool everyday(const char *input,Answer& out,const Env& env) {

    char text[192];
    if(!input||strnlen(input,sizeof text)>=sizeof text) return false;
    size_t k=0; bool hasLetters=false;
    for(;*input;++input) {
        if(isspace((unsigned char)*input)) {
            if(k&&text[k-1]!=' ') text[k++]=' ';
        } else {
            hasLetters|=letter(*input);
            text[k++]=*input;
        }
    }
    if(k&&text[k-1]==' ') --k;
    if(k&&text[k-1]=='?') --k;
    text[k]=0;
    trim(text);
    if((hasLetters||strchr(text,'%'))&&money(text,out,env)) return true;
    if(!hasLetters) return false;
    if(geometry(text,out,env)) return true;
    return quantity(text,out,env);
}
}
