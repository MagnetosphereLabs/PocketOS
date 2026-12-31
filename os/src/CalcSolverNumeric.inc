bool Engine::search(int k,double lo,double hi,bool all){
    Text t;Cuts found,holes;Rat r=rat(k);
    if(r.ok()){
        Cuts candidates;if(!zeros(r.a,candidates)||!poles(k,holes))return fail();
        if(r.a.zero()){
            t.add("All points in interval");
            bool first=true;
            for(int i=0;i<holes.n;i++)if(holes.x[i]>=lo&&holes.x[i]<=hi){
                t.add(first?" except ":", ");first=false;t.num(holes.x[i]);
            }
            return done(t,"Zeros");
        }
        for(int i=0;i<candidates.n;i++){
            double x=candidates.x[i];
            if(x<lo||x>hi||!near(at(k,x),0,1e-8))continue;
            bool ok=true;for(int j=0;j<holes.n;j++)ok&=!near(x,holes.x[j]);
            if(ok)found.add(x);
            if(ok&&!all)break;
        }
        out.step("Isolate polynomial roots",arg[0],"Derivative zeros separate monotone intervals and reveal repeated roots.");
        if(!found.n){
            for(int i=0;i<holes.n;i++)if(holes.x[i]>=lo&&holes.x[i]<=hi){
                t.add("Discontinuity at ");t.num(holes.x[i]);t.add(". No root.");
                return done(t,"Interval check","A sign change through a pole is not a zero.");
            }
            return answer("No root in interval","Interval check");
        }
        for(int i=0;i<found.n;i++){int a,b;if(!fraction(found.x[i],a,b))out.approx=true;}
    }else{
        int segments=all?256:1;
        double a=lo,fa=at(k,a);
        out.step("Bracket sign changes",arg[0],"Bisect a sign-changing interval and verify the residual.");
        if(!fa)found.add(a);
        for(int i=1;i<=segments&&(all||!found.n);i++){
            if(aborted())return false;
            double b=lo+(hi-lo)*i/segments,fb=at(k,b);
            if(!fb)found.add(b);
            if(!isfinite(fb))holes.add(b);
            if(isfinite(fa)&&isfinite(fb)&&((fa<0&&fb>0)||(fa>0&&fb<0))){
                double l=a,h=b;
                for(int j=0;j<64;j++){
                    double x=(l+h)*.5,v=at(k,x);
                    if(!isfinite(v)){holes.add(x);break;}
                    if(!v||x==l||x==h||j==63){
                        if(fabs(v)<1e-9)found.add(x);else holes.add(x);
                        break;
                    }
                    if((v<0)==(fa<0))l=x;else h=x;
                }
            }
            a=b;fa=fb;
        }
        if(found.full)return fail("Use a smaller interval.");
        if(!found.n)return answer("No verified root","Search inconclusive",holes.n?"Check discontinuities or narrow the interval.":"Choose a sign-changing interval or use roots().");
        out.approx=true;
    }
    if(found.n==1)out.number=found.x[0];
    t.add("%s %s ",var[0],out.approx?"~":"=");found.show(t,out.approx);
    double residual=0;
    for(int i=0;i<found.n;i++)residual=fmax(residual,fabs(at(k,found.x[i])));
    Text check;check.add("Largest |f(%s)| = %.3g",var[0],residual);
    out.step("Check residuals",check,"Substitute each candidate into the original expression.");
    return done(t,all?"Verified candidates":"Root",all&&!r.ok()?"A finite scan can miss other roots.":check.s);
}
bool Engine::extreme(int k,double lo,double hi,bool maximum){
    auto score=[&](double x){double v=at(k,x);return maximum?v:-v;};
    double best=lo,val=score(lo);
    if(!isfinite(val)||!isfinite(score(hi)))return out.fail("Check endpoints");
    auto offer=[&](double x){
        if(x>=lo&&x<=hi){
            double v=score(x);if(isfinite(v)&&v>val){val=v;best=x;}
        }
    };
    offer(hi);
    Poly p=poly(k);
    if(p.n>=0){
        Cuts crit;if(!zeros(p.deriv(),crit))return fail();
        for(int i=0;i<crit.n;i++)offer(crit.x[i]);
        Text d;p.deriv().show(d,var[0]);d.add(" = 0");
        out.step("Stationary points",d,"Solve for critical points, keeping those in the interval.");
    }else{
        Rat ratfn=rat(k);
        if(ratfn.ok()){
            Cuts holes;if(!poles(k,holes))return fail();
            for(int i=0;i<holes.n;i++)if(holes.x[i]>=lo&&holes.x[i]<=hi)return out.fail("Discontinuity in interval");
        }
        const int N=96;double step=(hi-lo)/N;
        for(int i=1;i<N;i++){
            if(aborted())return false;
            double a=lo+i*step;if(!isfinite(score(a)))return out.fail("Discontinuity in interval");
            offer(a);
        }
        double a=fmax(lo,best-step),b=fmin(hi,best+step);
        for(int j=0;j<64;j++){
            double u=(2*a+b)/3,v=(a+2*b)/3;
            offer(u);offer(v);
            if(score(u)<score(v))a=u;else b=v;
        }

        if(step){
            double candidate=lo+round((best-lo)/step)*step;
            if(near(candidate,best,1e-7)&&near(score(candidate),val,1e-15)){
                best=candidate;val=score(best);
            }
        }
        out.step("Refine best sample",arg[0],"Narrow the best sampled interval by comparing interior values.");
        out.approx=true;
    }
    Text ends;ends.add("f(");ends.num(lo);ends.add(") = ");ends.num(at(k,lo));ends.add(", f(");ends.num(hi);ends.add(") = ");ends.num(at(k,hi));
    out.step("Compare endpoints",ends,"An endpoint can be the absolute extremum.");
    out.number=maximum?val:-val;
    Text t;t.add(maximum?"Maximum ":"Minimum ");t.num(out.number,out.approx);t.add(" at %s = ",var[0]);t.num(best);
    return done(t,"Extremum",out.approx?"Local refinement after a finite scan. Other peaks may exist.":"Compared every stationary point and endpoint.");
}

bool Engine::quadrature(int k,double lo,double hi){
    if(lo==hi)return scalar(0,"Definite integral");
    Rat r=rat(k);
    if(r.ok()){
        Cuts singular;if(!poles(k,singular))return fail();
        for(int i=0;i<singular.n;i++){
            double x=singular.x[i];
            if(x>=fmin(lo,hi)&&x<=fmax(lo,hi)){
                Text t;t.add(near(r.a.at(x))?"Hole at %s = ":"Diverges at %s = ",var[0]);t.num(x);
                out.step("Check denominator",t,"The original integrand is undefined here.");
                return done(t,"Improper integral","A symmetric principal value is a different calculation.");
            }
        }
    }
    struct Panel {double a,b,l,m,r,tol;int depth;};
    Panel pending[16];
    int h=1,checks=0;
    pending[0]={lo,hi,at(k,lo),at(k,(lo+hi)*.5),at(k,hi),1e-10,0};
    double result=0,error=0;
    while(h){
        if(aborted())return false;
        Panel p=pending[--h];
        double mid=(p.a+p.b)*.5,u=at(k,(p.a+mid)*.5),v=at(k,(p.b+mid)*.5);
        double coarse=(p.b-p.a)*(p.l+4*p.m+p.r)/6;
        double fine=(p.b-p.a)*(p.l+4*u+2*p.m+4*v+p.r)/12;
        if(!isfinite(fine)||!isfinite(coarse))return out.fail("Undefined on interval","Check for poles or split the interval.");
        double delta=(fine-coarse)/15;
        if(fabs(delta)<=p.tol+1e-12*fabs(fine)){
            result+=fine+delta;error+=fabs(delta);
        }else{
            if(p.depth==14||h+2>16||checks>=2048)return fail("Quadrature did not converge. Split the interval.");
            pending[h++]={mid,p.b,p.m,v,p.r,p.tol*.5,p.depth+1};
            pending[h++]={p.a,mid,p.l,u,p.m,p.tol*.5,p.depth+1};
        }
        checks++;
    }
    Text info;info.add("%d samples, estimated error %.2g",2*checks+3,error);
    out.step("Adaptive Simpson rule",arg[0],"Compare a panel with two half-panels. Refine while they disagree.");
    return scalar(result,"Numerical integral",true,info);
}

bool Engine::newton(int dim){
    if(argc!=3||nr<1||nr>3||nr!=dim)return fail("Use one starting guess per variable.");
    char* guess[3]={arg[2]};int count=arg[2][0]=='['?parts(arg[2],guess,3,true):1;
    if(count!=nr)return fail("Match guesses to equations.");
    double x[3]{};
    for(int i=0;i<nr;i++){
        if(rel[i].op!='='||((nd[rel[i].a].dep|nd[rel[i].b].dep)>=(1<<nr)))return fail("Use one equation per specified variable.");
        x[i]=fixed(guess[i]);if(bad)return fail();
    }
    auto residual=[&](int i){return at(rel[i].a,x[0],x[1],x[2])-at(rel[i].b,x[0],x[1],x[2]);};
    for(int it=0;it<=32;it++){
            if(aborted())return false;
        double m[3][4]{},norm=0;int piv[3]{};
        for(int i=0;i<nr;i++){
            m[i][nr]=-residual(i);if(!isfinite(m[i][nr]))return fail("The iterate left the function domain.");
            norm=fmax(norm,fabs(m[i][nr]));
        }
        if(norm<1e-11){
            Text t,detail;
            t.add("(");for(int i=0;i<nr;i++)t.add("%s%s",i?", ":"",var[i]);
            t.add(") ~ (");for(int i=0;i<nr;i++){if(i)t.add(", ");t.num(x[i],true);}t.add(")");
            detail.add("%d Newton steps, max residual %.2g. Other roots may exist.",it,norm);
            out.step("Newton iteration","J(x) * step = -F(x)","Estimate the Jacobian using centered differences and solve for the next step.");
            out.approx=true;if(nr==1)out.number=x[0];
            return done(t,"Local solution",detail);
        }
        for(int j=0;j<nr;j++){
            double saved=x[j],h=1e-5*(1+fabs(saved));
            for(int i=0;i<nr;i++){
                x[j]=saved+h;double a=residual(i);x[j]=saved-h;double b=residual(i);
                m[i][j]=(a-b)/(2*h);if(!isfinite(m[i][j]))return fail("Use a different starting guess.");
            }
            x[j]=saved;
        }
        if(reduceRows(m,nr,nr,piv)!=nr)return fail("Singular Jacobian. Try a different starting guess.");
        for(int j=0;j<nr;j++)x[j]+=m[j][nr];
    }
    return fail("Newton iteration did not converge in 32 steps.");
}
bool Engine::ode(){
    if(argc!=7||!variable(arg[1])||!variable(arg[2])||eq(arg[1],arg[2]))return fail("Use (rhs,x,y,x0,y0,step,count).");
    var[1][0]=arg[2][0];
    int k=parse(arg[0]);if(!k||nd[k].dep>3)return fail();
    double x=fixed(arg[3]),y=fixed(arg[4]),h=fixed(arg[5]),count=fixed(arg[6]);
    if(bad||floor(count)!=count||count<0||count>512)return fail("Use an integer step count from 0 to 512.");
    bool rk=eq(cmd,"rk4");
    out.step(rk?"Runge-Kutta slopes":"Euler slope",rk?"y_next = y + h*(a+2b+2c+d)/6":"y_next = y + h*f(x,y)",
             rk?"Use the start, two midpoints and the endpoint.":"Use the derivative at the start of each step.");
    Text t;
    for(int i=0;i<=int(count);i++){
            if(aborted())return false;
        t=Text();t.add("%s(",var[1]);t.num(x,true);t.add(") ~ ");t.num(y,true);
        if(i==int(count))break;
        if(i<3)out.step(i?"Advance":"Initial point",t);
        double a=at(k,x,y);
        if(rk){
            double b=at(k,x+h/2,y+h*a/2),c=at(k,x+h/2,y+h*b/2),d=at(k,x+h,y+h*c);
            y+=h*(a+2*b+2*c+d)/6;
        }else y+=h*a;
        x+=h;if(!isfinite(x)||!isfinite(y))return out.fail("Step outside domain");
    }
    out.number=y;out.approx=true;
    return done(t,rk?"Runge-Kutta 4":"Euler estimate");
}
bool Engine::interpolate(){
    if(argc!=2)return fail("Use polyInterp([[x,y],...],value).");
    char* points[12];int count=parts(arg[0],points,12,true);
    if(count<1)return fail("Supply 1 to 12 distinct points.");
    double x[12],a[12],target=fixed(arg[1]);
    for(int i=0;i<count;i++){
        char* v[2];if(parts(points[i],v,2,true)!=2)return fail();
        x[i]=fixed(v[0]);a[i]=fixed(v[1]);if(bad)return fail();
    }
    for(int j=1;j<count;j++)for(int i=count-1;i>=j;i--){
        if(near(x[i],x[i-j],1e-14))return out.fail("Repeated x coordinate");
        a[i]=(a[i]-a[i-1])/(x[i]-x[i-j]);
    }
    Text t;t.add("[");for(int i=0;i<count;i++){if(i)t.add(", ");t.num(a[i]);}t.add("]");
    out.step("Divided differences",t,"Divide successive changes by the corresponding span in x.");
    double v=a[count-1];for(int i=count-2;i>=0;i--)v=v*(target-x[i])+a[i];
    return scalar(v,"Interpolated value");
}
bool Engine::numeric(){
    if(eq(cmd,"polyinterp"))return interpolate();
    if(eq(cmd,"rk4")||eq(cmd,"euler"))return ode();
    if(argc<3||!variable(arg[1]))return fail();
    int k=parse(arg[0]);if(!k||nd[k].dep>1)return fail("Use an expression in the specified variable.");
    copy(out.plot,arg[0]);
    if(eq(cmd,"nintegrate")){
        if(argc!=4)return fail("Supply both integral bounds.");
        double lo=fixed(arg[2]),hi=fixed(arg[3]);if(bad)return fail();
        return quadrature(k,lo,hi);
    }
    if(argc!=3)return fail();
    if(eq(cmd,"ndiff")){
        double x=fixed(arg[2]),v=at(k,x),h=(1+fabs(x))*1e-4;
        if(bad||!isfinite(v))return out.fail("Undefined at point");
        double left=0,right=0;
        for(int i=0;i<2;i++){
            double s=i?h:-h;
            double d1=(at(k,x+s)-v)/s,d2=(at(k,x+s/2)-v)/(s/2);
            if(i)right=2*d2-d1;else left=2*d2-d1;
        }
        Text slopes;slopes.add("Left %.9g, right %.9g",left,right);
        out.step("One-sided slopes",slopes,"Compare each difference quotient at two step sizes.");
        if(!near(left,right,1e-6)){
            Text t;t.add("No derivative at ");t.num(x);
            return done(t,"Derivative check","The one-sided slopes disagree or are undefined.");
        }
        double coarse=(at(k,x+h)-at(k,x-h))/(2*h);
        double fine=(at(k,x+h/2)-at(k,x-h/2))/h;
        double estimate=(4*fine-coarse)/3;
        return scalar(estimate,"Slope",true,slopes);
    }
    double lo,hi;if(!interval(arg[2],lo,hi))return fail("Supply a closed interval [lo,hi].");
    if(eq(cmd,"root")||eq(cmd,"roots"))return search(k,lo,hi,eq(cmd,"roots"));
    if(eq(cmd,"minimum")||eq(cmd,"maximum"))return extreme(k,lo,hi,eq(cmd,"maximum"));
    return false;
}
