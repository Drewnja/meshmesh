// GT911 touch controller of the LilyGO T5 E-Paper S3 Pro: INT GPIO3, RST GPIO9, I2C 0x5D (0x14 fallback).
// Compile-verified only; the panel orientation is unconfirmed (see the transform block below).
#include "T5Touch.h"
#if defined(MM_BOARD_T5)
#include <Arduino.h>
#include <Wire.h>
#include "BoardPins.h"
#include "I2cLock.h"
#include "Hardware.h"
#include "Config.h"
#include "QemuScreen.h"
namespace t5touch {
namespace {
// ---- Axis transform: FIX ON HARDWARE -----------------------------------------------------------------------------
// The GT911 reports in its own frame (X max / Y max are read from its config, 0x8048..0x804B; fallback 540 x 960,
// the portrait frame of the 4.7" panel). The result must be landscape panel space: x right 0..959, y down 0..539.
// Candidates (raw point rx,ry; native size nx,ny):
//   A  native portrait (nx<ny), swap, flip Y:  x = ry,         y = nx-1-rx   <- the default below (LilyGO's own example
//                                                                              for this panel swaps XY and mirrors Y; recalled, not verified)
//   B  native portrait, swap, flip X:          x = ny-1-ry,    y = rx
//   C  native portrait, swap, flip both:       x = ny-1-ry,    y = nx-1-rx
//   D  native portrait, swap, no flip:         x = ry,         y = rx
//   E  native landscape (nx>ny): no swap, optional flips of x and/or y.
// If the config says landscape the swap is dropped automatically. Test: tap the four corners and read the printed
// "T5 touch raw" lines (printed with debug on, kDebug), then change kSwapAuto/kFlipX/kFlipY.
constexpr bool kSwapAuto=true;   // swap when the native frame is portrait
constexpr bool kFlipX=false;     // mirror the landscape x after the swap
constexpr bool kFlipY=true;      // mirror the landscape y after the swap
constexpr bool kDebug=false;     // print raw and mapped points
constexpr int kW=960,kH=540;
// ---- Gesture thresholds in panel pixels (the T-Deck's 16/40 px at 320x240 are ~3x here) ----------------------------
constexpr int kTapSlop=48,kSwipeMin=120,kHoldSlop=48;
constexpr uint32_t kHoldMs=800,kStuckMs=10000,kPollMs=20,kLostMs=250;

uint8_t address=0;
int nativeX=540,nativeY=960;
bool readReg(uint16_t reg,uint8_t* bytes,uint8_t size){
  i2c::Guard g;
  Wire.beginTransmission(address);Wire.write(reg>>8);Wire.write(reg&0xff);if(Wire.endTransmission(false))return false;
  if(Wire.requestFrom(int(address),int(size))!=size)return false;for(unsigned i=0;i<size;i++)bytes[i]=Wire.read();return true;
}
void done(){i2c::Guard g;Wire.beginTransmission(address);Wire.write(0x81);Wire.write(0x4e);Wire.write(0);Wire.endTransmission();} // clear the buffer-ready flag
bool probe(uint8_t a){i2c::Guard g;Wire.beginTransmission(a);return Wire.endTransmission()==0;}
void toPanel(uint16_t rx,uint16_t ry,int& x,int& y){
  bool portrait=nativeX<nativeY,swap=kSwapAuto&&portrait;
  int ax=swap?int(ry):int(rx),ay=swap?int(rx):int(ry);          // after the swap: ax runs along the long side
  int w=swap?nativeY:nativeX,h=swap?nativeX:nativeY;
  x=constrain(ax*kW/max(w,1),0,kW-1);y=constrain(ay*kH/max(h,1),0,kH-1);
  if(kFlipX)x=kW-1-x;
  if(kFlipY)y=kH-1-y;
}
}
bool begin(){
#if defined(MM_QEMU)
  return true;
#endif
  // Datasheet reset: INT low while RST rises selects 0x5D (INT high: 0x14); INT then floats and the controller
  // loads its config (~50 ms).
  pinMode(pins::touchInt,OUTPUT);pinMode(pins::touchReset,OUTPUT);
  digitalWrite(pins::touchInt,LOW);digitalWrite(pins::touchReset,LOW);delay(10);
  digitalWrite(pins::touchReset,HIGH);delay(6);
  pinMode(pins::touchInt,INPUT);delay(60);
  address=0;
  for(uint8_t a:{uint8_t(pins::touchAddress),uint8_t(0x14)})if(probe(a)){address=a;break;}
  if(!address)return false;
  uint8_t id[4]={},cfg[4]={};
  if(readReg(0x8140,id,4))Serial.printf("T5 touch GT%c%c%c at 0x%02x\n",id[0],id[1],id[2],address);
  if(readReg(0x8048,cfg,4)){int x=cfg[0]|cfg[1]<<8,y=cfg[2]|cfg[3]<<8;if(x>0&&y>0&&x<=4096&&y<=4096){nativeX=x;nativeY=y;}}
  Serial.printf("T5 touch native %dx%d\n",nativeX,nativeY);
  done();return true;
}
// Gestures as Hardware::readTouch of the T-Deck (src/HardwareTDeck.cpp): tap on lift, hold once after 800 ms
// without moving, swipe on lift; a point held unchanged for 10 s is a stuck frame and is ignored until it changes.
char read(int& x,int& y){
#if defined(MM_QEMU)
  return qemuscreen::touch(x,y);
#endif
  static bool down=false,held=false,stuck=false;static uint32_t poll=0,downAt=0,frameAt=0;static int x0,y0,x1,y1;static uint16_t raw0,raw1;
  if(!address||millis()-poll<kPollMs)return 0;poll=millis();
  // A poll: when the panel holds the bus (FastEPD einkPower, tens of ms) skip this cycle instead of stalling the main
  // loop; the whole read (status, point, done) then runs under this one hold, the inner Guards are recursive.
  i2c::TryGuard bus(5);if(!bus)return 0;
  uint8_t status;if(!readReg(0x814e,&status,1))return 0;
  bool pressed=down;
  if(status&0x80){
    uint8_t p[4];frameAt=millis();pressed=(status&0x0f)&&readReg(0x8150,p,4);
    if(pressed){
      uint16_t rx=p[0]|p[1]<<8,ry=p[2]|p[3]<<8;
      if(stuck&&rx==raw0&&ry==raw1){done();return 0;}
      stuck=false;int sx,sy;toPanel(rx,ry,sx,sy);
      if(kDebug)Serial.printf("T5 touch raw %u,%u -> %d,%d\n",rx,ry,sx,sy);
      if(!down){down=true;held=false;downAt=millis();x0=sx;y0=sy;raw0=rx;raw1=ry;}
      else if(rx!=raw0||ry!=raw1)raw0=raw1=0xffff;
      else if(millis()-downAt>kStuckMs){stuck=true;raw0=rx;raw1=ry;down=false;done();return 0;}
      x1=sx;y1=sy;
    }
    else stuck=false;
    done();
  }
  else if(down&&millis()-frameAt>kLostMs)pressed=false; // the lift frame was lost
  int dx=x1-x0,dy=y1-y0,ax=abs(dx),ay=abs(dy);
  if(pressed){
    if(!held&&millis()-downAt>=kHoldMs&&ax<kHoldSlop&&ay<kHoldSlop){held=true;x=x0;y=y0;hardware.brightness(config.brightness);return 'h';}
    return 0;
  }
  if(!down)return 0;
  down=false;if(held)return 0;hardware.brightness(config.brightness);
  if(max(ax,ay)>=kSwipeMin)return ax>ay?(dx<0?'l':'r'):(dy<0?'u':'d');
  if(ax<kTapSlop&&ay<kTapSlop){x=x0;y=y0;return 't';}
  return 0;
}
}
#endif
