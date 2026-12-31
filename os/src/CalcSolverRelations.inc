bool Engine::parameter(Rel& reln){
    int a=reln.a,b=reln.b;
    char v=var[0][0];
    if(!(nd[a].dep&1))exchange2(a,b);
    if((nd[b].dep&1)||reln.op!='=')return fail("Use a linear parameter or a reciprocal sum.");
    Text result,detail,lhs,rhs;
    render(b,rhs,2);
    if(nd[a].op=='*'){
        int l=nd[a].l,r=nd[a].r;
        if(nd[r].dep&1)exchange2(l,r);
        if(nd[l].op!=VAR||nd[l].dep!=1||nd[r].op!=VAR)return fail();
        render(r,lhs);
        out.step("Test zero coefficient",lhs,"If it vanishes, the equation reduces to 0 = right side.");
        out.step("Divide when nonzero",rhs,"Divide both sides by the coefficient.");
        result.add("%c = %s/%s if %s != 0",v,rhs.s,lhs.s,lhs.s);
        if(nd[b].dep)result.add(". If %s = 0, all %c when %s = 0, else none.",lhs.s,v,rhs.s);
        else if(!at(b))result.add(". All %c if %s = 0.",v,lhs.s);
        else result.add(". No solution if %s = 0.",lhs.s);
        return done(result,"Conditional solution");
    }
    auto reciprocal=[&](int i)->char{
        Node f=nd[i];return (f.op=='/'&&nd[f.l].op==NUM&&nd[f.l].val==1&&nd[f.r].op==VAR)?char(nd[f.r].val):0;
    };
    if((nd[a].op=='+'||nd[a].op=='-')&&reciprocal(b)){
        char d=reciprocal(b),f=reciprocal(nd[a].l),g=reciprocal(nd[a].r);
        if(!f||!g||(g!=v&&f!=v))return fail();
        bool minus=nd[a].op=='-';
        char other=f==v?g:f;
        char sign=(minus&&f==v)?'+':'-';
        char first=minus&&g==v?d:other,last=first==d?other:d;
        lhs.add("1/%c = (%c %c %c)/(%c*%c)",v,first,sign,last,d,other);
        out.step("Common denominator",lhs,"Move the other reciprocal and combine the fractions.");
        result.add("%c = %c*%c/(%c %c %c)",v,d,other,first,sign,last);
        detail.add("%c, %c != 0. No finite solution if %c %c %c = 0.",d,other,first,sign,last);
        out.step("Invert both sides",result,detail);
        return done(result,"Rearranged",detail);
    }
    return fail("Use a product with one unknown or a reciprocal sum.");
}

bool Engine::trig(Rel& reln,int a,int b){
    if(reln.op!='='||nd[b].dep)return fail("Use a constant right side for trig equations.");
    int f=nd[a].op;
    auto p=poly(nd[a].l);
    if(p.n!=1)return fail("Use a linear angle.");
    double y=at(b);if(!isfinite(y))return fail();
    if(f!=TAN&&fabs(y)>1)return answer("No real solution","Trig equation","Sine and cosine lie between -1 and 1.");
    double turn=env.degrees?360:2*PI,scale=turn/(2*PI);
    double base=scale*(f==SIN?asin(y):f==COS?acos(y):atan(y));
    double period=(f==TAN?turn/2:turn)/fabs(p.c[1]);
    double roots[2]={(base-p.c[0])/p.c[1],((f==COS?-base:turn/2-base)-p.c[0])/p.c[1]};
    int m=(f==TAN||fabs(y)==1)?1:2;
    Text t;
    t.angle(base,env.degrees);out.step("Principal angle",t,"Apply the inverse function to a constant right side.");
    t=Text();
    for(int i=0;i<m;i++){
        roots[i]=fmod(roots[i],period);if(roots[i]<0)roots[i]+=period;
        if(near(roots[i],period))roots[i]=0;
    }
    if(m==2&&roots[0]>roots[1])exchange2(roots[0],roots[1]);
    t.add("%s = ",var[0]);
    if(argc==3){
        double lo,hi;if(!interval(arg[2],lo,hi))return fail("Use a closed interval [lo,hi].");
        Cuts candidates;
        for(int i=0;i<m;i++){
            double first=ceil((lo-roots[i])/period-1e-12);
            for(int j=0;j<=MAXCUT;j++){
                double x=roots[i]+(first+j)*period;
                if(x>hi+1e-11)break;
                if(j==MAXCUT)return fail("Narrow the interval.");
                candidates.add(x);
            }
        }
        if(candidates.full)return fail("Narrow the interval.");
        if(!candidates.n)return answer("No solution in interval","Trig equation");
        for(int i=0;i<candidates.n;i++){if(i)t.add(" or ");t.angle(candidates.x[i],env.degrees);}
        out.step("Filter by interval",t,"Shift through each period, checking both endpoints.");
        return done(t,"Trig equation",env.degrees?"Angles in degrees.":"Angles in radians.");
    }
    for(int i=0;i<m;i++){
        if(i)t.add(" or ");
        if(roots[i]!=0){t.angle(roots[i],env.degrees);t.add(" + ");}
        t.angle(period,env.degrees);t.add("*k");
    }
    t.add(", integer k");
    return done(t,"Periodic solutions",env.degrees?"Angles in degrees.":"Angles in radians.");
}

bool Engine::boundaries(Rel& reln,Cuts& cuts,Cuts& excluded,Poly& q,bool steps){
    int a=reln.a,b=reln.b;
    auto special=[&](int k){
        Node f=nd[k];
        return (f.op==SQRT||f.op==ABS||f.op==LN||f.op==LG||f.op==EXP||
               (f.op=='^'&&nd[f.r].dep&&!nd[f.l].dep)||
               (f.op=='+'&&nd[f.l].op==LN&&nd[f.r].op==LN))&&f.dep;
    };
    if((!nd[a].dep&&nd[b].dep)||(!special(a)&&special(b)))exchange2(a,b);

    double right=nd[b].dep?NAN:at(b);
    int inner=a;
    if(isfinite(right))for(int depth=0;depth<DEPTH&&!special(inner);depth++){
        Node t=nd[inner];
        if(t.op==NEG){right=-right;inner=t.l;continue;}
        if(!t.r||bool(nd[t.l].dep)==bool(nd[t.r].dep))break;
        bool left=nd[t.l].dep;
        double c=at(left?t.r:t.l);
        if(!isfinite(c))break;
        if(t.op=='+')right-=c;
        else if(t.op=='-')right=left?right+c:c-right;
        else if(t.op=='*'&&c!=0)right/=c;
        else if(t.op=='/'&&left&&c!=0)right*=c;
        else break;
        inner=left?t.l:t.r;
    }
    if(inner!=a&&special(inner)&&isfinite(right)){
        a=inner;b=num(right);if(!b)return false;
        if(steps){
            Text transformed;render(a,transformed);transformed.add(" = ");transformed.num(right);
            out.step("Isolate the function",transformed,"Undo shifts and nonzero scale factors to find boundary points.");
        }
    }
    Node f=nd[a];
    if(special(a)){
        if(f.op==SQRT||f.op==ABS){
            q=poly(f.l);Poly r=poly(b);
            if(f.op==SQRT){
                if(!zeros(q,cuts))return false;
                if(steps)out.step("Check signs",arg[0],"The radicand must be nonnegative. Check both sides after squaring.");
            }else{
                if(!zeros(q,cuts))return false;
                q.times(q);
                if(steps)out.step("Split the absolute value","|u| = v requires u = v or u = -v","Keep only candidates that satisfy the original relation.");
            }
            r.times(r);q.plus(r,-1);
        }else{
            if(nd[b].dep)return false;
            double c=at(b);
            if(!isfinite(c))return false;
            if(f.op==LN||f.op==LG||f.op=='+'){
                q=poly(f.op=='+'?nd[f.l].l:f.l);if(!zeros(q,cuts))return false;
                if(f.op=='+'){
                    Poly r=poly(nd[f.r].l);if(!zeros(r,cuts))return false;q.times(r);
                    if(steps)out.step("Combine logs","ln(u) + ln(v) = ln(u*v)","Both arguments must stay positive.");
                }
                q.plus(Poly(f.op==LG?pow(10.,c):exp(c)),-1);
                if(steps)out.step("Undo the logarithm",f.op==LG?"u = 10^c":"u = e^c","Exponentiate, then check the original domain.");
            }else{
                double base=f.op==EXP?EUL:at(f.l);
                if(base<=0||base==1)return false;
                if(c<=0){q=Poly(1);return true;}
                q=poly(f.op==EXP?f.l:f.r);
                if(steps&&q.n==1&&q.c[1]&&reln.op=='='){
                    Text exact;exact.add("ln(");exact.num(c/pow(base,q.c[0]));exact.add(")");
                    if(base!=EUL||q.c[1]!=1){
                        exact.add("/");
                        if(q.c[1]!=1){if(base!=EUL)exact.add("(");exact.num(q.c[1]);if(base!=EUL)exact.add("*");}
                        if(base!=EUL){exact.add("ln(");exact.num(base);exact.add(q.c[1]!=1?"))":")");}
                    }
                    out.step("Take logarithms",exact,"Divide out the constant factor, then isolate the exponent.");
                    copy(out.detail,exact.s);
                }
                q.plus(Poly(log(c)/log(base)),-1);
            }
        }
    }else{
        Rat l=rat(a),r=rat(b);
        if(!l.ok()||!r.ok())return false;
        l.combine('-',r);if(!l.ok())return false;
        q=l.a;
        {
            if(!poles(a,excluded)||!poles(b,excluded))return false;
            for(int i=0;i<excluded.n;i++)cuts.add(excluded.x[i]);
            if(steps&&excluded.n){
                Text s;s.add("Exclude ");excluded.show(s,false," and ");
                out.step("Exclude poles",s,"A denominator cannot be zero, even if a factor cancels.");
            }
        }
    }
    if(q.n<0)return false;
    if(steps){
        Text t;q.show(t,var[0]);t.add(" = 0");
        out.step(reln.op=='='?"Collect terms":"Find boundaries",t,
            reln.op=='='?"Isolate candidate roots, then test in the original expression.":"Check signs on every interval and test endpoints separately.");
    }
    return zeros(q,cuts);
}

void ranges(Text& t,const Cuts& c,const bool* keep,const char* var){
    int end=c.n*2;bool first=true;
    for(int a=0;a<=end;a++)if(keep[a]){
        int b=a;while(b<end&&keep[b+1])b++;
        if(!first)t.add(" or ");
        if(a==b&&(a&1)){t.add("%s = ",var);t.num(c.x[a/2]);}
        else if(a==0&&b==end)t.add("All real %s",var);
        else if(!a){t.add("%s %s ",var,b&1?"<=":"<");t.num(c.x[b/2]);}
        else if(b==end){t.add("%s %s ",var,a&1?">=":">");t.num(c.x[(a-1)/2]);}
        else{
            t.num(c.x[(a-1)/2]);t.add(" %s %s %s ",a&1?"<=":"<",var,b&1?"<=":"<");
            t.num(c.x[b/2]);
        }
        first=false;a=b;
    }
    if(first)t.add("No solution");
}
double testAt(const Cuts& c,int i){
    if(!c.n)return 0;
    if(i&1)return c.x[i/2];
    if(!i)return c.x[0]-1-fabs(c.x[0]);
    if(i==2*c.n)return c.x[c.n-1]+1+fabs(c.x[c.n-1]);
    return (c.x[i/2-1]+c.x[i/2])*.5;
}
bool Engine::solve(){
    if(argc<1||argc>3)return fail("Use solve(equation,variable).");
    int dim=1;
    if(argc>=2){
        char* v[3]={arg[1]};
        if(arg[1][0]=='[')dim=parts(arg[1],v,3,true);
        if(dim<1)return fail("Use up to three variables.");
        for(int i=0;i<dim;i++){
            if(!variable(v[i]))return fail("Use a single letter per variable.");
            var[i][0]=v[i][0];
            for(int j=0;j<i;j++)if(var[j][0]==var[i][0])return fail("Variable names must differ.");
        }
    }
    if(dim==1&&arg[0][0]!='['){
        const char* sign=strpbrk(arg[0],"=<>!");
        if(sign&&sign>arg[0]&&sign-arg[0]<150){
            memcpy(out.plot,arg[0],sign-arg[0]);out.plot[sign-arg[0]]=0;
            if(*sign=='='&&!eq(sign+1,"0")&&strlen(arg[0])<153)
                snprintf(out.plot,sizeof out.plot,"(%.*s)-(%s)",int(sign-arg[0]),arg[0],sign+1);
        }
    }
    out.step("Original relation",arg[0],"Keep the original expression to check the domain.");
    if(!relations(arg[0]))return fail("Use =, <, >, <= or >= between expressions.");
    if(eq(cmd,"nsolve"))return newton(dim);
    if(dim>1)return system(dim);
    Rel& r=rel[0];bool equality=nr==1&&r.op=='=';
    if(equality&&((nd[r.a].dep|nd[r.b].dep)&~1))return parameter(r);
    if(nr==1){
        for(int a:{r.a,r.b})if(nd[a].op==SIN||nd[a].op==COS||nd[a].op==TAN)return trig(r,a,a==r.a?r.b:r.a);
    }
    Cuts cuts,forbidden;Poly q;
    for(int i=0;i<nr;i++){
        if(!boundaries(rel[i],cuts,forbidden,q,nr==1))return fail("Try root(expression,x,[lo,hi]) for a numeric search.");
    }
    double lo=-INFINITY,hi=INFINITY;
    if(argc==3){
        if(!interval(arg[2],lo,hi))return fail("Use a closed interval [lo,hi].");
        cuts.add(lo);cuts.add(hi);
    }
    if(cuts.full)return fail("Too many interval boundaries.");
    bool keep[2*MAXCUT+1]={};
    Cuts solutions,excluded;
    for(int i=0;i<=2*cuts.n;i++){
        if(equality&&!q.zero()&&!(i&1))continue;
        double x=testAt(cuts,i);
        bool ok=x>=lo&&x<=hi;
        if(i&1)for(int j=0;j<forbidden.n;j++)if(near(x,forbidden.x[j]))ok=false;
        for(int j=0;j<nr&&ok;j++){
            auto& v=rel[j];
            ok=holds(at(v.a,x),at(v.b,x),v.op,(i&1)||v.op=='=');
        }
        keep[i]=ok;
        if(i&1){
            if(ok)solutions.add(x);
            else if(equality&&(q.zero()||near(q.at(x))))excluded.add(x);
        }
    }
    Text t;
    if(!equality||q.zero()){
        if(nr>1)out.step("Intersect conditions","Keep points satisfying every relation.","Compare the signs on intervals between the boundary values.");
        bool all=equality&&argc!=3&&q.zero();
        for(int i=0;i<=2*cuts.n;i+=2)all&=keep[i];
        if(all){
            t.add("All real %s",var[0]);
            if(excluded.n){t.add(" except ");excluded.show(t,false," and ");}
        }else ranges(t,cuts,keep,var[0]);
        return done(t,equality?"Solution set":"Allowed range");
    }
    if(excluded.n){
        Text rejected;rejected.add("Reject ");excluded.show(rejected);
        out.step("Substitute back",rejected,"These candidates fail the original equation or its domain.");
    }
    if(!solutions.n){
        if(env.complexMode&&q.n==2&&argc<3&&!excluded.n&&q.c[1]*q.c[1]<4*q.c[0]*q.c[2]){
            t.add("%s = ",var[0]);double h=-q.c[1]/(2*q.c[2]);
            if(h){t.num(h);t.add(" ");}
            t.add("+/- ");double v=sqrt(q.c[0]/q.c[2]-h*h);
            if(v!=1)t.num(v);
            t.add("i");return done(t,"Complex roots");
        }
        return answer(excluded.n?"No solution":"No real solution","Equation",excluded.n?"Candidates fail the original relation.":"No real zero passed the domain check.");
    }
    if(q.n==2&&solutions.n==2){
        double h=-q.c[1]/(2*q.c[2]),d=h*h-q.c[0]/q.c[2];
        Surd root;
        if(root.root(d)&&root.b){
            t.add("%s = ",var[0]);if(h){t.num(h);t.add(" ");}
            t.add("+/- ");root.show(t);
            Text dec;solutions.show(dec,true);copy(out.decimal,dec.s);
            out.step("Quadratic formula",t,"Use -b/(2a) +/- sqrt((b/(2a))^2-c/a).");
            return done(t,"Real roots");
        }
    }
    if(q.n==solutions.n&&q.n>1&&q.n<=4){
        Text factors;
        if(q.c[q.n]!=1)factors.num(q.c[q.n]);
        bool exact=true;
        for(int j=0;j<solutions.n;j++){
            int a,b;exact&=fraction(solutions.x[j],a,b);
            factors.add("(");Poly::linear(1,-solutions.x[j]).show(factors,var[0]);factors.add(")");
        }
        factors.add(" = 0");
        if(exact)out.step("Factor the polynomial",factors,"A product is zero when at least one factor is zero.");
    }
    t.add("%s = ",var[0]);
    int numerator,denominator;
    if(*out.detail&&solutions.n==1&&!fraction(solutions.x[0],numerator,denominator)){
        t.add("%s",out.detail);out.number=solutions.x[0];
        snprintf(out.decimal,sizeof out.decimal,"%.11g",out.number);
    }else{
        if(solutions.n==1)out.number=solutions.x[0];
        for(int i=0;i<solutions.n;i++){int a,b;if(!fraction(solutions.x[i],a,b))out.approx=true;}
        solutions.show(t);
        if(strchr(t.s,'/')){Text dec;solutions.show(dec,true);copy(out.decimal,dec.s);}
    }
    out.step("Check both sides",t,"Each listed value satisfies the original equation.");
    return done(t,"Real roots");
}

int reduceRows(double m[][4],int rows,int dim,int* pivot){
    int rank=0;
    for(int j=0;j<dim&&rank<rows;j++){
        int best=rank;
        for(int i=rank+1;i<rows;i++)if(fabs(m[i][j])>fabs(m[best][j]))best=i;
        if(fabs(m[best][j])<1e-13)continue;
        if(best!=rank)for(int k=0;k<=dim;k++)exchange2(m[best][k],m[rank][k]);
        double p=m[rank][j];
        for(int k=j;k<=dim;k++)m[rank][k]/=p;
        for(int i=0;i<rows;i++)if(i!=rank){
            double d=m[i][j];for(int k=j;k<=dim;k++)m[i][k]-=d*m[rank][k];
        }
        pivot[rank++]=j;
    }
    for(int i=rank;i<rows;i++)if(fabs(m[i][dim])>1e-10)return -1;
    return rank;
}
bool Engine::system(int dim){
    double m[8][4]{};int rows=0,pivot[3]{};
    bool reduced[8]{};

    auto linear=[&](int k){
        if(nd[k].dep>=(1<<dim))return false;
        for(int i=nd[k].first;i<=k;i++){
            Node f=nd[i];
            if(!f.dep||f.op==VAR||f.op==NEG||f.op=='+'||f.op=='-')continue;
            if(f.op=='*'&&(!nd[f.l].dep||!nd[f.r].dep))continue;
            if(f.op=='/'&&!nd[f.r].dep)continue;
            if(f.op=='^'&&nd[f.r].op==NUM&&nd[f.r].val==1)continue;
            return false;
        }
        return true;
    };
    for(int i=0;i<nr;i++){
        auto& r=rel[i];
        if(r.op!='='||!linear(r.a)||!linear(r.b))continue;
        double d=at(r.a)-at(r.b);if(!isfinite(d))return fail();
        for(int j=0;j<dim;j++){
            double v=at(r.a,j==0,j==1,j==2)-at(r.b,j==0,j==1,j==2);
            if(!isfinite(v))return fail();
            m[rows][j]=v-d;
        }
        m[rows++][dim]=-d;reduced[i]=true;
    }
    int rank=reduceRows(m,rows,dim,pivot);
    if(rank<0){
        out.step("Eliminate variables","0 = nonzero constant","A zero row with a nonzero right side is a contradiction.");
        return answer("No solution","Inconsistent equations");
    }
    if(rank<dim-1)return fail("Need enough independent linear constraints to leave at most one free variable.");
    int free=-1;
    for(int j=0;j<dim;j++){
        bool used=false;for(int i=0;i<rank;i++)used|=pivot[i]==j;
        if(!used)free=j;
    }
    Poly map[3];if(free>=0)map[free]=Poly::linear(1,0);
    for(int i=0;i<rank;i++)map[pivot[i]]=Poly::linear(free<0?0:-m[i][free],m[i][dim]);
    if(free>=0){

        double a=map[0].c[1],b=map[0].c[0];
        if(a)for(int j=0;j<dim;j++){
            double k=map[j].c[1]/a;
            map[j]=Poly::linear(k,map[j].c[0]-k*b);
        }
    }
    Text line,t;
    t.add("(");line.add("(");
    for(int j=0;j<dim;j++){
        if(j){t.add(", ");line.add(", ");}
        t.add("%s",var[j]);map[j].show(line,"t");
    }
    t.add(") = ");line.add(")");
    out.step("Eliminate variables",line,free<0?"Scale pivot rows and eliminate each pivot column.":"Use t for the free coordinate after row reduction.");
    auto valid=[&](double v){
        for(int i=0;i<nr;i++){
            auto& r=rel[i];
            double x=map[0].at(v),y=map[1].at(v),z=map[2].at(v);
            if(!holds(at(r.a,x,y,z),at(r.b,x,y,z),r.op))return false;
        }
        return true;
    };
    if(free<0){
        if(!valid(0))return answer("No solution","Constraints conflict");
        t.add("%s",line.s);
        out.step("Back-substitute",line,"The coordinates satisfy every original equation.");
        return done(t,"Unique solution");
    }
    Cuts cuts;bool discrete=false;
    for(int i=0;i<nr;i++)if(!reduced[i]){
        Poly p=poly(rel[i].a,map),q=poly(rel[i].b,map);
        p.plus(q,-1);if(!zeros(p,cuts))return fail("Use polynomials after substituting the line.");
        if(rel[i].op=='='&&!p.zero())discrete=true;
        if(!p.zero()){
            Text s;p.show(s,"t");s.add(" = 0");
            out.step("Substitute the line",s,"Solve in one variable and check the original conditions.");
        }
    }
    if(discrete){
        int count=0;
        for(int i=0;i<cuts.n;i++)if(valid(cuts.x[i])){
            if(count++)t.add(" or ");
            t.add("(");
            for(int j=0;j<dim;j++){if(j)t.add(", ");t.num(map[j].at(cuts.x[i]));}
            t.add(")");
        }
        if(!count)return answer("No solution","No intersections");
        return done(t,"Intersections");
    }
    bool keep[2*MAXCUT+1]{};int count=0;
    for(int i=0;i<=2*cuts.n;i++)count+=keep[i]=valid(testAt(cuts,i));
    if(!count)return answer("No solution","Constraints conflict");
    t.add("%s, ",line.s);ranges(t,cuts,keep,"t");
    return done(t,"Parametric solution");
}
