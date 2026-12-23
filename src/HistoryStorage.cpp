#if defined(MM_NRF52)
#pragma GCC optimize("Os")
#endif
#include "MeshRadio.h"
#include "HistoryStorage.h"
#include "Hardware.h"
#include <LittleFS.h>
#include <ArduinoJson.h>
#include <errno.h>
#if defined(MM_UI_PREVIEW)&&!defined(MM_HISTORY_HOST)
using HistoryFs=PreviewLittleFs;
static constexpr size_t historySegment=12*1024;
static HistoryFs* historyFs(){return hardware.fsOk?&LittleFS:nullptr;}
#else
#if defined(MM_NRF52)
using HistoryFs=MeshFS; // no SD card; a smaller log in the 100 KB internal storage
static constexpr size_t historySegment=12*1024;
static HistoryFs* historyFs(){return hardware.fsOk?&LittleFS:nullptr;}
#else
#include <SD.h>
using HistoryFs=fs::FS;
static constexpr size_t historySegment=256*1024;
static HistoryFs* historyFs(){
 bool sd=hardware.sdOk;
#if defined(MM_BOARD_M9)
 if(archive::sdFailed())sd=false; // a card that stopped taking writes
#endif
 return sd?static_cast<fs::FS*>(&SD):hardware.fsOk?static_cast<fs::FS*>(&LittleFS):nullptr;
}
#endif
#endif
namespace {
bool snapshotReady=false;
#if defined(MM_BOARD_M9)
// The archive (HistoryArchive.cpp) keeps everything, so the log is compacted only when it grows, not on every
// message, and not before the logs of an older firmware are copied.
constexpr size_t compactAt=96*1024;
size_t logSize=0;
HistoryFs* logFs=nullptr; // the storage logSize belongs to
bool logTorn=true;        // the last line may be incomplete (a power cut, a failed write): start a new one
bool holdLogs(){return archive::holdLogs();}
#else
constexpr bool holdLogs(){return false;}
#endif
bool commitSnapshot(HistoryFs* fs){
 // Keep a recoverable full file until the new one has its final name.
 if(fs->exists("/meshmesh/history.jsonl")){
  if(fs->exists("/meshmesh/history.previous.jsonl")&&!fs->remove("/meshmesh/history.previous.jsonl"))return false;
  if(!fs->rename("/meshmesh/history.jsonl","/meshmesh/history.previous.jsonl"))return false;
 }
 if(!fs->rename("/meshmesh/history.next.jsonl","/meshmesh/history.jsonl")){
  if(!fs->exists("/meshmesh/history.jsonl")&&fs->exists("/meshmesh/history.previous.jsonl"))fs->rename("/meshmesh/history.previous.jsonl","/meshmesh/history.jsonl");
  return false;
 }
 fs->remove("/meshmesh/history.previous.jsonl");snapshotReady=false;
#if defined(MM_BOARD_M9)
 logSize=0;archive::logReplaced();
#endif
 return true;
}
uint32_t rowChecksum(uint32_t crc,const String& row){for(unsigned i=0;i<row.length();i++){crc^=uint8_t(row[i]);crc*=16777619u;}crc^='\n';return crc*16777619u;}
String historyRow(const MeshRadio& radio,const ChatMessage& m){StaticJsonDocument<1024>d;d["protocol"]=m.protocol;d["source"]=radio.idText(m.source);d["destination"]=radio.idText(m.destination);d["session"]=m.session;
#if defined(MM_BOARD_M9)
 if(m.outgoing&&m.sentStamp)d["sent_stamp"]=m.sentStamp;
 if(m.app)d["app"]=true;
#endif
 d["id"]=m.id;d["time"]=m.timestamp;d["name"]=m.name;d["text"]=m.text;d["outgoing"]=m.outgoing;d["status"]=int(m.status);if(m.route){d["route"]=int(m.route);d["hops"]=m.hops;d["tries"]=m.tries;}MeshRadio::pathJson(d.as<JsonObject>(),m);String row;serializeJson(d,row);return row;}
bool completedHistory(HistoryFs* fs){File f=fs->open("/meshmesh/history.next.jsonl",FILE_READ);if(!f)return false;unsigned n=0;uint32_t crc=2166136261u;bool valid=false;while(f.available()){String row=f.readStringUntil('\n');StaticJsonDocument<1024>d;if(deserializeJson(d,row))break;if(d.containsKey("mm_commit")){valid=!f.available()&&d["mm_commit"].as<unsigned>()==n&&d["crc"].as<uint32_t>()==crc;break;}if(!d.containsKey("source")||++n>64)break;crc=rowChecksum(crc,row);}f.close();return valid;}
bool readRow(const String& row,JsonDocument& d,ChatMessage& m){
  if(deserializeJson(d,row)||!d.containsKey("source"))return false;
  m.protocol=d["protocol"]|1;m.source=strtoull(d["source"]|"0",nullptr,16);const char* dest=d["destination"]|"ALL";m.destination=strcmp(dest,"ALL")==0?meshmesh::Broadcast:strtoull(dest,nullptr,16);
  m.session=d["session"]|0u;m.id=d["id"]|0u;m.timestamp=d["time"]|0u; // unsigned: "|0" reads an id above 2^31 as 0
#if defined(MM_BOARD_M9)
  m.sentStamp=d["sent_stamp"]|0u;m.app=d["app"]|false;
#endif
  m.outgoing=d["outgoing"]|false;m.status=ChatMessage::Status(constrain(d["status"]|0,0,4));
  m.route=ChatMessage::Route(constrain(d["route"]|0,0,2));m.hops=d["hops"]|255;m.tries=d["tries"]|0;
  strlcpy(m.name,d["name"]|"?",sizeof(m.name));strlcpy(m.text,d["text"]|"",sizeof(m.text));MeshRadio::pathRead(d.as<JsonObjectConst>(),m);
  return true;
}
bool addRow(const ChatMessage& m){
  HistoryFs* fs=historyFs();if(!fs)return false;
#if defined(MM_BOARD_M9)
  bool plain=!archive::enabled(); // the archive decides when this log may be shortened: compactHistoryTick
#else
  constexpr bool plain=true;
#endif
  if(plain&&snapshotReady&&!commitSnapshot(fs))return false;
  File f=fs->open("/meshmesh/history.jsonl",FILE_APPEND);if(!f) {fs->mkdir("/meshmesh");f=fs->open("/meshmesh/history.jsonl",FILE_APPEND);}if(!f)return false;
#if defined(MM_BOARD_M9)
  if(!plain&&!archive::logRoom(f.size())){f.close();errno=EFBIG;return false;}
#endif
  // Bound the log: retain one previous segment; never touch other apps' files.
  if(plain&&f.size()>historySegment) {f.close();fs->remove("/meshmesh/history.previous.jsonl");fs->rename("/meshmesh/history.jsonl","/meshmesh/history.previous.jsonl");f=fs->open("/meshmesh/history.jsonl",FILE_APPEND);}
  String row=historyRow(meshRadio,m);
#if defined(MM_BOARD_M9)
  size_t before=f.size();if(logTorn&&before)f.print("\n");
#endif
  bool ok=f.println(row)>=row.length()+1;
#if defined(MM_BOARD_M9)
  errno=0;f.flush();logSize=f.size();ok=ok&&logSize>row.length()+before;logTorn=!ok; // File reports no failed buffered write
#endif
  f.close();return ok;
}
}
#if defined(MM_BOARD_M9)
bool archive::parseLog(const String& line,ChatMessage& m){StaticJsonDocument<1024> d;m=ChatMessage();return readRow(line,d,m);}
bool archive::appendLog(const ChatMessage& m){return addRow(m);}
#endif
void MeshRadio::compactHistoryTick(){
#if defined(MM_NRF52)
 static File next(LittleFS);
#else
 static File next;
#endif
static uint32_t generation=0,crc=0;static unsigned index=0;HistoryFs* fs=historyFs();
#if defined(MM_BOARD_M9)
 // One short storage step per call: a queued message, a piece of an old log, or the compaction below.
 if(fs!=logFs){if(next)next.close();snapshotReady=false;logFs=fs;logSize=0;logTorn=true;}
 if(archive::tick()||archive::holdLogs())return;
 if(fs&&archive::enabled()){
  if(archive::takeRewrite())logSize=compactAt;
  if(logSize>=compactAt)compactRequested=true;
  // A snapshot older than the last message must not replace the log.
  if(snapshotReady&&generation!=historyGeneration){fs->remove("/meshmesh/history.next.jsonl");snapshotReady=false;}
  if(compactRequested&&!next&&!snapshotReady&&logSize<compactAt&&!fs->exists("/meshmesh/history.next.jsonl")){compactRequested=false;return;}
 }
#endif
 if(!fs||!compactRequested)return;
 if(snapshotReady){if(commitSnapshot(fs))compactRequested=false;return;}
 if(next&&generation!=historyGeneration){next.close();fs->remove("/meshmesh/history.next.jsonl");}
 if(!next){next=fs->open("/meshmesh/history.next.jsonl",FILE_WRITE);if(!next)return;generation=historyGeneration;index=0;crc=2166136261u;}
 if(index<historyCount){String row=historyRow(*this,history[index]);if(next.print(row)!=row.length()||next.write(uint8_t('\n'))!=1){next.close();fs->remove("/meshmesh/history.next.jsonl");return;}crc=rowChecksum(crc,row);index++;return;}
 String end="{\"mm_commit\":"+String(index)+",\"crc\":"+String(crc)+"}";bool written=next.print(end)==end.length()&&next.write(uint8_t('\n'))==1;next.close();if(!written){fs->remove("/meshmesh/history.next.jsonl");return;}
#if defined(MM_BOARD_M9)
 // Arduino File::close() cannot report a failed buffered write. Check the
 // count and CRC on the closed file before rotating away the previous log.
 if(!completedHistory(fs)){fs->remove("/meshmesh/history.next.jsonl");return;}
#endif
 snapshotReady=true;if(commitSnapshot(fs))compactRequested=false;
}
void MeshRadio::persist(const ChatMessage& m) {
#if defined(MM_BOARD_M9)
  if(archive::enabled()){archive::enqueue(m,true,false);historyGeneration++;return;} // written by compactHistoryTick
#endif
  if(addRow(m))historyGeneration++;
}
void MeshRadio::restoreHistory() {
#if defined(MM_BOARD_M9)
  archive::begin();logTorn=true;
#endif
  HistoryFs* fs=historyFs();if(!fs)return;
  bool recovered=completedHistory(fs);
#if defined(MM_BOARD_M9)
  // The log is replaced in two renames: as long as it exists it is newer than a snapshot next to it.
  if(archive::enabled()&&fs->exists("/meshmesh/history.jsonl"))recovered=false;
#endif
  for(const char* path:{"/meshmesh/history.previous.jsonl","/meshmesh/history.jsonl","/meshmesh/history.next.jsonl"}) {
    // Until the old files are copied they stay as they are: read all three.
    bool snapshot=strcmp(path,"/meshmesh/history.next.jsonl")==0;if(snapshot!=recovered&&!(recovered&&holdLogs()))continue;
    File f=fs->open(path,FILE_READ);if(!f)continue;
#if defined(MM_BOARD_M9)&&(!defined(MM_UI_PREVIEW)||defined(MM_HISTORY_HOST))
    f.setTimeout(0);unsigned stuck=0; // a file does not get more data by waiting
#endif
    while(f.available()) {
#if defined(MM_BOARD_M9)&&(!defined(MM_UI_PREVIEW)||defined(MM_HISTORY_HOST))
      int left=f.available();String row=f.readStringUntil('\n');
      if(f.available()!=left)stuck=0;
      else{ // nothing is read, and available() would stay above zero for ever: an unreadable sector, go behind it
        if(++stuck>3){stuck=0;size_t size=f.size(),at=size-left+512;if(at>=size||!f.seek(at))break;}
        continue;
      }
#else
      String row=f.readStringUntil('\n');
#endif
      StaticJsonDocument<1024> d;ChatMessage m;if(!readRow(row,d,m))continue;
      bool found=false;for(unsigned i=0;i<historyCount;i++) if(history[i].protocol==m.protocol && history[i].source==m.source && history[i].session==m.session && history[i].id==m.id) {history[i].status=m.status;if(m.route){history[i].route=m.route;history[i].hops=m.hops;history[i].tries=m.tries;}pathRead(d.as<JsonObjectConst>(),history[i]);if(m.timestamp>=1735689600)history[i].timestamp=m.timestamp;
#if defined(MM_BOARD_M9)
        if(m.sentStamp)history[i].sentStamp=m.sentStamp;
        if(m.app)history[i].app=true;
#endif
        found=true;break;}
      if(!found)addMessage(m,false);
    }
    f.close();
  }
  if(recovered&&!holdLogs()){snapshotReady=true;commitSnapshot(fs);}
#if defined(MM_BOARD_M9)
  else if(recovered)compactRequested=true; // a new log as soon as the old ones are copied
  {File f=fs->open("/meshmesh/history.jsonl",FILE_READ);logSize=f?f.size():0;logFs=fs;}
  // Messages of the time without a card are only in the spool. It may also hold older logs: those are left to the archive.
  uint32_t spooled=archive::spoolRows(),newest=0;for(unsigned i=0;i<historyCount;i++)newest=max(newest,history[i].timestamp);
  for(uint32_t at=spooled>256?spooled-256:0;at<spooled;at++){
    ChatMessage m;if(!archive::spoolRow(at,m))continue;
    bool found=false;for(unsigned i=0;i<historyCount&&!found;i++)if(archive::same(history[i],m)){archive::merge(history[i],m);history[i].status=m.status;found=true;}
    if(!found&&(!m.timestamp||m.timestamp>=newest))addMessage(m,false);
  }
#endif
  trimHistory();
  // Pending delivery belongs to the previous boot session and is not resumed.
  // Preserve confirmed deliveries and completed broadcasts; never invent an ACK.
  for(unsigned i=0;i<historyCount;i++) {
    auto& m=history[i];
    if(m.outgoing && (m.status==ChatMessage::Queued ||
        (m.status==ChatMessage::Sent && !channels::isChannel(m.destination)))) {
      m.status=ChatMessage::Failed;persist(m);
    }
  }
}
