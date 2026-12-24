#pragma once
#include <Arduino.h>
#include "Board.h"

// M9: the lasting catalogue of every node this device has heard (docs/m9-messenger.md). MeshCore keeps
// MAX_CONTACTS active contacts and overwrites the one heard longest ago; the catalogue keeps the rest on the SD
// card, so they stay on the map and can be made active again. Everything here runs in the app loop, like all other
// SD users; the files are read and written in small steps by tick().
#if defined(MM_BOARD_M9)
#define MM_NODEBOOK 1
namespace nodebook {
constexpr unsigned Max=4096;        // on the SD card: 128 bytes of PSRAM each, taken in blocks as the list grows
constexpr unsigned MaxInternal=512; // without a card: the internal storage
constexpr uint8_t NoPath=255;

// One node. The same 128 bytes in RAM and in the files (little endian, CRC-32 of the bytes before it).
struct Node {
 uint8_t key[32]={};
 char name[32]={};
 uint8_t path[24]={};               // the outgoing route; longer routes are not kept (pathLength 255)
 int32_t lat=0,lon=0;               // degrees x 1e6; both 0: not shared
 uint32_t seen=0;                   // last heard, our clock (UTC); 0: unknown
 uint32_t advert=0;                 // time of its last advert, its own clock
 uint32_t first=0;                  // first heard, our clock; 0: unknown
 uint32_t rev=0;                    // grows with every saved change: the newest record of a key wins
 int16_t rssi=0;int8_t snr=0;       // last packet heard; SNR in quarter dB, valid with FlagSignal
 uint8_t type=0,hops=255,pathLength=NoPath,flags=0;
 uint8_t kind=0;                    // file record kind; in RAM: Live or Deleted, 0 - a free slot
 uint32_t spare=0;
 uint32_t crc=0;
 uint64_t id() const{uint64_t n=0;for(unsigned i=0;i<8;i++)n=n<<8|key[i];return n;} // Peer::id of the same node
 bool positioned() const;           // a position the map can show
};
static_assert(sizeof(Node)==128,"node record");
enum:uint8_t {FlagSignal=1,FlagFavorite=2};

void begin();
// Loads, saves and compacts in steps of 2 KB. quiet: false holds the storage back (a packet is on air).
void tick(bool quiet=true);
void flush();                       // all unsaved changes now: power off, restart

// Reading. A slot index stays with its node until that node is deleted, so an index is a safe cursor for a long
// listing: for(i=0;i<slots();i++)if(const Node* n=at(i)). Pointers are valid until the next change or tick().
unsigned slots();
const Node* at(unsigned slot);      // nullptr: a free slot
const Node* find(uint64_t id);
const Node* find(const uint8_t key[32]);
int liveSlot(uint64_t id);
bool persisted(const uint8_t key[32]); // backed by a committed record, not just a pending RAM update
// Full list of people and rooms sharing the one-byte MeshCore sender prefix.
// A single synchronous packet dispatch owns the returned slot indices.
unsigned senders(uint8_t prefix,uint16_t*& indices);
unsigned count();
uint32_t revision();                // changes with any visible change
// Repeaters and rooms whose key starts with this hash; `first`: one of them.
unsigned match(const uint8_t* hash,uint8_t size,const Node** first=nullptr);

// Changes.
struct Heard {bool now=false;float rssi=0,snr=0;uint8_t hops=255;};
// A contact as MeshCore holds it. An older advert than the known one does not replace name and position; an
// unknown route (255) keeps the stored one. false: not kept (bad data or no memory).
bool note(const uint8_t key[32],const char* name,uint8_t type,uint32_t advert,int32_t lat,int32_t lon,
          uint8_t pathLength,const uint8_t* path,const Heard& heard);
bool toggleFavorite(uint64_t id);
void resetPath(const uint8_t key[32]);
bool forget(uint64_t id);           // only when the user asks to delete the node

struct Status {
 bool loading=false,saving=false,card=false,failed=false; // failed: the last write did not succeed, it is repeated
 unsigned nodes=0,unsaved=0,dropped=0,damaged=0;          // dropped: replaced because the list is full
};
Status status();

// Map geometry: the Mercator world as 32-bit turns, so differences wrap at the 180th meridian by themselves.
struct Spot {uint32_t x=0,y=0;};
Spot spot(double lat,double lon);
const Spot* spotAt(unsigned slot);  // nullptr: free slot or no position
}
#else
#define MM_NODEBOOK 0
#endif
