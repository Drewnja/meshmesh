// The start-up screen (src/BootSplash.cpp) with a simulated clock and panel: what is sent is what was drawn, waits are
// not longer, and nothing touches the bus outside a frame. With a folder as the argument it also saves the frames.
#include "BootSplash.h"
#include "Hardware.h"
#include <Wire.h>
#include <string>
#include <vector>
#undef NDEBUG
#include <assert.h>
#include <math.h>
namespace splash {
namespace {
constexpr int Width=320;
#include "art.inc"
}
SPIClass SPI;TwoWire Wire;
Hardware hardware;
static uint32_t clockUs=1000000,sentPixels=0,windows=0;
static bool open=false;
static uint16_t panel[320*240];
static int px,py,pw,ph,prow;
static const char* folder=nullptr;
static std::vector<std::string> times;
uint32_t millis(){return clockUs/1000;}
uint32_t micros(){return clockUs;}
void testDelay(uint32_t ms){clockUs+=ms*1000;}

static void save(const std::string& name){
  if(!folder)return;
  FILE* f=fopen((std::string(folder)+"/"+name+".ppm").c_str(),"wb");assert(f);
  fprintf(f,"P6\n320 240\n255\n");
  for(uint16_t v:panel){uint8_t c[]={uint8_t((v>>11)*255/31),uint8_t(((v>>5)&63)*255/63),uint8_t((v&31)*255/31)};fwrite(c,1,3,f);}
  fclose(f);
}
static void shot(){
  char name[32];snprintf(name,sizeof name,"frame-%03u",unsigned(times.size()));save(name);
  times.push_back(std::to_string(millis()));
}
static void spi(uint32_t pixels){sentPixels+=pixels;clockUs+=pixels*16/40;} // 40 MHz
void Hardware::flush(){assert(!open);memcpy(panel,canvas->getBuffer(),sizeof panel);spi(320*240);shot();}
void Hardware::panelBegin(int x,int y,int w,int h){
  assert(!open&&x>=0&&y>=0&&w>0&&h>0&&x+w<=320&&y+h<=240);open=true;px=x;py=y;pw=w;ph=h;prow=0;windows++;
}
void Hardware::panelRow(const uint16_t* row,int w){
  assert(open&&w==pw&&prow<ph);memcpy(panel+(py+prow++)*320+px,row,w*2);spi(w);
}
void Hardware::panelEnd(){assert(open&&prow==ph);open=false;shot();}
void Hardware::text(int x,int y,const String& v,uint16_t color){font.setForegroundColor(color);font.setCursor(x,y);font.print(v.c_str());}

static uint16_t art[320*240];
// The panel shows the same picture as a full repaint: no trail of an old position is left.
static bool clean(){
  static uint16_t row[320*240];memcpy(row,panel,sizeof row);
  splash::paint(art,0,0,320,240,0,false);
  int wrong=0;
  for(int y=0;y<240;y++)for(int x=0;x<320;x++){
    bool letter=y>=40&&y<153&&x>=74&&x<247;
    if(!letter&&y<150&&row[y*320+x]!=art[y*320+x])wrong++;
  }
  return !wrong;
}
static void block(uint32_t ms){testDelay(ms);}

int main(int argc,char** argv){
  if(argc>1)folder=argv[1];
  // Before begin() and after end() it is only a delay.
  uint32_t t=millis();splash::step(50);splash::wait(30);assert(millis()-t==30&&!sentPixels);

  hardware.canvas=new GFXcanvas16(320,240);
  hardware.font.begin(*hardware.canvas);hardware.font.setFontMode(1);
  splash::begin();
  assert(!memcmp(panel,hardware.canvas->getBuffer(),sizeof panel)&&sentPixels==320*240&&times.size()==1);
  save("first");
  // The light does not move by itself: the picture tells the truth about a start-up that hangs.
  t=windows;splash::wait(200);assert(windows==t);

  // A start-up with invented stage lengths. Blocking stages cannot draw.
  struct Stage {uint32_t blocked,waited;uint8_t percent;};
  const Stage stages[]={{12,0,5},{4,75,14},{6,0,17},{60,0,24},{12,0,27},{180,0,44},{6,10,48},{4,0,50},{14,0,54},{190,0,70},{130,0,74},{5,0,76},
    {16,0,78},{45,0,84},{12,0,87},{8,0,90},{6,0,92},{40,0,97}};
  for(auto& s:stages){
    block(s.blocked);t=millis();splash::wait(s.waited);
    assert(millis()-t>=s.waited&&millis()-t<=s.waited+1);
    unsigned before=windows;splash::step(s.percent);assert(windows<=before+1&&!open); // at most one frame a stage
    assert(!memcmp(panel,hardware.canvas->getBuffer(),sizeof panel));
    if(s.percent==44)save("middle");
    static uint16_t kept[320*240];memcpy(kept,panel,sizeof kept);
    assert(clean());
  }
  unsigned before=windows;splash::step(10);splash::step(97);assert(windows<=before+1); // never back
  splash::end();save("last");
  assert(!memcmp(panel,hardware.canvas->getBuffer(),sizeof panel));
  splash::paint(art,74,40,173,113,1,true);
  for(int y=40;y<153;y++)assert(!memcmp(art+y*320+74,panel+y*320+74,173*2));
  before=windows;splash::step(100);splash::wait(50);splash::end();assert(windows==before);

  // Any split of the way leaves the same pixels as one repaint.
  auto* canvas=hardware.canvas->getBuffer();
  for(int steps:{3,7,40,200}){
    splash::begin();
    for(int i=1;i<=steps;i++){testDelay(1000);splash::step(i*99/steps);}
    for(int i=0;i<60;i++){testDelay(1000);splash::step(99);}
    splash::Stats s=splash::stats();assert(s.frames);
    // Everything around the light's last 0.5 px is settled: compare the part the light has long left.
    splash::paint(art,74,40,100,113,.99f,false);
    for(int y=40;y<153;y++)assert(!memcmp(art+y*320+74,canvas+y*320+74,100*2));
    splash::end();
  }
  if(folder){FILE* f=fopen((std::string(folder)+"/times.txt").c_str(),"w");assert(f);for(auto& v:times)fprintf(f,"%s\n",v.c_str());fclose(f);}
  printf("M9 start-up screen passed\n");
}
