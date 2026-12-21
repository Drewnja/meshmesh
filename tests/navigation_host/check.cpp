#include "Hardware.h"
#include "Navigation.h"
#include <Preferences.h>
#include <cassert>
#include <cmath>
#include <cstdio>

Hardware hardware;
static uint32_t now=1000;
uint32_t millis(){return now;}

namespace {
const float flat[]={0,0,1};
const float tilted[]={.5f,0,.866f};
const float moving[]={0,0,1.3f};
constexpr float centerX=.42f, centerY=-.16f, radiusX=.31f, radiusY=.22f;

void read(Navigation& nav,const float* field,const float* gravity=flat,bool fast=true){
  now+=fast?25:1000;
  nav.sample(now,field,gravity,fast);
  nav.tick();
}

void angle(Navigation& nav,float bearing,const float* gravity=flat){
  float rad=bearing*(M_PI/180);
  float field[]={centerX+radiusX*cosf(rad),centerY+radiusY*sinf(rad),.22f};
  read(nav,field,gravity);
}

void settle(Navigation& nav,float bearing){
  for(int i=0;i<20;++i)angle(nav,bearing);
  assert(nav.headingValid);
}

float delta(float a,float b){return fabsf(remainderf(a-b,360.0f));}
}

int main(){
  Navigation nav;
  nav.start();
  assert(!nav.calibrating);
  hardware.compassOk=hardware.imuOk=true;
  nav.begin();

  Preferences prefs;
  prefs.begin("meshmesh-nav");
  const float lo[]={centerX-radiusX,centerY-radiusY,-.4f}, hi[]={centerX+radiusX,centerY+radiusY,.4f};
  prefs.putBytes("min",lo,sizeof(lo));
  prefs.putBytes("max",hi,sizeof(hi));
  prefs.putBool("cal",true);
  nav.begin();
  assert(nav.calibrated);
  settle(nav,90);
  assert(delta(nav.heading,90)<.5f);

  nav.start();
  for(int i=0;i<100;++i)angle(nav,30);
  assert(nav.samples==1 && nav.progress()==0 && !nav.finish() && nav.calibrated);
  for(int i=0;i<=90;++i)angle(nav,i*2.0f);
  assert(nav.progress()>=25 && nav.progress()<100);
  for(int i=91;i<=130;++i)angle(nav,i*2.0f);
  assert(!nav.ready() && !nav.finish());
  nav.cancel();
  settle(nav,180);
  assert(delta(nav.heading,180)<.5f);

  nav.start();
  for(int i=0;i<150;++i)angle(nav,i*3.0f,tilted);
  assert(nav.samples==0 && nav.quality==Navigation::Tilted);
  angle(nav,20,moving);
  assert(nav.samples==0 && nav.quality==Navigation::Tilted);
  const float invalid[]={NAN,0,0}, saturated[]={30,0,0};
  read(nav,invalid);
  assert(nav.quality==Navigation::Disturbed);
  read(nav,saturated);
  assert(nav.samples==0 && !nav.finish());
  angle(nav,20,nullptr);
  assert(nav.quality==Navigation::Waiting);
  for(int i=0;i<150;++i){
    if(i==32||i==105){const float spike[]={5,4,0};read(nav,spike);}
    angle(nav,5+i*3.0f);
  }
  assert(nav.ready() && nav.progress()==100 && nav.finish());
  assert(prefs.getBytesLength("circle")>0 && nav.calibrated && !nav.calibrating);

  Navigation restarted;
  restarted.begin();
  assert(restarted.calibrated);
  for(unsigned bearing:{0,45,90,135,180,225,270,315}){
    settle(restarted,bearing);
    assert(delta(restarted.heading,bearing)<5.0f);
  }
  settle(restarted,350);
  float old=restarted.heading;
  for(int i=0;i<30;++i){
    angle(restarted,12);
    assert(delta(restarted.heading,old)<12.0f);
    old=restarted.heading;
  }
  assert(delta(restarted.heading,12)<3.0f);
  now+=181;
  restarted.tick();
  assert(!restarted.headingValid && restarted.quality==Navigation::Waiting);
  settle(restarted,120);
  read(restarted,nullptr);
  assert(!restarted.headingValid);
  settle(restarted,120);
  angle(restarted,120,tilted);
  assert(!restarted.headingValid);

  restarted.start();
  now+=120000;
  restarted.tick();
  assert(!restarted.calibrating && !restarted.finish() && restarted.calibrated);
  now=UINT32_MAX-55;
  settle(restarted,0);
  assert(delta(restarted.heading,0)<5.0f);

  prefs.putUInt("circle",123);
  Navigation corrupt;
  corrupt.begin();
  assert(!corrupt.calibrated);
  prefs.end();
  puts("navigation host PASS");
}
