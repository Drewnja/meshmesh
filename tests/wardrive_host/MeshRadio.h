#pragma once
#include <Arduino.h>
#include "Mm1Packet.h"
// The part of MeshRadio the wardrive log uses.
namespace channels {inline bool isChannel(uint64_t){return true;}}
struct MeshRadio {
 enum AddResult {ChannelAdded,ChannelExists};struct Channel {String name="wardrive";};
 String event;bool dirty=false,occupied=false;float lastSnr=0,lastRssi=0;uint32_t probe=0;
 bool busy() const{return occupied;}static bool clockSet();
 Channel* channel(uint64_t){static Channel c;return &c;}AddResult joinHashtag(const char*,uint64_t* id){*id=7;return ChannelAdded;}
 uint32_t sendProbe(const String&,uint64_t){return ++probe;}String idText(uint64_t id){return String((unsigned long long)id);}
};
extern MeshRadio meshRadio;
