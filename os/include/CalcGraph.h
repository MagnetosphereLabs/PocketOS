#pragma once
#include "CalcCore.h"
#include "Paint.h"
namespace calc86 {
enum PlotKind:uint8_t {Curve,Polar,Param,Implicit,Vertical,Points,Segment,Fit,Sequence,Histogram,Field,Contour,Surface};
enum Analysis:uint8_t {Trace,Pan,Zero,Cross,Low,High,Tangent,Area,Integral};
struct Plot{
 Program a,b;
 char first[100]{},second[80]{};
 double xs[24]{},ys[24]{};
 double origin=0,mid=0,scale=19,yscale=19,lo=-6,hi=6,step=1;
 int count=0,shade=0;PlotKind kind=Curve;
 bool pair=false,strict=false,table=false,exterior=false;
 Analysis action=Trace;
 bool parse(const char*,const Env&);
 double at(double x,int branch=0)const;
 double solve(int which,double l,double r,double* xs,int cap,int branch=0)const;
 double area(double l,double r,bool between,bool* exact=nullptr,int branch=0) const;
 int lastRow()const;

 bool oval()const{return kind==Implicit&&ys[0]>0;}
 int ovalRows()const{return int(std::clamp(ceil(ys[0]),2.,10000.));}
};
struct Graph:Plot{
 double cx=0,cy=0,sx=19,sy=19,t=0,rotate=.72,tilt=.48;
 double marks[12]{},amount=0,areaLo=0,areaHi=0;
 int found=0,selected=0,branch=0,row=0;
 uint8_t data[760]{}; int used=0;bool changed=true,exact=false;
 void reset();
 bool open(const char*,const Env&);
 bool analyze(Analysis);
 void move(int h,int v,int zoom);
 void point(double& x,double& y)const;
 void sample();
 void draw(ui::Scene&,int reveal);
 void startTable();
 void scrollTable(int direction);
 bool traceRow();
 bool tableX(int index,double& x)const;
 void drawTable(ui::Scene&);
};
}
