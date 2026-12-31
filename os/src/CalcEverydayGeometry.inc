double geoNumber(const char *s,const Env &env) {
    Program p;
    return p.compile(s,env)&&!p.vars?p.run():NAN;
}
struct Point {double x=0,y=0,z=0;};
int getPoint(char *s,Point &pt,const Env &env) {
    char *body=inside(s,""),*v[3];
    if(!body) return 0;
    int n=split(body,v,3);
    if(n<2) return 0;
    pt.x=geoNumber(v[0],env); pt.y=geoNumber(v[1],env);
    pt.z=n==3?geoNumber(v[2],env):0;
    if(!std::isfinite(pt.x)||!std::isfinite(pt.y)||!std::isfinite(pt.z)||
       fabs(pt.x)>1e50||fabs(pt.y)>1e50||fabs(pt.z)>1e50) return 0;
    return n;
}
bool geoMeasure(char *s,const Env &env,const Dim &dim,double &v,const Unit *&unit) {
    unit=nullptr;
    for(char *p=s+1;*p;p++) {
        if(letter(p[-1])||(!letter(*p)&&*p!='"'&&*p!='\'')) continue;
        Standards st;
        const char *t=p;
        const Unit *u=unitOf(t,st);
        if(!u||*t) continue;
        if(u->dim!=dim) return false;
        unit=u;*p=0;break;
    }
    v=geoNumber(s,env);
    if(dim==angleD) v*=unit?unit->factor:env.degrees?piVal/180:1;
    return std::isfinite(v)&&fabs(v)<1e50;
}
bool geoAngle(char *s,const Env& env,double &angle) {
    const Unit *unit;
    return geoMeasure(s,env,angleD,angle,unit);
}
bool asPoint(Answer &out,const Point &pt,int n,const char *title) {
    copy(out.title,title);
    double x=pt.x==0?0:pt.x,y=pt.y==0?0:pt.y;
    if(n==2) {
        fmt(out.value,"(%.10g, %.10g)",x,y);
        fmt(out.plot,"(%.14g,%.14g)",x,y);
    } else fmt(out.value,"(%.10g, %.10g, %.10g)",x,y,pt.z);
    out.approx=rounded(pt.x)||rounded(pt.y)||rounded(pt.z);
    return true;
}
bool writeLine(Answer &out,const Point &p,double m,bool vertical,const char *title) {
    copy(out.title,title);
    if(vertical) {
        fmt(out.value,"x = %.10g",p.x);
        fmt(out.plot,"x=%.14g",p.x);
        out.step("Write a vertical line",out.value,"The horizontal coordinate is fixed.");
        return true;
    }
    double b=p.y-m*p.x;
    if(!std::isfinite(b)) return out.fail("Line out of range");
    if(b==0) b=0;
    char slope[40],intercept[40],term[48],line[96];
    if(!fraction(fabs(m),slope,sizeof slope)) {
        fmt(slope,"%.10g",fabs(m));out.approx=rounded(m);
    }
    if(!fraction(fabs(b),intercept,sizeof intercept)) {
        fmt(intercept,"%.10g",fabs(b));out.approx|=rounded(b);
    }
    if(m==0) fmt(out.value,"y = %s%s",b<0?"-":"",intercept);
    else {
        if(eq(slope,"1")) copy(term,"x");
        else if(char *den=strchr(slope,'/')) {
            *den++=0;
            fmt(term,"%sx/%s",eq(slope,"1")?"":slope,den);
        }
        else fmt(term,"%sx",slope);
        fmt(out.value,"y = %s%s%s%s",m<0?"-":"",term,b>0?" + ":b<0?" - ":"",b?intercept:"");
    }
    fmt(out.plot,"y=%.14g*x%+.14g",m,b);
    fmt(line,"b = %.9g - (%.9g)(%.9g) = %.9g",p.y,m,p.x,b);
    out.step("Find the intercept",line,"Substitute the point into y = mx + b and isolate b.");
    out.step("Write the line",out.value);
    return true;
}
bool throughPoint(char **a,bool perpendicular,Answer &out,const Env &env) {
    Point p;
    if(getPoint(a[1],p,env)!=2) return out.fail("Need a point (x,y)");
    const char *s=a[0];
    bool vertical=take(s,"x");
    if((!vertical&&!take(s,"y"))||!take(s,"=")) return out.fail("Use y = mx + b or x = c");
    double m=0;
    if(vertical) {
        if(!std::isfinite(geoNumber(s,env))) return out.fail("Need a constant x");
    } else {
        Program f;
        if(!f.compile(s,env)||(f.vars&~1)) return out.fail("Need a line in x");
        double b=f.run(0);
        m=f.run(1)-b;
        if(!std::isfinite(m)) return out.fail("Check line equation");
        for(double x:{-1.,2.,.371}) {
            double y=f.run(x);
            if(!std::isfinite(y)||fabs(y-b-m*x)>1e-11*(1+fabs(b)+fabs(y)))
                return out.fail("Need a straight line","Give the line in the form y = mx + b.");
        }
    }
    if(perpendicular) {
        if(vertical) {vertical=false;m=0;}
        else if(!m) vertical=true;
        else m=-1/m;
    }
    char line[80];
    if(vertical) fmt(line,"x = %.9g",p.x);
    else fmt(line,"m = %.10g",m);
    out.step(perpendicular?"Turn by 90 degrees":"Preserve the direction",line,
             perpendicular?"Use the negative reciprocal, or exchange horizontal and vertical.":"Parallel lines have the same slope.");
    return writeLine(out,p,m,vertical,perpendicular?"Perpendicular line":"Parallel line");
}
bool twoPoints(const char *cmd,char **a,Answer &out,const Env &env) {
    Point p,q;
    int n=getPoint(a[0],p,env);
    if(!n||getPoint(a[1],q,env)!=n) return out.fail("Need matching points","Use (x,y) for both points or (x,y,z) for both.");
    double dx=q.x-p.x,dy=q.y-p.y,dz=q.z-p.z;
    char line[96];
    if(eq(cmd,"midpoint")) {
        Point mid{(p.x+q.x)/2,(p.y+q.y)/2,(p.z+q.z)/2};
        asPoint(out,mid,n,"Midpoint");
        out.step("Average each coordinate",n==3?"(P + Q)/2":"((x1+x2)/2, (y1+y2)/2)");
        out.step("Midpoint",out.value);
        return true;
    }
    if(n==3) fmt(line,"dx = %.8g, dy = %.8g, dz = %.8g",dx,dy,dz);
    else fmt(line,"dx = %.10g, dy = %.10g",dx,dy);
    out.step("Subtract coordinates",line,"Subtract the starting point from the endpoint.");
    if(eq(cmd,"distance")) {
        double d=hypot(hypot(dx,dy),dz);
        numeric(out,d,"Distance");
        out.step("Use the Pythagorean theorem",n==3?"sqrt(dx^2 + dy^2 + dz^2)":"sqrt(dx^2 + dy^2)");
        out.step("Take the square root",out.value);
        if(n==2) fmt(out.plot,"segment((%.12g,%.12g),(%.12g,%.12g))",p.x,p.y,q.x,q.y);
        return true;
    }
    if(n!=2) return out.fail("Use two 2D points");
    if(!dx&&!dy) return out.fail("Coincident points","Two different points determine a unique line.");
    bool slope=eq(cmd,"slope"),segment=eq(cmd,"segment");
    double m=dx?dy/dx:0;
    if(slope&&!dx) {
        fmt(line,"x = %.10g",p.x);
        out.step("The run is zero",line,"Division by zero is undefined on a vertical line.");
        fmt(out.plot,"x=%.14g",p.x);
        fmt(out.value,"Undefined, x = %.10g",p.x);
        copy(out.title,"Vertical line");copy(out.detail,"The change in x is zero.");
        return true;
    }
    if(dx) {
        fmt(line,"m = %.9g / %.9g = %.9g",dy,dx,m);
        out.step("Divide rise by run",line,"Slope is the change in y divided by the change in x.");
    }
    if(slope) {
        numeric(out,m,"Slope");
        fmt(out.plot,"y=%.14g*x%+.14g",m,p.y-m*p.x);
        return true;
    }
    writeLine(out,p,m,!dx,segment?"Line segment":"Line");
    if(segment) {
        fmt(out.plot,"segment((%.12g,%.12g),(%.12g,%.12g))",p.x,p.y,q.x,q.y);
        double x=dx?p.x:p.y,y=dx?q.x:q.y;
        fmt(out.detail,"%.9g <= %c <= %.9g",fmin(x,y),dx?'x':'y',fmax(x,y));
        out.step("Restrict to the endpoints",out.detail,"Keep both endpoints and the points between them.");
    }
    return true;
}
bool polygonArea(char *s,Answer &out,const Env &env) {
    char *args[24];
    int n=split(s,args,24);
    if(n<3) return out.fail("Use 3 to 24 vertices");
    Point origin,prev;
    if(getPoint(args[0],origin,env)!=2) return out.fail("Use 2D points");
    double sum=0;
    for(int i=1;i<n;i++) {
        Point p;
        if(getPoint(args[i],p,env)!=2) return out.fail("Use 2D points");

        p.x-=origin.x;p.y-=origin.y;
        sum+=prev.x*p.y-prev.y*p.x;
        prev=p;
    }
    numeric(out,fabs(sum)/2,"Polygon area");
    char line[90];
    fmt(line,"Sum(x[i] y[i+1] - x[i+1] y[i]) = %.10g",sum);
    out.step("Close the polygon",line,"Use successive vertex pairs, including the last to the first.");
    out.step("Take half the magnitude",out.value,"Reversing the order of the vertices changes only the sign.");
    return true;
}
bool shapes(const char *cmd,char **a,int n,Answer &out,const Env &env,bool area,bool volume) {
    bool arc=eq(cmd,"arc"),sector=eq(cmd,"sector"),triangle=eq(cmd,"triangle"),
         circumference=eq(cmd,"circumference"),circle=eq(cmd,"circle"),
         sphere=eq(cmd,"sphere"),cylinder=eq(cmd,"cylinder"),cone=eq(cmd,"cone"),
         rectangle=eq(cmd,"rectangle"),box=eq(cmd,"box"),square=eq(cmd,"square"),cube=eq(cmd,"cube");
    int needed=triangle||box?3:cylinder||cone||arc||sector||rectangle?2:1;
    if(n!=needed) return out.fail("Check dimensions","Enter the radius first for a round shape.");
    int dim=arc||circumference?1:volume?3:2;
    if((volume&&!(sphere||box||cube||cylinder||cone))||(area&&(box||cube||arc||sector||circumference)))
        return out.fail("Check shape and operation");
    double x[3]={};
    const Unit *u=nullptr;
    for(int i=0;i<n;i++) {
        if(i==1&&(arc||sector)) {
            if(!geoAngle(a[i],env,x[i])) return out.fail("Check angle");
            continue;
        }
        const Unit *v;
        if(!geoMeasure(a[i],env,lengthD,x[i],v)||x[i]<=0) return out.fail("Use positive lengths");
        if(!i) u=v;
        else if(bool(u)!=bool(v)) return out.fail("Use matching dimensions");
        if(u&&v!=u) x[i]*=v->factor/u->factor;
    }
    double r=x[0],h=x[1],value=0;
    const char *title=volume?"Volume":"Area",*formula="",*classification=nullptr;
    bool withPi=false;
    char line[96],suffix[20]="";
    if(u) fmt(suffix," %s%s",u->name,dim==3?"^3":dim==2?"^2":"");
    if(triangle) {

        auto sortPair=[](double &a,double &b){if(a<b){double t=a;a=b;b=t;}};
        sortPair(x[0],x[1]);sortPair(x[1],x[2]);sortPair(x[0],x[1]);
        double a=x[0],b=x[1],c=x[2];
        fmt(line,"%.10g + %.10g > %.10g ?",c,b,a);
        out.step("Check the triangle",line,"The shorter sides together must exceed the longest.");
        if(c<=a-b) return out.fail("No triangle","The two shorter sides are too short.");
        double z=(b/a)*(b/a)+(c/a)*(c/a)-1;
        classification=fabs(z)<1e-12?"Right":z<0?"Obtuse":"Acute";
        fmt(line,"%.8g^2 %s %.8g^2 + %.8g^2",a,fabs(z)<1e-12?"=":z<0?">":"<",b,c);
        out.step("Classify the largest angle",line,classification);
        value=.25*sqrt((a+(b+c))*(c-(a-b))*(c+(a-b))*(a+(b-c)));
        fmt(line,"s = (%.8g + %.8g + %.8g) / 2 = %.9g",a,b,c,(a+b+c)/2);
        out.step("Find the semiperimeter",line);
        formula="A = sqrt(s(s-a)(s-b)(s-c))";title="Triangle";
    } else if(arc||sector) {
        fmt(line,"theta = %.10g rad",h);
        out.step("Convert the angle",line,"Arc and sector formulas use the central angle in radians.");
        value=sector?r*r*fabs(h)/2:r*fabs(h);
        title=sector?"Sector area":"Arc length";formula=sector?"A = r^2 * |theta| / 2":"L = r * |theta|";
        withPi=true;
    } else if(circle) {
        value=piVal*r*r;title="Circle area";formula="A = pi * r^2";withPi=true;
    } else if(circumference) {
        value=2*piVal*r;title="Circumference";formula="C = 2 * pi * r";withPi=true;
    } else if(cylinder) {
        value=area?2*piVal*r*(r+h):piVal*r*r*h;
        formula=area?"A = 2 * pi * r * (r + h)":"V = pi * r^2 * h";withPi=true;
    } else if(cone) {
        value=area?piVal*r*(r+hypot(r,h)):piVal*r*r*h/3;
        formula=area?"A = pi * r * (r + sqrt(r^2 + h^2))":"V = pi * r^2 * h / 3";withPi=true;
    } else if(sphere) {
        value=area?4*piVal*r*r:4*piVal*r*r*r/3;
        formula=area?"A = 4 * pi * r^2":"V = 4 * pi * r^3 / 3";withPi=true;
    } else if(square) {value=r*r;formula="A = s^2";}
    else if(cube) {value=r*r*r;formula="V = s^3";}
    else if(box) {value=r*h*x[2];formula="V = l * w * h";}
    else if(rectangle) {value=r*h;formula="A = w * h";}
    else return false;
    if(!std::isfinite(value)) return out.fail("Area or volume out of range");
    out.number=value;out.approx=rounded(value);copy(out.title,title);
    out.step("Apply the formula",formula,u?"Use the same length unit throughout.":"Substitute the given dimensions.");
    fmt(out.value,"%.10g%s",value,suffix);
    if(triangle&&!area) fmt(out.value,"%s triangle, area %.10g%s",classification,value,suffix);
    if(withPi&&value&&fraction(value/piVal,line,sizeof line,360)) {
        copy(out.decimal,out.value);
        char *den=strchr(line,'/');
        if(den) *den++=0;
        fmt(out.value,"%spi%s%s%s",eq(line,"1")?"":line,den?"/":"",den?den:"",suffix);
        out.approx=false;
    }
    out.step("Compute the result",out.value,out.decimal);
    if(u) {
        Dim d=dim==3?volumeD:dim==2?areaD:lengthD;
        for(const Unit &target:unitList) {
            if(target.dim!=d||eq(suffix+1,target.name)) continue;
            fmt(line,"%.10g %s",value*pow(u->factor,dim)/target.factor,target.name);
            out.unit(line);
            if(out.nunits==6) break;
        }
    }
    return true;
}
bool geometry(char *s,Answer &out,const Env &env) {
    char *body=inside(s,"area");
    bool area=body,volume=false;
    if(area) {
        if(char *list=inside(body,"",'[',']')) return polygonArea(list,out,env);
    } else if((body=inside(s,"volume"))) volume=true;
    if(body) s=body;
    const char *cmd=nullptr;
    for(const char *key:{"distance","midpoint","slope","segment","line","parallel","perpendicular","rotate","circle",
                         "arc","sector","circumference","triangle","sphere","cylinder","cone","rectangle","square","cube","box"}) {
        if(eq(key,"parallel")&&!strchr(s,'=')) continue;
        if((body=inside(s,key))) {cmd=key;break;}
    }
    if(!cmd) return false;
    char *args[3];int n=split(body,args,3);
    if(n<1) return out.fail("Check geometry arguments");
    if(eq(cmd,"distance")||eq(cmd,"midpoint")||eq(cmd,"slope")||eq(cmd,"line")||eq(cmd,"segment")) {
        if(n!=2) return out.fail("Need two points");
        return twoPoints(cmd,args,out,env);
    }
    if(eq(cmd,"parallel")||eq(cmd,"perpendicular")) {
        if(n!=2) return out.fail("Use a line and point");
        return throughPoint(args,eq(cmd,"perpendicular"),out,env);
    }
    if(eq(cmd,"rotate")||(eq(cmd,"circle")&&!area&&!volume)) {
        Point p;
        if(n!=2||getPoint(args[0],p,env)!=2) return out.fail("Use a point and value");
        if(eq(cmd,"rotate")) {
            double t;
            if(!geoAngle(args[1],env,t)) return out.fail("Check angle");
            double c=cos(t),sn=sin(t);
            if(fabs(c)<1e-15) c=0;
            if(fabs(sn)<1e-15) sn=0;
            Point q{p.x*c-p.y*sn,p.x*sn+p.y*c};
            asPoint(out,q,2,"Rotation");
            out.step("Rotate about the origin","(x cos(t) - y sin(t), x sin(t) + y cos(t))","Positive angles rotate counterclockwise.");
            out.step("Rotated coordinates",out.value);
            return true;
        }
        double r=geoNumber(args[1],env);
        if(!(r>0&&r<1e50)) return out.fail("Use a positive radius");
        char horizontal[32]="x^2",vertical[32]="y^2";
        if(p.x) fmt(horizontal,"(x%+.10g)^2",-p.x);
        if(p.y) fmt(vertical,"(y%+.10g)^2",-p.y);
        fmt(out.value,"%s + %s = %.10g",horizontal,vertical,r*r);
        fmt(out.plot,"(x%+.14g)^2+(y%+.14g)^2=%.14g",-p.x,-p.y,r*r);
        copy(out.title,"Circle");
        out.step("Use center and radius","(x-h)^2 + (y-k)^2 = r^2","All points on the circle are the same distance from (h,k).");
        out.step("Substitute the values",out.value);
        return true;
    }
    if(!area&&!volume&&(eq(cmd,"sphere")||eq(cmd,"cylinder")||eq(cmd,"cone")||eq(cmd,"box")||eq(cmd,"cube"))) volume=true;
    return shapes(cmd,args,n,out,env,area,volume);
}
