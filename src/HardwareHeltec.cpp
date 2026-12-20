#include "Hardware.h"
#include "Config.h"
#include "OledLevel.h"
#include "CardKb.h"
#include <LittleFS.h>
#include <driver/rtc_io.h>
#include <sys/time.h>
Hardware hardware;
int heltecFemTx=46;
// Level 0 switches the OLED panel off (no static image left to burn in); any other level dims it.
void Hardware::brightness(uint8_t level) {if(!level){display.ssd1306_command(SSD1306_DISPLAYOFF);return;}display.ssd1306_command(SSD1306_DISPLAYON);oledLevel(level,false,[this](uint8_t c){display.ssd1306_command(c);});}
void Hardware::setGps(bool enabled) {
  gpsEnabled=enabled;pinMode(pins::gpsEnable,OUTPUT);digitalWrite(pins::gpsEnable,enabled?LOW:HIGH);
  if(enabled)Serial1.begin(9600,SERIAL_8N1,pins::gpsRx,pins::gpsTx);else Serial1.end();
}
void Hardware::begin() {
  for(int pin:{pins::peripheralPower,pins::femPower,pins::femEnable,pins::gpsEnable,pins::radioCs,pins::adcEnable}) {if(pin<0)continue;gpio_hold_dis(gpio_num_t(pin));if(pin<=21)rtc_gpio_hold_dis(gpio_num_t(pin));}
  gpio_deep_sleep_hold_dis();
  pinMode(pins::peripheralPower,OUTPUT);digitalWrite(pins::peripheralPower,LOW);
  pinMode(pins::femPower,OUTPUT);digitalWrite(pins::femPower,HIGH);delay(5);
  // GC1109 CSD pulls down, KCT8103L CSD pulls up. V4.3 and R8 use CTX GPIO5.
  pinMode(pins::femEnable,INPUT);delay(2);
  bool kct=digitalRead(pins::femEnable)==HIGH;
#if defined(MM_HELTEC_R8)
  kct=true;
#endif
  heltecFemTx=kct?5:46;
  pinMode(pins::femEnable,OUTPUT);digitalWrite(pins::femEnable,HIGH);
  pinMode(heltecFemTx,OUTPUT);digitalWrite(heltecFemTx,LOW);
  pinMode(pins::radioCs,OUTPUT);digitalWrite(pins::radioCs,HIGH);
  SPI.begin(pins::spiClock,pins::spiMiso,pins::spiMosi);
  Wire.begin(pins::sda,pins::scl,400000);Wire.setTimeOut(20);
#if defined(MM_CARDKB)
  {uint8_t key;keyboardOk=kbByte(key);} // a key pressed at boot is dropped
#endif
  display.begin(SSD1306_SWITCHCAPVCC,0x3c,true,false);display.clearDisplay();display.setRotation(0);brightness(config.brightness);
  canvas=new GFXcanvas16(128,64);if(!canvas || !canvas->getBuffer()) {Serial.println("FATAL framebuffer");while(true)delay(1000);}
  font.begin(*canvas);font.setFont(u8g2_font_6x13_t_cyrillic);font.setFontMode(1);canvas->fillScreen(0);text(0,13,"MeshMesh");flush();
  pinMode(pins::button,INPUT_PULLUP);
  if(pins::adcEnable>=0) {pinMode(pins::adcEnable,OUTPUT);digitalWrite(pins::adcEnable,HIGH);}
  setGps(config.gps);fsOk=LittleFS.begin(false,"/littlefs",10,"littlefs");
  Serial.printf("HW Heltec FEM=%s tx_pin=%d psram=%u fs=%d keyboard=%d\n",kct?"KCT8103L":"GC1109",heltecFemTx,ESP.getPsramSize(),fsOk,keyboardOk);
}
#if defined(MM_CARDKB)
// CardKB / SlideKB (CardKb.h) shares the OLED bus. Its ATmega8A answers reliably at 100 kHz: the SSD1306 driver sets
// 400 kHz for each of its own transfers and leaves 100 kHz after them, so the keyboard read only makes sure of it.
bool Hardware::kbByte(uint8_t& key){
  key=0;Wire.setClock(100000);
  if(Wire.requestFrom(uint8_t(pins::keyboardAddress),uint8_t(1))!=1)return false;
  key=Wire.read();return true;
}
#endif
namespace {
uint16_t batteryRead(){
  analogReadResolution(12);analogSetPinAttenuation(pins::battery,ADC_2_5db); // as Meshtastic
  uint32_t sum=0;for(int i=0;i<6;i++)sum+=analogReadMilliVolts(pins::battery);return uint16_t((sum/6)*pins::batteryScale);
}
}
// Also first thing at boot (Power.cpp powerBootCheck): the divider was off in deep sleep (powerDown).
uint16_t Hardware::batteryNow() {
  if(pins::adcEnable>=0){gpio_hold_dis(gpio_num_t(pins::adcEnable));pinMode(pins::adcEnable,OUTPUT);digitalWrite(pins::adcEnable,HIGH);delay(10);}
  return batteryRead();
}
void Hardware::tick() {
#if defined(MM_CARDKB)
  // Plugged in at any time: looked for every 2 s while it is out.
  if(!keyboardOk && millis()-lastProbe>=2000) {lastProbe=millis();uint8_t key;keyboardOk=kbByte(key);kbMisses=0;kbPoll=millis();}
#endif
  if(gpsEnabled) {unsigned budget=1024;while(Serial1.available() && budget--){gps.encode(Serial1.read());gpsBytes++;}}
  if(millis()-lastSample<1000)return;lastSample=millis();
  batteryMv=batteryRead(); // the divider stays connected while the board runs
  if(gpsTime()) {
    DateTime now(gps.date.year(),gps.date.month(),gps.date.day(),gps.time.hour(),gps.time.minute(),gps.time.second());setUtc(now.unixtime(),"GPS");
  }
}
// PRG: click 13, hold 0xA3, still held at 5 s 0xA4 (power off). With the keyboard plugged in the interface takes the
// joystick's keys (UiHeltec.cpp joy()), so PRG gives the next screen on a click and OK on a hold; 0xA4 stays.
int Hardware::readKey() {
  static bool held=false,longSent=false,veryLongSent=false;static uint32_t down=0;
  bool pressed=digitalRead(pins::button)==LOW;
  if(pressed && !held) {held=true;longSent=veryLongSent=false;down=millis();}
  int key=0;
  if(pressed && held && !longSent && millis()-down>=800) {longSent=true;key=0xa3;}
  else if(pressed && held && !veryLongSent && millis()-down>=5000) {veryLongSent=true;key=0xa4;} // still held at 5 s (after 0xa3)
  else if(!pressed && held) {held=false;if(!longSent && millis()-down>30)key=13;}
#if defined(MM_CARDKB)
  if(key && keyboardOk) key=key==13?0xb7:key==0xa3?13:key;
  // The keyboard every 15 ms; three failed reads in a row: it was pulled out (looked for again in tick).
  if(!key && keyboardOk && millis()-kbPoll>=15) {kbPoll=millis();uint8_t raw;
    if(!kbByte(raw)) {if(++kbMisses>=3){keyboardOk=false;lastProbe=millis();}}
    else {kbMisses=0;key=cardkb::translate(raw);}}
#endif
  if(key){keyCount++;lastKey=key;}
  return key;
}
// Off: the OLED and GNSS supply (Vext) and the LoRa front end unpowered, the SX1262 deselected; PRG wakes.
void Hardware::powerDown(bool started) {
  if(started){display.ssd1306_command(SSD1306_DISPLAYOFF);setGps(false);}
  // The battery divider off too (GPIO37 LOW: 390k+100k no longer drain ~8 µA from the cell while it is off).
  const int levels[][2]={{pins::peripheralPower,HIGH},{pins::gpsEnable,HIGH},{pins::femPower,LOW},{pins::femEnable,LOW},{pins::radioCs,HIGH},{pins::adcEnable,LOW}};
  for(auto& l:levels){if(l[0]<0)continue;gpio_hold_dis(gpio_num_t(l[0]));pinMode(l[0],OUTPUT);digitalWrite(l[0],l[1]);gpio_hold_en(gpio_num_t(l[0]));}
}
int Hardware::wakePin() const {return pins::button;}
void Hardware::beep() {} // Standard V4 board has no buzzer.
void Hardware::ping(uint16_t,uint16_t) {}
// The canvas packed straight into the SSD1306 buffer (8-row pages, bit 0 on top; rotation 0): the interface's
// animations (UiAnim.inc) send a frame after another, and the 1 KB transfer on the 400 kHz bus is most of each.
void Hardware::flush() {
  uint8_t* out=display.getBuffer();const uint16_t* px=canvas->getBuffer();
  for(int page=0;page<8;page++)for(int x=0;x<128;x++){const uint16_t* p=px+page*8*128+x;uint8_t v=0;
    for(int k=0;k<8;k++)if(p[k*128])v|=1<<k;out[page*128+x]=v;}
  display.display();
}
void Hardware::text(int x,int y,const String& value,uint16_t color) {font.setForegroundColor(color);font.setCursor(x,y);font.print(value);}
void Hardware::line(int y,const String& value,uint16_t color) {text(0,y,value,color);}
