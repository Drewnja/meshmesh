#!/bin/sh
# Write replies of the M9 SD driver (tools/pio_m9_sd.py). The whole driver: tests/m9sd_host/run.sh.
set -eu
cd "$(dirname "$0")/../.."
sd=${SD_LIBRARY:-$HOME/.platformio/packages/framework-arduinoespressif32/libraries/SD/src}
test -s "$sd/sd_diskio.cpp" || { echo "Install the PlatformIO packages first" >&2; exit 1; }
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
driver=$tmp/driver.cpp
python3 tools/pio_m9_sd.py "$sd/sd_diskio.cpp" "$driver"
{
cat <<'CPP'
#include <cassert>
#include <cstddef>
#include <cstdint>
struct ardu_sdcard_t {int type,status,frequency;} card,*s_cards[]={&card};
using DRESULT=int;using UINT=unsigned;using DWORD=unsigned;
enum {STA_NOINIT=1,STA_PROTECT=2,RES_OK=0,RES_NOTRDY,RES_WRPRT,RES_ERROR};
enum {WRITE_BLOCK_MULTIPLE,CARD_MMC=2,SET_WR_BLK_ERASE_COUNT,STOP_TRANSMISSION};
int active;
struct AcquireSPI {
  AcquireSPI(ardu_sdcard_t*){assert(!active);active++;}
  ~AcquireSPI(){active--;}
};
struct M9Guard {};
int forgotten;
void m9Forget(int,int count){forgotten+=count;}
void m9Slow(ardu_sdcard_t* c){c->frequency=4000000;}
bool m9Rollback(int){return false;}
bool sdWait(int,int){return true;}
void sdStop(int){}
enum {WRITE_BLOCK_SINGLE,CARD_SDHC,SEND_STATUS};
int calls,reply,status,multi;
bool sdSelectCard(int){return true;}
void sdDeselectCard(int){}
int sdCommand(int,int,int,void*){return 0;}
int sdWriteBytes(int,const char*,int token){++calls;return token==0xFC?multi:reply;}
int sdTransaction(int,int,int,unsigned* p){if(p)*p=status;return 0;}
CPP
sed -n '/^bool sdWriteSector(/,/^}/p; /^bool sdWriteSectors(/,/^}/p; /^bool m9Write(/,/^}/p; /^DRESULT ff_sd_write(/,/^}/p' "$driver"
cat <<'CPP'
int main(){
  for(reply=0;reply<32;++reply){
    calls=0;
    assert(sdWriteSector(0,nullptr,0)==(reply==5));
    assert(calls==(reply==11?3:1));
  }
  uint8_t bytes[1024]={};
  for(multi=0;multi<32;++multi){
    card.frequency=20000000;calls=0;reply=5;forgotten=0;
    assert(ff_sd_write(0,bytes,1,2)==RES_OK&&forgotten==2);
    assert(card.frequency==(multi==5?20000000:4000000));
    assert(calls==(multi==5?2:3));
  }
  multi=11;reply=11;calls=0;
  assert(ff_sd_write(0,bytes,1,2)==RES_ERROR && calls==4);
  reply=5;status=1;
  assert(!sdWriteSector(0,nullptr,0));
}
CPP
} > "$tmp/test.cpp"
c++ -std=c++17 "$tmp/test.cpp" -o "$tmp/test"
"$tmp/test"
echo 'SD single/multi-sector responses: PASS'
