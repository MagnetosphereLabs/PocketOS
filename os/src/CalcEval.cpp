#include <new>

#include "CalcCore.h"
#include <cstdlib>
#include <cctype>
#include <algorithm>
#include <strings.h>
namespace calc86 {
namespace {
constexpr double pi=3.14159265358979323846;
enum Op:uint8_t {X,Y,Z,Add,Sub,Mul,Div,Pow,Neg,Fac,Pct,Lt,Gt,Le,Ge,Eq,Ne,Deg,Rad,
 Sin,Cos,Tan,Asin,Acos,Atan,Sqrt,Cbrt,Abs,Ln,Log10,Exp,Floor,Ceil,Round,Sinh,Cosh,Tanh,Gamma,Erf,Log1p,Log2,
 Sign,Sec,Csc,Cot,Asinh,Acosh,Atanh,Expm1,Erfc,Trunc,Atan2,Hypot,Mod,Log,RoundN,Min,Max,If,Const=128};
const char*const names[]={"sin","cos","tan","asin","acos","atan","sqrt","cbrt","abs","ln","log10","exp","floor","ceil","round","sinh","cosh","tanh","gamma","erf","log1p","log2","sign","sec","csc","cot","asinh","acosh","atanh","expm1","erfc","trunc","atan2","hypot","mod","log","roundn","min","max","if"};
struct Parser{
 Program& p;const Env& env;const char* s;
 int stack=0;
 void space(){while(*s==' '||*s=='\t')++s;}
 bool code(int c,int arity=0){
  if(p.length>=sizeof p.code||stack<arity||stack+1-arity>24)return false;
  p.code[p.length++]=c;stack+=1-arity;return true;
 }
 bool num(double d){
  if(!std::isfinite(d)||p.nval>=26)return false;
  p.constants[p.nval]=d; return code(Const+p.nval++);
 }
 bool expr(int min,int depth,bool bars=false){
  if(depth>18)return false;
  space();char c=*s;
  if(c=='-'||c=='+'){
   ++s;if(!expr(4,depth+1,bars)||(c=='-'&&!code(Neg,1)))return false;
  }else if(c=='('||c=='|'){
   ++s;if(!expr(0,depth+1,c=='|')||*s!=(c=='('?')':'|'))return false;
   ++s;if(c=='|'&&!code(Abs,1))return false;
  }else if(isdigit(c)||c=='.'){
   char* end;double v=strtod(s,&end);if(end==s||!num(v))return false;s=end;
  }else if(isalpha(c)){
   const char* start=s;while(isalnum(*s)||*s=='_')++s;
   int n=s-start;space();
   auto is=[&](const char* k){return int(strlen(k))==n&&!strncasecmp(start,k,n);};
   if(is("pi")){if(!num(pi))return false;}
   else if(is("e")){if(!num(2.718281828459045))return false;}
   else if(is("ans")){if(!num(env.ans))return false;}
   else if(n==1&&strchr("xyztkn",tolower(c))){
    auto op=tolower(c)=='y'?Y:tolower(c)=='z'?Z:X;
    p.vars|=1<<op;if(!code(op))return false;
   }else{
    if(*s++!='(')return false;
    int op=0;
    for(unsigned i=0;i<sizeof names/sizeof *names;i++)if(is(names[i])){op=Sin+i;break;}
    if(!op||!expr(0,depth+1))return false;
    int args=1;
    while(*s==','&&args<3){++args;++s;if(!expr(0,depth+1))return false;}
    if(*s!=')')return false;
    ++s;
    if(op==Round&&args==2)op=RoundN;
    if(op==Log&&args==1)op=Log10;
    if(args!=(op==If?3:op>=Atan2?2:1)||!code(op,args))return false;
   }
  }else return false;
  for(;;){
   space();c=*s;
   if(c=='%'||(c=='!'&&s[1]!='=')){++s;if(!code(c=='%'?Pct:Fac,1))return false;continue;}
   if(!strncasecmp(s,"deg",3)||!strncasecmp(s,"rad",3)){
    if(!code(tolower(*s)=='d'?Deg:Rad,1))return false;s+=3;continue;
   }
   int prec=0,op=0,len=1;
   if(c=='^')prec=5,op=Pow;
   else if(c=='*'||c=='/')prec=3,op=c=='*'?Mul:Div;
   else if(c=='+'||c=='-')prec=2,op=c=='+'?Add:Sub;
   else if(c=='<'||c=='>'||c=='='||c=='!'){
    prec=1;len=s[1]=='='?2:1;op=c=='='?Eq:c=='!'?Ne:c=='<'?(len==2?Le:Lt):(len==2?Ge:Gt);
   }else if(c=='('||isalpha(c)||(c=='|'&&!bars))prec=3,op=Mul,len=0;
   else return true;
   if(prec<min)return true;
   s+=len;if(!expr(prec+(op!=Pow),depth+1,bars)||!code(op,2))return false;
  }
 }
};
}
bool Program::compile(const char* src,const Env& env){
 length=nval=vars=0;degrees=env.degrees;
 Parser t{*this,env,src};
 if(!t.expr(0,0)||*t.s||t.stack!=1){length=0;return false;}
 return true;
}

bool Program::quadraticXY(double (&coeff)[6])const{
 struct Poly{
  double v[6];
  int degree()const{return v[3]||v[4]||v[5]?2:v[1]||v[2]?1:0;}
 };
 Poly stack[10];int k=0;
 for(int i=0;i<length;i++){
  int op=code[i];
  if(op==X||op==Y||op>=Const){
   if(k==10)return false;
   auto& p=stack[k++];p=Poly{};
   if(op>=Const)p.v[0]=constants[op-Const];else p.v[op==X?1:2]=1;
  }else if(op==Neg){
   for(double& f:stack[k-1].v)f=-f;
  }else{
   if(op<Add||op>Pow||k<2)return false;
   auto& b=stack[--k];auto& a=stack[k-1];
   if(op==Add||op==Sub){
    for(int j=0;j<6;j++)a.v[j]+=op==Add?b.v[j]:-b.v[j];
   }else if(op==Div){
    if(b.degree()||!b.v[0])return false;
    for(double& f:a.v)f/=b.v[0];
   }else{
    if(op==Pow){if(b.degree()||b.v[0]!=2)return false;b=a;}
    if(a.degree()+b.degree()>2)return false;
    double *u=a.v,*v=b.v;
    u[5]=u[5]*v[0]+u[2]*v[2]+u[0]*v[5];
    u[4]=u[4]*v[0]+u[2]*v[1]+u[1]*v[2]+u[0]*v[4];
    u[3]=u[3]*v[0]+u[1]*v[1]+u[0]*v[3];
    u[2]=u[2]*v[0]+u[0]*v[2];
    u[1]=u[1]*v[0]+u[0]*v[1];
    u[0]*=v[0];
   }
  }
 }
 if(k!=1)return false;
 for(int j=0;j<6;j++)if(!std::isfinite(coeff[j]=stack[0].v[j]))return false;
 return true;
}
double Program::run(double x,double y,double z)const{
 double v[24];int k=0;
 const double factor=degrees?pi/180:1;
 for(int i=0;i<length;i++){
  const uint8_t op=code[i];
  if(op>=Const){v[k++]=constants[op-Const];continue;}
  if(op<=Z){v[k++]=op==X?x:op==Y?y:z;continue;}
  if(op==If){k-=2;v[k-1]=v[k-1]?v[k]:v[k+1];continue;}
  double b=0;
  if((op>=Add&&op<=Pow)||(op>=Lt&&op<=Ne)||op>=Atan2)b=v[--k];
  double& a=v[k-1];
  if(op==Sin||op==Cos||op==Tan||op==Sec||op==Csc||op==Cot){

   const double unit=degrees?90.:pi*.5;
   double quarter=a/unit;
   if(fabs(quarter)<1e9&&quarter==trunc(quarter)&&a==quarter*unit){
    int q=(int(quarter)%4+4)%4;
    int si=(q==1)-(q==3),co=(q==0)-(q==2);
    a=op==Sin?si:op==Cos?co:op==Tan?(co?0:NAN):op==Sec?(co?co:NAN):
      op==Csc?(si?si:NAN):(si?0:NAN);
    continue;
   }
  }
  switch(op){
   case Add:a+=b;break;case Sub:a-=b;break;case Mul:a*=b;break;case Div:a=b?a/b:NAN;break;
   case Pow:a=b==2?a*a:b==3?a*a*a:pow(a,b);break;
   case Neg:a=-a;break;case Fac:if(a<0||a>170||floor(a)!=a)a=NAN;else{int m=int(a);a=1;for(int j=2;j<=m;j++)a*=j;}break;
   case Pct:a*=.01;break;
   case Lt:a=a<b;break;case Gt:a=a>b;break;case Le:a=a<=b;break;case Ge:a=a>=b;break;case Eq:a=a==b;break;case Ne:a=a!=b;break;
   case Deg:a*=pi/(180*factor);break;case Rad:a/=factor;break;
   case Sin:a=sin(a*factor);break;case Cos:a=cos(a*factor);break;case Tan:a=fabs(cos(a*factor))<1e-14?NAN:tan(a*factor);break;
   case Asin:a=asin(a)/factor;break;case Acos:a=acos(a)/factor;break;case Atan:a=atan(a)/factor;break;
   case Sqrt:a=sqrt(a);break;case Cbrt:a=cbrt(a);break;case Abs:a=fabs(a);break;
   case Ln:a=log(a);break;case Log10:a=log10(a);break;case Exp:a=exp(a);break;
   case Floor:a=floor(a);break;case Ceil:a=ceil(a);break;case Round:a=round(a);break;
   case Sinh:a=sinh(a);break;case Cosh:a=cosh(a);break;case Tanh:a=tanh(a);break;
   case Gamma:a=tgamma(a);break;case Erf:a=erf(a);break;case Log1p:a=log1p(a);break;case Log2:a=log2(a);break;
   case Sign:a=(a>0)-(a<0);break;case Sec:a=1/cos(a*factor);break;case Csc:a=1/sin(a*factor);break;case Cot:a=1/tan(a*factor);break;
   case Asinh:a=asinh(a);break;case Acosh:a=acosh(a);break;case Atanh:a=atanh(a);break;case Expm1:a=expm1(a);break;
   case Erfc:a=erfc(a);break;case Trunc:a=trunc(a);break;
   case Atan2:a=atan2(a,b)/factor;break;case Hypot:a=hypot(a,b);break;case Mod:a=fmod(a,b);if(a<0)a+=fabs(b);break;
   case Log:a=b>0&&b!=1?log(a)/log(b):NAN;break;
   case RoundN:if(fabs(b)>300||floor(b)!=b)a=NAN;else{double n=pow(10,b);a=round(a*n)/n;}break;
   case Min:a=fmin(a,b);break;case Max:a=fmax(a,b);break;default:return NAN;
  }
 }
 return k==1&&std::isfinite(v[0])?v[0]:NAN;
}
double eval(const char* txt,const Env& env,double x,double y,double z){
 Program p;return p.compile(txt,env)?p.run(x,y,z):NAN;
}
void simplifyNumber(char* buf,size_t n,double x){
 snprintf(buf,n,"%.12g",x==0?0:x);
}
void numeric(Answer& a,double d,const char* title,bool fractions){
 if(!std::isfinite(d)){a.fail("Undefined","Check the domain or denominator.");return;}
 a.number=d;copy(a.title,title);simplifyNumber(a.value,sizeof a.value,d);
 if(!fractions||d==0||fabs(d)>=1e8||fabs(d)<1e-10)return;
 for(int i=1;i<=512;i++){
  double f=d*i;
  if(fabs(f-round(f))<=8e-15*fabs(f)){
   if(i>1){copy(a.decimal,a.value);snprintf(a.value,sizeof a.value,"%.0f/%d",round(f),i);}
   else snprintf(a.value,sizeof a.value,"%.0f",round(f));
   return;
  }
 }
 a.approx=true;
}
}
namespace calc86 {
namespace {

struct Q{
 int64_t n,d;
 static int64_t gcd(int64_t a,int64_t b){if(a<0)a=-a;while(b){auto r=a%b;a=b;b=r;}return a;}
 bool reduce(){
  if(!d||d==INT64_MIN||n==INT64_MIN)return false;
  if(d<0)d=-d,n=-n;
  auto g=gcd(n,d); n/=g;d/=g;return true;
 }
 bool combine(Q b,int op){
  if(op==Div){std::swap(b.n,b.d);if(!b.reduce())return false;op=Mul;}
  if(op==Mul){
   auto r=gcd(n,b.d),s=gcd(b.n,d);
   return !__builtin_mul_overflow(n/r,b.n/s,&n)&&!__builtin_mul_overflow(d/s,b.d/r,&d)&&reduce();
  }
  auto g=gcd(d,b.d);int64_t lhs,rhs;
  return !__builtin_mul_overflow(n,b.d/g,&lhs)&&!__builtin_mul_overflow(b.n,d/g,&rhs)
   &&!__builtin_add_overflow(lhs,op==Add?rhs: (rhs==INT64_MIN?0:-rhs),&n)&&rhs!=INT64_MIN&&!__builtin_mul_overflow(d,b.d/g,&d)&&reduce();
 }
};
bool rational(const Program& p,const char* s,Answer& out){
 if(strpbrk(s,"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ"))return false;
 Q q[24];int k=0;
 for(int i=0;i<p.length;i++){
  int o=p.code[i];
  if(o>=Const){

   while(*s&&!isdigit(*s)&&*s!='.')++s;
   bool point=false,any=false;int64_t a=0,scale=1;
   while(isdigit(*s)||*s=='.'){
    if(*s=='.'){if(point)return false;point=true;++s;continue;}
    int digit=*s++-'0';any=true;
    if(a>(INT64_MAX-digit)/10||(point&&scale>INT64_MAX/10))return false;
    a=a*10+digit;if(point)scale*=10;
   }
   if(!any)return false;
   q[k]={a,scale};if(!q[k++].reduce())return false;
  }else if(o==Neg)q[k-1].n=-q[k-1].n;
  else if(o==Pct){if(!q[k-1].combine({100,1},Div))return false;}
  else if(o>=Add&&o<=Pow){
   Q b=q[--k];auto& a=q[k-1];
   if(o==Pow){
    if(b.d!=1||b.n< -62||b.n>62)return false;
    Q base=a;a={1,1};for(int j=0;j<std::abs(b.n);j++)if(!a.combine(base,b.n<0?Div:Mul))return false;
   }else if(!a.combine(b,o))return false;
  }else return false;
 }
 if(k!=1)return false;
 auto v=q[0];out.number=double(v.n)/v.d;out.approx=false;out.decimal[0]=0;
 if(v.d==1)snprintf(out.value,sizeof out.value,"%lld",(long long)v.n);
 else{snprintf(out.value,sizeof out.value,"%lld/%lld",(long long)v.n,(long long)v.d);simplifyNumber(out.decimal,sizeof out.decimal,out.number);}
 return true;
}
bool begins(const char* a,const char* b){return !strncasecmp(a,b,strlen(b));}
void strip(char* p){
 char* q=p;while(*q==' ')q++;if(q!=p)memmove(p,q,strlen(q)+1);
 size_t n=strlen(p);while(n&&p[n-1]==' ')p[--n]=0;
}
bool replace(char* s,size_t size,int i,int j,const char* addition){
 int n=strlen(addition);if(strlen(s)+n-(j-i)>=size)return false;
 memmove(s+i+n,s+j,strlen(s+j)+1);memcpy(s+i,addition,n);return true;
}
bool idchar(char c){return isalnum(c)||c=='_';}

bool expand(char (&s)[160],const Book& b,char bound=0){

 bool symbols=false;
 for(auto name:{"solve(","nsolve(","diff(","ndiff(","implicitdiff(","limit(","root(","roots(","integrate(","nintegrate(","minimum(","maximum(","sum(","seq(","prod(","euler(","rk4(","factor(","expand(","collect(","simplify(","substitute(","taylor(","plot(","table(","tangent(","y=","z=","r="}){
  if(begins(s,name)){symbols=true;break;}
 }
 for(int pass=0;pass<32;pass++){
  bool again=false;
  for(int i=0;s[i];){
   if(!isalpha(s[i])){++i;continue;}
   int j=i+1;while(idchar(s[j]))++j;
   if(j-i==1&&s[i]==bound){i=j;continue;}
   const Def* d=nullptr;
   for(auto& t:b.lines)if(int(strlen(t.id))==j-i&&!strncmp(s+i,t.id,j-i)){d=&t;break;}
   if(!d||(symbols&&j-i==1&&!d->arg)){i=j;continue;}
   char rhs[160];snprintf(rhs,sizeof rhs,"(%s)",d->rhs);
   if(d->arg){
    if(s[j]!='('){i=j;continue;}
    int start=++j,level=1;
    while(s[j]&&level){level+=(s[j]=='(')-(s[j]==')');++j;}
    if(level||start>=j-1)return false;
    char arg[164];snprintf(arg,sizeof arg,"(%.*s)",j-1-start,s+start);
    for(int u=1;rhs[u];u++)if(rhs[u]==d->arg&&!isalpha(rhs[u-1])&&!idchar(rhs[u+1])){
     if(!replace(rhs,sizeof rhs,u,u+1,arg))return false;
     u+=strlen(arg)-1;
    }
   }
   if(!replace(s,sizeof s,i,j,rhs))return false;
   again=true;break;
  }
  if(!again)return true;
 }
 return false;
}
bool scalar(const char* s,const Env& env,Answer& out){
 bool mixed=begins(s,"mixed("),eng=begins(s,"eng("),dms=begins(s,"dms(");
 Program p;
 if(!p.compile(s+(mixed?5:eng||dms?3:0),env)||p.vars)return false;
 bool exact=!(mixed||eng||dms)&&rational(p,s,out);
 double d=exact?out.number:p.run();
 if(!std::isfinite(d))return out.fail("Undefined","Check the denominator, range or function domain.");
 if(eng){
  int power=d?int(floor(log10(fabs(d))/3))*3:0;
  out.set("","Engineering");snprintf(out.value,sizeof out.value,"%.10g * 10^%d",d/pow(10,power),power);out.number=d;
 }else if(dms){
  out.set("","Degrees");double a=fabs(d)*(env.degrees?1:180/pi);
  if(a>1e8)return out.fail("Angle too large");
  double t=round(a*3600000)/1000;
  snprintf(out.value,sizeof out.value,"%s%.0f deg %d' %.7g\"",d<0?"-":"",floor(t/3600),int(fmod(t/60,60)),fmod(t,60));out.number=d;
 }else{
  bool angle=env.degrees&&(begins(s,"asin(")||begins(s,"acos(")||begins(s,"atan(")||begins(s,"atan2("));
  if(exact)copy(out.title,"Exact value");
  else numeric(out,d,"Answer",!strstr(s,"round("));
  if(mixed){
   if(char* den=strchr(out.value,'/')){
    long long u=strtoll(out.value,nullptr,10),v=strtoll(den+1,nullptr,10);
    if(v&&llabs(u)>=v)snprintf(out.value,sizeof out.value,"%lld %lld/%lld",u/v,llabs(u%v),v);
   }
   copy(out.title,"Mixed number");
  }
  if(angle)strncat(out.value," deg",sizeof out.value-strlen(out.value)-1);
  if((begins(s,"sin(")||begins(s,"cos(")||begins(s,"tan("))&&out.approx){
   double z=fabs(d);
   struct Angle{double v;const char* r;};
   const Angle reference[]={{sqrt(.5),"sqrt(2)/2"},{sqrt(.75),"sqrt(3)/2"},{sqrt(3.),"sqrt(3)"},{sqrt(1./3),"sqrt(3)/3"},{(sqrt(6.)+sqrt(2.))/4,"(sqrt(6)+sqrt(2))/4"},{(sqrt(6.)-sqrt(2.))/4,"(sqrt(6)-sqrt(2))/4"}};
   for(auto& f:reference)if(fabs(z-f.v)<8e-16){
    copy(out.decimal,out.value);snprintf(out.value,sizeof out.value,"%s%s",d<0?"-":"",f.r);
    out.approx=false;copy(out.title,"Exact value");
    out.step("Use the unit circle",s,"Use the angle and its quadrant to select the sign.");
    out.step("Reduce the radical",out.value,"Keep the exact form until the final rounding.");break;
   }
  }
  if(p.length==2&&p.code[0]>=Const&&p.code[1]==Sqrt&&p.constants[0]>1&&p.constants[0]<1000000&&floor(p.constants[0])==p.constants[0]&&floor(d)!=d){
   int m=int(p.constants[0]),u=int(d);while(u>1&&m%(u*u))u--;
   copy(out.decimal,out.value);snprintf(out.value,sizeof out.value,"%dsqrt(%d)",u,m/(u*u));if(u==1)memmove(out.value,out.value+1,strlen(out.value));
   out.approx=false;out.step("Extract square factors",out.value,"Take each perfect square out of the radical.");
  }
  if((p.code[p.length-1]==Gamma&&fabs(d-sqrt(pi))<1e-15&&(p.length==2||(p.length==4&&p.code[2]==Div&&p.constants[0]*2==p.constants[1])))||
     (p.length==3&&p.code[0]>=Const&&p.code[1]==Neg&&p.code[2]==Exp&&p.constants[0]==1)){
    copy(out.decimal,out.value);copy(out.value,p.code[p.length-1]==Gamma?"sqrt(pi)":"1/e");out.approx=false;
  }
  if(begins(s,"log1p(")){snprintf(out.value,sizeof out.value,"%.14g",d);out.approx=true;}
 }
 if(!out.count){
  out.step("Read the expression",s,"Evaluate parentheses and powers before products and sums.");
  out.step(out.decimal[0]?"Reduce the fraction":"Evaluate",out.value,out.decimal[0]?"Divide both terms by the common factor.":"Use the selected angle and number settings.");
 }
 return true;
}
}
bool grouping(const char* raw,char (&a)[160],char (&b)[160]){
 char s[160];int n=0;for(;*raw;raw++)if(*raw!=' '){if(n>=151)return false;s[n++]=*raw;}
 s[n]=0;if(n<5||s[n-1]!=')')return false;
 char* e=nullptr;strtod(s,&e);if(e==s||*e!='/')return false;
 char* g=nullptr;strtod(e+1,&g);if(g==e+1||*g!='(')return false;
 int depth=1;for(auto p=g+1;*p;p++){depth+=(*p=='(')-(*p==')');if(!depth&&p[1])return false;}
 if(depth)return false;
 snprintf(a,sizeof a,"(%.*s)*%s",int(g-s),s,g);
 snprintf(b,sizeof b,"%.*s/(%s)",int(e-s),s,e+1);
 return true;
}
bool variables(const char* raw,char (&v)[3]){
 if(strncasecmp(raw,"solve(",6)||strchr(raw,',')||!strchr(raw,'=')||raw[strlen(raw)-1]!=')')return false;
 int n=0;v[0]=0;
 for(auto p=raw+6;*p;p++)if(isalpha(*p)&&!isalpha(p[-1])&&!isalpha(p[1])&&*p!='e'&&!strchr(v,*p)){
  if(n>=2)return false;v[n++]=*p;v[n]=0;
 }
 return n==2;
}
bool quick(const char* text,Answer& out,Book& b){

 if(!*text||strlen(text)>75||strpbrk(text,"()[],:=<>^!|")||text[strlen(text)-1]=='/')return false;
 for(auto& name:b.lines)if(*name.id&&strstr(text,name.id))return false;
 int signs=0;
 for(auto p=text;*p;p++)if((*p=='+'||*p=='-')&&++signs>5)return false;
 new (&out) Answer{};
 if(!everyday(text,out,b.env)&&!scalar(text,b.env,out))return false;
 if(!out.error&&std::isfinite(out.number))b.env.ans=out.number;
 if(!out.error&&!out.count)out.step("Evaluate",out.value,out.detail);
 return true;
}
void compute(const char* raw,Answer& out,Book& book){
 new (&out) Answer{};
 char s[160];if(strlen(raw)>=sizeof s){out.fail("Line too long");return;}
 copy(s,raw);strip(s);if(!*s){out.fail("Empty expression");return;}
 char left[160],right[160];
 if(grouping(s,left,right)){
  out.set("Choose grouping","Interpretation");
  snprintf(out.detail,sizeof out.detail,"%.9g or %.9g",eval(left,book.env),eval(right,book.env));return;
 }
 char v[3];
 if(variables(s,v)){out.set("Choose a variable","Solve for");snprintf(out.detail,sizeof out.detail,"%c or %c",v[0],v[1]);return;}
 Def prev;Def* def=nullptr;
 if(auto eq=strstr(s,":=")){
  *eq=0;strip(s);char arg=0;
  if(char* a=strchr(s,'(')){
   if(!isalpha(a[1])||a[2]!=')'||a[3]){out.fail("Use f(x) := ...");return;}
   arg=a[1];*a=0;
  }
  bool ok=isalpha(*s)&&strlen(s)<sizeof prev.id&&strlen(eq+2)<sizeof prev.rhs;
  for(char c: s){if(!c)break;if(!idchar(c))ok=false;}
  if(!ok){out.fail("Check definition");return;}
  for(auto& t:book.lines){if(!strcmp(s,t.id)){def=&t;break;}if(!def&&!t.id[0])def=&t;}
  if(!def){out.fail("Worksheet full","Remove a variable and try again.");return;}
  prev=*def;copy(def->id,s);def->arg=arg;copy(def->rhs,eq+2);strip(def->rhs);copy(s,def->rhs);
 }
 if(!*s||!expand(s,book,def?def->arg:0)){if(def)*def=prev;out.fail("Recursive or long","Check the definition for a loop.");return;}
 if(def&&def->arg){
  Program p;
  if(!p.compile(s,book.env)){*def=prev;out.fail("Check function");return;}
  out.set(s,"Function stored","Use the name with a value or graph the definition.");copy(out.plot,s);
  out.step("Store a function",raw,"The argument is local to this definition.");
  out.step("Use the definition",s,"Call the function with a number to evaluate it.");return;
 }

 if(!begins(s,"solve(")&&!strchr(s,'[')&&strchr(s,'x')&&strchr(s,'y')&&strlen(s)<133&&
    std::count(s,s+strlen(s),'=')==2&&std::count(s,s+strlen(s),',')==1&&!strchr(s,';')){
  char wrap[160];snprintf(wrap,sizeof wrap,"solve([%.132s],[x,y])",s);copy(s,wrap);
 }
 const auto& env=book.env;
 if(s[strlen(s)-1]=='/'){out.fail("Missing denominator","Enter a value after the slash.");}
 else if(begins(s,"seq(")&&std::count(s,s+strlen(s),',')==3&&strstr(s,"^n")&&graphInput(s,out,env)){}
 else if((begins(s,"intersect(")&&s[10]!='[')||begins(s,"table(")||begins(s,"plot(")||begins(s,"contour(")||begins(s,"hist(")||begins(s,"slopefield(")||begins(s,"area(")&&!strpbrk(s,"[")&&std::count(s,s+strlen(s),',')>=4){
  if(!graphInput(s,out,env))out.fail("Check graph input");
 }
 else if((begins(s,"y=")||begins(s,"z=")||begins(s,"r=")||begins(s,"y<")||begins(s,"y>")||strstr(s,"x^2+y")||(!begins(s,"solve(")&&strstr(s,")^2/")&&strchr(s,'y')))&&graphInput(s,out,env)){}
 else if(everyday(s,out,env)){}
 else if(advanced(s,out,env)){}
 else if(graphInput(s,out,env)){}
 else if(solver(s,out,env)){}
 else if(scalar(s,env,out)){}
 else out.fail("Check expression","Check parentheses, names and arguments.");
 if(begins(s,"linreg(")&&!out.error&&strlen(s)<sizeof out.plot)copy(out.plot,s);
 if(!out.value[0])out.fail("Check expression");
 if(def){
  if(out.error){*def=prev;return;}
  snprintf(out.title,sizeof out.title,"Stored   %s",def->id);
  for(auto& other:book.lines){
   if(other.arg||&other==def||!other.id[0]||!strstr(other.rhs,def->id))continue;
   char updated[160];copy(updated,other.rhs);
   if(!expand(updated,book))continue;
   auto* value=new(std::nothrow) Answer;
   if(value&&(everyday(updated,*value,env)||scalar(updated,env,*value))&&!value->error){
    snprintf(out.detail,sizeof out.detail,"%s = %.88s",other.id,value->value);
    out.step("Update dependent line",other.rhs,out.detail);
   }
   delete value;break;
  }
 }
 if(!out.error&&std::isfinite(out.number))book.env.ans=out.number;
 if(!out.error&&!out.count){
  out.step("Start with",raw,out.title);
  out.step("Result",out.value,out.detail);
 }
}
}
#include <atomic>
namespace calc86 {
static std::atomic<bool> cancelFlag{false};
bool aborted(){return cancelFlag.load(std::memory_order_relaxed);}
void cancelWork(bool on){cancelFlag.store(on);}
}
