// c++ -std=c++17 -Iinclude tests/atlas_host/main.cpp -o /tmp/los && /tmp/los
#include "RadioAtlas.h"
#include <cassert>
using namespace atlas;
int main(){
 assert(fabs(fspl(1000,1000)-92.45)<.01);
 assert(fabs(fspl(1556,868.731)-95.06)<.02);
 auto mid=sample(1000,.5,1000,10,10,0);
 assert(fabs(mid.radius-5.194)<.01 && mid.terrain<.015);
 Clearance c;c.add(mid,1);assert(c.verdict()==Clear);
 c.add(sample(1000,.5,1000,10,10,6),2);assert(c.verdict()==Partial);
 c.add(sample(1000,.5,1000,10,10,30),3);assert(c.verdict()==Blocked&&c.worst==3);
 // Boundary verdicts: exact tangent on ray is Blocked; exact 60% Fresnel boundary is Clear.
 Clearance touch;touch.add(Sample{10.f,10.f,5.f},1);assert(touch.verdict()==Blocked);
 Clearance edge;edge.add(Sample{5.f,10.f,5.f},1);assert(edge.verdict()==Clear);
 auto longPath=sample(50000,.5,868,30,30,0);
 assert(fabs(longPath.terrain-36.79)<.02 && longPath.terrain>longPath.line);
 Path p({0,179.99},{0,-179.99});
 assert(fabs(p.length-2223.9)<.1&&fabs(fabs(p.at(.5).lon)-180)<1e-6);
 // Compass steps at high latitude round-trip to distance and bearing.
 Point north{60.0,10.0};
 for(int deg=0;deg<360;deg+=45){
  Point q=step(north,300,deg);
  Path leg(north,q);
  double b=fmod(leg.bearing+360,360);
  if(fabs(b-360)<1e-3)b=0;
  assert(fabs(leg.length-300)<.05 && fabs(b-deg)<.05);
 }
}
