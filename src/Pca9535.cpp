// PCA9535 expander of the T5 (Pca9535.h). Built for the T5 only; other boards have none.
#include "Pca9535.h"
#if defined(MM_BOARD_T5)
#include "BoardPins.h"
#include <Wire.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
namespace pca {
namespace {
enum : uint8_t {RegInput=0x00,RegOutput=0x02,RegPolarity=0x04,RegConfig=0x06}; // port 1 = port 0 + 1
SemaphoreHandle_t lock=nullptr;
bool ok=false;
uint16_t out=0x0000;   // output register cache
uint16_t dir=0xffff;   // direction cache: 1 = input (the chip default)
bool write16(uint8_t reg,uint16_t value){
  Wire.beginTransmission(uint8_t(pins::pcaAddress));Wire.write(reg);Wire.write(value&0xff);Wire.write(value>>8);
  return Wire.endTransmission()==0;
}
// Recursive: a holder of pca::lock() (the panel driver around FastEPD) may still call set/get.
struct Guard{Guard(){if(lock)xSemaphoreTakeRecursive(lock,portMAX_DELAY);}~Guard(){if(lock)xSemaphoreGiveRecursive(lock);}};
}
bool begin(){
  if(!lock)lock=xSemaphoreCreateRecursiveMutex();
  Guard g;
  if(ok)return true;
  Wire.beginTransmission(uint8_t(pins::pcaAddress));if(Wire.endTransmission())return false;
  // LORA_EN high before its pin becomes an output, so the rail never glitches low; the panel pins start low.
  // Outputs: IO0_0, IO1_0 (OE), IO1_1 (MODE), IO1_3 (PWRUP), IO1_4 (VCOM), IO1_5 (WAKEUP); the rest are inputs.
  out=1u<<pins::pcaLoraEn;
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
bool get(int pin){
  if(!ok||pin<0||pin>15)return false;
  Guard g;
  uint8_t reg=RegInput+(pin>>3);
  Wire.beginTransmission(uint8_t(pins::pcaAddress));Wire.write(reg);if(Wire.endTransmission(false))return false;
  if(Wire.requestFrom(int(pins::pcaAddress),1)!=1)return false;
  return (Wire.read()>>(pin&7))&1;
}
uint16_t outputs(){return out;}
uint16_t directions(){return dir;}
void take(){if(!lock)lock=xSemaphoreCreateRecursiveMutex();xSemaphoreTakeRecursive(lock,portMAX_DELAY);}
void give(){if(lock)xSemaphoreGiveRecursive(lock);}
void adopt(uint16_t mask,uint16_t outBits,uint16_t dirBits){
  Guard g;
  out=(out&~mask)|(outBits&mask);
  dir=(dir&~mask)|(dirBits&mask);
}
}
#endif
