// PCA9535 expander of the T5 (Pca9535.h). Built for the T5 only; other boards have none.
#include "Pca9535.h"
#if defined(MM_BOARD_T5)
#include "BoardPins.h"
#include <Wire.h>
#include "I2cLock.h"
namespace pca {
namespace {
enum : uint8_t {RegInput=0x00,RegOutput=0x02,RegPolarity=0x04,RegConfig=0x06}; // port 1 = port 0 + 1
bool ok=false;
uint16_t out=0x0000;   // output register cache
uint16_t dir=0xffff;   // direction cache: 1 = input (the chip default)
bool write16(uint8_t reg,uint16_t value){
  Wire.beginTransmission(uint8_t(pins::pcaAddress));Wire.write(reg);Wire.write(value&0xff);Wire.write(value>>8);
  return Wire.endTransmission()==0;
}
// The bus lock shared with the touch, RTC, battery chips and the panel driver (I2cLock.h); recursive, so a
// holder of pca::take() (the panel driver around FastEPD) may still call set/get.
using Guard=i2c::Guard;
}
bool begin(bool rail){
  Guard g;
  if(ok)return true;
  Wire.beginTransmission(uint8_t(pins::pcaAddress));if(Wire.endTransmission())return false;
  // LORA_EN at its level before its pin becomes an output, so the rail never glitches; the panel pins start low.
  // rail=false (Hardware::powerDown on a wake that goes straight back to sleep) keeps the radio rail off throughout.
  // Outputs: IO0_0, IO1_0 (OE), IO1_1 (MODE), IO1_3 (PWRUP), IO1_4 (VCOM), IO1_5 (WAKEUP); the rest are inputs.
  out=rail?1u<<pins::pcaLoraEn:0;
  dir=0xffff;
  for(int p:{pins::pcaLoraEn,pins::pcaEpOe,pins::pcaEpMode,pins::pcaTpsPwrup,pins::pcaVcomCtrl,pins::pcaTpsWakeup})dir&=~(1u<<p);
  ok=write16(RegPolarity,0)&&write16(RegOutput,out)&&write16(RegConfig,dir);
  return ok;
}
bool present(){return ok;}
bool set(int pin,bool level){
  if(!ok||pin<0||pin>15)return false;
  Guard g;
  if(dir&(1u<<pin))return false;
  uint16_t next=level?(out|(1u<<pin)):(out&~(1u<<pin));
  if(!write16(RegOutput,next))return false;
  out=next;return true;
}
bool mode(int pin,bool output){
  if(!ok||pin<0||pin>15)return false;
  Guard g;
  uint16_t next=output?(dir&~(1u<<pin)):(dir|(1u<<pin));
  if(!write16(RegConfig,next))return false;
  dir=next;return true;
}
namespace {
int readPin(int pin){ // the caller holds the bus
  uint8_t reg=RegInput+(pin>>3);
  Wire.beginTransmission(uint8_t(pins::pcaAddress));Wire.write(reg);if(Wire.endTransmission(false))return 0;
  if(Wire.requestFrom(int(pins::pcaAddress),1)!=1)return 0;
  return (Wire.read()>>(pin&7))&1;
}
}
bool get(int pin){
  if(!ok||pin<0||pin>15)return false;
  Guard g;
  return readPin(pin);
}
int poll(int pin,uint32_t waitMs){
  if(!ok||pin<0||pin>15)return 0;
  i2c::TryGuard g(waitMs);
  if(!g)return -1; // the panel holds the bus (FastEPD einkPower): skip this poll
  return readPin(pin);
}
uint16_t outputs(){return out;}
uint16_t directions(){return dir;}
void take(){xSemaphoreTakeRecursive(i2c::handle(),portMAX_DELAY);}
void give(){xSemaphoreGiveRecursive(i2c::handle());}
void adopt(uint16_t mask,uint16_t outBits,uint16_t dirBits){
  Guard g;
  out=(out&~mask)|(outBits&mask);
  dir=(dir&~mask)|(dirBits&mask);
}
}
#endif
