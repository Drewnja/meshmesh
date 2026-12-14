#include <initializer_list>
#ifndef MM_NRF52
#ifdef ARDUINO
#include <Arduino.h>
#endif
#include "GroupMap.h"
namespace groupmap {
static const char* const names[]={"Camp","Water","Danger","Meet","Car","Flag","Route","Zone","Delete"};
static const char alphabet[]="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
// Keep endpoints. At the limit remove the interior point with the smallest
// triangle area, but only if the resulting edge still fits a signed delta.
bool append(Object& o,Point p){
 if(o.kind<Route){o.p[0]=p;o.count=1;return true;}
 if(o.count>MaxPoints)return false;
 auto edge=[](Point a,Point b){
  int64_t x=int64_t(a.lon)-b.lon,y=int64_t(a.lat)-b.lat;
  return (x||y)&&x>=-32768&&x<=32767&&y>=-32768&&y<=32767;
 };
 if(o.count&&!edge(p,o.p[o.count-1]))return false;
 if(o.count==MaxPoints){
  int best=-1;int64_t minArea=INT64_MAX;
  for(unsigned i=1;i<MaxPoints;i++){
   auto a=o.p[i-1],b=o.p[i],c=i+1==MaxPoints?p:o.p[i+1];
   if(!edge(c,a))continue;
   int64_t area=(int64_t(b.lon)-a.lon)*(int64_t(c.lat)-a.lat)-(int64_t(c.lon)-a.lon)*(int64_t(b.lat)-a.lat);
   if(area<0)area=-area;
   if(area<minArea){minArea=area;best=i;}
  }
  if(best<0)return false;
  --o.count;memmove(o.p+best,o.p+best+1,(o.count-best)*sizeof(Point));
 }
 o.p[o.count++]=p;return true;
}
bool valid(const Object& o){
 if(!o.id||!o.version||!o.channel||o.kind>Removed||o.count>MaxPoints)return false;
 if(o.kind==Removed?o.count!=0:o.kind<Route?o.count!=1:o.count<(o.kind==Zone?3:2))return false;
 size_t n=strnlen(o.label,sizeof o.label);
 if(n>LabelBytes||!meshmesh::validUtf8((const uint8_t*)o.label,n))return false;
 for(size_t i=0;i<n;i++)if(uint8_t(o.label[i])<32||o.label[i]==127)return false;
 for(unsigned i=0;i<o.count;i++){
  Point a=o.p[i];
  if(a.lat< -8505112||a.lat>8505112||a.lon< -18000000||a.lon>18000000)return false;
  if(i){
   int dx=a.lon-o.p[i-1].lon,dy=a.lat-o.p[i-1].lat;
   if(dx< -32768||dx>32767||dy< -32768||dy>32767||(!dx&&!dy))return false;
  }
 }
 return true;
}
// Fixed width little endian header, followed by one absolute point and signed deltas.
bool encode(const Object& o,char (&text)[152]){
 if(!valid(o))return false;
 uint8_t b[71];meshmesh::put64(b,o.id);meshmesh::put32(b+8,o.writer);meshmesh::put32(b+12,o.stamp);
 b[16]=o.version;b[17]=o.version>>8;b[18]=o.kind*16+o.count;
 unsigned len=19;
 if(o.count){
  meshmesh::put32(b+19,o.p[0].lat);meshmesh::put32(b+23,o.p[0].lon);len=27;
  for(unsigned i=1;i<o.count;i++){
   for(int d:{o.p[i].lat-o.p[i-1].lat,o.p[i].lon-o.p[i-1].lon}){
    b[len++]=uint16_t(d);b[len++]=uint16_t(d)>>8;
   }
  }
 }
 char coords[32]={};
 if(o.kind<Route)snprintf(coords,sizeof coords," %.5f,%.5f",o.p[0].lat/1e5,o.p[0].lon/1e5);
 int n=snprintf(text,sizeof text,"📍 %s%s %s [mm1:",names[o.kind],coords,o.label);
 uint32_t acc=0;int bits=0;
 for(unsigned i=0;i<len;i++){
  acc=(acc<<8)|b[i];bits+=8;
  while(bits>=6){bits-=6;text[n++]=alphabet[(acc>>bits)&63];}
 }
 if(bits)text[n++]=alphabet[(acc<<(6-bits))&63];
 text[n++]=']';text[n]=0;return n<=134;
}
bool decode(uint64_t channel,const char* text,Object& out){
 size_t n=strlen(text);
 if(n>134||n<36||strncmp(text,"📍 ",5)||text[n-1]!=']')return false;
 const char* suffix=strrchr(text,'[');
 if(!suffix||strncmp(suffix,"[mm1:",5))return false;
 uint8_t b[71];unsigned len=0;uint32_t acc=0;int bits=0;
 for(auto s=suffix+5;s<text+n-1;s++){
  auto a=strchr(alphabet,*s);if(!a)return false;
  acc=(acc<<6)|(a-alphabet);bits+=6;
  if(bits>=8){if(len==sizeof b)return false;bits-=8;b[len++]=acc>>bits;}
 }
 if(len<19||bits>=6||(acc&((1u<<bits)-1)))return false;
 Object o={};o.channel=channel;o.id=meshmesh::get64(b);o.writer=meshmesh::get32(b+8);o.stamp=meshmesh::get32(b+12);
 o.version=b[16]+256*b[17];o.kind=b[18]>>4;o.count=b[18]&15;
 if(o.count>MaxPoints||len!=(o.count?23u+4*o.count:19u))return false;
 if(o.count)o.p[0]={int32_t(meshmesh::get32(b+19)),int32_t(meshmesh::get32(b+23))};
 for(unsigned i=1;i<o.count;i++){
  auto d=b+23+i*4;Point a=o.p[i-1];
  if(a.lat< -9000000||a.lat>9000000||a.lon< -18000000||a.lon>18000000)return false;
  o.p[i]={a.lat+int16_t(d[0]+256*d[1]),a.lon+int16_t(d[2]+256*d[3])};
 }
 const char* label=strchr(text+5,' ');if(!label)return false;
 if(o.kind<Route)label=strchr(label+1,' ');
 if(!label||suffix<label+2||suffix-label-2>int(LabelBytes))return false;
 memcpy(o.label,label+1,suffix-label-2);
 char check[152];if(!encode(o,check)||strcmp(check,text))return false;
 out=o;return true;
}
Object* Store::find(uint64_t channel,uint64_t id){
 for(unsigned i=0;i<size;i++)if(items[i].channel==channel&&items[i].id==id)return items+i;
 return nullptr;
}
bool Store::clean(uint32_t now){
 unsigned was=size;
 for(unsigned i=0;i<size;)if(items[i].expired(now))items[i]=items[--size];else i++;
 return size!=was;
}
bool Store::merge(const Object& o,uint32_t now){
 if(!valid(o)||o.expired(now)||uint64_t(o.stamp)>uint64_t(now)+300)return false;
 Object* old=find(o.channel,o.id);
 if(old){
  if(o.version<old->version||(o.version==old->version&&o.writer<=old->writer))return false;
  *old=o;
 }else{
  if(size==Capacity)return false;
  items[size++]=o;
 }
 return true;
}
}
#endif
