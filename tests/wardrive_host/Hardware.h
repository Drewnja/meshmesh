#pragma once
#include <Arduino.h>
struct FakeGps {
 bool fix=false;double la=0,lo=0;
 struct Hdop {bool isValid() const{return false;}double hdop() const{return 1;}} hdop;
 struct Location {FakeGps* g;double lat() const{return g->la;}double lng() const{return g->lo;}uint32_t age() const{return 0;}} location{this};
};
struct FakeHardware {bool sdOk=true,fsOk=true;FakeGps gps;bool gpsFix(){return gps.fix;}};
extern FakeHardware hardware;
