#pragma once
#include <Adafruit_GFX.h>
struct FakeHardware {
  GFXcanvas16* canvas=nullptr;
  bool sdOk=true;
  bool gpsFix(){return false;}
  struct {struct {double lat(){return 0;} double lng(){return 0;}} location;} gps;
};
inline FakeHardware hardware;
