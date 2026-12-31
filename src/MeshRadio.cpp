#include "PacketLog.h"
#if defined(MM_NRF52)
#pragma GCC optimize("Os") // 1 MB flash: chat, contacts and the companion frames are not speed-critical (the rest of the nRF52 image is -O2)
#endif
#include "MeshRadio.h"
#include "GroupMap.h"
#include "Notifications.h"
#include "ChannelPolicy.h"
#include "Config.h"
#include "Hardware.h"
#include <helpers/BaseChatMesh.h>
#include <helpers/StaticPoolPacketManager.h>
#include <helpers/SimpleMeshTables.h>
#include <helpers/TransportKeyStore.h>
#include <Preferences.h>
#include <LittleFS.h>
#include <ArduinoJson.h>
#include <esp_system.h>
#include <bootloader_random.h>
#include <time.h>
#include <algorithm>
#include <SHA256.h>
#include "ChessNet.h"
#include "Duel.h"
#include "ChessTour.h"
#include "ChessSync.h"
#include "Dice.h"
#include "MeshServer.h"
#include "Power.h"
#include "Companion.h"
#include "Remote.h"
#include "Regions.h"
#include "NetFind.h"
#include "Wardrive.h"
#include "M9Discovery.h"
#include "NodeBook.h"
#include "HistoryStorage.h"
#include <CayenneLPP.h>
#include <helpers/SensorManager.h>
MeshRadio meshRadio;
// Companion app events (src/Companion.inc): frames for a connected MeshCore app.
namespace appLink {
#if defined(MM_BOARD_M9)
void ownMessage(const ChatMessage& m,uint32_t stamp);
void localDMReady();
#endif
void storeAdvertPath(const ContactInfo& c,uint8_t pathLen,const uint8_t* path);
void logRxRaw(float snr,float rssi,const uint8_t* raw,int len);
void contactMessage(const ContactInfo& from,const mesh::Packet* packet,uint32_t stamp,const char* text);
void channelMessage(int index,const mesh::Packet* packet,uint32_t stamp,const char* text);
void advert(const ContactInfo& c,bool added);
void keyEvent(uint8_t code,const uint8_t* key); // path updated, contact deleted
void cliMessage(const ContactInfo& from,const mesh::Packet* packet,uint32_t stamp,const char* text);
void roomPost(const ContactInfo& room,const mesh::Packet* packet,uint32_t stamp,const uint8_t* author,const char* text);
void response(const ContactInfo& c,const uint8_t* data,uint8_t len); // a server's answer to a login or request
void traced(const mesh::Packet* packet,uint32_t tag,uint32_t auth,uint8_t flags,const uint8_t* snrs,const uint8_t* hashes,uint8_t pathLen);
}
// The screen's and web page's sessions with repeaters and rooms (src/Remote.inc): true when the answer was theirs.
namespace remote {
bool onResponse(const ContactInfo& c,const uint8_t* data,uint8_t len);
void onCli(const ContactInfo& c,const char* text);
bool onTrace(const mesh::Packet* packet,uint32_t tag,uint8_t flags,const uint8_t* snrs,const uint8_t* hashes,uint8_t pathLen);
#if defined(MM_BOARD_M9)
bool onDiscovery(const ContactInfo& contact,const uint8_t* inPath,uint8_t inLen,const uint8_t* outPath,uint8_t outLen,uint8_t extraType,const uint8_t* extra,uint8_t extraLen);
#endif
}
// Region search (src/RegionSearch.inc): true when the packet answered it.
namespace regions {
bool onControl(const mesh::Packet* packet);
bool onResponse(const ContactInfo& c,const uint8_t* data,uint8_t len);
int peers(const uint8_t* hash,uint8_t* out,int max); // repeaters asked that are not contacts
const uint8_t* peerKey(uint8_t i);
bool onAnswer(const uint8_t* key,const uint8_t* data,uint8_t len);
}
// Network search (src/NetFind.inc): true when the packet answered its node discovery.
namespace netfind {bool onControl(const mesh::Packet* packet);}
namespace appLink {
void storeAdvertPath(const ContactInfo& c,uint8_t pathLen,const uint8_t* path);
void logRxRaw(float snr,float rssi,const uint8_t* raw,int len);
bool discovered(const ContactInfo& c,const uint8_t* inPath,uint8_t inLen,const uint8_t* outPath,uint8_t outLen,uint8_t extraType,const uint8_t* extra,uint8_t extraLen); // true: an app's path discovery
uint32_t confirm(uint32_t ack,uint64_t& destination); // the message ID of an app's send; 0: not one
int scope(uint8_t key[16]); // the app's region for our floods: 0 - not set, 1 - none, 2 - key
void control(const mesh::Packet* packet); // a zero-hop control packet (node discovery answers) for the app
}
#if defined(MM_RADIO_SX1262)
constexpr uint32_t irqTxDone=RADIOLIB_SX126X_IRQ_TX_DONE,irqPreamble=RADIOLIB_SX126X_IRQ_PREAMBLE_DETECTED,irqRxDone=RADIOLIB_SX126X_IRQ_RX_DONE;
#elif defined(MM_RADIO_SX1276)
// SX127x has no preamble flag in LoRa mode; a valid header marks a packet being received.
constexpr uint32_t irqTxDone=RADIOLIB_SX127X_CLEAR_IRQ_FLAG_TX_DONE,irqPreamble=RADIOLIB_SX127X_CLEAR_IRQ_FLAG_VALID_HEADER,irqRxDone=RADIOLIB_SX127X_CLEAR_IRQ_FLAG_RX_DONE;
#else
constexpr uint32_t irqTxDone=RADIOLIB_LR11X0_IRQ_TX_DONE,irqPreamble=RADIOLIB_LR11X0_IRQ_PREAMBLE_DETECTED,irqRxDone=RADIOLIB_LR11X0_IRQ_RX_DONE;
#endif
static volatile bool radioIrq=false;
#if defined(MM_BOARD_M9)
static volatile uint32_t radioIrqUs=0;
static uint32_t lastTxMs=0;
static bool replyWindow(){
 if(!lastTxMs)return false;
 if(millis()-lastTxMs<4000)return true;
 lastTxMs=0;return false;
}
static void noteRestart(MeshRadio& owner,uint32_t irqUs,int16_t rc,bool tx){
 if(rc){owner.rxRestartErrors++;return;}
 if(!irqUs)return; // timeout or wake without a timestamped edge
 uint32_t us=micros()-irqUs;
 owner.deafUs=us;owner.deafMaxUs=max(owner.deafMaxUs,us);
 if(us>100000)owner.deafLong++;
 if(tx){owner.txToRxUs=us;owner.txToRxMaxUs=max(owner.txToRxMaxUs,us);}
}
static void IRAM_ATTR onRadioIrq(){
 if(!radioIrq)radioIrqUs=micros();
 radioIrq=true;powerRadioIrq();
}
void radioIrqPending(){if(!radioIrq){radioIrqUs=0;radioIrq=true;}}
#else
static void IRAM_ATTR onRadioIrq(){radioIrq=true;powerRadioIrq();}
void radioIrqPending(){radioIrq=true;}
#endif
static uint64_t aliasOf(const uint8_t* key){uint64_t n=0;for(unsigned i=0;i<8;i++)n=(n<<8)|key[i];return n;}
static void copyUtf8(char* dest,const char* src,size_t cap){size_t n=strnlen(src,cap);if(n>=cap){n=cap-1;while(n&&(uint8_t(src[n])&0xc0)==0x80)n--;}memcpy(dest,src,n);dest[n]=0;}
#if defined(MM_QEMU)
#include "QemuRadio.inc"
class MeshCoreRadioAdapter:public mesh::Radio {
 MeshRadio& owner;
 public:
 explicit MeshCoreRadioAdapter(MeshRadio& o):owner(o){}
 int recvRaw(uint8_t* b,int cap) override {if(owner.transmitting)return 0;int n=qradio::receive(b,cap,owner.lastRssi,owner.lastSnr);if(n){owner.lastRxAt=millis();owner.rxCount++;owner.dirty=true;}return n;}
 uint32_t getEstAirtimeFor(int n) override{return qradio::airtime(n);}
 float packetScore(float snr,int) override{return constrain((snr+20)/30,0.0f,1.0f);}
 bool startSendRaw(const uint8_t* b,int n) override {if(!owner.ready||n<2||n>255)return false;qradio::send(2,b,n);qradio::done=millis()+qradio::airtime(n);owner.transmitting=true;memcpy(owner.lastFrame,b,n);owner.lastFrameSize=n;return true;}
 bool isSendComplete() override{return owner.transmitting&&int32_t(millis()-qradio::done)>=0;}
 void onSendFinished() override{owner.transmitting=false;}
 bool isInRecvMode() const override{return owner.ready&&!owner.transmitting;}
 bool isReceiving() override{return false;}
 void resetAGC() override{}
 float getLastRSSI() const override{return owner.lastRssi;}
 float getLastSNR() const override{return owner.lastSnr;}
};
#else
class MeshCoreRadioAdapter:public mesh::Radio {
 MeshRadio& owner;
 public:
 explicit MeshCoreRadioAdapter(MeshRadio& o):owner(o){}
 int recvRaw(uint8_t* bytes,int cap) override {
  if(owner.transmitting||!radioIrq)return 0;
#if defined(MM_BOARD_M9)
  uint32_t edge=radioIrqUs;
#endif
  radioIrq=false;
  int result=0;size_t n=owner.radio.getPacketLength();
  if((owner.radio.getIrqFlags()&irqRxDone)&&n>=2&&n<=size_t(cap)){
   int rc=owner.radio.readData(bytes,n);if(!rc){owner.lastRssi=owner.radio.getRSSI();owner.lastSnr=owner.radio.getSNR();owner.lastRxAt=millis();owner.rxCount++;result=n;}else owner.rejected++;
  }else owner.rejected++;
  owner.radioError=owner.startReceiving();
#if defined(MM_BOARD_M9)
  noteRestart(owner,edge,owner.radioError,false);
#endif
  owner.dirty=true;return result;
 }
 uint32_t getEstAirtimeFor(int len) override{return max(uint32_t(1),uint32_t(owner.radio.getTimeOnAir(len)/1000));}
 float packetScore(float snr,int) override{return constrain((snr+20.0f)/30.0f,0.0f,1.0f);}
 bool startSendRaw(const uint8_t* bytes,int len) override {
#if defined(MM_BOARD_M9)
  m9discovery::transmitting();
#endif
  radioIrq=false;owner.radioError=owner.radio.startTransmit(bytes,len);
  owner.transmitting=owner.radioError==0;if(owner.transmitting){memcpy(owner.lastFrame,bytes,len);owner.lastFrameSize=len;}else owner.startReceiving();return owner.transmitting;
 }
 bool isSendComplete() override{return owner.transmitting&&radioIrq&&(owner.radio.getIrqFlags()&irqTxDone);}
 void onSendFinished() override{
#if defined(MM_BOARD_M9)
  uint32_t edge=radioIrq?radioIrqUs:0;
#endif
  owner.radioError=owner.radio.finishTransmit();owner.transmitting=false;radioIrq=false;
#if defined(MM_BOARD_M9)
  int16_t rx=owner.startReceiving();if(!owner.radioError)owner.radioError=rx; // a deaf receiver proves no silence (M9Discovery.h)
  noteRestart(owner,edge,rx,true);
#else
  owner.startReceiving();
#endif
 }
 bool isInRecvMode() const override{return owner.ready&&!owner.transmitting;}
 bool isReceiving() override{return !owner.transmitting&&(owner.radio.getIrqFlags()&irqPreamble);}
 void resetAGC() override{owner.recalibrate();} // the server's agc.reset.interval
 float getLastRSSI() const override{return owner.lastRssi;}
 float getLastSNR() const override{return owner.lastSnr;}
};
#endif
class CoreMillis:public mesh::MillisecondClock{public:unsigned long getMillis() override{return millis();}};
class CoreRandom:public mesh::RNG{public:void random(uint8_t* bytes,size_t n) override{esp_fill_random(bytes,n);}};
class CoreRtc:public mesh::RTCClock{uint32_t floor=1735689600U,baseMillis=0;public:uint32_t getCurrentTime() override{return max(uint32_t(max(time_t(0),time(nullptr))),uint32_t(floor+(millis()-baseMillis)/1000));}void setCurrentTime(uint32_t value) override{floor=max(floor,value);baseMillis=millis();}};
static CoreMillis coreMillis;static CoreRandom coreRandom;static CoreRtc coreRtc;
// Copies of a flood packet heard again are dropped here; those of a message in the history count as its repeats.
class CoreTables:public SimpleMeshTables{public:bool wasSeen(const mesh::Packet* p) override{
 bool seen=SimpleMeshTables::wasSeen(p);if(seen&&p->isRouteFlood()){uint8_t hash[MAX_HASH_SIZE];p->calculatePacketHash(hash);uint32_t id;memcpy(&id,hash,4);meshRadio.echo(id,p->path_len,p->path);}return seen;}};
#if MM_M9_EXTERNAL_OBJECTS
// The 24 packets are separate small allocations made before main() raises the PSRAM preference (about 7 KB of
// internal RAM). No task runs during static construction, so the limit can be lowered for this one object. The
// radio driver reads frames into its own buffer: neither DMA nor an interrupt touches a pooled packet.
static StaticPoolPacketManager& packetPool(){
 heap_caps_malloc_extmem_enable(64);
 auto& pool=*new StaticPoolPacketManager(24);
 heap_caps_malloc_extmem_enable(CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL);
 return pool;
}
static StaticPoolPacketManager& corePool=packetPool();static CoreTables& coreTables=m9Storage<CoreTables>();
#else
static StaticPoolPacketManager corePool(24);static CoreTables coreTables;
#endif
// A path in MeshCore form (path_len: hash size and count) kept with a message, its first 24 bytes.
static void keepPath(ChatMessage& m,uint8_t len,const uint8_t* path){
 if(!path||!mesh::Packet::isValidPathLen(len))return;m.pathLen=len;memset(m.path,0,sizeof(m.path));
 memcpy(m.path,path,min(size_t(((len>>6)+1)*(len&63)),sizeof(m.path)));
}
static MeshCoreRadioAdapter coreRadio(meshRadio);
// One identity for every role. A stored key must match its private half; a new one avoids the reserved hashes.
static bool loadIdentity(Preferences& p,mesh::LocalIdentity& self,bool& created){
 uint8_t identity[96]={};created=false;bool valid;
 if(p.getBytesLength("identity")==96){p.getBytes("identity",identity,96);self.readFrom(identity,96);mesh::LocalIdentity derived;derived.readFrom(identity,64);valid=derived.matches(self)&&mesh::LocalIdentity::validatePrivateKey(identity);}
 else{bootloader_random_enable();do{self=mesh::LocalIdentity(&coreRandom);}while(self.pub_key[0]==0||self.pub_key[0]==255);bootloader_random_disable();self.writeTo(identity,96);valid=created=p.putBytes("identity",identity,96)==96;}
 memset(identity,0,sizeof(identity));return valid;
}
// Keep advert timestamps monotonic across resets even without an RTC.
static void restoreClockFloor(Preferences& p){uint32_t last=max(p.getUInt("last_advert",0),p.getUInt("last_tx",0));if(last<2147483647U)coreRtc.setCurrentTime(last+1);}
// Small files replaced whole: written to a temporary file first, then renamed over the old one; a reset
// between the two leaves the temporary file, which is read when the file itself is gone or damaged.
static const char* const ContactsFile="/meshmesh/contacts.bin";static const char* const ContactsTemp="/meshmesh/contacts.tmp";
bool readStored(const char* path,const char* temp,void* out,size_t size){
 if(!hardware.fsOk)return false;
 for(const char* name:{path,temp}){if(!LittleFS.exists(name))continue;File f=LittleFS.open(name,FILE_READ);if(!f)continue;bool ok=f.size()==size&&f.read((uint8_t*)out,size)==size;f.close();if(ok)return true;}
 return false;
}
bool writeStored(const char* path,const char* temp,const void* data,size_t size){
 if(!hardware.fsOk)return false;LittleFS.mkdir("/meshmesh");if(LittleFS.exists(temp))LittleFS.remove(temp);
 File f=LittleFS.open(temp,FILE_WRITE);if(!f)return false;bool ok=f.write((const uint8_t*)data,size)==size;f.close();
 if(!ok){LittleFS.remove(temp);return false;}
#if defined(MM_NRF52)
 if(LittleFS.exists(path)&&!LittleFS.remove(path))return false; // littlefs v1 of the Adafruit core does not rename over a file
#endif
 return LittleFS.rename(temp,path);
}
class MeshCoreBackend:public BaseChatMesh {
 friend struct CompanionCore;friend struct RemoteAccess;friend struct RegionAccess;
 MeshRadio& owner;
 uint32_t contactsDue=0;
 struct Forwarded {uint8_t hash[8]={};uint32_t at=0;} forwarded[32];unsigned nextForwarded=0;
 struct SavedContact {uint8_t key[32];char name[32];uint8_t type,pathLength,path[64];uint32_t advert;int32_t lat,lon;};
 // qsmits 292aa601 + startup fix 8fa1084b (MIT): never construct a large temporary to inspect the format.
 template<unsigned Slots,uint32_t Version>struct ContactFile{static constexpr uint32_t Expected=Version,Capacity=Slots;uint32_t version=Version,count=0;SavedContact contacts[Slots]={};uint8_t hash[32]={};};
#if MAX_CONTACTS>24
 using ContactBlob=ContactFile<MAX_CONTACTS,2>;using ContactBlobV1=ContactFile<24,1>;
#else
 using ContactBlob=ContactFile<24,1>;
#endif
 struct ReceivedId{uint64_t source=0;uint32_t stamp=0,hash=0;} received[128];unsigned nextReceived=0;
 bool duplicate(uint64_t source,uint64_t dest,uint32_t stamp,const char* text){uint32_t hash;mesh::Utils::sha256((uint8_t*)&hash,4,(const uint8_t*)text,strlen(text));hash^=uint32_t(dest)^uint32_t(dest>>32);for(const auto& r:received)if(r.source==source&&r.stamp==stamp&&r.hash==hash)return true;received[nextReceived]={source,stamp,hash};nextReceived=(nextReceived+1)%128;return false;}
 static bool recentMessage(const ChatMessage& m){uint32_t now=uint32_t(time(nullptr));return m.timestamp?now-m.timestamp<600:m.uptime&&millis()/1000-m.uptime<600;}
 // True for a chat message kept in the history (not a copy, a chess command or a malformed text).
 bool receiveMessage(uint64_t source,uint64_t dest,uint32_t stamp,const char* name,const char* text,const mesh::Packet* packet,uint8_t hops){size_t n=strnlen(text,MAX_TEXT_LEN+1);if(!n||n>MAX_TEXT_LEN||!meshmesh::validUtf8((const uint8_t*)text,n)){owner.rejected++;return false;}if(duplicate(source,dest,stamp,text))return false;for(unsigned i=0;i<owner.historyCount;i++){auto& old=owner.history[i];if(old.protocol!=2||old.outgoing||old.source!=source||strcmp(old.text,text))continue;if(old.session==stamp&&old.destination==dest)return false;
#if !defined(MM_BOARD_M9)
   if(old.destination==dest&&recentMessage(old)){if(old.heard<255)old.heard++;old.echoSaved=false;owner.echoDue=millis()+2000;owner.dirty=true;return false;}
#endif
  }
  // Chess commands come only from direct messages of keyed contacts, never from the channel.
  if(!channels::isChannel(dest)&&(chessNet.receive(source,name,text)||duels.receive(source,name,text)||tour::net.receive(source,name,text)||ledger::exchange.receive(source,name,text)||dicer.receive(source,name,text)))return false;
 ChatMessage m;m.source=source;m.destination=dest;m.timestamp=uint32_t(time(nullptr));m.session=stamp;m.route=packet->isRouteFlood()?ChatMessage::RouteFlood:ChatMessage::RouteDirect;m.hops=hops;
  // A flood packet carries the repeaters it passed; a direct one arrives with its path consumed.
  if(packet->isRouteFlood())keepPath(m,packet->path_len,packet->path);m.signal=true;m.snr=int8_t(constrain(lroundf(owner.lastSnr*4),-128,127));m.rssi=int16_t(lroundf(owner.lastRssi));m.heard=1;{uint8_t h[MAX_HASH_SIZE];packet->calculatePacketHash(h);memcpy(&m.packet,h,4);}
 mesh::Utils::sha256((uint8_t*)&m.id,4,(const uint8_t*)text,n);copyUtf8(m.name,name,sizeof(m.name));copyUtf8(m.text,text,sizeof(m.text));owner.addMessage(m);notifications::incoming(m);owner.event="New message from "+String(m.name);return true;}
 void updateContact(const ContactInfo& c,bool heard,uint8_t hops=255){ // hops 255: not known, kept
  if(!meshmesh::validUtf8((const uint8_t*)c.name,strnlen(c.name,sizeof(c.name)))){owner.rejected++;return;}
#if MM_NODEBOOK
  // Kept on the SD card also when the active list has no room for it or drops it later.
  {nodebook::Heard h;h.now=heard;h.rssi=owner.lastRssi;h.snr=owner.lastSnr;h.hops=hops;
   nodebook::note(c.id.pub_key,c.name,c.type,c.last_advert_timestamp,c.gps_lat,c.gps_lon,c.out_path_len,c.out_path,h);}
  // Catalogue-only packets must not create phantom rows in the companion table.
  if(&c==&catalogueRx||&c==&catalogueTx){owner.dirty=true;return;}
#endif
  uint64_t id=aliasOf(c.id.pub_key);Peer* p=owner.contact(id);if(!p){if(owner.peerCount>=MAX_CONTACTS)return;p=&owner.peers[owner.peerCount++];*p={};p->id=id;}
  // Short UI IDs are aliases only. Full keys are always used for cryptography.
  if(p->type&&memcmp(p->publicKey,c.id.pub_key,32)){owner.rejected++;owner.event="Contact ID collision";return;}
  memcpy(p->publicKey,c.id.pub_key,32);copyUtf8(p->name,c.name,sizeof(p->name));p->type=c.type;p->pathLength=c.out_path_len;p->position=c.gps_lat||c.gps_lon;p->latitude=c.gps_lat/1e6f;p->longitude=c.gps_lon/1e6f;
  if(heard){p->heard=true;p->seen=millis();p->rssi=owner.lastRssi;p->snr=owner.lastSnr;if(hops!=255)p->hops=hops;}owner.dirty=true;
 }
 // A full table makes room for a new node: MeshCore overwrites the contact heard longest ago that
 // is not a favourite. Favourites here are chat nodes and any node with chat history or a chess game.
 uint32_t protectedAt=0;
#if defined(MM_BOARD_M9)
 // The IDs in use are gathered once per pass instead of reading the whole history for every contact, and the table is
 // searched only for a contact whose mark changes.
 uint64_t busyIds[2*64+4+sizeof(ChessNet::matches)/sizeof(ChessMatch)];unsigned busyCount=0;
 void gatherBusy(){
  busyCount=0;auto add=[&](uint64_t id){if((busyCount&&busyIds[busyCount-1]==id)||busyCount==sizeof busyIds/sizeof *busyIds)return;busyIds[busyCount++]=id;};
  for(auto& wait:owner.pending)if(wait.active)add(wait.message.destination);
  for(auto& g:chessNet.matches)if(g.state!=ChessMatch::Free)add(g.peer);
  for(unsigned i=0;i<owner.historyCount;i++){add(owner.history[i].source);add(owner.history[i].destination);}
 }
 void protectContacts(){
  gatherBusy();
  for(int i=0;i<getNumContacts();i++){
   ContactInfo c;if(!getContactByIdx(i,c))continue;uint64_t id=aliasOf(c.id.pub_key);
   auto* entry=nodebook::find(c.id.pub_key);
   uint8_t mark=c.type==ADV_TYPE_CHAT||std::find(busyIds,busyIds+busyCount,id)!=busyIds+busyCount||
                duels.playsWith(id)||remote::keeps(c.id.pub_key)||(entry&&(entry->flags&nodebook::FlagFavorite));
   if((c.flags&1)==mark)continue;
   ContactInfo* p=lookupContactByPubKey(c.id.pub_key,32);if(p)p->flags=(p->flags&~1)|mark;
  }
  protectedAt=millis();
 }
#else
 bool inUse(uint64_t id){
  for(unsigned i=0;i<owner.historyCount;i++){auto& m=owner.history[i];if(m.source==id||m.destination==id)return true;}
  for(auto& g:chessNet.matches)if(g.state!=ChessMatch::Free&&g.peer==id)return true;
  if(duels.playsWith(id))return true;
  return false;
 }
 void protectContacts(){for(int i=0;i<getNumContacts();i++){ContactInfo c;if(!getContactByIdx(i,c))continue;ContactInfo* p=lookupContactByPubKey(c.id.pub_key,32);if(p)p->flags=(p->flags&~1)|((p->type==ADV_TYPE_CHAT||inUse(aliasOf(p->id.pub_key)))?1:0);}protectedAt=millis();}
#endif
 protected:
 bool shouldOverwriteWhenFull() const override{return true;}
 void onContactOverwrite(const uint8_t* key) override{
  Peer* p=owner.contact(aliasOf(key));if(p){unsigned i=p-owner.peers;memmove(owner.peers+i,owner.peers+i+1,sizeof(Peer)*(owner.peerCount-i-1));owner.peerCount--;owner.peers[owner.peerCount]={};}
  owner.replaced++;contactsDue=millis()+2000;owner.dirty=true;appLink::keyEvent(0x8F,key);
 }
 public:
 // A contact known only by its key (no advert heard yet): messages to it go by flood until a path is found.
 // A backup (docs/backup.md) also gives the type and the position.
 bool learn(const uint8_t key[32],const char* name,uint8_t type=ADV_TYPE_CHAT,int32_t lat=0,int32_t lon=0){
  uint64_t id=aliasOf(key);if(owner.contact(id)||!memcmp(key,self_id.pub_key,32))return true;ContactInfo c={};c.id=mesh::Identity(key);copyUtf8(c.name,name,sizeof(c.name));c.type=type;c.out_path_len=OUT_PATH_UNKNOWN;
#if MM_NODEBOOK
  c.lastmod=coreRtc.getCurrentTime();
#else
  c.lastmod=uint32_t(time(nullptr));
#endif
  c.gps_lat=lat;c.gps_lon=lon;
  if(!addContact(c))return false;updateContact(c,false);contactsDue=millis()+2000;
#if MM_NODEBOOK
  appLink::advert(c,false);
#endif
  return true;}
#if MM_NODEBOOK
#include "M9RadioContacts.inc"
 // A node of the catalogue becomes an active contact again; a full table gives up its longest unheard one.
 MeshRadio::ContactResult activate(uint64_t id){
  if(owner.contact(id))return MeshRadio::ContactReady;
  const nodebook::Node* found=nodebook::find(id);if(!found)return MeshRadio::ContactUnknown;
  const nodebook::Node n=*found;if(!memcmp(n.key,self_id.pub_key,32))return MeshRadio::ContactUnknown;
  ContactInfo c;materialize(n,c);
  // Preserve all chat contacts (including those outside the recent history).
  // Only release a repeater if its key and route are already backed up.
  if(getNumContacts()>=MAX_CONTACTS){
   protectContacts();
   for(int i=0;i<getNumContacts();i++){
    ContactInfo old;if(!getContactByIdx(i,old))continue;
    auto* p=lookupContactByPubKey(old.id.pub_key,32);if(!p)continue;
    auto* saved=nodebook::find(old.id.pub_key);
    unsigned bytes=(old.out_path_len&63)*((old.out_path_len>>6)+1);
    if(old.type!=ADV_TYPE_REPEATER||!saved||!nodebook::persisted(old.id.pub_key)||saved->type!=old.type||saved->advert<old.last_advert_timestamp||
       (old.out_path_len!=OUT_PATH_UNKNOWN&&(old.out_path_len!=saved->pathLength||
        bytes>sizeof saved->path||memcmp(old.out_path,saved->path,bytes)))){
     p->flags|=1;continue;
    }
   }
  }
  c.flags|=1;
  if(!addContact(c))return MeshRadio::ContactFull;
  updateContact(c,false);contactsDue=millis()+2000;appLink::advert(c,false);
  // Heard earlier in this session: its signal and time are still valid.
  uint32_t age=uint32_t(time(nullptr))-n.seen;Peer* p=owner.contact(id);
  if(p&&n.seen&&age<millis()/1000&&n.flags&nodebook::FlagSignal){p->heard=true;p->seen=millis()-age*1000;p->rssi=n.rssi;p->snr=n.snr/4.0f;if(n.hops!=255)p->hops=n.hops;}
  return MeshRadio::ContactReady;}
#endif
 protected:
 void onDiscoveredContact(ContactInfo& c,bool added,uint8_t pathLen,const uint8_t* path) override{updateContact(c,true,pathLen&63);contactsDue=millis()+2000;appLink::advert(c,added);if(path&&mesh::Packet::isValidPathLen(pathLen))appLink::storeAdvertPath(c,pathLen,path);}
 void logRxRaw(float snr,float rssi,const uint8_t raw[],int len) override{appLink::logRxRaw(snr,rssi,raw,len);}
 ContactInfo* processAck(const uint8_t* data) override{
  uint32_t ack;memcpy(&ack,data,4);uint64_t appTo=0;uint32_t appId=appLink::confirm(ack,appTo);
  for(auto& wait:owner.pending)if(wait.active&&wait.started)for(unsigned i=0;i<wait.attempts;i++)if(wait.ack[i]==ack){
   Peer* p=owner.contact(wait.message.destination);
#if MM_NODEBOOK
   ContactInfo* c=messageContact(wait.message.destination);
#else
   ContactInfo* c=p?lookupContactByPubKey(p->publicKey,32):nullptr;
#endif
   if(!c)return nullptr;
   // The ACK packet itself is not at hand: its signal and hops may be a repeater's. Only a zero-hop direct
   // delivery proves the node still hears us directly.
   wait.active=false;updateContact(*c,false);if(p&&wait.route[i]==ChatMessage::RouteDirect&&!wait.hops[i]){p->heard=true;p->seen=millis();p->hops=0;}
   owner.track(wait,i,true,c->out_path_len,c->out_path);owner.status(wait.message.id,ChatMessage::Delivered);
#if defined(MM_BOARD_M9)
   if(!wait.message.game&&!wait.app&&c->type==ADV_TYPE_ROOM)appLink::ownMessage(wait.message,wait.wireTimestamp);
#endif
   if(!wait.message.game){owner.delivered++;owner.event="Delivered to "+String(c->name);hardware.beep();}return c;
  }
  // An app's message after its one attempt timed out: the app still counts it as delivered.
  if(appId){
#if MM_NODEBOOK
   ContactInfo* c=messageContact(appTo);
#else
   Peer* p=owner.contact(appTo);ContactInfo* c=p?lookupContactByPubKey(p->publicKey,32):nullptr;
#endif
   if(!c)return nullptr;owner.status(appId,ChatMessage::Delivered);owner.delivered++;owner.event="Delivered to "+String(c->name);return c;}
  return checkConnectionsAck(data); // a server's ACK of a keep-alive (logins of a companion app)
 }
 void onContactPathUpdated(const ContactInfo& c) override{
#if MM_NODEBOOK
  if(c.out_path_len!=OUT_PATH_UNKNOWN&&(c.out_path_len&63)*((c.out_path_len>>6)+1)>sizeof(nodebook::Node::path))
   nodebook::resetPath(c.id.pub_key);
#endif
  updateContact(c,false);
#if MM_NODEBOOK
  if(&c==&catalogueRx)return;
#endif
  contactsDue=millis()+2000;appLink::keyEvent(0x81,c.id.pub_key);}
 // A flood packet carries the hops it travelled; a direct one arrives with its path consumed, so the
 // (symmetric) path to the sender stands for it.
 static uint8_t hopsOf(const ContactInfo& c,const mesh::Packet* packet){return packet->isRouteFlood()?packet->getPathHashCount():c.out_path_len==OUT_PATH_UNKNOWN?255:c.out_path_len&63;}
 void onMessageRecv(const ContactInfo& c,mesh::Packet* packet,uint32_t timestamp,const char* text) override{uint8_t hops=hopsOf(c,packet);updateContact(c,true,hops);if(receiveMessage(aliasOf(c.id.pub_key),owner.nodeId,timestamp,c.name,text,packet,hops))appLink::contactMessage(c,packet,timestamp,text);markConnectionActive(c);}
 // Replies of repeater and room CLIs and room posts: for a companion app (the screen does not show them yet).
 void onCommandDataRecv(const ContactInfo& c,mesh::Packet* packet,uint32_t stamp,const char* text) override{markConnectionActive(c);remote::onCli(c,text);appLink::cliMessage(c,packet,stamp,text);}
 // A room post: the room's conversation in the history, under its author's name (a contact, else its key).
 void onSignedMessageRecv(const ContactInfo& c,mesh::Packet* packet,uint32_t stamp,const uint8_t* author,const char* text) override{
  markConnectionActive(c);char name[25];ContactInfo* a=lookupContactByPubKey(author,4);
  if(a)copyUtf8(name,a->name,sizeof(name));else if(!memcmp(author,self_id.pub_key,4))copyUtf8(name,config.name,sizeof(name));else snprintf(name,sizeof(name),"%02X%02X%02X%02X",author[0],author[1],author[2],author[3]);
  receiveMessage(aliasOf(c.id.pub_key),owner.nodeId,stamp,name,text,packet,hopsOf(c,packet));appLink::roomPost(c,packet,stamp,author,text);
 }
 uint32_t calcFloodTimeoutMillisFor(uint32_t airtime) const override{return 15000+airtime*4+config.hops*5000;}
 // Our flood packets (messages, ACKs, path returns, requests, adverts) carry the path hash size chosen in the
 // settings and the transport code of their region (MeshRadio::scopeKey), if any.
 void floodKey(mesh::Packet* p,uint32_t delay,bool scoped,const uint8_t key[16]){
  if(!scoped){sendFlood(p,delay,config.pathHash);return;}
  TransportKey scope;memcpy(scope.key,key,16);uint16_t codes[2]={scope.calcTransportCode(p),0};sendFlood(p,codes,delay,config.pathHash);
 }
 void floodScoped(mesh::Packet* p,uint32_t delay,int channel=-1){uint8_t key[16];bool scoped=owner.scopeKey(channel,key);floodKey(p,delay,scoped,key);}
 int channelOf(const mesh::GroupChannel& ch) const{for(unsigned i=0;i<owner.channelCount;i++)if(!memcmp(owner.channelList[i].secret,ch.secret,16))return i;return -1;}
 void sendFloodScoped(const ContactInfo&,mesh::Packet* p,uint32_t delay) override{floodScoped(p,delay);}
 void sendFloodScoped(const mesh::GroupChannel& ch,mesh::Packet* p,uint32_t delay) override{floodScoped(p,delay,channelOf(ch));}
 uint32_t calcDirectTimeoutMillisFor(uint32_t airtime,uint8_t path) const override{return 10000+airtime*4*(1+(path&63));}
 void onSendTimeout() override{} // Facade owns four pending sends and bounded retries.
 void onChannelMessageRecv(const mesh::GroupChannel& channel,mesh::Packet* packet,uint32_t stamp,const char* text) override{
  uint64_t dest=::channels::idOf(channel.secret);const ::channels::Channel* c=owner.channel(dest);
  const char* split=strstr(text,": ");String name=split?String(text).substring(0,split-text):c?String(c->name):String("?");
  if(split&&name==config.name){for(unsigned i=0;i<owner.historyCount;i++){auto& old=owner.history[i];if(old.outgoing&&old.destination==dest&&recentMessage(old)&&!strcmp(old.text,split+2)){if(old.heard<255)old.heard++;old.echoSaved=false;owner.echoDue=millis()+2000;notifications::repeatPacket(old.packet);owner.dirty=true;return;}}}
  uint8_t hash[32];mesh::Utils::sha256(hash,32,(const uint8_t*)name.c_str(),name.length());uint64_t source=aliasOf(hash);
#ifndef MM_NRF52
  if(split)groupmap::receive(dest,split+2);
#endif
  // Channel sender names are unverified; never turn them into keyed contacts.
  if(receiveMessage(source,dest,stamp,name.c_str(),split?split+2:text,packet,packet->isRouteFlood()?packet->getPathHashCount():255))appLink::channelMessage(owner.channelIndex(dest),packet,stamp,text);
 }
 uint8_t onContactRequest(const ContactInfo&,uint32_t,const uint8_t*,uint8_t,uint8_t*) override{return 0;}
 void onContactResponse(const ContactInfo& c,const uint8_t* data,uint8_t len) override{if(!regions::onResponse(c,data,len)&&!remote::onResponse(c,data,len))appLink::response(c,data,len);}
 void onControlDataRecv(mesh::Packet* p) override{ // zero-hop node discovery
#if defined(MM_BOARD_M9)
  if(m9discovery::onControl(p->payload,p->payload_len))return;
#endif
  if(!netfind::onControl(p)&&!regions::onControl(p))appLink::control(p);
 }
 // The region search asks repeaters that need not be contacts: their answers are matched after the contacts'.
 int contactMatches=0;uint8_t regionPeers[MAX_SEARCH_RESULTS];
 int searchPeersByHash(const uint8_t* hash) override{
  contactMatches=BaseChatMesh::searchPeersByHash(hash);
  int first=contactMatches+regions::peers(hash,regionPeers,MAX_SEARCH_RESULTS-contactMatches);
#if MM_NODEBOOK
  static_assert(PATH_HASH_SIZE==1,"catalogue sender prefix");
  return extendCandidates(*hash,first);
#else
  return first;
#endif
 }
 void getPeerSharedSecret(uint8_t* secret,int i) override{
  if(i<contactMatches){BaseChatMesh::getPeerSharedSecret(secret,i);return;}
#if MM_NODEBOOK
  if(i>=catalogueStart){
   auto& n=*nodebook::at(candidates[i-catalogueStart]);
   selectedCandidate=i;receiveSecret(n,secret);return;
  }
#endif
  if(const uint8_t* k=regions::peerKey(regionPeers[i-contactMatches]))self_id.calcSharedSecret(secret,k);
 }
 void onPeerDataRecv(mesh::Packet* p,uint8_t type,int i,const uint8_t* secret,uint8_t* data,size_t len) override{
  if(i<contactMatches){BaseChatMesh::onPeerDataRecv(p,type,i,secret,data,len);return;}
#if MM_NODEBOOK
  if(i>=catalogueStart){
   if(i==selectedCandidate&&type==PAYLOAD_TYPE_TXT_MSG)dispatchContactData(catalogueRx,p,type,secret,data,len);
   return;
  }
#endif
  const uint8_t* k=regions::peerKey(regionPeers[i-contactMatches]);if(k&&type==PAYLOAD_TYPE_RESPONSE)regions::onAnswer(k,data,len);
 }
 bool onPeerPathRecv(mesh::Packet* p,int i,const uint8_t* secret,uint8_t* path,uint8_t pathLen,uint8_t extraType,uint8_t* extra,uint8_t extraLen) override{
#if MM_NODEBOOK
  if(i>=catalogueStart)return i==selectedCandidate&&onContactPathRecv(catalogueRx,p->path,p->path_len,path,pathLen,extraType,extra,extraLen);
#endif
  return i<contactMatches&&BaseChatMesh::onPeerPathRecv(p,i,secret,path,pathLen,extraType,extra,extraLen);
 }
 void onTraceRecv(mesh::Packet* packet,uint32_t tag,uint32_t auth,uint8_t flags,const uint8_t* snrs,const uint8_t* hashes,uint8_t pathLen) override{if(!remote::onTrace(packet,tag,flags,snrs,hashes,pathLen))appLink::traced(packet,tag,auth,flags,snrs,hashes,pathLen);}
 // The answer to an app's path discovery reports both paths and is not stored as the route (as in stock MeshCore).
 bool onContactPathRecv(ContactInfo& c,uint8_t* inPath,uint8_t inLen,uint8_t* outPath,uint8_t outLen,uint8_t extraType,uint8_t* extra,uint8_t extraLen) override{
#if defined(MM_BOARD_M9)
  if(remote::onDiscovery(c,inPath,inLen,outPath,outLen,extraType,extra,extraLen))return false;
#endif
  if(appLink::discovered(c,inPath,inLen,outPath,outLen,extraType,extra,extraLen))return false;
  return BaseChatMesh::onContactPathRecv(c,inPath,inLen,outPath,outLen,extraType,extra,extraLen);
 }
 bool allowPacketForward(const mesh::Packet* p) override{bool allowed=config.relay&&config.hops>0&&!netfind::running()&&p->getPathHashCount()<config.hops;if(allowed){auto& f=forwarded[nextForwarded];p->calculatePacketHash(f.hash);f.at=millis();nextForwarded=(nextForwarded+1)%32;}return allowed;}
 int calcRxDelay(float,uint32_t) const override{return 0;}
#if !defined(MM_NRF52)
 void logRx(mesh::Packet* p,int len,float) override{packetlog::add(p,len,false,owner.lastSnr,owner.lastRssi);}
#endif
 void logTx(mesh::Packet* packet,int len) override{
#if defined(MM_BOARD_M9)
  lastTxMs=millis();remote::txFinished(packet,true);
  if(packet->getPayloadType()==PAYLOAD_TYPE_CONTROL)m9discovery::onSent(packet->payload,packet->payload_len);
#endif
#if !defined(MM_NRF52)
  packetlog::add(packet,len,true,0,0);
#endif
  owner.txCount++;uint8_t hash[8];packet->calculatePacketHash(hash);uint32_t id;memcpy(&id,hash,4);
  bool own=false;for(auto& p:owner.pending)if(p.active&&p.started&&p.hash==id){if(p.probe)wardrive::probeSent(p.message.id,id);owner.status(p.message.id,ChatMessage::Sent);own=true;if(::channels::isChannel(p.message.destination)){
#if defined(MM_BOARD_M9)
   if(!p.message.game&&!p.probe&&!p.message.app)appLink::ownMessage(p.message,p.wireTimestamp);
#endif
   p.active=false;
  }}
  if(!own)for(auto& f:forwarded)if(f.at&&millis()-f.at<60000&&!memcmp(f.hash,hash,8)){owner.relayed++;f.at=0;break;}owner.dirty=true;
 }
 void logTxFail(mesh::Packet* packet,int) override{
#if defined(MM_BOARD_M9)
  remote::txFinished(packet,false);
  if(packet->getPayloadType()==PAYLOAD_TYPE_CONTROL)m9discovery::onSendFailed(packet->payload,packet->payload_len);
#endif
  uint8_t hash[8];packet->calculatePacketHash(hash);uint32_t id;memcpy(&id,hash,4);for(auto& p:owner.pending)if(p.active&&p.hash==id){p.active=false;owner.status(p.message.id,ChatMessage::Failed,true);}owner.radioError=owner.radioError?owner.radioError:RADIOLIB_ERR_TX_TIMEOUT;owner.event="Radio TX error "+String(owner.radioError);owner.dirty=true;}
 // Only the joined channels match (the free table slots would match their own hash byte).
 int searchChannelsByHash(const uint8_t* hash,mesh::GroupChannel dest[],int max) override{
  int n=0;for(unsigned i=0;i<owner.channelCount&&n<max;i++){ChannelDetails d;if(getChannel(i,d)&&d.channel.hash[0]==hash[0])dest[n++]=d.channel;}return n;
 }
 mesh::DispatcherAction onRecvPacket(mesh::Packet* pkt) override{
  uint8_t type=pkt->getPayloadType();
#if MM_WARDRIVE
  if(wardrive::running()
#if defined(MM_BOARD_M9)
     &&!(type==PAYLOAD_TYPE_CONTROL&&m9discovery::ownResponse(pkt->payload,pkt->payload_len))
#endif
  ){uint8_t hash[MAX_HASH_SIZE];pkt->calculatePacketHash(hash);uint32_t id;memcpy(&id,hash,4);wardrive::heard(id,type,pkt->isRouteFlood(),pkt->path_len,pkt->path,pkt->payload,pkt->payload_len,owner.lastSnr,owner.lastRssi);}
#endif
  if((type==PAYLOAD_TYPE_GRP_TXT||type==PAYLOAD_TYPE_GRP_DATA)&&pkt->payload_len>3){mesh::GroupChannel found[1];if(!searchChannelsByHash(pkt->payload,found,1)){uint8_t hash[8];pkt->calculatePacketHash(hash);uint32_t id;memcpy(&id,hash,4);owner.noteChannel(pkt->payload,pkt->payload_len,id);}}
  return BaseChatMesh::onRecvPacket(pkt);
 }
 public:
 bool identitySaved=false,announce=false;
 void syncChannels(){for(unsigned i=0;i<::channels::Max;i++){ChannelDetails d={};if(i<owner.channelCount){memcpy(d.channel.secret,owner.channelList[i].secret,16);strlcpy(d.name,owner.channelList[i].name,sizeof(d.name));}setChannel(i,d);}}
 MeshCoreBackend(MeshRadio& o):BaseChatMesh(coreRadio,coreMillis,coreRandom,coreRtc,corePool,coreTables),owner(o){}
 bool initialize(){
  Preferences p;if(!p.begin("meshmesh-mc",false))return false;bool created;
  if(!loadIdentity(p,self_id,created)){p.end();return false;}announce=created;identitySaved=true;
  owner.nodeId=aliasOf(self_id.pub_key);syncChannels();ChannelDetails channel;getChannel(0,channel);mesh::Utils::sha256((uint8_t*)&owner.networkId,4,channel.channel.secret,16);
  // Like a stock companion, the node announces itself on its own only when a new key, a new name or a return
  // from the repeater role has not been announced yet; otherwise adverts are manual (ADV, position, "hello").
  if(p.getString("adv_name","")!=config.name||p.getUChar("adv_type",ADV_TYPE_CHAT)!=ADV_TYPE_CHAT)announce=true;
  restoreClockFloor(p);
#if MM_NODEBOOK
  nodebook::begin(); // before the contacts: they are added to the catalogue
#endif
  // Contacts live in MeshMesh storage; an older firmware kept them in NVS, which is moved once and freed.
  {ContactBlob* blob=new ContactBlob;bool found=readStored(ContactsFile,ContactsTemp,blob,sizeof(*blob))&&validBlob(*blob),fromNvs=false;
   if(!found&&p.getBytesLength("contacts")==sizeof(ContactBlob)){p.getBytes("contacts",blob,sizeof(*blob));found=fromNvs=validBlob(*blob);}
#if MAX_CONTACTS>24
   if(!found&&readOldContacts(*blob,p,fromNvs)){found=true;contactsDue=millis()+2000;}
#endif
   if(found&&hardware.fsOk&&p.isKey("contacts")&&(!fromNvs||writeStored(ContactsFile,ContactsTemp,blob,sizeof(*blob))))p.remove("contacts");
   if(found)for(unsigned i=0;i<blob->count;i++){auto& saved=blob->contacts[i];if(!mesh::Packet::isValidPathLen(saved.pathLength)&&saved.pathLength!=OUT_PATH_UNKNOWN)continue;ContactInfo c={};c.id=mesh::Identity(saved.key);memcpy(c.name,saved.name,32);c.name[31]=0;if(!meshmesh::validUtf8((const uint8_t*)c.name,strlen(c.name)))continue;c.type=saved.type;c.out_path_len=saved.pathLength;memcpy(c.out_path,saved.path,64);c.last_advert_timestamp=saved.advert;c.lastmod=min(saved.advert,coreRtc.getCurrentTime());c.gps_lat=saved.lat;c.gps_lon=saved.lon;addContact(c);updateContact(c,false);} // last advert: the order of replacement
   delete blob;
  }p.end();begin();return true;
 }
 void saveContacts(){ContactBlob* blob=new ContactBlob;blob->count=min(getNumContacts(),MAX_CONTACTS);for(unsigned i=0;i<blob->count;i++){ContactInfo c;if(!getContactByIdx(i,c))continue;auto& dest=blob->contacts[i];memcpy(dest.key,c.id.pub_key,32);memcpy(dest.name,c.name,32);dest.type=c.type;dest.pathLength=c.out_path_len;memcpy(dest.path,c.out_path,64);dest.advert=c.last_advert_timestamp;dest.lat=c.gps_lat;dest.lon=c.gps_lon;}mesh::Utils::sha256(blob->hash,32,(const uint8_t*)blob,offsetof(ContactBlob,hash));
  // Only 24-contact builds fall back to NVS; larger lists require MeshMesh LittleFS.
  bool saved=writeStored(ContactsFile,ContactsTemp,blob,sizeof(*blob));
#if MAX_CONTACTS<=24
  if(!saved&&!hardware.fsOk){Preferences p;saved=p.begin("meshmesh-mc",false)&&p.putBytes("contacts",blob,sizeof(*blob))==sizeof(*blob);p.end();}
  #endif
  if(saved&&hardware.fsOk){Preferences p;if(p.begin("meshmesh-mc",false)){p.remove("contacts");p.end();}}
  owner.contactsSaved=saved;delete blob;contactsDue=0;}
 template<class Blob>static bool validBlob(const Blob& b){uint8_t digest[32];mesh::Utils::sha256(digest,32,(const uint8_t*)&b,offsetof(Blob,hash));return b.version==Blob::Expected&&b.count<=Blob::Capacity&&!memcmp(digest,b.hash,32);}
#if MAX_CONTACTS>24
 static bool readOldContacts(ContactBlob& out,Preferences& p,bool& fromNvs){
  std::unique_ptr<ContactBlobV1> old(new(std::nothrow) ContactBlobV1);if(!old)return false;
  bool found=readStored(ContactsFile,ContactsTemp,old.get(),sizeof(*old))&&validBlob(*old);
  if(!found&&p.getBytesLength("contacts")==sizeof(*old)){p.getBytes("contacts",old.get(),sizeof(*old));found=fromNvs=validBlob(*old);}
  if(found){out.count=old->count;for(unsigned i=0;i<out.count;i++)out.contacts[i]=old->contacts[i];mesh::Utils::sha256(out.hash,32,(const uint8_t*)&out,offsetof(ContactBlob,hash));}return found;
 }
#endif
 bool reserveStamp(uint32_t stamp){Preferences p;if(!p.begin("meshmesh-mc",false))return false;bool saved=p.putUInt("last_tx",stamp)==4;p.end();return saved;}
 bool advertise(bool requirePosition=false,bool zeroHop=false){if(!identitySaved||!config.bootCounter)return false;if(requirePosition&&!hardware.gpsFix())return false;coreRtc.setCurrentTime(coreRtc.getCurrentTimeUnique());auto* pkt=config.gps&&hardware.gpsFix()?createSelfAdvert(config.name,hardware.gps.location.lat(),hardware.gps.location.lng()):createSelfAdvert(config.name);if(!pkt)return false;uint32_t stamp=meshmesh::get32(pkt->payload+32);Preferences p;if(!p.begin("meshmesh-mc",false)){releasePacket(pkt);return false;}bool saved=p.putUInt("last_advert",stamp)==4;if(saved){p.putString("adv_name",config.name);p.putUChar("adv_type",ADV_TYPE_CHAT);}p.end();if(!saved){releasePacket(pkt);return false;}if(zeroHop)sendZeroHop(pkt);else floodScoped(pkt,0);return true;}
 // A relayed path came with a path return and is used as is (the retries flood). "Direct" holds only while the
 // node is heard without relays: within 30 minutes and 5 dB over the SF floor (nodes do not announce periodically).
 bool pathTrusted(const ContactInfo& c){
  if(c.out_path_len&63)return true;Peer* p=owner.contact(aliasOf(c.id.pub_key));
#if MM_NODEBOOK
  if(!p){
   auto* n=nodebook::find(c.id.pub_key);
   return n&&n->hops==0&&n->seen&&(n->flags&nodebook::FlagSignal)&&uint32_t(time(nullptr))-n->seen<1800&&n->snr/4.f>=-2.5f*(config.sf-4)+5;
  }
#endif
  return p&&p->heard&&p->hops==0&&millis()-p->seen<1800000&&p->snr>=-2.5f*(config.sf-4)+5;
 }
 bool startMessage(MeshRadio::Pending& wait){
  mesh::Packet* packet=nullptr;unsigned attempt=wait.attempts;
  if(::channels::isChannel(wait.message.destination)){int i=owner.channelIndex(wait.message.destination);ChannelDetails channel;if(i<0||!getChannel(i,channel))return false;uint8_t bytes[5+MAX_TEXT_LEN]={};meshmesh::put32(bytes,wait.wireTimestamp);String text=String(config.name)+": "+wait.message.text;memcpy(bytes+5,text.c_str(),text.length());packet=createGroupDatagram(PAYLOAD_TYPE_GRP_TXT,channel.channel,bytes,5+text.length());}
  else{
#if MM_NODEBOOK
   ContactInfo* c=messageContact(wait.message.destination);
#else
   Peer* p=owner.contact(wait.message.destination);if(!p)return false;ContactInfo* c=lookupContactByPubKey(p->publicKey,32);
#endif
   if(!c||(c->type!=ADV_TYPE_CHAT&&c->type!=ADV_TYPE_ROOM&&!wait.app)){owner.event="Contact is not a chat node";return false;} // posts go to rooms too
   // Stock MeshCore layout. Keep timestamp/text stable for retries; attempt changes the ACK/hash.
   uint8_t wire=wait.app?wait.appAttempt:attempt,bytes[5+MAX_TEXT_LEN]={};meshmesh::put32(bytes,wait.wireTimestamp);bytes[4]=wire&3;size_t n=strlen(wait.message.text);memcpy(bytes+5,wait.message.text,n);mesh::Utils::sha256((uint8_t*)&wait.ack[attempt],4,bytes,5+n,self_id.pub_key,32);packet=createDatagram(PAYLOAD_TYPE_TXT_MSG,c->id,c->getSharedSecret(self_id),bytes,5+n);
   // Only the first attempt follows a trusted path; the retries flood, so a broken route does not lose the
   // message and the receiver's flood reply carries the new path back.
   if(packet){uint8_t hash[8];packet->calculatePacketHash(hash);memcpy(&wait.hash,hash,4);uint32_t airtime=coreRadio.getEstAirtimeFor(packet->getRawLength());
    bool viaPath=!wire&&c->out_path_len!=OUT_PATH_UNKNOWN&&pathTrusted(*c);wait.route[attempt]=viaPath?ChatMessage::RouteDirect:ChatMessage::RouteFlood;wait.hops[attempt]=viaPath?c->out_path_len&63:255;
    if(viaPath){sendDirect(packet,c->out_path,c->out_path_len);wait.due=millis()+calcDirectTimeoutMillisFor(airtime,c->out_path_len);}else{floodKey(packet,0,wait.scoped,wait.scopeKey);wait.due=millis()+calcFloodTimeoutMillisFor(airtime);}}
  }
  if(!packet)return false;
  if(::channels::isChannel(wait.message.destination)){uint8_t hash[8];packet->calculatePacketHash(hash);memcpy(&wait.hash,hash,4);wait.route[0]=ChatMessage::RouteFlood;wait.hops[0]=255;floodKey(packet,0,wait.scoped,wait.scopeKey);wait.due=millis()+45000;}
  {Peer* p=::channels::isChannel(wait.message.destination)?nullptr:owner.contact(wait.message.destination);ContactInfo* c=p&&wait.route[attempt]==ChatMessage::RouteDirect?lookupContactByPubKey(p->publicKey,32):nullptr;
#if MM_NODEBOOK
   if(!p&&wait.route[attempt]==ChatMessage::RouteDirect)c=messageContact(wait.message.destination);
#endif
   owner.track(wait,attempt,false,c?c->out_path_len:255,c?c->out_path:nullptr);}wait.started=true;wait.attempts++;return true;
 }
 // Path reset and removal are stock MeshCore contact operations; the next advert re-adds a removed node.
 bool resetPath(const uint8_t* key){ContactInfo* c=lookupContactByPubKey(key,32);if(!c)return false;resetPathTo(*c);
#if MM_NODEBOOK
  nodebook::resetPath(key);
#endif
  saveContacts();return true;}
 bool forget(const uint8_t* key){ContactInfo* c=lookupContactByPubKey(key,32);if(!c||!removeContact(*c))return false;saveContacts();return true;}
 void flush(){
#if MM_NODEBOOK
  nodebook::flush();
#endif
  if(contactsDue)saveContacts();}
 void tick(){
#if defined(MM_BOARD_M9)
  loop(); // service IRQ before any contact and storage work
  if(owner.transmitting||radioIrq)return;
  if(!protectedAt||millis()-protectedAt>=5000)protectContacts();
  // Avoid a long LittleFS commit just when a repeater might answer. Under
  // sustained traffic, bound the deferral. Explicit flush() still writes now.
  bool expecting=replyWindow();
  uint32_t now=millis();
  if(contactsDue&&int32_t(now-contactsDue)>=(expecting?30000:0))saveContacts();
  static uint32_t lastStep=0;
  if(!owner.busy()&&!radioIrq&&(!expecting||now-lastStep>=15000)){
   nodebook::tick();lastStep=now;
  }
#else
  if(!protectedAt||millis()-protectedAt>=5000)protectContacts();
  loop();if(contactsDue&&int32_t(millis()-contactsDue)>=0)saveContacts();
#endif
 }
};
#if defined(MM_RADIO_SX1276)
// SX127x routes interrupts to fixed DIO pins: only RX done (DIO0) is used, CRC is checked by readData.
int16_t MeshRadio::startReceiving(){return radio.startReceive();}
#else
int16_t MeshRadio::startReceiving(){constexpr uint32_t mask=(1UL<<RADIOLIB_IRQ_RX_DONE)|(1UL<<RADIOLIB_IRQ_CRC_ERR)|(1UL<<RADIOLIB_IRQ_HEADER_ERR)|(1UL<<RADIOLIB_IRQ_TIMEOUT);return radio.startReceive(UINT32_MAX,RADIOLIB_IRQ_RX_DEFAULT_FLAGS,mask);}
#endif
String MeshRadio::idText(uint64_t id) const{if(id==meshmesh::Broadcast)return "ALL";char b[17];snprintf(b,sizeof(b),"%04lX%08lX",(unsigned long)(id>>32),(unsigned long)(id&0xffffffffu));return b;}
static const mesh::LocalIdentity* selfIdentity(MeshCoreBackend* core){return core?&core->self_id:meshServer.identity();}
const uint8_t* MeshRadio::nodeKey() const{auto* self=selfIdentity(core);return self?self->pub_key:nullptr;}
bool MeshRadio::nodeSign(uint8_t sig[64],const uint8_t* data,size_t size) const{auto* self=selfIdentity(core);if(!self)return false;self->sign(sig,data,size);return true;}
bool MeshRadio::nodeVerify(const uint8_t key[32],const uint8_t sig[64],const uint8_t* data,size_t size){mesh::Identity id(key);return id.verify(sig,data,size);}
bool MeshRadio::learnContact(const uint8_t key[32],const char* name,uint8_t type,int32_t lat,int32_t lon){return core&&type>=ADV_TYPE_CHAT&&type<=ADV_TYPE_SENSOR&&core->learn(key,name,type,lat,lon);}
// Backup (docs/backup.md): the node key in MeshCore's export format (the 64-byte private key, hex). A restored key is
// stored for the next start: the running mesh keeps the old one. 1 saved, 0 the same key, -1 invalid, -2 storage.
String MeshRadio::privateKeyText() const{auto* self=selfIdentity(core);if(!self)return "";uint8_t b[96];const_cast<mesh::LocalIdentity*>(self)->writeTo(b,96);char out[129];mesh::Utils::toHex(out,b,64);memset(b,0,sizeof b);String s(out);memset(out,0,sizeof out);return s;}
int MeshRadio::restoreKey(const String& hex){
 uint8_t b[96];bool hexOk=hex.length()==128;for(unsigned i=0;hexOk&&i<128;i++)hexOk=isxdigit((unsigned char)hex[i]);
 if(!hexOk||!mesh::Utils::fromHex(b,64,hex.c_str())||!mesh::LocalIdentity::validatePrivateKey(b)){memset(b,0,sizeof b);return -1;}
 mesh::LocalIdentity id;id.readFrom(b,64);id.writeTo(b,96);auto* self=selfIdentity(core);int r=0;
 if(!self||memcmp(self->pub_key,b+64,32)){Preferences p;r=p.begin("meshmesh-mc",false)&&p.putBytes("identity",b,96)==96?1:-2;if(r==1)p.remove("adv_name");p.end();} // a new key announces itself
 memset(b,0,sizeof b);return r;}
String MeshRadio::publicKeyText() const{auto* self=selfIdentity(core);if(!self)return "";char out[65];mesh::Utils::toHex(out,self->pub_key,32);return out;}
unsigned MeshRadio::messageLimit(uint64_t destination) const{return channels::isChannel(destination)?min(151U,unsigned(MAX_TEXT_LEN-strlen(config.name)-2)):151;}
bool MeshRadio::resetPath(uint64_t id){Peer* p=contact(id);
#if MM_NODEBOOK
 if(!p){auto* n=nodebook::find(id);if(!n)return false;uint8_t key[32];memcpy(key,n->key,32);nodebook::resetPath(key);dirty=true;return true;}
#endif
 if(!p||!core||!core->resetPath(p->publicKey))return false;p->pathLength=255;dirty=true;return true;}
MeshRadio::ContactResult MeshRadio::activateContact(uint64_t id){
#if MM_NODEBOOK
 return core?core->activate(id):ContactUnavailable;
#else
 return contact(id)?ContactReady:ContactUnknown;
#endif
}
bool MeshRadio::removeContact(uint64_t id,bool forget){
 for(auto& wait:pending)if(wait.active&&wait.message.destination==id)return false;
 Peer* p=contact(id);
#if MM_NODEBOOK
 if(!p&&forget){dirty=true;return nodebook::forget(id);}
#endif
 if(!p||!core)return false;
 if(!core->forget(p->publicKey))return false;unsigned i=p-peers;memmove(peers+i,peers+i+1,sizeof(Peer)*(peerCount-i-1));peerCount--;peers[peerCount]={};dirty=true;
#if MM_NODEBOOK
 if(forget)nodebook::forget(id);
#else
 (void)forget;
#endif
 return true;
}
Peer* MeshRadio::contact(uint64_t id){for(unsigned i=0;i<peerCount;i++)if(peers[i].id==id)return &peers[i];return nullptr;}
void MeshRadio::begin(){
 nodeId=ESP.getEfuseMac();loadChannels();
#if defined(MM_EMULATOR) // QEMU: no transceiver, the chat node still starts for protocol checks (tools/companion_check.py)
 applyConfig();
#else
 if(!applyConfig()){restoreHistory();return;}
#endif
 if(config.role!=RoleNormal){ // MeshCore repeater or room server: no chat contacts or messages, the same key
  Preferences p;mesh::LocalIdentity self;bool created,loaded=p.begin("meshmesh-mc",false)&&loadIdentity(p,self,created);if(loaded)restoreClockFloor(p);p.end();
  if(!loaded||!meshServer.begin(config.role,coreRadio,coreMillis,coreRandom,coreRtc,corePool,coreTables,self)){ready=false;event="MeshCore identity storage error";}else{nodeId=aliasOf(self.pub_key);event=meshServer.room()?"MeshCore room server ready":"MeshCore repeater ready";}
 } else {core=new MeshCoreBackend(*this);if(!core->initialize()){ready=false;event="MeshCore identity storage error";}}
 restoreHistory();if(ready&&core&&core->announce)autoHelloDue=millis()+3000+esp_random()%2000;
}
bool MeshRadio::busy() const{return transmitting||corePool.getOutboundTotal()>0;}
void MeshRadio::flush(){
#if defined(MM_BOARD_M9)
 companion::flush();
#endif
 if(core)core->flush();meshServer.flush();if(echoDue){echoDue=millis();tickEchoes();}
#if defined(MM_BOARD_M9)
 archive::flush();
#endif
}
void MeshRadio::sleep(){
#if !defined(MM_QEMU)
 if(ready)radio.sleep();
#endif
 ready=false;
}
#if defined(MM_BOARD_M9)
uint32_t MeshRadio::discoveryReplyMs(){
 // Direct response: header and path length, control bytes, tag, full public key.
 return coreRadio.getEstAirtimeFor(40);
}
bool MeshRadio::sendDiscovery(uint32_t tag){
 if(!ready||held||!core||!config.bootCounter)return false;
 uint8_t data[10]={0x80,uint8_t(1<<ADV_TYPE_REPEATER)};memcpy(data+2,&tag,4); // full keys; since: 0, every repeater
 mesh::Packet* p=core->createControlData(data,sizeof(data));if(!p)return false;core->sendZeroHop(p);return true;
}
bool MeshRadio::cancelDiscovery(uint32_t tag){
 for(int i=0,n=corePool.getOutboundTotal();i<n;i++){auto* p=corePool.getOutboundByIdx(i);
  if(p&&p->getPayloadType()==PAYLOAD_TYPE_CONTROL&&p->payload_len==10&&p->payload[0]==0x80&&!memcmp(p->payload+2,&tag,4)){corePool.free(corePool.removeOutboundByIdx(i));return true;}}
 return false;
}
#endif
void MeshRadio::cancelPending(){
#if defined(MM_BOARD_M9)
 remote::cancelPending();
 m9discovery::abort();
#endif
 for(auto& p:pending)if(p.active){status(p.message.id,ChatMessage::Failed);p.active=false;}while(corePool.getOutboundTotal()){auto* packet=corePool.removeOutboundByIdx(0);corePool.free(packet);}}
namespace {uint32_t recalAt=0;bool recalFailed=false;}
#if !defined(MM_NRF52)
const char* MeshRadio::hold(){
 if(held)return nullptr;
#if defined(MM_QEMU)
 return "virtual"; // the QEMU packet radio has no RSSI to sweep (docs/t5-qemu.md)
#endif
 if(config.role!=RoleNormal)return "mode";
 if(!ready)return "offline";
 if(busy()||radioIrq||netfind::running()||(radio.getIrqFlags()&(irqPreamble|irqRxDone)))return "busy";
 for(const auto& p:pending)if(p.active)return "sending";
#if defined(MM_BOARD_M9)
 m9discovery::abort(); // the spectrum sweep hears no answers
#endif
 held=true;return nullptr;
}
void MeshRadio::release(){if(!held)return;held=false;recalAt=millis();recalFailed=!startRadio(true);}
#endif
bool MeshRadio::applyConfig(){
#if !defined(MM_NRF52)
 held=false;
#endif
 if(transmitting)return false;netfind::cancel();tuned=RadioProfile();cancelPending();return startRadio(false);
}
bool MeshRadio::tune(const RadioProfile& profile){
#if !defined(MM_NRF52)
 if(held)return false;
#endif
if(transmitting)return false;tuned=profile;return startRadio(true);}
bool MeshRadio::recalibrate(){
#if !defined(MM_NRF52)
 if(held)return false;
#endif
#if defined(MM_QEMU)
 if(transmitting)return false;recalAt=millis();recalibrations++;return startRadio(true);
#endif
 if(transmitting||radioIrq||(ready&&(radio.getIrqFlags()&(irqPreamble|irqRxDone))))return false; // not in the middle of a packet
 recalAt=millis();recalibrations++;recalFailed=!startRadio(true);return !recalFailed;
}
bool MeshRadio::startRadio(bool quiet){
#if defined(MM_BOARD_M9)
 m9discovery::abort(); // a reset or another profile: silence no longer means no coverage
#endif
#if defined(MM_QEMU)
 qradio::begin(tuned.set()?tuned:config.radio());ready=true;radioError=0;event="QEMU virtual packet radio";dirty=true;return true;
#endif
 const RadioProfile r=tuned.set()?tuned:config.radio();uint16_t preamble=r.sf<=8?32:16;
#if defined(MM_RADIO_SX1276)
 radioError=radio.begin(r.frequency,r.bandwidth,r.sf,r.cr,RADIOLIB_SX127X_SYNC_WORD,config.power,preamble,0);
 if(radioError){delay(150);radioError=radio.begin(r.frequency,r.bandwidth,r.sf,r.cr,RADIOLIB_SX127X_SYNC_WORD,config.power,preamble,0);}ready=radioError==0;
#else
 radioError=radio.begin(r.frequency,r.bandwidth,r.sf,r.cr,RADIOLIB_LR11X0_LORA_SYNC_WORD_PRIVATE,config.power,preamble,pins::radioTcxo);
 if(radioError){delay(150);radioError=radio.begin(r.frequency,r.bandwidth,r.sf,r.cr,RADIOLIB_LR11X0_LORA_SYNC_WORD_PRIVATE,config.power,preamble,pins::radioTcxo);}ready=radioError==0;
#endif
 if(ready){
#if defined(MM_HELTEC_V4)
 extern int heltecFemTx;radio.setRfSwitchPins(RADIOLIB_NC,heltecFemTx);
#elif defined(MM_BOARD_T096)
 radio.setCurrentLimit(140);radio.setRfSwitchPins(RADIOLIB_NC,pins::femTx); // KCT8103L CTX: HIGH while transmitting
#elif defined(MM_RADIO_SX1276)
 radio.setCurrentLimit(120);radio.setCRC(true);
#elif defined(MM_RADIO_SX1262)
 radio.setCurrentLimit(140);if(pins::radioRxEn>=0)radio.setRfSwitchPins(pins::radioRxEn,RADIOLIB_NC);
#else
 static const uint32_t dios[Module::RFSWITCH_MAX_PINS]={RADIOLIB_LR11X0_DIO5,RADIOLIB_LR11X0_DIO6,RADIOLIB_NC,RADIOLIB_NC,RADIOLIB_NC};
 static const Module::RfSwitchMode_t modes[]={{LR11x0::MODE_STBY,{LOW,LOW}},{LR11x0::MODE_RX,{HIGH,LOW}},{LR11x0::MODE_TX,{HIGH,HIGH}},{LR11x0::MODE_TX_HP,{LOW,HIGH}},{LR11x0::MODE_TX_HF,{LOW,LOW}},{LR11x0::MODE_GNSS,{LOW,LOW}},{LR11x0::MODE_WIFI,{LOW,LOW}},END_OF_MODE_TABLE};radio.setRfSwitchTable(dios,modes);
#endif
 // Station G2: its LNA saturates with the boosted gain (MeshCore keeps it off on this board).
#if !defined(MM_RADIO_SX1276) && !defined(MM_BOARD_STATION_G2)
 radio.setRxBoostedGainMode(true);
#endif
 radio.setPacketReceivedAction(onRadioIrq);radioIrq=false;radioError=startReceiving();ready=radioError==0;
 }if(!quiet||!ready){event=ready?"MeshCore radio ready":"Radio error "+String(radioError);dirty=true;}return ready;
}
bool MeshRadio::sendHello(){return ready&&(core?core->advertise():meshServer.advertise());}
bool MeshRadio::sendPosition(){if(!config.gps||!hardware.gpsFix()){event="GPS: waiting for fix";dirty=true;return false;}return sendHello();}
bool MeshRadio::sendMessage(const String& text,uint64_t destination){return queue(text,destination,false);}
uint32_t MeshRadio::sendGame(const String& text,uint64_t destination){return channels::isChannel(destination)?0:queue(text,destination,true);}
uint32_t MeshRadio::sendProbe(const String& text,uint64_t channel){return channels::isChannel(channel)?queue(text,channel,true,true):0;}
uint32_t MeshRadio::queue(const String& text,uint64_t destination,bool game,bool probe){
 size_t n=text.length();if(!ready||!core||!config.bootCounter||!n||n>messageLimit(destination)||!meshmesh::validUtf8((const uint8_t*)text.c_str(),n)||!destination||destination==nodeId){event="Message: invalid or radio offline";dirty=true;return false;}
 Pending* slot=nullptr;for(auto& wait:pending)if(!wait.active){slot=&wait;break;}if(!slot){event="Waiting for ACKs";dirty=true;return false;}
 if(channels::isChannel(destination)){if(channelIndex(destination)<0){event="Not a joined channel";dirty=true;return false;}}
 else{
#if MM_NODEBOOK
  auto* p=core->messageContact(destination);
#else
  auto* p=contact(destination);
#endif
  if(!p||(p->type!=ADV_TYPE_CHAT&&p->type!=ADV_TYPE_ROOM)){event="Send advert and discover chat contact first";dirty=true;return false;}} // a room takes posts
 auto& wait=*slot;wait={};wait.active=true;auto& m=wait.message;m.source=nodeId;m.destination=destination;m.session=config.bootCounter;m.id=++sequence;m.timestamp=time(nullptr);m.outgoing=true;m.status=ChatMessage::Queued;strcpy(m.name,config.name);strcpy(m.text,text.c_str());m.game=game;wait.probe=probe;wait.scoped=scopeKey(channels::isChannel(destination)?channelIndex(destination):-1,wait.scopeKey);wait.wireTimestamp=coreRtc.getCurrentTimeUnique();
#if defined(MM_BOARD_M9)
 m.sentStamp=wait.wireTimestamp;
#endif
 if(!core->reserveStamp(wait.wireTimestamp)){wait.active=false;event="MeshCore timestamp storage error";dirty=true;return 0;}if(game){dirty=true;return m.id;}addMessage(m);event=channels::isChannel(destination)?"Queued: broadcast":"Queued: waiting for delivery";return m.id;
}
void MeshRadio::status(uint32_t id,ChatMessage::Status value,bool txError){for(auto& p:pending)if(p.message.game&&p.message.id==id){if(p.probe){if(value==ChatMessage::Failed)wardrive::probeFailed(id);return;}if(!dicer.delivery(id,value)&&!tour::net.delivery(id,value)&&!duels.delivery(id,value))chessNet.delivery(id,value);return;}for(unsigned i=0;i<historyCount;i++)if(history[i].protocol==2&&history[i].outgoing&&history[i].source==nodeId&&history[i].session==config.bootCounter&&history[i].id==id){if(history[i].status==ChatMessage::Delivered||history[i].status==value)return;history[i].status=value;notifications::emit(txError?notifications::TxError:value==ChatMessage::Delivered?notifications::Confirmed:value==ChatMessage::Failed?notifications::Unconfirmed:notifications::Transmitted,history[i]);persist(history[i]);
#if defined(MM_BOARD_M9)
 if(!history[i].app&&!channels::isChannel(history[i].destination)&&(value==ChatMessage::Delivered||value==ChatMessage::Failed))appLink::localDMReady();
#endif
 dirty=true;break;}}
// Route of an outgoing message: the current attempt, or the one that got the ACK. Saved with the next status.
// The path: the route of a direct attempt, the one returned with a flood delivery; copies match the attempt's packet.
void MeshRadio::track(const Pending& wait,unsigned attempt,bool delivered,uint8_t pathLen,const uint8_t* path){
 if(wait.message.game||attempt>2)return;
 for(unsigned i=0;i<historyCount;i++){auto& m=history[i];if(m.protocol!=2||!m.outgoing||m.source!=nodeId||m.session!=config.bootCounter||m.id!=wait.message.id)continue;
  m.route=ChatMessage::Route(wait.route[attempt]);m.hops=wait.hops[attempt];m.tries=attempt+1;
  if(!delivered){m.packet=wait.hash;m.pathLen=255;}keepPath(m,pathLen,path);
  // A flood delivery brings the path back with the ACK.
  if(delivered&&m.route==ChatMessage::RouteFlood)m.hops=pathLen!=255?pathLen&63:255;
  dirty=true;break;}
}
String MeshRadio::routeText(const ChatMessage& m,bool brief) const{
 if(m.protocol!=2||m.route==ChatMessage::RouteNone||(m.outgoing&&(m.status==ChatMessage::Failed||channels::isChannel(m.destination))))return "";
 String hops=m.hops==255?String():!m.hops?String(brief?tr("direct","напр."):tr("direct","напрямую")):(brief?String(m.hops)+tr(" rpt"," ретр."):String(tr("via ","через "))+m.hops+tr(" rpt"," ретр."));
 String s=m.route==ChatMessage::RouteDirect?(hops.length()?hops:String(tr("routed","по маршруту")))
  :!m.outgoing?(hops.length()?hops:String("flood")) // incoming: how far it came
  :m.status==ChatMessage::Delivered&&hops.length()&&!brief?"flood, "+hops:String("flood");
 if(m.outgoing&&m.tries>1)s+=m.status==ChatMessage::Delivered?(brief?" #"+String(m.tries):String(tr(" · try "," · попытка "))+m.tries):" "+String(m.tries)+"/3";
 return s;
}
void MeshRadio::echo(uint32_t packet,uint8_t pathLen,const uint8_t* path){
 if(!packet||!mesh::Packet::isValidPathLen(pathLen))return;
#if MM_WARDRIVE
 wardrive::echo(packet,pathLen,path,lastSnr);
#endif
 notifications::repeatPacket(packet);
 for(unsigned i=0;i<historyCount;i++){auto& m=history[i];if(m.packet!=packet)continue;
  if(m.heard<255)m.heard++;if(m.outgoing)notifications::emit(notifications::Repeat,m);uint8_t size=(pathLen>>6)+1,count=pathLen&63;
  // The repeater it was heard from: the last hash of the copy; each one listed once, with its first SNR.
  if(count&&m.echoes<4){const uint8_t* last=path+(count-1)*size;bool known=false;for(unsigned e=0;e<m.echoes;e++)if(m.echo[e].size==size&&!memcmp(m.echo[e].hash,last,size))known=true;
   if(!known){auto& e=m.echo[m.echoes++];memset(e.hash,0,3);memcpy(e.hash,last,size);e.size=size;e.snr=int8_t(constrain(lroundf(lastSnr*4),-128,127));}}
  // Copies come in bursts: saved together a few seconds after the last one.
  m.echoSaved=false;echoDue=millis()+5000;dirty=true;return;}
}
static String hexOf(const uint8_t* b,size_t n){static const char d[]="0123456789ABCDEF";String s;s.reserve(n*2);for(size_t i=0;i<n;i++){s+=d[b[i]>>4];s+=d[b[i]&15];}return s;}
static size_t unhex(const char* s,uint8_t* out,size_t max){size_t n=0;auto v=[](char c)->int{return c>='0'&&c<='9'?c-'0':c>='A'&&c<='F'?c-'A'+10:c>='a'&&c<='f'?c-'a'+10:-1;};
 while(n<max&&s[0]&&s[1]){int a=v(s[0]),b=v(s[1]);if(a<0||b<0)break;out[n++]=a<<4|b;s+=2;}return n;}
void MeshRadio::pathJson(JsonObject j,const ChatMessage& m){
 if(m.pathLen!=255){j["path_len"]=m.pathLen;j["path"]=hexOf(m.path,min(size_t(((m.pathLen>>6)+1)*(m.pathLen&63)),sizeof(m.path)));}
 if(m.signal){j["snr"]=m.snr/4.0f;j["rssi"]=m.rssi;}
 if(m.heard)j["heard"]=m.heard;
 if(m.echoes){JsonArray a=j.createNestedArray("echoes");for(unsigned i=0;i<m.echoes;i++){JsonObject e=a.createNestedObject();e["hash"]=hexOf(m.echo[i].hash,m.echo[i].size);e["snr"]=m.echo[i].snr/4.0f;}}
}
void MeshRadio::pathRead(JsonObjectConst j,ChatMessage& m){
 uint8_t len=j["path_len"]|255;if(mesh::Packet::isValidPathLen(len)){m.pathLen=len;memset(m.path,0,sizeof(m.path));unhex(j["path"]|"",m.path,sizeof(m.path));}
 if(!j["snr"].isNull()){m.signal=true;m.snr=int8_t(constrain(lroundf((j["snr"]|0.0f)*4),-128,127));m.rssi=j["rssi"]|0;}
 m.heard=max(m.heard,uint8_t(j["heard"]|0));
 JsonArrayConst a=j["echoes"];if(!a.isNull()){m.echoes=0;for(JsonObjectConst e:a){if(m.echoes>=4)break;auto& x=m.echo[m.echoes];memset(x.hash,0,3);x.size=unhex(e["hash"]|"",x.hash,3);if(!x.size)continue;x.snr=int8_t(constrain(lroundf((e["snr"]|0.0f)*4),-128,127));m.echoes++;}}
}
void MeshRadio::tickEchoes(){if(!echoDue||int32_t(millis()-echoDue)<0)return;echoDue=0;for(unsigned i=0;i<historyCount;i++)if(!history[i].echoSaved){history[i].echoSaved=true;persist(history[i]);}}
bool MeshRadio::clockSet(){return time(nullptr)>=1735689600;}
static uint32_t upSeconds(){return uint32_t(millis()/1000)+1;}
// The clock was set: the messages of this boot recorded before it get their time, saved as a later row.
void MeshRadio::stampLate(){
  uint32_t now=time(nullptr),up=upSeconds();
  for(unsigned i=0;i<historyCount;i++){auto& m=history[i];if(!m.uptime||m.timestamp)continue;
    uint32_t ago=up-m.uptime;if(ago<now&&now-ago>=1735689600){m.timestamp=now-ago;persist(m);}}
  unstamped=0;dirty=true;
}
// After the last failed attempt a known path is reset: the next message floods and learns a new one.
void MeshRadio::tick(){
#if defined(MM_BOARD_M9)
 static uint32_t maintenanceAt=0;
 if(!radioIrq&&!transmitting&&(!replyWindow()||millis()-maintenanceAt>=15000)){
  if(unstamped&&clockSet())stampLate();
  tickEchoes();compactHistoryTick();maintenanceAt=millis();
 }
#else
 if(unstamped&&clockSet())stampLate();
 tickEchoes();compactHistoryTick();
#endif
 uint32_t now=millis();
#if !defined(MM_NRF52)
 if(held)return;
#endif
 if(recalFailed){if(now-recalAt>=5000)recalibrate();return;} // retried until the transceiver answers again
 if(ready&&!busy()&&now-lastRxAt>=600000&&now-recalAt>=600000)recalibrate();
 if(!ready)return;if(meshServer.running()){meshServer.tick();return;}if(!core)return;core->tick();remote::tick();regions::tick();netfind::tick();now=millis();
 if(netfind::running())return; // our messages wait for the saved profile
 for(auto& p:pending)if(p.active){if(!p.started){if(!busy()&&!core->startMessage(p)){p.active=false;status(p.message.id,ChatMessage::Failed);}break;}if(int32_t(now-p.due)>=0&&!busy()){if(p.app){p.active=false;continue;} // the app retries itself
  if(p.attempts>=3||channels::isChannel(p.message.destination)){p.active=false;status(p.message.id,ChatMessage::Failed);if(!p.message.game)event="No delivery ACK";if(!channels::isChannel(p.message.destination)){Peer* c=contact(p.message.destination);if(c&&c->pathLength!=255)resetPath(c->id);
#if MM_NODEBOOK
   else if(!c)resetPath(p.message.destination);
#endif
  }}else if(!core->startMessage(p)){p.active=false;status(p.message.id,ChatMessage::Failed);}}}
 if(autoHelloDue&&int32_t(now-autoHelloDue)>=0&&!busy()
#if defined(MM_BOARD_M9)
    &&!replyWindow()
#endif
 ){if(sendHello())autoHelloDue=0;else autoHelloDue=now+5000;}
}
bool MeshRadio::selfTest(){const mesh::LocalIdentity* self=selfIdentity(core);if(!self||(core&&!core->identitySaved)||!mesh::Utils::selfTestAES())return false;const uint8_t text[]="MeshCore: Привет";uint8_t signature[64];self->sign(signature,text,sizeof(text)-1);if(!self->verify(signature,text,sizeof(text)-1))return false;signature[0]^=1;if(self->verify(signature,text,sizeof(text)-1))return false;uint8_t secret[32]={},cipher[64],plain[64];esp_fill_random(secret,32);int n=mesh::Utils::encryptThenMAC(secret,cipher,text,sizeof(text)-1);int len=mesh::Utils::MACThenDecrypt(secret,plain,cipher,n);if(len<int(sizeof(text)-1)||memcmp(text,plain,sizeof(text)-1))return false;cipher[n-1]^=1;if(mesh::Utils::MACThenDecrypt(secret,plain,cipher,n))return false;SHA256 hmac;hmac.resetHMAC(secret,32);hmac.update(cipher+2,n-3);hmac.finalizeHMAC(secret,32,cipher,2);if(mesh::Utils::MACThenDecrypt(secret,plain,cipher,n-1))return false;return meshmesh::validUtf8(text,sizeof(text)-1);}
String MeshRadio::diagnosticFrame() const{String result;result.reserve(lastFrameSize*2);char hex[3];for(size_t i=0;i<lastFrameSize;i++){snprintf(hex,3,"%02x",lastFrame[i]);result+=hex;}return result;}
bool MeshRadio::diagnosticIngest(const uint8_t*,size_t){rejected++;return false;} // Do not bypass authenticated RF reception.
// Channels: Public first, then the joined ones from NVS (name and key; the ID follows from the key).
namespace {
// Only the joined channels are stored (NVS is small and shared with Wi-Fi, Bluetooth and the contacts):
// version, count, 8 bytes of SHA-256 of the list, then name and key of each.
struct SavedChannel {char name[channels::NameBytes+1];uint8_t secret[16];};
struct ChannelHead {uint8_t version=2,count=0,hash[8]={};};
// Channel regions (0.15.0) in a record of their own, so an older firmware still reads the list: the channel ID
// (Public: ALL) and its region, for the channels with one.
struct SavedRegion {uint64_t id;char region[31];};
constexpr size_t RegionBytes=sizeof(channels::Channel::region);
bool opens(const uint8_t key[16],const uint8_t* payload,size_t length){
 if(length<4)return false;uint8_t secret[32]={},plain[MAX_PACKET_PAYLOAD];memcpy(secret,key,16);
 return mesh::Utils::MACThenDecrypt(secret,plain,payload+1,length-1)>0;
}
}
// A stored region: "*" or a valid name; anything else reads as "" (the default).
static void storedRegion(char* dest,const char* raw){
 char r[RegionBytes];memcpy(r,raw,sizeof(r));r[sizeof(r)-1]=0;
 strcpy(dest,!strcmp(r,regions::Unscoped)||regions::normalize(r)==r?r:"");
}
void MeshRadio::loadChannels(){
 channelCount=1;channelList[0]={};strcpy(channelList[0].name,"Public");memcpy(channelList[0].secret,channels::publicSecret,16);channelList[0].id=meshmesh::Broadcast;
 Preferences p;if(!p.begin("meshmesh-mc",true)){channelPolicy::load();return;}
 size_t n=p.getBytesLength("channels");uint8_t bytes[sizeof(ChannelHead)+sizeof(SavedChannel)*(channels::Max-1)];
 if(n>=sizeof(ChannelHead)&&n<=sizeof(bytes)&&p.getBytes("channels",bytes,n)==n){
  ChannelHead head;memcpy(&head,bytes,sizeof(head));uint8_t digest[8];size_t body=n-sizeof(head);mesh::Utils::sha256(digest,8,bytes+sizeof(head),body);
  if(head.version==2&&head.count<channels::Max&&body==head.count*sizeof(SavedChannel)&&!memcmp(digest,head.hash,8))for(unsigned i=0;i<head.count;i++){
   SavedChannel saved;memcpy(&saved,bytes+sizeof(head)+i*sizeof(saved),sizeof(saved));saved.name[channels::NameBytes]=0;
   if(!channels::validName(saved.name)||channels::isPublic(saved.secret)||channel(channels::idOf(saved.secret)))continue;
   auto& c=channelList[channelCount++];c={};strcpy(c.name,saved.name);memcpy(c.secret,saved.secret,16);c.id=channels::idOf(c.secret);
  }
  memset(bytes,0,sizeof(bytes));
 }
 SavedRegion r[channels::Max];n=p.getBytesLength("ch_regions");
 if(n&&n<=sizeof(r)&&n%sizeof(SavedRegion)==0&&p.getBytes("ch_regions",r,n)==n)for(size_t i=0;i<n/sizeof(SavedRegion);i++){int k=channelIndex(r[i].id);if(k>=0)storedRegion(channelList[k].region,r[i].region);}
 p.end();channelPolicy::load();
}
bool MeshRadio::saveChannels(){
 uint8_t bytes[sizeof(ChannelHead)+sizeof(SavedChannel)*(channels::Max-1)]={};ChannelHead head;head.count=channelCount-1;
 for(unsigned i=1;i<channelCount;i++){SavedChannel saved={};strlcpy(saved.name,channelList[i].name,sizeof(saved.name));memcpy(saved.secret,channelList[i].secret,16);memcpy(bytes+sizeof(head)+(i-1)*sizeof(saved),&saved,sizeof(saved));}
 size_t body=head.count*sizeof(SavedChannel);mesh::Utils::sha256(head.hash,8,bytes+sizeof(head),body);memcpy(bytes,&head,sizeof(head));
 SavedRegion r[channels::Max]={};unsigned regionCount=0;
 for(unsigned i=0;i<channelCount;i++)if(channelList[i].region[0]){r[regionCount].id=channelList[i].id;strlcpy(r[regionCount].region,channelList[i].region,RegionBytes);regionCount++;}
 Preferences p;bool saved=p.begin("meshmesh-mc",false)&&p.putBytes("channels",bytes,sizeof(head)+body)==sizeof(head)+body;
 if(saved)saved=regionCount?p.putBytes("ch_regions",r,regionCount*sizeof(SavedRegion))==regionCount*sizeof(SavedRegion):(!p.isKey("ch_regions")||p.remove("ch_regions"));
 p.end();memset(bytes,0,sizeof(bytes));return saved;
}
bool MeshRadio::setChannelRegion(uint64_t id,const String& raw){
 int i=channelIndex(id);if(i<0)return false;String r=raw;r.trim();
 if(r.length()&&r!=regions::Unscoped){r=regions::normalize(r);if(!r.length())return false;}
 char old[RegionBytes];strcpy(old,channelList[i].region);strlcpy(channelList[i].region,r.c_str(),RegionBytes);
 if(!saveChannels()){strcpy(channelList[i].region,old);return false;}
 event="Channel region: "+String(channelList[i].name)+" "+(r.length()?r:String("default"));dirty=true;return true;
}
bool MeshRadio::scopeKey(int channel,uint8_t key[16]) const{
 int app=appLink::scope(key);if(app)return app==2; // the companion app's choice while it is linked
 const char* r=channel>=0&&channel<int(channelCount)?channelList[channel].region:"";
 if(!strcmp(r,regions::Unscoped))return false;
 if(r[0]){regions::keyOf(r,key);return true;}
 if(!config.region[0])return false;memcpy(key,config.regionKey,16);return true;
}
bool MeshRadio::sending(uint64_t id) const{for(auto& wait:pending)if(wait.active&&wait.message.destination==id)return true;return false;}
const channels::Channel* MeshRadio::channel(uint64_t id) const{int i=channelIndex(id);return i<0?nullptr:&channelList[i];}
int MeshRadio::channelIndex(uint64_t id) const{for(unsigned i=0;i<channelCount;i++)if(channelList[i].id==id)return i;return -1;}
MeshRadio::ChannelResult MeshRadio::addChannel(const String& name,const uint8_t secret[16],uint64_t* id){
 uint64_t key=channels::idOf(secret);if(id)*id=key;
 if(channel(key))return ChannelExists;
 if(!core)return ChannelUnavailable;
 if(!channels::validName(name))return ChannelBadName;
 if(channelCount>=channels::Max)return ChannelFull;
 auto& c=channelList[channelCount++];c={};strlcpy(c.name,name.c_str(),sizeof(c.name));memcpy(c.secret,secret,16);c.id=key;
 if(!saveChannels()){channelCount--;channelList[channelCount]={};return ChannelStorage;}
 core->syncChannels();
 // Its packets now open: it is no longer an unknown channel heard on air.
 uint8_t hash=channels::hashOf(secret);for(unsigned i=0;i<heardCount;)if(heard[i].hash==hash){memmove(heard+i,heard+i+1,sizeof(HeardChannel)*(heardCount-i-1));heardCount--;}else i++;
 event="Channel added: "+name;dirty=true;return ChannelAdded;
}
MeshRadio::ChannelResult MeshRadio::joinHashtag(const String& raw,uint64_t* id){
 String tag=channels::hashtag(raw);if(!tag.length())return ChannelBadName;uint8_t key[16];channels::hashtagSecret(tag,key);return addChannel(tag,key,id);
}
MeshRadio::ChannelResult MeshRadio::joinLink(const String& text,uint64_t* id){
 String name,region;uint8_t key[16];if(!channels::parseLink(text,name,key,&region))return ChannelBadLink;
 // Public keeps its name; any other name is the sender's choice. A newly joined channel takes the link's region.
 uint64_t added;ChannelResult r=addChannel(channels::isPublic(key)?String("Public"):name,key,&added);if(id)*id=added;
 if(r==ChannelAdded&&regions::normalize(region).length())setChannelRegion(added,region);
 return r;
}
MeshRadio::ChannelResult MeshRadio::createChannel(const String& name,uint64_t* id){
 if(!channels::validName(name))return ChannelBadName;uint8_t key[16];
 do esp_fill_random(key,16);while(channels::isPublic(key));
 ChannelResult r=addChannel(name,key,id);memset(key,0,16);return r;
}
bool MeshRadio::removeChannel(uint64_t id){
 int i=channelIndex(id);if(i<=0||!core||sending(id))return false;
 channels::Channel old=channelList[i];memmove(channelList+i,channelList+i+1,sizeof(channels::Channel)*(channelCount-i-1));channelCount--;channelList[channelCount]={};
 if(!saveChannels()){memmove(channelList+i+1,channelList+i,sizeof(channels::Channel)*(channelCount-i));channelList[i]=old;channelCount++;return false;}
 core->syncChannels();event="Channel removed: "+String(old.name);dirty=true;return true;
}
bool MeshRadio::sendInvite(uint64_t contact,uint64_t id){
 const channels::Channel* c=channel(id);if(!c||channels::isChannel(contact))return false;
 String link=channels::link(*c);if(link.length()>messageLimit(contact))link=channels::link(*c,true);
 if(link.length()>messageLimit(contact)){event="Channel name too long for an invitation";dirty=true;return false;}
 return sendMessage(link,contact);
}
// Group packets nobody here can open: counted per hash byte (once per packet, not per relay), the last six
// kept for hashtags typed later, and tried against the common hashtags.
void MeshRadio::noteChannel(const uint8_t* payload,size_t length,uint32_t packetHash){
 for(uint32_t seen:seenGroup)if(seen==packetHash)return;seenGroup[nextSeenGroup]=packetHash;nextSeenGroup=(nextSeenGroup+1)%16;
 uint8_t hash=payload[0];HeardChannel* h=nullptr;for(unsigned i=0;i<heardCount;i++)if(heard[i].hash==hash)h=&heard[i];
 if(!h){if(heardCount<8)h=&heard[heardCount++];else{h=&heard[0];for(unsigned i=1;i<heardCount;i++)if(heard[i].at<h->at)h=&heard[i];}*h={};h->hash=hash;}
 if(h->packets<65535)h->packets++;h->at=millis();
 auto& s=samples[nextSample];nextSample=(nextSample+1)%6;heardSamples=min(heardSamples+1,6u);s.length=min(length,sizeof(s.data));memcpy(s.data,payload,s.length);
 if(!h->name[0])for(unsigned i=0;i<channels::commonTagCount;i++){
  static uint8_t tagHash[64];static bool hashed=false;
  if(!hashed){for(unsigned k=0;k<channels::commonTagCount&&k<64;k++){uint8_t key[16];channels::hashtagSecret(channels::commonTags[k],key);tagHash[k]=channels::hashOf(key);}hashed=true;}
  if(i>=64||tagHash[i]!=hash)continue;uint8_t key[16];channels::hashtagSecret(channels::commonTags[i],key);
  if(opens(key,payload,length)){strlcpy(h->name,channels::commonTags[i],sizeof(h->name));break;}
 }
 dirty=true;
}
int MeshRadio::probeHashtag(const String& raw){
 String tag=channels::hashtag(raw);if(!tag.length())return -1;uint8_t key[16];channels::hashtagSecret(tag,key);uint8_t hash=channels::hashOf(key);int opened=0;
 for(unsigned i=0;i<heardSamples;i++)if(samples[i].length&&samples[i].data[0]==hash&&opens(key,samples[i].data,samples[i].length))opened++;
 if(opened)for(unsigned i=0;i<heardCount;i++)if(heard[i].hash==hash)strlcpy(heard[i].name,tag.c_str(),sizeof(heard[i].name));
 return opened;
}
static_assert(MAX_GROUP_CHANNELS>=channels::Max,"MAX_GROUP_CHANNELS in platformio.ini holds channels::Max");

#include "Companion.inc"
#include "Remote.inc"
#include "RegionSearch.inc"
#include "NetFind.inc"
