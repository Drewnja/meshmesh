#pragma once
#include <Arduino.h>
#include "Board.h"

class Navigation {
 public:
  bool calibrating=false, calibrated=false, headingValid=false;
  float heading=0;
  uint32_t samples=0;
  void begin();
  void tick();
  void start();
  bool finish();
  String info();

#if defined(MM_BOARD_M9)
  enum Quality : uint8_t {Waiting, Tilted, Disturbed, Good};
  static constexpr unsigned sectors=12;
  Quality quality=Waiting;
  uint16_t coverage=0;
  bool foreground=false;

  bool ready() const {return calibrating && coverage==(1u<<sectors)-1;}
  unsigned progress() const {
    unsigned covered=0;
    for(uint16_t bits=coverage;bits;bits>>=1) covered+=bits&1;
    return covered*100/sectors;
  }
  void cancel() {calibrating=false;coverage=0;}
  void suspend() {invalidate(Waiting);}
  // Hardware calls this only on a fresh conversion, or passes nullptr on an invalid reading.
  void sample(uint32_t now,const float* mag,const float* accel,bool fast);

 private:
  struct Point {float x,y;};
  struct Calibration {uint32_t version;Point center,radius;};
  static constexpr unsigned capacity=128;
  Calibration active{},candidate{};
  Point points[capacity],recent[3]{},filtered{};
  unsigned pointCount=0,recentCount=0,recentNext=0;
  float spacing=.012f;
  bool collectionChanged=false;
  uint32_t startedAt=0, assessedAt=0, sampledAt=0, filteredAt=0, freshFor=0;

  void invalidate(Quality reason);
  void collect(Point point);
  void assess();
  uint16_t coveredSectors(const Calibration& geometry,unsigned& outliers) const;
  uint16_t estimateArc() const;
#endif
};
extern Navigation navigation;
