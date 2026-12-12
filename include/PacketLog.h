// Port of BasOnTech/meshcore-murmur-firmware 599bb0c and bd930ac (MIT).
#pragma once
#include <Arduino.h>
namespace mesh {
class Packet;
}
// Packet log: the last 64 packets this board received or sent (relays included), in RAM. Each entry keeps the
// MeshCore payload and route type, the hops and the first path hashes, SNR/RSSI of a received one, its length
// and who it is about where that can be told: an advert's name, one of our channels, a contact by its hash.
// Fed by MeshCore's logRx/logTx hooks (MeshRadio.cpp, MeshServer.cpp). Not saved.
namespace packetlog {
constexpr unsigned Max = 64;
// MeshCore's payload types (Packet.h PAYLOAD_TYPE_*) and route types, for the screens.
enum Type : uint8_t { Req, Resp, Msg, Ack, Advert, Chan, ChanData, Anon, Path, Trace, Multi, Ctrl, Raw = 15 };
enum Route : uint8_t { TransportFlood, Flood, Direct, TransportDirect };
struct Entry {
  uint32_t at = 0;   // millis()
  uint32_t epoch = 0; // Unix time; 0: the clock was not set ("unix" is a macro on Linux GCC)
  uint8_t type = 0, route = 0, hops = 0, hashSize = 1, len = 0;
  bool tx = false, toUs = false;
  int8_t snr4 = 0;   // SNR × 4
  int16_t rssi = 0;
  uint8_t path[6] = {}; // the first path bytes (a TRACE's: the SNR × 4 each repeater heard it with)
  char who[17] = {};
  // What can be read of the payload, by type: an advert is signed, not encrypted; a trace carries its route and
  // the SNR at each hop; a direct packet starts with the destination's and the sender's first key byte.
  struct Advert {
    uint8_t kind;      // ADV_TYPE_*: 1 chat, 2 repeater, 3 room, 4 sensor
    bool position;
    uint8_t key[4];    // the first bytes of the public key
    uint32_t time;     // the advert's own timestamp
    int32_t lat, lon;  // × 1e6
  };
  struct Trace {
    uint8_t hops, hashSize; // the route's repeaters and bytes per hash
    uint8_t hash[8];        // each repeater's first hash byte
  };
  struct Direct {
    uint8_t to, from;
  };
  union {
    Advert advert;
    Trace trace;
    Direct direct;
  } d = {};
};
void add(const mesh::Packet* p, int len, bool tx, float snr, float rssi);
unsigned count();
const Entry& at(unsigned i); // 0 = the newest
uint32_t total();             // since boot
const char* typeName(uint8_t type); // "ADVERT", "MSG", "CHAN"...
inline bool flood(const Entry& e) { return e.route == Flood || e.route == TransportFlood; }
inline bool scoped(const Entry& e) { return e.route == TransportFlood || e.route == TransportDirect; } // a region's transport code
#if defined(MM_UI_PREVIEW)
void demo(); // the preview: a few minutes of made-up traffic
#endif
String json(unsigned max = Max);
}
