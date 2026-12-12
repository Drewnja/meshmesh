// LilyGO T5 E-Paper S3 Pro H752-01 with the M9 interface (Ui.cpp), as on the T-Deck: the screen is drawn
// into a 320x240 RGB565 canvas in PSRAM; flush() hands it to the e-paper driver through paper::show.
// Stage 2 (docs/t5-plan.md): the radio supply and the seams. Stage 5: GT911 (T5Touch.cpp), BQ27220/BQ25896,
// PCF8563, GPS on UART1, SD, frontlight, buttons and power-down. Compile-verified only (docs/t5-hardware.md,
// "Что проверить на плате"). All I2C goes through i2c::Guard (I2cLock.h), shared with Pca9535.cpp.
#if defined(MM_BOARD_T5)
#include "Version.h"
#include "Hardware.h"
#include "Config.h"
#include "App.h"
#include "Wardrive.h"
#include <time.h>
#include "Storage.h"
#include "Paper.h"
#include "T5Screen.h"
#include "T5Touch.h"
#include "QemuScreen.h"
#include "Pca9535.h"
#include "I2cLock.h"
#include <Wire.h>
#include <SD.h>
#include <driver/rtc_io.h>
Hardware hardware;
namespace {
// ---- Frontlight: GPIO11 -> EN of the PT4103B23F, PWM up to ~1 kHz (0 % off, 100 % full current) -----------------------
constexpr int kLightChannel=6,kLightHz=1000,kLightBits=8;
bool lightAttached=false;
// ---- GPS on UART1: RX 44 / TX 43. L76K 9600 (default), MIA-M10Q 38400 -------------------------------------------------
constexpr uint32_t kGpsRates[2]={9600,38400};
uint8_t gpsRateIndex=0;bool gpsLocked=false;uint32_t gpsOpenedAt=0,gpsChecked=0;
void gpsOpen(TinyGPSPlus& gps,uint32_t rate){
  Serial1.end();Serial1.setRxBufferSize(1024);Serial1.begin(rate,SERIAL_8N1,pins::gpsRx,pins::gpsTx);
  gpsOpenedAt=millis();gpsChecked=gps.passedChecksum();
}
// u-blox UBX frame with its Fletcher checksum.
void ubx(uint8_t cls,uint8_t id,const uint8_t* payload,uint8_t size){
  uint8_t a=0,b=0,head[4]={cls,id,size,0};
  Serial1.write(0xb5);Serial1.write(0x62);
  for(uint8_t v:head){Serial1.write(v);a+=v;b+=a;}
  for(uint8_t i=0;i<size;i++){Serial1.write(payload[i]);a+=payload[i];b+=a;}
  Serial1.write(a);Serial1.write(b);
}
// The LoRa+GPS rail is one switch (PCA9535 IO0_0), so GPS "off" is the receiver's own low-power state:
// L76K: PMTK161 standby (any byte on RX wakes it); u-blox M10 (38400 baud): UBX-CFG-RST controlled GNSS stop (0x08),
// start again with 0x09. Neither is verified on the board; if the module ignores it, it just keeps running.
void gpsStandby(bool sleep){
  bool u=kGpsRates[gpsRateIndex]==38400;
  if(!sleep){Serial1.print("$PMTK000*32\r\n");if(u){const uint8_t on[4]={0,0,9,0};ubx(0x06,0x04,on,4);}Serial1.flush();return;}
  if(u){const uint8_t off[4]={0,0,8,0};ubx(0x06,0x04,off,4);}
  else Serial1.print("$PMTK161,0*28\r\n");
  Serial1.flush();
}
// ---- Fuel gauge BQ27220 (0x55) and charger BQ25896 (0x6B), read only ---------------------------------------------------
// The gauge's standard commands are 16-bit little-endian: 0x08 voltage (mV), 0x0C current (signed mA), 0x2C state of
// charge (%). The charger is not written to: its defaults enable charging, and its I2C watchdog (40 s) then returns
// any register to those defaults, which are safe; the status register 0x0B needs no ADC conversion. The input current
// limit and the charge current stay as the board and USB detection set them.
constexpr uint8_t kGauge=0x55,kCharger=0x6b;
bool gaugeWord(uint8_t cmd,uint16_t& v){
  i2c::Guard g;
  Wire.beginTransmission(kGauge);Wire.write(cmd);if(Wire.endTransmission())return false;
  if(Wire.requestFrom(int(kGauge),2)!=2)return false;
  uint8_t lo=Wire.read(),hi=Wire.read();v=lo|hi<<8;return true;
}
bool chargerByte(uint8_t reg,uint8_t& v){
  i2c::Guard g;
  Wire.beginTransmission(kCharger);Wire.write(reg);if(Wire.endTransmission())return false;
  if(Wire.requestFrom(int(kCharger),1)!=1)return false;v=Wire.read();return true;
}
// ---- Buttons ---------------------------------------------------------------------------------------------------------
// BOOT (GPIO0): short = BACK, hold 1 s = HOME. Side key (PCA9535 IO1_2): short = MIC (lock the screen), hold 0.8 s =
// hold OK (unlocks the lock screen, as the touch hold). A short press reports on release, a hold once at its time.
struct Button{
  bool held=false,longSent=false;uint32_t down=0;
  int update(bool pressed,int shortKey,int longKey,uint32_t longMs){
    int key=0;
    if(pressed&&!held){held=true;longSent=false;down=millis();}
    else if(pressed&&!longSent&&millis()-down>=longMs){longSent=true;key=longKey;}
    else if(!pressed&&held){held=false;if(!longSent&&millis()-down>30)key=shortKey;}
    return key;
  }
};
constexpr int kKeyBack=0x86,kKeyHome=0x82,kKeyMic=0x88,kKeyHold=0xa3; // Ui.cpp: enum Key
bool sideDown=false;
}
bool Hardware::read(TwoWire& bus,uint8_t addr,uint8_t reg,uint8_t* bytes,uint8_t size,bool stop) {
  i2c::Guard g;
  bus.beginTransmission(addr);bus.write(reg);if(bus.endTransmission(stop)) return false;
  if(bus.requestFrom(int(addr),int(size))!=size) return false;
  for(unsigned i=0;i<size;i++) bytes[i]=bus.read();return true;
}
bool Hardware::write(uint8_t addr,uint8_t reg,uint8_t value) {
  i2c::Guard g;
  Wire.beginTransmission(addr);Wire.write(reg);Wire.write(value);return Wire.endTransmission()==0;
}
// Linear duty as on the M9 (0 off, 255 full); the light is off with the screen (the dimming of Ui.cpp calls brightness(0)).
void Hardware::brightness(uint8_t level) {
  if(!lightAttached)return;
  ledcWrite(kLightChannel,level);
}
void Hardware::gpsPower(bool enabled) {
#if defined(MM_QEMU)
  gpsPowered=false;return; // UART1 belongs to the screen, never GPS in QEMU.
#endif
  bool was=gpsPowered;gpsPowered=enabled;
  if(enabled){
    gpsOpen(gps,kGpsRates[gpsRateIndex]);
    if(!was)gpsStandby(false); // wake from standby; a running receiver ignores the packet
    lastGpsBaud=millis();
  }
  else{
    if(!Serial1)gpsOpen(gps,kGpsRates[gpsRateIndex]); // the port may be closed at boot: it is needed to send the command
    gpsStandby(true);Serial1.end();
  }
  if(enabled){gpsWokeAt=millis();gpsFixAt=0;gpsWakes++;}
  else{gpsRestAt=millis();movedSinceRest=stillCounted=false;}
}
#include "GpsRest.inc"
void Hardware::begin() {
#if defined(MM_QEMU)
  // QEMU has OPI PSRAM but no T5 I2C/SPI/LCD_CAM devices. Keep the real UI canvas and storage.
  canvas=new GFXcanvas16(320,240);
  if(!canvas||!canvas->getBuffer()){Serial.println("FATAL framebuffer allocation");while(true)delay(1000);}
  font.begin(*canvas);font.setFont(u8g2_font_6x13_t_cyrillic);font.setFontMode(1);
  fsOk=mountStorage();
  qemuscreen::begin();paper::begin();touchOk=t5touch::begin();
  Serial.printf("QEMU T5: psram=%u fs=%d; UART1 panel/touch; I2C/SPI/GPS skipped\n",ESP.getPsramSize(),fsOk);
  return;
#endif
  gpio_deep_sleep_hold_dis();
  // Both chip selects idle high before anything shares the SPI bus (SX1262 46, SD 12).
  for(int pin:{pins::radioCs,pins::sdCs}){gpio_hold_dis(gpio_num_t(pin));pinMode(pin,OUTPUT);digitalWrite(pin,HIGH);}
  gpio_hold_dis(gpio_num_t(pins::backlight));pinMode(pins::backlight,OUTPUT);digitalWrite(pins::backlight,LOW);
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
  ledcSetup(kLightChannel,kLightHz,kLightBits);ledcAttachPin(pins::backlight,kLightChannel);lightAttached=true;brightness(config.brightness);
  fsOk=mountStorage();
  // SD on the shared SPI bus, as the T-Deck: both selects are high already, 4 MHz, the radio uses its own transactions.
  sdOk=SD.begin(pins::sdCs,SPI,4000000);
  // PCF8563 as on the M9.
  // The panel task is already running (paper::begin) and shares the bus: RTClib's own transfers go under the lock.
  DateTime date;bool lost=true;
  {i2c::Guard g;rtcOk=rtc.begin(&Wire);if(rtcOk){lost=rtc.lostPower();if(!lost){rtc.start();date=rtc.now();}}}
  if(rtcOk && !lost) {
    rtcValid=date.year()>=2025 && date.year()<2100;
    if(rtcValid)setUtc(date.unixtime(),"RTC");
  }
  touchOk=t5touch::begin();
  pinMode(pins::button,INPUT_PULLUP);pinMode(pins::pcaInt,INPUT_PULLUP);
  keyboardOk=false;compassOk=imuOk=false; // none on this board
  setGps(config.gps);
  Serial.printf("HW T5 pca=%d panel=%d fs=%d sd=%d rtc=%d valid=%d touch=%d psram=%u\n",rail,paper::ready(),fsOk,sdOk,rtcOk,rtcValid,touchOk,ESP.getPsramSize());
}
void Hardware::tick() {
#if defined(MM_QEMU)
  return;
#endif
  gpsSave();
  if(gpsPowered) {
    unsigned budget=1024;
    while(Serial1.available() && budget--) {gps.encode(Serial1.read());gpsBytes++;}
    if(!gpsLocked && gps.passedChecksum()>gpsChecked+2){gpsLocked=true;Serial.printf("GPS NMEA at %u baud\n",unsigned(kGpsRates[gpsRateIndex]));}
    if(!gpsLocked && millis()-gpsOpenedAt>4000){gpsRateIndex^=1;gpsOpen(gps,kGpsRates[gpsRateIndex]);} // L76K 9600 <-> MIA-M10Q 38400
    if(gpsTime() && gps.time.isUpdated()) {
      DateTime now(gps.date.year(),gps.date.month(),gps.date.day(),gps.time.hour(),gps.time.minute(),gps.time.second());
      bool accepted=setUtc(now.unixtime(),"GPS");
      static uint32_t synced=0;if(accepted && rtcOk && (!rtcValid || millis()-synced>3600000)) {i2c::Guard g;rtc.adjust(now);rtcValid=true;synced=millis();}
    }
  }
  if(millis()-lastSample<1000) return;
  // A poll, not a command: when the panel holds the bus (FastEPD einkPower, tens of ms) skip it and try again in 200 ms
  // instead of stalling the main loop (radio, USB). The nested Guards below are recursive and do not wait then.
  i2c::TryGuard bus(5);
  if(!bus){lastSample=millis()-800;return;}
  lastSample=millis();
  uint16_t v=0,soc=0,cur=0;uint8_t st=0;
  gaugeOk=gaugeWord(0x08,v)&&v>2500&&v<4600;
  if(gaugeOk){batteryMv=v;if(gaugeWord(0x2c,soc))batterySoc=soc>100?100:uint8_t(soc);if(gaugeWord(0x0c,cur))batteryMa=int16_t(cur);}
  else batteryMv=0;
  chargerOk=chargerByte(0x0b,st);
  if(chargerOk){vbusStat=st>>5;chrgStat=(st>>3)&3;usbPower=vbusStat!=0&&vbusStat!=7;charging=chrgStat==1||chrgStat==2;}
  else usbPower=charging=false;
}
// BOOT is also the download-mode strap, but only at reset; afterwards it is a plain key.
int Hardware::readKey() {
#if defined(MM_QEMU)
  int qkey=qemuscreen::key();
  if(qkey){lastKey=qkey;keyCount++;brightness(config.brightness);}
  return qkey;
#endif
  static Button boot,side;static uint32_t poll=0,intAt=0;
  int key=boot.update(digitalRead(pins::button)==LOW,kKeyBack,kKeyHome,1000);
  // The side key sits behind the expander: read it when its INT is low, and every 200 ms in case the line is not wired as expected.
  if(!key && millis()-poll>=20){
    poll=millis();
    if(digitalRead(pins::pcaInt)==LOW||millis()-intAt>=200||sideDown){ // active low; a busy bus keeps the last state
      int level=pca::present()?pca::poll(pins::pcaButton,5):1;
      if(level>=0){intAt=millis();sideDown=!level;}
    }
    key=side.update(sideDown,kKeyMic,kKeyHold,800);
  }
  if(!key)return 0;
  lastKey=key;keyCount++;brightness(config.brightness);return key;
}
// GT911 (T5Touch.h): the gestures of the T-Deck in 960x540 panel coordinates; uiTouch routes them (T5Screen.h).
// The compositor learns which frame is on the panel before a gesture is hit-tested (T5Screen.h: displayed()).
char Hardware::readTouch(int& x,int& y) {t5screen::displayed(paper::shown());return t5touch::read(x,y);}
// Off: the frontlight, the panel and the GPS off, then the LoRa/GPS rail released; the levels are held through deep
// sleep. BOOT (GPIO0, an RTC pin) wakes; the side key sits behind the expander and cannot.
void Hardware::powerDown(bool started) {
  if(started){brightness(0);if(lightAttached){ledcDetachPin(pins::backlight);lightAttached=false;}setGps(false);}
  else{ // a wake that goes straight back to sleep: Wire and the expander are not up yet
    // pca::begin(false) writes LORA_EN low in the same transfer that makes it an output: the rail never comes up.
    Wire.begin(pins::sda,pins::scl,400000);Wire.setTimeOut(20);pca::begin(false);
  }
  paper::sleep(); // the panel driver waits for a running refresh and powers the TPS65185 down
  pca::set(pins::pcaLoraEn,false);
  for(int pin:{pins::backlight,pins::radioCs,pins::sdCs}){gpio_hold_dis(gpio_num_t(pin));pinMode(pin,OUTPUT);digitalWrite(pin,pin==pins::backlight?LOW:HIGH);gpio_hold_en(gpio_num_t(pin));}
}
int Hardware::wakePin() const {return pins::button;}
void Hardware::beep() {}
void Hardware::ping(uint16_t,uint16_t) {}
// The canvas composed into the 960x540 gray frame (T5Screen.h: x2 interface, key strip, keyboard) for the panel task.
// The compose sequence goes with the frame: paper::shown() tells which one the panel displays (touch hit-testing).
void Hardware::flush() {if(const uint8_t* f=t5screen::compose(canvas->getBuffer()))paper::show(f,t5screen::Width,t5screen::Height,t5screen::view.grayFrame?paper::Hint::Gray:paper::Hint::Auto,t5screen::sequence());}
void Hardware::text(int x,int y,const String& value,uint16_t color) {font.setForegroundColor(color);font.setCursor(x,y);font.print(value);}
void Hardware::line(int y,const String& value,uint16_t color) {text(12,y,value,color);}
#endif // MM_BOARD_T5
