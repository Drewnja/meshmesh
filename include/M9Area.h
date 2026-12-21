#pragma once
#include <Arduino.h>
#include <math.h>

// Bounds are fractions of a Web Mercator world, max edges exclusive.
struct M9Area {
 double west=0,north=0,east=0,south=0;
 int first=0,last=0;
 unsigned count=0;
 static double lat(double y){return atan(sinh(M_PI*(1-2*y)))*180/M_PI;}
 static double lon(double x){return x*360-180;}
 bool square(double latitude,double longitude,int z,int pixels,int deepest){
  count=0;
  if(!isfinite(latitude)||!isfinite(longitude)||fabs(latitude)>85.05112878||fabs(longitude)>180||
     z<10||z>18||deepest<z||deepest>18||pixels<16||pixels>192)return false;
  double x=(longitude+180)/360,y=(1-asinh(tan(latitude*M_PI/180))/M_PI)/2;
  double r=pixels/(512.*(1<<z));
  west=x-r;east=x+r;north=y-r;south=y+r;first=z;last=deepest;
  if(west<0||east>1||north<0||south>1)return false;
  for(int level=z;level<=last;level++){
   int scale=1<<level;
   count+=unsigned(ceil(east*scale)-floor(west*scale))*unsigned(ceil(south*scale)-floor(north*scale));
  }
  return count&&count<=400;
 }
};
