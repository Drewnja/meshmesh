#pragma once
#include <Arduino.h>
#include "Board.h"
#if defined(MM_BOARD_M9)
// M9 microSD: read clock, card check and the benchmark. The first block is implemented inside the
// patched Arduino driver (src/M9SdRead.inc, tools/pio_m9_sd.py), the rest in src/M9SdCard.cpp.
// Writes never run above Base. Reads above it need a High Speed card (CMD6) and a passed check.
namespace m9sd {
constexpr uint32_t Fast=40000000,Medium=26666666,Base=20000000,Slow=4000000;

struct Stats {
  uint32_t lastHz=0;           // SPI divider of the latest data read, as the controller had it
  uint32_t readHz=0,writeHz=0; // clocks of the next transactions
  uint32_t errors=0;           // lowered clocks since the last check
  uint32_t hits=0,misses=0;    // sector cache
  bool highSpeed=false;        // on, or possibly on
  uint32_t card=0;             // hash of the card's own number (never leaves the device)
  uint32_t rollbacks=0;        // failed transfers that ended High Speed
};
// One read without repeats or a change of the clock: what the card answered.
struct Attempt {
  enum Result:uint8_t {None,Good,Silent,Refusal,NoData,BadToken,BadCrc,Media,Mismatch};
  Result result=None;
  bool highSpeed=false;
  uint8_t reply=0xff,token=0xff; // R1 and the data token as received
  uint32_t hz=0;
};
enum Switch:uint8_t {Unsupported,HighSpeed,Unknown};

#if defined(ARDUINO_ARCH_ESP32)
Stats stats();
uint32_t identify();           // reads the card's number; needed before High Speed, 0: failed
Attempt attempt(uint8_t* out,uint32_t sector,unsigned count,uint32_t hz);
Switch switchHighSpeed();      // Unknown: the reply was lost, the card may be in either mode
// Leaves High Speed by CMD6, or by a restart of the card when CMD6 does not confirm it (or restart is set).
// The mount and open files stay. false: the card did not come back, or it is another one.
bool defaultSpeed(bool restart);
void setFast(uint32_t hz);     // 0: read at the write clock with the library code
void setBase(uint32_t hz);     // write clock, also for reads after setFast(0)
void forceBase(bool on);       // control reads of the checks
bool read(uint8_t* out,uint32_t sector,unsigned count); // whole sectors, no cache
bool readCached(uint8_t* out,uint32_t sector);
#endif

// Highest read clock the owner allows: Fast (automatic), Medium, Base (when nothing was chosen) or Slow (writes too).
uint32_t limit();
#if defined(ARDUINO_ARCH_ESP32)
// Raises the clock step by step up to the limit and compares the same sectors at each step.
// A card that did not read in High Speed is remembered and not switched again, unless retry is set.
// false: the card did not read back the same data. The caller remounts it or falls back to Slow.
bool tune(uint32_t cap,bool retry=false);
void begin();                  // before the mount: the saved limit
void clean();                  // after it: a test file left by a power cut
#endif
// Checks the card again at the new limit and saves the choice. ~0.2 s, reads only.
enum Applied:uint8_t {Refused,Lowered,Accepted}; // Lowered: saved, but the card works below the limit
Applied setLimit(uint32_t cap);

enum Phase:uint8_t {Idle,Writing,Reading,Checking,Comparing,Done,Cancelled,Failed};
enum Fault:uint8_t {NoFault,NoCard,NoSpace,NoMemory,CardError,WrongData};
struct Bench {
  Phase phase=Idle;
  Fault fault=NoFault;
  bool raw=false;              // read-only sector comparison instead of the file test
  uint32_t size=0,done=0;      // bytes of the current phase
  float write=0,read=0,check=0;// MB/s (10^6), card time only; check: control read at Base with comparison
  uint32_t errors=0,readHz=0,checkHz=0;
  bool leftover=false;         // the test file could not be removed; the next start tries again
};
const Bench& bench();
inline bool running(){auto p=bench().phase;return p>=Writing&&p<=Comparing;}
// File test: a new uniquely named file, removed at the end, on cancel, on error or at the next start.
bool startBench();
bool startRaw();               // compares raw sectors at Base and at the read clock, writes nothing
void cancel();
void tick();                   // one bounded step; called by Maps::tick()
String command(const String& line); // "sd", "sd bench|test|stop", "sd speed auto|26|20|4"

#if !defined(ARDUINO_ARCH_ESP32)
// Host preview: a plausible card without any hardware.
inline uint32_t& hostLimit(){static uint32_t v=Base;return v;}
inline Bench& hostBench(){static Bench b;return b;}
inline Stats stats(){Stats s;s.highSpeed=hostLimit()>Base;s.readHz=s.lastHz=hostLimit();s.writeHz=min(hostLimit(),Base);return s;}
inline uint32_t limit(){return hostLimit();}
inline Applied setLimit(uint32_t cap){hostLimit()=cap;return Accepted;}
inline const Bench& bench(){return hostBench();}
inline bool startBench(){auto& b=hostBench();b=Bench();b.phase=Writing;b.size=4194304;return true;}
inline bool startRaw(){return false;}
inline void cancel(){if(running())hostBench().phase=Cancelled;}
inline void tick(){
  auto& b=hostBench();if(!running())return;
  if(b.phase==Writing)b.write=1.42f;else if(b.phase==Reading)b.read=3.1f;else b.check=1.86f;
  b.done+=65536;if(b.done<b.size)return;
  if(b.phase!=Checking)b.done=0;
  b.phase=b.phase==Writing?Reading:b.phase==Reading?Checking:Done;
  b.readHz=stats().readHz;b.checkHz=stats().writeHz;
}
inline String command(const String&){return "ERR SD";}
#endif
}
#endif
