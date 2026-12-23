#pragma once
#include <Arduino.h>
#include "Board.h"
#include "BoardPins.h"
#if defined(MM_BOARD_M9)
#include "M9ArrowRepeat.h"
#endif
#if defined(MM_HELTEC_V4)
#include <Adafruit_SSD1306.h>
#elif defined(MM_COMPACT) || defined(MM_BOARD_T5)
#include <Adafruit_GFX.h>
#else
#include <Adafruit_ST7789.h>
#endif
#if defined(MM_HIRES)
#include "HiresCanvas.h"
#endif
#include <U8g2_for_Adafruit_GFX.h>
#include <TinyGPSPlus.h>
#include <RTClib.h>

class Hardware {
 public:
#if defined(MM_HELTEC_V4)
  Adafruit_SSD1306 display;
#elif defined(MM_BOARD_T5)
  // No TFT: the canvas goes to the e-paper through paper::show (Paper.h).
#elif defined(MM_COMPACT)
  Adafruit_GFX* panel=nullptr; // the board's screen; nullptr when it has none or it did not answer
#else
  Adafruit_ST7789 display;
#endif
#if defined(MM_HIRES)
  HiresCanvas* canvas=nullptr; // 128x64 layout coordinates on the 240x135 TFT
#else
  GFXcanvas16* canvas=nullptr;
#endif
  U8G2_FOR_ADAFRUIT_GFX font;
  TinyGPSPlus gps;
  RTC_PCF8563 rtc;
  bool keyboardOk=false, rtcOk=false, rtcValid=false, sdOk=false, fsOk=false;
  bool compassOk=false, imuOk=false, compassSample=false, imuSample=false;
  float mag[3]={}, accel[3]={};
  uint16_t batteryMv=0;
#if defined(MM_BOARD_T5)
  // BQ27220 fuel gauge and BQ25896 charger (src/HardwareT5.cpp), updated once a second in tick; diagnostics in status.
  bool gaugeOk=false, chargerOk=false, touchOk=false, charging=false, usbPower=false;
  uint8_t batterySoc=0, vbusStat=0, chrgStat=0;
  int16_t batteryMa=0; // BQ27220 current: > 0 charging
#endif
#if defined(MM_NRF52)
  uint16_t batteryNow(); // a reading now (batteryMv: once a second in tick); also before begin()
#endif
  uint32_t gpsBytes=0, lastKey=0, keyCount=0, utc=0;
  uint8_t keyboardHw=0, keyboardFw=0;
#if !defined(MM_NRF52)
  uint8_t keyboardAt=0;
#endif
#if defined(MM_HELTEC_V4)
  Hardware():display(128,64,&Wire,pins::oledReset) {}
#elif defined(MM_COMPACT) || defined(MM_BOARD_T5)
  Hardware() {}
#else
  Hardware():display(&SPI,pins::lcdCs,pins::lcdDc,pins::lcdReset) {}
#endif
  bool clockTrusted=false,clockConflict=false;
  String clockSource="unset";
  void beginClock();
  bool setUtc(uint32_t epoch,const char* source,bool persist=false);
  String clockInfo();
  bool gpsFix();
#if !defined(MM_COMPACT) && !defined(MM_BOARD_TDECK)
  bool gpsHeld(){return gpsHeldUntil&&int32_t(millis()-gpsHeldUntil)<0&&gps.location.isValid()&&!clockConflict;}
  bool gpsResting()const{return gpsEnabled&&!gpsPowered;}
  bool gpsOn()const{return gpsPowered;}
  uint32_t gpsWakes=0,gpsStillRests=0,movedAt=0;
#else
  bool gpsHeld(){return false;}
  bool gpsResting()const{return false;}
  bool gpsOn()const{return gpsEnabled;}
#endif
  uint32_t clockSyncAt=0;uint32_t clockAge() const {return clockSyncAt?uint32_t(millis()-clockSyncAt):UINT32_MAX;}
  bool gpsTime(); // the receiver's date and time may set the clock
  unsigned gpsInView(String* systems=nullptr); // satellites in view (GSV); systems: "GP:9 GB:6"
  void begin();
  void tick();
  int readKey();
#if defined(MM_BOARD_M9)
  M9ArrowRepeat arrows;
  uint32_t keyEdges() const;
  uint32_t keyPulseUs() const;
  uint32_t keyPollIn(uint32_t now) const {
    const uint32_t elapsed=now-lastKeyPoll;
    return elapsed>=15?0:15-elapsed;
  }
#endif
#if defined(MM_TOUCH_UI)
  char readTouch(int& x,int& y);
#endif
  void brightness(uint8_t level);
#if defined(MM_BOARD_M9) && !defined(MM_UI_PREVIEW)
  bool prepareDisplay();
#endif
  void setGps(bool enabled);
  void beep();
  void ping(uint16_t hz,uint16_t ms);
  void flush();
#if !defined(MM_COMPACT) && !defined(MM_BOARD_T5)
  // A window of the ST7789 written row by row (UiMotion.inc sends composed and changed rows): x, y, w, h, then h rows
  // of w pixels. The SPI transaction stays open until panelEnd, as in flush.
  void panelBegin(int x,int y,int w,int h);
  void panelRow(const uint16_t* px,int w);
  void panelEnd();
#endif
#if defined(MM_M9_PANEL_LAB)
  void panelTe(uint8_t divisor);
  void panelRefresh(uint8_t code);
  uint8_t panelTeMode() const;
  uint32_t panelTeEdges() const;
  uint32_t panelTePeriod() const;
  bool panelTeReady() const;
  bool panelVectorReady() const;
  bool panelDma(bool enable);
  bool panelClock(uint32_t hz);
  bool panelDmaOn() const;
  uint32_t panelHz() const;
  uint32_t panelDmaChunks() const;
  int panelDmaError() const;
#endif
  // Power off (Power.cpp): the screen, GPS and peripheral supplies off; the levels are held through
  // deep sleep (ESP32) or System OFF (nRF52). started: begin() ran; false on a wake that goes back to
  // sleep, when only the pin levels are set again. A board with a PMU (T-Beam) is switched off by it here.
  void powerDown(bool started);
  int wakePin() const; // the button that turns it on again, pressed = LOW; -1: only RESET or the power switch
  void text(int x,int y,const String& value,uint16_t color=0xffff);
  void line(int y,const String& value,uint16_t color=0xffff);
 private:
#if defined(MM_BOARD_M9)
  uint32_t lastKeyPoll=0;
#endif
  uint32_t lastSample=0, lastProbe=0, lastGpsBaud=0;
  bool gpsEnabled=false;
#if !defined(MM_COMPACT) && !defined(MM_BOARD_TDECK)
  bool gpsPowered=false,movedSinceRest=true,stillCounted=false,accelPrimed=false;
  uint32_t gpsWokeAt=0,gpsFixAt=0,gpsRestAt=0,gpsHeldUntil=0,gpsRest=300000;
  void gpsPower(bool on);void gpsSave();
#endif
  void probeKeyboard();
  bool read(TwoWire& bus,uint8_t addr,uint8_t reg,uint8_t* bytes,uint8_t size,bool stop=false);
  bool write(uint8_t addr,uint8_t reg,uint8_t value);
};
extern Hardware hardware;
// Charge of a Li-ion cell from its voltage, rounded: the same curve as batteryPercent() of web/index.html,
// so the screen, the page and the app agree.
inline unsigned batteryPercent(uint16_t v){
  static const uint16_t mv[]={3300,3500,3600,3700,3800,3900,4000,4100,4200};static const uint8_t pc[]={0,5,15,35,55,70,82,93,100};
  if(v<=mv[0])return 0;for(int i=1;i<9;i++)if(v<=mv[i]){unsigned span=mv[i]-mv[i-1];return pc[i-1]+(2u*(pc[i]-pc[i-1])*(v-mv[i-1])+span)/(2*span);}return 100;}
