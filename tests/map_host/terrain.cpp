#include "M9Area.h"
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <vector>
#include <zlib.h>
bool decodeTerrain(const uint8_t*,size_t,uint16_t*,String&);
using Bytes=std::vector<uint8_t>;
void word(Bytes& b,uint32_t n){for(int i=24;i>=0;i-=8)b.push_back(uint8_t(n>>i));}
void chunk(Bytes& b,const char* tag,Bytes data){
 word(b,data.size());size_t at=b.size();b.insert(b.end(),tag,tag+4);b.insert(b.end(),data.begin(),data.end());
 word(b,crc32(0,b.data()+at,b.size()-at));
}
bool decodePngTile(const uint8_t*,size_t,uint16_t*,String&);
// Independent PNG encoder: every filter, colour type and size of the 8-bit paths against direct conversion.
int paethOf(int a,int b,int c){
 int p=a+b-c,pa=abs(p-a),pb=abs(p-b),pc=abs(p-c);
 return pa<=pb&&pa<=pc?a:pb<=pc?b:c;
}
void rasters(){
 unsigned seed=1;auto random=[&]{seed=seed*1103515245u+12345u;return uint8_t(seed>>16);};
 static uint16_t out[65536];int cases=0;
 for(int size:{256,512})for(int type:{0,2,4,6})for(int filter=0;filter<=5;filter++){
  const int ch=type==0?1:type==2?3:type==4?2:4,stride=size*ch;
  Bytes px(size*stride);
  for(size_t i=0;i<px.size();i++){
   px[i]=random();
   // Opaque, transparent and partial alpha.
   if((type==4||type==6)&&int(i%ch)==ch-1&&px[i]<160)px[i]=px[i]<20?0:255;
  }
  Bytes raw;
  for(int y=0;y<size;y++){
   int f=filter<5?filter:y%5; // 5: a different filter on each row
   raw.push_back(uint8_t(f));
   for(int i=0;i<stride;i++){
    int a=i>=ch?px[y*stride+i-ch]:0,b=y?px[(y-1)*stride+i]:0,c=y&&i>=ch?px[(y-1)*stride+i-ch]:0;
    int guess=f==1?a:f==2?b:f==3?(a+b)/2:f==4?paethOf(a,b,c):0;
    raw.push_back(uint8_t(px[y*stride+i]-guess));
   }
  }
  Bytes b={137,80,78,71,13,10,26,10},packed(compressBound(raw.size()));
  uLongf n=packed.size();assert(compress(packed.data(),&n,raw.data(),raw.size())==Z_OK);packed.resize(n);
  Bytes head;word(head,size);word(head,size);head.insert(head.end(),{8,uint8_t(type),0,0,0});
  chunk(b,"IHDR",head);chunk(b,"IDAT",packed);chunk(b,"IEND",{});
  String error;assert(decodePngTile(b.data(),b.size(),out,error));
  int step=size/256;
  for(int y=0;y<256;y++)for(int x=0;x<256;x++){
   const uint8_t* p=&px[y*step*stride+x*step*ch];
   int a=type==4?p[1]:type==6?p[3]:255,bg[3]={0xe0,0xe4,0xe0},v[3];
   for(int k=0;k<3;k++)v[k]=((ch>=3?p[k]:p[0])*a+bg[k]*(255-a)+127)/255;
   assert(out[y*256+x]==uint16_t((v[0]&0xf8)<<8|(v[1]&0xfc)<<3|v[2]>>3));
  }
  cases++;
 }
 printf("PASS PNG filters, RGB/RGBA/gray and 2:1 tiles: %d cases\n",cases);
}
int main(){
 rasters();
 M9Area box;
 assert(box.square(0,0,14,128,16)&&box.count==12);
 assert(!box.square(0,0,10,144,18));
 assert(!box.square(0,180,13,80,14));
 assert(!box.square(NAN,0,13,80,14));
 Bytes raw;
 for(int y=0;y<256;y++){
  raw.push_back(0);
  for(int x=0;x<256;x++){
   // Four cells, positive/negative heights, with a fractional channel.
   int metres=x/2-y/2+(x&1)+(y&1);
   int h=metres+32768;
   raw.insert(raw.end(),{uint8_t(h>>8),uint8_t(h),192});
  }
 }
 Bytes b={137,80,78,71,13,10,26,10},packed(compressBound(raw.size()));
 uLongf n=packed.size();assert(compress(packed.data(),&n,raw.data(),raw.size())==Z_OK);packed.resize(n);
 chunk(b,"IHDR",{0,0,1,0,0,0,1,0,8,2,0,0,0});chunk(b,"IDAT",packed);chunk(b,"IEND",{});
 uint16_t grid[65536];String error;
 assert(decodeTerrain(b.data(),b.size(),grid,error));
 for(int i=0;i<65536;i++)assert(int16_t(grid[i])==i/4%128-i/512+2);
 assert(!decodeTerrain(b.data(),b.size()-5,grid,error));
 puts("PASS terrain PNG, signed heights, 2x2 average, region bounds and tile count");
}
