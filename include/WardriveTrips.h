#pragma once
#include "Wardrive.h"
#include "WardriveGrid.h"
// M9: trips of the wardrive log (docs/wardrive.md). The log of Wardrive.h stays as it is and holds the newest points of
// everything; Point::spare in it is the tag of the trip. On the SD card every trip also has its own file, which is never
// rotated: /meshmesh/wardrive/<ID>.wdt, a 512-byte head and the 24-byte points in order (there Point::spare is a
// checksum). Points get there from the log, in batches; what a missing card or a reset left out is copied later, for as
// long as the log keeps it. The list of trips and antennas is in MeshMesh storage; files of a list that was lost, or
// from another M9, are added back. Everything here runs in the app loop, in steps of at most 4 KB.
#if defined(MM_BOARD_M9)
namespace wdtrips {
constexpr unsigned MaxTrips=100,MaxAntennas=12,TripName=31,AntennaName=23;
constexpr uint32_t Loose=1;     // a pseudo trip for Pick: points of the log recorded outside any trip
enum Mode:uint8_t {Listen,ListenPing,MeshCoreTel}; // MeshCoreTel: active zero-hop discovery (M9Coverage.h), no channel pings
enum Flag:uint8_t {Recording=1,Behind=2,Mixed=4,OnCard=8,HeadOld=16,Recount=32}; // Behind: points are still to be copied to the card; Mixed: the radio changed on
                                // the way; OnCard: it has a file; HeadOld: the name in the file is to be renewed; Recount: a reset or a card error, the numbers are to be taken from the file
constexpr unsigned Bins=8;      // SNR histogram: under -9, -6, -3, 0, 3, 6, 9 dB and over
// 112 bytes, part of the file format.
struct Trip {
 uint32_t id=0;                 // random, 16 and over, never reused: the key of the trip everywhere and its file name
 uint32_t started=0,ended=0;    // UTC, 0 while the clock was unset
 uint32_t seconds=0,metres=0;   // recorded time and way
 uint32_t points=0,pings=0,heard=0; // heard: pings (or discovery rounds) that at least one repeater answered
 uint32_t frequency=0;          // Hz
 uint16_t bandwidth=0;          // 0.1 kHz
 uint16_t number=0;             // 1, 2, 3...: the default name
 uint8_t sf=0,cr=0;int8_t power=0;uint8_t tag=0;
 uint8_t antenna=0,mode=ListenPing,flags=0,spare=0; // antenna: Antenna::id, 0 - not given
 uint16_t bins[Bins]={};        // measurements of repeaters by SNR
 char name[TripName+1]={};      // empty: the default name
 uint32_t stored=0;             // points that are in the file
 uint32_t reserved[3]={};
};
static_assert(sizeof(Trip)==112,"trip record");
struct Antenna {uint8_t id=0;char name[AntennaName+1]={};};

// --- The list, newest first. Pointers are valid until the next change.
unsigned count();const Trip* at(unsigned i);const Trip* find(uint32_t id);
unsigned antennas();const Antenna* antenna(unsigned i);const Antenna* antennaById(uint8_t id);
uint8_t addAntenna(const String& name); // 0: the list is full or a bad name; a known name gives its ID
bool renameAntenna(uint8_t id,const String& name);
bool removeAntenna(uint8_t id);         // its trips stay, without an antenna
bool rename(uint32_t id,const String& name);bool setAntenna(uint32_t id,uint8_t antenna);
bool remove(uint32_t id);               // the list entry and the files; false: it is recorded, or its files are on a card that is not in
uint32_t revision();                    // changes with the list
uint32_t looseCount();                  // points of the log outside any trip

// --- Recording. start() switches the parts of wardrive on, finish() off; a trip also starts and ends by itself when
// the web page or the app switches them. coverage::begin(id) runs for MeshCoreTel trips only, coverage::stop() at the
// end of every trip; after a restart in the middle of a trip begin(id) runs again with the same ID.
struct Plan {uint8_t antenna=0,mode=ListenPing;bool nets=false;char name[TripName+1]={};}; // nets: Wi-Fi and Bluetooth too
Plan& plan();                           // the next trip; all but the name is remembered
enum Started:uint8_t {Ok,Already,ListFull,NoSd};  // NoSd: MeshCoreTel needs the card
Started start();
uint32_t finish();                      // the finished trip, 0: none was recorded
const Trip* active();
constexpr unsigned TailSize=64;
unsigned tail(int8_t* out);             // the newest measurements of the active trip, oldest first: SNR, -128 - a ping nobody answered
bool saved(uint32_t id);                // ended and every recorded point is in the file on the card
uint32_t missing(uint32_t id);          // ended and copied, but so many points had left the log before: they are lost
bool unsaved();                         // the log holds points of trips that are not on the card yet
enum Trouble:uint8_t {Fine,NoCard,CardError,CoverageLost,LogError}; // LogError: the log could not be read, tried again
Trouble trouble();                      // NoCard, CardError: the points are in the log only. CoverageLost: a MeshCoreTel trip could
                                        // not go on after a restart and was ended; until the next start

// --- From Wardrive.cpp
uint8_t tag();                          // Point::spare for a new point
void add(const wardrive::Point& p);     // a point that has just been added to the log
void begin();void tick();void flush(); // flush: before a restart or power off, half a second at most
void clearing();                        // the log is about to be erased

// --- The measurements of one or two selections in a grid, loaded in steps by tick().
struct Pick {
 enum Scope:uint8_t {All,OneTrip,OneAntenna} scope=All;uint32_t trip=0;uint8_t antenna=0;
 bool has(const Trip& t) const{return scope==All||(scope==OneTrip?t.id==trip:t.antenna==antenna);}
 bool operator==(const Pick& o) const{return scope==o.scope&&trip==o.trip&&antenna==o.antenna;}
};
wdgrid::Grid* grid();                   // null until show() found the memory
wdgrid::View* view();                   // with it: room for Grid::view() or Grid::compare()
bool show(const Pick& a);               // one selection (the map); points recorded meanwhile are added at once
bool compare(const Pick& a,const Pick& b);
bool loading();float progress();
bool loadFailed();                      // no memory, or a file could not be read: what is shown is not whole. show() tries again after 15 s
struct Radio {bool same=true,power=true;}; // of the compared trips: one radio profile, one power
Radio radios();
void release();                         // the memory back
String json();                          // the list for USB, without coordinates
}
#endif
