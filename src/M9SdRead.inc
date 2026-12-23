// M9 only. tools/pio_m9_sd.py inserts this file into a copy of the Arduino SD driver, before its
// FatFs functions. Uses the driver's card table, commands and SPI transaction lock.
// Reads may run faster than writes: CMD6 High Speed moves the card's output to the rising clock edge,
// which leaves a whole period for MISO at 40 MHz. Every command and block carries a CRC (CMD59), and any
// failed read is repeated from the start at a lower clock, so a marginal clock costs time, not data.
#include "M9SdCard.h"
#include <freertos/semphr.h>
#include <soc/spi_struct.h>
#include <esp_heap_caps.h>
DSTATUS ff_sd_initialize(uint8_t pdrv);

namespace {
uint32_t m9LastHz=0,m9Hits=0,m9Misses=0;
bool m9HighSpeed=false; // on, or possibly on: the reply to the switch was lost
bool m9OnlyBase=false,m9Restarting=false;
uint32_t m9Card=0,m9Rollbacks=0;
m9sd::Attempt m9Seen; // how far the latest transfer of this file's code went

// Cache, clocks and their users. Always taken before the SPI transaction, never inside it.
SemaphoreHandle_t m9Mutex(){
  static StaticSemaphore_t storage;
  static SemaphoreHandle_t handle=xSemaphoreCreateMutexStatic(&storage);
  return handle;
}
struct M9Guard {
  M9Guard(){xSemaphoreTake(m9Mutex(),portMAX_DELAY);}
  ~M9Guard(){xSemaphoreGive(m9Mutex());}
};

// Metadata cache. FatFs reads directories and the FAT one sector per command and walks a tile folder
// from its start for every open(). Data reads of whole sectors go past it.
struct M9Line {uint32_t first,used;uint8_t valid,single;}; // single: reading ahead has failed here
constexpr unsigned M9Lines=48,M9LineSectors=8;
M9Line* m9Lines=nullptr;
uint8_t* m9Data=nullptr;
uint32_t m9Clock=0;

void m9DropAll(){if(m9Lines)for(unsigned i=0;i<M9Lines;i++)m9Lines[i].valid=0;}
M9Line* m9Find(uint32_t first){
  if(m9Lines)for(unsigned i=0;i<M9Lines;i++)if(m9Lines[i].valid&&m9Lines[i].first==first)return m9Lines+i;
  return nullptr;
}
void m9Forget(uint32_t sector,uint32_t count){
  if(!m9Lines)return;
  for(unsigned i=0;i<M9Lines;i++)for(unsigned bit=0;bit<M9LineSectors;bit++)
    if(m9Lines[i].first+bit>=sector&&m9Lines[i].first+bit-sector<count)m9Lines[i].valid&=~(1u<<bit);
}

uint32_t m9BusHz(ardu_sdcard_t* card){return spiClockDivToFrequency(spiGetClockDiv(card->spi->bus()));}

// One command without the library's retries and 100 ms pauses.
uint8_t m9Command(ardu_sdcard_t* card,uint8_t cmd,uint32_t arg){
  uint8_t packet[7]={uint8_t(cmd|0x40),uint8_t(arg>>24),uint8_t(arg>>16),uint8_t(arg>>8),uint8_t(arg),0,0xff};
  packet[5]=uint8_t(CRC7((const char*)packet,5)<<1)|1;
  card->spi->writeBytes(packet,cmd==STOP_TRANSMISSION?7:6);
  uint8_t reply=0xff;
  for(int i=0;i<9&&(reply&0x80);i++)reply=card->spi->transfer(0xff);
  if(cmd!=STOP_TRANSMISSION)m9Seen.reply=reply;
  return reply;
}

// 512 bytes through the controller's 64-byte buffer. The next portion shifts in while the previous one
// is checked and stored, so CRC-16 and PSRAM cost no bus time.
// Media: the card itself reports a bad sector (error token 0000xxxx). The clock is not to blame.
enum class M9Read:uint8_t {Ok,Bus,Media};
__attribute__((optimize("O2"))) M9Read m9Block(ardu_sdcard_t* card,uint8_t* out){
  uint8_t token;
  const uint32_t started=millis();
  do token=card->spi->transfer(0xff);while(token==0xff&&millis()-started<150);
  m9Seen.token=token;
  if(token!=0xfe)return token&&token<16?M9Read::Media:M9Read::Bus;
  auto& bus=GPSPI2; // SPI of the M9, as in PanelDma.inc
  bus.ms_dlen.ms_data_bitlen=511;
  auto start=[&bus]{
    for(int i=0;i<16;i++)bus.data_buf[i]=0xffffffff; // MOSI stays high: no command for the card
    bus.cmd.update=1;
    while(bus.cmd.update);
    bus.cmd.usr=1;
  };
  uint32_t words[16];
  uint16_t crc=0;
  start();
  for(int part=0;part<8;part++){
    while(bus.cmd.usr);
    for(int i=0;i<16;i++)words[i]=bus.data_buf[i];
    if(part<7)start();
    const uint8_t* bytes=(const uint8_t*)words;
    for(int i=0;i<64;i++){ // CRC-16/XMODEM
      uint8_t x=uint8_t(crc>>8)^bytes[i];
      x^=x>>4;
      crc=uint16_t(crc<<8)^uint16_t(x<<12)^uint16_t(x<<5)^x;
    }
    memcpy(out,words,64);out+=64;
  }
  return card->spi->transfer16(0xffff)==crc?M9Read::Ok:M9Read::Bus;
}

void m9Release(ardu_sdcard_t* card){
  digitalWrite(card->ssPin,HIGH);
  card->spi->transfer(0xff); // the card lets MISO go on a clock after CS; the LR1110 shares it
}

M9Read m9Run(uint8_t pdrv,uint8_t* out,uint32_t sector,unsigned count,int wait=500){
  auto* card=s_cards[pdrv];
  M9Read result=M9Read::Bus;
  digitalWrite(card->ssPin,LOW);
  if(sdWait(pdrv,wait)){
    const bool many=count>1;
    if(!m9Command(card,many?READ_BLOCK_MULTIPLE:READ_BLOCK_SINGLE,card->type==CARD_SDHC?sector:sector<<9)){
      do{result=m9Block(card,out);out+=512;}while(result==M9Read::Ok&&--count);
      if(many&&m9Command(card,STOP_TRANSMISSION,0)&&result==M9Read::Ok)result=M9Read::Bus;
    }
  }
  m9Release(card);
  return result;
}

// After a failed fast read the card may still be sending. An idle card refuses CMD12, which is harmless.
void m9Abort(uint8_t pdrv,int wait=500){
  auto* card=s_cards[pdrv];
  AcquireSPI lock(card);
  digitalWrite(card->ssPin,LOW);
  m9Command(card,STOP_TRANSMISSION,0);
  sdWait(pdrv,wait);
  m9Release(card);
}

int m9Drive(){for(int i=0;i<FF_VOLUMES;i++)if(s_cards[i])return i;return -1;}

// A register or a CMD6 status: one attempt, no change of the clock.
bool m9Register(uint8_t pdrv,uint8_t cmd,uint32_t arg,uint8_t* out,unsigned size){
  auto* card=s_cards[pdrv];
  bool ok=false;
  digitalWrite(card->ssPin,LOW);
  if(sdWait(pdrv,100)&&!m9Command(card,cmd,arg)){
    uint8_t token;
    const uint32_t started=millis();
    do token=card->spi->transfer(0xff);while(token==0xff&&millis()-started<100);
    m9Seen.token=token;
    if(token==0xfe){
      card->spi->transferBytes(nullptr,out,size);
      ok=card->spi->transfer16(0xffff)==CRC16((const char*)out,size);
    }
    // The rest of a reply that was not understood must not meet the next command.
    if(!ok)for(int i=0;i<96;i++)card->spi->transfer(0xff);
  }
  m9Release(card); // the new timing starts within 8 clocks
  return ok;
}
// 64 status bytes of CMD6. The first bit of the reply is bit 511.
bool m9Function(uint8_t pdrv,uint32_t arg,uint8_t* status){return m9Register(pdrv,SEND_SWITCH_FUNC,arg,status,64);}
// Number of the card itself, from its CID. 0: not read.
uint32_t m9Identity(uint8_t pdrv){
  uint8_t cid[16];
  if(!m9Register(pdrv,10,0,cid,16))return 0; // the library's SEND_CID is CMD2, which SPI does not have
  uint32_t v=2166136261u;
  for(uint8_t b:cid)v=(v^b)*16777619u;
  return v?v:1;
}

// Starts the same card again (CMD0 returns it to default speed). FatFs does not notice: the mount and the
// open files stay, and every finished write is already on the card.
bool m9Restart(uint8_t pdrv){
  auto* card=s_cards[pdrv];
  const uint32_t known=m9Card;
  if(!known)return false;
  const auto sectors=card->sectors;
  const int hz=card->frequency;
  for(int i=0;i<2;i++){
    m9Restarting=true;
    const bool ok=!ff_sd_initialize(pdrv)&&card->type!=CARD_UNKNOWN;
    m9Restarting=false;
    if(!ok)continue;
    if(card->supports_crc)card->frequency=hz;
    AcquireSPI lock(card,4000000);
    const uint32_t now=m9Identity(pdrv);
    if(card->sectors==sectors&&now==known){m9Card=known;return true;}
    if(now&&now!=known)break; // another card: only a new mount may use it
  }
  card->status|=STA_NOINIT;
  return false;
}
// Leaves High Speed for certain: CMD6 and a status that says so, otherwise a restart of the card.
bool m9Default(uint8_t pdrv,bool restart){
  auto* card=s_cards[pdrv];
  m9FastHz=0;m9DropAll();
  if(!m9HighSpeed&&!restart)return true;
  if(!restart){
    AcquireSPI lock(card,4000000);
    uint8_t status[64];
    m9Function(pdrv,0x80fffff0,status); // this reply may still come with the old timing
    if(m9Function(pdrv,0x00ffffff,status)&&!(status[16]&15)){m9HighSpeed=false;return true;}
  }
  return m9Restart(pdrv); // m9Reset() clears the flag
}
// The last resort of a failed transfer. A card that has stopped answering is left to a new mount.
bool m9Rollback(uint8_t pdrv){
  if(!m9HighSpeed||(s_cards[pdrv]->status&STA_NOINIT))return false;
  ++m9Rollbacks;
  return m9Default(pdrv,false);
}

bool m9Write(uint8_t pdrv,const uint8_t* buffer,uint32_t sector,unsigned count){
  auto* card=s_cards[pdrv];
  if(count>1){
    AcquireSPI lock(card);
    if(sdWriteSectors(pdrv,(const char*)buffer,sector,count))return true;
    m9Slow(card);
  }
  AcquireSPI lock(card);
  for(unsigned i=0;i<count;i++)if(!sdWriteSector(pdrv,(const char*)buffer+512*i,sector+i)){m9Slow(card);return false;}
  return true;
}

// Reads from the card itself. Repeats the whole request at every lower clock before reporting an error.
// A bad sector is asked for again at the write clock only, and lowers nothing.
bool m9Fetch(uint8_t pdrv,uint8_t* out,uint32_t sector,unsigned count){
  auto* card=s_cards[pdrv];
  bool media=false;
  while(m9FastHz&&!m9OnlyBase){
    M9Read result;
    {
      AcquireSPI lock(card,m9FastHz);
      m9LastHz=m9BusHz(card);
      result=m9Run(pdrv,out,sector,count);
    }
    if(result==M9Read::Ok)return true;
    if(result==M9Read::Media){media=true;m9Abort(pdrv);break;}
    m9FastHz=m9FastHz>m9sd::Medium?m9sd::Medium:m9FastHz>m9sd::Base?m9sd::Base:0;
    ++m9Errors;
    m9Abort(pdrv);
  }
  for(;;){
    const int hz=card->frequency;
    {
      AcquireSPI lock(card);
      m9LastHz=m9BusHz(card);
      if(count>1?sdReadSectors(pdrv,(char*)out,sector,count):sdReadSector(pdrv,(char*)out,sector))return true;
    }
    if(card->status&STA_NOINIT)return false; // no card
    if(card->frequency>=hz&&(media||!m9Rollback(pdrv)))return false; // neither a slower clock nor a mode to leave
  }
}

// Sectors nobody has asked for: one attempt, and a failure changes no clock.
bool m9Ahead(uint8_t pdrv,uint8_t* out,uint32_t sector,unsigned count){
  auto* card=s_cards[pdrv];
  {
    AcquireSPI lock(card,m9FastHz);
    m9LastHz=m9BusHz(card);
    if(m9Run(pdrv,out,sector,count)==M9Read::Ok)return true;
  }
  m9Abort(pdrv);
  return false;
}

bool m9Cached(uint8_t pdrv,uint8_t* out,uint32_t sector){
  if(!m9Lines){
    static bool tried=false;
    if(!tried){
      tried=true;
      auto* memory=(uint8_t*)heap_caps_calloc(1,M9Lines*(M9LineSectors*512+sizeof(M9Line)),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
      if(memory){m9Data=memory;m9Lines=(M9Line*)(memory+M9Lines*M9LineSectors*512);}
    }
    if(!m9Lines)return m9Fetch(pdrv,out,sector,1);
  }
  const unsigned bit=sector%M9LineSectors;
  const uint32_t first=sector-bit;
  M9Line* line=m9Find(first);
  if(line&&(line->valid&(1u<<bit))){
    line->used=++m9Clock;++m9Hits;
    memcpy(out,m9Data+((line-m9Lines)*M9LineSectors+bit)*512,512);
    return true;
  }
  ++m9Misses;
  // Two neighbours in a row: a directory or FAT walk. Fetch the rest of the line with one command.
  M9Line* before=bit?line:m9Find(first-M9LineSectors);
  const bool walk=sector&&before&&(before->valid&(1u<<((bit+M9LineSectors-1)%M9LineSectors)));
  // The library's own read code (m9FastHz 0) has no single attempt: it repeats and lowers the clock.
  unsigned count=walk&&m9FastHz&&!m9OnlyBase&&!(line&&line->single)?M9LineSectors-bit:1;
  const uint32_t end=s_cards[pdrv]->sectors;
  if(count>1&&end&&sector+count>end)count=1;
  if(!line){
    line=m9Lines;
    for(unsigned i=0;i<M9Lines;i++){
      if(!m9Lines[i].valid){line=m9Lines+i;break;}
      if(int32_t(m9Lines[i].used-line->used)<0)line=m9Lines+i;
    }
    line->first=first;line->valid=line->single=0;
  }
  line->used=++m9Clock;
  uint8_t* data=m9Data+((line-m9Lines)*M9LineSectors+bit)*512;
  auto mask=[&]{return uint8_t(((1u<<count)-1)<<bit);};
  line->valid&=~mask();
  if(count>1&&!m9Ahead(pdrv,data,sector,count)){count=1;line->single=1;}
  if(count==1&&!m9Fetch(pdrv,data,sector,1))return false;
  line->valid|=mask();
  memcpy(out,data,512);
  return true;
}

// A new initialization returns the card to default speed and may mean another card.
void m9Reset(){m9FastHz=0;m9HighSpeed=false;m9Card=0;m9DropAll();}
}

namespace m9sd {
Stats stats(){
  Stats s;
  const int drive=m9Drive();
  if(drive<0)return s;
  s.writeHz=s_cards[drive]->frequency;
  s.readHz=m9FastHz?m9FastHz:s.writeHz;
  s.lastHz=m9LastHz;s.errors=m9Errors;s.hits=m9Hits;s.misses=m9Misses;s.highSpeed=m9HighSpeed;
  s.card=m9Card;s.rollbacks=m9Rollbacks;
  return s;
}
void setBase(uint32_t hz){
  M9Guard guard;
  const int drive=m9Drive();
  // Without a block CRC a damaged write would be reported as done: such a card stays at the driver's 4 MHz.
  if(drive>=0)s_cards[drive]->frequency=min(hz,s_cards[drive]->supports_crc?Base:Slow);
  m9FastHz=0;
  m9DropAll();
}
void setFast(uint32_t hz){
  M9Guard guard;
  const int drive=m9Drive();
  m9Errors=0;
  // Without a block CRC a wrong bit would pass for data.
  const bool allowed=drive>=0&&s_cards[drive]->supports_crc&&uint32_t(s_cards[drive]->frequency)>=Base&&(hz<=Base||m9HighSpeed);
  m9FastHz=allowed?hz:0;
  m9DropAll(); // nothing read at a rejected clock may reach FatFs later
}
void forceBase(bool on){M9Guard guard;m9OnlyBase=on;}
bool read(uint8_t* out,uint32_t sector,unsigned count){
  M9Guard guard;
  const int drive=m9Drive();
  return drive>=0&&!(s_cards[drive]->status&STA_NOINIT)&&m9Fetch(drive,out,sector,count);
}
bool readCached(uint8_t* out,uint32_t sector){
  M9Guard guard;
  const int drive=m9Drive();
  return drive>=0&&!(s_cards[drive]->status&STA_NOINIT)&&m9Cached(drive,out,sector);
}
Attempt attempt(uint8_t* out,uint32_t sector,unsigned count,uint32_t hz){
  M9Guard guard;
  const int drive=m9Drive();
  m9Seen=Attempt();
  m9Seen.highSpeed=m9HighSpeed;
  if(drive<0||(s_cards[drive]->status&STA_NOINIT))return m9Seen;
  M9Read result;
  {
    AcquireSPI lock(s_cards[drive],hz);
    m9LastHz=m9Seen.hz=m9BusHz(s_cards[drive]);
    result=m9Run(drive,out,sector,count,50);
  }
  const Attempt seen=m9Seen;
  if(result!=M9Read::Ok)m9Abort(drive,50);
  m9Seen=seen;
  m9Seen.result=result==M9Read::Ok?Attempt::Good:seen.reply==0xff?Attempt::Silent:seen.reply?Attempt::Refusal:
    result==M9Read::Media?Attempt::Media:seen.token==0xff?Attempt::NoData:seen.token==0xfe?Attempt::BadCrc:Attempt::BadToken;
  return m9Seen;
}
uint32_t identify(){
  M9Guard guard;
  const int drive=m9Drive();
  if(drive<0||(s_cards[drive]->status&STA_NOINIT))return 0;
  AcquireSPI lock(s_cards[drive]);
  return m9Card=m9Identity(drive);
}
bool defaultSpeed(bool restart){
  M9Guard guard;
  const int drive=m9Drive();
  return drive>=0&&!(s_cards[drive]->status&STA_NOINIT)&&m9Default(drive,restart);
}
Switch switchHighSpeed(){
  M9Guard guard;
  const int drive=m9Drive();
  if(drive<0)return Unsupported;
  auto* card=s_cards[drive];
  if(m9HighSpeed)return HighSpeed;
  if(!card->supports_crc||card->type==CARD_MMC||(card->status&STA_NOINIT))return Unsupported;
  AcquireSPI lock(card);
  // Command class 10 of the CSD: cards of version 1.0 have no CMD6.
  uint8_t csd[16];
  if(!m9Register(drive,SEND_CSD,0,csd,16)||!(csd[4]&0x40))return Unsupported;
  if(!m9Card)return Unsupported; // a restart could not tell it from another card
  uint8_t status[64];
  // Ask first (mode 0). Function 1 of group 1: bit 401 supported, bits 379:376 selected, bit 273 busy.
  // The other groups keep their setting (0xF).
  if(!m9Function(drive,0x00fffff1,status)||!(status[13]&2)||(status[16]&15)!=1||(status[17]==1&&(status[29]&2)))return Unsupported;
  // Selecting the same function twice is harmless, so a lost reply is asked for again.
  bool answered=false;
  m9HighSpeed=true;
  for(int i=0;i<3&&!answered;i++)answered=m9Function(drive,0x80fffff1,status);
  if(!answered)return Unknown;
  if((status[16]&15)!=1){m9HighSpeed=false;return Unsupported;} // refused: the card stays in default speed
  return HighSpeed;
}
}
