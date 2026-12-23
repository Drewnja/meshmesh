#pragma once
// The part of the firmware that src/Companion.inc touches, with synthetic contacts and messages.
#include <Arduino.h>
#include <ArduinoJson.h>
#include <LittleFS.h>
#include <CayenneLPP.h>
#include <math.h>
#include <string>
#include <vector>
#include "Companion.h"
#include "Channels.h"
#define MALLOC_CAP_SPIRAM 0
#define MALLOC_CAP_8BIT 0
inline void* heap_caps_malloc(size_t n,int){return malloc(n);}
constexpr int MAX_PATH_SIZE=64,PUB_KEY_SIZE=32,MAX_PACKET_PAYLOAD=184,MAX_TEXT_LEN=160,MAX_CONTACTS=100,MM_MAX_POWER=22;
constexpr uint8_t OUT_PATH_UNKNOWN=255,ADV_TYPE_NONE=0,ADV_TYPE_CHAT=1,ADV_TYPE_REPEATER=2,ADV_TYPE_ROOM=3;
constexpr uint8_t TELEM_PERM_BASE=1,TELEM_CHANNEL_SELF=1,RESP_SERVER_LOGIN_OK=0,PAYLOAD_TYPE_RESPONSE=1,REQ_TYPE_GET_STATUS=1,ROUTE_TYPE_FLOOD=1;
enum {MSG_SEND_FAILED,MSG_SEND_SENT_FLOOD,MSG_SEND_SENT_DIRECT};
namespace world {inline unsigned aired=0;}
namespace meshmesh {
constexpr uint64_t Broadcast=UINT64_MAX;
inline bool validUtf8(const uint8_t*,size_t){return true;}
inline void put32(uint8_t* p,uint32_t v){memcpy(p,&v,4);}
}
namespace channels {inline uint64_t idOf(const uint8_t* k){return 0xFF00000000000000ull|k[0];}} // main.cpp links no Channels.cpp
namespace mesh {
struct Identity {uint8_t pub_key[32]={};};
struct Packet {
 uint8_t header=0,path_len=0,path[64]={},payload[184]={},payload_len=0;float snr=5;bool flood=true;
 float getSNR() const{return snr;}bool isRouteFlood() const{return flood;}uint8_t writeTo(uint8_t*){return 0;}
 static bool isValidPathLen(uint8_t n){return (n>>6)<3&&((n>>6)+1)*(n&63)<=64;}
 static uint8_t copyPath(uint8_t* d,const uint8_t* s,uint8_t n){memcpy(d,s,((n>>6)+1)*(n&63));return n;}
 static size_t writePath(uint8_t* d,const uint8_t* s,uint8_t n){size_t k=((n>>6)+1)*(n&63);memcpy(d,s,k);return k;}
};
struct Utils {static void sha256(uint8_t* out,size_t n,const uint8_t* a,size_t,const uint8_t*,size_t){memset(out,a[5],n);}};
}
struct ContactInfo {mesh::Identity id;char name[32]={};uint8_t type=0,flags=0,out_path_len=255,out_path[64]={};uint32_t last_advert_timestamp=0,lastmod=0;int32_t gps_lat=0,gps_lon=0;};
struct Peer {uint64_t id=0;char name[25]={};uint8_t publicKey[32]={},type=0;};
struct ChatMessage {
 uint64_t source=0,destination=meshmesh::Broadcast;uint32_t session=0,id=0,timestamp=0,sentStamp=0;bool app=false;
 char name[25]={},text[161]={};bool outgoing=false;uint8_t protocol=2;bool game=false;
 enum Status:uint8_t {Received,Queued,Sent,Delivered,Failed} status=Received;
 enum Route:uint8_t {RouteNone,RouteDirect,RouteFlood} route=RouteNone;
 uint8_t hops=255,pathLen=255;bool signal=false;int8_t snr=0;
};
struct {uint32_t now=1800000000;uint32_t getCurrentTime(){return now;}uint32_t getCurrentTimeUnique(){return ++now;}} coreRtc;
struct {void random(uint8_t* p,size_t n){memset(p,7,n);}} coreRandom;
struct {uint32_t getEstAirtimeFor(int){return 100;}} coreRadio;
struct {unsigned getOutboundTotal(){return 0;}} corePool;
struct Settings {char name[25]="M9 Test",region[31]={};uint8_t regionKey[16]={};uint32_t bootCounter=3;bool gps=false,relay=false;float frequency=868,bandwidth=62;uint8_t sf=8,cr=6,power=14,pathHash=2;void save(){}} config;
struct {bool fsOk=true;uint16_t batteryMv=4000;struct {struct {double lat(){return 0;}double lng(){return 0;}} location;} gps;bool gpsFix(){return false;}bool setUtc(uint32_t t,const char*,bool){coreRtc.now=t;return true;}} hardware;
struct MeshCoreBackend {
 ContactInfo* messageContact(uint64_t);
 mesh::Identity self_id;std::vector<ContactInfo> table;uint32_t contactsDue=0;
 int getNumContacts() const{return table.size();}
 bool getContactByIdx(uint32_t i,ContactInfo& c){if(i>=table.size())return false;c=table[i];return true;}
 ContactInfo* lookupContactByPubKey(const uint8_t* k,int n){for(auto& c:table)if(!memcmp(c.id.pub_key,k,n))return &c;return nullptr;}
 bool addContact(const ContactInfo& c){table.push_back(c);return true;}void updateContact(const ContactInfo&,bool){}
 bool pathTrusted(const ContactInfo&){return true;}
 uint32_t calcFloodTimeoutMillisFor(uint32_t){return 1000;}uint32_t calcDirectTimeoutMillisFor(uint32_t,uint8_t){return 1000;}
 int sendRequest(const ContactInfo&,uint8_t,uint32_t&,uint32_t&){world::aired++;return 1;}
 int sendRequest(const ContactInfo&,const uint8_t*,size_t,uint32_t&,uint32_t&){world::aired++;return 1;}
 int sendAnonReq(const ContactInfo&,const uint8_t*,size_t,uint32_t&,uint32_t&){world::aired++;return 1;}
 int sendLogin(const ContactInfo&,const char*,uint32_t&){world::aired++;return 1;}
 int sendCommandData(const ContactInfo&,uint32_t,uint8_t,const char*,uint32_t&){world::aired++;return 1;}
 void startConnection(const ContactInfo&,uint16_t){}void stopConnection(const uint8_t*){}bool hasConnectionTo(const uint8_t*){return false;}
 mesh::Packet* createTrace(uint32_t,uint32_t,uint8_t){return nullptr;}mesh::Packet* createSelfAdvert(const char*){return nullptr;}mesh::Packet* createControlData(const uint8_t*,size_t){return nullptr;}
 void sendDirect(mesh::Packet*,const uint8_t*,uint8_t){world::aired++;}void sendZeroHop(mesh::Packet*){world::aired++;}void releasePacket(mesh::Packet*){}
 bool advertise(bool,bool){world::aired++;return true;}bool shareContactZeroHop(const ContactInfo&){return true;}
 uint8_t exportContact(const ContactInfo&,uint8_t*){return 0;}bool importContact(const uint8_t*,uint8_t){return true;}
 uint32_t getTotalAirTime(){return 0;}uint32_t getReceiveAirTime(){return 0;}uint32_t getNumSentFlood(){return 0;}uint32_t getNumSentDirect(){return 0;}uint32_t getNumRecvFlood(){return 0;}uint32_t getNumRecvDirect(){return 0;}
 float getAirtimeBudgetFactor(){return 1;}
};
struct MeshRadio {
 struct Pending {bool active=false,started=false;ChatMessage message;uint32_t due=0,ack[3]={},wireTimestamp=0;bool app=false;uint8_t appAttempt=0;bool scoped=false;uint8_t scopeKey[16]={};} pending[4];
 enum ChannelResult:uint8_t {ChannelAdded,ChannelExists,ChannelFull,ChannelBadName,ChannelBadKey,ChannelBadLink,ChannelUnavailable,ChannelStorage};
 bool ready=true,dirty=false;uint64_t nodeId=0;String event;float lastRssi=-80,lastSnr=5;uint32_t rxCount=0,txCount=0,rejected=0,sequence=0;
 MeshCoreBackend* core=nullptr;ChatMessage history[64];unsigned historyCount=0;
 channels::Channel channelList[channels::Max];unsigned channelCount=0;std::vector<Peer> peers;
 Peer* contact(uint64_t id){for(auto& p:peers)if(p.id==id)return &p;return nullptr;}
 const Peer* findContact(uint64_t id){return contact(id);}
 int channelIndex(uint64_t id) const{for(unsigned i=0;i<channelCount;i++)if(channelList[i].id==id)return i;return -1;}
 const channels::Channel* channel(uint64_t id) const{int i=channelIndex(id);return i<0?nullptr:&channelList[i];}
 bool removeChannel(uint64_t id){int i=channelIndex(id);if(i<0)return false;for(;i+1<int(channelCount);i++)channelList[i]=channelList[i+1];channelCount--;return true;}
 ChannelResult addChannel(const String&,const uint8_t*){return ChannelFull;}
 bool scopeKey(int,uint8_t*){return false;}bool resetPath(uint64_t){return true;}
 bool erased=true;bool removeContact(uint64_t,bool erase=true){erased=erase;return true;}
 void addMessage(const ChatMessage& m){history[historyCount++]=m;}
 void status(uint32_t id,ChatMessage::Status s){for(unsigned i=0;i<historyCount;i++)if(history[i].id==id&&history[i].outgoing)history[i].status=s;}
 void flush(){companion::flush();}
 bool sendMessage(const String& text,uint64_t to){ // MeshRadio::queue
  Pending* w=nullptr;for(auto& p:pending)if(!p.active){w=&p;break;}if(!w)return false;*w={};w->active=true;auto& m=w->message;
  m.source=nodeId;m.destination=to;m.session=config.bootCounter;m.id=++sequence;m.outgoing=true;m.status=ChatMessage::Queued;strcpy(m.name,config.name);strcpy(m.text,text.c_str());
  w->wireTimestamp=m.sentStamp=coreRtc.getCurrentTimeUnique();addMessage(m);return true;}
} meshRadio;
inline uint64_t aliasOf(const uint8_t* k){uint64_t n=0;for(int i=0;i<8;i++)n=n<<8|k[i];return n;}
inline void copyUtf8(char* d,const char* s,size_t n){strlcpy(d,s,n);}
inline String applySettings(JsonObjectConst){return "OK";}
inline String executeCommand(const String&){return "OK";}
inline uint32_t blePin(){return 123456;}

#include "NodeBook.h"
namespace nodebook {
inline std::vector<Node> catalogue;
inline unsigned slots(){return catalogue.size();}
inline Status status(){return {};}
inline const Node* at(unsigned i){return i<slots()?&catalogue[i]:nullptr;}
}

inline ContactInfo* MeshCoreBackend::messageContact(uint64_t id){
 static ContactInfo c;
 for(auto& n:nodebook::catalogue)if(n.id()==id){memcpy(c.id.pub_key,n.key,32);c.type=n.type;return &c;}
 return nullptr;
}
