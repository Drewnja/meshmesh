// Production camera composition (src/UiM9Camera.inc) against the plain per-pixel definition of a pan.
#include "Motion.h"
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
using std::max;using std::min;
template<class T>T constrain(T v,T lo,T hi){return v<lo?lo:v>hi?hi:v;}
// The part of the UI the camera uses.
constexpr int W=320,H=240,Bar=21,Foot=220;
using namespace motion;
alignas(4) uint16_t canvas[W*H],shown[W*H],panel[W*H],held[W*H];
const uint16_t* rowA(int y){return shown+y*W;}
const uint16_t* rowB(int y){return canvas+y*W;}
const uint16_t* rowPrev(int y){return held+y*W;}
uint16_t* buffer(size_t bytes){return static_cast<uint16_t*>(malloc(bytes));}
bool enabled(){return true;}
struct Canvas {uint16_t* getBuffer(){return canvas;}} screen;
Canvas& g(){return screen;}
enum {Idle,Camera};
enum {Off,Reduced,Full};
int page=0,mode=Full;
struct {int kind=Idle;} a;
struct Frame {
 bool mapLayer=false,mapMove=false,mapFade=false;int page=0;
 struct {bool empty() const{return true;}} dialog;
} cur,last;
#include "../../src/UiM9Camera.inc"

unsigned seed=7;
int number(int n){seed=seed*1103515245u+12345u;return int((seed>>16)%unsigned(n));}
int main(){
 camera::layer=buffer(W*camera::Rows*2);
 for(int i=0;i<W*H;i++)shown[i]=uint16_t(number(65536));
 for(int i=0;i<W*camera::Rows;i++)camera::layer[i]=uint16_t(number(65536));
 alignas(4) uint16_t out[W],expected[W];
 int rows=0;
 for(int round=0;round<600;round++){
  // The HUD: single pixels at odd and even columns, wide panels, or nothing.
  memcpy(canvas+Bar*W,camera::layer,W*camera::Rows*2);
  for(int k=number(12);k>0;k--){
   int x=number(W),y=Bar+number(camera::Rows),w=1+number(number(2)?3:W-x);
   for(int i=x;i<min(W,x+w);i++)canvas[y*W+i]=uint16_t(number(65536));
  }
  camera::dz=0;
  camera::dx=number(2*W+1)-W;camera::dy=number(2*camera::Rows+1)-camera::Rows;
  if(round%5==0)camera::dx=0;
  if(round%7==0)camera::dy=0;
  // Outside 0..1 too: a retargeted move can start anywhere.
  camera::prepare((number(1401)-200)/1000.f);
  if(round==1)camera::offsetX=2*W;
  if(round==2)camera::offsetX=-2*W;
  for(int y=Bar;y<Foot;y++){
   const uint16_t *hud=rowB(y),*base=camera::layer+(y-Bar)*W;
   int from=y+camera::offsetY,to=from-camera::dy;
   const uint16_t* src=from>=Bar&&from<Foot?rowA(from):nullptr;
   const uint16_t* dst=to>=Bar&&to<Foot?camera::layer+(to-Bar)*W:nullptr;
   for(int x=0;x<W;x++){
    int u=x+camera::offsetX,v=u-camera::dx;
    expected[x]=hud[x]!=base[x]?hud[x]:src&&unsigned(u)<unsigned(W)?src[u]:dst&&unsigned(v)<unsigned(W)?dst[v]:base[x];
   }
   memset(out,0xa5,sizeof out);
   camera::compose(y,out);
   assert(!memcmp(out,expected,sizeof out));rows++;
  }
 }
 printf("PASS camera pan spans and HUD overlay: %d rows\n",rows);
}
