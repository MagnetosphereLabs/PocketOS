#include "CalcMath.h"
#include <cstdlib>
#include <new>
#include <initializer_list>
#include <cctype>

namespace calc86 {
namespace {
using namespace std;
constexpr int DEG=10, NODES=176, DEPTH=14, MAXCUT=24;
constexpr double PI=3.14159265358979323846, EUL=2.71828182845904523536;
inline bool near(double x,double y=0,double tol=1e-10){
    return isfinite(x)&&isfinite(y)&&fabs(x-y)<=tol*(1+fmax(fabs(x),fabs(y)));
}
inline bool eq(const char* a,const char* b){return !strcmp(a,b);}
template<class T> void exchange2(T& a,T& b){T c=a;a=b;b=c;}
bool variable(const char* s){return s&&s[0]>='a'&&s[0]<='z'&&s[0]!='e'&&!s[1];}

int parts(char* s,char** v,int cap,bool list=false){
    if(!s||!*s)return -1;
    if(list){
        int n=strlen(s);
        if(n<3||*s!='['||s[n-1]!=']')return -1;
        s[n-1]=0;++s;
    }
    int n=1,lev=0;v[0]=s;
    for(char* p=s;*p;p++){
        if(*p=='('||*p=='[')++lev;
        if(*p==')'||*p==']')--lev;
        if(lev<0||lev>DEPTH)return -1;
        if(!lev&&*p==','){
            if(n==cap||p==v[n-1]||!p[1])return -1;
            *p=0;v[n++]=p+1;
        }
    }
    return lev?-1:n;
}

bool fraction(double x,int& p,int& q,int maxq=10000){
    if(!isfinite(x)||fabs(x)>1e8)return false;
    double t=fabs(x);int a=1,b=0,c=0,d=1;
    for(int i=0;i<24;i++){
        double m=floor(t),v=a*m+c,w=b*m+d;
        if(v>1e9||w>maxq||!isfinite(v+w))return false;
        p=(x<0?-1:1)*int(v);q=int(w);
        if((p||x==0)&&near(x,double(p)/q,3e-13))return true;
        c=a;d=b;a=int(v);b=q;
        if(t==m)return false;
        t=1/(t-m);
    }
    return false;
}
struct Text {
    char s[160]{};
    int size() const {return strlen(s);}
    operator const char*()const{return s;}
    void add(const char* fmt,...){
        int n=size();va_list args;va_start(args,fmt);
        vsnprintf(s+n,sizeof s-n,fmt,args);va_end(args);
    }
    void num(double x,bool decimal=false){
        int p,q;
        if(!decimal&&fraction(x,p,q)){
            add("%d",p);if(q!=1)add("/%d",q);
        }else add("%.11g",x==0?0:x);
    }
    void term(double c,const char* v,int n=1,bool paren=false,bool start=false){
        if(!c)return;
        if(!start&&*s)add(c<0?" - ":" + ");else if(c<0)add("-");
        c=fabs(c);
        if(!n){num(c);return;}
        int p=0,q=1;
        if(fraction(c,p,q)){if(p!=1)add("%d",p);}
        else {num(c);q=1;}
        add(paren?"(%s)":"%s",v);
        if(n!=1)add("^%d",n);
        if(q>1)add("/%d",q);
    }
    void angle(double x,bool deg){
        int a,b;
        if(!deg&&fraction(x/PI,a,b,360)){
            if(x==0)add("0");else {if(x<0)add("-");if(abs(a)!=1)add("%d",abs(a));add("pi");if(b>1)add("/%d",b);}
        }else num(x);
    }
};
struct Poly {
    double c[DEG+1]{};
    int n=0;
    explicit Poly(double x=0){c[0]=x;if(!isfinite(x))n=-1;}
    static Poly linear(double a,double b){Poly p(b);p.c[1]=a;p.n=a?1:0;return p;}
    static Poly bad(){Poly p;p.n=-1;return p;}
    bool zero()const{return n==0&&c[0]==0;}
    void trim(){
        while(n>0&&!c[n])n--;
        for(int i=0;i<=n;i++)if(!isfinite(c[i])||fabs(c[i])>1e80){n=-1;return;}
    }
    double at(double x)const{double r=0;for(int i=n;i>=0;i--)r=r*x+c[i];return r;}
    void scale(double x){for(int i=0;i<=n;i++)c[i]*=x;trim();}
    void plus(const Poly& p,double x=1){
        if(n<0||p.n<0){n=-1;return;}
        if(n<p.n)n=p.n;
        for(int i=0;i<=p.n;i++){
            double d=p.c[i]*x,r=c[i]+d;
            c[i]=(fabs(r)<1e-14*fabs(d))?0:r;
        }
        trim();
    }
    void times(const Poly& p){
        if(n<0||p.n<0||n+p.n>DEG){n=-1;return;}
        Poly r;r.n=n+p.n;
        for(int i=0;i<=n;i++)for(int j=0;j<=p.n;j++)r.c[i+j]+=c[i]*p.c[j];
        r.trim();*this=r;
    }
    void power(double e){
        if(n<0||e<0||e>1000||floor(e)!=e||e*n>DEG){n=-1;return;}
        if(!n){c[0]=pow(c[0],e);trim();return;}
        Poly p=*this;*this=Poly(1);
        for(int i=0;i<int(e);i++)times(p);
    }
    Poly deriv()const{
        Poly p;p.n=n>0?n-1:n;
        for(int i=1;i<=n;i++)p.c[i-1]=i*c[i];
        return p;
    }

    Poly divide(const Poly& p){
        if(n<0||p.n<0||p.zero())return bad();
        Poly q;
        if(n>=p.n)q.n=n-p.n;
        while(n>=p.n&&!zero()){
            int m=n-p.n;
            double a=q.c[m]=c[n]/p.c[p.n];
            for(int i=0;i<p.n;i++){
                double t=a*p.c[i];c[i+m]-=t;
                if(fabs(c[i+m])<1e-12*fabs(t))c[i+m]=0;
            }
            c[n]=0;trim();
        }
        q.trim();return q;
    }
    void show(Text& s,const char* v)const{
        if(zero())s.add("0");
        for(int i=n;i>=0;i--)s.term(c[i],v,i,false,i==n);
    }
};
struct Rat {
    Poly a,b=Poly(1);
    void reduce(){if(b.n==0&&!b.zero()){a.scale(1/b.c[0]);b=Poly(1);}}
    bool ok()const{return a.n>=0&&b.n>=0&&!b.zero();}
    void combine(char op,Rat& r){
        if(op=='^'&&r.a.n==0&&r.b.n==0){
            double e=r.a.c[0]/r.b.c[0];
            if(e<0)exchange2(a,b);
            a.power(fabs(e));b.power(fabs(e));
        }else if(op=='+'||op=='-'){
            a.times(r.b);r.a.times(b);a.plus(r.a,op=='+'?1:-1);b.times(r.b);
        }else if(op=='*'||op=='/'){
            a.times(op=='*'?r.a:r.b);b.times(op=='*'?r.b:r.a);
        }else a.n=-1;
        reduce();
    }
};
struct Cuts {
    double x[MAXCUT]{};
    int n=0;
    bool full=false;
    void add(double v){
        if(!isfinite(v)){full=true;return;}
        int i=0;
        while(i<n&&x[i]<v)i++;
        if((i<n&&near(x[i],v))||(i&&near(x[i-1],v)))return;
        if(n>=MAXCUT){full=true;return;}
        for(int j=n;j>i;j--)x[j]=x[j-1];
        x[i]=v==0?0:v;n++;
    }
    void show(Text& t,bool decimal=false,const char* last=" or ")const{
        for(int i=0;i<n;i++){if(i)t.add("%s",i==n-1?last:", ");t.num(x[i],decimal);}
    }
};

bool zeros(const Poly& p,Cuts& out){
    if(p.n<=0)return p.n==0;
    Cuts r;Poly q;
    for(int k=1;k<=p.n;k++){
        if(aborted())return false;
        q=p;for(int j=k;j<p.n;j++)q=q.deriv();
        if(k==1){r.add(-q.c[0]/q.c[1]);continue;}
        if(k==2){
            r=Cuts();
            double a=q.c[2],b=q.c[1],c=q.c[0],d=b*b-4*a*c;
            if(fabs(d)<1e-14*b*b)d=0;
            if(d==0)r.add(-b/(2*a));
            if(d>0){double t=-.5*(b+copysign(sqrt(d),b));r.add(t/a);r.add(c/t);}
            continue;
        }
        double bound=1;
        for(int i=0;i<k;i++)bound=fmax(bound,1+fabs(q.c[i]/q.c[k]));
        if(!isfinite(bound)||bound>1e15)return false;
        Cuts next;

        if(q.c[0]==0)next.add(0);
        double lo=-bound,fl=q.at(lo);
        for(int i=0;i<=r.n;i++){
            double hi=i<r.n?r.x[i]:bound,fh=q.at(hi);
            if(hi<=-bound)continue;
            if(hi>bound){hi=bound;fh=q.at(hi);}
            double scale=0;
            for(int j=k;j>=0;j--)scale=scale*fabs(hi)+fabs(q.c[j]);
            if(fabs(fh)<=1e-13*scale){next.add(hi);fh=0;}
            if((fl<0&&fh>0)||(fl>0&&fh<0)){
                double a=lo,b=hi;
                for(int it=0;it<108;it++){
                    double m=(a+b)*.5,v=q.at(m);
                    if(!v||m==a||m==b){a=b=m;break;}
                    if((v<0)==(fl<0))a=m;else b=m;
                }
                next.add((a+b)*.5);
            }
            lo=hi;fl=fh;if(hi>=bound)break;
        }
        r=next;
    }
    for(int i=0;i<r.n;i++)out.add(r.x[i]);
    return !out.full&&!r.full;
}
enum Op : unsigned char {
    NUM=128,VAR,NEG,SQRT,ABS,LN,LG,EXP,SIN,COS,TAN,ASIN,ACOS,ATAN,SINH,COSH,TANH,CBRT,LOG1P
};
static const char* const fnames[]={"sqrt","abs","ln","log10","exp","sin","cos","tan","asin","acos","atan","sinh","cosh","tanh","cbrt","log1p"};
struct Node {
    double val;
    unsigned char op,l,r,first,dep,depth;
};
struct Rel {int a,b;char op;};
bool holds(double f,double g,char op,bool boundary=true){
    if(!isfinite(f)||!isfinite(g))return false;
    bool same=boundary?near(f,g,2e-9):f==g;
    switch(op){
        case '=':return same;
        case '!':return !same;
        case 'L':return f<g||same;
        case 'G':return f>g||same;
        case '<':return f<g&&!same;
        case '>':return f>g&&!same;
        default:return false;
    }
}
struct Engine {
    Answer& out;
    const Env& env;
    char src[160],cmd[24]{},*arg[12]{},var[3][2]={{'x',0},{'y',0},{'z',0}};
    int argc=0,n=0;
    bool bad=false;
    const char* cur=nullptr;
    Node nd[NODES]{};
    double values[NODES]{};
    Rat stack[DEPTH+2];
    Rel rel[8];
    int nr=0;
    Engine(Answer& a,const Env& e):out(a),env(e){}
    int id(char c)const{for(int i=0;i<3;i++)if(var[i][0]==c)return i;return 3;}
    int node(int op,int a=0,int b=0,double v=0){
        if(bad||n+1>=NODES){bad=true;return 0;}
        int k=++n;
        auto& t=nd[k];t.op=op;t.l=a;t.r=b;t.val=v;
        t.first=a?nd[a].first:k;
        t.dep=op==VAR?(1<<id(char(v))):(nd[a].dep|nd[b].dep);
        t.depth=1+(nd[a].depth>nd[b].depth?nd[a].depth:nd[b].depth);
        if(t.depth>DEPTH){bad=true;return 0;}
        return k;
    }
    int read(int minprec=0,int depth=0){
        if(depth>=DEPTH||bad){bad=true;return 0;}
        int a=0;char c=*cur;
        if(c=='+'||c=='-'){
            ++cur;a=read(3,depth+1);if(c=='-')a=node(NEG,a);
        }else if(c=='('){
            ++cur;a=read(0,depth+1);
            if(*cur!=')'){bad=true;return 0;}++cur;
        }else if(isdigit(c)||c=='.'){
            char* e=nullptr;double d=strtod(cur,&e);
            if(e==cur||!isfinite(d)){bad=true;return 0;}
            cur=e;a=node(NUM,0,0,d);
        }else if(isalpha(c)){
            const char* begin=cur++;
            while(isalpha(*cur))++cur;
            if(cur-begin==3&&!strncmp(begin,"log",3)){
                if(!strncmp(cur,"10",2)||!strncmp(cur,"1p",2))cur+=2;
            }
            if(cur-begin==1&&c!='e')a=node(VAR,0,0,c);
            else if(cur-begin==1)a=node(NUM,0,0,EUL);
            else if(cur-begin==2&&!strncmp(begin,"pi",2))a=node(NUM,0,0,PI);
            else if(cur-begin==3&&!strncmp(begin,"ans",3))a=node(NUM,0,0,env.ans);
            else{
                int op=SQRT;
                while(op<=LOG1P&&(int(strlen(fnames[op-SQRT]))!=cur-begin||strncmp(begin,fnames[op-SQRT],cur-begin)))op++;
                if(op>LOG1P||*cur!='('){bad=true;return 0;}
                ++cur;a=read(0,depth+1);
                if(*cur!=')'){bad=true;return 0;}++cur;
                a=node(op,a);
            }
        }else{bad=true;return 0;}
        while(!bad){
            c=*cur;bool implied=c=='('||isalpha(c);
            int prec=c=='^'?4:(c=='*'||c=='/'||implied)?2:(c=='+'||c=='-')?1:-1;
            if(prec<minprec)break;
            if(implied)c='*';else ++cur;
            int b=read(prec+(c!='^'),depth+1);a=node(c,a,b);
        }
        return a;
    }
    int parse(const char* s){
        if(!s||!*s){bad=true;return 0;}
        cur=s;int a=read();if(*cur)bad=true;
        return bad?0:a;
    }
    double apply(int op,double a,double b)const{
        double rad=env.degrees?PI/180:1;
        switch(op){
        case '+':return a+b;case '-':return a-b;case '*':return a*b;
        case '/':return b?a/b:NAN;case '^':return pow(a,b);case NEG:return -a;
        case SQRT:return sqrt(a);case CBRT:return cbrt(a);case ABS:return fabs(a);
        case LN:return log(a);case LG:return log10(a);case EXP:return exp(a);case LOG1P:return log1p(a);
        case SIN:return sin(rad*a);case COS:return cos(rad*a);case TAN:return fabs(cos(rad*a))<1e-14?NAN:tan(rad*a);
        case ASIN:return asin(a)/rad;case ACOS:return acos(a)/rad;case ATAN:return atan(a)/rad;
        case SINH:return sinh(a);case COSH:return cosh(a);case TANH:return tanh(a);
        default:return NAN;
        }
    }
    double at(int k,double x=0,double y=0,double z=0){
        if(!k)return NAN;
        for(int i=nd[k].first;i<=k;i++){
            Node& t=nd[i];
            if(t.op==NUM)values[i]=t.val;
            else if(t.op==VAR)values[i]=t.dep==1?x:t.dep==2?y:t.dep==4?z:NAN;
            else values[i]=apply(t.op,values[t.l],values[t.r]);
        }
        return values[k];
    }
    double fixed(const char* s){
        int mark=n,k=parse(s);
        double a=nd[k].dep?NAN:at(k);n=mark;
        if(!isfinite(a))bad=true;
        return a;
    }
    bool interval(char* s,double& lo,double& hi){
        char* a[2];if(parts(s,a,2,true)!=2)return false;
        lo=fixed(a[0]);hi=fixed(a[1]);return !bad&&lo<=hi;
    }

    Rat rat(int k,const Poly* map=nullptr){
        int j=0;
        for(int i=nd[k].first;i<=k&&k;i++){
            Node& t=nd[i];
            if(!t.l){
                if(j>=DEPTH+2)break;
                if(t.op==NUM)stack[j].a=Poly(t.val);
                else if(map&&t.dep<8)stack[j].a=map[id(char(t.val))];
                else if(t.dep==1)stack[j].a=Poly::linear(1,0);
                else break;
                stack[j++].b=Poly(1);
            }else if(j<1||(t.r&&j<2))break;
            else if(t.op==NEG)stack[j-1].a.scale(-1);
            else if(t.r){j--;stack[j-1].combine(t.op,stack[j]);}
            else if(!t.dep)stack[j-1].a=Poly(at(i));
            else break;
            if(!stack[j-1].ok())break;
            if(i==k)return stack[0];
        }
        Rat r;r.a.n=-1;return r;
    }
    Poly poly(int k,const Poly* map=nullptr){
        Rat r=rat(k,map);
        if(!r.ok()||r.b.n)return Poly::bad();
        return r.a;
    }

    bool poles(int k,Cuts& cuts){
        for(int i=nd[k].first;i<=k;i++){
            Node f=nd[i];
            if(f.op!='/'&&!(f.op=='^'&&!nd[f.r].dep&&at(f.r)<0))continue;
            int base=f.op=='/'?f.r:f.l;
            if(!nd[base].dep)continue;
            Rat den=rat(base);
            if(!den.ok()||den.a.zero()||!zeros(den.a,cuts))return false;
        }
        return !cuts.full;
    }
    bool relations(char* s){
        char* line[8];int count=1;line[0]=s;
        if(*s=='[')count=parts(s,line,8,true);
        if(count<1)return false;
        for(int i=0;i<count;i++){
            int a=0;char op=0;
            char* begin=line[i];
            for(char* p=begin;;p++){
                if(*p&&*p!='='&&*p!='>'&&*p!='<'&&*p!='!')continue;
                if(*p=='!'&&p[1]!='=')return false;
                char c=*p;*p=0;
                int b=parse(begin);if(!b||nr>=8)return false;
                if(a)rel[nr++]={a,b,op};
                if(!c){if(!a)return false;break;}
                a=b;op=c;
                if(c!='='&&p[1]=='='){op=c=='<'?'L':c=='>'?'G':'!';++p;}
                begin=p+1;
            }
        }
        return !bad;
    }
    bool fail(const char* hint="Try a smaller expression or a numeric interval."){
        return out.fail(bad?"Check syntax or size":"Outside solver limits",hint);
    }
    bool done(const Text& t,const char* title,const char* detail=""){
        if(t.size()>=159)return out.fail("Result too long","Split the calculation into smaller parts.");
        out.set(t,title,detail);out.step("Result",t);return true;
    }
    bool scalar(double x,const char* title,bool approximate=false,const char* detail=""){
        if(!isfinite(x))return out.fail("Undefined","Check the function domain.");
        Text t;t.num(x,approximate);
        out.number=x;out.approx=approximate;
        if(!approximate&&strchr(t,'/'))snprintf(out.decimal,sizeof out.decimal,"%.11g",x);
        return done(t,title,detail);
    }
    bool answer(const char* value,const char* title,const char* detail=""){
        out.set(value,title,detail);out.step("Result",value,detail);return true;
    }
    bool run(const char*);
    bool algebra();
    bool solve();
    bool system(int);
    bool parameter(Rel&);
    bool trig(Rel&,int,int);
    bool boundaries(Rel&,Cuts&,Cuts&,Poly&,bool);
    bool calculus();
    bool numeric();
    bool newton(int);
    bool ode();
    bool interpolate();
    bool simplify(int);
    bool integral(int,const Poly&);
    bool series(int);
    bool extreme(int,double,double,bool);
    bool quadrature(int,double,double);
    bool search(int,double,double,bool);
    int deriv(int,int);
    int op(int,int,int=0);
    int num(double x){return node(NUM,0,0,x);}
    void render(int,Text&,int=0);
};
#include "CalcSolverAlgebra.inc"
#include "CalcSolverRelations.inc"
#include "CalcSolverCalculus.inc"
#include "CalcSolverNumeric.inc"

bool Engine::run(const char* input){
    int k=0;
    for(;*input;input++){
        if(isspace((unsigned char)*input))continue;
        if(k>=159||(unsigned char)*input>127)return out.fail("Check input length");
        src[k++]=tolower((unsigned char)*input);
    }
    src[k]=0;
    char* par=strchr(src,'(');
    if(par&&par-src<23&&k&&src[k-1]==')'){
        memcpy(cmd,src,par-src);
        if(!strcmp(cmd,"solve")||!strcmp(cmd,"nsolve")||!strpbrk(src,"=<>")||!strcmp(cmd,"implicitdiff")){
            src[k-1]=0;argc=parts(par+1,arg,12);if(argc<1)return fail();
        }
    }
    if(!argc){copy(cmd,"solve");arg[0]=src;argc=1;}
    if(eq(cmd,"solve")||eq(cmd,"nsolve"))return solve();
    if(argc>=2&&variable(arg[1]))var[0][0]=arg[1][0];
    if(eq(cmd,"factor")||eq(cmd,"expand")||eq(cmd,"collect")||eq(cmd,"completesquare")||
       eq(cmd,"simplify")||eq(cmd,"rationalize")||eq(cmd,"apart")||eq(cmd,"divrem")||eq(cmd,"coeff")||eq(cmd,"substitute"))
        return algebra();
    if(eq(cmd,"diff")||eq(cmd,"implicitdiff")||eq(cmd,"integrate")||eq(cmd,"tangent")||
       eq(cmd,"sum")||eq(cmd,"taylor")||eq(cmd,"limit"))return calculus();
    return numeric();
}
}
bool solver(const char* input,Answer& out,const Env& env){
    if(!input||!*input)return false;
    char name[24]{};int i=0;
    const char* p=input;while(*p==' ')++p;
    while(i<23&&isalnum((unsigned char)*p))name[i++]=tolower((unsigned char)*p++);
    while(*p==' ')++p;
    static const char* const commands[]={
        "factor","expand","collect","completesquare","simplify","rationalize","apart","divrem",
        "coeff","substitute","solve","diff","implicitdiff","tangent","integrate","limit","taylor",
        "sum","root","roots","minimum","maximum","ndiff","nintegrate","polyinterp","nsolve","euler","rk4"
    };
    bool handle=false;
    if(*p=='(')for(auto c:commands)if(eq(name,c)){handle=true;break;}
    if(!handle&&(!strpbrk(input,"<>=")||strchr(input,':')||strchr(input,',')))return false;
    if(eq(name,"sum")&&!strstr(input,"inf"))return false;
    if(eq(name,"roots")&&!strchr(input,'['))return false;
    if(aborted())return out.fail("Cancelled");
    auto* eng=new(nothrow) Engine(out,env);
    if(!eng)return out.fail("Solver needs memory","Close other apps and retry.");
    bool ok=eng->run(input);delete eng;
    if(aborted())return out.fail("Cancelled");
    return ok;
}
}
