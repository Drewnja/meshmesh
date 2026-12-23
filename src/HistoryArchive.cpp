#include "HistoryStorage.h"
#if defined(MM_BOARD_M9)
#include "Hardware.h"
#include "HistoryJson.h"
#include "NodeBook.h"
#include <cerrno>
#include <dirent.h>
#include <fcntl.h>
#include <new>
#include <sys/stat.h>
#include <unistd.h>
#if !MM_UI_PREVIEW
#include <LittleFS.h>
#include <esp_heap_caps.h>
#endif
// POSIX calls, as in M9Files.cpp: unlike Arduino File they report failed writes and closes.
#if MM_HISTORY_HOST
#include "HostFiles.h" // tests/history_host: FatFs rules for the card, and failures
#else
namespace io {using ::open;using ::read;using ::write;using ::lseek;using ::fsync;using ::close;using ::rename;using ::unlink;using ::stat;using ::mkdir;}
#endif
namespace archive {
#if MM_UI_PREVIEW
uint64_t previewFlashFree=3*1024*1024;
#endif
namespace {
constexpr unsigned RecordSize=512,QueueMax=512,SyncEvery=64,TailMax=64,Slots=8192,SlotsMax=6000;
constexpr unsigned LiveDepth=256,ImportDepth=4096;  // records of a chat searched for an earlier copy
constexpr uint32_t ClockMin=1735689600,FlashReserve=512*1024;
constexpr char Suffix[]=".mha";
#if MM_UI_PREVIEW
String sdRoot,flashRoot;
void* allocate(size_t size){return calloc(1,size);}
uint64_t flashFree(){return previewFlashFree;}
#else
const String sdRoot="/sd",flashRoot="/littlefs";
void* allocate(size_t size){return heap_caps_calloc(1,size,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);}
uint64_t flashFree(){size_t all=LittleFS.totalBytes(),used=LittleFS.usedBytes();return all>used?all-used:0;}
#endif
String under(const String& root,const char* name){return root+"/meshmesh"+(*name?"/":"")+name;}
String sdPath(const char* name){return under(sdRoot,name);}
String flashPath(const char* name){return under(flashRoot,name);}
String chatPath(uint64_t chat){
  char name[40];snprintf(name,sizeof name,"history/%08lX%08lX%s",(unsigned long)uint32_t(chat>>32),(unsigned long)uint32_t(chat),Suffix);
  return sdPath(name);
}

// --- The record: little-endian fields at fixed places, zeros up to the CRC in the last four bytes ---
void put(uint8_t* p,uint64_t v,unsigned n){while(n--){*p++=uint8_t(v);v>>=8;}}
uint64_t get(const uint8_t* p,unsigned n){uint64_t v=0;while(n--)v=v<<8|p[n];return v;}
uint32_t crc32(const uint8_t* p,size_t n){
  static const uint32_t table[16]={0,0x1db71064,0x3b6e20c8,0x26d930ac,0x76dc4190,0x6b6b51f4,0x4db26158,0x5005713c,
    0xedb88320,0xf00f9344,0xd6d6a3e8,0xcb61b38c,0x9b64c2b0,0x86d3d2d4,0xa00ae278,0xbdbdf21c};
  uint32_t crc=~0u;while(n--){crc^=*p++;crc=crc>>4^table[crc&15];crc=crc>>4^table[crc&15];}return ~crc;
}
void encode(const ChatMessage& m,uint8_t* b){
  memset(b,0,RecordSize);b[0]='M';b[1]='A';b[2]=1;b[3]=(m.outgoing?1:0)|(m.signal?2:0)|(m.app?4:0);
  b[4]=m.protocol;b[5]=m.status;b[6]=m.route;b[7]=m.hops;b[8]=m.tries;b[9]=m.pathLen;b[10]=m.heard;b[11]=m.echoes;b[12]=uint8_t(m.snr);
  put(b+14,uint16_t(m.rssi),2);put(b+16,m.source,8);put(b+24,m.destination,8);
  put(b+32,m.session,4);put(b+36,m.id,4);put(b+40,m.timestamp,4);put(b+44,m.sentStamp,4);
  memcpy(b+48,m.path,24);
  for(unsigned i=0;i<4;i++){uint8_t* e=b+72+i*5;memcpy(e,m.echo[i].hash,min(int(m.echo[i].size),3));e[3]=m.echo[i].size;e[4]=uint8_t(m.echo[i].snr);}
  strlcpy(reinterpret_cast<char*>(b+92),m.name,sizeof m.name);strlcpy(reinterpret_cast<char*>(b+117),m.text,sizeof m.text);
  put(b+RecordSize-4,crc32(b,RecordSize-4),4);
}
bool decode(const uint8_t* b,ChatMessage& m){
  if(b[0]!='M'||b[1]!='A'||b[2]!=1||get(b+RecordSize-4,4)!=crc32(b,RecordSize-4))return false;
  m=ChatMessage();m.outgoing=b[3]&1;m.signal=b[3]&2;m.app=b[3]&4;m.protocol=b[4];
  m.status=ChatMessage::Status(min(int(b[5]),4));m.route=ChatMessage::Route(min(int(b[6]),2));
  m.hops=b[7];m.tries=b[8];m.pathLen=b[9];m.heard=b[10];m.echoes=min(int(b[11]),4);m.snr=int8_t(b[12]);
  m.rssi=int16_t(get(b+14,2));m.source=get(b+16,8);m.destination=get(b+24,8);
  m.session=get(b+32,4);m.id=get(b+36,4);m.timestamp=get(b+40,4);m.sentStamp=get(b+44,4);
  memcpy(m.path,b+48,24);
  for(unsigned i=0;i<4;i++){const uint8_t* e=b+72+i*5;memcpy(m.echo[i].hash,e,3);m.echo[i].size=min(int(e[3]),3);m.echo[i].snr=int8_t(e[4]);}
  memcpy(m.name,b+92,sizeof m.name);m.name[sizeof m.name-1]=0;memcpy(m.text,b+117,sizeof m.text);m.text[sizeof m.text-1]=0;
  return true;
}
// The text and the time (same()) are part of the identity: after the settings were erased the boot counter starts
// over, and a new message must never replace an old one with the same numbers. The wire time is not: a companion
// app may correct it after the message was recorded.
uint64_t keyOf(const ChatMessage& m){
  uint64_t h=14695981039346656037ull;
  auto add=[&](const void* data,size_t n){auto p=static_cast<const uint8_t*>(data);while(n--){h^=*p++;h*=1099511628211ull;}};
  uint64_t chat=chatOf(m);add(&chat,8);add(&m.protocol,1);add(&m.source,8);add(&m.session,4);add(&m.id,4);add(m.text,strlen(m.text));
  return h?h:1;
}

// --- State ---
enum Result:uint8_t {Done,Busy,Fail,Wait,Lost};
enum Stage:uint8_t {Opening,Tailing,Reading,Updating,Appending}; // where storing a message failed
struct Job {ChatMessage m;uint64_t key;bool log,store,merge,logged;}; // logged: the short log has a version of it
struct Tail {uint64_t chat;uint32_t count,low,retryAt;uint8_t tries;bool opened,ready,diverted;}; // diverted: to the spool
struct Slot {uint64_t key;uint32_t index;};
struct Memory {
  Job jobs[QueueMax];uint16_t order[QueueMax]; // order: the queue, then the free places
  Tail tails[TailMax];Slot slots[Slots];
  uint8_t block[RecordSize*ReadMax],record[RecordSize],text[8192];ChatMessage row,old;
};
Memory* mem=nullptr;
bool on=false,sdRead=false,sdWrite=false,flashOk=false,spoolSpace=true,logSpace=true;
unsigned jobCount=0,tailCount=0,slotCount=0;
unsigned failures=0;uint32_t retryAt=0;bool waiting=false; // the card
uint32_t spool=0,logRows=0;Stats numbers;
// The short log. A checkpoint (history.synced) tells how much of it the archive or the spool has: the rest is copied
// at the next boot. behind: a logged message left the queue without being stored; the log is kept whole until then.
bool behind=false,syncDue=false,rewrite=false,logOff=false;
unsigned storedRows=0;uint8_t logTries=0;uint32_t logRetryAt=0;

// What is copied to the archive (or, without a card, to the spool).
struct Source {const char* name;bool flash,binary;};
const Source sources[]={
  {"history.previous.jsonl",true,false},{"history.jsonl",true,false},{"history.next.jsonl",true,false},
  {"history.previous.jsonl",false,false},{"history.jsonl",false,false},{"history.next.jsonl",false,false},
  {"history.spool",true,true}};
enum {FlashLog=1,CardLog=4,Spool=6,SourceCount=7};
struct Import {
  // first: logs of an older firmware, before anything newer. deep: many rows, search further back for copies.
  bool active=false,failed=false,first=false,deep=false,flashOld=false,cardOld=false;
  bool opened=false,loaded=false,parsed=false,keepSpool=false;
  uint8_t want=0,damaged=0,tries=0,order[SourceCount]={},count=0,step=0,source=0;
  uint32_t from[SourceCount]={},to[SourceCount]={},end[SourceCount]={},offset=0,size=0;
  size_t chunk=4096,length=0,at=0;
} job;
String sourcePath(unsigned i){return sources[i].flash?flashPath(sources[i].name):sdPath(sources[i].name);}

bool reached(uint32_t at){return int32_t(millis()-at)>=0;}
bool transient(int e){return e==EMFILE||e==ENFILE||e==ENOMEM;} // the card has five open files for everyone
void wait(uint32_t ms){waiting=true;retryAt=millis()+ms;}
bool backoff(){if(waiting&&reached(retryAt))waiting=false;return waiting;}

bool readRecords(const String& path,uint32_t first,unsigned n,uint8_t* out,unsigned& got){
  got=0;int fd=io::open(path.c_str(),O_RDONLY,0);if(fd<0)return false;
  bool ok=io::lseek(fd,off_t(first)*RecordSize,SEEK_SET)==off_t(first)*off_t(RecordSize);
  size_t bytes=0,want=n*RecordSize;
  while(ok&&bytes<want){auto r=io::read(fd,out+bytes,want-bytes);if(r<0)ok=false;if(r<=0)break;bytes+=r;}
  int e=errno;io::close(fd);errno=e;got=bytes/RecordSize;return ok;
}
// Fails without writing when the file does not end where the caller thinks: a wrong size must not overwrite records.
// FatFs creates a file only with O_EXCL, O_TRUNC or O_APPEND next to O_CREAT; O_EXCL also never touches an existing one.
bool writeRecord(const String& path,uint32_t index,uint32_t count,const uint8_t* data){
  int fd=io::open(path.c_str(),O_RDWR,0);
  if(fd<0&&errno==ENOENT&&!index&&!count)fd=io::open(path.c_str(),O_RDWR|O_CREAT|O_EXCL,0600);
  if(fd<0)return false;
  off_t size=io::lseek(fd,0,SEEK_END);bool ok=size>=0;
  if(ok&&uint64_t(size)/RecordSize!=count){ok=false;errno=ESTALE;}
  ok=ok&&io::lseek(fd,off_t(index)*RecordSize,SEEK_SET)==off_t(index)*off_t(RecordSize);
  if(ok){errno=0;ok=io::write(fd,data,RecordSize)==ssize_t(RecordSize);if(!ok&&!errno)errno=ENOSPC;}
  ok=ok&&io::fsync(fd)==0;int e=errno;
  if(io::close(fd)!=0&&ok)return false;
  errno=e;return ok;
}
bool sizeOf(const String& path,uint32_t& bytes){
  struct stat st;bytes=0;if(io::stat(path.c_str(),&st)==0){bytes=st.st_size;return true;}return errno==ENOENT;
}
bool present(const String& path){struct stat st;return io::stat(path.c_str(),&st)==0;}
bool writeSmall(const String& path,const char* text){ // our own marks only: replaced whole
  int fd=io::open(path.c_str(),O_WRONLY|O_CREAT|O_TRUNC,0600);if(fd<0)return false;
  size_t n=strlen(text);bool ok=io::write(fd,text,n)==ssize_t(n)&&io::fsync(fd)==0;return io::close(fd)==0&&ok;
}
bool readSmall(const String& path,uint32_t offset,uint8_t* out,size_t size,size_t& got){
  got=0;int fd=io::open(path.c_str(),O_RDONLY,0);if(fd<0)return false;
  int n=io::lseek(fd,offset,SEEK_SET)==off_t(offset)?io::read(fd,out,size):-1;int e=errno;io::close(fd);errno=e;
  if(n>0)got=n;
  return n>=0;
}
// A file that cannot be used any more is never deleted: NAME.bad, NAME.bad2 and so on.
bool setAside(const String& path){
  for(unsigned i=1;i<100;i++){
    String to=path+".bad"+(i>1?String(i):String());if(present(to))continue;
    if(io::rename(path.c_str(),to.c_str())!=0)return errno==ENOENT&&!present(path);
    numbers.setAside++;return true;
  }
  return false;
}

// The card or only one file of it? The probe is a small file of ours.
bool cardWrites(){return writeSmall(sdPath("history/probe"),"1\n");}
bool cardReads(){uint8_t b[2];size_t n;return readSmall(sdPath("history/probe"),0,b,2,n)&&n;}
void cardOff(){ // nothing on the card is written any more: rows go to the spool and are copied after a restart
  sdWrite=waiting=behind=syncDue=false;storedRows=logRows=0;logTries=0;logRetryAt=millis();logOff=false;
  if(job.active){job.active=false;job.failed=true;}
}
// true: the card's trouble, it waits or is off. false: the card works, the file is to blame.
bool cardTrouble(int e){
  if(transient(e)){wait(200);return true;}
  numbers.errors++;
  if(e==ENOSPC){cardOff();return true;}
  if(cardWrites()){failures=0;return false;}
  if(++failures>=4)cardOff();else wait(failures<2?1000:failures<3?5000:15000);
  return true;
}

void forget(){tailCount=slotCount=0;memset(mem->slots,0,sizeof mem->slots);}
Slot& slotOf(uint64_t key){unsigned i=unsigned(key^key>>29)%Slots;while(mem->slots[i].key&&mem->slots[i].key!=key)i=(i+1)%Slots;return mem->slots[i];}
void remember(uint64_t key,uint32_t index,bool replace){
  auto& s=slotOf(key);if(s.key&&!replace)return;if(!s.key)slotCount++;s={key,index};
}
Tail* findTail(uint64_t chat){for(unsigned i=0;i<tailCount;i++)if(mem->tails[i].chat==chat)return &mem->tails[i];return nullptr;}
Tail& tailOf(uint64_t chat){
  Tail* t=findTail(chat);
  if(!t){
    if(tailCount==TailMax||slotCount>SlotsMax-LiveDepth)forget();
    t=&mem->tails[tailCount++];*t=Tail();t->chat=chat;
  }
  uint32_t bytes;
  if(!t->opened&&!t->diverted&&sizeOf(chatPath(chat),bytes)){t->count=t->low=bytes/RecordSize;t->ready=!t->count;t->opened=true;}
  return *t;
}
// Collect the keys of a chat's last records, once per chat and boot: 4 KB a step.
Result loadTail(Tail& t){
  if(!t.opened)return Fail;
  if(t.ready)return Done;
  unsigned n=min(uint32_t(ReadMax),t.low),got=0;uint32_t first=t.low-n;
  if(!readRecords(chatPath(t.chat),first,n,mem->block,got)||got!=n)return Fail;
  for(unsigned i=n;i--;)if(decode(mem->block+i*RecordSize,mem->old))remember(keyOf(mem->old),first+i,false);
  t.low=first;t.ready=!t.low||t.count-t.low>=(job.active&&job.deep?ImportDepth:LiveDepth)||slotCount>=SlotsMax-ReadMax*8;return Busy;
}
Result store(const ChatMessage& m,bool merging,Stage& stage){
  uint64_t chat=chatOf(m),key=keyOf(m);Tail& t=tailOf(chat);stage=t.opened?Tailing:Opening;
  Result r=loadTail(t);if(r!=Done)return r;
  if(slotCount>=SlotsMax){forget();return Busy;}
  uint32_t index=t.count;const ChatMessage* out=&m;String path=chatPath(chat);
  uint32_t known=slotOf(key).key?slotOf(key).index:~0u;
  if(known<t.count){
    stage=Reading;unsigned got;if(!readRecords(path,known,1,mem->record,got)||got!=1)return Fail;
    // Only an intact record of this very message is replaced; anything else stays, and the message is added.
    if(decode(mem->record,mem->old)&&same(mem->old,m)){
      index=known;
      if(merging||!m.outgoing){ // a room sends its posts again after a restart: the first reception stays
        auto status=mem->old.status;merge(mem->old,m);mem->old.status=status==ChatMessage::Delivered?status:m.status;out=&mem->old;
      }
      encode(*out,mem->block);if(!memcmp(mem->block,mem->record,RecordSize))return Done;
    }
  }
  encode(*out,mem->record);stage=index<t.count?Updating:Appending;
  if(!writeRecord(path,index,t.count,mem->record)){if(errno==ESTALE){forget();return Busy;}return Fail;}
  remember(key,index,true);if(index==t.count)t.count++;
  numbers.written++;view.written(chat,index,*out);return Done;
}
void storeFailed(const ChatMessage& m,Stage stage,int e){
  if(cardTrouble(e))return;
  Tail* t=findTail(chatOf(m));if(!t)return;
  t->retryAt=millis()+300;if(++t->tries<3)return;
  t->tries=0;
  if(stage==Tailing)t->ready=true;                        // older records stay readable, only copies of them go unnoticed
  else if(stage==Reading||stage==Updating)slotOf(keyOf(m)).index=~0u; // added as a new record
  else{ // no new record fits into this file
    if(view.chat()==t->chat)view.close();
    if(setAside(chatPath(t->chat)))forget();else t->diverted=true;
  }
}
// Without a card: records in the order they were made, also the updates. Copied to the card by the import.
bool spoolStore(const ChatMessage& m){
  if(!flashOk)return false;
  if(spoolSpace&&spool%32==0)spoolSpace=flashFree()>=FlashReserve;
  if(!spoolSpace)return false;
  encode(m,mem->record);if(writeRecord(flashPath("history.spool"),spool,spool,mem->record)){spool++;return true;}
  numbers.errors++;return false;
}
// One short step for a message. Done: safe; Busy: go on; Wait: later; Lost: no room for it.
Result keep(const ChatMessage& m,bool merging){
  if(!sdWrite)return spoolStore(m)?Done:Lost;
  Tail& t=tailOf(chatOf(m));if(t.diverted)return spoolStore(m)?Done:Lost;
  if(t.tries&&!reached(t.retryAt))return Wait;
  errno=0;Stage stage;Result r=store(m,merging,stage);
  if(r==Fail){storeFailed(m,stage,errno);return Busy;}
  if(r==Done){failures=0;if(Tail* now=findTail(chatOf(m)))now->tries=0;}
  return r;
}

// --- The checkpoint of the short log: "OFFSET CRC", the CRC of up to 64 bytes before it, so that a log replaced
// since then (also by another firmware) is copied whole ---
bool logMark(const String& path,uint32_t offset,uint32_t& crc){
  uint8_t b[64];size_t n=min(offset,uint32_t(sizeof b)),got;crc=0;if(!n)return true;
  if(!readSmall(path,offset-n,b,n,got)||got!=n)return false;
  crc=crc32(b,n);return true;
}
bool saveSync(unsigned source,uint32_t offset){
  uint32_t crc;char text[32];if(!logMark(sourcePath(source),offset,crc))return false;
  snprintf(text,sizeof text,"%lu %08lx\n",(unsigned long)offset,(unsigned long)crc);
  return writeSmall(sources[source].flash?flashPath("history.synced"):sdPath("history.synced"),text);
}
uint32_t loadSync(unsigned source,uint32_t size){
  uint8_t b[33]={};size_t n;unsigned long offset,saved;uint32_t crc;
  if(!readSmall(sources[source].flash?flashPath("history.synced"):sdPath("history.synced"),0,b,32,n))return 0;
  if(sscanf(reinterpret_cast<char*>(b),"%lu %08lx",&offset,&saved)!=2||offset>size)return 0;
  return logMark(sourcePath(source),offset,crc)&&crc==saved?offset:0;
}
void sync(){ // everything logged so far is stored
  syncDue=false;storedRows=0;unsigned source=sdWrite?CardLog:FlashLog;uint32_t size;
  if(!sizeOf(sourcePath(source),size)||!saveSync(source,size))numbers.errors++; // the older one stays valid or everything is copied
}
void want(unsigned source,uint32_t from){ // copied in this order, up to the present size: later rows are in the queue
  job.want|=1<<source;job.from[source]=from;job.order[job.count++]=source;
  if(!sizeOf(sourcePath(source),job.to[source]))job.to[source]=~0u;
}
void wantLog(unsigned source){
  uint32_t size;if(!sizeOf(sourcePath(source),size)||!size)return;
  uint32_t from=loadSync(source,size);if(from>=size)return;
  want(source,from);if(size-from>32*1024)job.deep=true; // could be more rows than LiveDepth
}

// After a damaged log was set aside: the new one gets the waiting rows, then those in RAM.
Job& queued(unsigned i){return mem->jobs[mem->order[i]];}
void newLog(){
  rewrite=true;logTries=0;logRetryAt=millis();
  for(unsigned i=0;i<jobCount;i++){queued(i).log=true;queued(i).logged=false;}
}

// --- Copying old logs ---
void importStart(){job.active=job.count;job.source=job.order[0];}
void importNext(){if(++job.step<job.count)job.source=job.order[job.step];job.offset=0;job.length=job.at=0;job.chunk=4096;job.tries=0;job.opened=job.loaded=job.parsed=false;}
void importEnd(){
  bool ok=!job.failed;
  for(unsigned i=0;i<Spool;i++)if(job.damaged>>i&1){
    if(setAside(sourcePath(i))){if(i==(sdWrite?CardLog:FlashLog))newLog();}else ok=false;}
  if(ok){
    if(job.flashOld)ok=writeSmall(flashPath("history.spooled"),"1\n");
    if(job.cardOld)ok=writeSmall(sdPath("history/imported"),"1\n")&&ok;
    for(unsigned i:{FlashLog,CardLog})if((job.want>>i&1)&&!(job.damaged>>i&1)&&!saveSync(i,job.end[i]))numbers.errors++;
  }
  if((job.want>>Spool&1)&&!job.keepSpool){ // every row of it is on the card
    String path=flashPath("history.spool");
    if((job.damaged>>Spool&1)?setAside(path):io::unlink(path.c_str())==0||errno==ENOENT){spool=0;spoolSpace=rewrite=true;}else ok=false; // the short log gets the rows in RAM
  }
  job.active=false;job.failed=!ok;
}
// A part that cannot be read is tried again, then in single sectors, then skipped; the file itself is kept.
void importReadFailed(int e){
  const Source& s=sources[job.source];
  if(s.flash){if(transient(e)){wait(200);return;}numbers.errors++;}else if(cardTrouble(e))return;
  if(job.opened&&job.chunk==RecordSize){job.damaged|=1<<job.source;job.offset+=s.binary?1:RecordSize;job.length=job.at=0;return;}
  wait(200);if(++job.tries<3)return;
  job.tries=0;waiting=false;
  if(job.opened)job.chunk=RecordSize;else{job.damaged|=1<<job.source;importNext();}
}
// The next row of the current file into mem->row. Done: a row; Busy: nothing yet; Fail: read error.
Result importRow(){
  const Source& s=sources[job.source];String path=sourcePath(job.source);
  if(!job.opened){
    if(s.binary)job.size=spool;else{if(!sizeOf(path,job.size))return Fail;job.size=min(job.size,job.to[job.source]);}
    job.offset=job.from[job.source];job.opened=true;job.tries=0;return Busy;
  }
  if(s.binary){
    if(job.at>=job.length){
      unsigned got=0;if(job.offset>=job.size){importNext();return Busy;}
      if(!readRecords(path,job.offset,min(uint32_t(job.chunk/RecordSize),job.size-job.offset),mem->text,got)||!got)return Fail;
      job.offset+=got;job.length=got*RecordSize;job.at=0;return Busy;
    }
    bool ok=decode(mem->text+job.at,mem->row);job.at+=RecordSize;return ok?Done:Busy;
  }
  auto newline=static_cast<uint8_t*>(memchr(mem->text+job.at,'\n',job.length-job.at));
  if(!newline&&!job.loaded){
    memmove(mem->text,mem->text+job.at,job.length-job.at);job.length-=job.at;job.at=0;
    if(job.length>sizeof mem->text-4096-1)job.length=0; // not a log line
    if(job.offset>=job.size){job.loaded=true;return Busy;}
    size_t n;if(!readSmall(path,job.offset,mem->text+job.length,min(job.chunk,size_t(job.size-job.offset)),n)||!n)return Fail;
    job.offset+=n;job.length+=n;return Busy;
  }
  if(job.at>=job.length){job.end[job.source]=min(job.offset,job.size);importNext();return Busy;}
  uint8_t* end=newline?newline:mem->text+job.length;*end=0;
  bool ok=parseLog(String(reinterpret_cast<const char*>(mem->text+job.at)),mem->row);
  job.at=end-mem->text+(newline?1:0);if(!ok)return Busy;
  auto& m=mem->row; // a delivery from an earlier boot is not resumed, as in restoreHistory
  if(m.outgoing&&m.session!=config.bootCounter&&(m.status==ChatMessage::Queued||(m.status==ChatMessage::Sent&&!channels::isChannel(m.destination))))m.status=ChatMessage::Failed;
  return Done;
}
Result importStore(){
  if(sdWrite&&job.source==Spool&&tailOf(chatOf(mem->row)).diverted){job.keepSpool=true;return Done;} // it stays in the spool
  Result r=keep(mem->row,true);
  if(r==Lost){job.active=false;job.failed=true;}
  return r;
}
void importStep(){
  uint32_t start=millis();
  do{
    if(!job.parsed){
      if(job.step>=job.count){importEnd();return;}
      errno=0;Result r=importRow();
      if(r==Fail){importReadFailed(errno);return;}
      job.parsed=r==Done;continue;
    }
    Result r=importStore();
    if(r==Wait||r==Lost)return;
    if(r==Done)job.parsed=false;
  }while(job.active&&!waiting&&millis()-start<6);
}

// --- The queue ---
void release(unsigned i){
  if(queued(i).log||queued(i).store)return;
  uint16_t place=mem->order[i];memmove(mem->order+i,mem->order+i+1,(jobCount-i-1)*sizeof *mem->order);mem->order[--jobCount]=place;
}
bool pending(){for(unsigned i=0;i<jobCount;i++)if(queued(i).store)return true;return false;}
// The short log first: it alone brings a message back after a power cut.
bool logStep(){
  if(!reached(logRetryAt)||(sdWrite&&backoff()))return false;
  for(unsigned i=0;i<jobCount;i++){
    auto& q=queued(i);if(!q.log)continue;
    errno=0;
    if(logOff)q.log=false;
    else if(appendLog(q.m)){q.log=false;q.logged=true;logTries=0;}
    else if(errno==EFBIG)q.log=false; // no room for a longer log
    else if(!sdWrite||!cardTrouble(errno)){
      logRetryAt=millis()+300;
      if(++logTries>=3){ // the log file is damaged: a new one, unless it has rows that are still to be copied
        if(!behind&&setAside(sourcePath(sdWrite?CardLog:FlashLog)))newLog();else logOff=true;
      }
    }
    release(i);return true;
  }
  return false;
}
bool storeStep(){
  if(sdWrite&&backoff())return false;
  for(unsigned i=0;i<jobCount;i++){ // a chat that waits for another try does not hold up the others
    auto& q=queued(i);if(!q.store)continue;
    Result r=keep(q.m,q.merge);
    if(r==Wait||(r==Lost&&q.log))continue;
    if(r==Busy)return true;
    if(r==Lost){if(q.logged)behind=true;else numbers.dropped++;}
    else storedRows++;
    q.store=false;release(i);return true;
  }
  return false;
}
bool canSync(){return !behind&&!job.active&&!job.failed&&!pending();}
}

uint64_t chatOf(const ChatMessage& m){return channels::isChannel(m.destination)||m.outgoing?m.destination:m.source;}
bool same(const ChatMessage& a,const ChatMessage& b){
  // Ours: the numbers start over when the settings are erased, the time tells them apart. An incoming message is known
  // by its sender, the sender's time (session) and the text, whenever it is received again.
  if(a.outgoing&&a.timestamp>=ClockMin&&b.timestamp>=ClockMin&&max(a.timestamp,b.timestamp)-min(a.timestamp,b.timestamp)>600)return false;
  return a.protocol==b.protocol&&a.outgoing==b.outgoing&&a.source==b.source&&a.session==b.session&&a.id==b.id&&chatOf(a)==chatOf(b)&&!strcmp(a.text,b.text);
}
void merge(ChatMessage& row,const ChatMessage& update){
  if(update.route){row.route=update.route;row.hops=update.hops;row.tries=update.tries;}
  if(update.sentStamp)row.sentStamp=update.sentStamp;
  row.app=row.app||update.app;
  if(row.timestamp<ClockMin)row.timestamp=update.timestamp; // set once, or later when the clock was not set
  if(update.pathLen!=255){row.pathLen=update.pathLen;memcpy(row.path,update.path,sizeof row.path);}
  if(update.signal){row.signal=true;row.snr=update.snr;row.rssi=update.rssi;}
  row.heard=max(row.heard,update.heard);
  if(update.echoes>=row.echoes){row.echoes=update.echoes;memcpy(row.echo,update.echo,sizeof row.echo);}
}

void begin(){
  view.close();on=false;
#if MM_UI_PREVIEW
  if(!sdRoot.length())return;
#endif
  if(!mem){void* p=allocate(sizeof(Memory));if(!p)return;mem=new(p) Memory();}
  forget();jobCount=0;for(unsigned i=0;i<QueueMax;i++)mem->order[i]=i;
  failures=0;waiting=false;numbers=Stats();job=Import();
  behind=syncDue=rewrite=logOff=false;storedRows=logRows=0;logTries=0;logRetryAt=millis();
  flashOk=hardware.fsOk;sdRead=sdWrite=false;spoolSpace=logSpace=true;spool=0;
  if(hardware.sdOk){
    io::mkdir(sdPath("").c_str(),0777);io::mkdir(sdPath("history").c_str(),0777);
    sdRead=present(sdPath("history"));sdWrite=sdRead&&(cardWrites()||cardWrites());
  }
  if(flashOk){
    io::mkdir(flashPath("").c_str(),0777);
    uint32_t bytes;if(sizeOf(flashPath("history.spool"),bytes))spool=bytes/RecordSize;
    job.flashOld=!present(flashPath("history.spooled"));
  }
  if(sdWrite)job.cardOld=!present(sdPath("history/imported"));
  // The oldest first: internal storage from before there was a card, the card, the time without a card (the spool),
  // then what the last boot logged but did not store.
  if(job.flashOld)for(unsigned i=0;i<3;i++)want(i,0);
  if(job.cardOld)for(unsigned i=3;i<6;i++)want(i,0);
  if(sdWrite&&spool)want(Spool,0);
  if(flashOk&&!job.flashOld)wantLog(FlashLog);
  if(sdWrite&&!job.cardOld)wantLog(CardLog);
  job.first=job.flashOld||job.cardOld;job.deep=job.deep||job.first||(job.want>>Spool&1);
  importStart();on=sdWrite||flashOk;
}
bool enabled(){return on;}
bool sdFailed(){return on&&!sdWrite;}
bool holdLogs(){return on&&(job.active||job.failed||behind||pending());}
bool importing(){return on&&job.active&&job.first;}
bool ready(){return on&&sdRead&&!importing();}
bool logRoom(uint32_t size){
  if(size>=768*1024)return false;
  if(!sdWrite&&logRows++%32==0)logSpace=flashFree()>=FlashReserve/2; // the settings and contacts need the rest
  return sdWrite||logSpace;
}
void logReplaced(){syncDue=true;logOff=false;logTries=0;}
bool takeRewrite(){bool r=rewrite;rewrite=false;return r;}
Stats stats(){
  Stats s=numbers;s.sd=sdWrite;s.importing=on&&job.active;s.importFailed=job.failed;s.spoolFull=on&&!sdWrite&&!spoolSpace;s.spooled=spool;
  for(unsigned i=0;i<jobCount;i++)if(queued(i).store)s.queued++;
  return s;
}
uint32_t spoolRows(){return on&&sdWrite?spool:0;}
bool spoolRow(uint32_t index,ChatMessage& m){unsigned got;return readRecords(flashPath("history.spool"),index,1,mem->record,got)&&got==1&&decode(mem->record,m);}

// No storage access here: it is called while a packet is received.
void enqueue(const ChatMessage& m,bool log,bool merging){
  if(!on||m.game)return;
  uint64_t key=keyOf(m);
  for(unsigned i=0;i<jobCount;i++){
    auto& q=queued(i);if(q.key!=key||!same(q.m,m))continue;
    q.m=m;q.log=q.log||log;q.store=true;q.merge=q.merge&&merging;return;
  }
  if(jobCount==QueueMax){ // the oldest one the log already has is copied from there later
    unsigned i=0;while(i<jobCount&&(queued(i).log||!queued(i).logged))i++;
    if(i<jobCount)behind=true;else{i=0;numbers.dropped++;}
    queued(i).log=queued(i).store=false;release(i);
  }
  queued(jobCount++)={m,key,log,true,merging,false};
}
bool tick(){
  if(!on)return false;
  if(logStep())return true;
  if(job.active){if(backoff())return false;importStep();return true;}
  // Before the queue: what is there is newer.
  if(behind&&sdWrite&&!job.failed){forget();job=Import();wantLog(CardLog);job.deep=true;importStart();behind=false;return true;}
  if(storeStep())return true;
  if(pending())return false;
  if((syncDue||storedRows>=SyncEvery)&&canSync()){sync();return true;}
  return false;
}
void flush(){
  if(!on)return;
  uint32_t start=millis();
  for(unsigned i=0;i<4096&&jobCount&&millis()-start<1500;i++)if(!logStep()&&(job.active||!storeStep()))break;
  if((syncDue||storedRows)&&canSync())sync();
}

bool count(uint64_t chat,uint32_t& total){
  total=0;uint32_t bytes;if(!on||!sdRead||!sizeOf(chatPath(chat),bytes))return false;total=bytes/RecordSize;return true;
}
bool read(uint64_t chat,uint32_t first,unsigned n,ChatMessage* rows,bool* valid,unsigned& got){
  got=0;if(!on||!sdRead||!n||n>ReadMax)return false;
  auto row=[&](unsigned i,const uint8_t* data){valid[i]=decode(data,rows[i])&&chatOf(rows[i])==chat;};
  String path=chatPath(chat);errno=0;bool ok=readRecords(path,first,n,mem->block,got);int e=errno;uint32_t total;
  if(!ok||got<n){
    if(!count(chat,total)||(!ok&&transient(e))){got=0;return false;}
    unsigned have=first<total?min(uint32_t(n),total-first):0;
    if(!ok||got<have){ // a part of the file is unreadable: record by record, if it is not the card
      if(!cardReads()){got=0;return false;}
      got=have;for(unsigned i=0;i<got;i++){unsigned one;valid[i]=false;if(readRecords(path,first+i,1,mem->record,one)&&one)row(i,mem->record);}
      return true;
    }
  }
  for(unsigned i=0;i<got;i++)row(i,mem->block+i*RecordSize);
  return true;
}

void ChatCursor::close(){
  if(dir)::closedir(static_cast<DIR*>(dir));
  dir=nullptr;
}
ChatCursor::Result ChatCursor::next(uint64_t& chat,uint32_t& records){
  if(!ready()){close();return Error;}
  if(!dir)dir=::opendir(sdPath("history").c_str());
  if(!dir)return Error;
  errno=0;const auto* entry=::readdir(static_cast<DIR*>(dir));
  if(!entry){auto result=errno?Error:End;close();return result;}
  if(strlen(entry->d_name)!=16+sizeof(Suffix)-1)return Skip;
  char* end=nullptr;chat=strtoull(entry->d_name,&end,16);
  if(end!=entry->d_name+16||strcasecmp(end,Suffix))return Skip;
  return count(chat,records)?File:Unreadable;
}

// --- The window ---
View view;
bool View::open(uint64_t chat,const ChatMessage* around){
  close();if(!ready())return false;
  void* p=allocate(sizeof(ChatMessage)*(Capacity+ReadMax));if(!p)return false;
  rows=static_cast<ChatMessage*>(p);id=chat;anchored=around;if(around)anchor=*around;
  state=Locate;opening=true;changes++;return true;
}
bool View::openAt(uint64_t chat,uint32_t index){
  if(index==UINT32_MAX||!open(chat))return false;
  position=index;return true;
}
void View::close(){
  position=UINT32_MAX;
  if(rows){free(rows);changes++;}
  rows=nullptr;state=Idle;used=want=0;low=high=records=0;error=anchored=opening=false;
}
bool View::older(){if(!rows||state!=Idle||!low)return false;state=Older;want=Step;error=false;return true;}
bool View::newer(){if(!rows||state!=Idle||high>=records)return false;state=Newer;want=Step;error=false;return true;}
void View::tick(){
  if(!rows||state==Idle||error)return;
  auto failure=[&]{error=true;changes++;if(state!=Locate)state=Idle;};
  if(state==Locate){
    Tail* t=&tailOf(id);if(!t->opened){failure();return;}
    if(anchored){Result r=loadTail(*t);if(r==Fail){if(cardReads())t->ready=true;else failure();}if(r!=Done)return;} // unreadable: open at the end
    records=t->count;low=high=records;
    if(position!=UINT32_MAX){
      if(position>=records){failure();return;}
      low=high=min(records,position+1+Step/2);
    }
    if(anchored){const auto& s=slotOf(keyOf(anchor));if(s.key&&s.index<records)low=high=min(records,s.index+1+Step/2);}
    state=low?Older:Idle;opening=low>0;want=2*Step;changes++;return;
  }
  bool back=state==Older;
  unsigned n=min(want,ReadMax),got=0;n=back?min(uint32_t(n),low):min(uint32_t(n),records-high);
  uint32_t first=back?low-n:high;bool valid[ReadMax];
  // New rows are read behind the full window, then moved in front of it when they are older.
  if(n&&(!read(id,first,n,rows+used,valid,got)||got!=n)){failure();return;}
  unsigned kept=0;uint32_t fresh[ReadMax];
  for(unsigned i=0;i<n;i++)if(valid[i]){if(kept!=i)rows[used+kept]=rows[used+i];fresh[kept++]=first+i;}
  if(back){
    std::rotate(rows,rows+used,rows+used+kept);memmove(numbers+kept,numbers,used*sizeof *numbers);memcpy(numbers,fresh,kept*sizeof *numbers);
    used+=kept;low=first;if(used>Capacity){used=Capacity;high=numbers[used-1]+1;}
  }else{
    memcpy(numbers+used,fresh,kept*sizeof *numbers);used+=kept;high=first+n;
    if(used>Capacity){unsigned extra=used-Capacity;used=Capacity;memmove(rows,rows+extra,used*sizeof *rows);memmove(numbers,numbers+extra,used*sizeof *numbers);low=numbers[0];}
  }
  want-=min(want,n);if(!want||(back?!low:high>=records)){state=Idle;opening=false;}
  changes++;
}
void View::written(uint64_t chat,uint32_t index,const ChatMessage& m){
  if(!rows||chat!=id||state==Locate)return;
  if(index>=records){records=index+1;changes++;}
  for(unsigned i=0;i<used;i++)if(numbers[i]==index){rows[i]=m;changes++;return;}
}

// --- The reply ---
ArchiveReply::~ArchiveReply(){closeDir();free(rows);}
void ArchiveReply::closeDir(){if(dir)::closedir(static_cast<DIR*>(dir));dir=nullptr;}
void ArchiveReply::fail(){valid=false;done=true;text="";offset=0;closeDir();}
bool ArchiveReply::begin(const String& args){
  closeDir();free(rows);rows=nullptr;text="";offset=0;problem="";done=true;valid=true;comma=false;block=0;
  auto refuse=[&](const char* why){problem=why;valid=false;return false;};
  if(!ready())return refuse(importing()?"archive is being prepared":"no SD card");
  if(args=="chats"){
    chats=true;dir=::opendir(sdPath("history").c_str());if(!dir)return refuse("archive read");
    text="[";done=false;return true;
  }
  chats=false;char name[20]="",from[12]="",amount[12]="",rest=0;
  int n=sscanf(args.c_str(),"%19s %11s %11s %c",name,from,amount,&rest);
  char* e=nullptr;id=!strcmp(name,"ALL")?meshmesh::Broadcast:strtoull(name,&e,16);
  if(n<1||n>3||(e&&*e)||name[0]=='-')return refuse("archive chats | ID [BEFORE] [COUNT]");
  uint32_t total;if(!count(id,total))return refuse("archive read");
  auto number=[](const char* s,uint32_t& v){char* e=nullptr;v=strtoul(s,&e,10);return isdigit((unsigned char)*s)&&!*e;};
  uint32_t before=total,rows_=32;
  if((n>1&&strcmp(from,"-")&&!number(from,before))||(n>2&&!number(amount,rows_))||!rows_)return refuse("archive chats | ID [BEFORE] [COUNT]");
  end=min(before,total);at=end-min(end,min(rows_,uint32_t(64)));
  rows=static_cast<ChatMessage*>(allocate(sizeof(ChatMessage)*ReadMax));if(!rows)return refuse("archive memory");
  text="{\"chat\":\""+meshRadio.idText(id)+"\",\"total\":"+String(total)+",\"first\":"+String(at)+",\"messages\":[";
  done=false;return true;
}
void ArchiveReply::next(){
  if(chats){
    for(;;){
      errno=0;const auto* entry=::readdir(static_cast<DIR*>(dir));
      if(!entry){if(errno){fail();return;}closeDir();text="]\n";done=true;return;}
      char* e=nullptr;if(strlen(entry->d_name)!=16+sizeof(Suffix)-1)continue;
      uint64_t chat=strtoull(entry->d_name,&e,16);if(e!=entry->d_name+16||strcasecmp(e,Suffix))continue;
      uint32_t total;if(!count(chat,total)){fail();return;}
      StaticJsonDocument<512> item;
      item["chat"]=meshRadio.idText(chat);item["count"]=total;
      // A replacement SD can have the same chat and row count. The first
      // record identifies its history without exposing text in a checkpoint.
      if(total){
        ChatMessage first;unsigned got=0;bool validFirst=false;
        if(read(chat,0,1,&first,&validFirst,got)&&got&&validFirst){
          char generation[32];snprintf(generation,sizeof generation,"%08X%08X%08X",
            unsigned(first.session),unsigned(first.id),unsigned(first.timestamp));
          item["generation"]=generation;
        }
      }
      // Only public metadata. A room or a channel is never a direct conversation.
      const uint8_t* key=nullptr;const char* name=nullptr;
      if(!channels::isChannel(chat)){
        if(const Peer* p=meshRadio.findContact(chat)){
          if(p->type==1){key=p->publicKey;name=p->name;}
        }
#if !defined(MM_HISTORY_HOST)
        else if(const auto* n=nodebook::find(chat);n&&n->type==1){key=n->key;name=n->name;}
#endif
      }
      char hex[65];
      if(key){
        for(int i=0;i<32;i++)snprintf(hex+i*2,3,"%02X",key[i]);
        item["peer"]=hex;item["name"]=name;
      }
      if(comma)text=",";
      size_t previous=text.length();serializeJson(item,text);
      if(item.overflowed()||text.length()!=previous+measureJson(item)){fail();return;}
      comma=true;return;
    }
  }
  for(;;){
    if(at>=end){text="]}\n";done=true;return;}
    if(!block||at>=blockAt+block){
      unsigned want=min(end-at,uint32_t(ReadMax));block=0;
      if(!read(id,at,want,rows,good,block)||block!=want){fail();return;}
      blockAt=at;
    }
    unsigned i=at-blockAt;at++;if(!good[i])continue;
    StaticJsonDocument<1024> d;historyJsonRecord(d,rows[i]);d["index"]=at-1;
    if(rows[i].outgoing){d["app"]=rows[i].app;d["sent_stamp"]=rows[i].sentStamp;}
    size_t bytes=measureJson(d);
    String row;if(d.overflowed()||!row.reserve(bytes+1)){fail();return;}
    serializeJson(d,row);if(row.length()!=bytes){fail();return;}
    if(comma)text=",";
    text+=row;comma=true;return;
  }
}
const uint8_t* ArchiveReply::peek(size_t& size){
  if(!text.length()&&!done)next();
  size=text.length()-offset;return size?reinterpret_cast<const uint8_t*>(text.c_str()+offset):nullptr;
}
void ArchiveReply::advance(size_t size){offset+=size;if(offset>=text.length()){text="";offset=0;}}

#if MM_UI_PREVIEW
void previewRoots(const char* sd,const char* flash){sdRoot=sd;flashRoot=flash;begin();}
#endif
}
#endif
