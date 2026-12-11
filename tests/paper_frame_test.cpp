// Host test of the T5 e-paper frame logic (include/PaperFrame.h).
// c++ -std=c++17 -Wall -Wextra -Iinclude tests/paper_frame_test.cpp src/PaperFrame.cpp -o /tmp/paper_frame_test && /tmp/paper_frame_test
#include "PaperFrame.h"
#include <cstdio>
#include <cstring>
#include <vector>
using namespace paperframe;
static int failures=0;
#define CHECK(c) do{if(!(c)){std::printf("FAIL %s:%d %s\n",__FILE__,__LINE__,#c);failures++;}}while(0)
static int bit(const std::vector<uint8_t>& m,int w,int x,int y){return (m[size_t(y)*((w+7)/8)+(x>>3)]>>(7-(x&7)))&1;}

int main(){
  const int W=Width,H=Height;
  // Thresholds: black and white are exact in every format; the plain threshold splits at its level.
  {
    std::vector<uint8_t> g(16*4),m(2*4),q(8*4),t(2*4);
    for(int i=0;i<16*4;i++)g[i]=uint8_t(i%16*17); // 0,17..255 per row
    toThreshold(g.data(),16,4,t.data(),128);
    for(int x=0;x<16;x++)CHECK(bit(t,16,x,0)==(x*17>=128));
    toGray4(g.data(),16,4,q.data());
    CHECK(q[0]==0x01);CHECK(q[7]==0xEF);              // left pixel in the high nibble
    for(int y=0;y<4;y++)for(int x=0;x<4;x++){CHECK(ditherBit(0,x,y)==0);CHECK(ditherBit(255,x,y)==1);}
    // 50% gray: half of a 4x4 tile is white; 25%: a quarter (ordered dither keeps the mean).
    int half=0,quarter=0;
    for(int y=0;y<4;y++)for(int x=0;x<4;x++){half+=ditherBit(128,x,y);quarter+=ditherBit(64,x,y);}
    CHECK(half==8);CHECK(quarter==4);
    CHECK(shown(200,0,0,Depth::Gray4)==204);CHECK(shown(0,3,3,Depth::Mono)==0);
  }
  // Dithering is deterministic and position-bound: same frame, same bits; a change touches only its rows.
  {
    std::vector<uint8_t> g(size_t(W)*H),a((W+7)/8*H),b((W+7)/8*H);
    for(int y=0;y<H;y++)for(int x=0;x<W;x++)g[size_t(y)*W+x]=uint8_t((x*7+y*3)&255);
    toMono(g.data(),W,H,a.data());toMono(g.data(),W,H,b.data());
    CHECK(a==b);
    g[size_t(100)*W+500]^=0x80;toMono(g.data(),W,H,b.data());
    for(int y=0;y<H;y++)if(y!=100)CHECK(!memcmp(&a[size_t(y)*(W/8)],&b[size_t(y)*(W/8)],W/8));
  }
  // Band diff.
  {
    std::vector<uint8_t> a(size_t(W)*H,255),b=a;Band bs[8];
    CHECK(bands(a.data(),b.data(),W,H,bs,8)==0);                      // no change: no band
    b[size_t(200)*W+300]=0;
    CHECK(bands(a.data(),b.data(),W,H,bs,8)==1);                      // one pixel: one band
    CHECK(bs[0].y0==200&&bs[0].y1==200&&bs[0].x0==300&&bs[0].x1==300);
    b[size_t(210)*W+10]=0;                                            // 9 rows apart: merged
    CHECK(bands(a.data(),b.data(),W,H,bs,8,16)==1);
    CHECK(bs[0].y0==200&&bs[0].y1==210&&bs[0].x0==10&&bs[0].x1==300);
    b[size_t(400)*W+959]=0;                                           // far: a second band
    CHECK(bands(a.data(),b.data(),W,H,bs,8,16)==2);
    CHECK(bs[1].y0==400&&bs[1].x1==959);
    CHECK(bands(a.data(),b.data(),W,H,bs,8,0)==3);                    // no merging gap
    CHECK(bands(a.data(),b.data(),W,H,bs,2,0)==2&&bs[1].y0==210&&bs[1].y1==400); // overflow folds into the last
    b[0]=0;b[size_t(H-1)*W+W-1]=0;                                    // the frame edges
    int n=bands(a.data(),b.data(),W,H,bs,8,16);
    CHECK(bs[0].y0==0&&bs[n-1].y1==H-1);
  }
  // Gray detection: a UI frame stays 1 bpp, a map-like frame goes to 4 bpp.
  {
    std::vector<uint8_t> g(size_t(W)*H,255);
    for(int i=0;i<W*H/50;i++)g[size_t(i)*50]=128;                    // 2% anti-aliased edges
    CHECK(!needsGray(g.data(),W,H));
    for(size_t i=0;i<g.size();i+=5)g[i]=100;                          // 20% mid tones
    CHECK(needsGray(g.data(),W,H));
  }
  // Refresh policy.
  {
    State s;
    CHECK(plan(s,0,0,H,false,false)==Action::None);
    CHECK(plan(s,1,10,H,false,false)==Action::Bands);
    CHECK(plan(s,2,H*6/10,H,false,false)==Action::FullMono);         // most of the screen changed
    CHECK(s.sinceFull==0);
    for(int i=0;i<BandsPerFull;i++)CHECK(plan(s,1,4,H,false,false)==Action::Bands);
    CHECK(plan(s,1,4,H,false,false)==Action::FullMono);               // ghosting cleanup
    CHECK(plan(s,1,4,H,true,false)==Action::FullGray);
    CHECK(plan(s,1,4,H,false,false)==Action::FullMono);               // leaving a gray picture: clean full
    CHECK(plan(s,1,4,H,false,false)==Action::Bands);
    CHECK(plan(s,0,0,H,false,true)==Action::FullMono);                // a requested clear
  }
  std::printf(failures?"paper_frame_test: %d FAILED\n":"paper_frame_test: ok\n",failures);
  return failures?1:0;
}
