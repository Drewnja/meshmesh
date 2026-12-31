#pragma once
#include <Arduino.h>
#include "Board.h"
// Repeaters and rooms of the mesh from this node's screen and web page (src/Remote.inc in MeshRadio.cpp): login,
// status, CLI commands and path trace, as the MeshCore apps do. Room posts arrive in the chat history as the
// room's conversation; posting is an ordinary message to the room. Passwords that logged in are kept
// (/meshmesh/remote.bin) and used again; an empty password is the guest login.
namespace mesh {class Packet;}
namespace remote {
#if defined(MM_BOARD_M9)
constexpr uint8_t Attempts=3;
struct TxWait {
  const mesh::Packet* queued=nullptr; // owned by the MeshCore pool
  uint32_t window=0;
};
#endif
enum State:uint8_t {Idle,Waiting,Done,Refused,Silent}; // Refused: login only (a wrong password gets no answer: Silent)
struct Session {
  uint64_t id=0;
  State login=Idle,status=Idle,command=Idle;bool admin=false;uint32_t loginAt=0,statusAt=0,commandAt=0,due=0;
  // The last status: battery mV, uptime s, packets, airtime s, queue, noise floor and last RSSI dBm, SNR x4, room posts.
  uint16_t battery=0,queue=0,posted=0;int16_t noise=0,rssi=0,snr=0;uint32_t uptime=0,received=0,sent=0,airtime=0;bool room=false;
  char reply[3][81]={};uint8_t replies=0; // the last CLI replies, newest first
  char password[16]={}; // the one tried last: saved when the login succeeds
#if defined(MM_BOARD_M9)
  TxWait tx;
  uint32_t statusTags[Attempts]={};
  uint8_t loginTries=0;bool probing=false;
#endif
  uint8_t statusTries=0; // a lost status answer is asked once more, as the MeshCore apps do
};
#if defined(MM_BOARD_M9)
constexpr uint8_t TraceChainMax=12;
struct Probe {
  TxWait tx;
  State state=Idle;
  uint8_t tries=0;
  uint32_t due=0,tags[Attempts]={};
  int match(uint32_t tag)const{
    for(unsigned i=0;i<tries;i++)if(tags[i]==tag)return i;
    return -1;
  }
};
// TRACE carries 1, 2 or 4 bytes per hop, followed on the return by one SNR per hop.
struct ManualTrace:Probe {
  uint32_t started[Attempts]={},elapsed=0;
  uint8_t hops=0,size=1,hashes[(2*TraceChainMax-1)*4]={};
  int8_t snr[2*TraceChainMax]={};
};
struct Trace:ManualTrace {uint64_t id=0;};
bool keeps(const uint8_t* key);
void txFinished(const mesh::Packet* packet,bool sent);
void cancelPending();
#else
// A path trace through the repeaters of the route and back: each hop's 1-byte hash and the SNR it heard (x4);
// the last value is this node's reception.
struct Trace {uint64_t id=0;State state=Idle;uint32_t at=0,tag=0,due=0;uint8_t hops=0,hashes[16]={};int8_t snr[17]={};};
#endif
constexpr unsigned MaxSessions=3;
inline void traceHash(const Trace& tr,unsigned hop,char (&text)[9]){
#if defined(MM_BOARD_M9)
  unsigned size=tr.size;
#else
  unsigned size=1;
#endif
  for(unsigned i=0;i<size;i++)snprintf(text+2*i,3,"%02X",tr.hashes[hop*size+i]);
}
extern Session sessions[MaxSessions];extern Trace trace;
Session* find(uint64_t id);
bool login(uint64_t id,const String& password,bool useSaved=true); // useSaved: an empty password takes the saved one
bool status(uint64_t id);
#if defined(MM_BOARD_M9)
struct DiscoveryPath {
  uint8_t length=0,hashes[64]={}; // MeshCore encoded length (hash size and count)
};
struct Discovery:Probe {
  uint64_t id=0;
  DiscoveryPath outbound,inbound;
};
extern ManualTrace manualTrace;
extern Discovery discovery;
bool traceRoute(const uint8_t* hashes,uint8_t hops,uint8_t size);
bool discoverPath(uint64_t id);
#endif
bool command(uint64_t id,const String& line); // admin only
bool traceTo(uint64_t id);
bool traceable(uint64_t id); // a route through repeaters, or a repeater itself
bool saved(uint64_t id);     // a password that logged in is kept
void tick();                 // answers that do not come
String json();               // "remote" over USB and the web page
String usbCommand(const String& line); // "remote ..." USB commands
}
