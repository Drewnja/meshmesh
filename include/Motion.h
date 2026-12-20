#pragma once
// Interface motion (M9 / T-Deck colour screens): easing curves, time-based tweens and RGB565 blending.
// Header-only and free of Arduino types, so the host preview (tools/ui_preview) uses the same code.
// Animations run on millis(), not on frames: a slow frame skips ahead instead of stretching the motion.
#include <stdint.h>
#include <math.h>

namespace motion {

// cubic-bezier(x1,y1,x2,y2) as in CSS: x is time, y is progress; x(t) is solved by Newton steps with a
// bisection fallback (the curves below are monotonic in x).
struct Bezier {
  float x1,y1,x2,y2;
  static float at(float a,float b,float t){float u=1-t;return 3*u*u*t*a+3*u*t*t*b+t*t*t;}
  static float slope(float a,float b,float t){float u=1-t;return 3*u*u*a+6*u*t*(b-a)+3*t*t*(1-b);}
  float operator()(float x) const {
    if(x<=0)return 0;if(x>=1)return 1;
    float t=x;
    for(int i=0;i<6;i++){float e=at(x1,x2,t)-x,d=slope(x1,x2,t);if(fabsf(e)<1e-4f)return at(y1,y2,t);if(fabsf(d)<1e-5f)break;t-=e/d;}
    float lo=0,hi=1;t=x;
    for(int i=0;i<24;i++){float v=at(x1,x2,t);if(fabsf(v-x)<1e-4f)break;if(v<x)lo=t;else hi=t;t=(lo+hi)/2;}
    return at(y1,y2,t);
  }
};
// The iOS / CSS family: "ease" is the UIKit default, the others are the standard in, out and in-out.
constexpr Bezier Ease{.25f,.1f,.25f,1},EaseIn{.42f,0,1,1},EaseOut{0,0,.58f,1},EaseInOut{.42f,0,.58f,1};
// Navigation: a quick start that settles softly, close to the UIKit push spring without its tail.
constexpr Bezier Navigate{.32f,.72f,0,1};
// Damped spring from 0 to 1 (UIKit "dampingRatio"/"response" style): ratio < 1 overshoots slightly.
// t in seconds; v0 the starting velocity in distances per second (a retargeted motion keeps its momentum);
// settles at about 4/(ratio*omega).
inline float spring(float t,float ratio=.78f,float response=.32f,float v0=0){
  if(t<=0)return 0;
  float w=2*float(M_PI)/response,a=ratio*w,wd=w*sqrtf(1-ratio*ratio);
  return 1-expf(-a*t)*(cosf(wd*t)+(a-v0)/wd*sinf(wd*t));
}

// A tween over [start, start+ms) in millis().
struct Tween {
  uint32_t start=0;uint16_t ms=0;
  void begin(uint32_t now,uint16_t length){start=now;ms=length;}
  float raw(uint32_t now) const {if(!ms)return 1;uint32_t d=now-start;return d>=ms?1.f:float(d)/ms;}
  bool done(uint32_t now) const {return raw(now)>=1;}
};

inline int lerp(int a,int b,float e){return a+int(lroundf((b-a)*e));}

// RGB565 blending, 0..32: a=0 keeps "from", a=32 gives "to". Green gets the extra bit through the 0x07E0F81F spread.
inline uint16_t blend(uint16_t from,uint16_t to,uint32_t a){
  uint32_t f=(from|uint32_t(from)<<16)&0x07E0F81F,t=(to|uint32_t(to)<<16)&0x07E0F81F;
  uint32_t r=(f+(((t-f)*a)>>5))&0x07E0F81F;return uint16_t(r|r>>16);
}
inline uint16_t half(uint16_t c){return (c>>1)&0x7bef;} // the dimmed page under a dialog (drawEditing)
inline uint32_t alpha(float e){return e<=0?0:e>=1?32:uint32_t(lroundf(e*32));}

} // namespace motion
