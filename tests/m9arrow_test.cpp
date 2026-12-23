#include "M9ArrowRepeat.h"
#include <cassert>
int main(){
 M9ArrowRepeat r;
 for(int k=0xb4;k<=0xb7;++k){
  r.press(k,100,1,true);
  assert(!r.poll(115,2,false)); // a short pulse is not a hold
  assert(!r.poll(650,3,true));
  r.press(k,700,3,true);
  assert(!r.poll(1099,3,true));
  assert(r.poll(1100,3,true)==k);
  assert(!r.poll(1101,3,true));
  assert(r.poll(3400,3,true)==k);
  assert(r.poll(3465,3,true)==k);
  assert(!r.poll(3530,5,true)); // release and press between polls
  r.press(k,UINT32_MAX-199,7,true);
  assert(!r.poll(199,7,true));
  assert(r.poll(200,7,true)==k);
  r.cancel();assert(!r.poll(700,7,true));
 }
 r.press(13,0,9,true);assert(!r.poll(500,9,true));
 r.press(0xb6,0,9,false);assert(!r.poll(500,9,true));
}
