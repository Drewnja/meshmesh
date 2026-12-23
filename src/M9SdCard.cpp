#include "M9SdCard.h"
#if defined(MM_BOARD_M9) && defined(ARDUINO_ARCH_ESP32)
#include "Hardware.h"
#include "Maps.h"
#include <ArduinoJson.h>
#include <Preferences.h>
#include <SD.h>
#include <esp_heap_caps.h>
#include <errno.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
// The card check, the owner's read limit and the benchmark. The driver part is src/M9SdRead.inc.
#ifndef M9SD_ROOT
#define M9SD_ROOT "/sd" // tests/m9sd_host has its own folder
#endif
namespace m9sd {
namespace {
constexpr unsigned Sectors=8; // 4 KB per checked place
uint32_t allowed=Base; // High Speed only by the owner's choice: some cards do not read in it
uint32_t limitOf(uint8_t code){constexpr uint32_t v[]={Fast,Medium,Base,Slow};return v[code<4?code:0];}
uint8_t codeOf(uint32_t hz){return hz>=Fast?0:hz>=Medium?1:hz>=Base?2:3;}
uint8_t* blockMemory(size_t size){return (uint8_t*)heap_caps_malloc(size,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);}
unsigned u16(const uint8_t* p){return p[0]|unsigned(p[1])<<8;}
uint32_t u32(const uint8_t* p){return u16(p)|uint32_t(u16(p+2))<<16;}

// Places with real data: the FAT and the start of the data area, then the whole card.
struct Layout {
  uint32_t count=0,fat=0,data=0;
  uint32_t mark=0;      // volume number and size: tells the cards apart
  bool freeKnown=false; // otherwise the first request for free space reads the whole FAT
};
bool layout(Layout& l){
  uint8_t s[512];
  l.count=SD.numSectors();
  if(l.count<8192||!read(s,0,1))return false;
  uint32_t first=u32(s+454);
  if(first>=l.count)first=0; // no partition table
  if(first&&!read(s,first,1))return false;
  l.fat=first+u16(s+14);
  uint32_t size=u16(s+22)?u16(s+22):u32(s+36);
  l.data=l.fat+s[16]*size;
  const bool fat32=!u16(s+22);
  l.mark=mapCrc(mapCrc(0xffffffff,(const uint8_t*)&l.count,4),s+(fat32?67:39),4);
  l.freeKnown=!fat32;
  if(fat32&&u16(s+48)==1&&s[13]){ // as FatFs checks it at the mount
    const uint32_t clusters=l.count/s[13];
    l.freeKnown=read(s,first+1,1)&&u32(s+484)==0x61417272&&u32(s+488)<=clusters;
  }
  if(l.fat>=l.count-256)l.fat=0;
  if(l.data>=l.count-256||l.data<l.fat)l.data=l.fat;
  return true;
}

// The same places at every clock.
class Probe {
  static constexpr unsigned Places=10;
  Layout card;
  uint8_t* block=blockMemory(Sectors*512);
  uint32_t expected[Places];
  uint32_t at(unsigned i) const{
    if(i<3)return card.fat+i*Sectors;
    if(i<6)return card.data+(i-3)*Sectors;
    return uint32_t(uint64_t(card.count-Sectors)*(i-5)/(Places-5))&~7u;
  }
  bool pass(bool keep){
    for(unsigned i=0;i<Places;i++){
      if(!read(block,at(i),Sectors))return false;
      uint32_t crc=mapCrc(0xffffffff,block,Sectors*512);
      if(keep)expected[i]=crc;else if(crc!=expected[i])return false;
    }
    return true;
  }
public:
  ~Probe(){heap_caps_free(block);}
  bool begin(){return block&&layout(card)&&pass(true);}
  bool same(){return pass(false);}
  // The same at any clock with single attempts. Keeps what the card answered at the first failure.
  Attempt once(uint32_t hz){
    Attempt seen;
    for(unsigned i=0;i<Places;i++){
      seen=attempt(block,at(i),Sectors,hz);
      if(seen.result!=Attempt::Good)break;
      if(mapCrc(0xffffffff,block,Sectors*512)!=expected[i]){seen.result=Attempt::Mismatch;break;}
    }
    return seen;
  }
};
}

uint32_t limit(){return allowed;}

static bool saveLimit(){
  Preferences p;
  if(!p.begin("meshmesh-ui",false))return false;
  const uint8_t code=codeOf(allowed);
  const bool ok=p.getUChar("sd_read",255)==code||p.putUChar("sd_read",code)==1;
  p.end();
  return ok;
}

namespace {
// The latest High Speed trial, for "map sd".
enum Trial:uint8_t {NotTried,KnownBad,NotOffered,NoReader,Works,NoGain,TrialFailed,Lost};
Trial trial=NotTried;
Attempt attempts[8];
unsigned attemptCount=0;
uint32_t trialMs=0,rollbacksSeen=0;

uint32_t badCard(){Preferences p;uint32_t v=0;if(p.begin("meshmesh-ui",true)){if(p.isKey("sd_hs_bad"))v=p.getUInt("sd_hs_bad",0);p.end();}return v;}
void setBadCard(uint32_t card){
  if(badCard()==card)return;
  Preferences p;if(!p.begin("meshmesh-ui",false))return;
  if(card)p.putUInt("sd_hs_bad",card);else p.remove("sd_hs_bad");
  p.end();
}
bool passes(Probe& probe,uint32_t hz){
  const Attempt seen=probe.once(hz);
  if(attemptCount<sizeof attempts/sizeof *attempts)attempts[attemptCount++]=seen;
  return seen.result==Attempt::Good;
}
// Tries High Speed with single short reads. true: the card reads faster than Base now.
// Otherwise the card is in default speed again, or defaultSpeed() has failed (Lost).
bool highSpeed(Probe& probe,uint32_t cap,bool retry){
  const uint32_t started=millis(),card=identify();
  attemptCount=0;
  auto end=[&](Trial t){trial=t;trialMs=millis()-started;return t==Works;};
  if(!card)return end(NotOffered);
  if(!retry&&card==badCard())return end(KnownBad);
  // Without this reader a faster clock is of no use, and a failure would say nothing about the mode.
  if(!passes(probe,Base))return end(NoReader);
  const auto mode=switchHighSpeed();
  if(mode==Unsupported)return end(NotOffered);
  bool reads=false;
  if(mode==HighSpeed){
    reads=passes(probe,Base); // the clock of writes: they run in this mode too
    if(!reads)passes(probe,Slow); // tells a wrong mode from a clock that is too high
    for(uint32_t hz:{Fast,Medium})if(reads&&hz<=cap&&passes(probe,hz)&&probe.once(hz).result==Attempt::Good){
      setFast(hz);
      if(badCard()==card)setBadCard(0);
      return end(Works);
    }
  }
  setBadCard(card); // before anything else: the next start must not try again
  const bool back=defaultSpeed(false)&&(probe.once(Base).result==Attempt::Good||defaultSpeed(true));
  return end(!back?Lost:reads?NoGain:TrialFailed);
}
}

bool tune(uint32_t cap,bool retry){
  setFast(0);
  if(stats().writeHz<Slow)return true; // the 1 MHz fallback of a difficult card
  if(cap<Base)setBase(Slow);
  Probe probe;
  if(cap<=Base&&stats().highSpeed&&!defaultSpeed(false))return false;
  if(!probe.begin()&&!(stats().highSpeed&&defaultSpeed(true)&&probe.begin()))return false;
  if(cap<Base)return probe.same();
  if(stats().writeHz<Base){
    // A lost command had lowered the clock. Compare with what the slow clock has read.
    setBase(Base);
    if(!probe.same()||stats().writeHz<Base){setBase(Slow);return probe.same();}
  }
  if(cap>Base){
    if(highSpeed(probe,cap,retry))return true;
    if(trial==Lost)return false;
    setBase(Base);
  }
  setFast(Base);
  if(probe.same()&&probe.same()&&stats().readHz==Base)return true;
  setFast(0); // the library's own read code
  return probe.same();
}

Applied setLimit(uint32_t cap){
  if(!hardware.sdOk||running())return Refused;
  cap=limitOf(codeOf(cap));
  bool ok=tune(cap,true); // the owner asks for it: a card that has failed gets one more trial
  if(!ok){setBase(min(stats().writeHz,Slow));ok=tune(Slow);}
  if(!ok)return Refused;
  allowed=cap;
  if(!saveLimit())return Refused;
  return stats().readHz<cap?Lowered:Accepted;
}

// ---- benchmark
namespace {
constexpr uint32_t FileSize=4u<<20,SlowFileSize=1u<<20,MaxStep=16384,RawBlocks=96;
Bench state;
int file=-1;
uint32_t id=0,mark=0,errorsBefore=0;
uint8_t *data=nullptr,*wanted=nullptr;
uint64_t spent[3]={},moved[3]={}; // write, read, check: microseconds and bytes
Layout place;

String nameOf(uint32_t v){char s[sizeof(M9SD_ROOT)+32];snprintf(s,sizeof s,M9SD_ROOT "/meshmesh-sdtest-%08x.tmp",unsigned(v));return s;}
// Files that may still exist, with the card each one is on. A card that never comes back leaves the list
// when four newer ones have been added.
struct Pending {uint32_t id,mark;};
constexpr unsigned MaxPending=4;
struct PendingList {
  Pending item[MaxPending]={};
  unsigned count=0;
  PendingList(){
    Preferences p;
    if(!p.begin("meshmesh-ui",true))return;
    if(p.isKey("sd_tests"))count=p.getBytes("sd_tests",item,sizeof item)/sizeof *item;
    p.end();
  }
  bool save() const{
    Preferences p;if(!p.begin("meshmesh-ui",false))return false;
    bool ok=true;
    if(count)ok=p.putBytes("sd_tests",item,count*sizeof *item)==count*sizeof *item;
    else if(p.isKey("sd_tests"))ok=p.remove("sd_tests");
    p.end();
    return ok;
  }
  void drop(unsigned i){for(--count;i<count;i++)item[i]=item[i+1];}
};
bool remember(){
  PendingList list;
  if(list.count==MaxPending)list.drop(0);
  list.item[list.count++]={id,mark};
  return list.save();
}
void forget(){
  PendingList list;
  for(unsigned i=list.count;i--;)if(list.item[i].id==id&&list.item[i].mark==mark)list.drop(i);
  list.save();
}
bool identify(Layout& l){
  forceBase(true);
  const bool ok=layout(l);
  forceBase(false);
  return ok;
}
// Test data: the file's number first, then a sequence that differs in every sector and every run.
void pattern(uint32_t at,uint32_t size){
  auto* out=(uint32_t*)wanted;
  uint32_t x=(id^(at*2654435761u))|1;
  for(uint32_t i=0;i<size/4;i++){x^=x<<13;x^=x>>17;x^=x<<5;out[i]=x;}
  if(!at){memcpy(wanted,"MMSDTEST",8);memcpy(wanted+8,&id,4);}
}
// Deletes only a file that carries the number stored before it was created (or has no data yet).
// false: it is still there, or the card did not say.
bool removeFile(uint32_t v){
  const String name=nameOf(v);
  struct stat info;
  if(::stat(name.c_str(),&info))return errno==ENOENT;
  if(S_ISREG(info.st_mode)){
    bool ours=!info.st_size;
    int f=ours?-1:(::open(name.c_str(),O_RDONLY));
    if(!ours&&f<0)return false;
    if(f>=0){
      uint8_t head[12];uint32_t number=0;
      const int got=::read(f,head,sizeof head);
      if(got<0){::close(f);return false;}
      if(got==int(sizeof head))memcpy(&number,head+8,4);
      ours=number==v&&!memcmp(head,"MMSDTEST",8);
      ::close(f);
    }
    if(ours&&::unlink(name.c_str()))return false;
  }
  return true;
}
// Files of this card only; the numbers of other cards wait for them.
bool removeLeftovers(uint32_t here){
  PendingList list;
  const unsigned before=list.count;
  bool clear=true;
  for(unsigned i=list.count;i--;)if(list.item[i].mark==here){
    if(removeFile(list.item[i].id))list.drop(i);else clear=false;
  }
  if(list.count!=before&&!list.save())return false;
  return clear;
}
float speed(int i){return spent[i]?float(double(moved[i])/spent[i]):0;} // bytes per microsecond = MB/s
void refresh(){
  state.write=speed(0);state.read=speed(1);state.check=speed(2);
  state.errors=stats().errors-errorsBefore;
}
void finish(Phase phase,Fault fault=NoFault){
  forceBase(false);
  if(file>=0){::close(file);file=-1;}
  if(id&&!state.raw){
    // The number stays for the next start when the file does, or when another card has come instead.
    bool gone=!::unlink(nameOf(id).c_str());
    Layout now;
    if(!gone&&errno==ENOENT)gone=identify(now)&&now.mark==mark;
    if(gone)forget();else state.leftover=true;
  }
  id=0;
  heap_caps_free(data);heap_caps_free(wanted);data=wanted=nullptr;
  refresh();
  state.phase=phase;state.fault=fault;
}
// The card returned other bytes than it holds, although the block CRC agreed. FatFs changes sectors it has
// read and writes them back, so the clock goes down before anything else touches the card, and stays down.
// again: the same comparison at the clock below. fast: the wrong bytes came at more than 20 MHz.
template<class F> void wrongData(bool fast,F again){
  refresh();
  setFast(0); // drops the cached sectors too
  if(stats().highSpeed){setBadCard(stats().card);defaultSpeed(false);}
  const uint32_t cap=fast&&stats().writeHz>=Base&&again()?Base:Slow;
  if(stats().writeHz>cap)setBase(cap);
  errorsBefore=stats().errors-state.errors;
  if(allowed>cap){allowed=cap;saveLimit();}
  // FatFs holds one more sector. Walking the file's chain replaces it before the file is removed.
  if(file>=0)::lseek(file,0,SEEK_END);
  finish(Failed,WrongData);
}
bool prepare(bool raw){
  if(running())return false;
  state=Bench();state.raw=raw;
  memset(spent,0,sizeof spent);memset(moved,0,sizeof moved);
  errorsBefore=stats().errors;
  auto fail=[](Fault f){state.phase=Failed;state.fault=f;return false;};
  if(!hardware.sdOk||SD.cardType()==CARD_NONE)return fail(NoCard);
  data=blockMemory(MaxStep);wanted=blockMemory(MaxStep);
  if(!data||!wanted){heap_caps_free(data);heap_caps_free(wanted);data=wanted=nullptr;return fail(NoMemory);}
  return true;
}
// Reads the current portion at one clock and compares it. slot: 1 selected clock, 2 control clock.
bool readBack(uint32_t size,int slot){
  const uint32_t started=micros();
  forceBase(slot==2);
  const bool ok=::read(file,data,size)==int(size);
  (slot==2?state.checkHz:state.readHz)=stats().lastHz;
  forceBase(false);
  if(slot==1)spent[1]+=micros()-started;
  pattern(state.done,size);
  if(!ok){finish(Failed,CardError);return false;}
  if(memcmp(data,wanted,size)){
    wrongData(slot==1&&state.readHz>Base,[&]{
      return ::lseek(file,state.done,SEEK_SET)>=0&&::read(file,data,size)==int(size)&&!memcmp(data,wanted,size);
    });
    return false;
  }
  if(slot==2)spent[2]+=micros()-started;
  moved[slot]+=size;
  return true;
}
void rawStep(){
  // Dense places first, then the whole card. Each block: Base, then twice the read clock, then the cache.
  const uint32_t n=state.done/MaxStep;
  const unsigned count=MaxStep/512;
  uint32_t at=n<16?place.fat+n*count:n<64?place.data+(n-16)*count:uint32_t(uint64_t(place.count-count)*(n-63)/(RawBlocks-63))&~7u;
  if(at>place.count-count)at=place.count-count;
  // At the lower clock: is the reference itself right?
  const auto again=[&]{return read(data,at,count)&&!memcmp(data,wanted,MaxStep);};
  uint32_t started=micros();
  forceBase(true);
  bool ok=read(wanted,at,count);
  state.checkHz=stats().lastHz;
  forceBase(false);
  spent[2]+=micros()-started;moved[2]+=MaxStep;
  for(int pass=0;ok&&pass<2;pass++){
    started=micros();
    ok=read(data,at,count);
    spent[1]+=micros()-started;moved[1]+=MaxStep;
    state.readHz=stats().lastHz;
    if(ok&&memcmp(data,wanted,MaxStep)){wrongData(state.readHz>Base,again);return;}
  }
  uint8_t sector[512];
  for(unsigned i=0;ok&&i<8;i++){
    ok=readCached(sector,at+i);
    if(ok&&memcmp(sector,wanted+i*512,512)){wrongData(state.readHz>Base,again);return;}
  }
  if(!ok){finish(Failed,CardError);return;}
  state.done+=MaxStep;
  if(state.done==state.size)finish(Done);
}
}

const Bench& bench(){return state;}

bool startBench(){
  if(!prepare(false))return false;
  const auto fail=[](Fault f){finish(Failed,f);return false;};
  Layout card;
  if(!identify(card)||!removeLeftovers(card.mark))return fail(CardError);
  mark=card.mark;
  state.size=stats().writeHz>=Base?FileSize:SlowFileSize;
  // Without the card's own count this would read the whole FAT in one go; a full card then ends the write.
  if(card.freeKnown&&SD.totalBytes()-SD.usedBytes()<uint64_t(state.size)+(2u<<20))return fail(NoSpace);
  id=esp_random();if(!id)id=1;
  // The number goes first: a power cut can only leave a file that the next start knows.
  if(!remember()){id=0;return fail(CardError);}
  file=::open(nameOf(id).c_str(),O_WRONLY|O_CREAT|O_EXCL,0666);
  if(file<0){
    if(errno==EEXIST){forget();id=0;} // somebody else's file: never touch it
    return fail(CardError);
  }
  state.phase=Writing;
  return true;
}

bool startRaw(){
  if(!prepare(true))return false;
  if(!layout(place)){finish(Failed,CardError);return false;}
  state.size=RawBlocks*MaxStep;
  state.phase=Comparing;
  return true;
}

void cancel(){if(running())finish(Cancelled);}

void begin(){
  Preferences p;
  if(p.begin("meshmesh-ui",true)){allowed=limitOf(p.getUChar("sd_read",codeOf(Base)));p.end();}
}

void tick(){
  if(!running()){
    // A transfer has failed at every clock and left High Speed by itself: back to 20 MHz, for good.
    const Stats s=stats();
    if(s.rollbacks!=rollbacksSeen&&hardware.sdOk){
      rollbacksSeen=s.rollbacks;
      if(s.card)setBadCard(s.card);
      tune(min(allowed,Base));
    }
    return;
  }
  const Stats clocks=stats();
  if(state.phase==Comparing){rawStep();refresh();return;}
  // 16 KB take about 9 ms of writing at 20 MHz and 4 ms of reading at 40 MHz.
  const uint32_t hz=state.phase==Reading?clocks.readHz:clocks.writeHz;
  const uint32_t size=min(hz>=Base?MaxStep:4096u,state.size-state.done);
  if(state.phase==Writing){
    pattern(state.done,size);
    const uint32_t started=micros();
    const int put=::write(file,wanted,size);
    bool ok=put==int(size);
    const bool last=state.done+size==state.size;
    // The first sync puts the file's chain into the directory: a leftover can be removed whole.
    if(ok&&(last||!state.done))ok=!::fsync(file);
    if(last){ok=!::close(file)&&ok;file=-1;}
    spent[0]+=micros()-started;moved[0]+=size;
    if(ok&&last){
      struct stat info;
      file=::open(nameOf(id).c_str(),O_RDONLY);
      ok=file>=0&&!::fstat(file,&info)&&uint32_t(info.st_size)==state.size;
    }
    if(!ok){finish(Failed,put>=0&&put<int(size)?NoSpace:CardError);return;}
  }else if(!readBack(size,state.phase==Reading?1:2))return;
  state.done+=size;
  refresh();
  if(state.done<state.size)return;
  if(state.phase==Checking){finish(Done);return;}
  if(state.phase==Reading&&::lseek(file,0,SEEK_SET)){finish(Failed,CardError);return;}
  state.phase=state.phase==Writing?Reading:Checking;
  state.done=0;
}

// Numbers only: no names, listings or card contents.
String command(const String& line){
  if(line=="sd bench")return startBench()?"OK SD test started":"ERR SD test";
  if(line=="sd test")return startRaw()?"OK SD read check started":"ERR SD read check";
  if(line=="sd stop"){cancel();return "OK SD test stopped";}
  if(line.startsWith("sd speed ")){
    const String v=line.substring(9);
    const uint32_t cap=v=="auto"?Fast:v=="26"?Medium:v=="20"?Base:v=="4"?Slow:0;
    if(!cap)return "ERR sd speed auto|26|20|4";
    const Applied result=setLimit(cap);
    if(result==Refused)return "ERR SD card check failed";
    return "OK SD read clock "+String(stats().readHz)+(result==Lowered?" below the limit":"");
  }
  if(line!="sd")return "ERR sd [bench|test|stop|speed]";
  static const char* const phases[]={"idle","write","read","check","compare","done","cancelled","failed"};
  static const char* const faults[]={"","no_card","no_space","memory","io","mismatch"};
  const Stats s=stats();
  StaticJsonDocument<JSON_OBJECT_SIZE(28)+JSON_ARRAY_SIZE(8)+8*JSON_OBJECT_SIZE(5)> d;
  d["phase"]=phases[state.phase];d["running"]=running();
  if(state.phase!=Idle){
    d["raw"]=state.raw;d["size"]=state.size;d["done"]=state.done;
    if(!state.raw)d["write_mbs"]=state.write;
    d["read_mbs"]=state.read;d["check_mbs"]=state.check;
    d["bench_read_hz"]=state.readHz;d["bench_check_hz"]=state.checkHz;d["bench_errors"]=state.errors;
  }
  if(state.fault)d["fault"]=faults[state.fault];
  if(state.leftover)d["leftover"]=true;
  d["sd"]=hardware.sdOk;d["limit_hz"]=allowed;d["read_hz"]=s.readHz;d["write_hz"]=s.writeHz;d["last_hz"]=s.lastHz;
  d["high_speed"]=s.highSpeed;d["errors"]=s.errors;d["cache_hits"]=s.hits;d["cache_misses"]=s.misses;
  // The latest High Speed trial: each clock with the first failure, R1 and the data token as received.
  static const char* const trials[]={"not_tried","known_bad","not_offered","no_reader","works","no_gain","failed","lost"};
  static const char* const answers[]={"none","ok","silent","refused","no_data","bad_token","bad_crc","media","mismatch"};
  d["hs_trial"]=trials[trial];d["hs_ms"]=trialMs;d["rollbacks"]=s.rollbacks;
  if(attemptCount){
    auto all=d.createNestedArray("hs_reads");
    for(unsigned i=0;i<attemptCount;i++){
      const Attempt& a=attempts[i];auto o=all.createNestedObject();
      o["hz"]=a.hz;o["hs"]=a.highSpeed;o["r"]=answers[a.result];o["r1"]=a.reply;o["token"]=a.token;
    }
  }
  String out;serializeJson(d,out);return out;
}
void clean(){
  Layout card;
  if(!running()&&PendingList().count&&identify(card))removeLeftovers(card.mark);
}
}
#endif
