namespace {
float phase(unsigned age,int span){
 float t=min(1.f,float(age)/span);
 return t*t*(3-2*t);
}
Face smaller(Face f){return f==Word?Hero:f==Hero?Bold:f==Bold?Nav:Mini;}
Color warn(const Scene& c){return c.bg==rgb(0xf5f8fa)?rgb(0x973b00):rgb(0xffbd73);}
void center(Scene& c,int y,const char* t,Face f,Color col,int w=226){c.text(120,y,t,f,col,w,1);}
void heading(Scene& c,const char* title,const char* sub="",int offset=0){
 int room=224-width(sub,Mini)-6;
 c.text(10,11+offset,title,width(title,Nav)<=room?Nav:Mini,c.fg,room);
 if(*sub)c.text(230,11+offset,sub,Mini,c.muted,122,2);
}
void rail(Scene& c,const char* s){
 c.box(10,112,220,1,c.plate);c.hint(s);
}
int wrapped(Scene& c,const char* txt,int y,int lines,Color col,int w=220,int skip=0){
 int n=0;char row[160];
 while(*txt&&n<lines){
  int count=fitPrefix(txt,Mini,w);if(!count)break;
  if(txt[count]){int j=count;while(j>count/2&&txt[j]!=' ')--j;if(j>count/2)count=j;}
  count=min(159,count);memcpy(row,txt,count);row[count]=0;
  if(skip)--skip;else{center(c,y+n*14,row,Mini,col,w);n++;}
  txt+=count;while(*txt==' ')txt++;
 }
 return n;
}

void fittedText(Scene& c,int x,int y,const char* text,Face face,Color ink,int room,int align=0){
 char scratch[160];
 c.text(x,y,ellipsize(scratch,text,face,room),face,ink,room,align);
}

int mathLine(Scene* c,int x,int y,const char* t,int n,Face f,Color ink,int depth=0){
 int start=x;
 if(n<1||n>159)return 0;
 auto word=[&](const char* src,int k,Face face,int y0){
  char tok[161];memcpy(tok,src,k);tok[k]=0;
  if(c)c->text(x,y0,tok,face,ink);
  x+=width(tok,face);
 };
 if(depth>3||n>68){word(t,n,f,y);return x-start;}
 int slash=-1,lvl=0;bool splitOK=true;
 for(int i=0;i<n;i++){
  if(!lvl&&slash>=0&&i>slash+1&&(t[i]=='('||isalpha(t[i]))&&(isdigit(t[i-1])||t[i-1]==')'))splitOK=false;
  if(t[i]=='(')lvl++;if(t[i]==')')lvl--;
  if(!lvl&&t[i]=='/'){if(slash>=0)splitOK=false;slash=i;}
  if(!lvl&&(strchr("=,; +*",t[i])||(t[i]=='-'&&i&&t[i-1]!='/'&&t[i-1]!='^')))splitOK=false;
 }
 if(splitOK&&slash>0&&slash<n-1&&f!=Mini&&depth<2){
  Face sf=smaller(f==Word?Hero:f);int h=f==Word||f==Hero?11:8;
  int a=mathLine(nullptr,0,0,t,slash,sf,ink,depth+1);
  int b=mathLine(nullptr,0,0,t+slash+1,n-slash-1,sf,ink,depth+1);int w=max(a,b)+8;
  if(c){mathLine(c,x+(w-a)/2,y-h,t,slash,sf,ink,depth+1);
   c->box(x,y,w,1,ink);mathLine(c,x+(w-b)/2,y+h,t+slash+1,n-slash-1,sf,ink,depth+1);}
  return w;
 }
 auto endGroup=[&](int from){int d=1;for(int j=from+1;j<n;j++){d+=(t[j]=='(')-(t[j]==')');if(!d)return j;}return -1;};
 const int height=f==Word?14:f==Hero?10:f==Mini?5:7;
 for(int i=0;i<n;){
  if(t[i]=='^'&&i+1<n){
   int j=i+1,k=j;bool paren=t[j]=='(';
   if(paren){k=endGroup(j);++j;}
   else{
    if(t[k]=='-')++k;
    if(k<n&&isalpha(t[k])){
     while(k<n&&isalpha(t[k]))++k;
     if(k<n&&t[k]=='('){int end=endGroup(k);k=end<0?j:end+1;}
    }else while(k<n&&(isdigit(t[k])||t[k]=='.'))++k;
   }

   if(k>j&&k+paren<n&&t[k+paren]=='^'){
    word(t+i,1,f,y);++i;continue;
   }
   if(k>j){x+=mathLine(c,x+1,y-height+1,t+j,k-j,smaller(f),ink,depth+1)+2;i=k+paren;continue;}
  }
  bool radical=i+5<n&&!strncmp(t+i,"sqrt(",5);
  bool trig=i+4<n&&(!strncmp(t+i,"sin(",4)||!strncmp(t+i,"cos(",4)||!strncmp(t+i,"tan(",4));
  if(radical||trig){
   int k=i+(radical?4:3),z=endGroup(k);
   if(z>k+1){
    if(trig)word(t+i,4,f,y);
    int w=height+2;
    if(radical){
     if(c){c->line(x,y,x+2,y-1,ink);c->line(x+2,y-1,x+w/2,y+height-1,ink);
      c->line(x+w/2,y+height-1,x+w-1,y-height-2,ink);}
     x+=w;
    }
    int advance=mathLine(c,x+1,y,t+k+1,z-k-1,f,ink,depth+1);
    if(radical&&c)c->box(x-1,y-height-2,advance+3,1,ink);
    x+=advance+2;if(trig)word(")",1,f,y);i=z+1;continue;
   }
  }
  if(i+1<n&&t[i]=='p'&&t[i+1]=='i'&&(i==0||!isalpha(t[i-1]))){
   int w=height+4,h=height*2/3;
   if(c){c->box(x,y-h,w,2,ink);c->line(x+3,y-h,x+2,y+h,ink);c->line(x+w-3,y-h,x+w-3,y+h,ink);c->box(x+w-3,y+h,3,1,ink);}
   x+=w+1;i+=2;continue;
  }
  if(t[i]=='*'){
   int h=max(2,height/2);if(c){c->line(x+3,y-h,x+3+h*2,y+h,ink);c->line(x+3,y+h,x+3+h*2,y-h,ink);}
   x+=6+2*h;++i;continue;
  }
  if(i+2<n&&!strncmp(t+i,"+/-",3)){
   int w=height+3;if(c){c->box(x,y+height/2,w,2,ink);c->box(x,y-3,w,2,ink);c->box(x+w/2-1,y-3-w/2,2,w,ink);}
   x+=w+2;i+=3;continue;
  }
  if(i+3<n&&!strncmp(t+i," or ",4)&&f==Word){x+=4;word("or",2,Nav,y+1);x+=4;i+=4;continue;}
  if(strchr("+-=",t[i])&&i>0&&i+1<n&&t[i-1]!=' '&&t[i+1]!=' '&&!strchr("(eE<>*/^",t[i-1])){
   int pad=f==Hero||f==Word?3:1;x+=pad;word(t+i,1,f,y);x+=pad;++i;continue;
  }
  if(i+2<n&&!strncmp(t+i,"deg",3)&&(!isalpha(t[i+3])||t[i+3]=='C'||t[i+3]=='F')){
   if(c)c->arc(x+3,y-height+2,max(2,height/4),1,0,360,ink);
   x+=8;i+=3;continue;
  }
  int j=i+1;
  while(j<n&&!strchr("^*+-=psctd ",t[j]))j++;
  word(t+i,j-i,f,y);i=j;
 }
 return x-start;
}
void formula(Scene& c,const char* t,int y,Face f,Color ink,int maxW=218,int centerX=120){
 if(!*t)return;
 int n=strlen(t);
 int w=mathLine(nullptr,0,y,t,n,f,ink);
 while(w>maxW&&f!=Mini){f=smaller(f);w=mathLine(nullptr,0,y,t,n,f,ink);}
 if(w>maxW||c.n>70||n>68){
  fittedText(c,centerX,y,t,Mini,ink,maxW,1);return;
 }
 int prior=c.n,used=c.used;mathLine(&c,centerX-w/2,y,t,n,f,ink);
 if(c.n>88){c.n=prior;c.used=used;fittedText(c,centerX,y,t,Mini,ink,maxW,1);}
}
void expression(Scene& c,const char* t,int y,Color col){

 if(!strncasecmp(t,"solve(",6)&&t[strlen(t)-1]==')'){
  char eq[160];copy(eq,t+6);eq[strlen(eq)-1]=0;
  if(eq[0]!='['){int depth=0;for(char* p=eq;*p;p++){
    depth+=(*p=='(')-(*p==')');
    if(*p==','&&!depth){*p=0;break;}
   }formula(c,eq,y,Hero,col);return;}
 }
 if(!strncasecmp(t,"nIntegrate(",11)||!strncasecmp(t,"integrate(",10)){
  const char* h=strchr(t,'(')+1;char arg[160];copy(arg,h);int n=strlen(arg);
  if(n&&arg[n-1]==')'){
   arg[n-1]=0;char* a[4]={arg};int d=0,m=1;
   for(char* q=arg;*q;q++){d+=(*q=='(')-(*q==')');if(!d&&*q==','&&m<4){*q=0;a[m++]=q+1;}}
   if(m==4&&strlen(a[2])<5&&strlen(a[3])<5&&strlen(a[1])==1){
    char expr[130];snprintf(expr,sizeof expr,"%.110s d%s",a[0],a[1]);
    int w=mathLine(nullptr,0,0,expr,strlen(expr),Hero,col);
    if(w<=167){
     int x=120-(w+36)/2;
     for(int b=0;b<2;b++){c.line(x+b,y+13,x+3+b,y+15,col);c.line(x+3+b,y+15,x+6+b,y+12,col);
      c.line(x+6+b,y+12,x+10+b,y-12,col);c.line(x+10+b,y-12,x+13+b,y-15,col);c.line(x+13+b,y-15,x+16+b,y-13,col);}
     c.text(x+18,y-10,a[3],Mini,col,24);c.text(x+10,y+12,a[2],Mini,col,24);
     mathLine(&c,x+38,y,expr,strlen(expr),Hero,col);return;
    }
   }
  }
 }
 formula(c,t,y,Hero,col);
}
void editor(Scene& c,State& s,uint32_t now,float u){
 const bool empty=!*s.input;
 heading(c,"Calculator",s.book.env.degrees?"DEG":"RAD");
 c.box(10,22,220,1,c.plate);
 int y=empty?54:41;char prefix[160];copy(prefix,s.input);prefix[s.caret]=0;
 Face face=c.round?Round:Body;
 auto a=fitSuffix(prefix,s.caret,face,184);int left=a.first-prefix;
 char line[160];copy(line,s.input+left);line[fitPrefix(line,face,209)]=0;
 c.text(15,y,empty?"Type an expression":line,Body,empty?c.muted:c.fg,210);
 if(left)c.text(4,y,"<",Mini,c.muted);
 if(strlen(line)<strlen(s.input)-left)c.text(230,y,">",Mini,c.muted);
 if(!s.full||now-s.editAt<480||now/500%2==0)c.box(13+a.pixels,y-9,2,19,c.accent,1);
 if(empty){
  center(c,84,"Try   15% of 250",Nav,c.accent);
  center(c,101,"Down for examples",Mini,c.muted);
 }else{
  int rise=s.full?int(4*(1-phase(now-s.editAt,130))):0;
  c.surface(7,58,226,50,10,mix(c.bg,c.plate,9),mix(c.bg,c.plate,5),mix(c.bg,c.accent,3));
  expression(c,s.input,83+rise,mix(c.bg,c.accent,int(u*15)));
 }
 rail(c,empty?"Up = History    Tab = Tools":"Enter = Run    Tab = Tools");
}
bool matrixResult(Scene& c,const char* value,int y,Color col){
 char text[160];copy(text,value);
 char* nums[4];int n=0;
 for(char* p=text;*p;){
  if(*p=='['||*p==']'||*p==','||*p==' '){*p++=0;continue;}
  if(n>=4)return false;
  nums[n++]=p;while(*p&&!strchr(",[] ",*p))++p;
 }
 if(n!=4||!strstr(value,"], ["))return false;
 for(auto t:nums)if(width(t,Nav)>80)return false;
 for(int x:{26,212}){
  c.box(x,y-19,2,39,col);for(int j:{-19,18})c.box(x==26?x:x-6,y+j,8,2,col);
 }
 for(int j=0;j<4;j++)c.text(76+88*(j%2),y-10+20*(j/2),nums[j],Nav,col,79,1);
 return true;
}
void answer(Scene& c,State& s,unsigned age){
 auto& a=s.out;Color accent=a.error?warn(c):c.accent;
 float t=s.swapping?1.f:phase(age,258),fast=s.swapping?1.f:phase(age,125),impact=4*t*(1-t);
 bool swap=s.swapping&&age<240;
 float swapT=phase(age,225);
 int bounce=round(4*sin(t*3.14159f)),rise=round((1-t)*15);
 const bool details=strlen(a.value)>25||strlen(a.detail)>0;
 bool tip=!strncmp(a.value,"Tip ",4)&&strstr(a.value,"  Total ");
 const char* result=display(s,s.unit,s.decimal);
 char alt[36]="";
 if(s.unit)snprintf(alt,sizeof alt,"Unit  %d / %d",1+s.unit,1+a.nunits);
 const char* legend=a.error?"Esc to edit":s.unit?alt:s.decimal?"Decimal":a.approx?"Estimate":details?"Down for details":"";
 heading(c,s.decimal&&!strcmp(a.title,"Exact value")?"Value":a.title,legend);
 int y=40+int((1-fast)*13);
 expression(c,s.input,y,c.fg);
 int left=7+round(32*(1-t))-int(impact*2),top=61+rise-bounce;
 int height=47+int(impact*5);
 Color border=mix(c.plate,accent,min(15,6+int(impact*9)+int(28*swapT*(1-swapT))));
 c.surface(left,top,240-2*left,height,11,mix(c.plate,accent,2+int(impact*2)),mix(c.bg,c.plate,10),border);
 int cy=top+height/2;
 if(tip){
  char n[48];auto* sep=strstr(result,"  Total ");
  if(sep){
   snprintf(n,sizeof n,"%.*s",int(sep-result-4),result+4);
   c.box(119,top+7,1,height-14,mix(c.plate,accent,4));
   for(int j=0;j<2;j++){
    int x=j?173:66;Color co=mix(c.plate,accent,int(phase(age>unsigned(j*60)?age-j*60:0,230)*15));
    c.text(x,cy-11,j?"Total":"Tip",Mini,c.muted,90,1);formula(c,j?sep+8:n,cy+7,Hero,co,92,x);
   }
  }
 }else{
  Color col=mix(c.plate,accent,int(fast*15));
  if(swap){
   bool old=swapT<.5f;
   if(old)result=display(s,s.oldUnit,s.oldDecimal);
   cy+=round((old?-swapT:1-swapT)*24);col=mix(c.plate,accent,int(15*abs(1-2*swapT)));
  }
  if(impact>.02f){
   int spread=round(impact*15);
   c.box(120-spread,top,2*spread,1,accent);c.box(120-spread,top+height-1,2*spread,1,accent);
  }
  if(!strncmp(result,"[[",2)&&matrixResult(c,result,cy,col)){}
  else if(strlen(result)>30&&width(result,Mini)>207)wrapped(c,result,cy-13,3,col,201);
  else formula(c,result,cy,s.decimal||s.unit||tip?Hero:Word,col,207);
 }
 rail(c,a.error?"Enter = Fix    Esc = Back":a.plot[0]&&a.decimal[0]?"Enter = Steps    D = Form    G = Plot":a.plot[0]?"Enter = Steps    G = Graph":a.nunits?"Enter = Steps    U = Units":a.decimal[0]?(s.decimal?"Enter = Steps    D = Exact":"Enter = Steps    D = Decimal"):"Enter = Steps    Esc = Edit");
}
void menu(Scene& c,State& s,float ease){
 auto p=s.place.page;int n=elements(s),i=s.place.index;
 char count[28];snprintf(count,sizeof count,"%d / %d",i+1,n);
 heading(c,p==Examples?categories[s.category]:titles[p],count);
 int first=clamp(i-2,0,max(0,n-4));
 float selected=i-first;
 if(s.menuTween&&abs(i-s.oldIndex)==1){
  int oldFirst=clamp(s.oldIndex-2,0,max(0,n-4));
  selected+=(s.oldIndex-oldFirst-selected)*(1-ease);
 }
 int y=27+int(26*selected);
 c.box(6,y,226,25,c.accent,6);
 if(n>4){int h=max(7,101*4/n);c.box(236,28,2,101,c.plate,1);c.box(236,28+(101-h)*first/(n-4),2,h,c.accent,1);}
 for(int j=0;j<4&&first+j<n;j++){
  int k=first+j;const char* name="";const char* value=nullptr;char temp[40];
  switch(p){
   case Tools:name=tools[k];break;
   case Templates:name=templates[k].name;value=templates[k].line;break;
   case Groups:name=categories[k];break;
   case Examples:name=examples[offsets[s.category]+k];break;
   case Recent:name=s.past[k];break;
   case Preferences:name=pref[k];value=k==0?(s.book.env.degrees?"Degrees":"Radians"):k==1?(s.book.env.complexMode?"Complex":"Real"):nullptr;break;
   case Gallery:name=galleries[k].name;break;
   case Analyze:name=actions[k];break;
   case Functions:{auto* g=plot.get();name=k==2?"Replace second curve":!k?g->first:g->pair?g->second:"Add a curve";break;}
   case Save:case Load:snprintf(temp,sizeof temp,"Worksheet  %d",k+1);name=temp;break;
   default:break;
  }
  if(p==Examples||p==Recent||p==Functions){
   Face f=c.round?Round:Body;
   if(width(name,f)>204)f=Mini;
   fittedText(c,14,40+j*26,name,f,abs(j-selected)<.51f?c.focus:c.fg,210);
  }else c.menu(j,selected,name,value);
 }
}
void steps(Scene& c,State& s,float u){
 int i=s.place.index;auto& a=s.out;auto& st=a.steps[i];char title[40];
 snprintf(title,sizeof title,"Step %d of %d",i+1,a.count);
 heading(c,title);
 for(int j=0;j<a.count;j++)c.box(230-(a.count-j)*13,10,10,3,j<i?c.accent:j==i?mix(c.plate,c.accent,int(15*u)):c.plate,1);
 int offset=round((1-u)*(s.backwards?-10:10));
 c.text(12+offset,32,st.title,width(st.title,Bold)<210?Bold:Nav,c.accent,214);
 if(width(st.expr,Mini)>216)wrapped(c,st.expr,49,2,c.fg);
 else formula(c,st.expr,59,Hero,c.fg,214,120+offset);
 wrapped(c,st.why,84,2,c.muted);
 rail(c,i+1>=a.count?"Esc = Back    Enter = Done":"Left/Right = Step    Esc = Result");
}
void drawChoice(Scene& c,State& s,float u){
 int i=s.place.index;
 if(s.place.page==Variable){
  heading(c,"Solve for");char eq[160];snprintf(eq,sizeof eq,"%.*s",int(strlen(s.input)-7),s.input+6);
  formula(c,eq,39,Hero,c.fg);
  for(int j=0;j<2;j++){
   char k[]={s.choices[j],0};c.box(60+j*64,58,56,30,j==i?mix(c.plate,c.accent,int(u*15)):c.plate,7);
   c.text(88+64*j,73,k,Hero,i==j?c.focus:c.fg,50,1);
  }
  center(c,101,"Which variable do you want?",Mini,c.muted);
  rail(c,"Left/Right = Variable    Enter = Solve");
 }else{
  heading(c,"Choose grouping");char a[160],b[160];
  if(!grouping(s.input,a,b))return;
  for(int j=0;j<2;j++){
   int y=44+j*45;
   if(j==i){c.box(9,y-21,222,42,mix(c.bg,c.plate,int(u*15)),8);c.text(16,y,">",Body,c.accent);}
   formula(c,j?b:a,y,Hero,i==j?c.accent:c.fg,186);
  }
  rail(c,"Up/Down = Select    Enter = Use");
 }
}
void extras(Scene& c,State& s,unsigned age){
 auto p=s.place.page;int i=s.place.index;float u=phase(age,160);
 char tmp[160];int rise=round((1-u)*6);
 if(p==Matrix||p==MatrixEntry){
  heading(c,"Matrix",p==Matrix?"D = Determinant":"Enter to finish");
  c.text(15,65,"A =",Hero,c.fg,50);
  for(int x:{65,224}){
   c.box(x,30,2,72,c.fg);for(int y:{30,100})c.box(x==65?x:x-7,y,9,2,c.fg);
  }
  for(int j=0;j<4;j++){
   int x=106+j%2*77,y=49+j/2*34;bool selected=j==(p==Matrix?i:s.cell);
   if(selected)c.box(x-35,y-14,70,28,c.accent,6);
   c.text(x,y,s.matrix[j],width(s.matrix[j],Bold)>65?Mini:Bold,selected?c.focus:c.fg,66,1);
  }
  rail(c,p==Matrix?"Type = Edit    Enter = Invert":"Backspace = Delete    Enter = Set");
 }else if(p==Sheet){
  heading(c,"Worksheet","E = Edit formula");
  if(s.formula){
   formula(c,"K = (m*v^2)/2",40+rise,Hero,c.fg);
   snprintf(tmp,sizeof tmp,"%d * %d^2 / 2",s.mass,s.speed);
   formula(c,tmp,68,Bold,c.muted);
   snprintf(tmp,sizeof tmp,"%.6g J",s.mass*s.speed*s.speed*.5);formula(c,tmp,94,Hero,c.accent);
   rail(c,"Enter = Inputs    Esc = Back");
  }else{
   for(int j=0;j<2;j++){
    int y=35+25*j;
    if(i==j)c.box(8,y-11,224,23,c.plate,6);
    c.text(16,y,j?"Speed":"Mass",Nav,i==j?c.fg:c.muted);
    snprintf(tmp,sizeof tmp,j?"%d m/s":"%d kg",j?s.speed:s.mass);
    if(i==j){c.text(116,y,"<",Bold,c.accent);c.text(218,y,">",Bold,c.accent);}
    c.text(171,y,tmp,Bold,i==j?c.accent:c.fg,90,1);
   }
   c.surface(8,75,224,34,9,mix(c.plate,c.accent,2),c.plate,c.plate);
   c.text(16,92,"Energy",Nav,c.muted);
   snprintf(tmp,sizeof tmp,"%.6g J",s.mass*s.speed*s.speed*.5);
   c.text(220,92+rise,tmp,Hero,c.accent,146,2);
   rail(c,"Left/Right = Adjust    Enter = Formula");
  }
 }else if(p==Help){
  snprintf(tmp,sizeof tmp,"%d / %d",i+1,int(size(help)));
  heading(c,"Key guide",tmp);center(c,36+rise,help[i][0],Bold,c.accent);
  for(int j=1;j<4;j++)center(c,43+j*18,help[i][j],Mini,c.fg);
  rail(c,"Left/Right = Page    Esc = Back");
 }else if(p==Details){
  heading(c,s.out.title,"Answer details");
  char combined[480];snprintf(combined,sizeof combined,"%s   %s   %s   %s",s.out.value,s.out.decimal,s.out.detail,s.input);
  int until=wrapped(c,combined,31,6,c.fg,220,i);
  if(!until)center(c,62,"End of answer",Nav,c.muted);
  rail(c,"Up/Down = Scroll    Esc = Back");
 }else if(p==Working){
  expression(c,s.input,31,c.fg);
  int y=52+int((1-u)*7);
  c.surface(8,y,224,52,12,mix(c.plate,c.accent,2),c.plate,mix(c.plate,c.accent,7));
  if(s.full){
   c.arc(31,y+26,10,3,0,360,mix(c.plate,c.accent,4));
   c.arc(31,y+26,10,3,(age/3)%360,235,c.accent);
  }
  c.text(132,y+17,s.submitted?"Calculating":"Preparing",Bold,c.fg,174,1);
  c.text(132,y+35,s.submitted?"Evaluating expression":"Allocating workspace",Nav,c.muted,179,1);
  c.hint("Esc = Cancel");
 }
}
}
void draw(Scene& c,uint32_t now,bool smooth){
 auto* ptr=session.get();if(!ptr)return;State& s=*ptr;s.full=smooth;s.frame=now;
 unsigned age=smooth?now-s.start:1000;
 float u=phase(age,155);
 auto p=s.place.page;
 switch(p){
 case Edit:editor(c,s,now,u);break;
 case Result:answer(c,s,age);break;
 case Steps:steps(c,s,u);break;
 case GraphView:{
  auto* g=plot.get();if(!g)break;
  int reveal=s.backwards?228:int(228*phase(age,310));
  if(smooth&&s.movingPlot&&now-s.editAt<116){
   Camera target(*g);s.camera.tween(*g,phase(now-s.editAt,116));
   g->draw(c,reveal);target.restore(*g);
  }else{g->draw(c,reveal);s.movingPlot=false;}
  break;
 }
 case Table:if(plot.get())plot.get()->drawTable(c);break;
 case Grouping:case Variable:drawChoice(c,s,u);break;
 case Working:if(age<115)editor(c,s,now,1);else extras(c,s,age-115);break;
 case Matrix:case MatrixEntry:case Help:case Sheet:case Details:extras(c,s,age);break;
 default:menu(c,s,u);break;
 }

 if(smooth&&age<160&&p!=Edit&&p!=Working&&p!=Result&&!s.menuTween&&p!=GraphView){
  int d=round((1-u)*(s.backwards?-7:7));
  for(int k=0;k<c.n;k++){
   auto& o=c.ops[k];if(o.y>21&&o.y<111){o.y+=d;if(o.type==1)o.h+=d;}
  }
 }
 if(s.message[0]&&c.n<95){c.box(6,110,228,24,c.plate,6);center(c,122,s.message,Mini,c.accent,218);}
}
