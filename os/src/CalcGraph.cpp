#include "CalcGraph.h"
#include <new>
#include <cstdlib>
#include <strings.h>
#include <cctype>
#include <cstdio>
namespace calc86 {
using namespace std;
using namespace ui;
namespace {
constexpr double pi=3.141592653589793;
int split(char* p,char** a,int cap){
 int d=0,n=1;a[0]=p;
 for(;*p;p++){
  if(*p=='('||*p=='[')d++;
  else if(*p==')'||*p==']')d--;
  else if(*p==','&&!d){if(n>=cap)return 0;*p=0;a[n++]=p+1;}
  if(d<0)return 0;
 }
 return d?0:n;
}
bool peel(char*& s,char c='['){
 int n=strlen(s);if(n<2||*s!=c||s[n-1]!=(c=='('?')':']'))return false;
 s[n-1]=0;++s;return true;
}

double value(const char* s,const Env& env){
 Program p;
 return p.compile(s,env)&&!p.vars?p.run():NAN;
}
bool bindVar(char* s,const char* name){
 if(!name[0]||name[1]||!isalpha((unsigned char)*name))return false;
 int var=tolower((unsigned char)*name);if(var=='e'||var=='i')return false;
 for(char* p=s;*p;){
  if(isdigit((unsigned char)*p)||*p=='.'){
   char* end;strtod(p,&end);if(end==p)return false;p=end;
  }else if(isalpha((unsigned char)*p)){
   char* start=p++;while(isalnum((unsigned char)*p)||*p=='_')p++;
   if(p==start+1){
    int c=tolower((unsigned char)*start);
    if(c==var)*start='x';
    else if(c!='e')return false;
   }
  }else ++p;
 }
 return true;
}
int list(char* s,double* dest,int cap,const Env& e){
 if(!peel(s))return 0;
 char* ar[24];int n=split(s,ar,cap);
 for(int j=0;j<n;j++)if(!isfinite(dest[j]=value(ar[j],e))||abs(dest[j])>1e15)return 0;
 return n;
}
bool pointPair(char* s,double& x,double& y,const Env& e){
 char* ar[2];if(!peel(s,'(')||split(s,ar,2)!=2)return false;
 x=value(ar[0],e);y=value(ar[1],e);return isfinite(x)&&isfinite(y)&&abs(x)<1e15&&abs(y)<1e15;
}
bool compact(const char* src,char* dst){int n=0;for(;*src;src++)if(*src!=' '&&*src!='\t'){if(n>=159)return false;dst[n++]=*src;}dst[n]=0;return n>0;}
const char*const labels[]={"Function","Polar","Parametric","Implicit","Vertical","Coordinates","Segment","Linear fit","Sequence","Histogram","Slope field","Contours","Surface"};
const char*const modes[]={"Trace","Pan","Roots","Intersections","Minimum","Maximum","Tangent","Area between","Integral"};
int pix(double a){return !isfinite(a)?0:int(round(clamp(a,-2048.,2048.)));}
void shortnum(char* b,int n,double x){
 if(!isfinite(x))snprintf(b,n,"--");
 else snprintf(b,n,"%.6g",abs(x)<1e-12?0:x);
}

struct Quad {
 double c=0,b=0,a=0;
 double at(double x)const{return (a*x+b)*x+c;}
 bool read(const char* s,int direction=1){
  if(!*s)return false;
  while(*s){
   int sign=direction;
   if(*s=='+'||*s=='-'){if(*s=='-')sign=-sign;++s;}
   bool number=isdigit((unsigned char)*s);
   double coeff=number?0:1;
   while(isdigit((unsigned char)*s)){
    coeff=10*coeff+(*s++-'0');
    if(coeff>10000)return false;
   }
   coeff*=sign;
   if(number&&*s=='*'){++s;if(*s!='x')return false;}
   if(*s=='x'){
    ++s;
    if(*s=='^'){if(s[1]!='2')return false;s+=2;a+=coeff;}
    else b+=coeff;
   }else if(number)c+=coeff;
   else return false;
   if(*s&&*s!='+'&&*s!='-')return false;
  }
  return max(abs(a),max(abs(b),abs(c)))<=20000;
 }
 bool bounds(double l,double r,double& low,double& high)const{
  low=min(at(l),at(r));high=max(at(l),at(r));
  if(a){
   double m=-b/(2*a);
   if(m>l&&m<r){double y=(4*a*c-b*b)/(4*a);low=min(low,y);high=max(high,y);}
  }
  return low>=0||high<=0;
 }
};
void frame(Plot& p,bool bounded){

 Quad q;
 if(!bounded&&q.read(p.first)&&q.a){
  double vertex=-q.b/(2*q.a);
  if(abs(vertex)<1e6){p.origin=vertex;p.scale=28;}
 }
 double center=p.a.run(p.origin);
 if(!isfinite(center))return;
 double low=center,high=center;
 for(int i=-2;i<=2;++i)for(int j=0;j<=int(p.pair);++j){
  double t=p.at(p.origin+i*26/p.scale,j);
  if(isfinite(t)&&abs(t)<1e12){low=min(low,t);high=max(high,t);}
 }
 if(low>=p.mid-38/p.yscale&&high<=p.mid+38/p.yscale)return;
 if(abs(center)<50){low=min(low,0.);high=max(high,0.);}
 p.mid=(high+low)/2;
 p.yscale=clamp(74/max(3.,high-low),1e-8,20.);
}
}
int Plot::lastRow()const{
 if(!table||!(step>0&&hi>=lo))return 0;
 double n=(hi-lo)/step;
 return int(clamp(floor(n+1e-10),0.,10000.));
}
bool Plot::parse(const char* raw,const Env& env){
 char txt[160];if(!compact(raw,txt))return false;char* p=txt;
 auto compile=[&](char* s,bool other=false,int vars=1){
  if(!s||!*s)return false;
  Env mode=env;
  if(kind==Param||kind==Polar)mode.degrees=false;
  if(other){if(strlen(s)>=sizeof second)return false;copy(second,s);return b.compile(s,mode)&&!(b.vars&~vars);}
  if(strlen(s)>=sizeof first)return false;
  copy(first,s);return a.compile(s,mode)&&!(a.vars&~vars);
 };
 auto fit=[&](){
  if(!count)return false;
  auto u=minmax_element(xs,xs+count),v=minmax_element(ys,ys+count);
  origin=(*u.first+*u.second)/2;mid=(*v.first+*v.second)/2;
  scale=clamp(188/max(1.,*u.second-*u.first),1e-6,38.);
  yscale=clamp(73/max(1.,*v.second-*v.first),1e-6,24.);
  return true;
 };
 auto call=[&](const char* cmd){int n=strlen(cmd);return !strncasecmp(p,cmd,n)&&p[n]=='(';};
 if(call("plot")||call("table")||call("intersect")||call("area")||call("seq")||call("segment")||call("hist")||call("slopefield")||call("contour")||call("linreg")){
  char* arg[6];char* q=strchr(p,'(');
  if(!peel(q,'('))return false;
  int n=split(q,arg,6);if(!n)return false;
  if(call("linreg")){
   if(n!=2||(count=list(arg[0],xs,24,env))<2||list(arg[1],ys,24,env)!=count)return false;
   double X=0,Y=0,ss=0,cov=0;
   for(int i=0;i<count;i++){double dx=xs[i]-X;X+=dx/(i+1);Y+=(ys[i]-Y)/(i+1);ss+=dx*(xs[i]-X);cov+=dx*(ys[i]-Y);}
   if(!ss)return false;
   char line[76];snprintf(line,sizeof line,"%.12g*x%+.12g",cov/ss,Y-X*cov/ss);
   kind=Fit;return compile(line)&&fit();
  }
  if(call("segment")){
   if(n!=2)return false;
   for(int i=0;i<2;i++)if(!pointPair(arg[i],xs[i],ys[i],env))return false;
   count=2;kind=Segment;copy(first,"Line segment");return fit();
  }
  if(call("hist")){
   if(n!=2||(count=list(arg[0],xs,24,env))<1)return false;
   step=value(arg[1],env);if(!(step>0&&step<=1e10))return false;
   sort(xs,xs+count);double start=xs[0];
   for(int j=0;j<count;j++){double u=round((xs[j]-start)/step);if(u>23)return false;ys[int(u)]++;}
   count=int(round((xs[count-1]-start)/step))+1;
   for(int i=0;i<count;i++)xs[i]=start+i*step;
   kind=Histogram;copy(first,"Frequency");fit();
   mid=*max_element(ys,ys+count)*.5;yscale=38/max(.5,mid);scale=min(scale,211/(count*step));return true;
  }
  if(call("contour")){
   if(n!=2||(count=list(arg[1],xs,4,env))<1||!compile(arg[0],false,3))return false;

   double c=a.run(0,0),u=a.run(1,0),v=a.run(0,1);
   double ax=(u+a.run(-1,0))/2-c,ay=(v+a.run(0,-1))/2-c;
   double bx=u-c-ax,by=v-c-ay,xy=a.run(1,1)-u-v+c;
   for(double x:{-.25,2.})for(double y:{-1.5,.75,3.}){
    double actual=a.run(x,y),expected=c+x*(bx+x*ax+y*xy)+y*(by+y*ay);
    if(!isfinite(actual)||!isfinite(expected)||abs(actual-expected)>1e-10*(1+abs(actual)))return false;
   }
   if(!ax&&!ay&&!xy){
    if(!bx&&!by)return false;
    ys[0]=bx;ys[1]=by;ys[2]=c;
   }else if(4*ax*ay<=xy*xy)return false;
   else{

    double det=4*ax*ay-xy*xy;
    origin=(xy*by-2*ay*bx)/det;mid=(xy*bx-2*ax*by)/det;
    if(!isfinite(origin)||!isfinite(mid))return false;
    for(int i=0;i<count;++i)if((xs[i]-a.run(origin,mid))/ax<0)return false;
   }
   kind=Contour;scale=yscale=12;return true;
  }
  if(call("slopefield")){kind=Field;return n==3&&!strcmp(arg[1],"x")&&!strcmp(arg[2],"y")&&compile(arg[0],false,3);}
  if(call("seq")){
   if(n!=4||!bindVar(arg[0],arg[1])||!compile(arg[0]))return false;
   lo=value(arg[2],env);hi=value(arg[3],env);
   if(!(hi>=lo&&hi-lo<24&&abs(lo)<1e8&&floor(lo)==lo&&floor(hi)==hi))return false;
   count=int(hi-lo)+1;for(int j=0;j<count;j++){xs[j]=lo+j;ys[j]=a.run(xs[j]);if(!isfinite(ys[j]))return false;}
   kind=Sequence;return fit();
  }
  if(call("table")){
   if(n!=5||!bindVar(arg[0],arg[1])||!compile(arg[0]))return false;
   lo=value(arg[2],env);hi=value(arg[3],env);step=value(arg[4],env);table=true;
   if(!(hi>=lo&&step>0&&(hi-lo)/step<=10000+1e-10&&abs(lo)<1e12&&abs(hi)<1e12))return false;
   origin=(lo+hi)/2;frame(*this,true);return true;
  }
  if(call("plot")){
   char* f=arg[0];if(!peel(f))return false;
   char* ar[2];int m=split(f,ar,2);pair=m==2;
   double bounds[2];
   if(!m||n!=3||list(arg[2],bounds,2,env)!=2||bounds[1]-bounds[0]<1e-7)return false;
   lo=bounds[0];hi=bounds[1];origin=(hi+lo)/2;scale=228/(hi-lo);yscale=12;mid=2;
   if(!bindVar(ar[0],arg[1])||!compile(ar[0])||(pair&&(!bindVar(ar[1],arg[1])||!compile(ar[1],true))))return false;
   frame(*this,true);return true;
  }
  if((n!=3&&n!=5)||!bindVar(arg[0],arg[2])||!bindVar(arg[1],arg[2])||!compile(arg[0])||!compile(arg[1],true))return false;
  pair=true;action=call("area")?Area:Cross;
  if(action==Area&&n!=5)return false;
  if(n==5){lo=value(arg[3],env);hi=value(arg[4],env);if(!(hi-lo>=1e-7&&abs(lo)<1e10&&abs(hi)<1e10))return false;}
  origin=(hi+lo)/2;mid=2;scale=action==Area?min(28.,190/(hi-lo)):228/(hi-lo);yscale=12;
  frame(*this,true);return true;
 }
 if(*p=='['){
  if(!peel(p))return false;
  char* ar[24];int n=split(p,ar,24);if(!n)return false;
  if(ar[0][0]=='('&&strchr(ar[0],',')){
   for(int i=0;i<n;i++)if(!pointPair(ar[i],xs[i],ys[i],env))return false;
   kind=Points;count=n;copy(first,"Coordinates");return fit();
  }
  kind=Param;return n==2&&(strchr(ar[0],'t')||strchr(ar[1],'t'))&&compile(ar[0])&&compile(ar[1],true)&&(a.vars||b.vars);
 }
 if(*p=='('&&!strchr(p,'=')&&strchr(p,',')){
  char tmp[160];copy(tmp,p);
  if(pointPair(tmp,xs[0],ys[0],env)){count=1;kind=Points;copy(first,"Coordinate");return fit();}
 }
 if(p[1]=='='||p[1]=='<'||p[1]=='>'){
  if(*p=='r'&&p[1]=='='){kind=Polar;return compile(p+2);}
  if(*p=='z'&&p[1]=='='){kind=Surface;return compile(p+2,false,3);}
  if(*p=='x'&&p[1]=='='&&!strchr(p+2,'x')){
   kind=Vertical;xs[0]=value(p+2,env);if(!isfinite(xs[0])||abs(xs[0])>1e10)return false;origin=abs(xs[0])<10?xs[0]*.5:xs[0];copy(first,p);return true;
  }
  if(*p=='y'){
   shade=p[1]=='<'?1:p[1]=='>'?-1:0;
   strict=shade&&p[2]!='=';
   p+=2+(shade&&!strict);if(!*p)return false;
   if(char* sep=strchr(p,';')){if(shade)return false;*sep++=0;if(!strncmp(sep,"y=",2))sep+=2;pair=true;if(!compile(sep,true))return false;}
   if(!compile(p))return false;
   frame(*this,false);return true;
  }
 }
 if(strchr(p,'y')&&strchr(p,'x')&&*p!='s'){
  char* e=strpbrk(p,"=<>");if(!e)return false;
  shade=*e=='<'?1:*e=='>'?-1:0;strict=shade&&e[1]!='=';
  char* rhs=e+1+(shade&&!strict);*e=0;
  if(!compile(p,false,3)||a.vars!=3||!isfinite(xs[0]=value(rhs,env)))return false;

  double coef[6];
  if(a.quadraticXY(coef)){
   double A=coef[3],B=coef[4],C=coef[5],det=4*A*C-B*B;
   if(det>0&&isfinite(det)){
    double x0=(B*coef[2]-2*C*coef[1])/det,y0=(B*coef[1]-2*A*coef[2])/det;
    double level=xs[0]-a.run(x0,y0);
    double rx=sqrt(level*(4*C/det)),ry=sqrt(level/C),shear=-B*rx/(2*C);
    double height=hypot(ry,shear);
    if(rx>0&&ry>0&&isfinite(rx)&&isfinite(height)&&abs(x0)+rx<1e10&&abs(y0)+height<1e10&&
       x0+rx>x0&&x0-rx<x0){
     kind=Implicit;copy(first,raw);origin=x0;mid=y0;
     ys[0]=rx;ys[1]=ry;ys[2]=shear;
     lo=x0-rx;hi=x0+rx;exterior=shade&&((shade>0)!=(C>0));
     double fit=min(101/rx,38/height);
     scale=yscale=clamp(fit<15||fit>40?fit:15.,1e-6,1e6);
     return true;
    }
   }
  }

  for(double x:{-.75,1.25,2.}){
   double c=a.run(x,0),b=a.run(x,1),d=a.run(x,-1),u=(b+d)/2-c,v=(b-d)/2;
   for(double y:{-.35,2.,3.}){
    double actual=a.run(x,y),approx=(u*y+v)*y+c;
    if(!isfinite(actual)||!isfinite(approx)||abs(actual-approx)>1e-10*(1+abs(actual)))return false;
   }
   if(shade){
    if(abs(u)<1e-12)return false;
    exterior=(shade>0)!=(u>0);
   }
  }
  copy(first,raw);
  kind=Implicit;scale=yscale=15;mid=0;return true;
 }
 if(strpbrk(p,"=<>")||!compile(p)||a.vars!=1)return false;
 frame(*this,false);return true;
}
double Plot::at(double x,int branch)const{
 if(kind==Implicit){
  if(oval()){
   if(x<lo||x>hi)return NAN;
   double u=x==lo?-1:x==hi?1:clamp((x-origin)/ys[0],-1.,1.);
   double dy=ys[1]*sqrt((1-u)*(1+u));
   return mid+ys[2]*u+(branch?-dy:dy);
  }
  double c=a.run(x,0)-xs[0],s=a.run(x,1)-xs[0],t=a.run(x,-1)-xs[0];
  double u=(s+t)*.5-c,v=(s-t)*.5,D=v*v-4*u*c;
  if(abs(u)<1e-14)return v?-c/v:NAN;
  return D< -1e-10?NAN:(-v+(branch?-1:1)*sqrt(max(0.,D)))/(2*u);
 }
 return branch&&pair?b.run(x):a.run(x);
}
double Plot::solve(int which,double l,double r,double* dest,int cap,int branch)const{
 if(cap<1||!dest||!isfinite(l)||!isfinite(r)||!(r>l))return 0;
 bool other=branch&&pair&&which!=Cross;
 auto fn=[&](double x){return at(x,other)-(which==Cross?at(x,1):0);};
 int n=0;
 auto keep=[&](double x){
  if(n<cap&&x>=l&&x<=r&&(!n||abs(x-dest[n-1])>1e-8))dest[n++]=x;
 };
 const bool extrema=which==High||which==Low;
 Quad q;
 if(q.read(other?second:first)&&(which!=Cross||q.read(second,-1))){
  if(extrema){
   double t=q.a?clamp(-q.b/(2*q.a),l,r):l;
   for(double u:{l,r})if(which==High?q.at(u)>q.at(t):q.at(u)<q.at(t))t=u;
   keep(t);
  }else if(!q.a){if(q.b)keep(-q.c/q.b);}
  else{
   double d=q.b*q.b-4*q.a*q.c;
   if(d>=0){
    double p=-.5*(q.b+copysign(sqrt(d),q.b)),u=p/q.a,v=p?q.c/p:u;
    keep(min(u,v));keep(max(u,v));
   }
  }
  return n;
 }
 double dx=(r-l)/224,prev=fn(l),older=NAN,best=prev,bx=l;
 int refinements=0;
 for(int i=0;i<=224;i++){
  double x=i==224?r:l+dx*i,y=fn(x);
  if(extrema){
   if(isfinite(y)&&(!isfinite(best)||(which==High?y>best:y<best)))best=y,bx=x;
  }else if(y==0)keep(x);
  else if(isfinite(prev)&&isfinite(y)){
   if(prev&&signbit(prev)!=signbit(y)){
    double u=x-dx,v=x;
    for(int j=0;j<46&&u!=v;j++){
     double m=(u+v)/2,f=fn(m);if(!isfinite(f))break;
     if(!f){u=v=m;break;}
     if(signbit(f)==signbit(prev))u=m;else v=m;
    }
    double m=(u+v)/2;
    if(abs(fn(m))<=min(1e-7,1e-8*max(abs(prev),abs(y))))keep(m);
   }else if(i>=2&&isfinite(older)&&prev&&signbit(older)==signbit(prev)&&
            abs(prev)<abs(older)&&abs(prev)<=abs(y)&&refinements<10){

    ++refinements;
    double u=x-2*dx,v=x;
    for(int j=0;j<44;++j){
     double a=u+(v-u)/3,b=v-(v-u)/3;
     if(abs(fn(a))<abs(fn(b)))v=b;else u=a;
    }
    double m=(u+v)/2;
    if(abs(fn(m))<=1e-10*max(abs(older),abs(y)))keep(m);
   }
  }
  older=prev;prev=y;
  if(n==cap)break;
 }
 if(extrema){
  if(!isfinite(best))return 0;
  double lo=max(l,bx-dx),hi=min(r,bx+dx);
  for(int i=0;i<50;i++){
   double a=lo+(hi-lo)/3,b=hi-(hi-lo)/3;
   if((fn(a)<fn(b))==(which==Low))hi=b;else lo=a;
  }
  double x=(lo+hi)/2,f=fn(x);
  dest[0]=isfinite(f)&&(which==High?f>best:f<best)?x:bx;
  return 1;
 }
 return n;
}
double Plot::area(double l,double r,bool between,bool* exact,int branch)const{
 if(exact)*exact=false;
 if(!isfinite(l)||!isfinite(r)||!(r>l)||(between&&!pair))return NAN;
 Quad q;
 double low,high;
 bool other=branch&&pair&&!between;
 if(abs(l)<=1000&&abs(r)<=1000&&q.read(other?second:first)&&(!between||q.read(second,-1))){

  auto primitive=[&](double x){return x*(6*q.c+x*(3*q.b+2*q.a*x));};
  if(!between||q.bounds(l,r,low,high)){
   double numerator=primitive(r)-primitive(l);
   if(exact)*exact=l==round(l)&&r==round(r);
   return (between?abs(numerator):numerator)/6;
  }
  double roots[2],total=0,last=l;
  int n=solve(Cross,l,r,roots,2);
  for(int i=0;i<=n;++i){
   double x=i<n?roots[i]:r;
   total+=abs(primitive(x)-primitive(last));last=x;
  }
  return total/6;
 }
 auto fn=[&](double x){double y=at(x,other);return between?abs(y-at(x,1)):y;};

 double span=r-l,t=.5*span*(fn(l)+fn(r)),prev=NAN;
 int stable=0;
 for(int n=2;n<=1024;n*=2){
  double sum=0,step=span/n;
  for(int i=1;i<n;i+=2){
   double v=fn(l+step*i);
   if(!isfinite(v))return NAN;
   sum+=v;
  }
  double next=.5*t+step*sum,s=(4*next-t)/3;
  if(!isfinite(s))return NAN;
  if(n>=32&&abs(s-prev)<=1e-7*(1+abs(s))){
   if(++stable==2)return s;
  }else stable=0;
  t=next;prev=s;
 }
 return NAN;
}
bool graphInput(const char* s,Answer& out,const Env& env){
 if(!strpbrk(s,"xtyn[("))return false;
 Plot p;if(!p.parse(s,env))return false;
 copy(out.plot,s);out.set(p.first,p.table?"Value table":labels[p.kind],"G opens the graph");
 if(p.action==Cross){
  double x[8];int n=p.solve(Cross,p.lo,p.hi,x,8);out.value[0]=0;
  for(int j=0;j<n;j++){int pos=strlen(out.value);snprintf(out.value+pos,sizeof out.value-pos,"%s(%.7g, %.7g)",j?"  ":"",abs(x[j])<1e-12?0:x[j],abs(p.at(x[j]))<1e-12?0:p.at(x[j]));}
  if(!n)copy(out.value,"None found in range");
  copy(out.title,"Intersections");
  out.step("Compare the two curves",p.first,p.second);out.step("Find zeros of f - g",out.value,"At an intersection the functions have equal values.");
 }else if(p.action==Area){
  bool exact=false;
  double result=p.area(p.lo,p.hi,true,&exact);
  if(!isfinite(result)){out.plot[0]=0;return out.fail("Area not resolved","Check for poles or reduce the interval.");}
  numeric(out,result,"Area between",exact);out.approx=!exact;
  out.step("Subtract the curves",p.first,p.second);
  out.step("Integrate the distance",out.value,exact?"The difference has one sign. Evaluate its primitive at both bounds.":"Compare successive Simpson estimates of the absolute difference.");
 }else if(p.table){
  out.value[0]=0;for(int j=0;j<=min(10,p.lastRow());j++){
   double t=p.at(min(p.hi,p.lo+j*p.step));char term[32];
   if(isfinite(t))snprintf(term,sizeof term,"%.7g",t);else copy(term,"--");
   int pos=strlen(out.value);snprintf(out.value+pos,sizeof out.value-pos,"%s%s",j?", ":"",term);
  }
 }else if(p.kind==Histogram||p.kind==Sequence){
  out.value[0]=0;for(int j=0;j<p.count;j++){int pos=strlen(out.value);snprintf(out.value+pos,sizeof out.value-pos,"%s%.6g",j?", ":"",p.ys[j]);}
 }else if(p.kind==Points||p.kind==Implicit||p.kind==Segment)copy(out.value,s);
 return true;
}
void Graph::reset(){
 cx=origin;cy=mid;sx=scale;sy=yscale;
 t=kind==Vertical?cy:kind==Curve||kind==Implicit?cx:kind==Sequence||kind==Fit?xs[0]:0;
 rotate=.72;tilt=.48;selected=branch=found=row=0;changed=true;
 if(kind==Curve||kind==Implicit){
  for(int i=0;i<=20;++i){
   double u=cx+((i+1)/2)*(i%2?1.:-1.)*10/sx,f=at(u);
   if(isfinite(f)&&abs(f-cy)*sy<42){t=u;break;}
  }
 }
}
bool Graph::open(const char* text,const Env& e){
 new(this) Graph{};
 if(!parse(text,e))return false;
 reset();return action==Trace||analyze(action);
}
bool Graph::analyze(Analysis m){
 if(m>Pan&&kind!=Curve&&kind!=Fit)return false;
 if((m==Cross||m==Area)&&!pair)return false;
 double x=cx-114/sx,y=cx+114/sx;
 if(m>=Zero&&m<=High){
  int n=solve(m,x,y,marks,12,branch);if(!n)return false;
  found=n;selected=0;t=marks[0];
  double f=at(t,branch);
  if(isfinite(f)&&abs(f-cy)*sy>40)cy=f;
 }else if(m==Area||m==Integral){
  if(m==Area){
   if(action==Area){x=lo;y=hi;}
   else{
    double cuts[12];int n=solve(Cross,x,y,cuts,12);
    if(n>=2){x=cuts[0];y=cuts[n-1];}
   }
  }
  bool verified;double result=area(x,y,m==Area,&verified,branch);if(!isfinite(result))return false;
  areaLo=x;areaHi=y;amount=result;exact=verified;
 }else if(m==Tangent){
  if(kind==Fit&&action==Trace)t=xs[selected];
 }else if(kind==Fit&&m==Trace){
  selected=0;
  for(int i=1;i<count;++i)if(abs(xs[i]-t)<abs(xs[selected]-t))selected=i;
  t=xs[selected];
 }
 action=m;changed=true;return true;
}
void Graph::point(double& x,double& y)const{
 x=t;
 switch(kind){
 case Fit:
  if(action!=Trace&&action!=Pan){y=at(t);break;}
  [[fallthrough]];
 case Points:case Sequence:case Segment:case Histogram:x=xs[selected];y=ys[selected];break;
 case Param:x=a.run(t);y=b.run(t);break;
 case Polar:{double r=a.run(t);x=r*cos(t);y=r*sin(t);break;}
 case Vertical:x=xs[0];y=t;break;
 default:y=at(t,branch);break;
 }
}
void Graph::move(int h,int v,int zoom){
 if(zoom){
  double f=zoom>0?1.25:.8;
  if(sx*f>1e-6&&sy*f>1e-6&&sx*f<1e6&&sy*f<1e6){
   if(action==Trace&&(kind==Curve||kind==Param||kind==Polar||kind==Implicit)){
    double x,y;point(x,y);if(isfinite(x)&&isfinite(y)&&abs(y-cy)*sy<=50){cx=x+(cx-x)/f;cy=y+(cy-y)/f;}
   }
   sx*=f;sy*=f;changed=true;
  }
 }else if(kind==Surface){rotate+=h*.14;tilt=clamp(tilt-v*.09,.03,1.55);changed=true;}
 else if(action==Pan||kind==Field||kind==Contour){cx+=h*11/sx;cy-=v*11/sy;changed=true;}
 else if(action>=Zero&&action<=High){
  if(found){selected=(selected+h+v+found)%found;t=marks[selected];}
 }else if(kind==Points||kind==Sequence||(kind==Fit&&action==Trace)||kind==Histogram||kind==Segment){
  if(count){selected=(selected+h+v+count)%count;t=xs[selected];}
 }else if(action==Trace||action==Tangent){
  if(v&&(pair||kind==Implicit)&&action==Trace)branch^=1;
  if(oval()){
   if(h){

    double radius=max(ys[0]*sx,hypot(ys[1],ys[2])*sy);
    int n=int(clamp(ceil(radius*pi/3),8.,1e8));
    int dir=branch?-h:h;
    if((t==hi&&dir>0)||(t==lo&&dir<0)){branch^=1;dir=-dir;}
    double angle=asin(clamp((t-origin)/ys[0],-1.,1.));
    int j=t<=lo?-n:t>=hi?n:clamp(int(round(angle*(2*n/pi))),1-n,n-1);
    j+=dir;
    double next=j<=-n?lo:j>=n?hi:origin+ys[0]*sin(j*(pi/2)/n);
    if(next==t)next=nextafter(t,dir>0?hi:lo);
    t=clamp(next,lo,hi);
   }
  }else if(kind==Vertical)t+=(h-v)*2/sy;
  else if(kind==Polar||kind==Param)t+=h*pi/48;
  else{t+=h*(sx>=12&&sx<42?.1:2/sx);if(abs(t)<1e-12)t=0;}
 }
 if(!zoom&&action!=Pan&&kind!=Surface&&kind!=Contour&&kind!=Field){
  double x,y;point(x,y);
  if(isfinite(x)&&abs(x)<1e10&&abs(x-cx)*sx>108){cx=x-copysign(95/sx,x-cx);changed=true;}
  if(isfinite(y)&&abs(y)<1e10&&abs(y-cy)*sy>46){cy=y-copysign(36/sy,y-cy);changed=true;}
 }
}

void Graph::sample(){
 changed=false;used=0;
 auto add=[&](int n){if(used<int(sizeof data))data[used++]=uint8_t(n);};
 auto byte=[](double n){return isfinite(n)?clamp(pix(n)+7,0,254):255;};
 auto X=[&](double x){return byte(120+(x-cx)*sx);};
 auto Y=[&](double y){return byte(66-(y-cy)*sy);};
 auto start=[&](int mode,int color,int size){add(mode);add(color);add(size);};
 if(kind==Surface){
  constexpr int n=18;start(6,0,n);
  float c=cos(rotate),s=sin(rotate),u=sin(tilt),v=cos(tilt);
  for(int i=0;i<n;i++)for(int j=0;j<n;j++){
   double x=pi*(2.*i/(n-1)-1),y=pi*(2.*j/(n-1)-1);
   add(byte(120+(x*c-y*s)*sx*1.14));add(byte(66+sy*.76*((x*s+y*c)*u-1.35*v*a.run(x,y))));
  }
  return;
 }
 if(kind==Vertical){start(3,0,1);add(X(xs[0]));add(27);add(X(xs[0]));add(119);return;}
 if(kind==Field){
  start(3,0,17*8);
  for(int j=0;j<8;j++)for(int i=0;i<17;i++){
   int x=15+i*13,y=25+j*11;double angle=atan(a.run(cx+(x-120)/sx,cy+(66-y)/sy)*sy/sx);
   double u=5*cos(angle),v=5*sin(angle);
   add(byte(x-u));add(byte(y+v));add(byte(x+u));add(byte(y-v));
  }return;
 }
 if(kind==Contour){
  if(ys[0]||ys[1]){

   for(int j=0;j<count;++j){
    start(3,j%2,1);
    for(int i:{-1,1}){
     double x=cx+i*114/sx,y=cy+i*46/sy;
     if(abs(ys[1])>=abs(ys[0]))y=(xs[j]-ys[2]-x*ys[0])/ys[1];
     else x=(xs[j]-ys[2]-y*ys[1])/ys[0];
     add(X(x));add(Y(y));
    }
   }
   return;
  }
  double c=a.run(origin,mid);
  for(int j=0;j<count;j++){
   start(2,j%2,90);
   for(int i=0;i<90;i++){
    double u=cos(i*2*pi/89),v=sin(i*2*pi/89);
    double h=a.run(origin+u,mid+v)-c;
    double r=h?sqrt((xs[j]-c)/h):NAN;
    add(X(origin+u*r));add(Y(mid+v*r));
   }
  }return;
 }
 if(kind==Polar||kind==Param){
  start(2,0,249);
  for(int i=0;i<249;i++){
   double t=i*2*pi/248,r=a.run(t);
   add(X(kind==Polar?r*cos(t):r));add(Y(kind==Polar?r*sin(t):b.run(t)));
  }return;
 }
 if(kind==Points||kind==Fit||kind==Segment||kind==Sequence||kind==Histogram){
  if(kind==Segment){start(2,1,2);for(int i=0;i<2;i++){add(X(xs[i]));add(Y(ys[i]));}}
  if(kind==Sequence||kind==Histogram){
   start(kind==Sequence?3:7,1,count);
   double pad=kind==Sequence?0:step*.46;
   for(int i=0;i<count;i++){add(X(xs[i]-pad));add(Y(0));add(X(xs[i]+pad));add(Y(ys[i]));}
  }
  if(kind!=Fit||action!=Integral){
   start(4,0,count);
   for(int i=0;i<count;i++){add(X(xs[i]));add(Y(ys[i]));}
  }
  if(kind!=Fit)return;
 }
 int layers=(pair||kind==Implicit)?2:1;
 for(int layer=0;layer<layers;layer++){

  int l=pair&&action==Integral&&branch?1-layer:layer;
  start(strict?8:0,kind==Implicit?0:l+(kind==Fit),228);
  double prev=0;
  for(int i=0;i<228;i++){
   double x=cx+(i-114)/sx,y=at(x,l);int z=Y(y);
   if(i&&isfinite(prev)&&isfinite(y)&&abs(prev-y)*sy>4){
    double midpoint=at(x-.5/sx,l);
    if(!isfinite(midpoint)||abs(midpoint-.5*(prev+y))>.36*abs(prev-y))z=255;
   }
   if(kind==Curve&&i&&z!=255&&isfinite(prev)){

    double grid=round(x);if(grid>x-1/sx&&grid<=x&&!isfinite(at(grid,l)))z=255;
   }
   add(z);prev=y;
  }
 }
 if(oval()&&!strict){

  for(int side:{-1,1}){
   double end=114+((side<0?lo:hi)-cx)*sx;
   if(end<0||end>227)continue;
   int i=side<0?int(ceil(end)):int(floor(end));
   int y0=data[3+i],y1=data[234+i];
   if(y0==255||y1==255||y0==y1)continue;
   start(3,0,2);
   for(int y:{y0,y1}){add(i+13);add(y);add(pix(end)+13);add(Y(mid+side*ys[2]));}
  }
 }
 if(shade&&kind==Implicit&&exterior){

  start(3,1,66);
  for(int j=0;j<33;++j){
   int i=j*7,u=data[3+i],v=data[234+i];
   if(u==255||v==255)u=v=119;
   add(i+13);add(27);add(i+13);add(min(u,v));
   add(i+13);add(max(u,v));add(i+13);add(119);
  }
 }else if(shade||action==Area||action==Integral){
  start(5,0,228);
  for(int i=0;i<228;i++){
   double x=cx+(i-114)/sx;
   if(action==Area||action==Integral)add(x>=areaLo&&x<=areaHi?(action==Area?data[234+i]:Y(0)):255);
   else if(kind==Implicit)add(data[234+i]);
   else add(shade>0?119:27);
  }
 }
}
namespace {
double slopeAt(const Graph& g,double x,double y){
 if(!isfinite(y))return NAN;
 double h=1e-5*max(1.,abs(x));
 for(int i=0;i<3;++i,h*=.1){
  double a=(y-g.at(x-h,g.branch))/h,b=(g.at(x+h,g.branch)-y)/h;
  if(!isfinite(a)||!isfinite(b))return NAN;
  if(abs(a-b)<=1e-4*(1+abs(a)+abs(b)))return (a+b)*.5;
 }
 return NAN;
}
}
void Graph::draw(Scene& c,int reveal){
 if(changed)sample();
 Color second=c.bg==rgb(0xf5f8fa)?rgb(0x155bae):rgb(0x87beff);
 if(c.accent==rgb(0x8ac8ff)||c.accent==rgb(0x155bae))second=c.bg==rgb(0xf5f8fa)?rgb(0x006951):rgb(0x88efcb);
 Color hot=c.bg==rgb(0xf5f8fa)?rgb(0x943900):rgb(0xffc37d);
 c.text(9,10,kind==Surface?"Surface":action==Trace&&kind!=Curve?labels[kind]:modes[action],Nav,c.fg,122);
 char label[108];
 if(kind!=Surface){
  auto grid=[&](double units,double start,double factor,bool vertical){
   double step=units*factor;if(!(step>0&&isfinite(step)&&isfinite(start)))return;
   while(step<13)step*=2;
   while(step>44)step/=2;
   double min=vertical?6:20,max=vertical?234:113;
   for(double f=min+fmod(fmod(start-min,step)+step,step);f<max;f+=step){
    if(vertical)c.box(pix(f),20,1,93,c.plate);else c.box(6,pix(f),228,1,c.plate);
   }
   if(start>=min&&start<max){if(vertical)c.box(pix(start),20,1,93,c.muted);else c.box(6,pix(start),228,1,c.muted);}
  };
  grid(strstr(first,"sin(")||strstr(first,"tan(")?pi/2:1,120-cx*sx,sx,true);grid(1,66+cy*sy,sy,false);
 }else c.text(230,10,first,Mini,c.muted,147,2);
 if(c.used+used<int(sizeof c.words)-76&&c.n<90){
  memcpy(c.words+c.used,data,used);
  Color alt=exterior?mix(c.bg,c.accent,6):second;
  c.ops[c.n++]={6,20,228,93,alt,uint16_t(c.used),19,0,int16_t(reveal),int16_t(used),0,0};
  c.used+=used;
 }
 if(kind==Curve&&!pair&&c.n<84){

  auto marker=[&](double x,double y,bool open){
   double u=120+(x-cx)*sx,v=66-(y-cy)*sy;
   if(u<10||u>229||v<24||v>108||u>=reveal+6||!isfinite(v)||c.n>=88)return;
   c.dot(pix(u),pix(v),3,c.accent);
   if(open)c.dot(pix(u),pix(v),2,c.bg);
  };
  if(strstr(first,"if(")){
   double h=1e-6/sx,l=at(-h),r=at(h),z=at(0);
   if(isfinite(l)&&isfinite(r)&&abs(l-r)*sy>4){
    marker(0,l,abs(l-z)*sy>.5);marker(0,r,abs(r-z)*sy>.5);
   }
  }
  if(strchr(first,'/')&&sx>=8){
   for(int i=1;i<227;++i)if(data[i+3]==255&&data[i+2]!=255){
    double x=round(cx+(i-114)/sx);
    if(isfinite(at(x)))continue;
    double h=1e-5/sx,l=at(x-h),r=at(x+h);
    if(isfinite(l)&&isfinite(r)&&abs(l-r)*sy<.1)marker(x,(l+r)/2,true);
   }
  }
 }
 if(kind==Surface){c.hint("Arrows = Rotate    +/- = Zoom    0 = Reset");return;}
 if(action==Pan||kind==Field||kind==Contour){c.hint("Arrows = Pan    +/- = Zoom    Tab = Trace");return;}
 if(action==Area||action==Integral){
  snprintf(label,sizeof label,"%.4g to %.4g",areaLo,areaHi);c.text(231,10,label,Mini,c.muted,100,2);
  if(exact){
   long long k=llround(amount*6),g=k%6==0?6:k%3==0?3:k%2==0?2:1;
   if(g==6)snprintf(label,sizeof label,"%lld",k/6);
   else snprintf(label,sizeof label,"%lld/%d %s %.9g",k/g,int(6/g),g==3?"=":"~",amount);
  }else snprintf(label,sizeof label,"~ %.8g",amount);
  c.text(120,124,label,Bold,c.accent,225,1);return;
 }
 double x,y;point(x,y);double px=120+(x-cx)*sx,py=66-(y-cy)*sy;
 bool onScreen=px>=6&&px<234&&py>=20&&py<=112&&px<reveal+6;
 double slope=action==Tangent?slopeAt(*this,x,y):NAN;
 if(isfinite(x)&&isfinite(y)){
  snprintf(label,sizeof label,"(%.5g, %.5g)",abs(x)<1e-9?0:x,abs(y)<1e-9?0:y);
  if(onScreen){
   int ix=pix(px),iy=pix(py);
   if(action==Tangent&&isfinite(slope)){
    double m=slope;
    double len=min(75.,39*sx/(sy*max(1e-6,abs(m))));
    c.line(ix-pix(len),clamp(iy+pix(m*len*sy/sx),20,112),ix+pix(len),clamp(iy-pix(m*len*sy/sx),20,112),hot);
   }
   c.dot(ix,iy,5,c.bg);c.dot(ix,iy,3,hot);c.dot(ix,iy,1,c.bg);
   int w=min(154,width(label,Nav)+14),xx=clamp(ix+(ix<120?10:-w-10),7,233-w),yy=clamp(iy+(iy<64?18:-18),31,102);
   c.box(xx,yy-10,w,20,hot,5);c.text(xx+w/2,yy,label,Nav,c.focus,w-6,1);
  }else c.text(231,10,label,Mini,hot,110,2);
 }else c.text(231,10,"Undefined",Mini,hot,110,2);
 if(action==Tangent){
  if(isfinite(slope))snprintf(label,sizeof label,"Slope   %.7g",slope);
  else copy(label,"No finite derivative");
  c.text(120,124,label,Nav,hot,223,1);
 }
 else if(pair){c.dot(11,124,3,c.accent);c.text(21,124,first,Nav,branch?c.muted:c.fg,102);c.dot(133,124,3,second);c.text(143,124,this->second,Nav,branch?c.fg:c.muted,90);}
 else{
  if(onScreen)c.text(230,10,"Enter = Tools",Mini,c.muted,88,2);
  if(kind==Curve&&shade){
   snprintf(label,sizeof label,"y %c%s %s",shade>0?'<':'>',strict?"":"=",first);
   c.text(120,124,label,Nav,c.accent,222,1);
  }else c.text(120,124,first,Nav,c.accent,222,1);
 }
}

bool Graph::tableX(int index,double& x)const{
 if(kind==Sequence||kind==Fit){
  if(index<0||index>=count)return false;
  x=xs[index];
 }else if(oval()){
  int n=ovalRows();if(index<-n||index>n)return false;
  x=index==n?hi:index==-n?lo:origin+ys[0]*(double(index)/n);
 }else if(table){
  if(index<0||index>lastRow())return false;
  x=min(hi,lo+index*step);
 }else{
  if(index<-10000||index>10000)return false;
  x=index*step;
 }
 return isfinite(x);
}
void Graph::startTable(){
 if(kind==Sequence||kind==Fit){
  row=selected;
  if(kind==Fit&&action!=Trace){
   row=0;for(int i=1;i<count;i++)if(abs(xs[i]-t)<abs(xs[row]-t))row=i;
  }
 }else if(oval()){
  int n=ovalRows();row=int(round(clamp((t-origin)/ys[0],-1.,1.)*n));
 }else{
  double r=(t-(table?lo:0))/step;
  row=int(round(clamp(r,table?0.:-10000.,table?double(lastRow()):10000.)));
 }
}
void Graph::scrollTable(int direction){
 double x;
 if(tableX(row+direction,x))row+=direction;
}
bool Graph::traceRow(){
 double x;if(!tableX(row,x))return false;
 bool discrete=kind==Sequence||kind==Fit;
 double y=discrete?ys[row]:at(x,branch);
 if(!isfinite(y))return false;
 if(discrete)selected=row;
 t=cx=x;cy=y;
 changed=true;action=Trace;return true;
}
void Graph::drawTable(ui::Scene& c){
 c.text(10,11,"Value table",Nav,c.fg);c.text(230,11,"Enter = Trace",Mini,c.muted,111,2);
 int start=row-2;int cols=pair||kind==Implicit||kind==Fit?3:2;
 for(int j=0;j<cols;j++){
  int pos=(2*j+1)*120/cols;
  bool active=j==1+branch;
  Color co=!j?c.fg:active?c.accent:c.muted;
  const char* label=j==1?"f(x)":"g(x)";
  if(kind==Fit)label=j==1?"Data":"Fit";
  if(kind==Implicit)label=j==1?"y+":"y-";
  c.text(pos,30,!j?"x":label,Nav,co,74,1);
  for(int i=0;i<4;i++){
   int index=start+i;double x;if(!tableX(index,x))continue;
   int y=49+i*19;
   if(i==2&&!j)c.box(6,y-9,228,19,c.plate,5);
   double val=!j?x:j==1&&(kind==Fit||kind==Sequence)?ys[index]:at(x,j-1);
   char buf[28];shortnum(buf,sizeof buf,val);
   c.text(pos,y,buf,Mono,i==2?co:c.muted,240/cols-4,1);
  }
 }
 c.hint("Up/Down = Row    Esc = Graph");
}
}
