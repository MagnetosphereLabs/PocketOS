struct Surd {
    double a=0,b=0;
    int m=0;
    bool root(double v){
        if(v<0||v>10000000||!isfinite(v))return false;
        int p,q;if(!fraction(v,p,q,1000)||p>100000000/q)return false;
        m=p*q;b=1./q;a=0;
        if(!m){b=0;return true;}
        for(int i=2;i*i<=m;i++)while(m%(i*i)==0){m/=i*i;b*=i;}
        if(m==1){a=b;b=0;m=0;}
        return true;
    }
    bool combine(int op,Surd t){
        if(op=='^'&&!t.b&&0<=t.a&&t.a<=20&&floor(t.a)==t.a){
            Surd base=*this;*this={1,0,0};
            for(int i=0;i<int(t.a);i++)if(!combine('*',base))return false;
            return true;
        }
        if(m&&t.m&&m!=t.m)return false;
        if(!m)m=t.m;
        if(op=='+'||op=='-'){
            int sign=op=='+'?1:-1;a+=sign*t.a;b+=sign*t.b;
        }else if(op=='*'||op=='/'){
            if(op=='/'){
                double den=t.a*t.a-m*t.b*t.b;
                if(!den)return false;
                t.a/=den;t.b/=-den;
            }
            double z=a*t.a+m*b*t.b;
            b=a*t.b+b*t.a;a=z;
        }else return false;
        if(!b)m=0;
        return isfinite(a+b);
    }
    void show(Text& t)const{
        if(b){
            char v[24];snprintf(v,sizeof v,"sqrt(%d)",m);
            t.term(b,v,1,false,true);t.term(a,v,0);
        }else t.num(a);
    }
};
bool Engine::simplify(int k){
    Node u=nd[k],a=nd[u.l],b=nd[u.r];
    Text t;
    if(!u.dep){
        Surd st[DEPTH+2];int h=0;
        for(int i=u.first;i<=k;i++){
            Node& f=nd[i];
            if(f.op==NUM)st[h++]={f.val,0,0};
            else if(f.op==NEG){st[h-1].a*=-1;st[h-1].b*=-1;}
            else if(f.op==SQRT){
                if(st[h-1].b||!st[h-1].root(st[h-1].a))return fail("Use a nonnegative rational radicand.");
            }else if(!f.r||!st[h-2].combine(f.op,st[h-1]))return fail("Use one square-free radical.");
            else h--;
        }
        st[0].show(t);
        if(!isfinite(at(k)))return out.fail("Undefined");
        out.number=at(k);
        snprintf(out.decimal,sizeof out.decimal,"%.11g",out.number);
        if(u.op=='/')out.step("Conjugate",arg[0],"Multiply both parts by the conjugate. Use (a+b)(a-b)=a^2-b^2.");
        else out.step("Extract square factors",arg[0],"Use sqrt(m^2 n)=|m| sqrt(n), then combine like terms.");
        return done(t,"Simplified");
    }
    if(u.op==SQRT&&a.op=='^'&&nd[a.r].op==NUM&&nd[a.r].val==2){
        t.add("abs(");render(a.l,t);t.add(")");
        out.step("Principal square root",arg[0],"A real square root is never negative.");
        return done(t,"Simplified");
    }
    if(u.op==LN&&((a.op=='^'&&nd[a.l].op==NUM&&nd[a.l].val==EUL)||a.op==EXP)){
        render(a.op==EXP?a.l:a.r,t);
        out.step("Inverse functions",arg[0],"ln(exp(u))=u for any real u.");
        return done(t,"Simplified");
    }
    if(u.op=='+'&&a.op=='^'&&b.op=='^'&&nd[a.r].op==NUM&&nd[a.r].val==2&&nd[b.r].op==NUM&&nd[b.r].val==2){
        Node f=nd[a.l],g=nd[b.l];Text l,r;render(f.l,l);render(g.l,r);
        if(((f.op==SIN&&g.op==COS)||(f.op==COS&&g.op==SIN))&&eq(l,r)){
            out.step("Unit circle",arg[0],"The sum of squared coordinates on the unit circle is 1.");
            return scalar(1,"Trig identity");
        }
    }
    Rat r=rat(k);if(!r.ok())return fail();
    Cuts holes;if(!poles(k,holes))return fail();
    if(!r.b.n&&!holes.n){r.a.show(t,var[0]);return done(t,"Simplified");}
    Poly rem=r.a,q=rem.divide(r.b);
    if(rem.zero())q.show(t,var[0]);
    else{
        for(int i=0;i<holes.n;i++){
            Poly d=Poly::linear(1,-holes.x[i]);
            while(r.a.n&&r.b.n){
                Poly num=r.a,den=r.b;
                Poly a1=num.divide(d),b1=den.divide(d);
                if(!num.zero()||!den.zero())break;
                r.a=a1;r.b=b1;
            }
        }
        t.add("(");r.a.show(t,var[0]);t.add(")/(");r.b.show(t,var[0]);t.add(")");
    }
    if(holes.n){
        Text limits;
        if(holes.n==1)limits.add("%s != ",var[0]);else limits.add("exclude ");
        holes.show(limits,false," and ");
        out.step("Original denominator",limits,"A cancelled factor leaves a hole in the domain.");
        t.add(", %s",limits.s);
    }
    return done(t,"Simplified");
}
bool Engine::algebra(){
    bool division=eq(cmd,"divrem"),coeff=eq(cmd,"coeff"),sub=eq(cmd,"substitute");
    if((division||coeff||sub)?argc!=3:argc>2)return fail("Check the number of arguments.");
    if(division){
        if(!variable(arg[2]))return fail("Supply a variable last.");
        var[0][0]=arg[2][0];
    }else if(argc>1&&!variable(arg[1]))return fail("Supply a single variable.");
    int k=parse(arg[0]);if(!k)return fail();
    if(eq(cmd,"simplify")||eq(cmd,"rationalize"))return simplify(k);
    if(sub){
        double x=fixed(arg[2]);
        if(bad||nd[k].dep&~1)return fail("Supply a scalar substitution value.");
        Text label;label.add("%s = %s",var[0],arg[2]);
        out.step("Replace the variable",label,"Apply the substitution to this expression only.");
        return scalar(at(k,x),"Substitution");
    }
    Text t;
    Rat r=rat(k);
    if(!r.ok())return fail("Use a polynomial of degree 10 or less.");
    Poly& p=r.a;
    if(eq(cmd,"apart")){
        if(!r.b.n)return fail("Supply a rational function.");
        Cuts roots;if(!zeros(r.b,roots)||roots.n!=r.b.n)return fail("Use distinct real linear factors.");
        auto q=p.divide(r.b);if(!q.zero())q.show(t,var[0]);
        auto d=r.b.deriv();
        Text excluded;excluded.add("Exclude ");roots.show(excluded,false," and ");
        out.step("Find poles",excluded,"Each simple pole r contributes A/(x-r).");
        for(int i=0;i<roots.n;i++){
            double x=roots.x[i],v=p.at(x)/d.at(x);
            if(v==0)continue;
            if(*t.s)t.add(v<0?" - ":" + ");else if(v<0)t.add("-");
            int a,b=1;
            if(fraction(fabs(v),a,b))t.add("%d",a);else {t.num(fabs(v));b=1;}
            if(b==1)t.add("/(");else t.add("/(%d(",b);
            Poly::linear(1,-x).show(t,var[0]);t.add(b==1?")":"))");
        }
        if(!*t.s)t.add("0");
        out.step("Find coefficients",t,"At r use numerator(r) divided by denominator'(r).");
        return done(t,"Partial fractions",excluded);
    }
    if(r.b.n)return fail("Use a polynomial.");
    if(division){
        Poly d=poly(parse(arg[1]));if(d.n<0||d.zero())return out.fail("Invalid polynomial divisor");
        Poly q=p.divide(d);
        q.show(t,var[0]);out.step("Long division",t,"Divide leading terms and subtract each multiple.");
        t.add(", remainder ");p.show(t,var[0]);
        return done(t,"Quotient and remainder","Dividend = divisor * quotient + remainder.");
    }
    if(coeff){
        double e=fixed(arg[2]);if(bad||e<0||floor(e)!=e)return fail("Use a nonnegative integer power.");
        p.show(t,var[0]);out.step("Expand and collect",t,"Read the multiplier of the requested power.");
        return scalar(e>p.n?0:p.c[int(e)],"Coefficient");
    }
    if(eq(cmd,"factor")){
        if(!p.n)return scalar(p.c[0],"Constant");
        Cuts roots;if(!zeros(p,roots))return fail();
        if(roots.n){
            Text rs;roots.show(rs);out.step("Find real zeros",rs,"Each real zero r gives a factor (x-r).");
        }
        double lead=p.c[p.n];p.scale(1/lead);
        if(lead!=1){if(lead==-1)t.add("-");else t.num(lead);}
        for(int i=0;i<roots.n;i++){
            Poly d=Poly::linear(1,-roots.x[i]);int m=0;
            while(p.n>0){
                Poly rem=p,q=rem.divide(d);
                if(!near(rem.c[0],0,1e-8)&&m)break;
                p=q;m++;
            }
            int a,b;if(!fraction(roots.x[i],a,b))out.approx=true;
            t.add("(");d.show(t,var[0]);t.add(")");if(m>1)t.add("^%d",m);
        }
        if(p.n){t.add("(");p.show(t,var[0]);t.add(")");}
        return done(t,"Real factors",p.n?"Remaining polynomial has no real zeros.":"Repeated roots give repeated factors.");
    }
    if(eq(cmd,"completesquare")){
        if(p.n!=2)return fail("A quadratic is required.");
        double a=p.c[2],h=-p.c[1]/(2*a),v=p.at(h);
        Text center;center.add("(%s, y) = (",var[0]);center.num(h);center.add(", ");center.num(v);center.add(")");
        out.step("Find the vertex",center,"Use h=-b/(2a), then evaluate the polynomial at h.");
        if(a==-1)t.add("-");else if(a!=1)t.num(a);
        t.add("(");Poly::linear(1,-h).show(t,var[0]);t.add(")^2");t.term(v,var[0],0);
        return done(t,"Completed square",center);
    }
    out.step("Distribute products",arg[0],"Multiply coefficients and add exponents in each product.");
    p.show(t,var[0]);out.step("Collect like powers",t,"Add the coefficients of each power.");
    return done(t,eq(cmd,"expand")?"Expanded":"Collected");
}
