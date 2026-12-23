#pragma once
#include <stdint.h>
namespace coverage {
inline bool refuse=false;inline uint32_t trip=0,begun=0,stopped=0,forgotten=0;
inline bool begin(uint32_t id){if(refuse||trip)return false;trip=id;begun++;return true;}
inline void stop(){if(trip)stopped++;trip=0;}
inline void flush(){}
inline bool recording(){return trip;}
inline bool forget(uint32_t id){if(refuse)return false;forgotten=id;return true;}
}
