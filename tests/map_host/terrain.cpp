#include "M9Area.h"
#include <cassert>
#include <vector>
#include <zlib.h>
bool decodeTerrain(const uint8_t*,size_t,uint16_t*,String&);
using Bytes=std::vector<uint8_t>;
void word(Bytes& b,uint32_t n){for(int i=24;i>=0;i-=8)b.push_back(uint8_t(n>>i));}
void chunk(Bytes& b,const char* tag,Bytes data){
 word(b,data.size());size_t at=b.size();b.insert(b.end(),tag,tag+4);b.insert(b.end(),data.begin(),data.end());
 word(b,crc32(0,b.data()+at,b.size()-at));
}
int main(){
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
