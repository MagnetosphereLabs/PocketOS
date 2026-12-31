void Engine::render(int k,Text& s,int parent){
    if(!k||s.size()>=159)return;
    Node t=nd[k];int f=t.op;
    int prec=(f=='+'||f=='-')?1:(f=='*'||f=='/')?2:f==NEG?3:f=='^'?4:5;
    if(f==NUM){
        int p=0,q=1;
        if(fraction(t.val,p,q)&&q!=1)prec=2;
        else if(t.val<0)prec=3;
    }
    if(prec<parent)s.add("(");
    if(f==NUM){
        if(t.val==EUL)s.add("e");else if(t.val==PI)s.add("pi");else s.num(t.val);
    }else if(f==VAR)s.add("%c",char(t.val));
    else if(f==NEG){s.add("-");render(t.l,s,prec);}
    else if(f>=SQRT){s.add("%s(",fnames[f-SQRT]);render(t.l,s);s.add(")");}
    else{
        render(t.l,s,prec+(f=='^'));
        if(f=='+'||f=='-')s.add(" %c ",f);
        else{

            Node left=nd[t.l],right=nd[t.r];
            while(right.op=='^')right=nd[right.l];
            bool implicit=f=='*'&&left.op==NUM&&left.val==floor(left.val)&&
                          (right.op!=NUM||right.val==EUL||right.val==PI);
            if(!implicit)s.add("%c",f);
        }
        render(t.r,s,prec+(f=='/'||f=='-'||(f=='*'&&nd[t.r].op=='/')));
    }
    if(prec<parent)s.add(")");
}

int Engine::op(int f,int l,int r){
    if(!l||bad)return 0;
    auto a=nd[l],b=nd[r];
    if(a.op==NUM&&(!r||b.op==NUM)){
        double v=apply(f,a.val,b.val);if(isfinite(v))return num(v);bad=true;return 0;
    }
    if(f==NEG&&a.op==NEG)return a.l;
    if(f=='+'||f=='-'){
        if(a.op==NUM&&a.val==0)return f=='+'?r:op(NEG,r);
        if(b.op==NUM&&b.val==0)return l;
        if(b.op==NEG)return op(f=='+'?'-':'+',l,b.l);
        if(l==r)return f=='+'?op('*',num(2),l):num(0);

        if(f=='+'&&a.op=='+'&&b.op=='-'&&a.l==b.r&&a.r==b.l)return op('*',num(2),a.r);
        if(f=='-'&&a.op=='-'&&b.op=='+'&&a.l==b.r&&a.r==b.l)return op('*',num(-2),a.r);
    }
    if(f=='*'){
        if((a.op==NUM&&!a.val)||(b.op==NUM&&!b.val))return num(0);
        if(a.op==NUM&&a.val==1)return r;
        if(b.op==NUM&&b.val==1)return l;
        if(a.op==NEG||b.op==NEG)return op(NEG,op('*',a.op==NEG?a.l:l,b.op==NEG?b.l:r));
        if(a.op=='/'&&((nd[a.r].op==VAR&&b.op==VAR&&nd[a.r].val==b.val)||a.r==r))return a.l;
        if(b.op=='/'&&((nd[b.r].op==VAR&&a.op==VAR&&nd[b.r].val==a.val)||b.r==l))return b.l;
        if(b.op==NUM)return op('*',r,l);
        if(a.op=='*'&&b.op=='*'&&nd[a.l].op==NUM&&nd[b.l].op==NUM){
            double c=nd[a.l].val*nd[b.l].val;return op('*',num(c),op('*',b.r,a.r));
        }
        if(a.op==NUM&&b.op=='*'&&nd[b.l].op==NUM)return op('*',num(a.val*nd[b.l].val),b.r);
        if(b.op==VAR&&a.op!=NUM)return node('*',r,l);
    }
    if(f=='/'){
        if(a.op==NUM&&!a.val)return num(0);
        if(b.op==NUM&&b.val==1)return l;
        if(a.op=='*'&&b.op=='*'&&nd[a.l].op==NUM&&nd[b.l].op==NUM&&nd[a.l].val==nd[b.l].val)
            return op('/',a.r,b.r);
    }
    if(f=='^'&&b.op==NUM){
        if(!b.val)return num(1);
        if(b.val==1)return l;
    }
    for(int i=n;i>0;i--)if(nd[i].op==f&&nd[i].l==l&&nd[i].r==r)return i;
    return node(f,l,r);
}
int Engine::deriv(int k,int index){

    unsigned char d[NODES]{};d[k]=1;
    for(int i=k;i>0;i--)if(d[i]){
        Node& a=nd[i];d[a.l]=1;d[a.r]=1;
    }
    int zero=num(0),one=num(1);d[0]=0;
    for(int i=1;i<=k&&!bad;i++)if(d[i]){
        Node f=nd[i];int l=f.l,r=f.r,a=d[l],b=d[r];
        if(!(f.dep&(1<<index))){d[i]=zero;continue;}
        int outer=0;
        switch(f.op){
            case VAR:d[i]=one;continue;
            case NEG:d[i]=op(NEG,a);continue;
            case '+':case '-':d[i]=op(f.op,a,b);continue;
            case '*':d[i]=op('+',op('*',a,r),op('*',l,b));continue;
            case '/':d[i]=op('/',op('-',op('*',a,r),op('*',l,b)),op('^',r,num(2)));continue;
            case '^':
                if(!(nd[r].dep&(1<<index))){
                    outer=op('*',r,op('^',l,op('-',r,one)));
                }else if(!(nd[l].dep&(1<<index))){
                    int scale=nd[l].op==NUM&&nd[l].val==EUL?one:op(LN,l);
                    d[i]=op('*',op('*',scale,i),b);continue;
                }else{
                    d[i]=op('*',i,op('+',op('*',b,op(LN,l)),op('/',op('*',r,a),l)));continue;
                }
                break;
            case SQRT:outer=op('/',one,op('*',num(2),i));break;
            case LN:outer=op('/',one,l);break;
            case LG:outer=op('/',one,op('*',l,num(log(10.))));break;
            case EXP:outer=i;break;
            case SIN:outer=op(COS,l);break;
            case COS:outer=op(NEG,op(SIN,l));break;
            case TAN:outer=op('/',one,op('^',op(COS,l),num(2)));break;
            case SINH:outer=op(COSH,l);break;
            case COSH:outer=op(SINH,l);break;
            case ABS:outer=op('/',l,i);break;
            case ATAN:outer=op('/',one,op('+',one,op('^',l,num(2))));break;
            default:return 0;
        }
        if(env.degrees&&f.op>=SIN&&f.op<=TAN)outer=op('*',num(PI/180),outer);
        d[i]=op('*',outer,a);
    }
    return bad?0:d[k];
}

bool Engine::integral(int k,const Poly& p){
    if(argc!=2&&argc!=4)return fail("Use integrate(expression,x[,lower,upper]).");
    bool definite=argc==4;
    double lo=0,hi=0;
    if(definite){lo=fixed(arg[2]);hi=fixed(arg[3]);if(bad)return fail();}
    Text t;
    if(p.n>=0&&p.n<DEG){
        Poly anti;anti.n=p.n+1;
        for(int i=0;i<=p.n;i++)anti.c[i+1]=p.c[i]/(i+1);
        anti.trim();anti.show(t,var[0]);
        out.step("Raise each exponent",t,"Integrate x^n as x^(n+1)/(n+1) for n != -1.");
        if(definite){
            Text difference;difference.add("F(");difference.num(hi);difference.add(") - F(");difference.num(lo);difference.add(")");
            out.step("Evaluate the bounds",difference,"Subtract the lower value from the upper value.");
            return scalar(anti.at(hi)-anti.at(lo),"Definite integral");
        }
        t.add(" + C");return done(t,"Antiderivative","C is a real constant.");
    }
    Rat r=rat(k);
    if(r.ok()&&!r.a.n&&r.b.n==1){
        double c=r.a.c[0]/r.b.c[1],pole=-r.b.c[0]/r.b.c[1];
        Text d;d.add("%s != ",var[0]);d.num(pole);
        if(c==-1)t.add("-");else if(c!=1){t.num(c);if(floor(c)!=c)t.add("*");}
        t.add("ln|");r.b.show(t,var[0]);t.add("|");
        out.step("Logarithmic integral",t,"For a linear denominator divide by its slope.");
        if(!definite){t.add(" + C, %s",d.s);return done(t,"Antiderivative");}
        if(pole>=fmin(lo,hi)&&pole<=fmax(lo,hi))return answer("Diverges","Definite integral",d);
        return scalar(c*log(fabs(r.b.at(hi)/r.b.at(lo))),"Definite integral",true);
    }
    Node f=nd[k];int trig=f.op=='^'?nd[f.l].op:f.op;
    bool sq=f.op=='^'&&nd[f.r].op==NUM&&nd[f.r].val==2;
    if((sq||f.op!= '^')&&(trig==SIN||trig==COS)){
        auto angle=poly(sq?nd[f.l].l:f.l);
        if(angle.n==1){
            double scale=env.degrees?PI/180:1,a=angle.c[1]*scale;
            auto evalAnti=[&](double x){
                double u=scale*angle.at(x);
                if(sq)return x/2+(trig==SIN?-1:1)*sin(2*u)/(4*a);
                return (trig==SIN?-cos(u):sin(u))/a;
            };
            if(sq){
                out.step("Double-angle identity",trig==SIN?"sin(u)^2 = (1-cos(2u))/2":"cos(u)^2 = (1+cos(2u))/2","Integrate the constant and the cosine separately.");
                t.add("%s/2 %c sin(2*(",var[0],trig==SIN?'-':'+');angle.show(t,var[0]);t.add("))/(");t.num(4*a);t.add(")");
            }else{
                t.add(trig==SIN?"-cos(":"sin(");angle.show(t,var[0]);t.add(")/(");t.num(a);t.add(")");
            }
            out.step("Antiderivative",t,"Use the slope of the linear angle.");
            if(!definite){t.add(" + C");return done(t,"Antiderivative");}
            double v=evalAnti(hi)-evalAnti(lo);if(fabs(v)<1e-14)v=0;
            int nume,den;
            if(v&&fraction(v/PI,nume,den,120)){
                Text exact;exact.angle(v,false);out.number=v;snprintf(out.decimal,sizeof out.decimal,"%.11g",v);
                return done(exact,"Definite integral");
            }
            return scalar(v,"Definite integral");
        }
    }
    if(definite)return quadrature(k,lo,hi);
    return fail("Use bounds for a numerical integral.");
}

bool Engine::series(int k){
    if(argc!=4||!eq(arg[3],"inf"))return fail("Use sum(term,k,start,inf).");
    double start=fixed(arg[2]);
    if(bad||floor(start)!=start||nd[k].dep>1)return fail("Use an integer starting index.");

    for(int i=nd[k].first;i<=k;i++){
        Node t=nd[i];double ratio=NAN;
        if(!t.dep)ratio=1;
        else if(t.op=='^'&&!nd[t.l].dep){
            Poly exponent=poly(t.r);if(exponent.n==1)ratio=pow(at(t.l),exponent.c[1]);
        }else if(t.op=='*'||t.op=='/')ratio=apply(t.op,values[t.l],values[t.r]);
        else if(t.op==NEG)ratio=values[t.l];
        values[i]=ratio;
    }
    double ratio=values[k],initial=at(k,start);
    if(!isfinite(initial)||!isfinite(ratio))return fail("Use a geometric series with linear exponents.");
    Text text;text.add("a = ");text.num(initial);text.add(", r = ");text.num(ratio);
    out.step("Geometric series",text,"The constant ratio comes from one increment of the exponent.");
    if(!initial)return scalar(0,"Series sum");
    if(fabs(ratio)>=1)return answer("Diverges","Series","A nonzero geometric series requires |r| < 1.");
    out.step("Sum the series","a/(1-r)","The ratio has absolute value below one.");
    return scalar(initial/(1-ratio),"Series sum");
}

bool Engine::calculus(){
    if(argc<2||!variable(arg[1]))return fail("Supply a variable as the second argument.");
    Text t;
    if(eq(cmd,"implicitdiff")){
        if(argc!=3||!variable(arg[2])||eq(arg[1],arg[2]))return fail("Use implicitDiff(equation,y,x).");
        var[1][0]=arg[2][0];
        if(!relations(arg[0])||nr!=1||rel[0].op!='=')return fail();
        int f=op('-',rel[0].a,rel[0].b);
        int dx=deriv(f,1),dy=deriv(f,0);if(!dx||!dy)return fail();
        if(nd[dy].op==NUM&&!nd[dy].val)return out.fail("Zero partial derivative");
        int v=op('/',dx,dy);if(!v)return fail();
        t.add("d%s/d%s = -",var[0],var[1]);render(v,t,3);
        Text condition;render(nd[v].op=='/'?nd[v].r:dy,condition);condition.add(" != 0");
        out.step("Implicit differentiation","F_x + F_y * dy/dx = 0","Differentiate along the curve F(x,y)=0.");
        out.step("Isolate the slope","dy/dx = -F_x/F_y",condition);
        return done(t,"Implicit derivative",condition);
    }
    int k=parse(arg[0]);if(!k)return fail();
    copy(out.plot,arg[0]);
    if(eq(cmd,"sum"))return series(k);
    for(int i=nd[k].first;i<=k;i++){
        Node f=nd[i];
        if((f.op=='/'&&!nd[f.r].dep&&at(f.r)==0)||(!f.dep&&!isfinite(at(i))))
            return out.fail("Undefined constant","Check logarithms, powers and denominators.");
    }
    if(nd[k].dep>1&&!eq(cmd,"diff"))return fail("Use a function of the specified variable.");
    Poly p=poly(k);
    if(eq(cmd,"integrate"))return integral(k,p);
    if(eq(cmd,"diff")){
        if(argc>3)return fail("Use diff(expression,x[,order]).");
        double order=argc==3?fixed(arg[2]):1;
        if(bad||order<1||order>6||order!=floor(order))return fail("Use derivative order 1 to 6.");
        bool chain=nd[k].op=='^'&&nd[nd[k].l].op!=VAR;
        if(p.n>=0&&!chain){
            for(int i=0;i<int(order);i++)p=p.deriv();
            p.show(t,var[0]);out.step("Power rule",arg[0],"Multiply by the exponent, reduce it by one and drop constants.");
            if(!p.n)out.number=p.c[0];
        }else{
            for(int i=0;i<int(order);i++){
                int prev=k;k=deriv(k,0);if(!k)return fail("Try a lower derivative order.");
                t=Text();render(k,t);
                switch(nd[prev].op){
                    case '*':out.step("Product rule",t,"(u*v)' = u'*v + u*v'");break;
                    case '/':out.step("Quotient rule",t,"(u/v)' = (u'*v - u*v')/v^2");break;
                    default:out.step("Chain and sum rules",t,"Differentiate outer functions and multiply by inner derivatives.");break;
                }
            }
        }
        if(strstr(arg[0],"ln(")){
            for(int i=1;i<=n;i++)if(nd[i].op==LN){t.add(", ");render(nd[i].l,t);t.add(" > 0");break;}
        }else if(strchr(arg[0],'/')){
            for(int i=1;i<=n;i++)if(nd[i].op=='/'&&nd[nd[i].r].dep){t.add(", ");render(nd[i].r,t);t.add(" != 0");break;}
        }
        return done(t,"Derivative");
    }
    if(argc!=3&&!(argc==4&&eq(cmd,"taylor")))return fail("Supply a point of evaluation.");
    double x=fixed(arg[2]);if(bad)return fail();
    if(eq(cmd,"limit")){

        Node f=nd[k];
        if(f.op=='/'&&at(f.l,x)==0&&at(f.r,x)==0){
            int a=deriv(f.l,0),b=deriv(f.r,0);
            if(a&&b){
                nd[a].first=1;nd[b].first=1;
                double u=at(a,x),v=at(b,x);
                if(isfinite(u)&&isfinite(v)&&v!=0){
                    out.step("Derivative rule","0/0 with a simple denominator zero","Differentiate numerator and denominator separately.");
                    Text quotient;quotient.num(u);quotient.add(" / ");quotient.num(v);
                    out.step("Substitute the point",quotient,"The derivative in the denominator is nonzero.");
                    return scalar(u/v,"Limit");
                }
            }
        }
        double side[2];
        for(int i=0;i<2;i++){
            double h=(i?1:-1)*1e-3*(1+fabs(x)),prev=NAN;
            bool converged=false;
            for(int j=0;j<8;j++,h*=.5){
                double a=at(k,x+h),b=at(k,x+h*.5),c=at(k,x+h*.25);
                double v=(8*c-6*b+a)/3;
                if(near(v,prev,5e-9)){side[i]=v;converged=true;break;}
                prev=v;
            }
            if(!converged)return fail("One-sided estimates did not converge to finite values.");
            Text sample;sample.num(side[i]);
            out.step(i?"Approach from right":"Approach from left",sample,"Halve the step and extrapolate to zero distance.");
        }
        if(!near(side[0],side[1],1e-7)){
            t.add("Does not exist. Left ");t.num(side[0]);t.add(", right ");t.num(side[1]);
            return done(t,"Two-sided limit","The one-sided values differ.");
        }
        double v=(side[0]+side[1])/2;
        if(fabs(v)<1e-11)v=0;
        return scalar(v,"Limit estimate",true,"One-sided numerical extrapolation.");
    }
    if(eq(cmd,"tangent")){
        double value=at(k,x);int d=deriv(k,0);
        if(!d||!isfinite(value))return fail();

        nd[d].first=1;double slope=at(d,x);
        if(!isfinite(slope))return out.fail("No finite tangent");
        Text s;s.add("f(");s.num(x);s.add(") = ");s.num(value);s.add(", slope = ");s.num(slope);
        out.step("Point and derivative",s,"The derivative gives the slope at the contact point.");
        out.step("Point-slope form","y = f(a) + f'(a)*(x-a)","Collect the linear terms.");
        t.add("y = ");Poly::linear(slope,value-x*slope).show(t,var[0]);
        return done(t,"Tangent line");
    }
    if(eq(cmd,"taylor")){
        if(argc!=4)return fail("Use taylor(expression,x,center,degree).");
        double degree=fixed(arg[3]);if(bad||degree<0||degree>8||floor(degree)!=degree)return fail("Use degree 0 through 8.");
        double factorial=1;
        double c[9]{};
        for(int i=0;i<=int(degree);i++){
            if(i){k=deriv(k,0);factorial*=i;}
            if(!k)return fail("Try a lower degree.");
            nd[k].first=1;c[i]=at(k,x)/factorial;
            if(!isfinite(c[i]))return out.fail("Undefined Taylor coefficient");
        }
        Text base;Poly::linear(1,-x).show(base,var[0]);
        for(int i=0;i<=int(degree);i++)t.term(c[i],base,i,x!=0);
        if(!*t.s)t.add("0");
        out.step("Taylor coefficients","c_n = f^(n)(a)/n!","Evaluate successive derivatives at the center.");
        return done(t,"Taylor polynomial");
    }
    return fail();
}
