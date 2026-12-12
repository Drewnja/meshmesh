// E-paper driver of the LilyGO T5 E-Paper S3 Pro H752-01 (Paper.h, policy in PaperFrame.h, docs/t5-paper.md).
// FastEPD (Apache-2.0, pinned in platformio.ini), panel BB_PANEL_EPDIY_V7 at 960x540: the H752-01 bus and the
// TPS65185 behind the PCA9535. BB_PANEL_LILYGO_T5PRO is the older H752 (other pins, shift-register power).
//
// FastEPD and the PCA9535 (checked in FastEPD d0abaf0, FastEPD.inl):
//  - it keeps its own copy of the expander registers (global ioRegs[]) and writes one port byte per call
//    (output register 2+port, config 6+port). Its EPDIY_V7 code only uses pins 8..15 (port 1): IO0_0 (LORA_EN,
//    the LoRa + GPS rail) is never written, so the panel cannot switch the radio off;
//  - EPDiyV7IOInit zeroes its copy, drives port 1 low and makes pins 8..13 outputs, IO1_2 (the side button,
//    pin 10) included; begin() turns pin 10 back into an input right after initPanel;
//  - EPDiyV7IOInit restarts Wire (Wire.end/begin on 39/40 at 400 kHz), power on/off write the expander and the
//    TPS65185 (0x68) directly.
// So every FastEPD call that may touch I2C runs inside Bus: it holds the shared bus lock (pca::take), loads our
// cached port 1 into FastEPD's copy first and hands FastEPD's port 1 back to the cache after (pca::adopt), so the
// two never undo each other. The panel HV is switched explicitly under Bus around each refresh; the refresh
// itself (parallel bus, no I2C) runs with the HV kept on and without the lock. Only FastEPD's error path
// (a failed refresh switches power off inside the library) touches I2C without the lock.
//
// Partial updates: Meshtastic's T5 build defines FAST_EPD_PARTIAL_UPDATE_BUG and replaces partialUpdate() by a
// fullUpdate(CLEAR_FAST) clipped to the changed rectangle (its fork of FastEPD; the bug itself is not described).
// We take the same safe path by default: each changed band is a clipped black/white pass of its rectangle.
// -D MM_PAPER_TRUE_PARTIAL=1 uses partialUpdate() (no flash, needs the previous plane) instead: unverified.
#include "Paper.h"
#include "PaperFrame.h"
#if defined(MM_BOARD_T5)
#if defined(MM_QEMU)
#include "PaperQemu.inc"
#else
#include "Pca9535.h"
#include "I2cLock.h"
#include <Arduino.h>
#include <Wire.h>
#include <FastEPD.h>
#include <esp_heap_caps.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/task.h>
#ifndef MM_PAPER_TRUE_PARTIAL
#define MM_PAPER_TRUE_PARTIAL 0
#endif
extern uint8_t ioRegs[24]; // FastEPD's copy of the expander registers (FastEPD.inl)
namespace paper {
namespace {
using namespace paperframe;
constexpr int W=Width,H=Height;
constexpr size_t FrameBytes=size_t(W)*H;     // 518400: one 8-bit frame
constexpr int MonoStride=W/8;                // 120 bytes per 1-bpp row
constexpr int ButtonPin=10;                  // IO1_2, side button: an input whatever FastEPD thinks
constexpr uint32_t CoalesceMs=40;            // a burst of frames becomes one refresh
constexpr uint32_t MinGapMs=150;             // between the end of one refresh and the start of the next
constexpr int MaxBands=8;
constexpr int MaxRetries=3;                  // a frame whose refresh failed is queued again this many times
constexpr uint32_t RetryMs=1000;             // after this pause (the TPS65185 may need it to recover)
constexpr uint32_t StackBytes=8192;          // FastEPD's update path keeps sizeable locals; 4 KB was tight
FASTEPD epd;
bool ok=false;
uint8_t *pending=nullptr,*work=nullptr,*last=nullptr,*staging=nullptr; // PSRAM
Hint pendingHint=Hint::Auto;
SemaphoreHandle_t mtx=nullptr;
volatile bool waiting=false,busy=false,wantClear=true; // the first frame is a full clear
volatile bool stopping=false;                // sleep(): no new frames, the task parks
uint32_t pendingTag=0,workTag=0;volatile uint32_t shownTag=0;int retries=0;
volatile uint32_t due=0,lastDone=0;
TaskHandle_t task=nullptr;
State policy;
Stats st{};
struct Bus{
  Bus(){pca::take();uint16_t o=pca::outputs(),d=pca::directions();ioRegs[3]=o>>8;ioRegs[7]=d>>8;}
  ~Bus(){pca::adopt(0xff00,uint16_t(ioRegs[3])<<8,uint16_t(ioRegs[7])<<8);pca::give();}
};
bool power(bool on){Bus b;return epd.einkPower(on)==BBEP_SUCCESS;}
void mono(const uint8_t* gray,int y0,int y1){toMono(gray+size_t(y0)*W,W,y1-y0+1,epd.currentBuffer()+size_t(y0)*MonoStride);}
void keepPrevious(){ // what the panel shows now becomes the base of the next partialUpdate (1 bpp)
#if MM_PAPER_TRUE_PARTIAL
  memcpy(epd.previousBuffer(),epd.currentBuffer(),size_t(MonoStride)*H);
#endif
}
bool draw(const uint8_t* frame,Hint hint,bool force){
  bool gray=hint==Hint::Gray||(hint==Hint::Auto&&needsGray(frame,W,H));
  Band bs[MaxBands];
  int n=bands(last,frame,W,H,bs,MaxBands),rows=0;
  for(int i=0;i<n;i++)rows+=bs[i].y1-bs[i].y0+1;
  Action a=plan(policy,n,rows,H,gray,force);
  if(a==Action::None)return true;
  uint32_t t0=millis();
  int want=a==Action::FullGray?BB_MODE_4BPP:BB_MODE_1BPP;
  if(epd.getMode()!=want)epd.setMode(want);
  if(a==Action::FullGray)toGray4(frame,W,H,epd.currentBuffer());else if(a==Action::FullMono)mono(frame,0,H-1);
  else for(int i=0;i<n;i++)mono(frame,bs[i].y0,bs[i].y1);
  if(!power(true)){st.errors++;power(false);return false;}
  int rc=BBEP_SUCCESS;
  if(a==Action::Bands){
    for(int i=0;i<n&&rc==BBEP_SUCCESS;i++){
#if MM_PAPER_TRUE_PARTIAL
      rc=epd.partialUpdate(true,bs[i].y0,bs[i].y1);
#else
      BB_RECT r{bs[i].x0,bs[i].y0,bs[i].x1-bs[i].x0+1,bs[i].y1-bs[i].y0+1};
      rc=epd.fullUpdate(CLEAR_FAST,true,&r);
#endif
    }
    st.bands+=n;
  }else{
    rc=epd.fullUpdate(force?CLEAR_SLOW:CLEAR_FAST,true);
    if(a==Action::FullGray)st.fullGray++;else{st.fullMono++;keepPrevious();}
  }
  power(false);
  st.lastMs=millis()-t0;
  if(rc!=BBEP_SUCCESS){st.errors++;return false;}
  return true;
}
void run(void*){
  while(true){
    uint32_t wait=500;
    if(waiting){int32_t left=int32_t(due-millis());wait=left>0?uint32_t(left):0;}
    if(wait)ulTaskNotifyTake(pdTRUE,pdMS_TO_TICKS(wait));
    bool go=false,force=false;Hint hint=Hint::Auto;
    xSemaphoreTake(mtx,portMAX_DELAY);
    if(!stopping&&waiting&&int32_t(millis()-due)>=0){
      uint8_t* t=pending;pending=work;work=t;hint=pendingHint;workTag=pendingTag;waiting=false;busy=go=true;force=wantClear;wantClear=false;
    }
    xSemaphoreGive(mtx);
    if(!go)continue;
    st.frames++;
    bool drawn=draw(work,hint,force);
    xSemaphoreTake(mtx,portMAX_DELAY);
    if(drawn){uint8_t* t=last;last=work;work=t;shownTag=workTag;retries=0;}
    else{
      wantClear=true; // the panel state is unknown: the next frame redraws everything with a clean pass
      // Nothing newer queued: draw this frame again after a pause (bounded), or the panel would stay stale until the
      // UI happens to send another frame (on e-paper that can be minutes).
      if(!waiting&&!stopping&&retries<MaxRetries){
        retries++;st.retries++;
        uint8_t* t=pending;pending=work;work=t;pendingHint=hint;pendingTag=workTag;due=millis()+RetryMs;waiting=true;
      }
    }
    xSemaphoreGive(mtx);
    lastDone=millis();
    busy=false;
  }
}
}
bool begin(){
  if(ok)return true;
  if(!psramFound())return false;
  for(uint8_t** b:{&pending,&work,&last}){
    if(!*b)*b=(uint8_t*)heap_caps_malloc(FrameBytes,MALLOC_CAP_SPIRAM);
    if(!*b)return false;
    memset(*b,255,FrameBytes);
  }
  int rc;
  {
    Bus b;
    rc=epd.initPanel(BB_PANEL_EPDIY_V7,26666666); // bus speed of the LilyGO FastEPD example
    if(rc==BBEP_SUCCESS)rc=epd.setPanelSize(W,H);
    epd.ioPinMode(ButtonPin,INPUT);
    Wire.setTimeOut(20); // FastEPD restarted Wire with its own 100 ms timeout
  }
  if(rc!=BBEP_SUCCESS)return false;
  epd.setMode(BB_MODE_1BPP);
  mtx=xSemaphoreCreateMutex();
  // Core 0, priority 1: above idle, below the Wi-Fi/BLE stacks; the main loop and the radio run on core 1.
  if(!mtx||xTaskCreatePinnedToCore(run,"paper",StackBytes,nullptr,1,&task,0)!=pdPASS)return false;
  ok=true;
  return true;
}
bool ready(){return ok;}
void show(const uint8_t* gray,int w,int h,Hint hint,uint32_t tag){
  if(!ok||stopping||!gray||w!=W||h!=H)return;
  xSemaphoreTake(mtx,portMAX_DELAY); // the task holds it only to swap two pointers
  memcpy(pending,gray,FrameBytes);
  pendingHint=hint;pendingTag=tag;retries=0;
  uint32_t now=millis(),at=now+CoalesceMs,gap=lastDone+MinGapMs;
  if(!waiting)due=int32_t(gap-at)>0?gap:at; // a frame already waiting keeps its time: the newest one wins
  waiting=true;
  xSemaphoreGive(mtx);
  xTaskNotifyGive(task);
}
void clear(){
  if(!ok||stopping)return;
  xSemaphoreTake(mtx,portMAX_DELAY);
  wantClear=true;
  if(!waiting){memcpy(pending,last,FrameBytes);pendingHint=Hint::Auto;due=millis();waiting=true;}
  xSemaphoreGive(mtx);
  xTaskNotifyGive(task);
}
// The order matters: a frame still queued would switch the HV on again after our power(false), and the PCA9535 keeps
// that level through deep sleep. busy is set under mtx together with taking the frame, so once `waiting` is cleared
// under mtx no new refresh can start; then wait for the running one (a full gray clear can take a few seconds).
void sleep(){
  if(!ok)return;
  stopping=true;
  xSemaphoreTake(mtx,portMAX_DELAY);waiting=false;xSemaphoreGive(mtx);
  xTaskNotifyGive(task);
  for(int i=0;i<800&&busy;i++)vTaskDelay(pdMS_TO_TICKS(10)); // up to 8 s
  bool stuck=busy;
  if(task)vTaskSuspend(task);
  // A refresh stuck past 8 s is most likely in the parallel-bus phase (no I2C); if it still holds the bus lock, give
  // up rather than deadlock the power-down: FastEPD switches the HV off itself when its update returns an error.
  if(stuck){
    i2c::TryGuard g(500);
    if(!g){Serial.println("paper: refresh stuck holding I2C; HV left to FastEPD");return;}
    Serial.println("paper: refresh still running after 8 s; forcing HV off");
  }
  power(false);
}
bool idle(){return !ok||(!waiting&&!busy);}
uint32_t shown(){return shownTag;}
const char* model(){return ok?"ED047TC1 FastEPD EPDIY_V7":"none";}
Stats stats(){
  Stats s=st;
  s.stackFree=task?uint32_t(uxTaskGetStackHighWaterMark(task)):0; // ESP-IDF counts the stack in bytes
  return s;
}
void show(const uint16_t* rgb565,int w,int h){
  if(!ok||!rgb565||w*2>W||h*2>H)return;
  if(!staging){staging=(uint8_t*)heap_caps_malloc(FrameBytes,MALLOC_CAP_SPIRAM);if(!staging)return;}
  memset(staging,255,FrameBytes);
  for(int y=0;y<h;y++)for(int x=0;x<w;x++){
    uint16_t c=rgb565[size_t(y)*w+x];
    uint8_t g=uint8_t((((c>>11)&31)*527*77+((c>>5)&63)*259*150+(c&31)*527*29)>>14); // BT.601 luma of 8-bit RGB
    uint8_t* d=staging+size_t(y*2)*W+x*2;d[0]=d[1]=d[W]=d[W+1]=g;
  }
  show(staging,W,H,Hint::Auto);
}
}
#endif // MM_QEMU
#endif
