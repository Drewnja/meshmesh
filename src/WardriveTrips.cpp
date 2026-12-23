// Trips of the wardrive log on the M9 (include/WardriveTrips.h, docs/wardrive.md).
//
// The log is the source: a point goes there first, and the copier below follows it with the trip's file. After a reset,
// a missing card or a failed write it finds the last record of the file in the log and goes on from there, so a point is
// neither lost nor copied twice while the log still keeps it. Files are only appended to, except for their head, and are
// never opened in a way that empties them: a card that fails for a moment also says "no such file".
// A point belongs to a trip by its tag alone, never by its time: the clock may be corrected on the way.
#include "WardriveTrips.h"
#if defined(MM_BOARD_M9)
#include "BlobStore.h"
#include "M9Storage.h"
#include "M9Coverage.h"
#include "MeshRadio.h"
#include "Config.h"
#include "App.h"
#include <new>
#if !defined(MM_UI_PREVIEW)
#include <SD.h>
#include <esp_heap_caps.h>
#include <esp_system.h>
#endif
namespace wdtrips {
using wardrive::Point;
namespace {
#if defined(MM_UI_PREVIEW)
using Fs=PreviewLittleFs;
Fs* card(){return hardware.sdOk?&LittleFS:nullptr;}
File folder(Fs&,const char* path){return File::directory(path);}
void* grab(size_t size){return malloc(size);}
uint32_t chance(){return uint32_t(rand())*2654435761u;}
#else
using Fs=fs::FS;
Fs* card(){return hardware.sdOk?static_cast<Fs*>(&SD):nullptr;}
File folder(Fs& f,const char* path){return f.open(path,FILE_READ);}
uint32_t chance(){return esp_random();}
constexpr size_t Reserve=768*1024; // PSRAM left to the map tiles, the motion compositor and the picture viewer
void* grab(size_t size){return heap_caps_get_free_size(MALLOC_CAP_SPIRAM)<Reserve+size?nullptr:heap_caps_malloc(size,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);}
#endif
constexpr char Dir[]="/meshmesh/wardrive";
constexpr uint32_t ListMagic=0x4d575401,TripMagic=0x4d575402,HeadMagic=0x54445731; // "1WDT"
constexpr uint32_t BatchGap=20000,Retry=15000,LogRetry=2000,SaveGap=60000,LongGap=3*3600;
constexpr unsigned Chunk=160; // records a step: under 4 KB
constexpr uint8_t BadFile=64;  // Trip::flags, until the next start: its file failed again and again, the others go first

struct Head {uint32_t magic=HeadMagic;uint16_t version=1,record=sizeof(Point);Trip trip;char antenna[AntennaName+1]={};uint8_t reserved[512-8-112-24-4]={};uint32_t check=0;};
static_assert(sizeof(Head)==512,"head of a trip file");
struct ListHead {uint32_t magic=0,generation=0,check=0;uint16_t trips=0,number=0;uint8_t antennas=0,tag=0,planAntenna=0,planMode=0,nets=0,spare[3]={};};
static_assert(sizeof(ListHead)==24,"head of the list");
// In PSRAM: the list, oldest first, and the buffers of the steps.
struct Data {Trip trips[MaxTrips];Antenna antennas[MaxAntennas];Point buffer[Chunk];bool filed[MaxTrips];uint8_t byTag[256],inLog[32];};
#if MM_M9_EXTERNAL_OBJECTS
Data& data=m9Storage<Data>();
#else
Data& data=*new Data();
#endif
unsigned tripCount=0,antennaCount=0;uint16_t lastNumber=0;uint8_t lastTag=0;uint32_t generation=0;
uint32_t changes=1,structure=1,recording=0; // recording: the ID of the trip being recorded
Plan next;
bool listDirty=false,coverageLost=false,started=false;uint32_t saveAt=0,statsAt=0,secondAt=0;
int8_t tailRing[TailSize];unsigned tailCount=0; // tailCount: all of them, the ring holds the newest

uint32_t clockNow(){return MeshRadio::clockSet()?uint32_t(time(nullptr)):0;}
Trip* get(uint32_t id){if(id)for(unsigned i=tripCount;i--;)if(data.trips[i].id==id)return &data.trips[i];return nullptr;}
void changed(bool soon=true){changes++;if(!listDirty){listDirty=true;saveAt=millis()+(soon?700:5000);}}
String path(uint32_t id){char b[48];snprintf(b,sizeof b,"%s/%08lX.wdt",Dir,(unsigned long)id);return b;}
float way(int32_t aLat,int32_t aLon,int32_t bLat,int32_t bLon){
 const double k=M_PI/180e6;double x=double(bLon-aLon)*k*cos(double(aLat+bLat)*0.5*k),y=double(bLat-aLat)*k;return float(sqrt(x*x+y*y)*6371000.0);}
// A name as it is stored: no control characters, cut at a whole character.
bool cleanName(const String& from,char* to,size_t size){
 String s=from;s.trim();if(!meshmesh::validUtf8((const uint8_t*)s.c_str(),s.length()))return false;
 size_t n=0;for(size_t i=0;i<s.length()&&n+1<size;i++)if(uint8_t(s[i])>=32&&s[i]!=127)to[n++]=s[i];
 while(n&&!meshmesh::validUtf8((const uint8_t*)to,n))n--;
 while(n&&to[n-1]==' ')n--;
 memset(to+n,0,size-n);return true;
}
uint8_t sealOf(const Point& p){uint32_t h=blob::checksum(&p,offsetof(Point,spare));return uint8_t(h^h>>8^h>>16^h>>24);}
bool sound(const Point& p){return p.kind<=wardrive::Echo&&p.flags<16&&p.size<=8&&wdgrid::valid(p.lat,p.lon)&&p.spare==sealOf(p);}
bool samePoint(const Point& a,const Point& b){return !memcmp(&a,&b,offsetof(Point,spare));}
bool owns(const Trip& t,const Point& p){return t.tag&&p.spare==t.tag;}
void count(Trip& t,const Point& p){
 t.points++;if(p.kind==wardrive::Ping){t.pings++;t.heard+=p.count>0;return;}
 if(!p.size||(p.flags&wardrive::SenderKey&&!(p.flags&wardrive::Reply)))return;
 int b=p.snr<-36?0:min(7,1+(p.snr+36)/12);if(t.bins[b]<65535)t.bins[b]++;
}
struct Place {bool known=false;int32_t lat=0,lon=0;} here; // of the active trip
void travel(Trip& t,Place& from,int32_t lat,int32_t lon,uint32_t seconds){
 if(!from.known){from={true,lat,lon};return;}
 float m=way(from.lat,from.lon,lat,lon);if(m<15)return;             // standing still: the noise of the receiver
 if(m<=max(1u,seconds)*70.0f)t.metres+=lroundf(m);from={true,lat,lon}; // a jump of the receiver is not a way
}
// Reading the log for one purpose. A failure is tried again after a pause; the fifth gives up the rest of that log file.
struct Reader {
 uint8_t fails=0;uint32_t retryAt=0;
 bool waits() const{return fails&&int32_t(millis()-retryAt)<0;}
 bool failed(){if(++fails<5){retryAt=millis()+LogRetry;return false;}fails=0;return true;} // true: give up
 unsigned read(uint32_t& at,unsigned max,bool* skipped=nullptr){
  unsigned n=wardrive::logRead(at,data.buffer,max);if(n){fails=0;return n;}
  if(failed()){at=wardrive::logSkip(at);if(skipped)*skipped=true;}
  return 0;}
};

// --- The list in two slots; the newer whole one counts.
String slot(unsigned g){return String("/meshmesh/wd-trips.")+String(g&1);}
uint32_t listCheck(ListHead h,const void* trips,const void* antennas){
 h.check=0;uint32_t c=blob::checksum(&h,sizeof h);c=blob::checksum(trips,h.trips*sizeof(Trip),c);return blob::checksum(antennas,h.antennas*sizeof(Antenna),c);}
bool loadSlot(unsigned n,ListHead& h){
 File f=LittleFS.open(slot(n).c_str(),FILE_READ);if(!f)return false;
 bool ok=f.read((uint8_t*)&h,sizeof h)==sizeof h&&h.magic==ListMagic&&h.trips<=MaxTrips&&h.antennas<=MaxAntennas&&
  f.size()==sizeof h+h.trips*sizeof(Trip)+h.antennas*sizeof(Antenna)&&
  f.read((uint8_t*)data.trips,h.trips*sizeof(Trip))==h.trips*sizeof(Trip)&&f.read((uint8_t*)data.antennas,h.antennas*sizeof(Antenna))==h.antennas*sizeof(Antenna);
 f.close();return ok&&h.check==listCheck(h,data.trips,data.antennas);
}
void loadList(){
 tripCount=antennaCount=0;if(!hardware.fsOk)return;
 ListHead h[2];bool ok[2]={loadSlot(0,h[0]),loadSlot(1,h[1])};if(!ok[0]&&!ok[1])return;
 unsigned best=!ok[0]||(ok[1]&&int32_t(h[1].generation-h[0].generation)>0);
 if(!best&&!loadSlot(0,h[0]))return;
 if(best&&!loadSlot(1,h[1]))return;
 auto& l=h[best];tripCount=l.trips;antennaCount=l.antennas;lastNumber=l.number;lastTag=l.tag;generation=l.generation;
 next.antenna=l.planAntenna;next.mode=l.planMode<=MeshCoreTel?l.planMode:uint8_t(ListenPing);next.nets=l.nets;
 for(unsigned i=0;i<tripCount;i++){data.trips[i].name[TripName]=0;data.trips[i].flags&=~BadFile;}
 for(unsigned i=0;i<antennaCount;i++)data.antennas[i].name[AntennaName]=0;
}
bool saveList(){
 if(!hardware.fsOk)return false;
 ListHead h;h.magic=ListMagic;h.generation=generation+1;h.trips=tripCount;h.antennas=antennaCount;h.number=lastNumber;h.tag=lastTag;h.planAntenna=next.antenna;h.planMode=next.mode;h.nets=next.nets;
 h.check=listCheck(h,data.trips,data.antennas);
 LittleFS.mkdir("/meshmesh");String name=slot(h.generation);File f=LittleFS.open(name.c_str(),FILE_WRITE);if(!f)return false;
 size_t trips=tripCount*sizeof(Trip),antennas=antennaCount*sizeof(Antenna);
 bool ok=f.write((const uint8_t*)&h,sizeof h)==sizeof h&&f.write((const uint8_t*)data.trips,trips)==trips&&f.write((const uint8_t*)data.antennas,antennas)==antennas;
 f.close();if(!ok)return false;
 f=LittleFS.open(name.c_str(),FILE_READ);ok=f&&f.size()==sizeof h+trips+antennas;if(f)f.close();
 if(ok)generation=h.generation;
 return ok;
}
void saveActive(){if(const Trip* t=get(recording))blob::save("/meshmesh/wdtrip",TripMagic,*t);statsAt=millis()+SaveGap;}

// --- The file of a trip.
bool readHead(Fs& s,uint32_t id,Head& h){
 File f=s.open(path(id).c_str(),FILE_READ);if(!f)return false;bool ok=f.read((uint8_t*)&h,sizeof h)==sizeof h;f.close();
 return ok&&h.magic==HeadMagic&&h.record==sizeof(Point)&&h.trip.id==id&&h.check==blob::checksum(&h,offsetof(Head,check));}
bool writeHead(Fs& s,const Trip& t){ // the file exists
 std::unique_ptr<Head> h(new(std::nothrow) Head());if(!h)return false;
 h->trip=t;h->trip.flags&=Mixed;h->trip.tag=0;if(auto* a=antennaById(t.antenna))memcpy(h->antenna,a->name,sizeof h->antenna);
 h->check=blob::checksum(h.get(),offsetof(Head,check));
 File f=s.open(path(t.id).c_str(),"r+");if(!f)return false;
 bool ok=f.seek(0)&&f.write((const uint8_t*)h.get(),sizeof *h)==sizeof *h;f.close();return ok;
}

// --- The copier: from the log to the files, one trip at a time.
struct Copier {
 enum Step:uint8_t {Open,Tail,Search,Ready} step=Open;
 uint32_t id=0,at=0,stored=0,tail=0,search=0,retryAt=0,batchAt=0;uint8_t fails=0;
 Point last{};Trouble trouble=Fine;Reader log;
 uint32_t counted=0;Trip sum; // Recount: records of the file already counted, and the numbers
} copier;
void setTrouble(Trouble t){if(copier.trouble!=t){copier.trouble=t;changes++;}}
void copyFailed(Trip& t,Trouble why){
 setTrouble(why);copier.step=Copier::Open;copier.retryAt=millis()+(why==NoCard?3000:Retry);
 if(why==CardError&&t.id!=recording&&++copier.fails>=3){t.flags|=BadFile;copier.fails=0;} // this file, perhaps, not the card
}
bool fileSize(Fs& s,const char* name,uint32_t& size){File f=s.open(name,FILE_READ);if(!f)return false;size=f.size();f.close();return true;}
bool readRecords(Fs& s,uint32_t id,uint32_t from,unsigned n){
 File f=s.open(path(id).c_str(),FILE_READ);
 bool ok=f&&f.seek(sizeof(Head)+from*sizeof(Point))&&f.read((uint8_t*)data.buffer,n*sizeof(Point))==n*sizeof(Point);if(f)f.close();return ok;}
bool copyOpen(Fs& s,Trip& t){
 s.mkdir("/meshmesh");s.mkdir(Dir);String name=path(t.id);uint32_t size=0;
 copier.stored=copier.counted=0;copier.sum=Trip();copier.at=wardrive::logFirst();
 if(!fileSize(s,name.c_str(),size)){ // no file, or the card failed: appending creates one and leaves an existing one as it is
  File f=s.open(name.c_str(),FILE_APPEND);if(!f)return false;
  f.close();if(!fileSize(s,name.c_str(),size))return false;}
 if(size<sizeof(Head)){ // new, or only a part of the head was written
  if(!writeHead(s,t))return false;
  if(t.stored||t.flags&OnCard)t.flags|=Recount; // another card
  t.flags|=OnCard;t.stored=0;changed();copier.step=Copier::Ready;return true;}
 uint32_t part=(size-sizeof(Head))%sizeof(Point);
 if(part){ // cut in the middle of a record: filled up, and skipped by its checksum
  uint8_t fill[sizeof(Point)];memset(fill,0xff,sizeof fill);File f=s.open(name.c_str(),FILE_APPEND);if(!f)return false;
  size_t n=f.write(fill,sizeof(Point)-part);f.close();if(n!=sizeof(Point)-part)return false;size+=n;}
 t.flags|=OnCard|Recount;changed();
 copier.stored=copier.tail=(size-sizeof(Head))/sizeof(Point);copier.step=Copier::Tail;return true;
}
// The last whole record of the file, from its end.
bool copyTail(Fs& s,const Trip& t){
 if(!copier.tail){copier.step=Copier::Ready;return true;} // nothing whole in it
 unsigned n=min<uint32_t>(copier.tail,Chunk);if(!readRecords(s,t.id,copier.tail-n,n))return false;
 copier.tail-=n;
 while(n--)if(sound(data.buffer[n])){copier.last=data.buffer[n];copier.search=wardrive::logSaved();copier.step=Copier::Search;break;}
 return true;
}
// Its place in the log. When the log does not hold it any more, all of the log is newer.
bool copySearch(){
 uint32_t first=wardrive::logFirst(),from=copier.search>first+Chunk?copier.search-Chunk:first;
 if(copier.search<=first){copier.at=first;copier.step=Copier::Ready;return true;}
 unsigned want=copier.search-from,n=wardrive::logRead(from,data.buffer,want);
 for(unsigned i=n;i--;)if(samePoint(data.buffer[i],copier.last)){copier.log.fails=0;copier.at=from+i+1;copier.step=Copier::Ready;return true;}
 if(n==want){copier.log.fails=0;copier.search=from;return true;}
 if(!copier.log.failed()){setTrouble(LogError);return false;}
 copier.at=copier.search;copier.step=Copier::Ready;return true; // unreadable: what was looked through is newer for certain
}
// The next records of the log. false: a failed write.
bool copyBatch(Fs& s,Trip& t){
 copier.at=max(copier.at,wardrive::logFirst());uint32_t from=copier.at;
 unsigned n=copier.log.read(copier.at,min<uint32_t>(Chunk,wardrive::logSaved()-copier.at)),kept=0;
 if(!n){setTrouble(LogError);return true;}
 for(unsigned i=0;i<n;i++){Point p=data.buffer[i];if(!owns(t,p))continue;p.spare=sealOf(p);if(sound(p))data.buffer[kept++]=p;}
 if(kept){
  File f=s.open(path(t.id).c_str(),FILE_APPEND);if(!f)return false;
  size_t before=f.size(),bytes=kept*sizeof(Point);bool whole=before==sizeof(Head)+copier.stored*sizeof(Point);
  size_t done=whole?f.write((const uint8_t*)data.buffer,bytes):0;f.close();if(done!=bytes)return false;
  uint32_t after=0;if(!fileSize(s,path(t.id).c_str(),after)||after!=before+bytes)return false;
  copier.stored+=kept;t.stored+=kept;
 }
 copier.at=from+n;setTrouble(Fine);return true;
}
// After a reset or a card error the numbers of the list are older than the points: counted again, first the file, then
// what only the log has. They are replaced at once. A reset takes up to 16 points that were
// only in RAM along with it: they were never recorded. More than that missing is a loss, and the greater number stays. 0: failed.
int copyCount(Fs& s,Trip& t){
 if(copier.counted<copier.stored){
  unsigned n=min<uint32_t>(Chunk,copier.stored-copier.counted);if(!readRecords(s,t.id,copier.counted,n))return 0;
  for(unsigned i=0;i<n;i++)if(sound(data.buffer[i]))count(copier.sum,data.buffer[i]);
  copier.counted+=n;if(copier.counted<copier.stored)return 1;}
 Trip all=copier.sum;
 for(uint32_t at=max(copier.at,wardrive::logFirst()),end=wardrive::logEnd();at<end;){
  unsigned n=wardrive::logRead(at,data.buffer,min<uint32_t>(Chunk,end-at));if(!n){copier.retryAt=millis()+LogRetry;return 1;}
  for(unsigned i=0;i<n;i++)if(owns(t,data.buffer[i]))count(all,data.buffer[i]);
  at+=n;}
 t.stored=copier.sum.points;t.flags&=~Recount;
 if(all.points+16>=t.points){t.points=all.points;t.pings=all.pings;t.heard=all.heard;memcpy(t.bins,all.bins,sizeof t.bins);}
 changed();return 1;
}
// One step; false: nothing to do now.
bool copyStep(bool all){
 uint32_t now=millis();if(copier.log.waits()||(!all&&copier.retryAt&&int32_t(now-copier.retryAt)<0))return false;
 Trip* t=nullptr;for(unsigned i=0;i<tripCount&&!t;i++){auto& x=data.trips[i];if(x.flags&Behind&&x.id!=recording&&!(x.flags&BadFile))t=&x;}
 if(!t)t=get(recording);
 Fs* s=card();
 if(!t){
  for(unsigned i=0;i<tripCount&&s;i++){auto& x=data.trips[i];if(!(x.flags&HeadOld)||x.flags&Behind)continue;
   if(x.flags&OnCard&&!writeHead(*s,x)){copier.retryAt=now+Retry;return false;}
   x.flags&=~HeadOld;listDirty=true;return true;}
  copier.id=0;bool bad=false;for(unsigned i=0;i<tripCount;i++)bad|=data.trips[i].flags&BadFile;setTrouble(bad?CardError:Fine);return false;}
 if(copier.id!=t->id){copier.id=t->id;copier.step=Copier::Open;copier.fails=0;copier.log=Reader();}
 if(!s){copyFailed(*t,NoCard);return false;}
 if(copier.step==Copier::Open||copier.step==Copier::Tail){
  if(copier.step==Copier::Open?copyOpen(*s,*t):copyTail(*s,*t))return true;
  copyFailed(*t,CardError);return false;}
 if(copier.step==Copier::Search)return copySearch();
 bool live=t->id==recording;if(!live&&wardrive::logEnd()!=wardrive::logSaved())wardrive::logFlush();
 uint32_t waiting=wardrive::logSaved()-min(copier.at,wardrive::logSaved());
 if(waiting&&(!live||all||waiting>=Chunk||int32_t(now-copier.batchAt)>=0)){
  if(!copyBatch(*s,*t)){copyFailed(*t,CardError);return false;}
  copier.batchAt=now+BatchGap;copier.fails=0;return !copier.log.waits();}
 if(t->flags&Recount&&!all){if(copyCount(*s,*t))return true;copyFailed(*t,CardError);return false;}
 if(!waiting)setTrouble(Fine);
 if(live||t->flags&Recount)return false;
 t->flags&=~(Behind|HeadOld);if(!writeHead(*s,*t))t->flags|=HeadOld;
 copier.id=0;changed();return true;
}

// --- Files that are not in the list: another M9's card, or a list that was lost.
struct Finder {enum Step:uint8_t {Off,Look,Read} step=Look;File dir;uint32_t unknown[16]={};unsigned count=0;uint32_t at=0;bool seen=false;Trip trip;Place place;} finder;
void insertTrip(const Trip& t){
 unsigned i=tripCount++; // the trip being recorded stays the last
 while(i&&(data.trips[i-1].id==recording||(t.started&&data.trips[i-1].started>t.started))){data.trips[i]=data.trips[i-1];i--;}
 data.trips[i]=t;structure++;changed();
}
// 16 files at a time; the folder stays open and the search goes on from there.
void finderNext(){finder.at=0;if(finder.count)finder.count--;if(!finder.count)finder.step=finder.dir?Finder::Look:Finder::Off;}
bool findStep(){
 Fs* s=card();
 if(!s){if(finder.seen||finder.step!=Finder::Look){finder=Finder();}return false;}
 finder.seen=true;if(finder.step==Finder::Off)return false;
 if(finder.step==Finder::Look){
  if(!finder.dir){finder.dir=folder(*s,Dir);if(!finder.dir){finder.step=Finder::Off;return false;}}
  for(unsigned i=0;i<6;i++){
   if(finder.count==16){finder.step=Finder::Read;return true;}
   File f=finder.dir.openNextFile();
   if(!f){finder.dir.close();finder.dir=File();finder.step=finder.count?Finder::Read:Finder::Off;return true;}
   String name=f.name();f.close();name=name.substring(name.lastIndexOf('/')+1);char* end=nullptr;
   uint32_t id=strtoul(name.c_str(),&end,16);if(end!=name.c_str()+8||strcmp(end,".wdt")||id<16||get(id))continue;
   finder.unknown[finder.count++]=id;}
  return true;
 }
 uint32_t id=finder.unknown[finder.count-1];if(tripCount==MaxTrips){finder=Finder();finder.seen=true;finder.step=Finder::Off;return false;}
 if(!finder.at){
  std::unique_ptr<Head> h(new(std::nothrow) Head());if(!h)return false;
  Trip t;t.id=id;t.mode=Listen;
  if(readHead(*s,id,*h)){t=h->trip;t.name[TripName]=0;h->antenna[AntennaName]=0;t.antenna=h->antenna[0]?addAntenna(h->antenna):0;}
  else t.number=0;
  t.flags=(t.flags&Mixed)|OnCard;t.tag=0;t.points=t.pings=t.heard=t.metres=t.stored=0;memset(t.bins,0,sizeof t.bins);if(!t.number)t.number=++lastNumber;
  finder.trip=t;finder.at=sizeof(Head);finder.place=Place();
 }
 File f=s->open(path(id).c_str(),FILE_READ);unsigned n=0;
 bool more=f&&finder.at+sizeof(Point)<=f.size();if(more&&f.seek(finder.at))n=f.read((uint8_t*)data.buffer,Chunk*sizeof(Point))/sizeof(Point);
 bool failed=!f||(more&&!n);if(f)f.close();if(failed){finderNext();return true;} // not taken by halves: again after the next start
 Trip& t=finder.trip;
 for(unsigned i=0;i<n;i++){auto& p=data.buffer[i];if(!sound(p))continue;count(t,p);
  if(p.time){if(!t.started||p.time<t.started)t.started=p.time;if(p.time>t.ended)t.ended=p.time;}
  travel(t,finder.place,p.lat,p.lon,600);}
 finder.at+=n*sizeof(Point);if(n)return true;
 t.stored=t.points;if(!t.seconds&&t.ended>t.started)t.seconds=t.ended-t.started;
 if(t.points&&!get(id))insertTrip(t);
 finderNext();return true;
}

// --- The grid of the shown selections.
struct Memory {wdgrid::Grid grid;wdgrid::View view;};
Memory* memory=nullptr;wdgrid::Grid* map=nullptr;
struct Loader {bool on=false,failed=false,two=false,journal=false;Pick pick[2];uint32_t structure=0;unsigned index=0;uint32_t at=0,end=0,liveFrom=0,liveId=0,waitTo=0,retryAt=0;uint64_t done=0,all=0;uint8_t misses=0;Reader log;} loader; // liveId: read up to liveFrom from its file
bool picked(unsigned side,const Trip& t){return (!side||loader.two)&&loader.pick[side].has(t);}
bool pickedLoose(unsigned side){auto& p=loader.pick[side];return (!side||loader.two)&&(p.scope==Pick::All||(p.scope==Pick::OneTrip&&p.trip==Loose));}
void restart(){
 loader.on=true;loader.failed=loader.journal=false;loader.structure=structure;loader.index=0;loader.at=0;loader.waitTo=0;loader.done=0;loader.all=1;loader.liveId=0;loader.misses=0;loader.log=Reader();
 for(unsigned i=0;i<tripCount;i++)if(picked(0,data.trips[i])||picked(1,data.trips[i]))loader.all+=data.trips[i].points;
 map->clear();changes++;
}
bool load(const Pick& a,const Pick* b){
 if(map&&(loader.on||(loader.structure==structure&&!(loader.failed&&int32_t(millis()-loader.retryAt)>=0)))&&loader.pick[0]==a&&loader.two==bool(b)&&(!b||loader.pick[1]==*b))return true;
 if(!map){
  void* room=grab(sizeof(Memory));if(!room){loader.failed=true;return false;}
  memory=new(room) Memory;map=&memory->grid;map->revision=0;memory->view.clear(wdgrid::Level);}
 loader.pick[0]=a;loader.two=b;loader.pick[1]=b?*b:Pick();restart();return true;
}
void toGrid(const Trip* t,const Point& p){for(unsigned k=0;k<2;k++)if(t?picked(k,*t):pickedLoose(k))map->add(p,k);}
bool loadStep(){
 if(!loader.on)return false;
 if(loader.structure!=structure)restart();
 Fs* s=card();
 while(loader.index<tripCount){
  unsigned i=tripCount-1-loader.index;Trip& t=data.trips[i];
  if(!picked(0,t)&&!picked(1,t)){loader.index++;continue;}
  bool live=t.id==recording;
  if(!loader.at){ // how much of it is in the file
   data.filed[i]=false;
   if(!(t.flags&OnCard)){loader.index++;continue;} // the log has all there is
   if(!s||copier.trouble==CardError||loader.misses>1){loader.failed=true;loader.index++;continue;}
   if(t.flags&Behind){
    bool ready=live&&copier.id==t.id&&copier.step==Copier::Ready;
    if(!ready&&!(t.flags&BadFile)){if(!loader.waitTo)loader.waitTo=millis()+8000;if(int32_t(millis()-loader.waitTo)<0)return false;loader.failed=true;loader.index++;loader.waitTo=0;continue;}
    if(!ready)loader.failed=true;else{loader.liveId=t.id;loader.liveFrom=copier.at;loader.end=sizeof(Head)+copier.stored*sizeof(Point);}
   }
   File f=s->open(path(t.id).c_str(),FILE_READ);if(!f){loader.failed=true;loader.misses++;loader.index++;return true;}
   loader.misses=0;if(!live)loader.end=f.size();
   f.close();loader.waitTo=0;data.filed[i]=true;loader.at=sizeof(Head);
  }
  unsigned want=min<uint32_t>(Chunk,(loader.end-min(loader.at,loader.end))/sizeof(Point)),n=0;
  if(want){File f=s->open(path(t.id).c_str(),FILE_READ);if(f&&f.seek(loader.at))n=f.read((uint8_t*)data.buffer,want*sizeof(Point))/sizeof(Point);if(f)f.close();}
  for(unsigned k=0;k<n;k++)if(sound(data.buffer[k]))toGrid(&t,data.buffer[k]);
  if(want&&!n)loader.failed=true; // the card failed on the way: the picture is not whole
  loader.at+=n*sizeof(Point);loader.done+=n;if(!n||loader.at>=loader.end){loader.index++;loader.at=0;}
  return true;
 }
 if(!loader.journal){
  bool needed=pickedLoose(0)||pickedLoose(1);memset(data.byTag,0xff,sizeof data.byTag);
  for(unsigned i=0;i<tripCount;i++){auto& t=data.trips[i];if(!picked(0,t)&&!picked(1,t))continue;
   if(t.tag&&(!data.filed[i]||t.id==loader.liveId)){data.byTag[t.tag]=i;needed=true;}}
  loader.journal=true;loader.at=needed?wardrive::logFirst():wardrive::logEnd();
 }
 if(loader.log.waits())return false;
 loader.at=max(loader.at,wardrive::logFirst());unsigned n=0;
 if(loader.at<wardrive::logEnd()){n=loader.log.read(loader.at,Chunk,&loader.failed);if(!n)return true;}
 for(unsigned k=0;k<n;k++){auto p=data.buffer[k];if(!wdgrid::valid(p.lat,p.lon))continue;
  if(!p.spare){toGrid(nullptr,p);continue;}
  unsigned i=data.byTag[p.spare];if(i>=tripCount||!owns(data.trips[i],p)||(data.trips[i].id==loader.liveId&&loader.at+k<loader.liveFrom))continue;
  toGrid(&data.trips[i],p);}
 loader.at+=n;loader.done+=n;if(loader.at>=wardrive::logEnd()){loader.on=false;loader.retryAt=millis()+3000;changes++;}
 return true;
}

// In the background: points outside trips, and the tags the log still holds.
uint32_t looseFirst=UINT32_MAX,looseAt=0,loose=0;Reader scanLog;
void seen(const Point& p){if(p.spare)data.inLog[p.spare>>3]|=1<<(p.spare&7);else loose++;}
bool scanStep(){
 if(looseFirst!=wardrive::logFirst()){looseFirst=looseAt=wardrive::logFirst();loose=0;memset(data.inLog,0,sizeof data.inLog);}
 if(looseAt>=wardrive::logEnd()||scanLog.waits())return false;
 unsigned n=scanLog.read(looseAt,Chunk);if(!n)return false;
 for(unsigned i=0;i<n;i++)seen(data.buffer[i]);
 looseAt+=n;if(looseAt>=wardrive::logEnd())changes++;return true;
}

// Neither a trip nor a point of the log may have it: the tag alone tells whose a point is.
uint8_t freeTag(){
 while(scanStep()){} // done long before, except right after the start or a new log file
 for(int strict=1;strict>=0;strict--)for(unsigned k=0;k<255;k++){lastTag=lastTag==255?1:lastTag+1;bool taken=strict&&data.inLog[lastTag>>3]>>(lastTag&7)&1;
  for(unsigned i=0;i<tripCount;i++)taken|=data.trips[i].tag==lastTag;
  if(!taken)return lastTag;}
 return lastTag;
}
Trip& append(uint8_t antenna,uint8_t mode,const char* name){
 Trip t;do t.id=chance();while(t.id<16||get(t.id));
 t.started=clockNow();t.number=++lastNumber;t.tag=freeTag();t.antenna=antennaById(antenna)?antenna:0;t.mode=mode;t.flags=Recording|Behind;
 t.frequency=lround(config.frequency*1e6);t.bandwidth=lround(config.bandwidth*10);t.sf=config.sf;t.cr=config.cr;t.power=config.power;cleanName(name,t.name,sizeof t.name);
 data.trips[tripCount]=t;recording=t.id;tailCount=0;here=Place();secondAt=millis();statsAt=millis()+SaveGap;coverageLost=false;bool same=loader.structure==structure++;changed();
 if(same&&!loader.on)loader.structure=structure; // nothing to read yet: the shown grid stays
 return data.trips[tripCount++];
}
void closeTrip(){
 wardrive::endPing();coverage::stop();Trip* t=get(recording);if(!t){recording=0;return;}
 t->ended=clockNow();if(!t->ended&&t->started)t->ended=t->started+t->seconds;
 t->ended=max(t->ended,t->started);t->flags&=~Recording;recording=0;changed();
}
bool switchParts(bool passive,bool ping,bool nets){
 StaticJsonDocument<128> d;d["action"]="settings";d["passive"]=passive;d["ping"]=ping;d["nets"]=nets;return wardrive::command(d.as<JsonObjectConst>()).startsWith("OK");}
}

unsigned count(){return tripCount;}
const Trip* at(unsigned i){return i<tripCount?&data.trips[tripCount-1-i]:nullptr;}
const Trip* find(uint32_t id){return get(id);}
unsigned antennas(){return antennaCount;}
const Antenna* antenna(unsigned i){return i<antennaCount?&data.antennas[i]:nullptr;}
const Antenna* antennaById(uint8_t id){if(id)for(unsigned i=0;i<antennaCount;i++)if(data.antennas[i].id==id)return &data.antennas[i];return nullptr;}
uint8_t addAntenna(const String& name){
 Antenna a;if(!cleanName(name,a.name,sizeof a.name)||!a.name[0])return 0;
 for(unsigned i=0;i<antennaCount;i++)if(!strcmp(data.antennas[i].name,a.name))return data.antennas[i].id;
 if(antennaCount==MaxAntennas)return 0;
 do a.id++;while(antennaById(a.id));
 for(unsigned i=0;i<tripCount;i++)if(data.trips[i].antenna==a.id)data.trips[i].antenna=0;
 data.antennas[antennaCount++]=a;changed();return a.id;
}
bool renameAntenna(uint8_t id,const String& name){
 for(unsigned i=0;i<antennaCount;i++)if(data.antennas[i].id==id){Antenna a;if(!cleanName(name,a.name,sizeof a.name)||!a.name[0])return false;
  for(unsigned k=0;k<antennaCount;k++)if(k!=i&&!strcmp(data.antennas[k].name,a.name))return false;
  memcpy(data.antennas[i].name,a.name,sizeof a.name);for(unsigned k=0;k<tripCount;k++)if(data.trips[k].antenna==id)data.trips[k].flags|=HeadOld;changed();return true;}
 return false;
}
bool removeAntenna(uint8_t id){
 for(unsigned i=0;i<antennaCount;i++)if(data.antennas[i].id==id){for(;i+1<antennaCount;i++)data.antennas[i]=data.antennas[i+1];data.antennas[--antennaCount]=Antenna();
  for(unsigned k=0;k<tripCount;k++)if(data.trips[k].antenna==id){data.trips[k].antenna=0;data.trips[k].flags|=HeadOld;}
  if(next.antenna==id)next.antenna=0;structure++;changed();return true;}
 return false;
}
bool rename(uint32_t id,const String& name){Trip* t=get(id);if(!t||!cleanName(name,t->name,sizeof t->name))return false;t->flags|=HeadOld;changed();return true;}
bool setAntenna(uint32_t id,uint8_t antenna){Trip* t=get(id);if(!t||(antenna&&!antennaById(antenna)))return false;if(t->antenna!=antenna){t->antenna=antenna;t->flags|=HeadOld;structure++;changed();}return true;}
bool remove(uint32_t id){
 Trip* t=get(id);if(!t||id==recording)return false;Fs* s=card();
 if(!s&&(t->flags&OnCard||t->mode==MeshCoreTel))return false; // the file would come back with the card
 if(t->mode==MeshCoreTel&&!coverage::forget(id))return false;
 if(s){String name=path(id);
  // Not removed: there is no file, or the card failed. A card that lets the name be created and removed again has none.
  if(!s->remove(name.c_str())){if(t->flags&OnCard){File f=s->open(name.c_str(),FILE_APPEND);if(!f)return false;f.close();if(!s->remove(name.c_str()))return false;}else if(s->exists(name.c_str()))return false;}}
 if(copier.id==id)copier=Copier();
 for(unsigned i=t-data.trips;i+1<tripCount;i++)data.trips[i]=data.trips[i+1];
 data.trips[--tripCount]=Trip();structure++;changed();if(saveList())listDirty=false;return true; // at once: a reset would bring it back
}
uint32_t revision(){return changes;}
uint32_t looseCount(){return loose;}

Plan& plan(){return next;}
Started start(){
 if(get(recording))return Already;
 if(tripCount==MaxTrips)return ListFull;
 next.name[TripName]=0;Trip& t=append(next.antenna,next.mode,next.name);
 if(t.mode==MeshCoreTel&&!coverage::begin(t.id)){recording=0;lastNumber--;data.trips[--tripCount]=Trip();structure++;changed();return NoSd;}
 memset(next.name,0,sizeof next.name);
 switchParts(true,t.mode==ListenPing,next.nets);return Ok;
}
uint32_t finish(){
 uint32_t id=recording;if(!get(id))return 0;
 closeTrip();StaticJsonDocument<64> d;d["action"]="stop";wardrive::command(d.as<JsonObjectConst>());return id;
}
const Trip* active(){return get(recording);}
unsigned tail(int8_t* out){unsigned n=min(tailCount,TailSize);for(unsigned i=0;i<n;i++)out[i]=tailRing[(tailCount-n+i)%TailSize];return n;}
bool saved(uint32_t id){const Trip* t=get(id);return t&&!(t->flags&(Recording|Behind))&&t->stored>=t->points;}
uint32_t missing(uint32_t id){const Trip* t=get(id);return t&&!(t->flags&(Recording|Behind))&&t->points>t->stored?t->points-t->stored:0;}
bool unsaved(){
 if(wardrive::logFirst()==wardrive::logEnd())return false;
 for(unsigned i=0;i<tripCount;i++){auto& t=data.trips[i];if(!(t.flags&Behind)||!t.points)continue;
  if(!(t.id==copier.id&&copier.step==Copier::Ready&&copier.at>=wardrive::logEnd()))return true;}
 return false;}
Trouble trouble(){return coverageLost?CoverageLost:copier.trouble;}

uint8_t tag(){const Trip* t=get(recording);return t?t->tag:0;}
void add(const Point& p){
 Trip* t=p.spare?get(recording):nullptr;if(t&&t->tag!=p.spare)t=nullptr;
 if(t){if(!t->started&&p.time)t->started=p.time-min(p.time,t->seconds);count(*t,p);changes++;
  if(p.kind==wardrive::Ping?!p.count:p.size>0)tailRing[tailCount++%TailSize]=p.kind==wardrive::Ping?-128:p.snr;}
 if(map&&!loader.on&&(t||!p.spare)&&wdgrid::valid(p.lat,p.lon))toGrid(t,p);
 if(looseFirst==wardrive::logFirst()&&looseAt+1==wardrive::logEnd()){looseAt++;seen(p);}
}
void begin(){
 loadList();recording=0;copier=Copier();finder=Finder();started=false;coverageLost=false;listDirty=false;here=Place();looseFirst=UINT32_MAX;scanLog=Reader();
 Trip last;bool have=hardware.fsOk&&blob::load("/meshmesh/wdtrip",TripMagic,last);
 for(unsigned i=0;i<tripCount;i++){auto& t=data.trips[i];if(!(t.flags&Recording))continue;
  if(have&&last.id==t.id&&last.points>=t.points){uint8_t antenna=t.antenna,flags=t.flags|last.flags;char name[TripName+1];memcpy(name,t.name,sizeof name);t=last;t.antenna=antenna;t.flags=flags;memcpy(t.name,name,sizeof name);}
  t.flags|=Recount; // the numbers are up to a minute old
  uint32_t now=clockNow(),seen=t.started?t.started+t.seconds:0;
  bool on=wardrive::settings.passive||wardrive::settings.ping;
  if(on&&i+1==tripCount&&!(now&&seen&&now>seen+LongGap))recording=t.id;
  else t.flags&=~Recording,t.ended=seen;
  changed();
 }
 structure++;secondAt=millis();statsAt=millis()+SaveGap;
 if(map&&loader.structure)restart();
}
void tick(){
 uint32_t now=millis();Trip* t=get(recording);
 if(!started){started=true; // a trip that a restart interrupted
  if(t&&t->mode==MeshCoreTel&&!coverage::recording()&&!coverage::begin(t->id)){finish();t=nullptr;coverageLost=true;changes++;}}
 bool on=wardrive::settings.passive||wardrive::settings.ping;
 if(t&&!on){closeTrip();t=nullptr;}
 // Switched on by the web page or the app: a trip of its own. A full list leaves the points outside trips.
 else if(!t&&on&&tripCount<MaxTrips)t=&append(next.antenna,wardrive::settings.ping?ListenPing:Listen,"");
 if(t&&now-secondAt>=1000){
  uint32_t s=(now-secondAt)/1000;t->seconds+=s;secondAt+=s*1000;
  if(t->mode!=MeshCoreTel)t->mode=wardrive::settings.ping?ListenPing:Listen;
  if(t->frequency!=uint32_t(lround(config.frequency*1e6))||t->bandwidth!=lround(config.bandwidth*10)||t->sf!=config.sf||t->power!=config.power)t->flags|=Mixed;
  uint32_t utc=clockNow();if(utc&&t->started>utc){t->started=utc-min(utc,t->seconds);changed();} // the clock was ahead and has been corrected
  int32_t lat,lon;bool phone;if(wardrive::position(lat,lon,phone))travel(*t,here,lat,lon,s);else here=Place();
  if(int32_t(now-statsAt)>=0)saveActive();
 }
 static uint32_t stepAt=0;if(int32_t(now-stepAt)<0||meshRadio.busy()||uiMotionBusy())return;
 // One thing a turn; the pause gives the radio, the keys and the screen their share.
 if(listDirty&&int32_t(now-saveAt)>=0){if(saveList())listDirty=false;else saveAt=now+Retry;stepAt=now+20;return;}
 if(copyStep(false)||loadStep()||findStep()||scanStep())stepAt=now+(loader.on?6:20);
}
// Before a restart or power off: what the log holds goes to the card now, within reason. The end of a trip does not wait.
void flush(){
 uint32_t from=millis();while(millis()-from<500&&copyStep(true)){}
 if(recording)saveActive();
 if(listDirty&&saveList())listDirty=false;
}
void clearing(){loader.structure=0;} // the numbers of the records go on: the copier stands where it stood

wdgrid::Grid* grid(){return map;}
wdgrid::View* view(){return map?&memory->view:nullptr;}
bool show(const Pick& a){return load(a,nullptr);}
bool compare(const Pick& a,const Pick& b){return load(a,&b);}
bool loading(){return loader.on;}
float progress(){return loader.on?min(.99f,float(double(loader.done)/double(max<uint64_t>(1,loader.all)))):1;}
bool loadFailed(){return loader.failed;}
Radio radios(){
 Radio r;const Trip* first=nullptr;
 for(unsigned i=0;i<tripCount;i++){auto& t=data.trips[i];if(!picked(0,t)&&!picked(1,t))continue;
  if(t.flags&Mixed)r.same=false;
  if(!first)first=&t;
  else{r.same&=t.frequency==first->frequency&&t.bandwidth==first->bandwidth&&t.sf==first->sf;r.power&=t.power==first->power;}}
 return r;
}
void release(){loader=Loader();if(map){free(memory);memory=nullptr;map=nullptr;}}
String json(){
 DynamicJsonDocument d(2048+tripCount*416);d["recording"]=recording?String(recording,16):String();d["loose"]=loose;d["trouble"]=uint8_t(trouble());
 JsonArray a=d.createNestedArray("antennas");for(unsigned i=0;i<antennaCount;i++){JsonObject o=a.createNestedObject();o["id"]=data.antennas[i].id;o["name"]=data.antennas[i].name;}
 JsonArray l=d.createNestedArray("trips");for(unsigned i=0;i<tripCount;i++){const Trip& t=*at(i);JsonObject o=l.createNestedObject();
  o["id"]=String(t.id,16);o["number"]=t.number;o["name"]=t.name;o["started"]=t.started;o["ended"]=t.ended;o["seconds"]=t.seconds;o["metres"]=t.metres;
  o["points"]=t.points;o["pings"]=t.pings;o["heard"]=t.heard;o["antenna"]=t.antenna;o["mode"]=t.mode;o["saved"]=saved(t.id);o["stored"]=t.stored;o["missing"]=missing(t.id);o["card"]=bool(t.flags&OnCard);}
 String s;serializeJson(d,s);return s;
}
}
#endif
