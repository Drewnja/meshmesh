// LilyGO T5 E-Paper S3 Pro H752-01 with the M9 interface (Ui.cpp), as on the T-Deck: the screen is drawn
// into a 320x240 RGB565 canvas in PSRAM; flush() hands it to the e-paper driver through paper::show.
// Stage 2 (docs/t5-plan.md): the radio supply and the seams only. Touch, RTC, GPS, SD, battery and the
// frontlight are stubs that report the modules absent (Board.h MM_ABSENT); later stages fill them in.
#if defined(MM_BOARD_T5)
#include "Version.h"
#include "Hardware.h"
#include "Config.h"
#include "Storage.h"
#include "Paper.h"
#include "T5Screen.h"
#include "T5Touch.h"
#include "Pca9535.h"
#include <Wire.h>
#include <driver/rtc_io.h>
Hardware hardware;
bool Hardware::read(TwoWire& bus,uint8_t addr,uint8_t reg,uint8_t* bytes,uint8_t size,bool stop) {
  bus.beginTransmission(addr);bus.write(reg);if(bus.endTransmission(stop)) return false;
  if(bus.requestFrom(int(addr),int(size))!=size) return false;
  for(unsigned i=0;i<size;i++) bytes[i]=bus.read();return true;
}
bool Hardware::write(uint8_t addr,uint8_t reg,uint8_t value) {
  Wire.beginTransmission(addr);Wire.write(reg);Wire.write(value);return Wire.endTransmission()==0;
}
void Hardware::brightness(uint8_t) {} // TODO stage 5: frontlight PWM on pins::backlight
void Hardware::setGps(bool enabled) {gpsEnabled=enabled;} // TODO stage 5: L76K on pins::gpsRx/gpsTx (the rail is shared with LoRa)
void Hardware::begin() {
  gpio_deep_sleep_hold_dis();
  // The chip selects idle high before anything shares the SPI bus.
  for(int pin:{pins::radioCs,pins::sdCs}){gpio_hold_dis(gpio_num_t(pin));pinMode(pin,OUTPUT);digitalWrite(pin,HIGH);}
  Wire.begin(pins::sda,pins::scl,400000);Wire.setTimeOut(20);
  // LoRa and GPS share one 3.3 V rail behind PCA9535 IO0_0: it must be up before the radio starts.
  bool rail=pca::begin();
  if(rail)delay(20);else Serial.println("T5: PCA9535 did not answer; the radio stays unpowered");
  pinMode(pins::spiMiso,INPUT_PULLUP);
  SPI.begin(pins::spiClock,pins::spiMiso,pins::spiMosi);
  canvas=new GFXcanvas16(320,240); // in PSRAM
  if(!canvas || !canvas->getBuffer()) {Serial.println("FATAL framebuffer allocation");while(true) delay(1000);}
  font.begin(*canvas);font.setFont(u8g2_font_6x13_t_cyrillic);font.setFontMode(1);
  canvas->fillScreen(0x0862);text(14,38,MESHMM_FIRMWARE,0x07ff);text(14,65,"Starting T5...");
  paper::begin();flush();
  fsOk=mountStorage();
  Serial.printf("HW T5 pca=%d panel=%d fs=%d psram=%u\n",rail,paper::ready(),fsOk,ESP.getPsramSize());
}
void Hardware::tick() {
  // TODO stage 5: GPS bytes, battery (BQ27220), RTC (PCF8563), frontlight timeout.
}
// TODO stage 5: the BOOT button as a key (it is also the download-mode strap, so a short press only).
int Hardware::readKey() {return 0;}
// GT911 (T5Touch.h, stage 5): the gestures of the T-Deck in 960x540 panel coordinates; uiTouch routes them (T5Screen.h).
char Hardware::readTouch(int& x,int& y) {return t5touch::read(x,y);}
// Off: the radio/GPS rail is released with the other pins; BOOT (GPIO0) wakes.
void Hardware::powerDown(bool) {pca::set(pins::pcaLoraEn,false);}
int Hardware::wakePin() const {return pins::button;}
void Hardware::beep() {}
void Hardware::ping(uint16_t,uint16_t) {}
// The canvas composed into the 960x540 gray frame (T5Screen.h: x2 interface, key strip, keyboard) for the panel task.
void Hardware::flush() {if(const uint8_t* f=t5screen::compose(canvas->getBuffer()))paper::show(f,t5screen::Width,t5screen::Height);}
void Hardware::text(int x,int y,const String& value,uint16_t color) {font.setForegroundColor(color);font.setCursor(x,y);font.print(value);}
void Hardware::line(int y,const String& value,uint16_t color) {text(12,y,value,color);}
#endif // MM_BOARD_T5
