struct Dim {
    int8_t d[7];
    bool operator==(const Dim &b) const { return !memcmp(d,b.d,sizeof d); }
    bool operator!=(const Dim &b) const { return !(*this==b); }
};
constexpr Dim scalar={},lengthD={{1}},massD={{0,1}},timeD={{0,0,1}},ampD={{0,0,0,1}},
    tempD={{0,0,0,0,1}},angleD={{0,0,0,0,0,1}},dataD={{0,0,0,0,0,0,1}},
    areaD={{2}},volumeD={{3}},speedD={{1,0,-1}},accelD={{1,0,-2}},
    forceD={{1,1,-2}},pressureD={{-1,1,-2}},energyD={{2,1,-2}},powerD={{2,1,-3}},
    voltD={{2,1,-3,-1}},ohmD={{2,1,-3,-2}},faradD={{-2,-1,4,2}},henryD={{2,1,-2,-2}},
    chargeD={{0,0,1,1}},freqD={{0,0,-1}},bitRateD={{0,0,-1,0,0,0,1}};
struct Unit { const char *name,*aliases; Dim dim; double factor; double offset=0; };

constexpr Unit unitList[]={
    {"m","meter|metre",lengthD,1},{"km","kilometer|kilometre",lengthD,1000},
    {"cm","centimeter|centimetre",lengthD,0.01},{"mm","millimeter|millimetre",lengthD,0.001},
    {"mi","mile",lengthD,1609.344},{"ft","foot|feet|'",lengthD,.3048},
    {"in","inch|inches|\"",lengthD,.0254},{"yd","yard",lengthD,.9144},
    {"um","micrometer|micrometre|micron",lengthD,1e-6},{"nm","nanometer|nanometre",lengthD,1e-9},
    {"nmi","nautical mile",lengthD,1852},
    {"kg","kilogram|kilo",massD,1},{"g","gram|gramme",massD,.001},
    {"lb","pound|lbs",massD,.45359237},{"oz","ounce",massD,.028349523125},
    {"mg","milligram",massD,1e-6},{"t","tonne|metric ton",massD,1000},
    {"ug","microgram",massD,1e-9},{"st","stone",massD,6.35029318},
    {"s","sec|second",timeD,1},{"min","minute|mins",timeD,60},
    {"h","hour|hr|hrs",timeD,3600},{"day","days",timeD,86400},{"week","weeks",timeD,604800},
    {"ms","millisecond",timeD,.001},{"us","microsecond",timeD,1e-6},{"ns","nanosecond",timeD,1e-9},
    {"degC","c|celsius|centigrade|degree celsius|degrees celsius|degrees c|deg c",tempD,1,273.15},
    {"degF","fahrenheit|degree fahrenheit|degrees fahrenheit|degrees f|deg f",tempD,5./9,459.67},
    {"K","kelvin|degree kelvin|degrees kelvin",tempD,1},
    {"deg","degree",angleD,piVal/180},{"rad","radian",angleD,1},{"gon","grad|gradian",angleD,piVal/200},
    {"turn","revolution",angleD,2*piVal},
    {"m/s","mps|meter per second|meters per second|metres per second|m / s|m per s",speedD,1},
    {"km/h","kmh|kph|kmph|kilometers per hour|kilometres per hour|kilometer per hour|km / h|km per h|km/hr",speedD,1./3.6},
    {"mph","mi/h|mi/hr|mile per hour|miles per hour|mi / h",speedD,.44704},
    {"ft/s","fps|foot per second|feet per second",speedD,.3048},
    {"kn","knot|kt",speedD,1852./3600},
    {"m/s^2","m/s2|m/s/s|meters per second squared",accelD,1},
    {"m^2","m2|square meter|square metre|sq m",areaD,1},
    {"cm^2","cm2|square centimeter|square centimetre|sq cm",areaD,1e-4},
    {"ft^2","ft2|square foot|square feet|sq ft",areaD,.09290304},
    {"km^2","km2|square kilometer|square kilometre|sq km",areaD,1e6},
    {"in^2","in2|square inch|square inches|sq in",areaD,.00064516},
    {"ha","hectare",areaD,10000},{"acre","acres",areaD,4046.8564224},
    {"m^3","m3|cubic meter|cubic metre",volumeD,1},
    {"L","liter|litre",volumeD,.001},{"mL","milliliter|millilitre",volumeD,1e-6},
    {"cm^3","cm3|cc|cubic centimeter|cubic centimetre",volumeD,1e-6},
    {"ft^3","ft3|cubic foot|cubic feet",volumeD,.028316846592},
    {"in^3","in3|cubic inch|cubic inches",volumeD,.000016387064},
    {"US gal","us gallon|us liquid gallon|usgal",volumeD,.003785411784},
    {"Imp gal","uk gal|uk gallon|imperial gallon|imperial gal|impgal",volumeD,.00454609},
    {"US cup","us customary cup|uscup",volumeD,.0002365882365},
    {"metric cup","metriccup",volumeD,.00025},
    {"Imp cup","uk cup|imperial cup|impcup",volumeD,.000284130625},
    {"tsp","teaspoon",volumeD,.00000492892159375},{"tbsp","tablespoon",volumeD,.00001478676478125},
    {"fl oz","fluid ounce|us fl oz",volumeD,.0000295735295625},
    {"N","newton",forceD,1},{"lbf","pound force",forceD,4.4482216152605},
    {"Pa","pascal",pressureD,1},{"kPa","kilopascal",pressureD,1000},
    {"bar","bars",pressureD,1e5},{"atm","atmosphere",pressureD,101325},
    {"psi","pounds per square inch",pressureD,6894.757293168},
    {"J","joule",energyD,1},{"Wh","watt hour|watt-hour|watt hours|watthour|w h",energyD,3600},
    {"kWh","kilowatt hour|kilowatt-hour|kilowatthour",energyD,3.6e6},
    {"mWh","milliwatt hour|milliwatt-hour",energyD,3.6},
    {"kJ","kilojoule",energyD,1000},{"kcal","kilocalorie",energyD,4184},
    {"cal","calorie",energyD,4.184},{"MJ","megajoule",energyD,1e6},
    {"W","watt",powerD,1},{"kW","kilowatt",powerD,1000},{"mW","milliwatt",powerD,.001},
    {"MW","megawatt",powerD,1e6},{"hp","horsepower",powerD,745.69987158227},
    {"V","volt",voltD,1},{"mV","millivolt",voltD,.001},{"kV","kilovolt",voltD,1e3},
    {"A","amp|ampere",ampD,1},{"mA","milliamp|milliampere",ampD,.001},{"uA","microamp|microampere",ampD,1e-6},
    {"Ah","amp hour|amp-hour|ampere hour|ampere-hour|a h",chargeD,3600},
    {"mAh","milliamp hour|milliamp-hour|milliampere hour|milliampere-hour|ma h",chargeD,3.6},
    {"coulomb","coulombs",chargeD,1},
    {"ohm","ohms",ohmD,1},{"kohm","kiloohm|kilohm|k ohm",ohmD,1e3},
    {"Mohm","megaohm|megohm",ohmD,1e6},
    {"F","farad",faradD,1},{"uF","microfarad",faradD,1e-6},{"nF","nanofarad",faradD,1e-9},
    {"pF","picofarad",faradD,1e-12},{"mF","millifarad",faradD,.001},
    {"H","henry|henries",henryD,1},{"mH","millihenry",henryD,1e-3},{"uH","microhenry",henryD,1e-6},
    {"Hz","hertz",freqD,1},{"kHz","kilohertz",freqD,1e3},{"MHz","megahertz",freqD,1e6},{"GHz","gigahertz",freqD,1e9},
    {"B","byte",dataD,8},{"kB","kilobyte",dataD,8e3},{"MB","megabyte",dataD,8e6},
    {"GB","gigabyte",dataD,8e9},{"TB","terabyte",dataD,8e12},
    {"KiB","kibibyte",dataD,8192},{"MiB","mebibyte",dataD,8388608},
    {"GiB","gibibyte",dataD,8589934592.},{"TiB","tebibyte",dataD,8796093022208.},
    {"bit","bits",dataD,1},{"kbit","kilobit",dataD,1e3},{"Mbit","megabit",dataD,1e6},{"Gbit","gigabit",dataD,1e9},
    {"bit/s","bps|bits per second",bitRateD,1},{"kbit/s","kbps|kilobits per second",bitRateD,1e3},
    {"Mbit/s","mbps|megabits per second|megabit/s|megabits/s",bitRateD,1e6},{"Gbit/s","gbps|gigabits per second|gigabit/s|gigabits/s",bitRateD,1e9},
    {"B/s","bytes per second",bitRateD,8},{"MB/s","megabytes per second",bitRateD,8e6},
    {"GB/s","gigabytes per second",bitRateD,8e9},
};
const Unit *named(const char *name) {
    for(const auto &u:unitList) if(!strcmp(u.name,name)) return &u;
    return nullptr;
}
struct Standards {
    bool gallon=false,cup=false,temp=false,time=false;
    int index=0;
};
const Unit *unitOf(const char *&s,Standards &st) {
    if(!letter(*s)&&*s!='\''&&*s!='"') return nullptr;
    if(take(s,"cup")||take(s,"cups")) {
        st.cup=true;
        return named(st.index==2?"Imp cup":st.index==1?"metric cup":"US cup");
    }
    if(take(s,"gallon")||take(s,"gallons")||take(s,"gal")||take(s,"gals")) {
        st.gallon=true;
        return named(st.index?"Imp gal":"US gal");
    }
    if(st.temp&&take(s,"f")) return named("degF");
    if(st.time&&take(s,"h")) return named("h");

    size_t best=0;
    const Unit *result=nullptr;
    bool exact=false;
    for(const auto &u:unitList) {
        auto match=[&](const char *key,size_t n,bool plural) {
            if(!n||strncasecmp(s,key,n)) return;
            bool same=!strncmp(s,key,n);
            if(plural&&(s[n]=='s'||s[n]=='S')&&!letter(s[n+1])) ++n;
            if(letter(s[n])||n<best||(n==best&&(exact||!same))) return;
            result=&u;best=n;exact=same;
        };
        match(u.name,strlen(u.name),strlen(u.name)>3);
        const char *p=u.aliases;
        while(*p) {
            const char *end=strchr(p,'|');
            size_t len=end?size_t(end-p):strlen(p);
            match(p,len,len>1);
            if(!end) break;
            p=end+1;
        }
    }
    if(result) s=skip(s+best);
    return result;
}
struct Measure {
    double factor=1,offset=0;
    Dim d={};
    const Unit *preferred=nullptr;
    int8_t exponent=1;
    void label(char *name,size_t size) const {
        if(!preferred) { *name=0; return; }
        if(exponent==1) snprintf(name,size,"%s",preferred->name);
        else snprintf(name,size,"%s^%d",preferred->name,exponent);
    }
};
bool readMeasure(const char *&p,Measure &m,Standards &st) {
    const char *s=p;
    const Unit *u=unitOf(s,st);
    if(!u) return false;
    int power=1;
    if(take(s,"squared")) power=2;
    else if(take(s,"cubed")) power=3;
    else if(*s=='^'||(s[-1]!=' '&&(*s=='2'||*s=='3')&&s[1]!='.'&&!digit(s[1])&&!letter(s[1]))) {
        if(*s=='^') s=skip(s+1);
        if(!digit(*s)||*s=='0'||digit(s[1])||s[1]=='.') return false;
        power=*s-'0';s=skip(s+1);
    }
    if(power!=1&&u->dim==tempD) return false;
    m={power==1?u->factor:pow(u->factor,power),u->offset,u->dim,u,(int8_t)power};
    for(auto &d:m.d.d) d*=power;
    p=s;
    return true;
}
struct Q {
    double v=0;
    Dim d={};
    const Unit *pref=nullptr;
    int8_t power=1;
};
struct UnitExpr {
    Standards &st;
    const Env &env;
    const char *error=nullptr;
    bool delta=false,found=false,mixedTime=false,explicitTarget=false;
    char lastOp=0;
    const Unit *first=nullptr,*second=nullptr;
    bool fail(const char *why) {error=why;return false;}

    bool apply(Q &a,const Q &b,char op) {
        if(op=='~') {
            if(a.d==tempD&&!delta) return fail("Sign the temperature directly.");
            a.v=-a.v; return true;
        }
        if(op=='R'||op=='^') {
            double exponent=op=='R'?.5:b.v;
            if((op!='R'&&b.d!=scalar)||a.d==tempD||fabs(exponent)>1000)
                return fail("Check the exponent or units.");
            for(auto &k:a.d.d) {
                double z=k*exponent;
                if(fabs(z)>32||floor(z)!=z) return fail("The unit power must be integral.");
                k=(int8_t)z;
            }
            a.v=pow(a.v,exponent);
            a.pref=nullptr;
        } else if(op=='+'||op=='-'||op=='P') {
            if(a.d!=b.d) {
                first=a.pref;second=b.pref;
                return fail("Incompatible units");
            }
            if(op=='P') {
                if(a.d!=ohmD||a.v<=0||b.v<=0) return fail("Use positive resistances.");
                a.v=1/(1/a.v+1/b.v);
            } else {
                if(a.d==tempD&&!delta) {
                    if(op=='+') return fail("Cannot add absolute temperatures.");
                    delta=true;
                }
                if(a.d==timeD) mixedTime=true;
                a.v+=op=='+'?b.v:-b.v;
            }
        } else {
            bool divide=op=='/';
            if(divide&&b.v==0) return fail("Division by zero");
            if((a.d==tempD||b.d==tempD)&&!delta)
                return fail("Use delta for temperature differences.");
            const Unit *pref=nullptr;
            if(b.d==scalar) pref=a.pref;
            else if(!divide&&a.d==scalar) {pref=b.pref;a.power=b.power;}
            else if(!divide&&((a.d==chargeD&&b.d==voltD)||(b.d==chargeD&&a.d==voltD)||
                              (a.d==powerD&&b.d==timeD)||(b.d==powerD&&a.d==timeD))) pref=named("Wh");
            else if(divide&&a.d==energyD&&b.d==voltD) pref=named("Ah");
            else if(divide&&a.d==lengthD&&b.d==timeD&&a.pref&&b.pref) {
                if(!strcmp(a.pref->name,"km")&&!strcmp(b.pref->name,"h")) pref=named("km/h");
                else if(!strcmp(a.pref->name,"mi")&&!strcmp(b.pref->name,"h")) pref=named("mph");
            }
            a.pref=pref;
            for(int i=0;i<7;i++) {
                int k=a.d.d[i]+(divide?-1:1)*b.d.d[i];
                if(k < -32||k>32) return fail("Unit power too large");
                a.d.d[i]=(int8_t)k;
            }
            a.v=divide?a.v/b.v:a.v*b.v;
        }
        lastOp=op;
        return std::isfinite(a.v)||fail("Undefined or out of range");
    }

    bool term(const char *&p,Q &a) {
        const char *begin=p;
        bool number=readNum(p,a.v);
        if(!number) {
            if(take(p,"pi")) a.v=piVal;
            else if(take(p,"e")) a.v=2.718281828459045;
            else if(take(p,"ans")) a.v=env.ans;
            else return false;
        }

        if(!explicitTarget&&p>begin&&p[-1]!=' '&&*p&&strchr("tnk",*p)&&!letter(p[1])) return false;
        if(number&&take(p,"pi")) a.v*=piVal;
        const char *save=p,*r=p;
        bool mixed=digit(*r)&&number&&floor(a.v)==a.v;
        double top=0,bot=0;
        if((mixed&&readNum(r,top)&&take(r,"/"))||(!mixed&&take(r,"/"))) {
            if(readNum(r,bot)&&bot!=0&&letter(*r)) {
                if(mixed) a.v+=copysign(top/bot,a.v);
                else a.v/=bot;
                p=r;
            }
        }
        Measure u;
        bool shortMinutes=first&&first->dim==timeD&&first->factor>=60&&p>begin&&p[-1]!=' '&&take(p,"m");
        if(shortMinutes||readMeasure(p,u,st)) {
            if(shortMinutes) u={60,0,timeD,named("min"),1};
            found=true;
            if(!first) first=u.preferred;
            else if(!second) second=u.preferred;
            a.d=u.d;a.pref=u.preferred;a.power=u.exponent;
            a.v=(a.v+(delta?0:u.offset))*u.factor;
            if(a.d==tempD&&!delta&&a.v< -1e-10) return fail("Below absolute zero");
        } else if(p!=save) return false;
        return std::isfinite(a.v)||fail("Out of range");
    }

    bool parse(const char *s,Q &result) {
        Q args[14];
        char ops[24];
        int k=0,n=0;
        auto prec=[](char c) {return c=='^'?5:c=='~'?4:c=='*'||c=='/'?3:c=='+'||c=='-'?2:0;};
        auto reduce=[&]() {
            if(!n||!k) return false;
            char op=ops[--n];
            if(op=='R'||op=='~') return apply(args[k-1],Q{},op);
            if(k<2) return false;
            --k;
            return apply(args[k-1],args[k],op);
        };
        const char *p=skip(s);
        bool need=true;
        while(*p) {
            if(n>=24) return fail("Expression too deep");
            if(need) {
                if(take(p,"(")) {ops[n++]='(';continue;}
                if(take(p,"sqrt")) {if(!take(p,"(")) return false;ops[n++]='R';continue;}
                if(take(p,"parallel")) {if(!take(p,"(")) return false;ops[n++]='p';continue;}
                if((*p=='-'||*p=='+')&&!digit(p[1])&&p[1]!='.') {
                    if(*p=='-') ops[n++]='~';
                    p=skip(p+1); continue;
                }
                if(k>=14) return fail("Too many terms");
                args[k]=Q{};
                if(!term(p,args[k])) return false;
                ++k;need=false;
                continue;
            }
            if(*p==')'||*p==',') {
                while(n&&prec(ops[n-1])) if(!reduce()) return false;
                if(!n) return false;
                if(*p==',') {
                    if(ops[n-1]!='p') return false;
                    ops[n-1]='P';need=true;
                } else if(ops[n-1]=='(') --n;
                else if(ops[n-1]=='p'||!reduce()) return false;
                p=skip(p+1);
                continue;
            }
            char op=*p;
            if(strchr("+-*/^",op)) p=skip(p+1);
            else if(take(p,"plus")||take(p,"and")) op='+';
            else if(take(p,"minus")) op='-';
            else if(take(p,"times")||take(p,"multiplied by")||take(p,"x")) op='*';
            else if(take(p,"divided by")||take(p,"over")||take(p,"per")) op='/';
            else if(op=='(') op='*';
            else if(digit(op)&&k&&args[k-1].d!=scalar) {

                Q next;
                if(!term(p,next)) return false;
                Q &prior=args[k-1];
                char join=std::signbit(prior.v)?'-':'+';
                if(next.d==voltD&&prior.d==chargeD) join='*';
                else if(next.d==voltD&&prior.d==energyD) join='/';
                if(!apply(prior,next,join)) return false;
                continue;
            } else return false;
            while(n&&(prec(ops[n-1])>prec(op)||(op!='^'&&prec(ops[n-1])==prec(op)))) {
                if(!reduce()) return false;
            }
            ops[n++]=op;need=true;
        }
        while(n) if(!prec(ops[n-1])||!reduce()) return false;
        if(need||k!=1) return false;
        result=args[0];
        return true;
    }
};
const Unit *natural(const Q &q) {
    if(q.pref) return q.pref;
    const double v=fabs(q.v);
    if(q.d==ampD&&v>0&&v<1) return named(v<.001?"uA":"mA");
    if(q.d==timeD&&v>0&&v<1) return named(v<1e-6?"ns":v<.001?"us":"ms");
    if(q.d==freqD&&v>=1e3) return named(v>=1e9?"GHz":v>=1e6?"MHz":"kHz");
    if(q.d==ohmD&&v>=1e3) return named(v>=1e6?"Mohm":"kohm");
    for(const Unit &u:unitList) if(q.d==u.dim) return &u;
    return nullptr;
}
void asSI(const Dim &dim,char *name,size_t len) {
    const char *base[]={"m","kg","s","A","K","rad","bit"};
    *name=0;
    for(int i=0;i<7;i++) if(dim.d[i]) {
        size_t used=strlen(name);
        if(used>=len-1) break;
        snprintf(name+used,len-used,dim.d[i]==1?"%s%s":"%s%s^%d",used?" ":"",base[i],dim.d[i]);
    }
}
double reading(double v,const Measure &m,bool delta) {
    double d=v/m.factor-(delta?0:m.offset);
    if(m.d==tempD&&fabs(d)<1e-12) d=0;
    return d==0?0:d;
}
Measure measureFor(const Unit *u,int exponent=1) {
    Measure m={exponent==1?u->factor:pow(u->factor,exponent),u->offset,u->dim,u,(int8_t)exponent};
    for(auto &d:m.d.d) d*=exponent;
    return m;
}
bool duration(double seconds,char *text,size_t len) {
    if(fabs(seconds)>1e13) return false;

    double total=fabs(seconds),minutes=floor(total/60),s=fmod(total,60);
    if(minutes) {
        double ns=round(s*1e9)/1e9;
        if(fabs(ns-s)<1e-12) s=ns;
    }
    if(s>=59.999999995) {++minutes;s=0;}
    if(!minutes) {
        const Unit *u=named(total==0||total>=1?"s":total>=.001?"ms":total>=1e-6?"us":"ns");
        snprintf(text,len,"%.10g %s",seconds/u->factor,u->name);
        return true;
    }
    double h=floor(minutes/60),m=fmod(minutes,60);
    if(h) snprintf(text,len,"%s%.0f h %.0f min",seconds<0?"-":"",h,m);
    else snprintf(text,len,"%s%.0f min",seconds<0?"-":"",m);
    if(s>1e-12) snprintf(text+strlen(text),len-strlen(text)," %.10g s",s);
    return true;
}
void anglePi(double radians,char *text,size_t len) {
    *text=0;
    double coeff=radians/piVal;
    char out[40];
    if(!fraction(coeff,out,sizeof out)||!radians) return;
    char *den=strchr(out,'/');
    if(den) *den++=0;
    snprintf(text,len,"%spi%s%s rad",eq(out,"1")?"":eq(out,"-1")?"-":out,den?"/":"",den?den:"");
}

char *conversionIn(char *src) {
    for(char *p=src;*p;++p) {
        if(p==src||letter(p[-1])||(*p!='i'&&*p!='I')) continue;
        const char *dest=p;
        if(!take(dest,"in")||!*dest) continue;
        Standards st;
        Measure unit;
        const char *end=dest;
        if(!readMeasure(end,unit,st)) continue;
        if(*end&&!take(end,"at")&&!take(end,"@")&&!take(end,"using")&&!take(end,"with")) continue;
        *p=0;trim(src);
        return const_cast<char *>(dest);
    }
    return nullptr;
}
bool quantity(char *text,Answer &out,const Env &env) {
    char *src=text,*dest=nullptr,*volts=nullptr;
    bool convert=false;
    if(char *inner=inside(text,"convert")) {
        char *parts[3];int count=split(inner,parts,3);
        if(count!=2&&count!=3) return out.fail("Use convert(value,unit)");
        convert=true;src=parts[0];dest=parts[1];
        if(count==3) volts=parts[2];
    } else {
        const char *p=text;
        take(p,"please");
        take(p,"what is")||take(p,"what's")||take(p,"how much is")||take(p,"calculate");
        convert=take(p,"convert");
        if(take(p,"how many")) {
            dest=const_cast<char *>(p);
            take(p,"in");
            src=cutWord(const_cast<char *>(p),"in");
            if(!src) return false;
            trim(dest);
        } else {
            src=const_cast<char *>(p);
            dest=cutWord(src,"to");
            if(!dest) dest=cutWord(src,"into");
            if(!dest) dest=cutWord(src,"->");
            if(!dest) dest=cutWord(src,"as");
            if(!dest) dest=conversionIn(src);
        }
    }
    for(const char *sep:{"at","@","using","with"}) {
        if(!volts) volts=cutWord(src,sep);
        if(dest&&!volts) volts=cutWord(dest,sep);
    }
    const char *p=src;
    bool delta=take(p,"delta")||take(p,"difference of");
    src=const_cast<char *>(p);
    char line[108],unitName[44],baseName[44];

    int count=1;
    for(int i=0;i<count;i++) {
        Standards standard;
        standard.index=i;
        standard.temp=dest&&(eq(dest,"f")||eq(dest,"c")||eq(dest,"k"));
        Measure target;
        bool targetOk=false;
        if(dest) {
            const char *t=dest;
            targetOk=readMeasure(t,target,standard)&&!*t;
            if(targetOk&&target.d==tempD) standard.temp=true;
            if(targetOk&&target.d==timeD) standard.time=true;
        }
        if(!standard.time) {
            for(const char *q=src;*q;++q) if(!strncasecmp(q,"min",3)||!strncasecmp(q,"hour",4)) {
                standard.time=true;break;
            }
        }
        Q q;
        UnitExpr expr{standard,env};
        expr.delta=delta;
        expr.explicitTarget=dest;
        bool parsed=expr.parse(src,q);
        if(!expr.found&&!convert) return false;
        if(!parsed||!expr.found) {
            if(!expr.error&&!dest&&!convert) return false;
            if(expr.error&&eq(expr.error,"Incompatible units")) {
                fmt(line,"Cannot combine %s and %s by addition or subtraction.",
                    expr.first?expr.first->name:"the first term",expr.second?expr.second->name:"the second term");
                out.step("Compare dimensions",src,line);
                return out.fail(expr.error,line);
            }
            return out.fail(expr.error?expr.error:"Check quantity","Use a value and a unit, such as 25 km.");
        }
        if(delta&&q.d!=tempD) return out.fail("Use delta with temperature");
        if(dest&&!targetOk) return out.fail("Unknown destination unit","Type a compatible unit, such as cm or m/s.");
        if(standard.cup&&standard.gallon) return out.fail("Specify cup and gallon","Choose US, metric or Imperial units explicitly.");
        if(standard.cup) count=3;
        else if(standard.gallon) count=2;
        if(!i) {
            out.step("Read the quantities",src,expr.delta?"A change in temperature uses scale factors only.":"Bind each number to its unit before doing arithmetic.");
        }
        if(volts) {
            const char *v=volts;
            double voltage;
            if(!readNum(v,voltage)) return out.fail("Need the battery voltage");
            const Unit *vu=unitOf(v,standard);
            if(*v||(vu&&vu->dim!=voltD)||voltage<=0) return out.fail("Use a positive voltage");
            if(vu) voltage*=vu->factor;
            if(q.d==chargeD) {
                fmt(line,"%.9g Ah * %.9g V = %.9g Wh",q.v/3600,voltage,q.v/3600*voltage);
                q.v*=voltage;q.d=energyD;q.pref=named("Wh");
            } else if(q.d==energyD) {
                fmt(line,"%.9g Wh / %.9g V = %.9g Ah",q.v/3600,voltage,q.v/3600/voltage);
                q.v/=voltage;q.d=chargeD;q.pref=named("Ah");
            } else return out.fail("Need Ah, mAh or Wh");
            if(!i) out.step("Use the battery voltage",line,"Watt-hours equal amp-hours times the nominal voltage.");
        }
        if(dest&&q.d!=target.d) {
            if((q.d==chargeD&&target.d==energyD)||(q.d==energyD&&target.d==chargeD))
                return out.fail("Voltage required","Example: 2400 mAh at 3.7 V to Wh");
            return out.fail("Incompatible units","The source and destination have different dimensions.");
        }
        if(!dest) {
            if(const Unit *u=natural(q)) target=measureFor(u,q.pref?q.power:1);
            else {target.d=q.d;asSI(q.d,unitName,sizeof unitName);}
        }
        if(target.preferred) target.label(unitName,sizeof unitName);
        double value=reading(q.v,target,expr.delta);
        if(!std::isfinite(value)) return out.fail("Out of range");
        if(count>1) {
            const char *type=standard.cup?(i==0?"US cup":i==1?"Metric cup":"Imp cup"):(i?"Imp gal":"US gal");
            fmt(line,"%s: %.10g %s",type,value,unitName);
            if(!i) out.set(standard.cup?"Choose a cup standard":"US liquid or Imperial?","Volume standard","Press U for each standard. Enter shows all values.");
            out.unit(line);
            out.step(type,line,"Specify the standard in the expression for a single answer.");
            continue;
        }
        const char *diff=expr.delta?"delta ":"";
        out.number=value;
        out.approx=rounded(value);
        copy(out.title,dest?"Conversion":q.d==timeD?"Time":"Quantity");
        fmt(out.value,"%s%.10g%s%s",diff,value,*unitName?" ":"",unitName);
        if(!dest&&expr.mixedTime&&q.d==timeD&&duration(q.v,out.value,sizeof out.value)) {
            out.number=q.v;out.approx=false;
            fmt(out.detail,"%.10g seconds",q.v);
        }
        if(q.d==angleD&&eq(unitName,"rad")) {
            anglePi(value,line,sizeof line);
            if(strstr(line,"pi")) {
                copy(out.decimal,out.value);
                copy(out.value,line);out.approx=false;
            }
        }
        asSI(q.d,baseName,sizeof baseName);
        if(q.d==tempD) {
            fmt(line,"%.10g K",q.v);
            out.step(expr.delta?"Convert the difference":"Convert to kelvin",line,expr.delta?
                     "Ignore scale offsets. A Fahrenheit step is 5/9 of a kelvin.":
                     "K = degC + 273.15 or (degF + 459.67) * 5/9.");
        } else {
            fmt(line,"%.10g %s",q.v,baseName);
            const char *why=expr.lastOp=='/'?"Divide values and subtract matching unit powers.":
                expr.lastOp=='*'?"Multiply values and add matching unit powers.":
                expr.lastOp=='P'?"Add the reciprocal resistances, then invert the sum.":
                expr.lastOp=='+'||expr.lastOp=='-'?"Use common units before adding or subtracting.":
                "Scale the reading to base units.";
            if(!expr.lastOp&&expr.first&&expr.first->dim==q.d&&expr.first->factor!=1) {
                fmt(line,"%.9g * %.10g = %.9g %s",q.v/expr.first->factor,expr.first->factor,q.v,baseName);
            }
            out.step("Reduce to base units",line,why);
        }
        if(!out.detail[0]&&target.factor!=1&&q.d!=tempD)
            fmt(out.detail,"%.10g / %.10g = %.10g %s",q.v,target.factor,value,unitName);
        out.step("Write the result",out.value,q.d==tempD?"Apply the requested scale and any absolute offset.":
                 expr.mixedTime&&!dest?"Carry each 60 seconds into minutes and 60 minutes into hours.":
                 "Divide the base value by the destination scale.");

        if(q.d==timeD&&!expr.mixedTime&&fabs(q.v)>=60&&duration(q.v,line,sizeof line)&&strcmp(line,out.value)) out.unit(line);
        auto offer=[&](const Unit &u) {
            if(u.dim!=q.d||!strcmp(unitName,u.name)||out.nunits>=6) return;
            double n=reading(q.v,measureFor(&u),expr.delta);
            if(!std::isfinite(n)) return;
            fmt(line,"%s%.10g %s",diff,n,u.name);
            if(!strcmp(line,out.value)) return;
            for(int j=0;j<out.nunits;j++) if(!strcmp(out.units[j],line)) return;
            out.unit(line);
        };
        if(expr.first) offer(*expr.first);
        for(const auto &u:unitList) offer(u);
    }
    return true;
}
