#pragma once
// Melodies of the ThinkNode M9. The board has a passive buzzer (4 kHz resonance) behind an NPN driver on GPIO9, not
// a speaker: one square wave at a time, loudest in octaves 7 and 8. Melodies are RTTTL text, "name:d=8,o=6,b=140:c,e,g".
#include <Arduino.h>
namespace tones {
constexpr unsigned MaxText=400,MaxNotes=200,NameMax=15,Slots=8;
constexpr uint32_t MaxMs=30000;
struct Note {uint16_t hz=0,ms=0;}; // hz 0: a pause
enum Error:uint8_t {Fine,NoName,LongName,BadSetting,NoNotes,BadNote,BadDuration,BadOctave,TooLong,TooMuchText};
struct Tune {
  char name[NameMax+1]="";
  Note notes[MaxNotes];unsigned count=0;uint32_t ms=0; // with an error: the notes read before it
  Error error=NoName;uint16_t at=0;                    // the byte of the text where the error is
};
bool parse(const char* text,Tune& out);

// Library: built-in melodies 0..BuiltIn-1 (their order is stored, append only), the user's from Own up to Own+Slots-1.
constexpr int BuiltIn=10,Own=64;
// Keep the original RTTTL and user slot IDs intact.
constexpr int Whoosh=Own+Slots,WhooshCount=58;
inline bool whoosh(int id){return id>=Whoosh&&id<Whoosh+WhooshCount;}
const char* title(int id);
bool describe(int id,Tune& out);
bool previewClip(int id);
const char* text(int id); // nullptr for native clips or unknown IDs
constexpr int Boost=110; // mode after 100%, never a PWM percentage
int volume(); // 10..100 percent, independent of global mute
bool setVolume(int percent);
int selected();
bool select(int id);      // false: not stored, the previous one stays
enum SaveError {NoSlot=-1,NotStored=-2,Invalid=-3};
int freeSlot();                       // an unused id or NoSlot
int save(int id,const char* text);    // id: one of the user's or freeSlot(); returns it or a SaveError
bool remove(int id);                  // a removed selected melody gives way to the first built-in one

// Player: never blocks the caller; a one-shot timer switches the notes. Silent while the device sound is off
// (config.sound), also when it is switched off in the middle of a melody.
void begin();                         // after LittleFS is mounted
bool notify();                        // the selected melody; does not restart itself or interrupt a preview
bool preview(const char* text);       // from an editor or a list; replaces what plays
bool startup();                       // the short start-up melody, once after power-on
void ping(uint16_t hz,uint16_t ms);   // short interface sounds, played one after another, not over a melody
void stop();
bool playing();
bool previewing();
uint32_t elapsed();                   // ms from the start of the melody
}
