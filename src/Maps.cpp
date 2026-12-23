#include "Maps.h"
#if defined(MM_BOARD_M9) && defined(ARDUINO_ARCH_ESP32)
#define M9_NETWORK_MAP 1
#include "M9Vector.h"
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif
#if defined(MM_BOARD_T5)
#include "PaperMap.h"
#include "T5Screen.h"
#endif
#include "Hardware.h"
#include "Internet.h"
#include <Preferences.h>
#include <SD.h>
#include <esp_heap_caps.h>
#include <mbedtls/base64.h>
#include <math.h>
#include <algorithm>
#if CONFIG_IDF_TARGET_ESP32S3
#include <esp32s3/rom/miniz.h>
#else
#include <esp32/rom/miniz.h>
#endif
#include <Mm1Packet.h>
Maps maps;
#if defined(MM_BOARD_M9)
namespace {
struct CrcTable {
  uint32_t v[256]={};
  constexpr CrcTable(){
    for(uint32_t i=0;i<256;i++){uint32_t c=i;for(int b=0;b<8;b++)c=(c>>1)^((c&1)?0xedb88320:0);v[i]=c;}
  }
};
constexpr CrcTable crcTable; // 1 KB of flash
}
#endif
uint32_t mapCrc(uint32_t crc,const uint8_t* bytes,size_t size) {
#if defined(MM_BOARD_M9)
  // Reflected CRC-32, one lookup per byte. Same running value as MMT1.
  while(size--)crc=(crc>>8)^crcTable.v[(crc^*bytes++)&255];
  return crc;
#else
  while(size--) {crc^=*bytes++;for(int b=0;b<8;b++)crc=(crc>>1)^((crc&1)?0xedb88320:0);}return crc;
#endif
}
namespace {
const uint32_t Pixels=256*256;
uint32_t u32(const uint8_t* p) {return uint32_t(p[0])|uint32_t(p[1])<<8|uint32_t(p[2])<<16|uint32_t(p[3])<<24;}
void put32(uint8_t* p,uint32_t v) {for(int i=0;i<4;i++)p[i]=v>>(i*8);}
String path(int z,int x,int y) {return "/meshmesh/maps/"+String(z)+"/"+String(x)+"_"+String(y)+".mmt";}
#if M9_NETWORK_MAP
String cardPath(const String& name){return "/sd"+name;}
bool cardStat(const String& name,struct stat& st){return !::stat(cardPath(name).c_str(),&st);}
// An interrupted replacement leaves only the previous tile.
bool restoreOld(const String& name){
  struct stat st;
  return cardStat(name+".old",st)&&!cardStat(name,st)&&SD.rename(name+".old",name);
}
bool openCached(MapTileFile& f,const String& name){return f.open(name)||(restoreOld(name)&&f.open(name));}
String yaFolder(unsigned style){return "/meshmesh/maps/ya"+String(style);}
String yaPath(unsigned style,int z,int x,int y){
  return yaFolder(style)+"/"+String(z)+"/"+String(x)+"_"+String(y)+".mmt";
}
// The path of a saved tile that is still allowed to be used, or "". The readers check its contents.
String yaSaved(unsigned style,int z,int x,int y){
  String name=yaPath(style,z,x,y);
  struct stat st;
  if(!cardStat(name,st)&&(!restoreOld(name)||!cardStat(name,st)))return "";
  time_t now=time(nullptr),stamp=st.st_mtime;
  if(now<1735689600||stamp>now+300||now-stamp>=30*86400){
    if(stamp>=1735689600&&now-stamp>=30*86400)SD.remove(name);
    return "";
  }
  return name;
}
String vectorRoot(uint32_t id){return "/meshmesh/maps/osm/"+String(id,HEX);}
String vectorPath(uint32_t id,int z,int x,int y){return vectorRoot(id)+"/"+String(z)+"/"+String(x)+"_"+String(y)+".mmt";}
#endif
}
#if defined(MM_BOARD_M9)
bool MapTileFile::open(const String& name){
  close();
#if M9_NETWORK_MAP
  fd=::open(cardPath(name).c_str(),O_RDONLY);
  struct stat st;
  if(fd>=0&&!::fstat(fd,&st))length=st.st_size;else close();
#else
  file=SD.open(name);
#endif
  return bool(*this);
}
#if M9_NETWORK_MAP
void MapTileFile::close(){if(fd>=0)::close(fd);fd=-1;length=0;}
size_t MapTileFile::read(uint8_t* out,size_t size){
  const int got=fd>=0?::read(fd,out,size):-1;
  return got>0?got:0;
}
#endif
#endif
namespace {
double px(double lon,int z) {return (lon+180)/360*(256UL<<z);}
double py(double lat,int z) {double r=constrain(lat,-85.05112878,85.05112878)*M_PI/180;return (1-log(tan(r)+1/cos(r))/M_PI)/2*(256UL<<z);}
}
void Maps::begin() {
#if !defined(MM_COMPACT)
  available=hardware.sdOk;
  // The last view the user chose (or the IP location) opens the map without any preloaded area.
  Preferences p;if(p.begin("mm-map",true)){double lat=p.getDouble("lat",NAN),lon=p.getDouble("lon",NAN);int z=p.getUChar("z",0);
#if M9_NETWORK_MAP
    // Internet::begin loads credentials later. Offline tiles need only the style.
    uint64_t layer=p.getULong64("layer",0);
    uint8_t kind=uint8_t(layer);
    uint64_t id=layer>>8;
    if((kind<=Transit&&!id)||(kind==Region&&id&&id<=UINT32_MAX)){
      style=Style(kind);regionId=uint32_t(id);internet.style=kind;
    }
#endif
    p.end();
    if(isfinite(lat)&&isfinite(lon)&&fabs(lat)<=85.05112878&&fabs(lon)<=180&&z>=MinZoom&&z<=MaxZoom){latitude=lat;longitude=lon;zoom=z;haveCenter=true;}}
#endif
  if(!available)return;
  SD.mkdir("/meshmesh");SD.mkdir("/meshmesh/maps");
  SD.mkdir("/meshmesh/maps/areas");
#if M9_NETWORK_MAP
  catalogScan=SD.open("/meshmesh/maps/areas");
#endif
  if(!SD.exists("/meshmesh/maps/area.json")&&SD.exists("/meshmesh/maps/area.json.old"))SD.rename("/meshmesh/maps/area.json.old","/meshmesh/maps/area.json");
  File f=SD.open("/meshmesh/maps/area.json");
  if(f) {DynamicJsonDocument d(2048);if(!deserializeJson(d,f)) {double lat=d["latitude"]|0.0,lon=d["longitude"]|0.0;int z=d["default_zoom"]|15;if(isfinite(lat)&&isfinite(lon)&&fabs(lat)<=85.05112878&&fabs(lon)<=180&&z>=MinZoom&&z<=MaxZoom){if(!haveCenter){latitude=lat;longitude=lon;haveCenter=true;zoom=z;}title=d["name"]|"Offline map";tileCount=d["tiles"]|0;readBounds(d.as<JsonVariantConst>());}}f.close();}
}
void Maps::center(double lat,double lon) {if(!isfinite(lat)||!isfinite(lon)||fabs(lat)>85.05112878||fabs(lon)>180)return;latitude=lat;longitude=lon;haveCenter=true;dirty=true;}
void Maps::pan(int dx,int dy) {
  if(!haveCenter)return;follow=false;double scale=256UL<<zoom;
  double x=fmod(px(longitude,zoom)+dx+scale,scale),y=constrain(py(latitude,zoom)+dy,0.0,scale);
  center(atan(sinh(M_PI*(1-2*y/scale)))*180/M_PI,x/scale*360-180);markView();
}
void Maps::changeZoom(int delta) {zoom=constrain(int(zoom)+delta,MinZoom,MaxZoom);dirty=true;markView();}
void Maps::readBounds(JsonVariantConst d){JsonArrayConst b=d["bounds"];haveBounds=b.size()==4;for(int i=0;i<4&&haveBounds;i++){bounds[i]=b[i]|NAN;haveBounds=isfinite(bounds[i]);}}
bool Maps::inArea() const{return title.length()&&(!haveBounds||(latitude>=bounds[0]&&latitude<=bounds[2]&&longitude>=bounds[1]&&longitude<=bounds[3]));}
void Maps::markView(){viewChanged=true;viewChangedAt=millis();}
// Written only after the view settles: NVS wear stays low while panning.
void Maps::saveView(){viewChanged=false;Preferences p;if(p.begin("mm-map",false)){p.putDouble("lat",latitude);p.putDouble("lon",longitude);p.putUChar("z",zoom);p.end();}}
bool Maps::recentlyFailed(int z,int x,int y){for(auto& f:failed)if(f.z==z&&f.x==x&&f.y==y&&millis()-f.at<60000)return true;return false;}
void Maps::invalidate() {
#if defined(MM_BOARD_T5) || defined(MM_BOARD_M9)
  viewTiles=sdTiles=0;resetHeights();
#if defined(MM_BOARD_M9)
  ramTiles=fromSdTiles=netTiles=wantedCount=0;sdReading=viewTimed=false;
#endif
#endif
  if(input)input.close();loading=-1;for(auto& t:tiles) {t.z=-1;t.ready=t.missing=t.fetch=false;}dirty=true;}
Maps::Tile* Maps::request(int z,int x,int y) {
  int count=1<<z;if(x<0||y<0||x>=count||y>=count)return nullptr;
  for(auto& t:tiles)if(t.z==z&&t.x==x&&t.y==y) {
    t.stamp=millis();t.used=++useCounter;
#if M9_NETWORK_MAP
    if(style==Region)return &t;
#endif
    if(t.missing&&t.pixels&&internet.online()&&!recentlyFailed(z,x,y)){t.missing=false;t.fetch=true;}
    return &t;
  }
  if(loading>=0 || output)return nullptr;
  int chosen=-1;for(int i=0;i<TileSlots;i++)if(tiles[i].z<0){chosen=i;break;}
  if(chosen<0)for(int i=0;i<TileSlots;i++)if(chosen<0||int32_t(tiles[i].used-tiles[chosen].used)<0)chosen=i;
  Tile& t=tiles[chosen];t.z=z;t.x=x;t.y=y;t.stamp=millis();t.used=++useCounter;t.ready=t.missing=t.fetch=t.saved=false;
#if defined(MM_BOARD_M9)
  t.seen=viewFrame;t.origin=Memory;
#endif
  if(!t.pixels)t.pixels=(Pixel*)heap_caps_malloc(Pixels*sizeof(Pixel),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
  if(!t.pixels) {t.missing=true;error="Map RAM allocation";return &t;}
  bool local=available;
#if M9_NETWORK_MAP
  if(isYandex()){
    local=false;
    String saved=available?yaSaved(style,z,x,y):String();
    if(saved.length())input.open(saved);
  }
  if(style==Region){
    String target=vectorPath(regionId,z,x,y);
    local=false;if(available)openCached(input,target);
  }
  if(local)openCached(input,path(z,x,y));
#elif defined(MM_BOARD_M9)
  if(local){String target=path(z,x,y);if(!SD.exists(target)&&SD.exists(target+".old"))SD.rename(target+".old",target);input.open(target);}
#else
  if(local){String target=path(z,x,y);if(!SD.exists(target)&&SD.exists(target+".old"))SD.rename(target+".old",target);input=SD.open(target);}
#endif
#if M9_NETWORK_MAP
  // Prefer complete OSM cache tiles. Only consult published vector areas on a miss.
  if(local&&!input&&!internet.online()){
    for(unsigned i=offlineCount;i>0;--i){
      auto& a=offline[i-1];
      if(z<a.first||z>a.last||x+1<=a.west*count||x>=a.east*count||
         y+1<=a.north*count||y>=a.south*count)continue;
      if(openCached(input,vectorPath(a.id,z,x,y)))break;
    }
  }
#endif
#if defined(MM_BOARD_M9)
  // The first portion has the header and starts on a sector boundary, and so do the next ones:
  // FatFs moves whole sectors from the card into this buffer with one command.
  uint8_t small[512];
  uint8_t* h=small;
  unsigned got=0;
  if(input){
    unsigned room=sizeof small;
    if(tileBuffer()){h=sdBuffer;room=tilePortion();}
    room=min(room,unsigned(input.size()));
    got=input.read(h,room);
    if(got!=room)got=0;
  }
  if(!input || got<28 || memcmp(h,"MMT1",4) || h[4]!=z || u32(h+8)!=uint32_t(x) || u32(h+12)!=uint32_t(y) || !u32(h+16) || u32(h+16)>Pixels*4 || u32(h+16)%4 || input.size()!=24+u32(h+16)) {
#else
  uint8_t h[24];
  if(!input || input.read(h,24)!=24 || memcmp(h,"MMT1",4) || h[4]!=z || u32(h+8)!=uint32_t(x) || u32(h+12)!=uint32_t(y) || !u32(h+16) || u32(h+16)>Pixels*4 || u32(h+16)%4 || input.size()!=24+u32(h+16)) {
#endif
    if(input)input.close();
#if M9_NETWORK_MAP
    if(style==Region){t.missing=true;return &t;}
#endif
    if(internet.online()&&!recentlyFailed(z,x,y))t.fetch=true;else t.missing=true;
    return &t;
  }
  fileSize=u32(h+16);expectedCrc=u32(h+20);readSize=loadedPixels=0;readCrc=0xffffffff;loading=chosen;
#if defined(MM_BOARD_M9)
  decodeWorking=0;
  tileData(h+24,got-24,true);
#endif
  return &t;
}
#if defined(MM_BOARD_M9)
// Shared by one read at a time inside a single call. Without PSRAM the callers use 512 bytes of stack.
uint8_t* Maps::tileBuffer(){
  if(!sdBuffer)sdBuffer=(uint8_t*)heap_caps_malloc(TileBuffer,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
  return sdBuffer;
}
// About 4 ms of card time at 20 and 40 MHz, so LoRa and the screen keep their turns.
unsigned Maps::tilePortion() const{
#if M9_NETWORK_MAP
  const uint32_t hz=m9sd::stats().readHz;
  return hz>=m9sd::Fast?16384:hz>=m9sd::Base?8192:4096;
#else
  return 4096;
#endif
}
// Opening one file is a separate loop pass. A completion starts the next
// visible tile without waiting for a spinner redraw or camera animation.
void Maps::pumpView(){
  if(loading>=0||output||!wantedCount||zoom!=viewZoom)return;
  Wanted q=wanted[--wantedCount];
  sdStarted=millis();
  Tile* t=request(viewZoom,q.x,q.y);
  if(t)t->seen=viewFrame;
  sdReading=available&&(loading>=0||wantedCount);
  // The last request of a view, or the tile it opens, publishes the misses before it.
  if(loading<0&&!wantedCount)dirty=true;
}
#endif
void Maps::tick() {
#if defined(MM_BOARD_M9)
  m9sd::tick();
#endif
  if(output && millis()-writeAt>30000) {uploadCancel();error="Map upload timed out";}
  static uint32_t gpsAt=0;
  if(follow && hardware.gpsFix()&&millis()-gpsAt>2000) {gpsAt=millis();center(hardware.gps.location.lat(),hardware.gps.location.lng());}
  if(viewChanged&&millis()-viewChangedAt>10000)saveView();
  cacheTick();
#if defined(MM_BOARD_M9)
  bool opening=loading<0&&wantedCount&&!output&&zoom==viewZoom;
  if(opening)pumpView();
#endif
  netTick();
#if defined(MM_BOARD_M9)
  if(opening)return;
#endif
#if M9_NETWORK_MAP
  if(catalogScan&&!working()&&!cacheOut&&!output&&loading<0)scanOffline();
#endif
  if(!available||loading<0)return;
  // Bound every storage read and expansion; radio gets a turn between batches.
  uint8_t small[512];
  uint8_t* data=small;
  unsigned size=sizeof small;
#if defined(MM_BOARD_M9)
  if(tileBuffer()){data=sdBuffer;size=tilePortion();}
#endif
  size=min(size,unsigned(fileSize-readSize));
  if(!size)return;
  const bool read=input.read(data,size)==size;
  tileData(data,size,read);
}
// Checks and expands the next part of the open tile; finishes it after the last one.
void Maps::tileData(const uint8_t* data,unsigned size,bool read){
  bool bad=!read;
#if M9_NETWORK_MAP
  uint32_t decodeStart=micros();
#endif
  if(!bad) {
    readCrc=mapCrc(readCrc,data,size);readSize+=size;
    for(unsigned i=0;i<size;i+=4) {unsigned n=data[i]|unsigned(data[i+1])<<8;uint16_t color=data[i+2]|uint16_t(data[i+3])<<8;
      if(!n||loadedPixels+n>Pixels){bad=true;break;}
#if defined(MM_BOARD_T5)
      memset(tiles[loading].pixels+loadedPixels,t5screen::gray(color,true),n);
      loadedPixels+=n;
#else
      std::fill_n(tiles[loading].pixels+loadedPixels,n,color);
      loadedPixels+=n;
#endif
    }
  }
#if M9_NETWORK_MAP
  decodeWorking+=micros()-decodeStart;
#endif
  if(bad || readSize==fileSize) {
    Tile& t=tiles[loading];t.ready=!bad&&loadedPixels==Pixels&&(readCrc^0xffffffff)==expectedCrc;t.missing=!t.ready;t.saved=t.ready;
#if defined(MM_BOARD_M9)
    sdReading=wantedCount!=0;
    if(t.ready){lastSdMs=millis()-sdStarted;sdBytes=fileSize;sdDecodeUs=decodeWorking;t.origin=Card;}
#endif
    if(!t.ready)error="Damaged map tile";input.close();loading=-1;dirty=true;
  }
}
void Maps::draw(int x,int y,int w,int h) {
  visibleTiles=fetching=0;waiting=false;
#if defined(MM_BOARD_M9)
  viewTiles=sdTiles=ramTiles=fromSdTiles=netTiles=wantedCount=0;
  ++viewFrame;
  viewLat=latitude;viewLon=longitude;viewZoom=zoom;viewWidth=w;viewHeight=h;
#endif
#if defined(MM_BOARD_M9)
  sdReading=false;
  if(!haveCenter){viewTimed=false;return;} // a RAM tile remains usable after Wi-Fi disconnects
#else
  if(!haveCenter || (!available&&!internet.online()))return;
#endif
  int left=floor(px(longitude,zoom)-w/2),top=floor(py(latitude,zoom)-h/2);
#if defined(MM_BOARD_M9)
  // Restart only when the tile set changes. GPS jitter within it doesn't
  // reset the clock. These timings end at canvas composition, before SPI.
  int lx=floor(double(left)/256),ly=floor(double(top)/256);
  int rx=floor(double(left+w-1)/256),ry=floor(double(top+h-1)/256);
  if(!viewTimed||zoom!=timedZoom||lx!=boundsX||ly!=boundsY||rx!=lastX||ry!=lastY){
    timedZoom=zoom;boundsX=lx;boundsY=ly;lastX=rx;lastY=ry;
    viewTimed=true;startedView=millis();firstDraw=completeDraw=UINT32_MAX;
  }
#endif
  for(int ty=int(floor(double(top)/256));ty<=int(floor(double(top+h-1)/256));ty++)for(int tx=int(floor(double(left)/256));tx<=int(floor(double(left+w-1)/256));tx++) {
    int sx=max(left,tx*256),sy=max(top,ty*256),ex=min(left+w,(tx+1)*256),ey=min(top+h,(ty+1)*256);
#if defined(MM_BOARD_M9)
    int scale=1<<zoom;
    if(ty<0||ty>=scale)continue;
    int wrapped=(tx+scale)%scale;
    Tile* t=nullptr;
    for(auto& slot:tiles)if(slot.z==zoom&&slot.x==wrapped&&slot.y==ty){
      t=request(zoom,wrapped,ty);
      if(t->ready&&viewFrame-t->seen>1)t->origin=Memory;
      t->seen=viewFrame;break;
    }
    if(!t&&wantedCount<6){
      unsigned area=unsigned((ex-sx)*(ey-sy)),i=wantedCount++;
      while(i&&wanted[i-1].area>area){wanted[i]=wanted[i-1];--i;}
      wanted[i]={wrapped,ty,area};
    }
    ++viewTiles;
    if(t&&t->ready){
      if(t->saved)++sdTiles;
      if(t->origin==Card)++fromSdTiles;else if(t->origin==Network)++netTiles;else ++ramTiles;
    }
#else
    Tile* t=request(zoom,tx,ty);
#endif
    if(t&&t->ready){
      visibleTiles++;
      for(int row=sy;row<ey;row++){
        auto* dst=hardware.canvas->getBuffer()+(y+row-top)*hardware.canvas->width()+x+sx-left;
        auto* src=t->pixels+(row-ty*256)*256+sx-tx*256;
#if defined(MM_BOARD_T5)
        for(int i=0;i<ex-sx;i++){
          unsigned v=src[i];dst[i]=((v>>3)<<11)|((v>>2)<<5)|(v>>3);
        }
#else
        memcpy(dst,src,(ex-sx)*2);
#endif
      }
    }
#if defined(MM_BOARD_M9)
    else {
      // Reproject only previously validated neighbours from RAM while loading.
      // Never count this preview as a real tile for the SD bookmark.
      for(const auto& old:tiles){
        if(wrapped!=tx||!old.ready||!old.pixels)continue;
        int dz=zoom-old.z;
        if(dz==1&&old.x==tx/2&&old.y==ty/2){
          for(int row=sy;row<ey;row++){
            auto* dst=hardware.canvas->getBuffer()+(y+row-top)*320+x+sx-left;
            auto* src=old.pixels+((row/2)&255)*256;
            for(int col=sx;col<ex;col++)*dst++=src[(col/2)&255];
          }
          break;
        }
        if(dz==-1&&old.x/2==tx&&old.y/2==ty){
          int l=max(sx,old.x*128),r=min(ex,old.x*128+128);
          if(l>=r)continue;
          for(int row=max(sy,old.y*128);row<min(ey,old.y*128+128);row++){
            auto* dst=hardware.canvas->getBuffer()+(y+row-top)*320+x+l-left;
            auto* src=old.pixels+((row*2)&255)*256;
            for(int col=l;col<r;col++)*dst++=src[(col*2)&255];
          }
        }
      }
    }
#else
    else {hardware.canvas->fillRect(x+sx-left,y+sy-top,ex-sx,ey-sy,0xe73c);hardware.canvas->drawRect(x+sx-left,y+sy-top,ex-sx,ey-sy,0xc618);}
#endif
    if(!t||(!t->ready&&!t->missing))waiting=true;
    if(t&&t->fetch)fetching++;
  }
#if defined(MM_BOARD_M9)
  sdReading=available&&(loading>=0||wantedCount);
  if(visibleTiles&&firstDraw==UINT32_MAX)firstDraw=millis()-startedView;
  if(visibleTiles&&visibleTiles==viewTiles&&completeDraw==UINT32_MAX)completeDraw=millis()-startedView;
#endif
}
#if defined(MM_BOARD_T5)
void Maps::drawPaper(GFXcanvas8& d,int x,int y,int w,int h){
  visibleTiles=viewTiles=sdTiles=fetching=0;waiting=false;
  if(!haveCenter||x<0||y<0||w<=0||h<=0||
     w>d.width()-x||h>d.height()-y)return;
  viewLat=latitude;viewLon=longitude;viewZoom=zoom;viewWidth=w;viewHeight=h;
  // The compositor applies the optional 180-degree turn after the whole frame.
  const bool portrait=d.getRotation()==1;
  auto* frame=d.getBuffer();
  const double cx=px(longitude,zoom),cy=py(latitude,zoom);
  // Protect the overlap before allocating the leading edge. Otherwise a westward
  // pan can evict each still-visible tile just before the renderer reaches it.
  papermap::visit(cx,cy,zoom,w,h,[&](papermap::Fragment f){
    for(auto& t:tiles)if(t.z==zoom&&t.x==f.x&&t.y==f.y){t.used=++useCounter;break;}
  });
  papermap::visit(cx,cy,zoom,w,h,[&](papermap::Fragment f){
    ++viewTiles;
    Tile* t=request(zoom,f.x,f.y);
    int left=x+f.dx,top=y+f.dy;
    if(!t||!t->ready){
      if(!t||!t->missing)waiting=true;
      if(t&&t->fetch)++fetching;
      d.fillRect(left,top,f.w,f.h,238);
      d.drawRect(left,top,f.w,f.h,221);
      return;
    }
    ++visibleTiles;if(t->saved)++sdTiles;
    const auto* src=t->pixels+f.sy*256+f.sx;
    if(!portrait){
      for(int j=0;j<f.h;j++)memcpy(frame+(top+j)*t5screen::Width+left,src+j*256,f.w);
    }else{
      for(int i=0;i<f.w;i++){
        auto* out=frame+(left+i)*t5screen::Width+t5screen::Width-1-top;
        for(int j=0;j<f.h;j++)out[-j]=src[j*256+i];
      }
    }
  });
}
#endif
String Maps::info() {
#if M9_NETWORK_MAP
  StaticJsonDocument<1536> d;
  d["ram_tiles"]=ramTiles;d["from_sd_tiles"]=fromSdTiles;d["net_tiles"]=netTiles;
  d["waiting_clock"]=waitingClock;d["paused"]=networkPaused;
  d["sd_reading"]=sdReading;d["sd_ms"]=lastSdMs;d["sd_bytes"]=sdBytes;d["sd_decode_us"]=sdDecodeUs;
  d["net_ms"]=lastNetMs;d["http_ms"]=internet.tileHttpMs;d["decode_ms"]=internet.tileDecodeMs;
  d["http_code"]=internet.tileHttpCode;d["http_bytes"]=internet.tileBytes;d["reused"]=internet.tileReused;
#else
  StaticJsonDocument<1024> d;
#endif
  d["available"]=available;d["tiles"]=tileCount;d["name"]=title;d["latitude"]=latitude;d["longitude"]=longitude;d["center"]=haveCenter;d["zoom"]=zoom;d["follow"]=follow;d["uploading"]=bool(output);d["received"]=writeSize;d["expected"]=uploadSize;d["error"]=error;d["compressed_upload"]=true;d["online"]=internet.online();d["fetching"]=fetching;d["located"]=located;d["min_zoom"]=MinZoom;d["max_zoom"]=MaxZoom;
#if defined(MM_BOARD_T5) || defined(MM_BOARD_M9)
#if M9_NETWORK_MAP
  d["style"]=int(style);d["region_stage"]=int(stage);d["region_done"]=completed;d["region_count"]=area.count;d["terrain_busy"]=terrainBusy;
#endif
  d["view_tiles"]=viewTiles;d["sd_tiles"]=sdTiles;
#endif
  unsigned ready=0;for(auto& t:tiles)if(t.ready)ready++;d["cached"]=ready;
  if(available){d["sd_total"]=double(SD.totalBytes());d["sd_used"]=double(SD.usedBytes());}String s;serializeJson(d,s);return s;
}
File Maps::openTile(unsigned z,uint32_t x,uint32_t y){if(!available||(z==19?x>=4096||y>=4096:(z<MinZoom||z>MaxZoom||x>=1UL<<z||y>=1UL<<z)))return File();return SD.open(path(z,x,y));}
bool Maps::uploadBegin(unsigned z,uint32_t x,uint32_t y,uint32_t size,uint32_t crc) {
#if M9_NETWORK_MAP
  if(working()||terrainBusy){error="SD busy";return false;}
#endif
  if(!available||(z==19?(x>=4096||y>=4096||size>65536):(z<10||z>17))||x>=(1UL<<z)||y>=(1UL<<z)||!size||size>Pixels*4||size%4) {error="Invalid map tile or SD unavailable";return false;}
  if(output){error="Map upload already active";return false;}
#if defined(MM_BOARD_T5) || defined(MM_BOARD_M9)
  resetHeights();
#endif
  // Explicit uploads own their .part file. Never let a delayed network response
  // replace the user's freshly uploaded tile.
  if(cacheOut&&cacheTarget==path(z,x,y)){
    cacheOut.close();SD.remove(cacheTarget+".part");
  }
  if(SD.totalBytes()-SD.usedBytes()<size+8192){error="SD full";return false;}
  if(input){input.close();loading=-1;invalidate();}
  SD.mkdir("/meshmesh/maps/"+String(z));destination=path(z,x,y);SD.remove(destination+".part");output=SD.open(destination+".part",FILE_WRITE);
  if(!output){error="Cannot create map tile";return false;}
  uint8_t h[24]={};memcpy(h,"MMT1",4);h[4]=z;put32(h+8,x);put32(h+12,y);put32(h+16,size);put32(h+20,crc);
  if(output.write(h,24)!=24){uploadCancel();error="SD write error";return false;}
  uploadBuffer=(uint8_t*)heap_caps_malloc(size,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);if(!uploadBuffer){uploadCancel();error="Map upload RAM allocation";return false;}
  compressed=false;uploadSize=size;writeSize=writePixels=0;writeExpected=size;writeExpectedCrc=crc;writeCrc=0xffffffff;writeAt=millis();error="";return true;
}
bool Maps::uploadCompressedBegin(unsigned z,uint32_t x,uint32_t y,uint32_t size,uint32_t crc,uint32_t packedSize){if(!packedSize||packedSize>262400){error="Invalid compressed tile size";return false;}if(!uploadBegin(z,x,y,size,crc))return false;free(uploadBuffer);uploadBuffer=(uint8_t*)heap_caps_malloc(packedSize,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);if(!uploadBuffer){uploadCancel();error="Compressed upload RAM allocation";return false;}compressed=true;uploadSize=packedSize;return true;}
bool Maps::uploadChunk(const uint8_t* bytes,size_t size) {
  if(!output || !uploadBuffer || !size || (!compressed&&size%4) || size>2048 || writeSize+size>uploadSize){error="Invalid map chunk";return false;}
  if(!compressed){uint32_t pixels=writePixels;for(unsigned i=0;i<size;i+=4){unsigned n=bytes[i]|unsigned(bytes[i+1])<<8;if(!n||pixels+n>Pixels){uploadCancel();error="Invalid RLE pixels";return false;}pixels+=n;}writePixels=pixels;writeCrc=mapCrc(writeCrc,bytes,size);}
  memcpy(uploadBuffer+writeSize,bytes,size);writeSize+=size;writeAt=millis();return true;
}
bool Maps::uploadFinish() {
  if(!output){error="No map upload";return false;}
  if(writeSize!=uploadSize){uploadCancel();error="Incomplete map transfer";return false;}
  if(compressed){uint8_t* raw=(uint8_t*)heap_caps_malloc(writeExpected,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);auto* codec=(tinfl_decompressor*)malloc(sizeof(tinfl_decompressor));if(!raw||!codec){free(raw);free(codec);uploadCancel();error="Map decompression RAM allocation";return false;}
    // The miniz state exceeds the Arduino loop stack; keep it on the heap.
    tinfl_init(codec);size_t inSize=uploadSize,n=writeExpected;tinfl_status result=tinfl_decompress(codec,uploadBuffer,&inSize,raw,raw,&n,TINFL_FLAG_PARSE_ZLIB_HEADER|TINFL_FLAG_USING_NON_WRAPPING_OUTPUT_BUF);free(codec);free(uploadBuffer);uploadBuffer=raw;compressed=false;writePixels=0;
    if(result!=TINFL_STATUS_DONE||inSize!=uploadSize||n!=writeExpected){uploadCancel();error="Invalid compressed map";return false;}for(unsigned i=0;i<n;i+=4){unsigned run=raw[i]|unsigned(raw[i+1])<<8;if(!run||writePixels+run>Pixels){uploadCancel();error="Invalid decompressed RLE";return false;}writePixels+=run;}writeCrc=mapCrc(0xffffffff,raw,n);writeSize=n;uploadSize=n;}
  if(writePixels!=Pixels || writeSize!=writeExpected || (writeCrc^0xffffffff)!=writeExpectedCrc){uploadCancel();error="Incomplete map tile or CRC mismatch";return false;}
  if(output.write(uploadBuffer,writeExpected)!=writeExpected){uploadCancel();error="SD map write error";return false;}free(uploadBuffer);uploadBuffer=nullptr;
  output.flush();output.close();
  // FAT rename cannot replace. Keep the previous complete tile until the new one is verified.
  String old=destination+".old";
  if(!SD.exists(destination)&&SD.exists(old)&&!SD.rename(old,destination)){error="Map recovery";return false;}
  SD.remove(old);bool previous=SD.exists(destination);
  if(previous&&!SD.rename(destination,old)){SD.remove(destination+".part");error="Map replace failed";return false;}
  if(!SD.rename(destination+".part",destination)){if(previous)SD.rename(old,destination);error="Map commit failed";return false;}
  SD.remove(old);invalidate();error="";return true;
}
void Maps::uploadCancel() {if(output){output.close();SD.remove(destination+".part");}if(uploadBuffer)free(uploadBuffer);uploadBuffer=nullptr;compressed=false;writeSize=0;}
namespace {
String catalogName(const String& name,double lat,double lon,int zoom){
  String identity=name+String(lat,5)+String(lon,5)+String(zoom);
  char id[9];snprintf(id,sizeof(id),"%08x",mapCrc(0xffffffff,(const uint8_t*)identity.c_str(),identity.length())^0xffffffff);
  return "/meshmesh/maps/areas/"+String(id)+".json";
}
// The library lists 24 entries. Do not silently create unreachable bookmarks.
bool storeCatalog(const String& target,const String& value){
  String old=target+".old",part=target+".part";
  if(!SD.exists(target)&&SD.exists(old)&&!SD.rename(old,target))return false;
  bool previous=SD.exists(target);
  if(!previous){
    File dir=SD.open("/meshmesh/maps/areas");
    unsigned entries=0;
    for(File f=dir.openNextFile();f;f=dir.openNextFile()){
      if(String(f.name()).endsWith(".json"))++entries;
      f.close();if(entries>=24)break;
    }
    dir.close();if(entries>=24)return false;
  }
  SD.remove(part);
  File f=SD.open(part,FILE_WRITE);if(!f)return false;
  bool complete=f.print(value)==value.length();f.flush();f.close();
  if(!complete){SD.remove(part);return false;}
  SD.remove(old);
  if(previous&&!SD.rename(target,old)){SD.remove(part);return false;}
  if(!SD.rename(part,target)){
    if(previous)SD.rename(old,target);
    SD.remove(part);return false;
  }
  SD.remove(old);return true;
}
}
#if defined(MM_BOARD_T5) || defined(MM_BOARD_M9)
bool Maps::canSavePaperView() const{
  return available&&haveCenter&&viewTiles&&viewTiles==sdTiles&&viewZoom==zoom&&
         viewLat==latitude&&viewLon==longitude&&!output;
}
bool Maps::savePaperView(const String& name){
  // Bookmark only tiles already on the card. This never queues a download.
  if(!canSavePaperView())return false;
  String label=name+" z"+String(zoom)+" · "+String(latitude,4)+", "+String(longitude,4);
  if(label.length()>96)return false;
  StaticJsonDocument<1024> d;
  d["version"]=1;d["name"]=label;d["latitude"]=latitude;d["longitude"]=longitude;
#if M9_NETWORK_MAP
  if(style==Region)d["vector_id"]=regionId;
  if(isYandex()){d["ya_style"]=unsigned(style);d["attribution"]="© Яндекс";}
#endif
  d["default_zoom"]=zoom;d["tiles"]=sdTiles;d["paper_view"]=true;
  d.createNestedArray("zooms").add(zoom);
  const double world=256UL<<zoom;
  auto latAt=[&](double v){return atan(sinh(M_PI*(1-2*v/world)))*180/M_PI;};
  auto bounds=d.createNestedArray("bounds");
  double centerY=py(latitude,zoom),halfLon=viewWidth*180.0/world;
  bounds.add(latAt(centerY+viewHeight/2));bounds.add(longitude-halfLon);
  bounds.add(latAt(centerY-viewHeight/2));bounds.add(longitude+halfLon);
  String value;if(d.overflowed()||!serializeJson(d,value))return false;
  if(!storeCatalog(catalogName(label,latitude,longitude,zoom),value)){
    error="Cannot save map catalog entry";return false;
  }
  dirty=true;return true;
}
#endif
bool Maps::saveManifest(const String& value){return applyManifest(value,true);}
bool Maps::applyManifest(const String& value,bool persist) {
  DynamicJsonDocument d(2048);if(!available||output||deserializeJson(d,value)||!d.is<JsonObject>()||!d["latitude"].is<double>()||!d["longitude"].is<double>()||!d["tiles"].is<unsigned>()||!d["name"].is<const char*>()){error="Invalid map manifest";return false;}
  double lat=d["latitude"],lon=d["longitude"];unsigned z=d["default_zoom"]|15;
  const char* name=d["name"];if(!isfinite(lat)||!isfinite(lon)||fabs(lat)>85.05112878||fabs(lon)>180||z<MinZoom||z>MaxZoom||!strlen(name)||strlen(name)>96||!meshmesh::validUtf8((const uint8_t*)name,strlen(name))){error="Invalid map bounds or name";return false;}
#if M9_NETWORK_MAP
  if(!persist){
    uint32_t id=d["vector_id"]|0u;
    unsigned ya=d["ya_style"]|0u;
    if(ya&&(ya<Yandex||ya>Transit||id))return false;
    Style osm=style==Night||style==Mono?style:Standard;
    if(!setStyle(ya?Style(ya):id?Region:osm,id))return false;
  }
#endif
  if(persist){
  if(!storeCatalog(catalogName(name,lat,lon,z),value)){error="Cannot save map catalog entry";return false;}
  String p="/meshmesh/maps/area.json";SD.remove(p+".part");File f=SD.open(p+".part",FILE_WRITE);if(!f){error="Cannot save map manifest";return false;}
  bool ok=f.print(value)==value.length();f.flush();f.close();if(!ok){SD.remove(p+".part");return false;}
  SD.remove(p+".old");bool previous=SD.exists(p);if(previous&&!SD.rename(p,p+".old"))return false;
  if(!SD.rename(p+".part",p)){if(previous)SD.rename(p+".old",p);return false;}SD.remove(p+".old");
  }
  title=d["name"].as<String>();tileCount=d["tiles"];readBounds(d.as<JsonVariantConst>());zoom=z;center(lat,lon);follow=false;markView();error="";return true;
}
String Maps::areas(){DynamicJsonDocument d(8192);JsonArray list=d.to<JsonArray>();if(available){File dir=SD.open("/meshmesh/maps/areas");for(File f=dir.openNextFile();f&&list.size()<24;f=dir.openNextFile()){String name=f.name();if(name.endsWith(".json")){StaticJsonDocument<2048> area;if(!deserializeJson(area,f)){JsonObject j=list.createNestedObject();j["id"]=name.substring(name.lastIndexOf('/')+1,name.length()-5);j["name"]=area["name"];j["latitude"]=area["latitude"];j["longitude"]=area["longitude"];j["zoom"]=area["default_zoom"];j["tiles"]=area["tiles"];}}f.close();}dir.close();}String s;serializeJson(d,s);return s;}
bool Maps::selectArea(const String& id){if(id.length()!=8)return false;for(char c:id)if(!isxdigit(c))return false;File f=SD.open("/meshmesh/maps/areas/"+id+".json");if(!f)return false;String value=f.readString();f.close();return applyManifest(value,false);}
String Maps::command(const String& line) {
  if(line=="map info")return info();
#if defined(MM_BOARD_M9)
  // No SD space query, coordinates, keys or tile URLs during measurements.
  if(line=="map perf"){
    StaticJsonDocument<JSON_OBJECT_SIZE(32)> d;
    d["view"]=viewTiles;d["ram"]=ramTiles;d["sd"]=fromSdTiles;d["wifi"]=netTiles;
    d["saved"]=sdTiles;d["reading"]=sdReading;d["fetching"]=fetching;
    d["sd_ms"]=lastSdMs;d["sd_decode_us"]=sdDecodeUs;d["sd_bytes"]=sdBytes;
    d["net_ms"]=lastNetMs;d["http_ms"]=internet.tileHttpMs;d["png_ms"]=internet.tileDecodeMs;
    d["http_code"]=internet.tileHttpCode;d["bytes"]=internet.tileBytes;d["reuse"]=internet.tileReused;
#if M9_NETWORK_MAP
    const auto card=m9sd::stats();
    d["sd_hz"]=card.lastHz; // of the latest data read; the next one uses sd_read_hz
    d["sd_read_hz"]=card.readHz;d["sd_write_hz"]=card.writeHz;d["sd_hs"]=card.highSpeed;
    d["sd_errors"]=card.errors;d["sd_hits"]=card.hits;d["sd_misses"]=card.misses;
#endif
    if(viewTimed&&firstDraw!=UINT32_MAX)d["first_ms"]=firstDraw;
    if(viewTimed&&completeDraw!=UINT32_MAX)d["full_ms"]=completeDraw;
    String result;serializeJson(d,result);return result;
  }
#endif
#if M9_NETWORK_MAP
  if(line=="map sd"||line.startsWith("map sd "))return m9sd::command(line.substring(4));
#endif
  if(line=="map areas")return areas();
  // Forget the view: GPS or, online, the IP location centres the map again.
  if(line=="map locate"){haveCenter=false;located=false;locateAt=0;follow=true;dirty=true;return internet.online()?"OK locating by IP":"OK waiting for GPS or internet";}
  if(line.startsWith("map forget ")){String id=line.substring(11);if(!available||id.length()!=8||output)return "ERR map catalog busy or invalid ID";for(char c:id)if(!isxdigit(c))return "ERR map ID";return SD.remove("/meshmesh/maps/areas/"+id+".json")?"OK map catalog entry removed":"ERR map entry not found";}
  if(line.startsWith("map has ")){unsigned z,x,y,size,crc;if(sscanf(line.c_str(),"map has %u %u %u %u %u",&z,&x,&y,&size,&crc)!=5)return "ERR map has fields";File f=openTile(z,x,y);uint8_t h[24];bool ok=f&&f.read(h,24)==24&&!memcmp(h,"MMT1",4)&&h[4]==z&&u32(h+8)==x&&u32(h+12)==y&&u32(h+16)==size&&u32(h+20)==crc&&f.size()==24+size;if(f)f.close();return ok?"OK map tile exists":"OK map tile missing";}
  // A saved tile file in parts for the app over USB or BLE: "OK tile SIZE OFFSET BASE64".
  if(line.startsWith("map tile ")){unsigned z,x,y,offset,length=4096;int n=sscanf(line.c_str(),"map tile %u %u %u %u %u",&z,&x,&y,&offset,&length);
    if(n<4||!length||length>6144)return "ERR map tile Z X Y OFFSET [LENGTH 1..6144]";
    File f=openTile(z,x,y);if(!f)return "ERR map tile not saved";uint32_t size=f.size();if(offset>size){f.close();return "ERR map tile offset";}
    length=min<uint32_t>(length,size-offset);size_t room=(length+2)/3*4+1,written=0;uint8_t* raw=(uint8_t*)malloc(length+1);char* text=(char*)malloc(room);
    bool ok=raw&&text&&f.seek(offset)&&f.read(raw,length)==length&&!mbedtls_base64_encode((uint8_t*)text,room,&written,raw,length);f.close();
    String reply;if(ok){text[written]=0;reply="OK tile "+String(size)+" "+String(offset)+" "+text;}free(raw);free(text);return ok?reply:"ERR map tile read";}
  if(line.startsWith("map select "))return selectArea(line.substring(11))?"OK map area selected":"ERR map area not found";
  if(line=="map cancel"){uploadCancel();return "OK map upload cancelled";}
  if(line=="map finish")return uploadFinish()?"OK map tile saved":"ERR "+error;
  if(line.startsWith("map zbegin ")){StaticJsonDocument<384>d;if(deserializeJson(d,line.substring(11))||!d["z"].is<unsigned>()||!d["x"].is<uint32_t>()||!d["y"].is<uint32_t>()||!d["size"].is<uint32_t>()||!d["crc"].is<uint32_t>()||!d["packed_size"].is<uint32_t>())return "ERR compressed map JSON";return uploadCompressedBegin(d["z"],d["x"],d["y"],d["size"],d["crc"],d["packed_size"])?"OK compressed map started":"ERR "+error;}
  if(line.startsWith("map begin ")) {StaticJsonDocument<256>d;if(deserializeJson(d,line.substring(10))||!d["z"].is<unsigned>()||!d["x"].is<uint32_t>()||!d["y"].is<uint32_t>()||!d["size"].is<uint32_t>()||!d["crc"].is<uint32_t>())return "ERR map begin JSON";return uploadBegin(d["z"],d["x"],d["y"],d["size"],d["crc"])?"OK map upload started":"ERR "+error;}
  if(line.startsWith("map chunk ")) {String text=line.substring(10);uint8_t bytes[640];size_t n=0;if(mbedtls_base64_decode(bytes,sizeof(bytes),&n,(const uint8_t*)text.c_str(),text.length()))return "ERR map base64";return uploadChunk(bytes,n)?"OK map chunk":"ERR "+error;}
  if(line.startsWith("map manifest "))return saveManifest(line.substring(13))?"OK map area saved":"ERR "+error;
  if(line.startsWith("map view ")){StaticJsonDocument<256>d;if(deserializeJson(d,line.substring(9))||!d.is<JsonObject>())return "ERR map view JSON";
    for(JsonPairConst pair:d.as<JsonObjectConst>()){String k=pair.key().c_str();if(k!="latitude"&&k!="longitude"&&k!="zoom"&&k!="follow")return "ERR unknown map view setting";}
    bool location=d.containsKey("latitude")||d.containsKey("longitude");double lat=latitude,lon=longitude;int z=zoom;bool track=follow;
    if(location){if(!d["latitude"].is<double>()||!d["longitude"].is<double>())return "ERR map coordinates";lat=d["latitude"];lon=d["longitude"];if(!isfinite(lat)||!isfinite(lon)||fabs(lat)>85.05112878||fabs(lon)>180)return "ERR map coordinates";}
    if(d.containsKey("zoom")){if(!d["zoom"].is<int>())return "ERR map zoom integer";z=d["zoom"];if(z<MinZoom||z>MaxZoom)return "ERR map zoom 3..18";}
    if(d.containsKey("follow")){if(!d["follow"].is<bool>())return "ERR map follow boolean";track=d["follow"];}
    if(location)center(lat,lon);zoom=z;follow=track;dirty=true;markView();return "OK map view";}
  return "ERR unknown map command";
}
// Web tiles: the worker downloads and decodes; the loop shows the tile at once and
// writes the same MMT1 file an upload would, in 4 KB steps so LoRa keeps its turn.
#if M9_NETWORK_MAP
#include "M9Area.inc"
#endif
void Maps::netTick(){
#if !defined(MM_COMPACT)
  bool on=internet.online();
#if M9_NETWORK_MAP
  bool clock=on&&time(nullptr)<1735689600,paused=on&&internet.backingOff();
  if(waitingClock!=clock||networkPaused!=paused){
    waitingClock=clock;networkPaused=paused;dirty=true;
  }
#endif
  if(on!=wasOnline){wasOnline=on;for(auto& t:tiles){if(on&&t.missing)t.z=-1;
#if M9_NETWORK_MAP
    if(!on&&(t.missing||t.fetch)){t.fetch=false;t.z=-1;}
#else
    if(!on&&t.fetch){t.fetch=false;t.missing=true;}
#endif
  }dirty=true;}
  if(!cacheOut){
    int z,x,y;const uint16_t* pixels;double lat,lon;
    switch(internet.result(z,x,y,pixels,lat,lon)){
#if M9_NETWORK_MAP
    case Internet::VectorOk:case Internet::VectorFailed:
      internet.release();
      if(stage==Cancel)endRegion(Idle);
      else if(internet.error.length()){error=internet.error;endRegion(Failed);}
      else{stage=Render;dirty=true;}
      break;
    case Internet::RenderOk:
      if(stage==Render){
        vectorWrite=true;cacheBegin(z,x,y,pixels);vectorWrite=false;
        if(!cacheOut){error="SD write";endRegion(Failed);}else stage=Writing;
      }
      internet.release();break;
#endif
    case Internet::TileOk:
#if M9_NETWORK_MAP
      if(isYandex()&&working()&&z!=19){
        if(stage!=Cancel){
          cacheBegin(z,x,y,pixels);
          if(cacheOut)stage=Writing;
          else{error="SD write";endRegion(Failed);}
        }
        internet.release();break;
      }
      if(z==19){
        if(terrainBusy){cacheBegin(z,x,y,pixels);if(!cacheOut){terrainBusy=false;terrainFailed=true;}}
        internet.release();break;
      }
#endif
      for(auto& t:tiles)if(t.z==z&&t.x==x&&t.y==y&&t.fetch&&t.pixels){
        if(output&&destination==path(z,x,y)){t.z=-1;t.fetch=false;dirty=true;break;}
#if defined(MM_BOARD_T5)
        for(unsigned i=0;i<Pixels;i++)t.pixels[i]=t5screen::gray(pixels[i],true);
#elif M9_NETWORK_MAP
        // Both are 128 KB PSRAM buffers and the loop owns them until release().
        pixels=internet.exchange(t.pixels);
#else
        memcpy(t.pixels,pixels,Pixels*2);
#endif
#if defined(MM_BOARD_M9)
        t.origin=Network;lastNetMs=millis()-netStarted;
#endif
        t.ready=true;t.fetch=t.missing=false;dirty=true;
        if(available)cacheBegin(z,x,y,pixels);
        break;
      }
      internet.release();break;
    case Internet::TileFailed:
#if M9_NETWORK_MAP
      if(isYandex()&&working()&&z!=19){
        if(stage!=Cancel){
          if(areaRetries<2&&internet.error.startsWith("HTTP 5")){
            retryTileAt=millis()+(1000u<<areaRetries++);
          }else{error=internet.error;endRegion(Failed);}
        }
        internet.release();break;
      }
      if(z==19){terrainBusy=false;terrainFailed=true;error=internet.error;dirty=true;internet.release();break;}
#endif
      failed[failedNext]={z,x,y,millis()};failedNext=(failedNext+1)%(sizeof failed/sizeof *failed);
      for(auto& t:tiles)if(t.z==z&&t.x==x&&t.y==y&&t.fetch){t.fetch=false;t.missing=true;dirty=true;}
      internet.release();break;
    case Internet::Located:
      // City-level only: GPS replaces it as soon as there is a fix.
      if(!haveCenter){zoom=12;center(lat,lon);located=true;markView();}internet.release();break;
    case Internet::LocateFailed:internet.release();break;
    default:break;
    }
  }
#if M9_NETWORK_MAP
  if(terrainBusy&&!cacheOut&&internet.idle()){terrainFailed=!stored;terrainBusy=false;dirty=true;}
  if(working()&&regionTick())return;
#endif
  if(!on||!internet.idle())return;
#if M9_NETWORK_MAP
  if(style==Region)return;
  // Don't put good tiles in the minute-long failure cache before NTP.
  if(waitingClock||networkPaused)return;
#endif
  if(!haveCenter){if(!locateAt||millis()-locateAt>300000){locateAt=millis();internet.locate();}return;}
  Tile* next=nullptr;
#if defined(MM_BOARD_M9)
  for(auto& t:tiles)if(t.fetch&&t.z==zoom&&t.seen==viewFrame&&millis()-t.stamp<3000&&
      (!next||int32_t(t.stamp-next->stamp)<0))next=&t;
  if(next){
    if(internet.fetchTile(next->z,next->x,next->y))netStarted=millis();
    else{
#if M9_NETWORK_MAP
      if(!internet.idle()){error=internet.error;dirty=true;return;}
#endif
      failed[failedNext]={next->z,next->x,next->y,millis()};failedNext=(failedNext+1)%(sizeof failed/sizeof *failed);
      next->fetch=false;next->missing=true;dirty=true;error="Tile source unavailable";
    }
  }
#else
  for(auto& t:tiles)if(t.fetch&&t.z==zoom&&millis()-t.stamp<3000&&(!next||int32_t(t.stamp-next->stamp)>0))next=&t;
  if(next)internet.fetchTile(next->z,next->x,next->y);
#endif
#endif
}
void Maps::cacheBegin(int z,int x,int y,const uint16_t* pixels){
#if M9_NETWORK_MAP
  stored=false;
#endif
  if(output)return;
  if(!cacheBuffer)cacheBuffer=(uint8_t*)heap_caps_malloc(Pixels*4,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);if(!cacheBuffer)return;
  uint32_t n=0;for(uint32_t i=0;i<Pixels;){uint16_t c=pixels[i];uint32_t run=1;while(i+run<Pixels&&run<(z==19?65532u:65535u)&&pixels[i+run]==c)run++;
    cacheBuffer[n]=run;cacheBuffer[n+1]=run>>8;cacheBuffer[n+2]=c;cacheBuffer[n+3]=c>>8;n+=4;i+=run;}
  // Free space is slow to compute on a large FAT volume: refresh it once a minute.
  if(!freeAt||millis()-freeAt>60000){freeAt=millis();freeBytes=SD.totalBytes()-SD.usedBytes();}
  if(freeBytes<n+65536){error="SD full: web tiles not cached";return;}
  cacheTarget=path(z,x,y);
#if M9_NETWORK_MAP
  const bool yandex=isYandex()&&z!=19;
  if(yandex)cacheTarget=yaPath(style,z,x,y);
  else if(vectorWrite)cacheTarget=vectorPath(writingId,z,x,y);
#endif
  cacheZ=z;cacheX=x;cacheY=y;
  // FILE_WRITE truncates an unfinished .part. The folders normally exist: each
  // mkdir is several directory lookups, so make them only when the open fails.
  cacheOut=SD.open(cacheTarget+".part",FILE_WRITE);
  if(!cacheOut){
#if M9_NETWORK_MAP
    if(yandex)SD.mkdir(yaFolder(style));
#endif
    SD.mkdir(cacheTarget.substring(0,cacheTarget.lastIndexOf('/')));
    cacheOut=SD.open(cacheTarget+".part",FILE_WRITE);
  }
  if(!cacheOut)return;
#if M9_NETWORK_MAP
  cacheOut.setBufferSize(4096); // whole sectors: the core leaves a new file's buffer size to chance
#endif
  uint8_t h[24]={};memcpy(h,"MMT1",4);h[4]=z;put32(h+8,x);put32(h+12,y);put32(h+16,n);put32(h+20,mapCrc(0xffffffff,cacheBuffer,n)^0xffffffff);
  if(cacheOut.write(h,24)!=24){cacheOut.close();SD.remove(cacheTarget+".part");return;}
  cacheSize=n;cacheAt=0;freeBytes-=n+24;
}
void Maps::cacheTick(){
  if(!cacheOut)return;
  uint32_t n=min<uint32_t>(4096,cacheSize-cacheAt);
  if(n&&cacheOut.write(cacheBuffer+cacheAt,n)!=n){cacheOut.close();SD.remove(cacheTarget+".part");error="SD cache write error";return;}
  cacheAt+=n;if(cacheAt<cacheSize)return;
  cacheOut.flush();cacheOut.close();
#if defined(MM_BOARD_M9)
  // Reopen to check the persisted length, not stdio's buffered file position.
  File check=SD.open(cacheTarget+".part",FILE_READ);
  bool complete=check&&check.size()==cacheSize+24;
  check.close();
  if(!complete){SD.remove(cacheTarget+".part");error="SD cache write error";return;}
#endif
  // Same replacement order as uploads: the previous complete tile survives a power cut.
  String old=cacheTarget+".old";
  if(!SD.exists(cacheTarget)&&SD.exists(old)&&!SD.rename(old,cacheTarget)){error="SD recovery";return;}
  SD.remove(old);bool previous=SD.exists(cacheTarget);
  if(previous&&!SD.rename(cacheTarget,old)){SD.remove(cacheTarget+".part");return;}
  if(!SD.rename(cacheTarget+".part",cacheTarget)){if(previous)SD.rename(old,cacheTarget);return;}
  SD.remove(old);
#if M9_NETWORK_MAP
  stored=true;
  if(stage==Writing||stage==Cancel)return;
#endif
  for(auto& t:tiles)if(t.z==cacheZ&&t.x==cacheX&&t.y==cacheY&&t.ready){t.saved=true;dirty=true;}
}

#if defined(MM_BOARD_T5) || defined(MM_BOARD_M9)
// A pending lookup must be retried on the next loop. One SD transaction per miss,
// including a separate turn for opening the file. Cache negative answers for this scan.
namespace {
struct Heights {
 int x=-1,y=-1;
 int16_t* data=nullptr;
 bool valid=false;
};
Heights grids[16];
unsigned replaceGrid=0,bytesLeft=0,cells=0,expected=0,crc=0;
File demFile;
Heights* pending=nullptr;
}
void Maps::resetHeights(){
 demFile.close();pending=nullptr;replaceGrid=0;
 for(auto& g:grids){free(g.data);g=Heights();}
}
bool Maps::heightAt(double lat,double lon,float& height){
 height=NAN;
#if MM_QEMU
 return true;
#else
 if(!available||fabs(lat)>85.05112878)return true;
 if(output)return false;
#if M9_NETWORK_MAP
 if(terrainBusy)return false;
#endif
 if(pending){
  auto& g=*pending;
#if defined(MM_BOARD_M9)
  uint8_t small[512];
  uint8_t* block=tileBuffer()?sdBuffer:small;
  unsigned n=bytesLeft?min(bytesLeft,sdBuffer?4096u:512u):24;
#else
  uint8_t block[1024];
  unsigned n=bytesLeft?min(bytesLeft,unsigned(sizeof block)):24;
#endif
  bool good=demFile.read(block,n)==n;
  if(good&&!bytesLeft){ // header
   bytesLeft=u32(block+16);expected=u32(block+20);cells=0;crc=0xffffffff;
   good=!memcmp(block,"MMT1",4)&&block[4]==19&&u32(block+8)==unsigned(g.x)&&u32(block+12)==unsigned(g.y)
     &&bytesLeft&&bytesLeft<=65536&&bytesLeft%4==0&&demFile.size()==24+bytesLeft;
  }else if(good){
   crc=mapCrc(crc,block,n);bytesLeft-=n;
   for(unsigned i=0;i<n;i+=4){
    unsigned count=block[i]+256u*block[i+1];
    if(!count||count%4||cells+count/4>16384){good=false;break;}
    int16_t h=int16_t(block[i+2]+256u*block[i+3]);
    if(h < -12000||h>9000){good=false;break;}
    for(unsigned j=0;j<count/4;j++)g.data[cells++]=h;
   }
  }
  if(!good||!bytesLeft){
   g.valid=good&&cells==16384&&(crc^0xffffffff)==expected;
   demFile.close();pending=nullptr;
  }
  return false;
 }
 double u=px(lon,12)/2-.5,v=py(lat,12)/2-.5;
 int x=floor(u),y=floor(v);double value=0;
 for(int j=0;j<2;j++)for(int i=0;i<2;i++){
  int xx=(x+i+524288)%524288,yy=y+j;
  if(yy<0||yy>=524288)return true;
  int tx=xx/128,ty=yy/128;
  Heights* hit=nullptr;
  for(auto& g:grids)if(g.x==tx&&g.y==ty){hit=&g;break;}
  if(!hit){
   auto& g=grids[replaceGrid++%16];
   g.valid=false;g.x=tx;g.y=ty;
   if(!g.data)g.data=(int16_t*)heap_caps_malloc(32768,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
   if(g.data){
    String target=path(19,tx,ty);
    if(!SD.exists(target)&&SD.exists(target+".old"))SD.rename(target+".old",target);
    demFile=SD.open(target);
    if(demFile){pending=&g;bytesLeft=0;}
#if M9_NETWORK_MAP
    else if(internet.online()&&!working()){
      if(terrainFailed&&tx==terrainX&&ty==terrainY){g.x=g.y=-1;terrainFailed=false;return true;}
      g.x=g.y=-1;
      if(internet.backingOff())return true;
      if(!cacheOut&&internet.idle()&&internet.fetchTile(19,tx,ty)){
        terrainX=tx;terrainY=ty;terrainBusy=true;terrainFailed=false;dirty=true;
      }
    }
#endif
   }
   return false;
  }
  if(!hit->valid)return true;
  value+=hit->data[(yy%128)*128+xx%128]*(i?u-x:1-(u-x))*(j?v-y:1-(v-y));
 }
 height=value;return true;
#endif
}
#endif
