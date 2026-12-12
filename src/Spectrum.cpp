// Port of BasOnTech/meshcore-murmur-firmware 88ed33fb37ce52582bdbb8fc56e45993acc6979e (MIT).
#include "Spectrum.h"
#if !defined(MM_NRF52)
#include "App.h"
#include "Config.h"
#include "MeshRadio.h"
#include "Hardware.h"
#include <algorithm>
#include <string.h>
namespace spectrum {
namespace {
struct Span {
  float start, step, bw;
  int points;
};
Preset current = Mesh;
bool wanted = false, pausedFlag = false, held = false, commandOpen = false;
const char* why = nullptr;
int8_t cur[Cols], pk[Cols], colMax[Cols];
int8_t* fall = nullptr; // Rows × Cols, in PSRAM
int fallHead = 0, fallCount = 0, point = 0;
float calFrom = -1000;
uint32_t sweepStart = 0, lastSweepMs = 0;
unsigned sweepCount = 0;
bool freshFlag = false;
// Mesh: the EU 863-870 MHz band when the mesh is in it (else 7 MHz around the mesh frequency), 25 kHz steps
// measured 62.5 kHz wide. Full: everything the LR1110 tunes below 1 GHz, 1 MHz steps measured 500 kHz wide.
Span span() {
  if(current == Full) return {150.0f, 1.0f, 500.0f, 811};
  float f = config.frequency;
  return {f >= 863.0f && f <= 870.0f ? 863.0f : f - 3.5f, 0.025f, 62.5f, 281};
}
int colOf(int i, int n) { return i * Cols / n; }
void reset() {
  memset(cur, -128, sizeof cur);
  memset(pk, -128, sizeof pk);
  memset(colMax, -128, sizeof colMax);
  point = fallHead = fallCount = 0;
  calFrom = -1000;
  sweepStart = millis();
  sweepCount = 0;
  lastSweepMs = 0;
}
void finishSweep() {
  memcpy(cur, colMax, Cols);
  for(int c = 0; c < Cols; c++) pk[c] = max(pk[c], cur[c]);
  if(fall) {
    fallHead = (fallHead + Rows - 1) % Rows;
    memcpy(fall + fallHead * Cols, cur, Cols);
    if(fallCount < Rows) fallCount++;
  }
  memset(colMax, -128, sizeof colMax);
  sweepCount++;
  freshFlag = true;
  lastSweepMs = millis() - sweepStart;
  sweepStart = millis();
}
#if !defined(MM_UI_PREVIEW)
// Standby with the TCXO running (StbyConfig 1; RadioLib 7.8.1 defines RADIOLIB_LR11X0_STANDBY_XOSC as 0, the RC
// mode): from RC standby every receive start waits ~5.7 ms for the TCXO, from this one ~0.7 ms (measured on the M9).
constexpr uint8_t StandbyXosc = 0x01;
void configure() {
  meshRadio.radio.standby(StandbyXosc);
  meshRadio.radio.setBandwidth(span().bw);
  calFrom = -1000;
  point = 0;
  memset(colMax, -128, sizeof colMax);
  sweepStart = millis();
}
bool take() {
  why = meshRadio.hold();
  if(why) return false;
  held = true;
  configure();
  return true;
}
void giveBack() {
  if(!held) return;
  held = false;
  meshRadio.release();
}
// One point: tune, receive, let the RSSI settle, keep the strongest of three readings. Measured on the M9: the
// first reading is ready about 1 ms after the receiver starts; before that the LR1110 answers -127.5.
void step(const Span& sp) {
  auto& r = meshRadio.radio;
  float f = sp.start + point * sp.step;
  r.standby(StandbyXosc);
  // Image rejection is calibrated for a 20 MHz window (Full) or the whole span (Mesh) before stepping into it.
  bool full = current == Full;
  if(full ? f < calFrom || f >= calFrom + 20 : calFrom < 0) {
    calFrom = full ? f : sp.start;
    #if !defined(MM_RADIO_SX1262) && !defined(MM_RADIO_SX1276)
    r.calibrateImageRejection(calFrom, calFrom + (full ? 20.0f : sp.points * sp.step));
#endif
  }
  #if defined(MM_RADIO_SX1262) || defined(MM_RADIO_SX1276)
  r.setFrequency(f);
#else
  r.setFrequency(f, true);
#endif
  r.startReceive();
  delayMicroseconds(1000);
  float best = -128;
  for(int k = 0; k < 3; k++) {
    if(k) delayMicroseconds(200);
    #if defined(MM_RADIO_SX1262) || defined(MM_RADIO_SX1276)
    float v = r.getRSSI(false);
#else
    float v = r.getRSSI(false, true);
#endif
    if(v < -0.5f && v > -127.0f) best = max(best, v);
  }
  int c = colOf(point, sp.points);
  colMax[c] = max<int>(colMax[c], constrain(int(lroundf(best)), -128, -1));
}
#endif
}
void open(bool command) {
  commandOpen = command;
  wanted = true;
  pausedFlag = false;
#if defined(MM_UI_PREVIEW)
  if(!fall) fall = (int8_t*)malloc(Rows * Cols);
#else
  if(!fall) fall = (int8_t*)ps_malloc(Rows * Cols);
#endif
  reset();
#if defined(MM_UI_PREVIEW)
  // The preview (site screenshots): made-up signals where such signals are found in the Netherlands.
  // Mesh: our channel's packets (one in the latest sweep), LoRaWAN on 868.1/868.3/868.5 MHz, an RFID reader.
  // Full: DAB, 433 MHz remotes, DVB-T, LTE 800 and 900 MHz downlinks, the 868 MHz band.
  Span sp = span();
  uint32_t seed = 11;
  auto rnd = [&](int n) { return int((seed = seed * 1103515245u + 12345u) >> 16) % n; };
  auto col = [&](float mhz) { return colOf(int(lroundf((mhz - sp.start) / sp.step)), sp.points); };
  auto put = [&](int c, int v) {
    if(c >= 0 && c < Cols) colMax[c] = max<int>(colMax[c], v);
  };
  auto hump = [&](float mhz, float widthMHz, int v) { // a flat-topped signal with sloping sides
    int a = col(mhz - widthMHz / 2), b = col(mhz + widthMHz / 2);
    for(int c = a - 2; c <= b + 2; c++) put(c, c < a || c > b ? v - 10 * min(abs(c - a), abs(c - b)) : v - rnd(3));
  };
  for(int row = 0; row < Rows; row++) {
    bool newest = row == Rows - 1;
    for(int c = 0; c < Cols; c++) colMax[c] = -113 + rnd(5) + (c % 37 == 0);
    if(current == Mesh) {
      if(newest || row % 7 == 3 || row % 11 == 0) hump(config.frequency, config.bandwidth / 1000.0f, newest ? -74 : -70 - rnd(14));
      for(float f : {868.1f, 868.3f, 868.5f})
        if(!rnd(9)) hump(f, 0.125f, -96 + rnd(12));
      if(row % 5 < 2) hump(866.3f, 0.0f, -101 + rnd(4));
    } else {
      for(float f : {206.352f, 218.64f, 225.648f}) hump(f, 1.5f, -98 + rnd(3));
      if(!rnd(6)) hump(433.92f, 0.0f, -84 + rnd(8));
      for(float f : {490.0f, 618.0f, 650.0f, 682.0f}) hump(f, 8.0f, -97 + rnd(3));
      hump(806.0f, 10.0f, -88 + rnd(3));
      if(!rnd(4)) hump(868.0f, 0.0f, -82 + rnd(10));
      for(float f : {935.8f, 942.5f, 947.6f, 953.0f}) hump(f, 2.0f, -80 + rnd(5));
    }
    finishSweep();
  }
  lastSweepMs = current == Full ? 2700 : 820; // as measured on the M9
#endif
}
void close() {
  wanted = false;
#if !defined(MM_UI_PREVIEW)
  giveBack();
#endif
}
void tick() {
#if !defined(MM_UI_PREVIEW)
  if(held && !meshRadio.held)held=false;
  if(!wanted || pausedFlag || uiScreenOff() || config.role != RoleNormal || (!commandOpen && !uiSpectrumShown())) {
    giveBack(); // paused, locked, the screen off: the mesh gets its radio back
    return;
  }
  if(!held && !take()) return; // retried every pass: a waiting send goes first
  Span sp = span();
  uint32_t t0 = micros();
  while(micros() - t0 < 5000) { // a slice, so keys, USB and the screen keep up
    step(sp);
    if(++point >= sp.points) {
      finishSweep();
      point = 0;
    }
  }
#endif
}
void setPreset(Preset p) {
  if(p == current) return;
  current = p;
  reset();
#if defined(MM_UI_PREVIEW)
  if(wanted) open();
#else
  if(held) configure();
#endif
}
Preset preset() { return current; }
void togglePause() { pausedFlag = !pausedFlag; }
bool paused() { return pausedFlag; }
#if defined(MM_UI_PREVIEW)
bool sweeping() { return wanted && !pausedFlag; } // the preview shows the page as it looks while sweeping
#else
bool sweeping() { return held; }
#endif
const char* blocked() { return held || pausedFlag ? nullptr : why; }
void clearPeak() { memcpy(pk, cur, sizeof pk); }
float startMHz() { return span().start; }
float stopMHz() {
  Span s = span();
  return s.start + (s.points - 1) * s.step;
}
float stepMHz() { return span().step; }
float measureKHz() { return span().bw; }
int8_t level(int col) { return col >= 0 && col < Cols ? cur[col] : -128; }
int8_t peak(int col) { return col >= 0 && col < Cols ? pk[col] : -128; }
int8_t floorDbm() {
  int8_t v[Cols];
  memcpy(v, cur, Cols);
  std::nth_element(v, v + Cols / 2, v + Cols);
  return v[Cols / 2];
}
const int8_t* waterfall(int row) { return fall && row >= 0 && row < fallCount ? fall + ((fallHead + row) % Rows) * Cols : nullptr; }
unsigned sweeps() { return sweepCount; }
uint32_t sweepMs() { return lastSweepMs; }
bool fresh() {
  bool f = freshFlag;
  freshFlag = false;
  return f;
}
String json() {
  int best = 0, top = 0;
  for(int c = 0; c < Cols; c++) {
    if(cur[c] > cur[best]) best = c;
    if(pk[c] > pk[top]) top = c;
  }
  auto mhz = [](int c) { return startMHz() + (stopMHz() - startMHz()) * c / (Cols - 1); };
  String r = "{\"open\":" + String(wanted ? "true" : "false") + ",\"sweeping\":" + String(held ? "true" : "false") + ",\"paused\":" + String(pausedFlag ? "true" : "false");
  r += ",\"preset\":\"" + String(current == Full ? "full" : "mesh") + "\",\"start\":" + String(startMHz(), 3) + ",\"stop\":" + String(stopMHz(), 3);
  r += ",\"sweeps\":" + String(sweepCount) + ",\"sweep_ms\":" + String(lastSweepMs) + ",\"floor\":" + String(floorDbm());
  r += ",\"max\":{\"mhz\":" + String(mhz(best), 3) + ",\"dbm\":" + String(cur[best]) + "},\"peak\":{\"mhz\":" + String(mhz(top), 3) + ",\"dbm\":" + String(pk[top]) + "}";
  if(why && !held) r += ",\"blocked\":\"" + String(why) + "\"";
  return r + "}";
}
}
#endif
