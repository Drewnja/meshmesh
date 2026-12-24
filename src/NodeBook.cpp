// The lasting catalogue of heard nodes on the M9 (include/NodeBook.h, docs/m9-messenger.md).
//
// Files, 128-byte records only:
//   nodes.bin   a snapshot closed by a Commit record, then a journal: changed nodes and tombstones, newest last
//   nodes.next  the snapshot being written; it takes the place of nodes.bin after it has been read back
//   nodes.old   the previous nodes.bin during that swap
// An interrupted write loses at most the records of that write: the start reads whatever files are left and keeps
// the newest record of every key. No file stays open between steps (the SD driver allows five).
#include "NodeBook.h"
#if MM_NODEBOOK
#include "Hardware.h"
#include <LittleFS.h>
#include <math.h>
#include <new>
#include <string.h>
#include <time.h>
#include <vector>
#if !defined(MM_UI_PREVIEW)
#include <SD.h>
#include <esp_heap_caps.h>
#endif
namespace nodebook {
namespace {
#if defined(MM_UI_PREVIEW)
using Fs=PreviewLittleFs;
Fs* cardFs(){return hardware.sdOk?&LittleFS:nullptr;}
Fs* innerFs(){return hardware.sdOk?nullptr:&LittleFS;}
void* grab(size_t size){return malloc(size);}
#else
using Fs=fs::FS;
Fs* cardFs(){return hardware.sdOk?static_cast<Fs*>(&SD):nullptr;}
Fs* innerFs(){return hardware.fsOk?static_cast<Fs*>(&LittleFS):nullptr;}
constexpr size_t Reserve=768*1024; // PSRAM left to the map tiles, the motion compositor and the picture viewer
void* grab(size_t size){
 if(heap_caps_get_free_size(MALLOC_CAP_SPIRAM)<Reserve+size)return nullptr;
 return heap_caps_malloc(size,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
}
#endif
const char* const Bin="/meshmesh/nodes.bin";
const char* const Next="/meshmesh/nodes.next";
const char* const Old="/meshmesh/nodes.old";
const char* const Damaged="/meshmesh/nodes.damaged"; // a file with unreadable records, kept once for inspection
constexpr unsigned PerBlock=64,Batch=16,TableSize=8192,PendingMax=256;
constexpr uint32_t SaveDelay=3000,SeenDelay=30*60000,RetryDelay=30000,StepGap=40,LoadGap=4;
enum Kind:uint8_t {Free,Live=0xA1,Deleted=0xA2,Commit=0xA3};
// Unsaved: a new or changed node. Stale: only the time and signal changed. Snapshot: already in nodes.next;
// Held: its change is only there, so it is unsaved again if that file is given up.
enum State:uint8_t {Unsaved=1,Stale=2,Snapshot=4,Held=8};
static_assert(TableSize>=2*Max&&!(TableSize&(TableSize-1)),"hash table");

struct Block {Node node[PerBlock];Spot spot[PerBlock];uint8_t state[PerBlock];};
Block* blocks[Max/PerBlock]={};
unsigned used=0,limit=0,live=0;
uint16_t* table=nullptr;            // slot + 1; 0: empty
Node* buffer=nullptr;
std::vector<Node> pending;          // heard while the files are being read
uint32_t lastRev=0,changes=0;
unsigned dropped=0,damaged=0;

Fs* store=nullptr;
enum Phase:uint8_t {Off,Loading,Idle,Writing,Verifying} phase=Off;
unsigned file=0;                    // 0..2: Bin, Next, Old; 3..5: the same of the internal storage, imported to the card
uint32_t offset=0,tail=0;           // tail: the size nodes.bin must have
unsigned cursor=0,written=0;
bool committed[2]={},leftovers=false,broken=false,compact=false,failed=false,imported=false,ended=false;
uint32_t stepAt=0,savedAt=0,seenAt=0,retryAt=0;
bool unsavedAny=false,staleAny=false;

Node& node(unsigned i){return blocks[i/PerBlock]->node[i%PerBlock];}
uint8_t& state(unsigned i){return blocks[i/PerBlock]->state[i%PerBlock];}
Spot& place(unsigned i){return blocks[i/PerBlock]->spot[i%PerBlock];}
uint32_t crcOf(const Node& n){
 uint32_t crc=0xffffffff;const uint8_t* p=(const uint8_t*)&n;
 for(size_t i=0;i<offsetof(Node,crc);i++){crc^=p[i];for(int k=0;k<8;k++)crc=crc>>1^(0xedb88320&-(crc&1));}
 return ~crc;
}
uint32_t clockNow(){time_t t=time(nullptr);return t>=1700000000?uint32_t(t):0;}
unsigned home(const uint8_t* key){uint32_t h;memcpy(&h,key,4);return (h*2654435761u)>>19;}
static_assert(TableSize==1u<<13,"home() gives 13 bits");
int slotOf(const uint8_t* key,unsigned size){
 if(!table)return -1;
 for(unsigned i=home(key);table[i];i=(i+1)&(TableSize-1))if(!memcmp(node(table[i]-1).key,key,size))return table[i]-1;
 return -1;
}
void tableAdd(unsigned slot){unsigned i=home(node(slot).key);while(table[i])i=(i+1)&(TableSize-1);table[i]=slot+1;}
void tableRemove(unsigned slot){
 unsigned i=home(node(slot).key);
 while(table[i]!=slot+1){if(!table[i])return;i=(i+1)&(TableSize-1);}
 for(unsigned j=i;;){
  j=(j+1)&(TableSize-1);if(!table[j])break;
  unsigned k=home(node(table[j]-1).key);
  if(i<=j?i<k&&k<=j:i<k||k<=j)continue; // it still sits after its home
  table[i]=table[j];i=j;
 }
 table[i]=0;
}
void release(unsigned slot){if(node(slot).kind==Live)live--;tableRemove(slot);node(slot)=Node();state(slot)=0;}
void locate(unsigned slot){auto& n=node(slot);if(n.kind==Live&&n.positioned())place(slot)=spot(n.lat/1e6,n.lon/1e6);}
// The node to give up in a full list: the one heard longest ago, a chat contact only when nothing else is left.
int oldest(){
 int best=-1;
 for(unsigned i=0;i<used;i++){
  auto& n=node(i);if(n.kind!=Live||(n.flags&FlagFavorite))continue;
  if(best<0){best=i;continue;}
  auto& b=node(best);bool chat=n.type==1,other=b.type==1;
  if(chat!=other?other:n.seen<b.seen)best=i;
 }
 return best;
}
// A slot for a new key; seen, type: a node older than everything in a full list does not enter it.
int allocate(uint32_t seen,uint8_t type,bool newcomer){
 for(unsigned i=0;used>live&&i<used;i++)if(!node(i).kind)return i;
 if(used<limit){
  if(used%PerBlock==0&&!blocks[used/PerBlock]){
   void* memory=grab(sizeof(Block));
   if(memory)blocks[used/PerBlock]=new(memory) Block();
  }
  if(blocks[used/PerBlock])return used++;
 }
 int i=oldest();if(i<0)return -1;
 auto& n=node(i);
 if(!newcomer&&(type==1)==(n.type==1)&&seen<=n.seen)return -1;
 dropped++;release(i);return i;
}
void touch(unsigned slot,uint8_t why){
 uint32_t now=millis();
 if(why==Unsaved&&!unsavedAny){unsavedAny=true;savedAt=now+SaveDelay;}
 if(why==Stale&&!staleAny){staleAny=true;seenAt=now+SeenDelay;}
 state(slot)|=why;changes++;
}
// `n` as known, `u` heard now or imported. Returns what it changed.
uint8_t merge(Node& n,const Node& u){
 uint8_t changed=0;
 if(!n.name[0]||(u.advert&&u.advert>=n.advert)){
  if(memcmp(n.name,u.name,32)||n.type!=u.type){memcpy(n.name,u.name,32);n.type=u.type;changed|=Unsaved;}
  if((u.lat||u.lon)&&(n.lat!=u.lat||n.lon!=u.lon)){n.lat=u.lat;n.lon=u.lon;changed|=Unsaved;}
  if(u.advert>n.advert){n.advert=u.advert;changed|=Stale;}
 }
 if(u.pathLength!=NoPath&&(n.pathLength!=u.pathLength||memcmp(n.path,u.path,sizeof n.path))){
  memcpy(n.path,u.path,sizeof n.path);n.pathLength=u.pathLength;changed|=Unsaved;}
 if(u.seen>n.seen){n.seen=u.seen;changed|=Stale;}
 if(u.first&&(!n.first||u.first<n.first)){n.first=u.first;changed|=Stale;}
 if(u.flags&FlagSignal){n.rssi=u.rssi;n.snr=u.snr;n.flags|=FlagSignal;changed|=Stale;}
 if(u.hops!=255&&n.hops!=u.hops){n.hops=u.hops;changed|=Stale;}
 return changed;
}
bool put(const Node& u){
 int slot=slotOf(u.key,32);
 if(slot<0){
  slot=allocate(u.seen,u.type,true);if(slot<0)return false;
  node(slot)=u;node(slot).kind=Live;node(slot).rev=0;state(slot)=0;live++;tableAdd(slot);
  locate(slot);touch(slot,Unsaved);return true;
 }
 auto& n=node(slot);
 if(n.kind==Deleted){uint8_t keep=state(slot);n=u;n.kind=Live;live++;state(slot)=keep;locate(slot);touch(slot,Unsaved);return true;}
 uint8_t changed=merge(n,u);if(!changed)return true;
 if(changed&Unsaved)locate(slot);
 touch(slot,changed&Unsaved?Unsaved:Stale);return true;
}

// --- Reading -------------------------------------------------------------------------------------------------
const char* const Names[]={Bin,Next,Old};
Fs* fileStore(){return file<3?store:innerFs();}
void adopt(const Node& r){
 if(r.rev>lastRev)lastRev=r.rev;
 int slot=slotOf(r.key,32);
 if(slot>=0){if(r.rev<=node(slot).rev)return;if(node(slot).kind==Live)live--;}
 else{slot=allocate(r.seen,r.type,r.kind==Live&&(r.flags&FlagFavorite));if(slot<0)return;state(slot)=0;}
 bool fresh=!node(slot).kind;
 node(slot)=r;node(slot).name[31]=0;if(r.kind==Live)live++;
 if(fresh)tableAdd(slot);
 locate(slot);changes++;
 if(file)touch(slot,Unsaved); // not in nodes.bin yet
}
void loaded(){
 // An interrupted swap: the finished snapshot, else the previous file, becomes nodes.bin again.
 if(!store->exists(Bin)){
  const char* from=committed[1]?Next:store->exists(Old)?Old:nullptr;
  if(from&&store->rename(from,Bin)){File f=store->open(Bin,FILE_READ);tail=f?f.size():0;f.close();broken=tail%sizeof(Node)!=0;}
 }
 leftovers=store->exists(Next)||store->exists(Old);
 if(leftovers||broken||damaged)compact=true;
 phase=Idle;changes++;
 for(auto& n:pending)put(n);
 std::vector<Node>().swap(pending);
}
void loadStep(){
 if(!buffer){phase=Off;return;}
 bool skip=file==2&&(committed[0]||committed[1]);
 Fs* from=skip?nullptr:fileStore();
 bool more=false;
 if(from&&from->exists(Names[file%3])){
  File f=from->open(Names[file%3],FILE_READ);
  if(f){
   size_t size=f.size(),n=0;
   if(offset<size&&f.seek(offset))n=f.read((uint8_t*)buffer,min<size_t>(size-offset,Batch*sizeof(Node)));
   f.close();
   for(size_t i=0;i<n/sizeof(Node);i++){
    auto& r=buffer[i];
    if(r.crc!=crcOf(r)||(r.kind!=Live&&r.kind!=Deleted&&r.kind!=Commit)){if(file<3)damaged++;continue;}
    if(r.kind==Commit){if(file<2)committed[file]=true;if(r.rev>lastRev&&file<3)lastRev=r.rev;}
    else if(file<3)adopt(r);
    else if(r.kind==Live)put(r);
   }
   offset+=n;more=n==Batch*sizeof(Node)&&offset<size;
   if(!more){
    if(!file){tail=size;if(offset!=size||size%sizeof(Node))broken=true;}
    if(file>=3)imported=true;
   }
  }else if(!file)broken=true;
 }
 if(more)return;
 offset=0;
 // Nodes collected without a card are added once the card is back.
 unsigned last=store==innerFs()||!innerFs()?2:3;
 if(file++<last)return;
 loaded();
}

// --- Writing -------------------------------------------------------------------------------------------------
void failure(){failed=true;retryAt=millis()+RetryDelay;}
void seal(Node& r,unsigned slot){r=node(slot);r.crc=crcOf(r);}
bool append(const char* path,uint32_t expected,const Node* data,unsigned n){
 File f=store->open(path,FILE_APPEND);
 if(!f){store->mkdir("/meshmesh");f=store->open(path,FILE_APPEND);}
 if(!f)return false;
 bool ok=f.size()==expected;
 if(ok)ok=f.write((const uint8_t*)data,n*sizeof(Node))==n*sizeof(Node);
 f.close();return ok;
}
// The buffered write above may fail only when the file is closed: the size is checked before it is relied on.
bool sized(const char* path,uint32_t expected){File f=store->open(path,FILE_READ);bool ok=f&&f.size()==expected;f.close();return ok;}
void dropImported(){
 if(!imported||unsavedAny||store==innerFs())return;
 for(auto* name:Names)if(innerFs()->exists(name))innerFs()->remove(name);
 imported=false;
}
// Up to a batch of changed nodes to the end of nodes.bin. false: nothing left to write or no success.
bool saveStep(uint8_t which){
 unsigned slots[Batch],n=0;
 for(unsigned i=0;i<used&&n<Batch;i++)if(state(i)&which)slots[n++]=i;
 if(!n){
  if(which&Unsaved)unsavedAny=false;
  if(which&Stale)staleAny=false;
  dropImported();return false;
 }
 for(unsigned i=0;i<n;i++){node(slots[i]).rev=++lastRev;seal(buffer[i],slots[i]);}
 if(!append(Bin,tail,buffer,n)||!sized(Bin,tail+n*sizeof(Node))){broken=true;failure();return false;}
 for(unsigned i=0;i<n;i++)state(slots[i])&=~(Unsaved|Stale);
 tail+=n*sizeof(Node);failed=false;return true;
}
void abandon(){
 for(unsigned i=0;i<used;i++)if(state(i)&Snapshot){bool held=state(i)&Held;state(i)&=~(Snapshot|Held);if(held)touch(i,Unsaved);}
 if(phase==Writing||phase==Verifying)phase=Idle;
}
void compactFailed(){abandon();store->remove(Next);failure();}
void compactStart(){
 if(store->exists(Next)&&!store->remove(Next)){failure();return;}
 cursor=written=0;ended=false;phase=Writing;
}
void writeStep(){
 unsigned n=0,from=cursor;
 while(cursor<used&&n<Batch){
  unsigned i=cursor++;auto& r=node(i);if(!r.kind)continue;
  if(r.kind==Live){if(state(i)&(Unsaved|Stale)||!r.rev)r.rev=++lastRev;seal(buffer[n++],i);}
 }
 if(!n&&cursor>=used){
  Node end;end.kind=Commit;end.rev=lastRev;end.seen=written;end.crc=crcOf(end);buffer[0]=end;n=1;ended=true;
 }
 if(n&&!append(Next,written*sizeof(Node),buffer,n)){compactFailed();return;}
 written+=n;
 for(unsigned i=from;!ended&&i<cursor;i++)if(node(i).kind)state(i)=state(i)&(Unsaved|Stale)?Snapshot|Held:Snapshot;
 if(ended){phase=Verifying;cursor=0;}
}
void swapFiles(){
 bool had=store->exists(Bin);
 if(store->exists(Old)&&!store->remove(Old)){compactFailed();return;}
 if(had&&!store->rename(Bin,Old)){compactFailed();return;}
 if(!store->rename(Next,Bin)){if(had)store->rename(Old,Bin);compactFailed();return;}
 if(had){
  if(damaged&&!store->exists(Damaged))store->rename(Old,Damaged);
  if(store->exists(Old))store->remove(Old);
 }
 for(unsigned i=0;i<used;i++)if(state(i)&Snapshot){
  state(i)&=~(Snapshot|Held);
  if(node(i).kind==Deleted&&!(state(i)&Unsaved))release(i);
 }
 tail=written*sizeof(Node);phase=Idle;broken=compact=failed=false;damaged=0;changes++;
 unsavedAny=staleAny=false;
 for(unsigned i=0;i<used;i++)if(state(i)&(Unsaved|Stale))touch(i,state(i)&Unsaved?Unsaved:Stale);
 dropImported();
}
void verifyStep(){
 File f=store->open(Next,FILE_READ);
 if(!f||f.size()!=written*sizeof(Node)||!f.seek(cursor*sizeof(Node))){f.close();compactFailed();return;}
 unsigned n=min<unsigned>(Batch,written-cursor);
 bool ok=f.read((uint8_t*)buffer,n*sizeof(Node))==n*sizeof(Node);f.close();
 for(unsigned i=0;ok&&i<n;i++)ok=buffer[i].crc==crcOf(buffer[i])&&buffer[i].kind==(cursor+i+1==written?Commit:Live);
 if(!ok){compactFailed();return;}
 cursor+=n;if(cursor==written)swapFiles();
}
bool due(uint32_t at){return int32_t(millis()-at)>=0;}
void idleStep(){
 if(failed&&!due(retryAt))return;
 if(!broken){
  if(unsavedAny&&(compact||due(savedAt))&&(saveStep(Unsaved)||broken))return;
  if(staleAny&&due(seenAt)&&(saveStep(Unsaved|Stale)||broken))return;
 }
 // The journal costs reading time at the start: rewrite it when most of it is old.
 if(broken||compact||tail/sizeof(Node)>2*live+512)compactStart();
}
void step(){
 switch(phase){
  case Loading:loadStep();break;
  case Idle:idleStep();break;
  case Writing:writeStep();break;
  case Verifying:verifyStep();break;
  case Off:break;
 }
}
void finishLoad(){while(phase==Loading)loadStep();}
}

bool Node::positioned() const{return (lat||lon)&&lat>=-85051128&&lat<=85051128&&lon>=-180000000&&lon<=180000000;}
Spot spot(double lat,double lon){
 double x=(lon+180)/360,y=(1-asinh(tan(lat*M_PI/180))/M_PI)/2;
 x-=floor(x);y=y<0?0:y>1?1:y;
 return {uint32_t(uint64_t(x*4294967296.0)),uint32_t(min(uint64_t(y*4294967296.0),uint64_t(UINT32_MAX)))};
}
void begin(){
 for(auto*& b:blocks){free(b);b=nullptr;}
 std::vector<Node>().swap(pending);
 used=live=dropped=damaged=file=cursor=written=0;lastRev=offset=tail=0;changes++;
 committed[0]=committed[1]=leftovers=broken=compact=failed=imported=ended=unsavedAny=staleAny=false;
 stepAt=millis();phase=Off;
 store=cardFs()?cardFs():innerFs();limit=cardFs()?Max:MaxInternal;
 if(!table)table=(uint16_t*)grab(TableSize*sizeof(uint16_t));
 if(table)memset(table,0,TableSize*sizeof(uint16_t));
 if(!buffer){void* p=grab(Batch*sizeof(Node));if(p)buffer=new(p) Node[Batch];}
 if(!table||!buffer){limit=0;return;}
 if(store)phase=Loading; // no storage at all: a list for this session
}
void tick(bool quiet){
 if(phase==Off||!quiet)return;
 if(millis()-stepAt<(phase==Loading?LoadGap:StepGap))return;
 step();stepAt=millis();
}
void flush(){
 if(phase==Off)return;
 finishLoad();
 if(phase==Writing||phase==Verifying){abandon();compact=true;}
 if(phase!=Idle)return;
 failed=false;
 if(!broken){while((unsavedAny||staleAny)&&saveStep(Unsaved|Stale)){}}
 if(broken&&(unsavedAny||staleAny)){compactStart();while(phase!=Idle&&phase!=Off)step();}
}

unsigned slots(){return used;}
const Node* at(unsigned i){return i<used&&node(i).kind==Live?&node(i):nullptr;}
const Node* find(const uint8_t key[32]){int i=slotOf(key,32);return i<0?nullptr:at(i);}
int liveSlot(uint64_t id){uint8_t key[8];for(int i=7;i>=0;i--,id>>=8)key[i]=uint8_t(id);int i=slotOf(key,8);return i>=0&&at(i)?i:-1;}
const Node* find(uint64_t id){int i=liveSlot(id);return i<0?nullptr:at(i);}
bool persisted(const uint8_t key[32]){
 if(!store||phase!=Idle||failed||broken)return false;
 int i=slotOf(key,32);
 return i>=0&&at(i)&&!(state(i)&(Unsaved|Held));
}
unsigned senders(uint8_t prefix,uint16_t*& indices){
 static uint16_t* matches=nullptr;
 if(!matches&&used)matches=static_cast<uint16_t*>(grab(Max*sizeof(uint16_t)));
 indices=matches;if(!matches)return 0;
 unsigned n=0;
 for(unsigned i=0;i<used;i++){
  const auto& r=node(i);
  if(r.kind==Live&&r.key[0]==prefix&&(r.type==1||r.type==3))matches[n++]=i;
 }
 return n;
}
unsigned count(){return live;}
uint32_t revision(){return changes;}
const Spot* spotAt(unsigned i){return i<used&&node(i).kind==Live&&node(i).positioned()?&place(i):nullptr;}
unsigned match(const uint8_t* hash,uint8_t size,const Node** first){
 unsigned n=0;if(first)*first=nullptr;
 if(!size||size>32)return 0;
 for(unsigned i=0;i<used;i++){
  auto& r=node(i);if(r.kind!=Live||(r.type!=2&&r.type!=3)||memcmp(r.key,hash,size))continue;
  if(!n++&&first)*first=&r;
 }
 return n;
}
bool note(const uint8_t key[32],const char* name,uint8_t type,uint32_t advert,int32_t lat,int32_t lon,
          uint8_t pathLength,const uint8_t* path,const Heard& heard){
 static const uint8_t none[32]={};
 if(!limit||type<1||type>4||!name||!memcmp(key,none,32))return false;
 Node u;memcpy(u.key,key,32);strlcpy(u.name,name,sizeof u.name);
 u.type=type;u.advert=advert;u.lat=lat;u.lon=lon;u.kind=Live;
 unsigned bytes=(pathLength&63)*((pathLength>>6)+1);
 if(pathLength!=NoPath&&bytes<=sizeof u.path&&(path||!bytes)){u.pathLength=pathLength;if(bytes)memcpy(u.path,path,bytes);}
 if(heard.now){
  u.seen=u.first=clockNow();u.hops=heard.hops;u.flags=FlagSignal;
  u.rssi=int16_t(constrain(lroundf(heard.rssi),-200L,50L));u.snr=int8_t(constrain(lroundf(heard.snr*4),-128L,127L));
 }
 if(phase!=Loading)return put(u);
 for(auto& n:pending)if(!memcmp(n.key,key,32)){merge(n,u);return true;}
 if(pending.size()>=PendingMax)return false;
 pending.push_back(u);return true;
}
bool toggleFavorite(uint64_t id){
 if(!store||phase==Loading||failed)return false;
 int slot=liveSlot(id);if(slot<0)return false;
 node(slot).flags^=FlagFavorite;touch(slot,Unsaved);return true;
}
void resetPath(const uint8_t key[32]){
 finishLoad();int i=slotOf(key,32);if(i<0||node(i).kind!=Live||node(i).pathLength==NoPath)return;
 node(i).pathLength=NoPath;memset(node(i).path,0,sizeof node(i).path);touch(i,Unsaved);
}
bool forget(uint64_t id){
 finishLoad();const Node* n=find(id);if(!n)return false;
 int i=slotOf(n->key,32);
 if(!store){release(i);changes++;return true;}
 Node gone;memcpy(gone.key,n->key,32);gone.kind=Deleted;node(i)=gone;live--;touch(i,Unsaved);return true;
}
Status status(){
 Status s;s.loading=phase==Loading;s.saving=phase==Writing||phase==Verifying;s.card=store&&store==cardFs();
 s.failed=failed;s.nodes=live;s.dropped=dropped;s.damaged=damaged;
 for(unsigned i=0;i<used;i++)if(state(i)&(Unsaved|Held))s.unsaved++;
 return s;
}
}
#endif
