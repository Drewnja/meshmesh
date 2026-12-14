#pragma once
#include <math.h>

namespace atlas {
constexpr double Earth=6371000, Rad=M_PI/180;
struct Point {double lat,lon;};
struct Path {
 Point a,b;
 double length,bearing;
 Path(Point from,Point to):a(from),b(to){
  double u=a.lat*Rad,v=b.lat*Rad,l=remainder(b.lon-a.lon,360.)*Rad;
  double x=cos(u)*sin(v)-sin(u)*cos(v)*cos(l),y=sin(l)*cos(v);
  length=Earth*atan2(hypot(x,y),sin(u)*sin(v)+cos(u)*cos(v)*cos(l));
  bearing=atan2(y,x)/Rad;
 }
 Point at(double f)const;
};
inline Point step(Point a,double metres,double degrees){
 double l=a.lat*Rad,d=metres/Earth,b=degrees*Rad;
 double s=sin(l)*cos(d)+cos(l)*sin(d)*cos(b);
 double v=asin(s<-1?-1:s>1?1:s);
 return {v/Rad,remainder(a.lon+atan2(sin(b)*sin(d)*cos(l),cos(d)-sin(l)*sin(v))/Rad,360.)};
}
inline Point Path::at(double f)const{return step(a,length*f,bearing);}
inline double fspl(double metres,double MHz){return 20*log10(4*M_PI*metres*MHz/299.792458);}
struct Sample {float terrain,line,radius;};
inline Sample sample(double distance,double f,double MHz,double a,double b,double ground){
 double product=distance*distance*f*(1-f);
 return {float(ground+product/(2*(4./3)*Earth)),float(a+(b-a)*f),
         float(.6*sqrt(299.792458/MHz*product/distance))};
}
enum Verdict {Clear,Partial,Blocked};
struct Clearance {
 float los=INFINITY,margin=INFINITY;
 int worst=0;
 void add(Sample s,int i){
  float gap=s.line-s.terrain;
  if(gap<los){los=gap;worst=i;}
  if(gap-s.radius<margin)margin=gap-s.radius;
 }
 Verdict verdict()const{return los<=0?Blocked:margin<0?Partial:Clear;}
};
}
