#pragma once
#include "MeshRadio.h"
// ThinkNode M9: the whole message history on the SD card (docs/m9-messenger.md).
//   /meshmesh/history.jsonl       a short log that restores the 64 rows kept in RAM (as on the other boards)
//   /meshmesh/history/<chat>.mha  everything, one file per chat, one 512-byte record (a sector) per message.
//   /meshmesh/history.synced      how much of the short log the archive has; the rest is copied at the next boot.
// A record keeps its index for good. Delivery, route and repeats are updated in place; nothing is deleted.
// A file that takes no more records is renamed to NAME.bad and a new one is started.
// All calls belong to the application loop (SD, screen and LoRa share one SPI bus).
#if defined(MM_BOARD_M9)
namespace archive {

constexpr unsigned ReadMax=8;                      // records per SD read (4 KB)

struct Stats {
  bool sd=false,importing=false,importFailed=false; // sd: messages go to the card
  bool spoolFull=false;                             // no card and no room for its spool in internal storage
  unsigned queued=0;                                // rows not yet in the archive (or its spool)
  uint32_t spooled=0,written=0,errors=0,setAside=0; // spooled: kept in internal storage; setAside: files renamed to .bad
  uint32_t dropped=0;                               // messages of this boot that no storage took
};

bool ready();      // the archive can be read: a card, and the logs of an older firmware already copied
bool importing();  // those logs are being copied (once, in the background)
Stats stats();
void flush();      // write out the queue, up to 1.5 s: before a restart or power off

uint64_t chatOf(const ChatMessage& m); // the conversation: a channel, a room or a contact
bool count(uint64_t chat,uint32_t& total);
// One SD read: up to ReadMax records from `first`; rows[i] is the record first+i. A damaged one: valid[i]=false.
bool read(uint64_t chat,uint32_t first,unsigned n,ChatMessage* rows,bool* valid,unsigned& got);

// Directory iterator owned by one incremental reader. Each step visits at most one entry.
class ChatCursor {
 public:
  enum Result {File,Skip,Unreadable,End,Error};
  Result next(uint64_t& chat,uint32_t& records);
  void close();
 private:
  void* dir=nullptr;
};

// A window of at most Capacity consecutive archived messages of one chat, in PSRAM while open.
class View {
 public:
  static constexpr unsigned Capacity=64,Step=16;
  // Around `anchor` (a row of MeshRadio::history), or at the newest message. false: the archive is not ready.
  bool open(uint64_t chat,const ChatMessage* anchor=nullptr);
  bool openAt(uint64_t chat,uint32_t index);
  void close();
  void tick();                                      // at most one SD read
  bool older();bool newer();                        // ask for Step more; false: at the end, or still loading
  bool active() const{return rows;}
  uint64_t chat() const{return id;}
  bool hasOlder() const{return rows&&low>0;}
  bool hasNewer() const{return rows&&high<records;}
  bool loading() const{return rows&&state!=Idle&&!error;}
  bool failed() const{return error;}
  unsigned size() const{return opening?0:used;}     // 0 until the first load is complete: show the RAM rows
  const ChatMessage& at(unsigned i) const{return rows[i];} // 0 is the oldest, as in MeshRadio::history
  uint32_t indexAt(unsigned i) const{return numbers[i];}
  uint32_t total() const{return records;}
  uint32_t revision() const{return changes;}        // grows with every change of the rows
  void written(uint64_t chat,uint32_t index,const ChatMessage& m); // the archive reports its writes here
 private:
  enum State:uint8_t {Idle,Locate,Older,Newer} state=Idle;
  ChatMessage* rows=nullptr;ChatMessage anchor;
  uint32_t position=UINT32_MAX;
  uint32_t numbers[Capacity+ReadMax]={};
  uint64_t id=0;uint32_t low=0,high=0,records=0,changes=0;
  unsigned used=0,want=0;bool anchored=false,error=false,opening=false;
};
extern View view;

// The reply to "archive chats" or "archive ID [BEFORE] [COUNT]", sent as HistoryReply is:
//   [{"chat":"ALL","count":120},...]
//   {"chat":"ALL","total":120,"first":88,"messages":[{"index":88,...},...]}  oldest first, COUNT up to 64
// The next older page: BEFORE = first. Without BEFORE (or "-") the newest messages.
// For BLE and USB only: the command must not become reachable over the network (/api/command).
class ArchiveReply {
 public:
  ~ArchiveReply();
  bool begin(const String& args);                   // the text after "archive "; false: see error()
  const char* error() const{return problem;}
  const uint8_t* peek(size_t& size);
  void advance(size_t size);
  bool finished() const{return done&&!text.length();}
  bool okay() const{return valid;}
 private:
  void next();void fail();void closeDir();
  String text;size_t offset=0;const char* problem="";
  bool done=true,valid=true,chats=false,comma=false;
  void* dir=nullptr;ChatMessage* rows=nullptr;bool good[ReadMax]={};
  uint64_t id=0;uint32_t at=0,end=0,blockAt=0;unsigned block=0;
};

// Between HistoryStorage.cpp (the short log, RAM) and HistoryArchive.cpp.
void begin();                                       // before the RAM rows are restored
bool enabled();                                     // rows go through the queue
bool sdFailed();                                    // the card stopped taking writes: use internal storage
bool holdLogs();                                    // the short log has rows not stored elsewhere: no compaction
bool logRoom(uint32_t size);                        // false: the short log must not grow any more
void logReplaced();                                 // the short log was compacted
bool takeRewrite();                                 // once true after the short log was set aside: write the RAM rows
void enqueue(const ChatMessage& m,bool log,bool merge);
bool tick();                                        // one short storage step; true: something was done
uint32_t spoolRows();bool spoolRow(uint32_t index,ChatMessage& m);
void merge(ChatMessage& row,const ChatMessage& update); // a later record of the same message; status is left alone
bool same(const ChatMessage& a,const ChatMessage& b);
bool parseLog(const String& line,ChatMessage& m);   // HistoryStorage.cpp
bool appendLog(const ChatMessage& m);               // HistoryStorage.cpp; errno EFBIG: no room
#if MM_UI_PREVIEW
void previewRoots(const char* sd,const char* flash); // host folders for the card and internal storage; "" - off
extern uint64_t previewFlashFree;
#endif
}
#endif
