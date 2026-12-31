#include "CalcCore.h"
#include <algorithm>
#include <cctype>
#include <cfloat>
#include <cstdlib>
#include <memory>
#include <new>

namespace calc86 {
namespace {
constexpr double Pi=3.14159265358979323846;
constexpr int MaxList=64, MaxSide=8, MaxTerms=4096;
using std::isfinite;

template<size_t N> __attribute__((format(printf,2,3)))
bool put(char (&dst)[N], const char* fmt,...) {
    va_list args;
    va_start(args,fmt);
    int n=vsnprintf(dst,N,fmt,args);
    va_end(args);
    return n>=0 && size_t(n)<N;
}
template<size_t N> bool append(char (&dst)[N],const char* s) {
    size_t a=strlen(dst), b=strlen(s);
    if(a+b>=N) return false;
    memcpy(dst+a,s,b+1);
    return true;
}
bool tooLong(Answer& out) {
    return out.fail("Result too long","Use a shorter list or a smaller matrix.");
}
bool overflow(Answer& out) {
    return out.fail("Out of range","Reduce the input size or check the argument domain.");
}
bool badArgs(Answer& out) {
    return out.fail("Check arguments","Check the number and order of arguments. Use commas between values.");
}
bool memory(Answer& out) {
    return out.fail("Low memory","Close another app and try again.");
}
bool integer(double x,double lo=-9007199254740991.,double hi=9007199254740991.) {
    return x>=lo && x<=hi && floor(x)==x;
}
bool near(double x,double y) {
    return isfinite(x) && isfinite(y) && fabs(x-y)<=fabs(y)*(64*DBL_EPSILON);
}

bool rational(double x,int& p,int& q,int limit=4096) {
    if(!isfinite(x) || fabs(x)>1e8) return false;
    double v=fabs(x);
    int a=0,b=1,c=1,d=0;
    for(int i=0;i<24;++i) {
        double k=floor(v), m=a+k*c, n=b+k*d;
        if(n>limit || m>1e8) break;
        a=c; b=d; c=int(m); d=int(n);
        if(near(fabs(x),m/n)) {
            p=x<0?-c:c; q=d;
            return true;
        }
        if(v==k) break;
        v=1/(v-k);
    }
    return false;
}
enum Style { Decimal, Fraction, Symbolic };
template<size_t N> bool fmtNumber(char (&dst)[N],double x,Style style=Fraction,int digits=10) {
    if(!isfinite(x)) return false;
    int p,q;
    if(style!=Decimal && rational(x,p,q))
        return q==1?put(dst,"%d",p):put(dst,"%d/%d",p,q);
    if(style==Symbolic) {
        const char* sign=x<0?"-":"";
        double v=fabs(x);
        if(rational(v/Pi,p,q,180) && p<=360) {
            char mul[16]="", div[16]="";
            if(p!=1) put(mul,"%d*",p);
            if(q!=1) put(div,"/%d",q);
            return put(dst,"%s%spi%s",sign,mul,div);
        }
        if(v>1e-6 && v<100 && rational(v*v,p,q,256) && p<=1024) {
            int r=p*q, k=1;
            for(int f=2;f*f<=r;++f)
                while(r%(f*f)==0) { r/=f*f; k*=f; }
            if(r>1 && r<=255 && rational(double(k)/q,p,q,256)) {
                char mul[16]="",div[16]="";
                if(p!=1) put(mul,"%d*",p);
                if(q!=1) put(div,"/%d",q);
                return put(dst,"%s%ssqrt(%d)%s",sign,mul,r,div);
            }
        }
    }
    return put(dst,"%.*g",digits,x==0?0.:x);
}
bool scalar(Answer& out,double value,const char* title,const char* note="",Style style=Fraction) {
    if(!isfinite(value)) return overflow(out);
    char text[48],dec[48];
    fmtNumber(text,value,style,12);
    fmtNumber(dec,value,Decimal,12);
    out.set(text,title,note);
    out.number=value;
    if(strcmp(text,dec)) copy(out.decimal,dec);
    else out.approx=!integer(value) && !near(value,round(value));
    return true;
}
bool direction(Answer& out,double radians,const Env& env,const char* note) {
    if(!isfinite(radians)) return overflow(out);
    double angle=env.degrees?radians*180/Pi:radians;
    scalar(out,angle,"Angle",note,Symbolic);
    append(out.value,env.degrees?" deg":" rad");
    if(*out.decimal) append(out.decimal,env.degrees?" deg":" rad");
    return true;
}
char* trim(char* s) {
    while(isspace((unsigned char)*s)) ++s;
    char* end=s+strlen(s);
    while(end>s && isspace((unsigned char)end[-1])) *--end=0;
    return s;
}
bool equal(const char* p,const char* q) {
    while(*p && *q && tolower((unsigned char)*p)==tolower((unsigned char)*q)) { ++p; ++q; }
    return *p==*q;
}

char* nextItem(char*& p) {
    if(!p) return nullptr;
    char* first=p;
    int depth=0;
    while(*p) {
        if(*p=='(' || *p=='[') ++depth;
        if(*p==')' || *p==']') --depth;
        if(depth<0) return nullptr;
        if(*p==',' && !depth) { *p++=0; return trim(first); }
        ++p;
    }
    p=nullptr;
    return depth?nullptr:trim(first);
}
char* unbox(char* p,char open='[',char close=']') {
    size_t n=strlen(p);
    if(n<2 || *p!=open || p[n-1]!=close) return nullptr;
    p[n-1]=0;
    return trim(p+1);
}

__attribute__((noinline)) double constant(const char* s,const Env& env) {
    Program p;
    return p.compile(s,env) && !p.vars?p.run():NAN;
}
__attribute__((noinline)) bool needsComplex(const char* s,const Env& env) {
    Program p;
    return p.compile(s,env) && !p.vars && !isfinite(p.run());
}
struct Request {
    const Env& env;
    Answer& out;
    const char* name;
    int n=0;
    char* arg[16];
    bool is(const char* s) const { return equal(name,s); }
    bool split(char* p) {
        while(p && n<int(sizeof(arg)/sizeof(*arg))) {
            char* s=nextItem(p);
            if(!s || !*s) return false;
            arg[n++]=s;
        }
        return !p;
    }
    double num(int i) const {
        return i<n?constant(arg[i],env):NAN;
    }
    bool numbers(double* a,int max) const {
        if(n>max) return false;
        for(int i=0;i<n;++i) if(!isfinite(a[i]=num(i))) return false;
        return true;
    }
};

struct Grid {
    int rows=0, cols=1;
    bool vector=true;
    double v[MaxList];
    double& at(int i,int j) { return v[i*cols+j]; }
    int size() const { return rows*cols; }
    bool parse(char* s,const Env& env) {
        char* p=unbox(s);
        if(!p) return false;
        if(!*p) return true;
        vector=*p!='[';
        int count=0;
        while(p) {
            char* item=nextItem(p);
            if(!item || !*item) return false;
            char* row=vector?item:unbox(item);
            if(!row) return false;
            int first=count;
            while(row) {
                char* val=vector?row:nextItem(row);
                if(vector) row=nullptr;
                if(!val || !*val || count>=MaxList || !isfinite(v[count++]=constant(val,env))) return false;
            }
            if(rows && cols!=count-first) return false;
            cols=count-first;
            ++rows;
            if(!vector && (rows>MaxSide || cols>MaxSide)) return false;
        }
        return true;
    }
    template<size_t N> bool show(char (&dst)[N],Style style,bool set=false,int digits=9) const {
        copy(dst,set?"{":"[");
        for(int i=0;i<rows;++i) {
            if(i && !append(dst,", ")) return false;
            if(!vector && !append(dst,"[")) return false;
            for(int j=0;j<cols;++j) {
                char text[48];
                if(j && !append(dst,", ")) return false;
                if(!fmtNumber(text,v[i*cols+j],style,digits) || !append(dst,text)) return false;
            }
            if(!vector && !append(dst,"]")) return false;
        }
        return append(dst,set?"}":"]");
    }
    bool result(Answer& out,const char* title,const char* detail="",Style style=Fraction,bool set=false) const {
        for(int i=0;i<size();++i) if(!isfinite(v[i])) return overflow(out);
        out.set("",title,detail);
        if(!show(out.value,style,set)) return tooLong(out);
        if(style!=Decimal && (!show(out.decimal,Decimal,set) || !strcmp(out.value,out.decimal)))
            out.decimal[0]=0;
        return true;
    }
};
struct Workspace { Grid a,b,c; };
using Scratch=std::unique_ptr<Workspace>;
bool parseGrid(const Request& r,Grid& a,int pos=0,bool list=true,bool empty=false) {
    if(pos>=r.n || !a.parse(r.arg[pos],r.env) || (list && !a.vector) || (!a.rows && !empty)) {
        r.out.fail(list?"Check list":"Check matrix",list?
            "Use [a,b,...] with up to 64 finite values.":"Use equal rows, e.g. [[1,2],[3,4]]. Maximum 8 by 8.");
        return false;
    }
    return true;
}
bool pairSize(Answer& out) {
    return out.fail("Lengths differ","Use two lists with the same number of values.");
}
double dot(const Grid& a,const Grid& b) {
    double total=0;
    for(int i=0;i<a.rows;++i) total+=a.v[i]*b.v[i];
    return total;
}
double length(const Grid& a) {
    double v=0;
    for(int i=0;i<a.rows;++i) v=hypot(v,a.v[i]);
    return v;
}
bool vectors(const Request& r,Workspace& w) {
    Answer& o=r.out;
    Grid &a=w.a,&b=w.b,&c=w.c;
    if(r.n!=(r.is("norm")?1:2)) return badArgs(o);
    if(!parseGrid(r,a)) return true;
    if(r.is("norm")) {
        o.step("Length","sqrt(sum(v_i^2))","Combine components by the Pythagorean theorem.");
        return scalar(o,length(a),"Vector norm","Euclidean length",Symbolic);
    }
    if(!parseGrid(r,b,1)) return true;
    if(a.rows!=b.rows) return pairSize(o);
    if(r.is("dot")) {
        o.step("Dot product","sum(a_i*b_i)","Multiply corresponding components and add.");
        return scalar(o,dot(a,b),"Dot product");
    }
    c.rows=a.rows;
    if(r.is("cross")) {
        if(a.rows!=3) return o.fail("Need 3 dimensions","Use cross([a,b,c],[d,e,f]).");
        for(int i=0;i<3;++i) {
            int j=(i+1)%3,k=(i+2)%3;
            c.v[i]=a.v[j]*b.v[k]-a.v[k]*b.v[j];
        }
        o.step("Cyclic minors","c1 = a2*b3 - a3*b2","Advance indices cyclically for the next two components.");
        return c.result(o,"Cross product","Perpendicular to both input vectors.");
    }
    double m=length(a),n=length(b);
    if(!n || (r.is("angle") && !m)) return o.fail("Zero vector","A zero vector has no direction.");
    if(!isfinite(m) || !isfinite(n)) return overflow(o);
    for(int i=0;i<b.rows;++i) b.v[i]/=n;
    if(r.is("angle")) {

        double sum=0,diff=0;
        for(int i=0;i<a.rows;++i) {
            sum=hypot(sum,a.v[i]/m+b.v[i]);
            diff=hypot(diff,a.v[i]/m-b.v[i]);
        }
        o.step("Normalize","u = a/|a|, v = b/|b|","Measure direction independently of vector length.");
        o.step("Half-angle","2*atan2(|u-v|,|u+v|)","Use the chord lengths on the unit circle.");
        return direction(o,2*atan2(diff,sum),r.env,"Smaller angle between the vectors.");
    }
    double scale=dot(a,b);
    for(int i=0;i<c.rows;++i) c.v[i]=b.v[i]*scale;
    o.step("Unit direction","u = b/|b|","Normalize the second vector.");
    o.step("Project","(a dot u)*u","Keep the component along u.");
    return c.result(o,"Projection");
}

bool leastSquares(Grid& a,Grid& b,Grid& solution,double& rss) {
    if(a.rows<a.cols || b.rows!=a.rows) return false;
    int n=a.cols;
    solution.rows=n;
    for(int j=0;j<n;++j) {
        double norm=0;
        for(int i=0;i<a.rows;++i) norm=hypot(norm,a.at(i,j));
        for(int i=j+1;i<a.rows;++i) {
            double x=a.at(j,j),y=a.at(i,j);
            if(!y) continue;
            double mag=hypot(x,y), c=x/mag, s=y/mag;
            auto rotate=[&](double& u,double& v) {
                double t=c*u+s*v;
                v=c*v-s*u; u=t;
            };
            for(int k=j;k<n;++k) rotate(a.at(j,k),a.at(i,k));
            rotate(b.v[j],b.v[i]);
        }
        if(!isfinite(norm) || fabs(a.at(j,j))<=norm*1e-12) return false;
    }
    for(int i=n-1;i>=0;--i) {
        double t=b.v[i];
        for(int j=i+1;j<n;++j) t-=a.at(i,j)*solution.v[j];
        solution.v[i]=t/a.at(i,i);
        if(!isfinite(solution.v[i])) return false;
    }
    rss=0;
    for(int i=n;i<a.rows;++i) rss+=b.v[i]*b.v[i];
    return isfinite(rss);
}
bool eigenvalues(Answer&,Grid&,Grid&);
bool matrices(const Request& r,Workspace& w) {
    Grid &a=w.a,&b=w.b,&c=w.c;
    Answer& o=r.out;
    bool product=r.is("*"), add=r.is("+"), subtract=r.is("-");
    if(r.n!=((product || add || subtract || r.is("/") || r.is("lstsq"))?2:1)) return badArgs(o);
    if(!parseGrid(r,a,0,false)) return true;
    if((product && *r.arg[1]!='[') || r.is("/")) {
        double scale=r.num(1);
        bool divide=r.is("/");
        if(!isfinite(scale)) return badArgs(o);
        if(divide && !scale) return o.fail("Undefined","Cannot divide a matrix by zero.");
        for(int i=0;i<a.size();++i) a.v[i]=divide?a.v[i]/scale:a.v[i]*scale;
        o.step("Scale entries",divide?"B[i,j] = A[i,j]/k":"B[i,j] = k*A[i,j]","Apply the same factor to each entry.");
        return a.result(o,a.vector?"Scaled vector":"Scaled matrix");
    }
    if(product || add || subtract) {
        if(!parseGrid(r,b,1,false)) return true;
        if(add || subtract) {
            if(a.vector!=b.vector || a.rows!=b.rows || a.cols!=b.cols)
                return o.fail("Shapes differ","Use two arrays of the same size.");
            for(int i=0;i<a.size();++i) a.v[i]+=subtract?-b.v[i]:b.v[i];
            return a.result(o,add?"Sum":"Difference","Combine the corresponding entries.");
        }
        if(a.vector && b.vector) {
            if(a.rows!=b.rows) return pairSize(o);
            return scalar(o,dot(a,b),"Dot product","Multiply matching entries and add.");
        }
        if(a.vector) { a.cols=a.rows; a.rows=1; }
        if(a.cols!=b.rows) return o.fail("Shapes differ","Columns on the left must match rows on the right.");
        c.rows=a.rows; c.cols=b.cols;
        c.vector=a.vector || b.vector;
        for(int i=0;i<a.rows;++i) for(int j=0;j<b.cols;++j) {
            double t=0;
            for(int k=0;k<a.cols;++k) t+=a.at(i,k)*b.at(k,j);
            c.at(i,j)=t;
        }
        if(a.vector) { c.rows=c.cols; c.cols=1; }
        o.step("Row times column","C[i,j] = sum(A[i,k]*B[k,j])","Repeat the dot product for each output entry.");
        return c.result(o,"Matrix product",b.vector?"The vector on the right acts as a column.":"");
    }
    if(r.is("transpose")) {
        b.vector=false; b.cols=a.rows; b.rows=a.cols;
        if(b.cols>MaxSide) return o.fail("Too many columns","Use a vector of up to 8 entries.");
        for(int i=0;i<a.rows;++i) for(int j=0;j<a.cols;++j) b.at(j,i)=a.at(i,j);
        o.step("Swap indices","B[j,i] = A[i,j]","Every column becomes a row.");
        return b.result(o,"Transpose");
    }
    if(a.vector) return o.fail("Need a matrix","Enclose each row in brackets.");
    char text[88];
    if(r.is("lstsq")) {
        if(!parseGrid(r,b,1)) return true;
        if(a.rows!=b.rows || a.cols>a.rows)
            return o.fail("Check dimensions","Use one target per row and at least as many rows as columns.");
        double rss;
        if(!leastSquares(a,b,c,rss))
            return o.fail("Rank deficient","The columns must be independent for a unique fit.");
        o.step("QR decomposition","A = Q R","Rotate each column to zero out entries below its diagonal.");
        o.step("Back substitution","R x = Q^T b","Solve the triangular system from last row to first.");
        put(text,"Sum of squared residuals = %.8g",rss);
        return c.result(o,"Least squares",text);
    }
    bool inverse=r.is("inv"), determinant=r.is("det");
    if((inverse || determinant || r.is("eig")) && a.rows!=a.cols)
        return o.fail("Need a square matrix","Rows and columns must have equal counts.");
    if(r.is("eig")) return eigenvalues(o,a,b);

    double scales[MaxSide]={},det=1;
    if(inverse) {
        b.rows=b.cols=a.rows; b.vector=false;
        for(int i=0;i<a.rows;++i) for(int j=0;j<a.cols;++j) b.at(i,j)=i==j;
        o.step("Augment with identity","[A | I] -> [I | A^-1]","Perform each operation on both halves.");
    }
    for(int i=0;i<a.rows;++i) for(int j=0;j<a.cols;++j)
        scales[i]=std::max(scales[i],fabs(a.at(i,j)));
    int rank=0;
    bool unstable=false;
    for(int j=0;j<a.cols && rank<a.rows;++j) {
        if(aborted()) return o.fail("Cancelled");
        int pivot=-1;
        double best=0;
        for(int i=rank;i<a.rows;++i) {
            double t=scales[i]?fabs(a.at(i,j))/scales[i]:0;
            if(t>best) { pivot=i; best=t; }
        }
        if(best<=32*DBL_EPSILON) {
            if(best>0) unstable=true;
            for(int i=rank;i<a.rows;++i) a.at(i,j)=0;
            continue;
        }
        if(best<1e-11) unstable=true;
        if(rank!=pivot) {
            for(int k=0;k<a.cols;++k) std::swap(a.at(rank,k),a.at(pivot,k));
            if(inverse) for(int k=0;k<b.cols;++k) std::swap(b.at(rank,k),b.at(pivot,k));
            std::swap(scales[rank],scales[pivot]);
            det=-det;
            put(text,"R%d <-> R%d",rank+1,pivot+1);
            o.step("Swap rows",text,"Choose a large pivot relative to its row scale.");
        }
        double d=a.at(rank,j);
        det*=d;
        for(int k=j;k<a.cols;++k) a.at(rank,k)/=d;
        if(inverse) for(int k=0;k<b.cols;++k) b.at(rank,k)/=d;
        if(d!=1) {
            put(text,"R%d / %.8g",rank+1,d);
            o.step("Normalize pivot",text,"Divide this row by its leading value.");
        }
        for(int i=0;i<a.rows;++i) if(i!=rank) {
            double m=a.at(i,j);
            if(!m) continue;
            for(int k=j;k<a.cols;++k) a.at(i,k)-=m*a.at(rank,k);
            if(inverse) for(int k=0;k<b.cols;++k) b.at(i,k)-=m*b.at(rank,k);
            put(text,"R%d <- R%d %c %.8g R%d",i+1,i+1,m<0?'+':'-',fabs(m),rank+1);
            o.step("Clear column",text,"Cancel the entry in the pivot column.");
        }
        ++rank;
    }
    for(int i=0;i<a.size();++i) if(!isfinite(a.v[i])) return overflow(o);
    if(inverse && rank<a.rows) {
        if(unstable) return o.fail("Nearly singular","Cannot establish a stable inverse. Try rescaling the rows.");
        put(text,"Rank %d of %d. At least one row depends on the others.",rank,a.rows);
        return o.fail("No inverse",text);
    }
    if(unstable) return o.fail("Ill-conditioned","A pivot is near roundoff. Rescale the rows or columns.");
    if(inverse) return b.result(o,"Inverse","The right half after reduction gives A^-1.");
    if(determinant) {
        if(rank==a.rows && det==0) return overflow(o);
        return scalar(o,rank==a.rows?det:0,"Determinant",
            rank==a.rows?"Product of pivots with a sign flip for each swap.":"A missing pivot makes the determinant zero.");
    }
    if(r.is("rank")) return scalar(o,rank,"Rank","Count the independent pivot rows.");
    return a.result(o,"Reduced row echelon","Leading entries are 1 and the rest of each pivot column is zero.");
}

constexpr double tiny=1e-280;
double nonzero(double x) { return fabs(x)<tiny?copysign(tiny,x):x; }
double betaI(double a,double b,double x) {
    if(x<=0) return 0;
    if(x>=1) return 1;
    bool reflect=x>(a+1)/(a+b+2);
    if(reflect) { x=1-x; std::swap(a,b); }
    double prefactor=exp(lgamma(a+b)-lgamma(a)-lgamma(b)+a*log(x)+b*log1p(-x))/a;
    double c=1, d=1/nonzero(1-(a+b)*x/(a+1)), h=d;
    for(int k=1;k<=160;++k) {
        double t=a+2*k;
        double coeff=k*(b-k)*x/((t-1)*t);
        d=1/nonzero(1+coeff*d); c=nonzero(1+coeff/c);
        h*=d*c;
        coeff=-(a+k)*(a+b+k)*x/(t*(t+1));
        d=1/nonzero(1+coeff*d); c=nonzero(1+coeff/c);
        h*=c*d;
        if(fabs(c*d-1)<2e-14) return reflect?1-prefactor*h:prefactor*h;
    }
    return NAN;
}
double gammaQ(double a,double x) {
    if(x==0) return 1;
    double leading=exp(a*log(x)-x-lgamma(a));
    if(x<a+1) {
        double v=1/a,total=v;
        for(int k=1;k<=512;++k) {
            v*=x/(a+k);
            total+=v;
            if(v<1e-14*total) return 1-leading*total;
        }
    } else {
        double b=x+1-a,c=1/tiny,d=1/b,h=d;
        for(int k=1;k<=256;++k) {
            double q=k*(a-k);
            b+=2; d=1/nonzero(b+q*d); c=nonzero(b+q/c); h*=c*d;
            if(fabs(c*d-1)<2e-14) return leading*h;
        }
    }
    return NAN;
}
double normalTail(double x) { return .5*erfc(x*sqrt(.5)); }

double quantile(double p,double df=0) {
    if(!(p>0 && p<1)) return NAN;
    if(p==.5) return 0;
    double alpha=std::min(p,1-p),lo=0,hi=1;
    auto tail=[df](double x) {
        if(!df) return normalTail(x);
        double r=x*x/df;
        return r<1?.5*(1-betaI(.5,df/2,r/(1+r))):.5*betaI(df/2,.5,1/(1+r));
    };
    while(hi<=1e50 && tail(hi)>alpha) { lo=hi; hi*=2; }
    if(hi>1e50) return NAN;
    for(int i=0;i<58;++i) {
        if(aborted()) return NAN;
        double x=(lo+hi)/2, prob=tail(x);
        if(!isfinite(prob)) return NAN;
        if(prob>alpha) lo=x; else hi=x;
    }
    return (p>.5?1:-1)*(lo+hi)/2;
}
double logChoose(double n,double k) {
    return lgamma(n+1)-lgamma(k+1)-lgamma(n-k+1);
}
bool probability(const Request& r) {
    Answer& o=r.out;
    double v[4]={};
    if(!r.n || !r.numbers(v,4)) return badArgs(o);
    double a=v[0],b=v[1],c=v[2],d=v[3],p=NAN;
    char text[90];
    auto prob=[](double x) {return x>=0 && x<=1;};
    auto count=[](double x) {return integer(x,0,1000000);};
    auto df=[](double x) {return x>0 && x<=1e6;};
    auto domain=[&](const char* msg){ return o.fail("Check range",msg); };
    const char* title="Probability";
    if(r.is("zscore")) {
        if(r.n!=3 || c<=0) return domain("Use zscore(value,mean,sd) with sd > 0.");
        o.step("Standardize","(x - mean)/sd","Measure distance from the mean in standard deviations.");
        return scalar(o,(a-b)/c,"Z-score");
    }
    if(r.is("binompdf") || r.is("binomcdf")) {
        if(r.n!=3 || !count(a) || !prob(b) || !count(c))
            return domain("Use (n,p,k) with nonnegative counts and probability from 0 to 1.");
        if(r.is("binompdf")) {
            o.step("Exactly k","C(n,k)*p^k*(1-p)^(n-k)","Count the orders with k successes.");
            p=c>a?0:b==0?(c==0):b==1?(c==a):exp(logChoose(a,c)+c*log(b)+(a-c)*log1p(-b));
        } else {
            o.step("At most k","P(X <= k) = I_(1-p)(n-k,k+1)","Sum the binomial masses through k via the incomplete beta function.");
            p=c>=a?1:betaI(a-c,c+1,1-b);
        }
    } else if(r.is("geom")) {
        if(r.n!=2 || !prob(a) || !count(b) || b<1) return domain("Use geom(p,k) with 0 <= p <= 1 and trial k >= 1.");
        o.step("First success","(1-p)^(k-1)*p","Fail the first k-1 trials and succeed on trial k.");
        p=b==1?a:a*pow(1-a,b-1);
    } else if(r.is("hypergeom")) {
        if(r.n!=4 || !count(a) || !count(b) || !count(c) || !count(d) || c>a || b>a)
            return domain("Use (population,marked,draws,hits). Draws and marked cannot exceed the population.");
        o.step("Without replacement","C(K,k)*C(N-K,n-k)/C(N,n)","Count marked and unmarked selections, then divide by all draws.");
        p=d>b || d>c || c-d>a-b?0:exp(logChoose(b,d)+logChoose(a-b,c-d)-logChoose(a,c));
    } else if(r.is("poisson")) {
        if(r.n!=2 || a<0 || !count(b)) return domain("Use poisson(mean,k) with mean >= 0 and an integer k >= 0.");
        o.step("Exactly k events","e^(-m)*m^k/k!","Evaluate in log space to avoid factorial overflow.");
        p=a?exp(-a+b*log(a)-lgamma(b+1)):double(b==0);
    } else if(r.is("normalcdf")) {
        if((r.n!=3 && r.n!=4) || b<=0 || (r.n==4 && d<c)) return domain("Use (mean,sd,x) or (mean,sd,low,high), sd > 0 and low <= high.");
        double z=(c-a)/b,hi=(d-a)/b;
        if(r.n==3) put(text,"z = %.9g",z);
        else put(text,"z = [%.9g, %.9g]",z,hi);
        o.step("Standardize",text,"Subtract the mean and divide by the standard deviation.");
        if(r.n==3) p=normalTail(-z);
        else p=z>0?normalTail(z)-normalTail(hi):normalTail(-hi)-normalTail(-z);
    } else if(r.is("invt") || r.is("invnorm")) {
        bool student=r.is("invt");
        if(a<=0 || a>=1 || (student?(r.n!=2 || !df(b)):((r.n!=1 && r.n!=3) || (r.n==3 && c<=0))))
            return domain(student?"Use invt(p,df) with 0 < p < 1 and df > 0.":"Use invnorm(p,mean,sd) with 0 < p < 1 and sd > 0.");
        double z=quantile(a,student?b:0);
        put(text,"CDF(%.10g) = %.10g",z,a);
        o.step("Invert the CDF",text,"Bracket the quantile, then halve the interval.");
        if(r.n==3) { z=b+c*z; o.step("Restore scale","mean + sd*z","Return to the original measurement units."); }
        return scalar(o,z,student?"Student t quantile":"Normal quantile","",Decimal);
    } else if(r.is("chi2right")) {
        if(r.n!=2 || a<0 || !df(b)) return domain("Use chi2right(x,df) with x >= 0 and df > 0.");
        o.step("Chi-square right tail","Q(df/2,x/2)","Use the upper incomplete gamma ratio.");
        p=gammaQ(b/2,a/2);
    } else if(r.is("fright")) {
        if(r.n!=3 || a<0 || !df(b) || !df(c)) return domain("Use fright(x,df1,df2) with x >= 0 and both degrees of freedom positive.");
        o.step("F right tail","I_u(df2/2,df1/2)","Use u = df2/(df2 + df1*x) in the incomplete beta function.");
        p=betaI(c/2,b/2,c/(c+b*a));
    } else if(r.is("bayes")) {
        if(r.n!=3 || !prob(a) || !prob(b) || !prob(c)) return domain("All probabilities must be between 0 and 1.");
        double evidence=a*b+(1-a)*c;
        if(!evidence) return o.fail("Undefined","The conditioning event has probability zero.");
        put(text,"P(B) = %.10g",evidence);
        o.step("Total probability",text,"Combine the two disjoint paths to B.");
        o.step("Bayes' rule","P(A|B) = P(A)*P(B|A)/P(B)","Divide the joint probability by the evidence.");
        title="Posterior probability"; p=a*b/evidence;
    } else return false;
    if(!(p>=-1e-10 && p<=1+1e-10)) return o.fail("No convergence","Check the parameters or try a less extreme tail.");
    p=std::max(0.,std::min(1.,p));
    put(text,"%.10g%%",p*100);
    scalar(o,p,title,text);
    o.unit(text);
    return true;
}

double mean(const Grid& a) {
    double m=a.v[0];
    for(int i=1;i<a.rows;++i) m+=(a.v[i]-m)/(i+1);
    return m;
}
double median(double* p,int count) {
    return count%2?p[count/2]:p[count/2-1]*.5+p[count/2]*.5;
}
bool statistics(const Request& r,Workspace& w) {
    Answer& o=r.out;
    Grid &x=w.a,&y=w.b,&z=w.c;
    bool weighted=r.is("wmean") || r.is("expected"), expFit=r.is("expreg"), quad=r.is("quadreg"),
        pair=weighted || expFit || quad || r.is("linreg") || r.is("cov") || r.is("corr");
    if(r.n!=(pair || r.is("tinterval")?2:1)) return badArgs(o);
    if(!parseGrid(r,x) || (pair && !parseGrid(r,y,1))) return true;
    int n=x.rows;
    if(pair && n!=y.rows) return pairSize(o);
    char text[92];
    if(weighted) {
        for(int i=0;i<n;++i) if(y.v[i]<0) return o.fail("Negative weight","Use nonnegative weights.");
        double sum=mean(y)*n;
        if(!(sum>0) || !isfinite(sum)) return o.fail("Check weights","The total weight must be positive and finite.");
        if(r.is("expected") && fabs(sum-1)>1e-10)
            return o.fail("Check probabilities","Probabilities must add up to one.");
        put(text,"sum(w) = %.10g",sum);
        o.step("Check weights",text,"Divide by the total weight to normalize.");
        o.step("Combine","sum(x*w)/sum(w)","Each observation contributes in proportion to its weight.");
        return scalar(o,dot(x,y)/sum,r.is("expected")?"Expected value":"Weighted mean","",Decimal);
    }
    if(r.is("median") || r.is("mode") || r.is("five")) {
        std::sort(x.v,x.v+n);
        put(text,"Smallest %.9g, largest %.9g",x.v[0],x.v[n-1]);
        o.step("Sort observations",text,"Arrange the values from smallest to largest.");
        if(r.is("median")) return scalar(o,median(x.v,n),"Median",n%2?"Middle observation.":"Average both middle observations.",Decimal);
        if(r.is("mode")) {
            int best=0;
            for(int i=0,j;i<n;i=j) {
                for(j=i+1;j<n && x.v[j]==x.v[i];++j) {}
                if(j-i>best) { best=j-i; z.rows=0; }
                if(j-i==best) z.v[z.rows++]=x.v[i];
            }
            put(text,"Maximum frequency = %d",best);
            return z.result(o,"Modes",text,Decimal,true);
        }
        z.rows=5;
        z.v[0]=x.v[0]; z.v[4]=x.v[n-1]; z.v[2]=median(x.v,n);
        z.v[1]=n==1?x.v[0]:median(x.v,n/2);
        z.v[3]=n==1?x.v[0]:median(x.v+n-n/2,n/2);
        o.step("Split the sample","Q1 = median(low), Q3 = median(high)","Omit the central observation when the size is odd.");
        return z.result(o,"Five-number summary","Min, Q1, median, Q3, max",Decimal);
    }
    if(expFit) {
        for(int i=0;i<n;++i) {
            if(y.v[i]<=0) return o.fail("Need positive y","Exponential regression takes the logarithm of each y value.");
            y.v[i]=log(y.v[i]);
        }
        o.step("Transform data","ln(y) = ln(a) + x ln(b)","Fit a straight line to the log-transformed observations.");
    }
    double mx=mean(x),my=pair?mean(y):0, xx=0,xy=0,yy=0;
    for(int i=0;i<n;++i) {
        double u=x.v[i]-mx,v=pair?y.v[i]-my:0;
        xx+=u*u; xy+=u*v; yy+=v*v;
    }
    put(text,"n = %d, mean = %.9g",n,mx);
    if(pair) put(text,"mean x = %.8g, mean y = %.8g",mx,my);
    o.step("Find the mean",text,"Add observations and divide by the sample size.");
    if(r.is("mean")) return scalar(o,mx,"Mean","",Decimal);
    if(n<2 && !r.is("sdpop")) return o.fail("Too few values","Use at least two observations.");
    if(!isfinite(xx) || !isfinite(xy) || !isfinite(yy)) return overflow(o);
    if(!pair) {
        int divisor=r.is("sdpop")?n:n-1;
        double sd=sqrt(xx/divisor);
        put(text,"sqrt(%.9g/%d) = %.9g",xx,divisor,sd);
        o.step("Standard deviation",text,r.is("sdpop")?"Divide the sum of squared deviations by n.":"Use n-1 for the sample variance.");
        if(!r.is("tinterval")) return scalar(o,sd,r.is("sdpop")?"Population SD":"Sample SD","",Decimal);
        double level=r.num(1);
        if(!(level>0 && level<1)) return o.fail("Check confidence","Use a confidence level between 0 and 1, such as 0.95.");
        double t=quantile((1+level)/2,n-1),margin=t*sd/sqrt(double(n));
        if(!isfinite(margin)) return overflow(o);
        put(text,"t = %.8g, margin = %.8g",t,margin);
        o.step("Margin of error",text,"Multiply the critical t by s/sqrt(n).");
        put(o.title,"%.5g%% t interval",level*100);
        put(o.value,"[%.9g, %.9g]",mx-margin,mx+margin);
        put(o.detail,"Mean %.8g, df = %d. Assumes an independent sample from a normal population.",mx,n-1);
        o.approx=true;
        return true;
    }
    put(text,"Sxx = %.8g, Sxy = %.8g",xx,xy);
    o.step("Center both lists",text,"Sum products of deviations from the respective means.");
    if(r.is("cov")) return scalar(o,xy/(n-1),"Sample covariance","Divide Sxy by n-1.");
    if(!xx || (r.is("corr") && !yy)) return o.fail("No variation","A required list is constant.");
    if(r.is("corr")) return scalar(o,xy/sqrt(xx)/sqrt(yy),"Correlation","Pearson r = Sxy/sqrt(Sxx*Syy).",Decimal);

    double slope=xy/xx,intercept=my-slope*mx,bend=0;
    if(quad) {

        if(n<3) return o.fail("Too few points","Use at least three distinct x values.");
        double third=0, den=0, num=0;
        for(int i=0;i<n;++i) {
            double u=x.v[i]-mx;
            third+=u*u*u;
        }
        double t=third/xx, k=xx/n;
        for(int i=0;i<n;++i) {
            double u=x.v[i]-mx,h=u*u-t*u-k;
            den+=h*h; num+=h*(y.v[i]-my);
        }
        if(!(den>1e-24*xx*xx)) return o.fail("Rank deficient","Use at least three distinct x values.");
        bend=num/den;
        slope-=bend*(2*mx+t);
        intercept=my-slope*mx-bend*(mx*mx+k);
        o.step("Orthogonal fit","y = a*x^2 + b*x + c","Remove the constant and linear parts of the centered squares before fitting.");
    } else o.step("Fit the line","m = Sxy/Sxx, b = mean(y)-m*mean(x)","Minimize the sum of squared residuals.");
    if(!isfinite(intercept) || !isfinite(slope) || !isfinite(bend)) return overflow(o);
    double rss=0;
    for(int i=0;i<n;++i) {
        double residual=y.v[i]-((bend*x.v[i]+slope)*x.v[i]+intercept);
        rss+=residual*residual;
    }
    if(!isfinite(rss)) return overflow(o);
    if(expFit) {
        intercept=exp(intercept); slope=exp(slope);
        if(!isfinite(intercept) || !isfinite(slope) || !slope || !intercept) return overflow(o);
        put(o.plot,"y=%.14g*%.14g^x",intercept,slope);
        put(o.value,"y = %.9g * %.9g^x",intercept,slope);
        copy(o.title,"Exponential fit");
    } else if(quad) {
        put(o.plot,"y=%.14g*x^2%+.14g*x%+.14g",bend,slope,intercept);
        put(o.value,"y = %.9gx^2 %c %.9gx %c %.9g",bend,slope<0?'-':'+',fabs(slope),intercept<0?'-':'+',fabs(intercept));
        copy(o.title,"Quadratic fit");
    } else {
        put(o.plot,"y=%.14g*x%+.14g",slope,intercept);
        put(o.value,"y = %.9gx %c %.9g",slope,intercept<0?'-':'+',fabs(intercept));
        copy(o.title,"Linear fit");
    }
    if(yy) put(o.detail,"%sR^2 = %.8g, n = %d",expFit?"Log-scale ":"",1-rss/yy,n);
    else copy(o.detail,"Constant response. R^2 undefined.");
    o.step("Check the residuals",o.detail,"R^2 compares the residual sum of squares with the total variation.");
    o.approx=true;
    return true;
}

uint64_t gcd64(uint64_t x,uint64_t y) {
    while(y) { uint64_t t=x%y; x=y; y=t; }
    return x;
}
bool times(uint64_t& a,uint64_t b) {
    if(b && a>UINT64_MAX/b) return false;
    a*=b;
    return true;
}
bool combinations(uint64_t n,uint64_t k,uint64_t& result) {
    k=std::min(k,n-k);
    result=1;
    for(uint64_t i=1;i<=k;++i) {
        uint64_t x=n-k+i, g=gcd64(x,i);
        result/=i/g;
        if(!times(result,x/g)) return false;
    }
    return true;
}
bool whole(Answer& o,uint64_t value,const char* title) {
    put(o.value,"%llu",(unsigned long long)value);
    copy(o.title,title);
    if(value<=9007199254740991ULL) o.number=double(value);
    else copy(o.detail,"Exact integer. Too large for scalar reuse.");
    return true;
}
bool integers(const Request& r) {
    Answer& o=r.out;
    uint64_t result=1;
    auto invalid=[&](){ return o.fail("Check integers","Use whole numbers within the permitted range."); };
    if(r.is("gcd") || r.is("lcm")) {
        if(!r.n) return badArgs(o);
        bool lcm=r.is("lcm");
        result=lcm?1:0;
        for(int i=0;i<r.n;++i) {
            double a=r.num(i);
            if(!integer(a)) return invalid();
            uint64_t v=uint64_t(fabs(a)),common=gcd64(result,v);
            if(!lcm) result=common;
            else if(!common) result=0;
            else if(!times(result,v/common)) return overflow(o);
        }
        o.step("Euclidean algorithm","gcd(a,b) = gcd(b,a mod b)","Repeat until the second number vanishes.");
        if(lcm) o.step("Combine periods","lcm(a,b) = |a*b|/gcd(a,b)","Divide by the common factor before multiplying.");
        return whole(o,result,lcm?"Least common multiple":"Greatest common divisor");
    }
    if(r.is("fib")) {
        double n=r.num(0);
        if(r.n!=1 || !integer(n,0,93)) return o.fail("Check index","Use fib(n) with an integer from 0 to 93.");
        uint64_t prev=0;
        for(int i=1;i<n;++i) { uint64_t t=prev+result; prev=result; result=t; }
        o.step("Recurrence","F(n) = F(n-1) + F(n-2)","Begin with F(0)=0 and F(1)=1.");
        return whole(o,n?result:0,"Fibonacci number");
    }
    double a=r.num(0),b=r.num(1);
    if(r.n!=2 || !integer(a,0) || !integer(b,0,a))
        return o.fail("Check counts","Use whole numbers with 0 <= k <= n.");
    if(r.is("choose")) {
        if(!combinations(uint64_t(a),uint64_t(b),result)) return overflow(o);
        o.step("Unordered choices","n! / (k! (n-k)!)","Cancel common factors at each multiplication.");
        return whole(o,result,"Combinations");
    }
    for(uint64_t i=0;i<uint64_t(b);++i) if(!times(result,uint64_t(a)-i)) return overflow(o);
    o.step("Ordered choices","n*(n-1)*...*(n-k+1)","Each selection leaves one fewer available choice.");
    return whole(o,result,"Permutations");
}
bool lists(const Request& r,Workspace& w) {
    Answer& o=r.out;
    Grid &a=w.a,&b=w.b,&c=w.c;
    bool multi=r.is("multinomial"),diffs=r.is("diffs"),conv=r.is("conv");
    bool pair=!(multi || diffs);
    if(r.n!=(pair?2:1)) return badArgs(o);
    if(!parseGrid(r,a,0,true,pair && !conv) || (pair && !parseGrid(r,b,1,true,!conv))) return true;
    if(multi) {
        uint64_t sum=0,result=1;
        for(int i=0;i<a.rows;++i) {
            double x=a.v[i];
            if(!integer(x,0,1e9)) return o.fail("Check counts","Group sizes must be nonnegative integers up to 10^9.");
            uint64_t term;
            sum+=uint64_t(x);
            if(!combinations(sum,uint64_t(x),term) || !times(result,term)) return overflow(o);
        }
        o.step("Choose each group","(n1+...+nk)!/(n1!*...*nk!)","Multiply the combinations for successive groups.");
        return whole(o,result,"Multinomial");
    }
    if(diffs) {
        for(int i=1;i<a.rows;++i) c.v[c.rows++]=a.v[i]-a.v[i-1];
        o.step("Adjacent differences","d[i] = a[i+1] - a[i]","Subtract each term from its successor.");
        return c.result(o,"First differences");
    }
    if(conv) {
        c.rows=a.rows+b.rows-1;
        if(c.rows>MaxList) return tooLong(o);
        for(int i=0;i<c.rows;++i) c.v[i]=0;
        for(int i=0;i<a.rows;++i) for(int j=0;j<b.rows;++j) c.v[i+j]+=a.v[i]*b.v[j];
        o.step("Group by index","c[k] = sum(a[i]*b[k-i])","Accumulate each product at the sum of the two indices.");
        return c.result(o,"Linear convolution");
    }
    bool unite=r.is("union"),intersection=r.is("intersect");
    std::sort(a.v,a.v+a.rows); std::sort(b.v,b.v+b.rows);
    for(int i=0,j=0;i<a.rows || j<b.rows;) {
        double x=i<a.rows?a.v[i]:INFINITY,y=j<b.rows?b.v[j]:INFINITY,t=std::min(x,y);
        if(unite || (intersection?x==y:x<y)) {
            if(c.rows>=MaxList) return tooLong(o);
            c.v[c.rows++]=t;
        }
        while(i<a.rows && a.v[i]==t) ++i;
        while(j<b.rows && b.v[j]==t) ++j;
    }
    o.step("Sort and merge","Skip repeated values",unite?"Keep values from either input.":intersection?"Keep only values in both sets.":"Keep only values unique to the first set.");
    return c.result(o,unite?"Union":intersection?"Intersection":"Set difference","",Fraction,true);
}
__attribute__((noinline)) bool series(const Request& r) {
    Answer& o=r.out;
    if(r.n==4 && (equal(r.arg[3],"inf") || equal(r.arg[3],"infinity"))) return false;
    bool sequence=r.is("seq"),product=r.is("prod");
    if(r.n!=4 || strlen(r.arg[1])!=1 || !isalpha((unsigned char)*r.arg[1]))
        return o.fail("Check index","Use (expression,index,start,end) with a single letter for the index.");
    double a=r.num(2),b=r.num(3);
    if(!integer(a,-1e9,1e9) || !integer(b,a,1e9) || b-a+1>(sequence?MaxList:MaxTerms))
        return o.fail("Check index range",sequence?"Use 1 to 64 terms with increasing integer bounds.":"Use 1 to 4096 terms with increasing integer bounds.");
    Program f;
    int v=tolower((unsigned char)*r.arg[1]);

    if(v=='e') return o.fail("Check index","e denotes Euler's number. Choose another letter.");
    char* p=r.arg[0];
    while(*p) {
        if(isdigit((unsigned char)*p) || *p=='.') {
            char* end;
            strtod(p,&end);
            if(end==p) return badArgs(o);
            p=end;
        } else if(isalpha((unsigned char)*p)) {
            char* first=p++;
            while(isalnum((unsigned char)*p) || *p=='_') ++p;
            if(p-first==1) {
                int c=tolower((unsigned char)*first);
                if(c==v) *first='x';
                else if(c!='e') return badArgs(o);
            }
        } else ++p;
    }
    if(!f.compile(r.arg[0],r.env) || (f.vars & ~1)) return badArgs(o);
    double total=product?1:0, correction=0;
    std::unique_ptr<Grid> list(sequence?new(std::nothrow) Grid:nullptr);
    if(sequence && !list) return memory(o);
    char text[84];
    for(int i=int(a);i<=int(b);++i) {
        if(aborted()) return o.fail("Cancelled");
        double value=f.run(i,i,i);
        if(!isfinite(value)) {
            put(text,"The expression is undefined at %c = %d.",v,i);
            return o.fail("Undefined term",text);
        }
        if(i==a || i==b) {
            put(text,"%c = %d -> %.12g",v,i,value);
            o.step(i==a?"First term":"Last term",text,"Substitute the index in the expression.");
        }
        if(sequence) list->v[list->rows++]=value;
        else if(product) total*=value;
        else {
            double term=value-correction, next=total+term;
            correction=(next-total)-term;
            total=next;
        }
    }
    put(text,"%d terms, including both endpoints.",int(b-a)+1);
    if(sequence) {
        if(list->rows<=24 && fabs(a)<1e8 && !put(o.plot,"seq(%s,x,%.0f,%.0f)",r.arg[0],a,b))
            o.plot[0]=0;
        return list->result(o,"Sequence",text);
    }
    return scalar(o,total,product?"Finite product":"Finite sum",text);
}

bool word(const Request& r,int pos,int64_t& v) {
    char* s=r.arg[pos];
    if(*s=='0' && (s[1]=='b'||s[1]=='B'||s[1]=='o'||s[1]=='O'||s[1]=='x'||s[1]=='X')) {
        int c=tolower((unsigned char)s[1]),base=c=='b'?2:c=='o'?8:16;
        if(!isxdigit((unsigned char)s[2])) return false;
        char* end;
        unsigned long long u=strtoull(s+2,&end,base);
        if(!*end && u<=UINT32_MAX) {v=u; return true;}
        if(c!='x') return false;
    }
    double x=r.num(pos);
    if(!integer(x,INT32_MIN,UINT32_MAX)) return false;
    v=int64_t(x);
    return true;
}
bool programmer(const Request& r) {
    Answer& o=r.out;
    bool boolean=r.is("and") || r.is("or") || r.is("xor");
    bool shift=r.is("shl") || r.is("shr") || r.is("asr") || r.is("rol") || r.is("ror");
    int required=boolean || shift?2:1;
    if(r.n<required || r.n>required+1 || (r.is("ascii") && r.n!=1)) return badArgs(o);
    int64_t a=0,b=0,bits=32;
    if(!word(r,0,a) || (required==2 && !word(r,1,b)))
        return o.fail("Check integer","Use a 32-bit integer or a 0x, 0b or 0o literal.");
    bool explicitWidth=r.n>required;
    if(explicitWidth && (!word(r,required,bits) || bits<1 || bits>32))
        return o.fail("Check word size","Use a width between 1 and 32 bits.");
    if(shift && b<0) return o.fail("Check shift","Use a nonnegative shift count.");
    unsigned width=unsigned(bits), count=unsigned(b);
    if(!explicitWidth && boolean && a>=0 && b>=0)
        width=(a|b)<=255?8:(a|b)<=65535?16:32;
    uint32_t mask=UINT32_MAX>>(32-width), sign=uint32_t(1)<<(width-1),u=uint32_t(a)&mask;
    char text[88];
    put(text,"%u bits, mask 0x%lX",width,(unsigned long)mask);
    if(r.is("ascii")) {
        if(a<0 || a>127) return o.fail("Outside ASCII","Use an ASCII code from 0 to 127.");
        copy(o.title,"ASCII character");
        if(a==32) copy(o.value,"Space");
        else if(a<32 || a==127) put(o.value,"Control %d",int(a));
        else put(o.value,"%c",int(a));
        put(o.detail,"Decimal %d, hex 0x%02X",int(a),unsigned(a));
        return true;
    }
    o.step("Word size",text,"Keep only the selected low bits.");
    if(r.is("popcount")) {
        unsigned n=0;
        while(u) { u&=u-1; ++n; }
        o.step("Count bits","x <- x & (x-1)","Each pass clears one set bit.");
        return scalar(o,n,"Set bits");
    }
    if(r.is("and")) u&=uint32_t(b);
    if(r.is("or")) u|=uint32_t(b);
    if(r.is("xor")) u^=uint32_t(b);
    if(r.is("not")) u=~u;
    if(r.is("shl")) u=count>=width?0:u<<count;
    if(r.is("shr")) u=count>=width?0:u>>count;
    if(r.is("asr")) {
        uint32_t fill=u&sign?mask:0;
        u=count>=width?fill:(u>>count) | (fill & ~(mask>>count));
    }
    if(r.is("rol") || r.is("ror")) {
        count%=width;
        if(r.is("ror")) count=(width-count)%width;
        if(count) u=(u<<count) | (u>>(width-count));
    }
    u&=mask;
    if(r.is("signed") || r.is("asr")) {
        o.step("Interpret the sign","If the high bit is 1, subtract 2^width.","Use two's complement.");
        return scalar(o,double(u)-(u&sign?ldexp(1.,width):0.),"Signed integer");
    }
    put(o.detail,"Decimal %lu, %u-bit word",(unsigned long)u,width);
    o.number=u;
    if(r.is("bin")) {
        copy(o.title,"Binary");
        int top=int(width)-1;
        if(!explicitWidth) while(top && !(u>>top)) --top;
        char* p=o.value;
        for(int k=top;k>=0;--k) {
            if(k!=top && k%4==3) *p++=' ';
            *p++=char('0'+((u>>k)&1));
        }
        *p=0;
    } else if(r.is("oct")) {
        copy(o.title,"Octal");
        put(o.value,"%0*lo",explicitWidth?std::min(11,int((width+2)/3)):1,(unsigned long)u);
    } else {
        copy(o.title,"Hexadecimal");
        put(o.value,"0x%0*lX",r.is("hex") && !explicitWidth?1:std::min(8,int((width+3)/4)),(unsigned long)u);
    }
    return true;
}

double npv(const Grid& cash,double rate) {
    double value=cash.v[cash.rows-1];
    for(int i=cash.rows-2;i>=0;--i) value=cash.v[i]+value/(1+rate);
    return value;
}
__attribute__((noinline)) bool finance(const Request& r) {
    Answer& o=r.out;
    char text[92];
    double rate;
    if(r.is("payment") || r.is("cagr")) {
        double v[3];
        if(r.n!=3 || !r.numbers(v,3)) return badArgs(o);
        double a=v[0],b=v[1],n=v[2];
        if(r.is("payment")) {
            if(a<0 || b<=-1 || !integer(n,1)) return o.fail("Check loan","Use (principal,rate,periods) with rate > -1 and a positive integer count.");
            o.step("End-of-period payments",b?"P*r/(1-(1+r)^(-n))":"P/n","Use the rate per payment period.");
            double p=b?a*b/(-expm1(-n*log1p(b))):a/n;
            if(!isfinite(p)) return overflow(o);
            put(text,"Total paid %.2f, interest %.2f",p*n,p*n-a);
            scalar(o,p,"Payment per period",text,Decimal);
            if(p<1e12) { copy(o.decimal,o.value); put(o.value,"%.2f",p); }
            return true;
        }
        if(a<=0 || b<0 || n<=0) return o.fail("Check values","Use (start,end,years) with positive start and years, and a nonnegative end.");
        rate=b?expm1((log(b)-log(a))/n):-1;
        o.step("Annualize growth","(end/start)^(1/years) - 1","Use the same compound rate for each year.");
    } else {
        bool irr=r.is("irr");
        if(r.n!=(irr?1:2)) return badArgs(o);
        std::unique_ptr<Grid> list(new(std::nothrow) Grid);
        if(!list) return memory(o);
        Grid& cash=*list;
        if(!parseGrid(r,cash,irr?0:1)) return true;
        o.step("Discount cash flows","NPV = sum(C[t]/(1+r)^t)","The first flow is at time zero.");
        if(!irr) {
            rate=r.num(0);
            if(!isfinite(rate) || rate<=-1) return o.fail("Check rate","The discount rate must exceed -1.");
            double value=npv(cash,rate);
            if(!isfinite(value)) return overflow(o);
            scalar(o,value,"Net present value","",Decimal);
            if(fabs(value)<1e12) { copy(o.decimal,o.value); put(o.value,"%.2f",value); }
            return true;
        }
        int changes=0,sign=0;
        for(int i=0;i<cash.rows;++i) if(cash.v[i]) {
            int s=cash.v[i]>0?1:-1;
            if(sign && sign!=s) ++changes;
            sign=s;
        }
        if(changes!=1) return o.fail(changes?"IRR may be ambiguous":"No unique IRR",
            "Use cash flows with one change of sign. Inspect NPV at selected rates otherwise.");
        double lo=-1+1e-12,hi=1;
        while(hi<1e14 && sign*npv(cash,hi)>0) hi*=2;
        if(sign*npv(cash,lo)<0 || sign*npv(cash,hi)>0) return overflow(o);
        for(int i=0;i<100;++i) {
            if(aborted()) return o.fail("Cancelled");
            double mid=(lo+hi)*.5,value=npv(cash,mid);
            if(value==0) { lo=hi=mid; break; }
            if(sign*value>0) lo=mid; else hi=mid;
        }
        rate=(lo+hi)*.5;
        double residual=npv(cash,rate);
        if(!isfinite(residual) || fabs(residual)>1e-8*length(cash))
            return o.fail("IRR unstable","NPV did not approach zero. Check the size and timing of the flows.");
        put(text,"NPV(%.9g) = %.5g",rate,residual);
        o.step("Solve for rate",text,"Halve the bracket around the sign change until NPV approaches zero.");
    }
    if(!isfinite(100*rate)) return overflow(o);
    put(o.value,"%.9g%%",rate*100);
    put(o.decimal,"%.12g",rate);
    copy(o.title,r.is("irr")?"IRR per period":"Annual growth rate");
    o.number=rate;
    o.approx=true;
    return true;
}

struct Z {
    double x=0,y=0;
    bool good() const {return isfinite(x) && isfinite(y);}
    bool zero() const {return !x && !y;}
    double mag() const {return hypot(x,y);}
    double phase() const {return atan2(y?y:0.,x);}
    Z operator+(Z b) const {return {x+b.x,y+b.y};}
    Z operator-(Z b) const {return {x-b.x,y-b.y};}
    Z operator*(Z b) const {return {x*b.x-y*b.y,x*b.y+y*b.x};}
    Z operator*(double b) const {return {x*b,y*b};}
    Z operator/(Z b) const {
        if(b.zero()) return {NAN,NAN};
        if(fabs(b.x)>=fabs(b.y)) {
            double k=b.y/b.x, d=b.x+b.y*k;
            return {(x+y*k)/d,(y-x*k)/d};
        }
        double k=b.x/b.y,d=b.y+b.x*k;
        return {(x*k+y)/d,(y*k-x)/d};
    }
    Z root() const {
        if(zero()) return {};
        double t=sqrt(.5*mag()+.5*fabs(x));
        if(x>=0) return {t,.5*y/t};
        return {.5*fabs(y)/t,y<0?-t:t};
    }
    Z logZ() const {return {log(mag()),phase()};}
    static Z polar(double a,double angle) {
        double c=cos(angle),s=sin(angle);
        if(fabs(c)<8*DBL_EPSILON && angle!=0) c=0;
        if(fabs(s)<8*DBL_EPSILON && fabs(angle)>1) s=0;
        return {a*c,a*s};
    }
    Z expZ() const {return polar(exp(x),y);}
    Z powZ(Z b) const {
        if(!b.y && integer(b.x,-1e8,1e8)) {
            Z t=b.x<0?Z{1,0}/(*this):*this,r{1,0};
            for(unsigned n=unsigned(fabs(b.x));n;n>>=1) {
                if(n&1) r=r*t;
                if(n>1) t=t*t;
            }
            return r;
        }
        if(zero()) return b.x>0 && !b.y?Z{}:Z{NAN,NAN};
        return (logZ()*b).expZ();
    }
};
template<size_t N> bool complexText(char (&dst)[N],Z z,Style style=Symbolic) {
    if(!z.good()) return false;
    char re[48]="",im[48]="";
    if(z.x || !z.y) fmtNumber(re,z.x,style);
    if(!z.y) return put(dst,"%s",re);
    if(!near(fabs(z.y),1)) {
        fmtNumber(im,fabs(z.y),style);
        if(strchr(im,'/') || strstr(im,"pi") || strstr(im,"sqrt")) append(im,"*");
    }
    const char* op=z.x?(z.y<0?" - ":" + "):(z.y<0?"-":"");
    return put(dst,"%s%s%si",re,op,im);
}
bool complexValue(Answer& o,Z z,const char* title,const char* note="") {
    if(!z.good()) return o.fail("Undefined","Check divisors and function domains.");
    if(!z.y) return scalar(o,z.x,title,note,Symbolic);
    o.set("",title,note);
    if(!complexText(o.value,z)) return tooLong(o);
    if(!complexText(o.decimal,z,Decimal) || !strcmp(o.value,o.decimal)) o.decimal[0]=0;
    if(fabs(z.x)<=1e15 && fabs(z.y)<=1e15) put(o.plot,"(%.12g,%.12g)",z.x,z.y);
    return true;
}
constexpr int Degree=8;
struct Poly {
    Z c[Degree+1];
    int n=0;
    void reduce() { while(n && c[n].zero()) --n; }
    bool multiply(const Poly& p) {
        if(n+p.n>Degree) return false;
        for(int i=n+p.n;i>=0;--i) {
            Z z;
            for(int j=std::max(0,i-n);j<=std::min(i,p.n);++j) z=z+c[i-j]*p.c[j];
            c[i]=z;
        }
        n+=p.n; reduce();
        return true;
    }
    bool binary(char op,const Poly& b) {
        if(op=='+' || op=='-') {
            for(int j=0;j<=b.n;++j) c[j]=op=='+'?c[j]+b.c[j]:c[j]-b.c[j];
            n=std::max(n,b.n); reduce();
        } else if(op=='*') return multiply(b);
        else if(op=='/' && !b.n && !b.c[0].zero()) {
            for(int j=0;j<=n;++j) c[j]=c[j]/b.c[0];
        } else if(op=='^' && !b.n) {
            if(!n) c[0]=c[0].powZ(b.c[0]);
            else {
                if(b.c[0].y || !integer(b.c[0].x,0,Degree)) return false;
                Poly term=*this;
                *this=Poly{}; c[0].x=1;
                for(int i=0;i<b.c[0].x;++i) if(!multiply(term)) return false;
            }
        } else return false;
        return true;
    }
};
char functionOp(const char* token) {
    if(equal(token,"sqrt")) return 'Q';
    if(equal(token,"ln")) return 'L';
    if(equal(token,"log10") || equal(token,"log")) return 'G';
    if(equal(token,"exp")) return 'E';
    if(equal(token,"conj")) return 'J';
    if(equal(token,"abs")) return 'A';
    if(equal(token,"arg")) return 'P';
    if(equal(token,"real") || equal(token,"re")) return 'R';
    if(equal(token,"imag") || equal(token,"im")) return 'I';
    if(equal(token,"sin")) return 'S';
    if(equal(token,"cos")) return 'C';
    if(equal(token,"tan")) return 'T';
    return 0;
}
Z unaryZ(char op,Z z,const Env& env) {
    switch(op) {
        case 'Q': return z.root();
        case 'L': return z.logZ();
        case 'G': return z.logZ()*(1/log(10.));
        case 'E': return z.expZ();
        case 'J': return {z.x,-z.y};
        case 'A': return {z.mag(),0};
        case 'P': return {z.zero()?NAN:z.phase()*(env.degrees?180/Pi:1),0};
        case 'R': return {z.x,0};
        case 'I': return {z.y,0};
        default: {
            if(env.degrees) z=z*(Pi/180);
            Z s{sin(z.x)*cosh(z.y),cos(z.x)*sinh(z.y)},c{cos(z.x)*cosh(z.y),-sin(z.x)*sinh(z.y)};
            if(op=='T' && !z.y && fabs(c.x)<1e-14) return {NAN,NAN};
            return op=='S'?s:op=='C'?c:s/c;
        }
    }
}
struct Algebra {
    Poly term[14];
    char ops[48];
    int size=0,depth=0;
    static int precedence(char op) {
        if(op=='(') return 0;
        if(op=='+' || op=='-') return 1;
        if(op=='*' || op=='/') return 2;
        if(op=='~') return 3;
        return op=='^'?4:5;
    }
    bool push(char op) {
        if(depth==int(sizeof(ops))) return false;
        ops[depth++]=op;
        return true;
    }
    bool apply(const Env& env) {
        if(!depth || !size) return false;
        char op=ops[--depth];
        if(op=='(') return false;
        Poly& b=term[size-1];
        if(op=='~') {
            for(int i=0;i<=b.n;++i) b.c[i]=b.c[i]*-1;
        } else if(op>='A' && op<='Z') {
            if(b.n) return false;
            b.c[0]=unaryZ(op,b.c[0],env);
        } else {
            if(size<2) return false;
            --size;
            if(!term[size-1].binary(op,b)) return false;
        }
        Poly& a=term[size-1];
        for(int i=0;i<=a.n;++i) if(!a.c[i].good()) return false;
        return true;
    }
    bool parse(const char* s,const Env& env,int variable=0) {
        bool expect=true;
        while(*s) {
            unsigned char ch=*s;
            if(isspace(ch)) {++s; continue;}
            if(expect) {
                if(ch=='+' || ch=='-') {
                    if(ch=='-' && !push('~')) return false;
                    ++s; continue;
                }
                if(ch=='(') {
                    if(!push('(')) return false;
                    ++s; continue;
                }
                if(size>=int(sizeof(term)/sizeof(*term))) return false;
                Poly& p=term[size]; p=Poly{};
                if(isdigit(ch) || ch=='.') {
                    char* end;
                    double v=strtod(s,&end);
                    if(end==s || !isfinite(v)) return false;
                    p.c[0].x=v; s=end;
                } else if(isalpha(ch)) {
                    char token[12];
                    int n=0;
                    while(isalnum((unsigned char)*s)) {
                        if(n==int(sizeof(token))-1) return false;
                        token[n++]=*s++;
                    }
                    token[n]=0;
                    if(equal(token,"i")) p.c[0].y=1;
                    else if(equal(token,"pi")) p.c[0].x=Pi;
                    else if(equal(token,"e")) p.c[0].x=exp(1.);
                    else if(equal(token,"ans")) p.c[0].x=env.ans;
                    else if(n==1 && tolower(ch)==variable) { p.c[1].x=1; p.n=1; }
                    else {
                        while(isspace((unsigned char)*s)) ++s;
                        char op=functionOp(token);
                        if(!op || *s!='(' || !push(op) || !push('(')) return false;
                        ++s; continue;
                    }
                } else return false;
                ++size; expect=false;
            } else if(ch==')') {
                while(depth && ops[depth-1]!='(') if(!apply(env)) return false;
                if(!depth) return false;
                --depth;
                if(depth && ops[depth-1]>='A' && ops[depth-1]<='Z' && !apply(env)) return false;
                ++s;
            } else {
                char op;
                if(strchr("+-*/^",ch)) op=*s++;
                else if(ch=='(' || isalpha(ch)) op='*';
                else return false;
                while(depth && precedence(ops[depth-1])>=precedence(op)+(op=='^'))
                    if(!apply(env)) return false;
                if(!push(op)) return false;
                expect=true;
            }
        }
        if(expect) return false;
        while(depth) if(!apply(env)) return false;
        return size==1;
    }
};

void quadratic(Z a,Z b,Z c,Z& u,Z& v) {
    Z discriminant=(b*b-a*c*4).root();

    Z plus=discriminant-b,minus=(discriminant+b)*-1;
    bool bigger=plus.mag()>=minus.mag();
    Z q=(bigger?plus:minus)*.5;
    u=q/a; v=q.zero()?u:c/q;
    if(!bigger) std::swap(u,v);
}
bool rootList(Answer& o,Z* roots,int n,const char* title) {
    o.value[0]=o.decimal[0]=0;
    copy(o.title,title);
    bool decimal=true,plot=true;
    copy(o.plot,"[");
    for(int i=0;i<n;++i) {
        char text[96];
        if(!roots[i].good()) return overflow(o);
        if(!complexText(text,roots[i]) || (i && !append(o.value,", ")) || !append(o.value,text)) return tooLong(o);
        if(decimal) decimal=complexText(text,roots[i],Decimal) && (!i || append(o.decimal,", ")) && append(o.decimal,text);
        if(plot) plot=fabs(roots[i].x)<=1e15 && fabs(roots[i].y)<=1e15 &&
            put(text,"%s(%.10g,%.10g)",i?",":"",roots[i].x,roots[i].y) && append(o.plot,text);
    }
    if(!decimal || !strcmp(o.value,o.decimal)) o.decimal[0]=0;
    if(!plot || !append(o.plot,"]")) o.plot[0]=0;
    return true;
}
bool polyRoots(Poly& p,Answer& o,const char* title) {
    int n=p.n;
    if(!n) return o.fail(p.c[0].zero()?"All complex numbers":"No roots","The polynomial is constant.");
    Z roots[Degree];
    int zeros=0;
    while(zeros<n && p.c[zeros].zero()) ++zeros;
    int m=n-zeros;
    for(int i=0;i<=m;++i) {
        p.c[i]=p.c[i+zeros]/p.c[n];
        if(!p.c[i].good()) return overflow(o);
    }
    bool pure=true;
    for(int i=1;i<m;++i) if(!p.c[i].zero()) pure=false;
    if(m==1) roots[0]=p.c[0]*-1;
    else if(m==2) {
        quadratic({1,0},p.c[1],p.c[0],roots[0],roots[1]);
        o.step("Quadratic formula","(-b +/- sqrt(b^2 - 4ac))/(2a)","Allow a complex square root for a negative discriminant.");
    } else if(m && pure) {
        Z t=p.c[0]*-1;
        double radius=pow(t.mag(),1./m);
        for(int i=0;i<m;++i) roots[i]=Z::polar(radius,(t.phase()+2*i*Pi)/m);
        o.step("Use polar coordinates","r = |c|^(1/n)","For z^n = c, every root has the same radius.");
        o.step("Distribute angles","theta = (arg(c)+2*pi*k)/n","Use k = 0 through n-1 to cover the circle.");
    } else if(m==4 && p.c[3].zero() && p.c[1].zero()) {
        Z a,b;
        quadratic({1,0},p.c[2],p.c[0],a,b);
        roots[0]=a.root(); roots[1]=roots[0]*-1;
        roots[2]=b.root(); roots[3]=roots[2]*-1;
        o.step("Substitute t = z^2","t^2 + a*t + b = 0","Solve for t, then take both signs of each square root.");
    } else if(m) {

        double radius=0;
        for(int i=0;i<m;++i) radius=std::max(radius,pow(p.c[i].mag(),1./(m-i)));
        for(int i=0;i<m;++i) roots[i]=Z::polar(1.2*radius,2*Pi*(i+.23)/m);
        bool done=false;
        for(int pass=0;pass<160 && !done;++pass) {
            if(aborted()) return o.fail("Cancelled");
            done=true;
            for(int i=0;i<m;++i) {
                Z t=roots[i],q{1,0},den{1,0};
                for(int j=m-1;j>=0;--j) {
                    q=q*t+p.c[j];
                    if(i!=j) den=den*(t-roots[j]);
                }
                if(q.zero()) continue;
                Z delta=q/den;
                if(!delta.good()) return o.fail("Unstable roots","Try factoring repeated roots first.");
                roots[i]=t-delta;
                if(delta.mag()>1e-12*(1+t.mag())) done=false;
            }
        }
        if(!done) return o.fail("No convergence","Try rescaling coefficients or factoring repeated roots.");
        o.step("Refine roots","z_i <- z_i - p(z_i)/prod(z_i-z_j)","Iterate all candidates and verify each residual.");
        o.approx=true;
    }
    for(int i=0;i<m;++i) {
        Z t=roots[i],q{1,0};
        if(fabs(t.y)<2e-14*fabs(t.x)) t.y=0;
        if(fabs(t.x)<2e-14*fabs(t.y)) t.x=0;
        double bound=1;
        for(int j=m-1;j>=0;--j) { q=q*t+p.c[j]; bound=bound*t.mag()+p.c[j].mag(); }
        if(!q.good() || !isfinite(bound) || q.mag()>1e-10*bound)
            return o.fail("Unstable roots","The residual check failed. Try rescaling the polynomial.");
        roots[i]=t;
    }
    put(o.detail,"%d roots counted with multiplicity.",n);
    return rootList(o,roots,n,title);
}

bool eigenvalues(Answer& o,Grid& a,Grid& b) {
    int n=a.rows;
    if(n==1) return scalar(o,a.v[0],"Eigenvalue");
    if(n==2) {
        double x=a.v[0],y=a.v[1],z=a.v[2],w=a.v[3],det=x*w-y*z;
        char text[92];
        put(text,"t^2 %+.8g*t %+.8g = 0",-(x+w),det);
        o.step("Characteristic polynomial",text,"Subtract t from each diagonal entry and set the determinant to zero.");
        Z values[2];
        quadratic({1,0},{-x-w,0},{det,0},values[0],values[1]);
        for(auto t:values) if(t.good() && !t.y) {
            double u=y,v=t.x-x;
            if(hypot(t.x-w,z)>hypot(u,v)) { u=t.x-w; v=z; }
            if(u || v) {
                double denom=u?u:v;
                put(text,"t = %.8g, v = [%.8g, %.8g]",t.x,u/denom,v/denom);
                o.step("Eigenvector",text,"Solve (A - t I)v = 0. Any nonzero multiple also works.");
            }
        }
        return rootList(o,values,2,"Eigenvalues");
    }
    bool upper=true,lower=true,symmetric=true;
    double scale=0;
    for(int i=0;i<n;++i) for(int j=0;j<n;++j) {
        if(i>j && a.at(i,j)) upper=false;
        if(i<j && a.at(i,j)) lower=false;
        if(a.at(i,j)!=a.at(j,i)) symmetric=false;
        scale=std::max(scale,fabs(a.at(i,j)));
    }
    if(upper || lower || symmetric) {
        if(!upper && !lower) {

            for(int k=0;;++k) {
                if(aborted()) return o.fail("Cancelled");
                int u=0,v=1;
                for(int i=0;i<n;++i) for(int j=i+1;j<n;++j)
                    if(fabs(a.at(i,j))>fabs(a.at(u,v))) { u=i; v=j; }
                if(fabs(a.at(u,v))<=32*DBL_EPSILON*scale) break;
                if(k>=12*n*n) return o.fail("No convergence","Try rescaling the matrix.");
                double angle=.5*atan2(2*(a.at(u,v)/scale),a.at(u,u)/scale-a.at(v,v)/scale);
                double c=cos(angle),s=sin(angle);
                auto rotate=[&](double& x,double& y) {
                    double t=c*x+s*y;
                    y=c*y-s*x; x=t;
                };
                for(int j=0;j<n;++j) rotate(a.at(u,j),a.at(v,j));
                for(int i=0;i<n;++i) rotate(a.at(i,u),a.at(i,v));
                a.at(u,v)=a.at(v,u)=0;
                if(!isfinite(a.at(u,u)) || !isfinite(a.at(v,v))) return overflow(o);
            }
            o.step("Jacobi rotations","D = Q^T A Q","Rotate away the largest off-diagonal entry until D is diagonal.");
            o.approx=true;
        } else o.step("Triangular matrix","lambda[i] = A[i,i]","Read the eigenvalues from the diagonal.");
        Z values[MaxSide];
        for(int i=0;i<n;++i) {
            double t=a.at(i,i);
            values[i].x=(!upper && !lower && fabs(t)<32*DBL_EPSILON*scale)?0:t;
        }
        return rootList(o,values,n,"Eigenvalues");
    }

    Poly p; p.n=n; p.c[n].x=1;
    b.rows=b.cols=n;
    for(int i=0;i<n;++i) for(int j=0;j<n;++j) b.at(i,j)=i==j?1.:0.;
    for(int k=1;k<=n;++k) {
        double trace=0;
        for(int j=0;j<n;++j) {
            double col[MaxSide]={};
            for(int i=0;i<n;++i) for(int m=0;m<n;++m) col[i]+=a.at(i,m)*b.at(m,j);
            for(int i=0;i<n;++i) b.at(i,j)=col[i];
            trace+=col[j];
        }
        p.c[n-k].x=-trace/k;
        for(int i=0;i<n;++i) b.at(i,i)-=trace/k;
    }
    o.step("Characteristic polynomial","det(t I - A) = 0","Build coefficients from traces, then find the complex roots.");
    return polyRoots(p,o,"Eigenvalues");
}
bool complexRequest(const Request& r,const char* expr,bool roots=false) {
    Answer& o=r.out;
    if(r.is("rect")) {
        double a=r.num(0),b=r.num(1);
        if(r.n!=2 || !isfinite(a) || !isfinite(b) || a<0)
            return o.fail("Check polar form","Use rect(radius,angle) with nonnegative radius.");
        o.step("Resolve coordinates","r*cos(theta) + i*r*sin(theta)","Use the selected angle mode.");
        return complexValue(o,Z::polar(a,b*(r.env.degrees?Pi/180:1)),"Rectangular form");
    }
    int variable=0;
    bool outer=r.is("arg") || r.is("polar");
    if(roots) {
        if(r.n!=2 || strlen(r.arg[1])!=1 || !isalpha((unsigned char)*r.arg[1])) return false;
        variable=tolower((unsigned char)*r.arg[1]);
        if(variable=='i' || variable=='e') return badArgs(o);
        expr=r.arg[0];
    } else if(outer) {
        if(r.n!=1) return badArgs(o);
        expr=r.arg[0];
    }
    std::unique_ptr<Algebra> stack(new(std::nothrow) Algebra);
    if(!stack) return memory(o);
    if(!stack->parse(expr,r.env,variable)) {
        if(roots) return o.fail("Check polynomial","Use a single variable and powers from 0 to 8. For a search, include an interval.");
        return o.fail("Undefined","Check complex syntax, divisors, logarithm arguments and nesting.");
    }
    Poly& p=stack->term[0];
    if(roots) return polyRoots(p,o,"Complex roots");
    Z value=p.c[0];
    if(outer) {
        if(value.zero()) return o.fail("Undefined","The origin has no direction.");
        o.step("Principal argument","theta = atan2(imag,real)","The signs of both components determine the quadrant.");
        if(r.is("arg")) return direction(o,value.phase(),r.env,"Principal argument.");
        double angle=value.phase()*(r.env.degrees?180/Pi:1),radius=value.mag();
        if(!isfinite(radius)) return overflow(o);
        char a[42],b[42];
        fmtNumber(a,radius,Symbolic);
        fmtNumber(b,angle,Symbolic);
        copy(o.title,"Polar form");
        put(o.value,"%s < %s %s",a,b,r.env.degrees?"deg":"rad");
        put(o.decimal,"%.10g < %.10g %s",radius,angle,r.env.degrees?"deg":"rad");
        if(radius<=1e15) put(o.plot,"(%.12g,%.12g)",value.x,value.y);
        copy(o.detail,"Magnitude < angle");
        o.step("Magnitude","r = sqrt(real^2 + imag^2)","Measure the distance from the origin.");
        return true;
    }
    if(r.is("ln")) o.step("Principal logarithm","ln|z| + i*arg(z)","Take the argument in (-pi,pi].");
    else if(r.is("sqrt")) o.step("Principal root","sqrt(r)*exp(i*theta/2)","Choose the root with positive real part, or positive imaginary part on the axis.");
    else if(r.is("abs")) o.step("Magnitude","sqrt(real^2 + imag^2)","Measure distance from the origin.");
    else if(r.is("conj")) o.step("Conjugate","a + bi -> a - bi","Reflect the point across the real axis.");
    else if(r.is("exp")) o.step("Euler's formula","exp(a+bi) = exp(a)*(cos(b)+i*sin(b))","The phase is in radians.");
    else if(strchr(expr,'/')) o.step("Complex division","a/b = a*conj(b)/|b|^2","Use a real denominator.");
    else o.step("Collect real and imaginary","i^2 = -1","Combine like components after expanding products.");
    return complexValue(o,value,"Complex arithmetic");
}

bool imaginaryLiteral(const char* s) {
    while(*s) {
        if(!isalpha((unsigned char)*s)) { ++s; continue; }
        const char* start=s++;
        while(isalnum((unsigned char)*s) || *s=='_') ++s;
        if(s-start==1 && (*start=='i' || *start=='I')) return true;
    }
    return false;
}
bool among(const Request& r,const char* names) {
    size_t n=strlen(r.name);
    while(*names) {
        const char* next=strchr(names,' ');
        size_t len=next?size_t(next-names):strlen(names);
        if(len==n && !memcmp(r.name,names,n)) return true;
        if(!next) break;
        names=next+1;
    }
    return false;
}
}

bool advanced(const char* input,Answer& out,const Env& env) {
    char line[160],name[20]={};
    if(!input || strlen(input)>=sizeof(line)) return false;
    copy(line,input);
    char *s=trim(line),*p=s;
    int len=0;
    while(isalnum((unsigned char)*p) && len<int(sizeof(name))-1) name[len++]=tolower((unsigned char)*p++);
    p=trim(p);
    Request r{env,out,name,0,{}};
    if(*s=='[') {
        int depth=0;
        char* end=s;
        do {
            if(*end=='[') ++depth;
            if(*end==']') --depth;
            ++end;
        } while(*end && depth);
        if(depth) return false;
        end=trim(end);
        if(!*end || !strchr("*+-/",*end)) return false;
        name[0]=*end; name[1]=0;
        *end++=0;
        r.arg[0]=trim(s); r.arg[1]=trim(end); r.n=2;
        Scratch w(new(std::nothrow) Workspace);
        return w?matrices(r,*w):memory(out);
    }
    if(char* bracket=strchr(s,'[')) {
        char* end=bracket;
        while(end>s && isspace((unsigned char)end[-1])) --end;
        if(end>s && end[-1]=='*') {
            end[-1]=0;
            if(!isfinite(constant(s,env))) return false;
            r.name="*"; r.n=2;
            r.arg[0]=bracket; r.arg[1]=trim(s);
            Scratch w(new(std::nothrow) Workspace);
            return w?matrices(r,*w):memory(out);
        }
    }
    bool call=*p=='(';
    bool special=call && among(r,"arg polar rect roots");
    bool seriesOp=call && among(r,"seq sum prod");
    if(!special && !seriesOp && (imaginaryLiteral(s) || (call && among(r,"real re imag im conj"))))
        return complexRequest(r,s);
    if(!special && !seriesOp && (env.complexMode || strchr(s,'^') || strstr(s,"sqrt") || strstr(s,"ln(") || strstr(s,"log") ||
       (call && among(r,"sqrt ln log log10"))) && needsComplex(s,env))
        return complexRequest(r,s);
    if(!call) return false;
    bool vector=among(r,"dot cross norm angle proj");
    bool matrix=among(r,"det inv transpose rref rank eig lstsq");
    bool stats=among(r,"mean median mode wmean five sdpop sd cov corr linreg quadreg expreg tinterval expected");
    bool list=among(r,"multinomial diffs union intersect setdiff conv");
    bool integerOp=among(r,"gcd lcm choose perm fib");
    bool prog=among(r,"bin hex oct and or xor not shl shr asr rol ror signed popcount ascii");
    bool money=among(r,"payment npv irr cagr");
    bool chance=among(r,"zscore binompdf binomcdf geom hypergeom poisson normalcdf invnorm invt chi2right fright bayes");
    if(!(special || vector || matrix || stats || list || integerOp || seriesOp || prog || money || chance)) return false;
    char* args=unbox(p,'(',')');
    if(!args || !r.split(args)) return badArgs(out);
    if(special) return complexRequest(r,s,r.is("roots"));
    if(integerOp) return integers(r);
    if(seriesOp) return series(r);
    if(prog) return programmer(r);
    if(money) return finance(r);
    if(chance) return probability(r);
    Scratch w(new(std::nothrow) Workspace);
    if(!w) return memory(out);
    if(vector) return vectors(r,*w);
    if(matrix) return matrices(r,*w);
    if(stats) return statistics(r,*w);
    return lists(r,*w);
}
}
