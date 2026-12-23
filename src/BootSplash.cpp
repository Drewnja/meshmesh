#include "BootSplash.h"
#if defined(MM_BOARD_M9)
#pragma GCC optimize("O2")
#include "Hardware.h"
#include "Version.h"
#if defined(MM_UI_PREVIEW)
#include <zlib.h>
#else
#include <esp32s3/rom/miniz.h>
#endif
namespace splash {
namespace {
constexpr int Width=320,Height=240;
#include "M9SplashData.h"
// Digits of the small font with square dots: its own dot is a cross.
void version(){
  const char* value=MESHMM_VERSION;
  auto step=[](char c){return c=='.'?6:7;};
  int width=-2;for(const char* c=value;*c;c++)width+=step(*c);
  int x=(Width-width)/2;
  constexpr uint16_t color=0x6bd0;
  hardware.font.setFont(u8g2_font_5x8_tf);
  for(const char* c=value;*c;x+=step(*c++)){
    if(*c=='.')hardware.canvas->fillRect(x+1,220,2,2,color);
    else hardware.text(x,222,String(*c),color);
  }
}

constexpr uint32_t FrameGap=14; // ms between frames
bool active=false;
float shown=0,wanted=0;
uint32_t beganAt=0,frameAt=0;
Stats counters;

void count(uint32_t us){counters.frames++;counters.frameUs+=us;counters.maxUs=max(counters.maxUs,us);}
void send(int x,int y,int w,int h){
  const uint16_t* pixels=hardware.canvas->getBuffer();
  hardware.panelBegin(x,y,w,h);
  for(int row=y;row<y+h;row++)hardware.panelRow(pixels+row*Width+x,w);
  hardware.panelEnd();
}
// The host renderer stores the background and sparse RGB565 changes for each step.
// Inflate once at boot. Only dirty rectangles cross the shared bus.
uint16_t* changes=nullptr;
unsigned nextStep=0;
bool unpack(uint16_t* frame){
#if defined(MM_UI_PREVIEW)
 changes=(uint16_t*)malloc(deltaBytes);
#else
 changes=(uint16_t*)ps_malloc(deltaBytes);
#endif
 if(!changes)return false;
#if defined(MM_UI_PREVIEW)
 auto decode=[](const uint8_t* src,size_t len,uint16_t* dst,size_t size){
  uLongf n=size;return uncompress((Bytef*)dst,&n,src,len)==Z_OK&&n==size;
 };
#else
 auto* codec=(tinfl_decompressor*)malloc(sizeof(tinfl_decompressor));
 auto decode=[codec](const uint8_t* src,size_t len,uint16_t* dst,size_t size){
  if(!codec)return false;
  tinfl_init(codec);size_t n=size;
  return tinfl_decompress(codec,src,&len,(uint8_t*)dst,(uint8_t*)dst,&n,
      TINFL_FLAG_PARSE_ZLIB_HEADER|TINFL_FLAG_USING_NON_WRAPPING_OUTPUT_BUF)==TINFL_STATUS_DONE&&n==size;
 };
#endif
 bool ok=decode(background,sizeof background,frame,Width*Height*2)&&decode(delta,sizeof delta,changes,deltaBytes);
#if !defined(MM_UI_PREVIEW)
 free(codec);
#endif
 if(!ok){free(changes);changes=nullptr;}
 return ok;
}
void advance(float to){
 unsigned target=unsigned(to*Steps);
 if(target<=nextStep)return;
 const uint32_t started=micros();
 int x0=Width,y0=Height,x1=0,y1=0;
 auto* frame=hardware.canvas->getBuffer();
 while(nextStep<target){
  const uint16_t* it=changes+offsets[nextStep++];
  const uint16_t* stop=changes+offsets[nextStep];
  while(it<stop){
   unsigned pos=*it++,n=*it++;
   int x=pos%Width,y=pos/Width;
   memcpy(frame+pos,it,n*2);it+=n;
   x0=min(x0,x);y0=min(y0,y);x1=max(x1,x+int(n));y1=max(y1,y+1);
  }
 }
 if(x1>x0)send(x0,y0,x1-x0,y1-y0);
 frameAt=millis();count(micros()-started);
}
void tick(){
  const uint32_t now=millis(),passed=now-frameAt;
  if(!active||passed<FrameGap)return;
  // After a long stage the light goes on from where it stood instead of jumping.
  const float next=shown+(wanted-shown)*min(1.f,min(passed,uint32_t(40))/90.f);
  shown=next;frameAt=now;advance(next);
}
}

const Stats& stats(){return counters;}
void begin(){
  const uint32_t started=micros();
  counters=Stats();counters.maxUs=4000;shown=wanted=0;
  uint16_t* frame=hardware.canvas->getBuffer();
  nextStep=0;
  if(!unpack(frame)){
    hardware.canvas->fillScreen(0);
    hardware.font.setFont(u8g2_font_6x13_tf);hardware.text(136,122,"MeshMesh",0xffff);
  }
  version();
  hardware.flush();
  active=changes!=nullptr;beganAt=frameAt=millis();
  counters.firstUs=micros()-started;
}
void step(uint8_t percent){
  if(!active)return;
  wanted=max(wanted,min(percent,uint8_t(100))/100.f);
  tick();
}
void wait(uint32_t ms){
  if(!active){delay(ms);return;}
  const uint32_t started=millis();
  for(;;){
    const uint32_t passed=millis()-started;
    if(passed>=ms)return;
    // A frame has to fit into what is left. delay(1) may return early in its tick, so the loop checks the time.
    if(ms-passed>counters.maxUs/1000+2)tick();
    if(millis()-started<ms)delay(1);
  }
}
void end(){
  if(!active)return;
  advance(1);
  active=false;free(changes);changes=nullptr;
  counters.shownMs=millis()-beganAt;
}
}
#endif
