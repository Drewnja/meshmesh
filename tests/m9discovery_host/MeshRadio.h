#pragma once
#include <Arduino.h>
// The part of MeshRadio the discovery uses: one queued packet, sent or failed by the test.
struct MeshRadio {
 bool ready=true,held=false,dirty=false,occupied=false,accept=true,onAir=false,clock=true;
 int16_t radioError=0;float lastSnr=0,lastRssi=0;uint8_t key[32]={};
 bool queued=false;uint32_t queuedTag=0;unsigned sends=0;
 bool busy() const{return occupied||queued||onAir;}
 static bool clockSet();
 const uint8_t* nodeKey() const{return key;}
 uint32_t replyMs=250;uint32_t discoveryReplyMs(){return replyMs;}
 bool sendDiscovery(uint32_t tag){if(!accept)return false;queued=true;queuedTag=tag;sends++;return true;}
 bool cancelDiscovery(uint32_t tag){if(!queued||queuedTag!=tag)return false;queued=false;return true;}
};
extern MeshRadio meshRadio;
