// Frame logic of the T5 e-paper driver (PaperFrame.h). Plain C++: built for every target and on the host.
#include "PaperFrame.h"
#include <string.h>
namespace paperframe {
namespace {
// Bayer 4x4 thresholds, spread over 8..248: 0 is always below (black), 255 always above (white).
constexpr uint8_t Bayer[4][4]={{0,8,2,10},{12,4,14,6},{3,11,1,9},{15,7,13,5}};
inline uint8_t threshold(int x,int y){return uint8_t(Bayer[y&3][x&3]*16+8);}
}
uint8_t ditherBit(uint8_t gray,int x,int y){return gray>=threshold(x,y)?1:0;}
void toMono(const uint8_t* gray,int w,int h,uint8_t* out){
  int stride=(w+7)/8;
  for(int y=0;y<h;y++){const uint8_t* s=gray+size_t(y)*w;uint8_t* d=out+size_t(y)*stride;memset(d,0,stride);
    for(int x=0;x<w;x++)if(ditherBit(s[x],x,y))d[x>>3]|=0x80>>(x&7);}
}
void toThreshold(const uint8_t* gray,int w,int h,uint8_t* out,uint8_t level){
  int stride=(w+7)/8;
  for(int y=0;y<h;y++){const uint8_t* s=gray+size_t(y)*w;uint8_t* d=out+size_t(y)*stride;memset(d,0,stride);
    for(int x=0;x<w;x++)if(s[x]>=level)d[x>>3]|=0x80>>(x&7);}
}
void toGray4(const uint8_t* gray,int w,int h,uint8_t* out){
  int stride=(w+1)/2;
  for(int y=0;y<h;y++){const uint8_t* s=gray+size_t(y)*w;uint8_t* d=out+size_t(y)*stride;memset(d,0,stride);
    for(int x=0;x<w;x++){uint8_t v=s[x]>>4;d[x>>1]|=(x&1)?v:uint8_t(v<<4);}}
}
uint8_t shown(uint8_t gray,int x,int y,Depth d){
  if(d==Depth::Gray4)return uint8_t((gray>>4)*17);
  return ditherBit(gray,x,y)?255:0;
}
void preview(const uint8_t* gray,int w,int h,Depth d,uint8_t* out){
  for(int y=0;y<h;y++)for(int x=0;x<w;x++)out[size_t(y)*w+x]=shown(gray[size_t(y)*w+x],x,y,d);
}
bool needsGray(const uint8_t* gray,int w,int h){
  size_t total=size_t(w)*h,mid=0,limit=total*GrayPermille/1000;
  for(size_t i=0;i<total;i++)if(gray[i]>=GrayLow&&gray[i]<=GrayHigh&&++mid>limit)return true;
  return false;
}
int bands(const uint8_t* before,const uint8_t* after,int w,int h,Band* out,int max,int gap){
  if(max<=0)return 0;
  int n=0;
  for(int y=0;y<h;y++){
    const uint8_t* a=before+size_t(y)*w;const uint8_t* b=after+size_t(y)*w;
    if(!memcmp(a,b,w))continue;
    int x0=0,x1=w-1;
    while(a[x0]==b[x0])x0++;
    while(a[x1]==b[x1])x1--;
    if(n&&(y-out[n-1].y1-1<=gap||n==max)){Band& l=out[n-1];l.y1=y;if(x0<l.x0)l.x0=x0;if(x1>l.x1)l.x1=x1;}
    else out[n++]=Band{y,y,x0,x1};
  }
  return n;
}
Action plan(State& s,int nBands,int changedRows,int height,bool gray,bool force){
  if(!force&&!nBands)return Action::None;
  Action a;
  if(gray)a=Action::FullGray;
  else if(force||s.lastGray||changedRows*100>height*FullRowsPercent||s.sinceFull>=BandsPerFull)a=Action::FullMono;
  else a=Action::Bands;
  if(a==Action::Bands)s.sinceFull++;else s.sinceFull=0;
  s.lastGray=a==Action::FullGray;
  return a;
}
}
