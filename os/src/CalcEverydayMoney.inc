bool pct(const char *&p){return take(p,"%")||take(p,"percent")||take(p,"per cent");}
double cash(double n) {

    return copysign(round(nextafter(fabs(n)*100,INFINITY))/100,n);
}
bool money(char *text,Answer &out,const Env &env) {
    const char *p=text;
    take(p,"what is")||take(p,"what's")||take(p,"how much is");
    take(p,"the");
    double a=0,b=0;
    char line[96],more[88];
    auto answer=[&](double n,const char *title,const char *format="%.10g") {
        if(!std::isfinite(n)) return out.fail("Out of range");
        out.number=n;
        bool currency=!strncmp(format,"%.2f",4);
        if(currency&&fabs(n)>1e13) return out.fail("Amount out of range");
        fmt(out.value,format,currency?cash(n):n);
        copy(out.title,title);
        out.approx=currency?fabs(cash(n)-n)>1e-10:rounded(n);
        return true;
    };
    auto ratio=[&](double part,double base,const char *title) {
        if(base==0) return out.fail("Undefined percentage","The reference amount is zero.");
        fmt(line,"%.9g / %.9g * 100",part,base);
        out.step("Compare to the base",line,"Multiply the ratio by 100 to express it as a percent.");
        return answer(part/base*100,title,"%.10g%%");
    };
    auto bill=[&](double amount,double percent,bool tip) {
        double extra=amount*percent/100,total=amount+extra;
        if(!std::isfinite(total)||fabs(total)>1e13||fabs(amount)>1e13) return out.fail("Amount out of range");
        fmt(line,"%.10g * %.8g / 100 = %.2f",amount,percent,cash(extra));
        out.step(tip?"Calculate the tip":"Calculate the tax",line,"Apply the rate to the original bill.");
        fmt(line,"%.2f + %.2f = %.2f",cash(amount),cash(extra),cash(total));
        out.step("Add to the bill",line);
        answer(total,tip?"Tip and total":"Including tax","%.2f");
        fmt(out.detail,"%.2f + %.2f %s = %.2f",cash(amount),cash(extra),tip?"tip":"tax",cash(total));
        if(tip) fmt(out.value,"Tip %.2f  Total %.2f",cash(extra),cash(total));
        out.approx=fabs(round(total*100)-total*100)>1e-8;
        return true;
    };
    if(take(p,"what percent of")||take(p,"what percentage of")||take(p,"what % of")) {
        if(!readNum(p,b)||!take(p,"is")||!readNum(p,a)||*p) return false;
        return ratio(a,b,"Percentage");
    }
    bool firstTip=take(p,"tip");
    if(firstTip||take(p,"tax")) {
        if(!readNum(p,a)||!pct(p)||!(take(p,"on")||take(p,"of"))||!readNum(p,b)||*p) return false;
        return bill(b,a,firstTip);
    }
    bool margin=take(p,"margin"),markup=!margin&&take(p,"markup");
    if(margin||markup) {
        if(!take(p,"(")||!readNum(p,a)||!take(p,",")||!readNum(p,b)||!take(p,")")||*p)
            return out.fail("Need cost and price","Example: margin(60,100)");
        fmt(line,"%.9g - %.9g = %.9g",b,a,b-a);
        out.step("Subtract the cost",line,"Profit equals selling price minus cost.");
        return ratio(b-a,margin?b:a,margin?"Profit margin":"Markup");
    }
    if(take(p,"split")) {
        if(!readNum(p,a)||!(take(p,"by")||take(p,"among")||take(p,"between")||take(p,"/"))||
           !readNum(p,b)||(*p&&!take(p,"people"))||*p||a<0||a>1e12||b<1||b>1e6||floor(b)!=b)
            return out.fail("Need a bill and head count","Use split 57.60 by 4 with a positive whole number of people.");
        double cents=round(a*100),each=floor(cents/b),rem=cents-b*each;
        if(fabs(a*100-cents)>1e-6) return out.fail("Use whole cents");
        fmt(line,"%.0f cents / %.0f = %.0f, remainder %.0f",cents,b,each,rem);
        out.step("Divide in cents",line,"Keep the remainder so the shares add back to the bill.");
        if(!rem) return answer(each/100,"Split bill","%.2f each");
        fmt(line,"%.0f x %.2f + %.0f x %.2f",rem,(each+1)/100,b-rem,each/100);
        out.step("Give out extra cents",line,"Add one cent to each of the first shares until none remain.");
        out.set(line,"Split bill","Every cent is allocated.");
        if(b<=4) {
            out.value[0]=0;
            for(int i=0;i<b;i++) {
                size_t used=strlen(out.value);
                snprintf(out.value+used,sizeof(out.value)-used,"%s%.2f",i?" + ":"",(each+(i<rem))/100);
            }
        }
        return true;
    }
    if(take(p,"original price")||take(p,"original amount")) {
        take(p,"if");
        if(!readNum(p,a)||!take(p,"after")||!readNum(p,b)||!pct(p)||!(take(p,"off")||take(p,"discount")||!*p)||*p)
            return out.fail("Enter price and discount","Example: original price if 80 after 20% off");
        if(b>=100) return out.fail("No unique original price","Use a discount below 100%.");
        fmt(line,"%.9g / (1 - %.9g/100)",a,b);
        out.step("Reverse the discount",line,"Divide by the fraction of the original price still paid.");
        return answer(a/(1-b/100),"Original price","%.2f");
    }
    auto change=[&](bool up) {
        if(!take(p,"by")||!readNum(p,b)||!pct(p)||*p) return false;
        fmt(line,"%.9g * %.9g / 100 = %.9g",a,b,a*b/100);
        out.step("Calculate the change",line,"Use the starting amount as the reference.");
        fmt(line,"%.9g %c %.9g",a,up?'+':'-',a*b/100);
        out.step(up?"Add the change":"Subtract the change",line);
        return answer(a*(1+(up?b:-b)/100),up?"Increase":"Decrease");
    };
    bool up=take(p,"increase")||take(p,"raise");
    bool down=!up&&(take(p,"decrease")||take(p,"reduce")||take(p,"discount"));
    if(up||down) {
        return readNum(p,a)&&change(up);
    }
    bool changing=take(p,"percent change")||take(p,"percentage change")||take(p,"change");
    bool from=take(p,"from");
    if(!readNum(p,a)) return false;
    if(take(p,"increase")||take(p,"increased")) return change(true);
    if(take(p,"decrease")||take(p,"decreased")) return change(false);
    if(take(p,"out of")) {
        if(!readNum(p,b)) return false;
        take(p,"as a percentage")||take(p,"as a percent");
        return !*p&&ratio(a,b,"Percentage");
    }
    bool rate=pct(p);
    if(changing||from||rate) {
        if(take(p,"to")) {
            if(!readNum(p,b)) return false;
            if(rate&&!pct(p)) return false;
            bool points=take(p,"in percentage points")||take(p,"percentage points")||take(p,"in pp");
            if(*p||(!changing&&!points&&!from)) return false;
            fmt(line,"%.9g - %.9g = %+.9g",b,a,b-a);
            out.step("Subtract the starting value",line,points?"Subtract the two percentages directly.":"This gives the absolute change.");
            if(points) {
                if(a) fmt(out.detail,"Relative change %+.9g%%",(b-a)/a*100);
                else copy(out.detail,"Relative change undefined at zero.");
                return answer(b-a,"Percentage points","%+.10g percentage points");
            }
            if(!a) {
                fmt(more,"Absolute change %+.9g. The reference is zero.",b);
                return out.fail("Relative change undefined",more);
            }
            fmt(line,"%.9g / %.9g * 100",b-a,a);
            out.step("Compare to the start",line,"A relative change uses the initial amount as its reference.");
            return answer((b-a)/a*100,"Percent change","%+.10g%%");
        }
        if(changing||from) return false;
        if(!*p) {
            fmt(line,"%.10g / 100",a);
            out.step("Divide by 100",line,"Percent means per hundred.");
            answer(a/100,"Percent");
            if(fraction(a/100,more,sizeof more,10000)&&strchr(more,'/')) {
                copy(out.decimal,out.value);copy(out.value,more);out.approx=false;
            }
            return true;
        }
        bool tip=take(p,"tip"),tax=!tip&&take(p,"tax");
        bool off=!tip&&!tax&&(take(p,"off")||take(p,"discount on"));
        if(tip||tax||off) {
            take(p,"on")||take(p,"of");
            if(!readNum(p,b)||*p) return false;
            if(!off) return bill(b,a,tip);
            fmt(line,"%.9g * (1 - %.9g/100)",b,a);
            out.step("Keep the remaining share",line);
            return answer(b*(1-a/100),"Discounted price","%.2f");
        }
        if(take(p,"of")&&readNum(p,b)&&!*p) {
            fmt(line,"%.9g * %.9g / 100",b,a);
            out.step("Apply the rate",line,"Multiply the amount by the fraction of a hundred.");
            return answer(b*a/100,"Percent of amount");
        }
        return false;
    }
    if(take(p,"is")) {
        if(take(p,"what percent of")||take(p,"what percentage of")||take(p,"what % of")) {
            if(!readNum(p,b)||*p) return false;
            return ratio(a,b,"Percentage");
        }
        if(!readNum(p,b)||!pct(p)||!take(p,"of what")||*p) return false;
        if(!b) return out.fail("No unique whole","A zero rate cannot recover the original amount.");
        fmt(line,"%.9g / (%.9g/100)",a,b);
        out.step("Recover the whole",line,"Divide the part by its rate.");
        return answer(a/(b/100),"Original amount");
    }
    if(take(p,"includes")||take(p,"including")) {
        if(!readNum(p,b)||!pct(p)||!take(p,"tax")||*p) return false;
        if(b<=-100) return out.fail("Invalid tax rate");
        double base=a/(1+b/100);
        if(fabs(base)>1e13||fabs(a)>1e13) return out.fail("Amount out of range");
        double initial=cash(base),tax=cash(a)-initial;
        fmt(line,"%.2f / (1 + %.9g/100) = %.2f",cash(a),b,initial);
        out.step("Remove the tax",line,"The total equals the original amount times one plus the rate.");
        fmt(line,"%.2f - %.2f = %.2f",cash(a),initial,tax);
        out.step("Find tax paid",line);
        fmt(line,"Base %.2f  Tax %.2f",initial,tax);
        out.set(line,"Tax included");
        out.number=base; out.approx=fabs(round(base*100)-base*100)>1e-8;
        return true;
    }
    const char *afterAmount=p;
    if(take(p,"less")||take(p,"minus")||take(p,"plus")||take(p,"+")||take(p,"-")) {

        p=afterAmount;
        double value=a;
        int count=0;
        while(*p) {
            bool add=take(p,"plus")||take(p,"+");
            bool symbolic=!add&&take(p,"-");
            if(!add&&!symbolic&&!take(p,"less")&&!take(p,"minus")) return false;
            if(!readNum(p,b)||!pct(p)) return false;
            if(add) {
                bool tip=take(p,"tip");
                if((tip||take(p,"tax"))&&!*p) return bill(value,b,tip);
                if(!count) break;
                return out.fail("Name the extra charge","Add tax or tip explicitly after a discount.");
            }
            if(symbolic&&!take(p,"off")) {
                if(!count) break;
                return out.fail("Use less for discounts");
            }
            double next=value*(1-b/100);
            fmt(line,"%.9g * (1 - %.9g/100) = %.9g",value,b,next);
            out.step("Apply discount",line,count?"Use the already reduced price.":"Subtract the rate from one before multiplying.");
            ++count;
            value=next;
        }
        if(count&&!*p) return answer(value,"Discounted price");
        if(!count&&!*p&&strchr(text,'%')) {
            double result=eval(text,env);
            if(!std::isfinite(result)) return false;
            fmt(line,"%.9g%% = %.9g",b,b/100);
            out.step("Read a bare percent",line,"Use increase by or decrease by to apply a relative change.");
            return answer(result,"Arithmetic");
        }
    }
    return false;
}
