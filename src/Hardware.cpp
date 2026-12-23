#include "Version.h"
#include "Hardware.h"
#include "BoardPins.h"
#include "BootSplash.h"
#include "Config.h"
#include "App.h"
#include "M9Tones.h"
#include "Navigation.h"
#include "Wardrive.h"
#include "Maps.h"
#include <time.h>
#include <Wire.h>
#include <SD.h>
#include <LittleFS.h>
#include <soc/usb_serial_jtag_reg.h>
#include <driver/rtc_io.h>
#include <esp_heap_caps.h>
#include <sys/time.h>
#include "M9SdCard.h"
Hardware hardware;
namespace {
bool gpsFallback=false;

// A mount reads only a few sectors and the driver repeats bad blocks silently. Compare two raw
// passes over the start of the FAT (dense data) and sectors spread over the card. Read only.
// Each lost command costs the driver 100 ms, so a slow pass also means an unreliable clock.
bool sdSteady(){
  constexpr uint32_t Reads=48;
  const uint32_t count=SD.numSectors();
  uint8_t data[512];
  if(count<8192||!SD.readRAW(data,0))return false;
  uint32_t first=data[454]|uint32_t(data[455])<<8|uint32_t(data[456])<<16|uint32_t(data[457])<<24;
  if(first>=count)first=0; // no partition table
  if(!SD.readRAW(data,first))return false;
  const uint32_t fat=first+(data[14]|uint32_t(data[15])<<8);
  const uint32_t started=millis();
  uint32_t expected=0;
  for(int pass=0;pass<2;pass++){
    uint32_t crc=0xffffffff;
    for(uint32_t i=0;i<Reads;i++){
      uint32_t sector=i<Reads/2?fat+i:uint32_t(uint64_t(count)*i/Reads);
      if(sector>=count)sector=i;
      if(!SD.readRAW(data,sector)||millis()-started>300)return false;
      crc=mapCrc(crc,data,sizeof data);
    }
    if(pass&&crc!=expected)return false;
    expected=crc;
  }
  return m9sd::stats().writeHz>4000000;
}

// Use the fast clock only after a read check. Some M9 V1.1 cards miss the first mount after
// flashing: retry at conservative speeds before starting the LoRa loop. Never format.
bool mountSd(uint32_t& ceiling){
  for(uint32_t hz:{m9sd::Base,m9sd::Slow,1000000u}){
    if(SD.begin(pins::sdCs,SPI,hz)){
      if(hz<=m9sd::Slow)return true;
      m9sd::setBase(hz); // a lost reply during the 400 kHz start says nothing about 20 MHz
      if(m9sd::stats().writeHz<=m9sd::Slow){ceiling=m9sd::Slow;return true;} // no CRC: 4 MHz only
      if(sdSteady())return true;
      ceiling=m9sd::Slow; // 20 MHz has returned wrong data: do not raise the clock again
    }
    SD.end();splash::wait(100);
  }
  return false;
}
constexpr uint8_t magAddress=0x7c, magControl=0x0a;
// QMC6310 normal mode at 10 Hz / 50 Hz, or suspend with the same filter configuration.
constexpr uint8_t magSlow=0x41, magFast=0x45, magSuspend=0x40;
}
bool Hardware::read(TwoWire& bus,uint8_t addr,uint8_t reg,uint8_t* bytes,uint8_t size,bool stop) {
  bus.beginTransmission(addr);bus.write(reg);if(bus.endTransmission(stop)) return false;
  if(bus.requestFrom(int(addr),int(size))!=size) return false;
  for(unsigned i=0;i<size;i++) bytes[i]=bus.read();return true;
}
bool Hardware::write(uint8_t addr,uint8_t reg,uint8_t value) {
  Wire.beginTransmission(addr);Wire.write(reg);Wire.write(value);return Wire.endTransmission()==0;
}
// Dark: the panel sleeps too (DISPOFF, SLPIN). With only the backlight off it kept driving the last frame
// for hours, and the static lock-screen clock stayed on as a faint ghost over the next pages.
// ST7789: 120 ms between SLPIN and SLPOUT, 5 ms after SLPOUT; the frame memory is kept.
namespace {
enum class PanelPower { On, Sleeping, Waking };
PanelPower panelPower=PanelPower::On;
uint32_t panelChanged=0;
}
// Wait for the controller between commands without stalling the radio loop.
// The UI lights the backlight only after replacing the pre-sleep frame.
bool Hardware::prepareDisplay(){
  if(panelPower==PanelPower::Sleeping){
    if(millis()-panelChanged<120)return false;
    display.enableSleep(false);panelChanged=millis();panelPower=PanelPower::Waking;
  }
  if(panelPower==PanelPower::Waking){
    if(millis()-panelChanged<5)return false;
    display.enableDisplay(true);panelPower=PanelPower::On;
  }
  return true;
}
void Hardware::brightness(uint8_t level) {
  if(!level){
    ledcWrite(7,255);
    if(panelPower==PanelPower::On&&canvas){
      display.enableDisplay(false);display.enableSleep(true);
      panelPower=PanelPower::Sleeping;panelChanged=millis();
    }
  }else if(panelPower==PanelPower::On)ledcWrite(7,255-level);
}
void Hardware::gpsPower(bool enabled) {
  // M9 V1.1 uses an AG3335. Its enable is active high and the receiver
  // can remain in backup mode across an ESP reset.
  const bool v11=keyboardAt==0x6d;
  if(v11&&!enabled&&gpsPowered){
    Serial1.print("$PAIR650,0*25\r\n");Serial1.flush();delay(40);
  }
  gpsPowered=enabled;
  digitalWrite(pins::gpsEnable,enabled==v11?HIGH:LOW);
  digitalWrite(pins::gpsReset,LOW);
  if(v11&&enabled){
    pinMode(pins::gpsWake,OUTPUT);digitalWrite(pins::gpsWake,LOW);
    splash::wait(50);digitalWrite(pins::gpsReset,HIGH);splash::wait(20);digitalWrite(pins::gpsReset,LOW);
    digitalWrite(pins::gpsWake,HIGH);delay(5);digitalWrite(pins::gpsWake,LOW);
    gpsFallback=false;
  }
  // 115200 baud: the default 256-byte buffer holds 22 ms, less than a map frame; lost sentences fail their checksums.
  if(enabled) {Serial1.setRxBufferSize(2048);Serial1.begin(gpsFallback?9600:115200,SERIAL_8N1,pins::gpsRx,pins::gpsTx);lastGpsBaud=millis();}
  else Serial1.end();
  if(enabled){gpsWokeAt=millis();gpsFixAt=0;gpsWakes++;}
  else{gpsRestAt=millis();movedSinceRest=stillCounted=false;}
}
#include "GpsRest.inc"
namespace {
volatile uint32_t keyEdgesSeen=0,keyRiseUs=0,keyLastWidth=0;
void ARDUINO_ISR_ATTR keyboardEdge(){
 uint32_t now=micros();
 if(digitalRead(pins::keyboardInt))keyRiseUs=now;
 else if(keyEdgesSeen)keyLastWidth=now-keyRiseUs;
 ++keyEdgesSeen;
}
}
uint32_t Hardware::keyEdges()const{return keyEdgesSeen;}
uint32_t Hardware::keyPulseUs()const{return keyLastWidth;}
void Hardware::begin() {
  REG_CLR_BIT(USB_SERIAL_JTAG_CONF0_REG,USB_SERIAL_JTAG_USB_PAD_ENABLE);
  gpio_deep_sleep_hold_dis();
  for(int pin:{pins::backlight,pins::peripheralPower}) {rtc_gpio_hold_dis(gpio_num_t(pin));pinMode(pin,OUTPUT);digitalWrite(pin,pin==pins::backlight?HIGH:LOW);} // dark until the first frame
  for(int pin:{pins::radioCs,pins::lcdCs,pins::sdCs}) {gpio_hold_dis(gpio_num_t(pin));pinMode(pin,OUTPUT);digitalWrite(pin,HIGH);}
  pinMode(pins::gpsEnable,OUTPUT);pinMode(pins::gpsReset,OUTPUT);pinMode(pins::buzzer,OUTPUT);
  digitalWrite(pins::buzzer,LOW);
  SPI.begin(pins::spiClock,pins::spiMiso,pins::spiMosi);
  display.init(240,320,SPI_MODE0);display.setSPISpeed(40000000);display.setRotation(1);
  canvas=new GFXcanvas16(320,240); // Arduino ESP32 allocates this large buffer from PSRAM when available.
  if(!canvas || !canvas->getBuffer()) {Serial.println("FATAL framebuffer allocation");while(true) delay(1000);}
  font.begin(*canvas);font.setFontMode(1);
  splash::begin();
  ledcSetup(7,5000,8);ledcAttachPin(pins::backlight,7);brightness(config.brightness);
  Wire.begin(pins::sda,pins::scl,100000);Wire.setTimeOut(20);
  Wire1.begin(pins::keyboardSda,pins::keyboardScl,100000);Wire1.setTimeOut(20);
  analogReadResolution(12);analogSetPinAttenuation(pins::battery,ADC_11db);
  pinMode(pins::keyboardInt,INPUT);
  attachInterrupt(digitalPinToInterrupt(pins::keyboardInt),keyboardEdge,CHANGE);
  probeKeyboard();splash::step(5);
  setGps(config.gps);splash::step(14);
  rtcOk=rtc.begin(&Wire);
  if(rtcOk && !rtc.lostPower()) {
    rtc.start();DateTime date=rtc.now();rtcValid=date.year()>=2025 && date.year()<2100;
    if(rtcValid)setUtc(date.unixtime(),"RTC");
  }
  splash::step(17);
  // Never auto-format an existing filesystem. Create ours only on an erased partition.
  fsOk=LittleFS.begin(false,"/littlefs",10,"littlefs");splash::step(24);
  tones::begin();
  if(esp_reset_reason()==ESP_RST_POWERON)tones::startup(); // silent on soft resets and crash recovery
  m9sd::begin();
  uint32_t ceiling=m9sd::limit();
  sdOk=mountSd(ceiling);splash::step(38);
  if(sdOk&&!m9sd::tune(ceiling)){
    // The High Speed reply was lost or did not read back. A new start returns the card to default speed.
    SD.end();splash::wait(100);
    ceiling=min(ceiling,m9sd::Base);
    sdOk=mountSd(ceiling);
    if(sdOk&&!m9sd::tune(ceiling))m9sd::setBase(m9sd::Slow);
  }
  if(sdOk)m9sd::clean();
  splash::step(44);
  uint8_t id=0;
  if(read(Wire,magAddress,0,&id,1) && id==0x90) {
    compassOk=write(magAddress,0x0b,0x80)&&write(magAddress,0x0b,0);splash::wait(10);
    compassOk=compassOk&&write(magAddress,0x0b,0x30)&&write(magAddress,magControl,magSlow);
  }
  if(read(Wire,0x6b,0,&id,1) && id==5) {
    imuOk=write(0x6b,0x02,0x40)&&write(0x6b,0x03,0x07)&&write(0x6b,0x04,0)&&write(0x6b,0x06,1)&&write(0x6b,0x08,1);
  }
  splash::step(48);
  Serial.printf("HW keyboard=%d hw=%02x fw=%02x rtc=%d valid=%d sd=%d fs=%d compass=%d imu=%d psram=%u sd_hz=%u sd_hs=%d\n",keyboardOk,keyboardHw,keyboardFw,rtcOk,rtcValid,sdOk,fsOk,compassOk,imuOk,ESP.getPsramSize(),m9sd::stats().readHz,m9sd::stats().highSpeed);
}
void Hardware::tick() {
  gpsSave();
  if(gpsPowered) {
    unsigned budget=1024;
    while(Serial1.available() && budget--) {gps.encode(Serial1.read());gpsBytes++;}
    if(!gps.passedChecksum() && !gpsFallback && millis()-lastGpsBaud>6000) {Serial1.updateBaudRate(9600);gpsFallback=true;}
    if(gpsTime() && gps.time.isUpdated()) {
      DateTime now(gps.date.year(),gps.date.month(),gps.date.day(),gps.time.hour(),gps.time.minute(),gps.time.second());
      bool accepted=setUtc(now.unixtime(),"GPS");
      static uint32_t synced=0;if(accepted && rtcOk && (!rtcValid || millis()-synced>3600000)) {rtc.adjust(now);rtcValid=true;synced=millis();}
    }
  }
  const uint32_t now=millis();
  const bool housekeeping=now-lastSample>=1000;
  if(housekeeping){
    lastSample=now;
    uint32_t sum=0;unsigned count=0;

    for(int i=0;i<6;i++) {unsigned mv=analogReadMilliVolts(pins::battery);if(mv>=1200 && mv<=2500) {sum+=mv;count++;}}
    if(count) batteryMv=2*sum/count;
  }

  static uint8_t mode=magSlow, requested=magSlow;
  static uint32_t modeAttemptAt=0, sensorPollAt=0, imuAt=0;
  const uint8_t wanted=uiScreenOff()?magSuspend:
      imuOk&&(navigation.foreground||navigation.calibrating)?magFast:magSlow;
  if(compassOk && wanted!=mode && (wanted!=requested||now-modeAttemptAt>=1000)){
    requested=wanted;
    modeAttemptAt=now;
    navigation.suspend();
    if(write(magAddress,magControl,wanted)){mode=wanted;sensorPollAt=now;}
  }
  const bool fast=compassOk&&mode==magFast&&mode==wanted;
  const bool fastPoll=fast&&now-sensorPollAt>=25;
  if(fastPoll)sensorPollAt=now;
  uint8_t status=0,data[6];
  if((fastPoll||housekeeping)&&imuOk&&read(Wire,0x6b,0x2e,&status,1)&&(status&1)
      &&read(Wire,0x6b,0x35,data,6)){
    for(int i=0;i<3;i++)accel[i]=int16_t(uint16_t(data[2*i])|(uint16_t(data[2*i+1])<<8))/16384.0f;
    imuSample=true;
    imuAt=now;
  }
  if(housekeeping&&imuSample&&now-imuAt<100){
    // Keep GPS motion detection on its original one-second baseline.
    static float previous[3]{};
    bool moved=false;
    for(int i=0;i<3;i++){moved=moved||fabsf(accel[i]-previous[i])>.04f;previous[i]=accel[i];}
    if(moved&&accelPrimed){movedAt=now;movedSinceRest=true;}
    accelPrimed=true;
  }
  if(compassOk&&mode==wanted&&(fastPoll||(mode==magSlow&&housekeeping))){
    if(!read(Wire,magAddress,9,&status,1)||(status&2)){
      navigation.sample(now,nullptr,nullptr,fast);
    }else if(status&1){
      if(read(Wire,magAddress,1,data,6)){
        for(int i=0;i<3;i++)mag[i]=int16_t(uint16_t(data[2*i])|(uint16_t(data[2*i+1])<<8))/1000.0f;
        compassSample=true;
        navigation.sample(now,mag,imuSample&&now-imuAt<100?accel:nullptr,fast);
      }else navigation.sample(now,nullptr,nullptr,fast);
    }
  }
  if(housekeeping&&!keyboardOk && now-lastProbe>2000) {lastProbe=now;probeKeyboard();if(keyboardAt==0x6d&&gpsPowered)gpsPower(true);}
}
void Hardware::probeKeyboard() {
  // ThinkNode M9 V1.0 uses 0x6c, V1.1 uses 0x6d on the dedicated bus.
  for(uint8_t address : {uint8_t(pins::keyboardAddress),uint8_t(0x6d)}) {
    if(!read(Wire1,address,0,&keyboardHw,1,true)) continue;
    keyboardAt=address;
    keyboardOk=true;
    read(Wire1,address,0xfe,&keyboardFw,1,true);
    return;
  }
}
int Hardware::readKey() {
  uint32_t now=millis();if(!keyboardOk||keyPollIn(now))return 0;
  lastKeyPoll=now;
  uint8_t key=0;
  if(!read(Wire1,keyboardAt,1,&key,1,true)){arrows.cancel();return 0;}
  const uint32_t edges=keyEdgesSeen;
  const bool active=edges&&digitalRead(pins::keyboardInt);
  if(key&&key!=255){
    lastKey=key;keyCount++;
    arrows.press(key,now,edges,active&&uint32_t(micros()-keyRiseUs)<80000u&&uiCanRepeatArrow(key));
    return key;
  }
  if(arrows.arrow&&!uiCanRepeatArrow(arrows.arrow))arrows.cancel();
  return arrows.poll(now,edges,active);
}
// Off: the backlight and the screen, GPS and sensor supply off (both active LOW), the LR1110 deselected.
// The M9 has no button on a GPIO: RESET or the power slider turns it on.
void Hardware::powerDown(bool started) {
  tones::stop();
  if(started){ledcDetachPin(pins::backlight);setGps(false);}
  const int levels[][2]={{pins::backlight,HIGH},{pins::peripheralPower,HIGH},{pins::radioCs,HIGH}};
  for(auto& l:levels){gpio_hold_dis(gpio_num_t(l[0]));pinMode(l[0],OUTPUT);digitalWrite(l[0],l[1]);gpio_hold_en(gpio_num_t(l[0]));}
}
int Hardware::wakePin() const {return -1;}
// M9Tones.cpp owns the buzzer pin: Arduino tone() here would fight with its melodies.
void Hardware::beep() {tones::ping(2200,60);}
void Hardware::ping(uint16_t hz,uint16_t ms) {tones::ping(hz,ms);}
void Hardware::flush() {display.drawRGBBitmap(0,0,canvas->getBuffer(),320,240);}
#if defined(MM_M9_PANEL_LAB)
#include "PanelDma.inc"
#else
void Hardware::panelBegin(int x,int y,int w,int h) {display.startWrite();display.setAddrWindow(x,y,w,h);}
void Hardware::panelRow(const uint16_t* px,int w) {display.writePixels(const_cast<uint16_t*>(px),w);} // byte order swapped while sent; px stays as it is
void Hardware::panelEnd() {display.endWrite();}
#endif
void Hardware::text(int x,int y,const String& value,uint16_t color) {font.setForegroundColor(color);font.setCursor(x,y);font.print(value);}
void Hardware::line(int y,const String& value,uint16_t color) {text(12,y,value,color);}
