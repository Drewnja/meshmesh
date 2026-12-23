#pragma once
#include <stdint.h>
namespace wardrive {
struct Fix {int32_t lat,lon;uint32_t time;bool phone;};
inline unsigned replies=0,rounds=0;
inline bool reply(const Fix&,const uint8_t*,float,float){++replies;return true;}
inline bool round(const Fix&,uint8_t,const uint8_t*,float,float){++rounds;return true;}
struct Settings {uint16_t distance=200,interval=60;};
extern Settings settings;
bool discoveryPosition(int32_t& lat,int32_t& lon,bool& phone);
}
