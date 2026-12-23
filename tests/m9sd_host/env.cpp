// The firmware side of tune.cpp: what M9SdCard.cpp needs besides the driver.
#include "M9SdCard.h"
#include "Hardware.h"
#include "Maps.h"
#include "SD.h"
#include <Preferences.h>
#include <string>
FakeCard SD;FakeHardware hardware;
uint32_t esp_random(){return 77;}
uint32_t mapCrc(uint32_t crc,const uint8_t* p,size_t n){while(n--){crc^=*p++;for(int b=0;b<8;b++)crc=(crc>>1)^((crc&1)?0xedb88320:0);}return crc;}
void setSectors(uint32_t n){SD.sectors=n;}
uint32_t saved(const char* key){Preferences p;p.begin("meshmesh-ui",true);return p.getUInt(key,0);}
void forgetAll(){Preferences p;p.begin("meshmesh-ui");p.remove("sd_hs_bad");p.remove("sd_read");}
std::string report(const char* line){return m9sd::command(line).c_str();}
