#pragma once
// Just enough of Arduino, FreeRTOS and FatFs for the SD driver of the M9 build, with an SPI card behind it.
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
using byte=uint8_t;using BYTE=uint8_t;using WORD=uint16_t;using DWORD=uint32_t;using UINT=unsigned;
using DSTATUS=BYTE;using esp_err_t=int;using String=std::string;
#define ARDUINO_ARCH_ESP32 1
#define MM_BOARD_M9 1
enum {HIGH=1,LOW=0,OUTPUT=1,MSBFIRST=1,SPI_MODE0=0};
enum {STA_NOINIT=1,STA_NODISK=2,STA_PROTECT=4};
enum {CTRL_SYNC,GET_SECTOR_COUNT,GET_SECTOR_SIZE,GET_BLOCK_SIZE};
enum DRESULT {RES_OK,RES_ERROR,RES_WRPRT,RES_NOTRDY,RES_PARERR};
enum FRESULT {FR_OK};
struct FATFS{};
constexpr int ESP_OK=0,ESP_ERR_INVALID_STATE=1,FF_VOLUMES=2,FF_MAX_SS=512,FM_ANY=7;
#define log_e(...) ((void)0)
#define log_w(...) ((void)0)
template<class T,class U> auto min(T a,U b){return a<b?a:b;}

uint32_t millis();
void delay(uint32_t);
void pinMode(int,int);
void digitalWrite(int,int);
uint8_t exchange(uint8_t); // one byte on the bus at the current clock

struct SPISettings {int hz;SPISettings(int h,int,int):hz(h){}};
struct spi_t {uint32_t divider=0;};
extern spi_t fakeBus;
inline uint32_t spiGetClockDiv(spi_t* b){return b->divider;}
inline uint32_t spiClockDivToFrequency(uint32_t v){return v;}
struct SPIClass {
  bool open=false;
  void beginTransaction(SPISettings s){assert(!open);open=true;fakeBus.divider=s.hz;}
  void endTransaction(){assert(open);open=false;}
  spi_t* bus(){return &fakeBus;}
  uint8_t transfer(uint8_t v){assert(open);return exchange(v);}
  void write(uint8_t v){transfer(v);}
  void write16(uint16_t v){transfer(v>>8);transfer(v);}
  uint16_t transfer16(uint16_t v){uint16_t a=transfer(v>>8);return a<<8|transfer(v);}
  uint32_t transfer32(uint32_t v){uint32_t a=transfer16(v>>16);return a<<16|transfer16(v);}
  void writeBytes(const uint8_t* p,uint32_t n){while(n--)transfer(*p++);}
  void transferBytes(const uint8_t* in,uint8_t* out,uint32_t n){for(uint32_t i=0;i<n;i++){uint8_t v=transfer(in?in[i]:0xff);if(out)out[i]=v;}}
};

// The controller registers used by the block loop: writing cmd.usr shifts data_buf in both directions.
struct FakeSpi {
  struct {uint32_t ms_data_bitlen=0;} ms_dlen;
  uint32_t data_buf[16]={};
  struct Usr {
    operator bool() const{return false;}
    void operator=(int);
  };
  struct Update {void operator=(int){}operator bool() const{return false;}}; // done at once
  struct {Update update;Usr usr;} cmd;
};
extern FakeSpi GPSPI2;

using SemaphoreHandle_t=bool*;using StaticSemaphore_t=bool;
constexpr uint32_t portMAX_DELAY=~0u;
inline SemaphoreHandle_t xSemaphoreCreateMutexStatic(bool* b){*b=false;return b;}
inline void xSemaphoreTake(SemaphoreHandle_t s,uint32_t){assert(!*s);*s=true;} // no recursion
inline void xSemaphoreGive(SemaphoreHandle_t s){assert(*s);*s=false;}
constexpr int MALLOC_CAP_SPIRAM=1,MALLOC_CAP_8BIT=2;
inline void* heap_caps_calloc(size_t n,size_t s,int){return calloc(n,s);}

struct ff_diskio_impl_t {
  DSTATUS (*init)(uint8_t);DSTATUS (*status)(uint8_t);
  DRESULT (*read)(uint8_t,uint8_t*,DWORD,UINT);DRESULT (*write)(uint8_t,const uint8_t*,DWORD,UINT);
  DRESULT (*ioctl)(uint8_t,uint8_t,void*);
};
extern const ff_diskio_impl_t* disk;
inline int ff_diskio_get_drive(uint8_t* d){*d=0;return ESP_OK;}
inline void ff_diskio_register(uint8_t,const ff_diskio_impl_t* i){disk=i;}
inline FRESULT f_mount(FATFS*,const char*,int){return FR_OK;}
inline FRESULT f_mkfs(const char*,int,int,void*,int){return FR_OK;}
inline int esp_vfs_fat_register(const char*,const char*,int,FATFS**){return ESP_OK;}
inline int esp_vfs_fat_unregister_path(const char*){return ESP_OK;}
