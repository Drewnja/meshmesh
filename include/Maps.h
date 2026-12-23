#pragma once
#include <Arduino.h>
#include "Board.h"
#include <ArduinoJson.h>
#if defined(MM_NRF52)
// nRF52 boards: no SD card for offline maps (src/nrf52/Stubs.cpp answers the map commands).
class Maps {
 public:
  bool available=false,dirty=false;
  void begin(){}void tick(){}
  String info();String command(const String& line);String areas();
};
#else
#include <FS.h>
#if defined(MM_BOARD_M9)
#include "M9Area.h"
#include "M9SdCard.h"
// A tile opened for reading. SD.open() walks the folder three times and copies the data through stdio;
// a plain descriptor walks it once and reads straight into the caller's buffer.
class MapTileFile {
#if defined(ARDUINO_ARCH_ESP32)
  int fd=-1;
  uint32_t length=0;
 public:
  MapTileFile()=default;
  MapTileFile(const MapTileFile&)=delete;
  MapTileFile& operator=(const MapTileFile&)=delete;
  ~MapTileFile(){close();}
  bool open(const String& name);
  void close();
  size_t read(uint8_t* out,size_t size);
  uint32_t size() const{return length;}
  explicit operator bool() const{return fd>=0;}
#else
  File file;
 public:
  bool open(const String& name);
  void close(){file.close();}
  size_t read(uint8_t* out,size_t size){return file.read(out,size);}
  uint32_t size(){return file.size();}
  explicit operator bool(){return bool(file);}
#endif
};
#endif
class GFXcanvas8;
class Maps {
 public:
  bool available=false,dirty=false,follow=true,haveCenter=false;
  uint8_t zoom=15;
  double latitude=0,longitude=0;
  String title="",error="";
  uint32_t tileCount=0;
  unsigned visibleTiles=0,fetching=0;bool waiting=false,located=false;
#if defined(MM_BOARD_M9)
  enum Style {Standard,Night,Mono,Yandex,Driving,Transit,Region};
  Style style=Standard;
  bool isYandex() const{return style>=Yandex&&style<=Transit;}
  enum Stage {Idle,Query,Render,Writing,Finished,Failed,Cancel} stage=Idle;
  M9Area area;
  unsigned completed=0;
  bool working() const{return (stage>=Query&&stage<=Writing)||stage==Cancel;}
  bool terrainBusy=false;
#if defined(ARDUINO_ARCH_ESP32)
  bool setStyle(Style next,uint32_t id=0);
  bool download(const M9Area& box);
  void cancelRegion(){if(working())stage=Cancel;}
#else
  bool setStyle(Style next){style=next;dirty=true;return true;}
  bool download(const M9Area& box){area=box;stage=Query;return true;}
  void cancelRegion(){stage=Idle;}
#endif
#endif
  static const int MinZoom=3,MaxZoom=18;
  void begin();void tick();void draw(int x,int y,int w,int h);
#if defined(MM_BOARD_T5) || defined(MM_BOARD_M9)
  unsigned viewTiles=0,sdTiles=0;
#if defined(MM_BOARD_M9)
  unsigned ramTiles=0,fromSdTiles=0,netTiles=0;
  bool sdReading=false,waitingClock=false,networkPaused=false;
  void leaveView(){viewTimed=false;++viewFrame;wantedCount=0;sdReading=false;}
  uint32_t lastSdMs=0,lastNetMs=0;
  // The next tick() moves the card queue forward by itself. Never true while only
  // waiting for the network, so the loop may skip its idle delay on it.
  bool sdPending() const{
    return loading>=0||m9sd::running()||bool(cacheOut)||(wantedCount&&!output&&zoom==viewZoom)
#if defined(ARDUINO_ARCH_ESP32)
      ||bool(checking)
#endif
      ;
  }
#endif
  bool heightAt(double lat,double lon,float& height);void resetHeights();
  bool canSavePaperView() const;
  bool savePaperView(const String& name);
#endif
#if defined(MM_BOARD_T5)
  void drawPaper(GFXcanvas8& d,int x,int y,int w,int h);
#endif
  void center(double lat,double lon);void pan(int dx,int dy);void changeZoom(int delta);
  bool inArea() const; // the view centre lies inside the active offline area
  String info();String command(const String& line);
  File openTile(unsigned z,uint32_t x,uint32_t y);
  String areas();bool selectArea(const String& id);
  bool uploadBegin(unsigned z,uint32_t x,uint32_t y,uint32_t size,uint32_t crc);
  bool uploadCompressedBegin(unsigned z,uint32_t x,uint32_t y,uint32_t size,uint32_t crc,uint32_t packedSize);
  bool uploadChunk(const uint8_t* bytes,size_t size);
  bool uploadFinish();void uploadCancel();bool saveManifest(const String& value);
 private:
  bool applyManifest(const String& value,bool persist);
  // fetch: absent on SD, waiting for the internet worker.
#if defined(MM_BOARD_T5) || defined(MM_BOARD_M9)
  // 960x540 straddles at most 5x4 tiles. Cache luminance only, keep RGB565 on SD.
  double viewLat=0,viewLon=0;
  int viewZoom=-1,viewWidth=0,viewHeight=0;
#endif
#if defined(MM_BOARD_T5)
  using Pixel=uint8_t;
  static constexpr int TileSlots=20;
#else
  using Pixel=uint16_t;
#if defined(MM_BOARD_M9)
  // Two adjacent zoom levels of a 320x199 viewport (up to 3x2 each).
  static constexpr int TileSlots=12;
#else
  static constexpr int TileSlots=6;
#endif
#endif
#if defined(MM_BOARD_M9)
  enum Origin:uint8_t {Memory,Card,Network};
  struct Wanted {int x,y;unsigned area;};
  Wanted wanted[6];
  unsigned wantedCount=0;
  uint32_t viewFrame=0,sdStarted=0,netStarted=0,sdBytes=0,sdDecodeUs=0,decodeWorking=0;
  bool viewTimed=false;
  int boundsX=0,boundsY=0,lastX=0,lastY=0,timedZoom=-1;
  uint32_t startedView=0,firstDraw=UINT32_MAX,completeDraw=UINT32_MAX;
  static constexpr unsigned TileBuffer=16384;
  uint8_t* sdBuffer=nullptr;
  uint8_t* tileBuffer();
  unsigned tilePortion() const;
  void pumpView();
#endif
  struct Tile {
#if defined(MM_BOARD_M9)
    Origin origin=Memory;
    uint32_t seen=0;
#endif
    int z=-1,x=-1,y=-1;Pixel* pixels=nullptr;uint32_t stamp=0,used=0;bool ready=false,missing=false,fetch=false,saved=false;} tiles[TileSlots];
  uint32_t useCounter=0;
  int cacheZ=-1,cacheX=0,cacheY=0;
  struct Failed {int z=-1,x=-1,y=-1;uint32_t at=0;} failed[TileSlots>16?TileSlots:16];unsigned failedNext=0;
  File cacheOut;String cacheTarget;uint8_t* cacheBuffer=nullptr;uint32_t cacheSize=0,cacheAt=0,freeAt=0;uint64_t freeBytes=0;
  double bounds[4]={};bool haveBounds=false;
  void readBounds(JsonVariantConst d);
  bool wasOnline=false,viewChanged=false;uint32_t viewChangedAt=0,locateAt=0;
#if defined(MM_BOARD_M9) && defined(ARDUINO_ARCH_ESP32)
  uint32_t regionId=0,writingId=0;
  struct OfflineArea {uint32_t id;double west,north,east,south;int first,last;};
  OfflineArea offline[24];
  unsigned offlineCount=0;
  File catalogScan;
  void scanOffline();
  bool checkOsm=false;
  File checking;uint32_t checkCrc=0,checkExpected=0,checkPixels=0;
  unsigned areaRetries=0;uint32_t retryTileAt=0;
  int areaZ=0,areaX=0,areaY=0;
  bool stored=false,vectorWrite=false,terrainFailed=false;
  int terrainX=-1,terrainY=-1;
  bool regionTick();
  void endRegion(Stage state);
#endif
  void netTick();void cacheTick();void cacheBegin(int z,int x,int y,const uint16_t* pixels);bool recentlyFailed(int z,int x,int y);
  void markView();void saveView();
#if defined(MM_BOARD_M9)
  MapTileFile input;
#else
  File input;
#endif
  void tileData(const uint8_t* data,unsigned size,bool read);
  File output;String destination;
  int loading=-1;uint32_t loadedPixels=0,readCrc=0xffffffff,expectedCrc=0,readSize=0,fileSize=0;
  uint32_t writeSize=0,writeExpected=0,writeCrc=0xffffffff,writeExpectedCrc=0,writeAt=0;
  uint32_t writePixels=0;
  uint8_t* uploadBuffer=nullptr;uint32_t uploadSize=0;bool compressed=false;
  Tile* request(int z,int x,int y);
  void invalidate();
};
#endif
extern Maps maps;
uint32_t mapCrc(uint32_t crc,const uint8_t* bytes,size_t size);
