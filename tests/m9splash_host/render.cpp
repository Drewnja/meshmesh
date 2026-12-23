// Build the original artwork off-device, with no Arduino dependencies.
#include <cstdint>
#include <cstdio>
#include <cmath>
#include <algorithm>
namespace splash {
namespace {
using std::min;
using std::max;
constexpr int Width=320;
#include "art.inc"
void render(int steps){
 static uint16_t image[Width*240];
 for(int i=0;i<=steps;i++){
  paint(image,0,0,Width,240,float(i)/steps,i==steps);
  word(image);
  fwrite(image,sizeof image,1,stdout);
 }
}
}
int main(){splash::render(24);}
