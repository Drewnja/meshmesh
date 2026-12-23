#include "Maps.h"
#include "Hardware.h"
#include "Internet.h"
#include "SD.h"
#include "T5Screen.h"
#include <cassert>
#include <set>
#include <tuple>
HardwareSerialShim Serial; EspShim ESP;
Internet internet;
static uint32_t now=1000;
uint32_t millis(){return now;}
static uint16_t rgb[256*256];
static bool pending=false;
static int jobZ,jobX,jobY;
static std::set<std::tuple<int,int,int>> fetched;
bool Internet::idle(){return !pending;}
bool Internet::locate(){return false;}
bool Internet::fetchTile(int z,int x,int y){
  assert(online()&&!pending);
  assert(fetched.emplace(z,x,y).second);
  jobZ=z;jobX=x;jobY=y;pending=true;return true;
}
Internet::Result Internet::result(int& z,int& x,int& y,const uint16_t*& out,double&,double&){
  if(!pending)return None;
  z=jobZ;x=jobX;y=jobY;
  for(int i=0;i<65536;i++)rgb[i]=uint16_t(x*7+y*13+i/256);
  out=rgb;return TileOk;
}
void Internet::release(){pending=false;}
#if defined(MM_BOARD_M9)
int main(){
  GFXcanvas16 panel(320,240);hardware.canvas=&panel;
  Maps m;m.begin();m.follow=false;m.center(0,0);m.zoom=12;
  internet.state=Internet::Online;
  auto frame=[&](){m.draw(0,20,320,200);now+=5;m.tick();};
  assert((mapCrc(0xffffffff,(const uint8_t*)"123456789",9)^0xffffffff)==0xcbf43926);
  assert(!m.sdPending());
  unsigned made=SD.mkdirs;
  frame();
  assert(m.sdPending());
  // One draw schedules the whole view. No redraw or spinner is required.
  // Every pass that skips the idle delay must have the card to work on:
  // waiting for the network alone never counts.
  unsigned busy=0;
  for(int i=0;i<100;i++){busy+=m.sdPending();now+=5;m.tick();}
  assert(busy<20&&!m.sdPending()&&!pending);
  assert(SD.mkdirs==made+1); // only the first file of a zoom creates its folder
  frame();
  assert(m.sdTiles==4&&m.visibleTiles==4&&m.netTiles==4&&!m.fromSdTiles&&!m.ramTiles);
  std::vector<uint16_t> before(panel.getBuffer(),panel.getBuffer()+320*240);
  // No network or SD tiles at the requested zoom. Compare with pixels
  // from the last real frame, including all four tile quadrants.
  internet.state=Internet::Off;
  for(int delta:{1,-1}){
    m.zoom=12+delta;
    panel.fillScreen(0xface);
    frame();
    assert(!m.visibleTiles&&!m.sdTiles&&!m.canSavePaperView());
    for(int y=0;y<240;y++)for(int x=0;x<320;x++){
      int u=delta>0?80+x/2:2*x-160,v=delta>0?60+y/2:2*y-120;
      bool overlap=y>=20&&y<220&&u>=0&&u<320&&v>=20&&v<220;
      if(overlap)assert(panel.getBuffer()[320*y+x]==before[320*v+u]);
      if(y<20||y>=220)assert(panel.getBuffer()[320*y+x]==0xface);
    }
  }
  m.zoom=12;frame();
  assert(m.ramTiles==4&&!m.netTiles&&!m.fromSdTiles&&m.sdTiles==4);
  assert(!memcmp(before.data()+320*20,panel.getBuffer()+320*20,320*200*2));
  puts("PASS M9 cached zoom in/out, clipping and SD coverage");

  auto& files=previewFs::files();
  assert(files.size()==4);
  // Max-size MMT1: 65536 alternating single-pixel runs in each tile.
  for(auto& f:files){
    auto& bytes=f.second;
    bytes.resize(24+262144);
    for(unsigned i=24;i<bytes.size();i+=4){
      bytes[i]=1;bytes[i+1]=0;bytes[i+2]=uint8_t(i/4);bytes[i+3]=0;
    }
    uint32_t length=262144,crc=mapCrc(0xffffffff,(uint8_t*)bytes.data()+24,length)^0xffffffff;
    memcpy(&bytes[16],&length,4);memcpy(&bytes[20],&crc,4);
  }
  Maps cold;cold.begin();cold.follow=false;cold.center(0,0);cold.zoom=12;
  cold.draw(0,20,320,200);
  assert(!cold.visibleTiles&&cold.sdReading&&cold.sdPending());
  unsigned loops=0;
  while(cold.sdReading&&loops<300){assert(cold.sdPending());now+=5;cold.tick();loops++;}
  assert(!cold.sdPending());
  cold.draw(0,20,320,200);
  assert(loops<=260&&cold.fromSdTiles==4&&!cold.ramTiles&&!cold.netTiles&&cold.canSavePaperView());
  StaticJsonDocument<1024> perf;
  assert(!deserializeJson(perf,cold.command("map perf")));
  assert(perf["sd"]==4&&perf["full_ms"]==1300&&perf["sd_ms"]==320&&!perf.containsKey("latitude"));
  cold.leaveView();cold.draw(0,20,320,200);
  assert(cold.ramTiles==4&&!cold.fromSdTiles&&cold.sdTiles==4);
  assert(!deserializeJson(perf,cold.command("map perf"))&&perf["full_ms"]==0);
  printf("PASS four max-size tiles without redraw in %u loop passes\n",loops);
  files.begin()->second.back()^=1;
  Maps bad;bad.begin();bad.center(0,0);bad.zoom=12;
  bad.draw(0,20,320,200);
  for(int i=0;i<265;i++){now+=5;bad.tick();}
  bad.draw(0,20,320,200);
  assert(bad.fromSdTiles==3&&!bad.canSavePaperView()&&!bad.waiting);
  puts("PASS M9 bad CRC excluded");

  Maps seam;seam.begin();seam.center(0,180);seam.zoom=12;
  seam.draw(0,20,320,200);
  for(int i=0;i<10;i++)seam.tick();
  seam.draw(0,20,320,200);
  assert(!seam.waiting&&seam.viewTiles==4);
  puts("PASS M9 antimeridian has no permanent pending tiles");
  internet.state=Internet::Online;
  SD.loseTail=true;
  Maps torn;torn.begin();torn.center(0,0);torn.zoom=14;
  torn.draw(0,20,320,200);
  for(int i=0;i<100;i++){now+=5;torn.tick();}
  assert(!SD.loseTail&&files.at(SD.truncated)==std::vector<uint8_t>({1,2,3}));
  assert(!files.count(SD.truncated+".part"));
  puts("PASS M9 truncated cache write preserves previous tile");
}
#else
namespace t5screen {uint8_t gray(uint16_t c,bool){return uint8_t(c);}}
static GFXcanvas8 panel(960,540);
static void frame(Maps& m){
  m.drawPaper(panel,0,0,panel.width(),panel.height());
  now+=5;m.tick();
}
int main(){
  Maps online;online.begin();online.follow=false;online.center(0,0);online.zoom=12;
  internet.state=Internet::Online;
  // Position both edges just inside a new tile on each side.
  online.pan(128,0);
  frame(online);
  assert(online.sdTiles==0&&online.visibleTiles==0);
  for(int i=0;i<200&&online.sdTiles!=online.viewTiles;i++)frame(online);
  assert(online.sdTiles==online.viewTiles&&online.sdTiles==fetched.size());
  assert(online.viewTiles==20);
  std::vector<uint8_t> saved(panel.getBuffer(),panel.getBuffer()+960*540);
  internet.state=Internet::Off;
  Maps offline;offline.begin();offline.center(online.latitude,online.longitude);offline.zoom=online.zoom;
  for(int i=0;i<200;i++)frame(offline);
  assert(offline.sdTiles==online.sdTiles);
  assert(!memcmp(saved.data(),panel.getBuffer(),saved.size()));
  panel.setRotation(1);
  for(int i=0;i<200;i++)frame(offline);
  for(int y=0;y<540;y++)for(int x=0;x<540;x++)
    assert(panel.getBuffer()[x*960+959-(210+y)]==saved[y*960+210+x]);
  puts("PASS 20 visible tiles -> MMT1 -> offline replay, portrait registration");
  // A file with a valid header and damaged payload must not count as offline.
  panel.setRotation(0);
  auto& files=previewFs::files();
  assert(files.size()==20);
  auto& bytes=files.begin()->second;
  bytes.back()^=1;
  Maps damaged;damaged.begin();damaged.zoom=12;damaged.center(online.latitude,online.longitude);
  for(int i=0;i<200;i++)frame(damaged);
  assert(!damaged.canSavePaperView());
  assert(damaged.sdTiles==19&&damaged.visibleTiles==19);
  fetched.clear();internet.state=Internet::Online;
  for(int i=0;i<200;i++)frame(damaged);
  assert(damaged.sdTiles==20&&fetched.size()==1);
  puts("PASS bad CRC excluded and fetched again");
  // A full card may still display RAM data, but cannot promise persistence.
  Maps full;full.begin();full.zoom=13;full.center(0,0);
  SD.space=4096;
  for(int i=0;i<100;i++)frame(full);
  assert(full.viewTiles>0&&full.visibleTiles==full.viewTiles&&full.sdTiles==0);
  assert(files.size()==20);
  assert(!full.canSavePaperView());
  puts("PASS SD full keeps online view and reports zero persisted tiles");
  SD.space=64000000;
  assert(online.canSavePaperView()&&online.savePaperView("Map"));
  assert(files.size()==21);
  DynamicJsonDocument list(8192);
  assert(!deserializeJson(list,online.areas())&&list.size()==1&&list[0]["tiles"]==20);
  previewFs::renameFailures=1;
  assert(!online.savePaperView("Map")&&files.size()==21);
  {
    String id=list[0]["id"].as<String>();
    online.pan(-256,0);
    assert(!online.canSavePaperView());
    previewFs::renameFailures=1;
    assert(online.selectArea(id));
    assert(previewFs::renameFailures==1);
    previewFs::renameFailures=0;
    assert(online.zoom==12&&online.latitude==0&&fabs(online.longitude-damaged.longitude)<1e-7);
  }
  assert(files.size()==21);
  frame(online);
  for(int i=1;i<24;i++)assert(online.savePaperView("Map "+String(i)));
  assert(!online.savePaperView("Overflow"));
  assert(!deserializeJson(list,online.areas())&&list.size()==24);
  puts("PASS save, pan, reject stale view and reopen bookmark");
  fetched.clear();
  Maps ram;ram.available=false;ram.zoom=12;ram.center(damaged.latitude,damaged.longitude);
  for(int i=0;i<100;i++)frame(ram);
  assert(ram.visibleTiles==20&&ram.sdTiles==0);
  internet.state=Internet::Off;
  ram.pan(-256,0);frame(ram);
  assert(ram.visibleTiles==16);
  internet.state=Internet::Online;
  for(int i=0;i<100;i++)frame(ram);
  assert(ram.visibleTiles==20&&fetched.size()==24);
  puts("PASS no SD: westward pan retains 16 tiles offline, fetches only four online");
  Maps racing;racing.begin();racing.zoom=14;racing.center(0,0);
  frame(racing);assert(pending);
  int z=jobZ,x=jobX,y=jobY;
  // A manual upload takes precedence over a delayed tile response.
  uint8_t runs[]={255,255,42,0,1,0,42,0};
  uint32_t crc=mapCrc(0xffffffff,runs,sizeof runs)^0xffffffff;
  assert(racing.uploadBegin(z,x,y,sizeof runs,crc));
  assert(racing.uploadChunk(runs,sizeof runs));
  assert(racing.uploadFinish());
  internet.state=Internet::Off;
  for(int i=0;i<200;i++)frame(racing);
  File f=racing.openTile(z,x,y);uint8_t readback[sizeof runs];
  assert(f&&f.seek(24)&&f.read(readback,sizeof runs)==sizeof runs);
  assert(!memcmp(readback,runs,sizeof runs)&&racing.sdTiles==1);
  puts("PASS delayed worker result does not overwrite manual upload");
  // The equator and prime meridian intersect four DEM tiles. Signed metres must
  // interpolate across both seams. A bad CRC on any neighbour invalidates the fix.
  for(int j=0;j<2;j++)for(int i=0;i<2;i++){
    uint16_t value=uint16_t(-20+20*i+40*j);
    uint8_t data[]={252,255,uint8_t(value),uint8_t(value>>8),4,0,uint8_t(value),uint8_t(value>>8)};
    assert(racing.uploadBegin(19,2047+i,2047+j,sizeof data,mapCrc(0xffffffff,data,sizeof data)^0xffffffff));
    assert(racing.uploadChunk(data,sizeof data)&&racing.uploadFinish());
  }
  float h=0;
  auto sample=[&](){
    int turns=0;
    while(!racing.heightAt(0,0,h)){assert(++turns<=16);}
    return turns;
  };
  assert(sample()>=12&&h==10);
  assert(sample()==0&&h==10);
  // Uploading a new layer 19 tile invalidates cached heights and map has recognises layer 19.
  {
    uint16_t v=uint16_t(80);
    uint8_t d[]={252,255,uint8_t(v),uint8_t(v>>8),4,0,uint8_t(v),uint8_t(v>>8)};
    uint32_t crc=mapCrc(0xffffffff,d,sizeof d)^0xffffffff;
    assert(racing.uploadBegin(19,2048,2048,sizeof d,crc)&&racing.uploadChunk(d,sizeof d)&&racing.uploadFinish());
    assert(racing.command("map has 19 2048 2048 8 "+String(crc))=="OK map tile exists");
    assert(sample()>=12&&h==20);
  }
  racing.resetHeights();
  files.at("/meshmesh/maps/19/2048_2048.mmt")[26]^=1;
  assert(sample()>=12&&!isfinite(h));
  racing.resetHeights();
  puts("PASS atlas SD batches, signed metre interpolation, CRC rejection");
}
#endif
