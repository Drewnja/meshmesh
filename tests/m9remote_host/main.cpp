#include "Remote.h"
#include <ArduinoJson.h>
#include <helpers/StaticPoolPacketManager.h>
#include <cassert>
#include <vector>

static uint32_t now=0xfffff000;
uint32_t millis(){return now;}
static StaticPoolPacketManager corePool(12);
static constexpr int ADV_TYPE_REPEATER=2,ADV_TYPE_ROOM=3,OUT_PATH_UNKNOWN=255,MSG_SEND_FAILED=0;
static constexpr int REQ_TYPE_GET_STATUS=1,RESP_SERVER_LOGIN_OK=0,MAX_TEXT_LEN=160;
static constexpr uint64_t id=0xab;
struct Peer {uint8_t publicKey[32]={id,0xcd};char name[8]="test";} peer;
struct ContactInfo {
 struct {uint8_t pub_key[32]={::id,0xcd};} id;
 char name[8]="test";uint8_t type=2,out_path_len=0x42,out_path[64]={0xa1,0x33,0xa1,0x44};
} contact;
static uint64_t aliasOf(const uint8_t* key){return key[0];}
static void copyUtf8(char* dst,const char* src,size_t cap){strlcpy(dst,src,cap);}
#include <SHA256.h>
void mesh::Utils::sha256(uint8_t* result,size_t n,const uint8_t* data,int bytes){
 SHA256 h;h.update(data,bytes);h.finalize(result,n);
}
static bool readStored(const char*,const char*,void*,size_t){return false;}
static void writeStored(const char*,const char*,void*,size_t){}
namespace netfind {bool scanning=false;bool running(){return scanning;}}
struct {uint32_t bootCounter=1;} config;
struct {uint32_t getCurrentTimeUnique(){return ++stamp;}uint32_t stamp=10;} coreRtc;
struct {void random(uint8_t* dest,size_t n){auto v=coreRtc.getCurrentTimeUnique();memcpy(dest,&v,n);}} coreRandom;
struct {uint32_t getEstAirtimeFor(int){return 150;}} coreRadio;
static std::vector<uint8_t> loginPaths,statusPaths;
struct MeshCoreBackend {
 ContactInfo* lookupContactByPubKey(const uint8_t*,int){return &contact;}
 void startConnection(const ContactInfo&,uint16_t){}
 uint32_t calcDirectTimeoutMillisFor(uint32_t,uint8_t){return 2000;}
 int sendLogin(const ContactInfo& to,const char*,uint32_t&){
  loginPaths.push_back(to.out_path_len);corePool.queueOutbound(corePool.allocNew(),0,now);return 1;
 }
 int sendRequest(const ContactInfo& to,uint8_t,uint32_t& tag,uint32_t&){
  statusPaths.push_back(to.out_path_len);tag=coreRtc.getCurrentTimeUnique();
  corePool.queueOutbound(corePool.allocNew(),0,now);return 1;
 }
 int sendCommandData(const ContactInfo&,uint32_t,int,const char*,uint32_t& timeout){timeout=500;return 1;}
 mesh::Packet* createTrace(uint32_t tag,uint32_t,uint8_t flags){
  auto* p=corePool.allocNew();p->payload_len=9;memcpy(p->payload,&tag,4);p->payload[8]=flags;return p;
 }
 void sendDirect(mesh::Packet* p,const uint8_t* bytes,uint8_t n){
  memcpy(p->payload+9,bytes,n);p->payload_len+=n;corePool.queueOutbound(p,5,now);
 }
} backend;
static int sendPathDiscovery(MeshCoreBackend* b,const ContactInfo& c,uint32_t& tag,uint32_t& timeout){
 return b->sendRequest(c,3,tag,timeout);
}
struct {
 bool dirty=false,ready=true;String event;
 MeshCoreBackend* core=&backend;
 Peer* contact(uint64_t who){return who==id?&peer:nullptr;}
 String idText(uint64_t){return "test";}
} meshRadio;
#include "../../src/Remote.inc"

static void sent(){
 auto* packet=corePool.getNextOutbound(now);assert(packet);
 remote::txFinished(packet,true);corePool.free(packet);
}
static void expire(uint32_t at){now=at;remote::tick();}
int main(){
 using namespace remote;
 // Let the first packet spend five seconds waiting for the channel, across millis wrap.
 assert(traceTo(id));
 auto* packet=corePool.getOutboundByIdx(0);
 uint8_t path[]={0xa1,0x33,0xa1,0x44,0xab,0xcd,0xa1,0x44,0xa1,0x33};
 assert(packet->payload[8]==1&&packet->payload_len==9+sizeof path&&!memcmp(packet->payload+9,path,sizeof path));
 expire(now+5000);assert(corePool.getOutboundTotal()==1&&trace.tries==1);
 sent();auto first=trace.tags[0];uint32_t start=now;expire(trace.due);assert(trace.tries==2);
 mesh::Packet reply;reply.path_len=5;reply._snr=30;
 uint8_t snr[]={1,2,3,4,5};
 assert(!onTrace(&reply,first,0,snr,path,sizeof path));
 path[1]++;assert(!onTrace(&reply,first,1,snr,path,sizeof path));path[1]--;
 assert(onTrace(&reply,first,1,snr,path,sizeof path));
 assert(trace.state==Done&&trace.elapsed==now-start&&!corePool.getOutboundTotal());
 assert(json().indexOf("A133")>=0&&json().indexOf("A144")>=0);
 assert(traceTo(id));sent();
 assert(!onTrace(&reply,first,1,snr,path,sizeof path));
 expire(trace.due);sent();expire(trace.due);sent();expire(trace.due);
 assert(trace.state==Silent&&trace.tries==3&&!corePool.getOutboundTotal());
 contact.out_path_len=0x81;assert(!traceTo(id));
 contact.out_path_len=12;assert(!traceable(id));
 contact.out_path_len=0x40;assert(traceTo(id));assert(trace.hops==1&&trace.size==2);sent();
 expire(trace.due);sent();auto tag=trace.tags[1];now+=123;reply.path_len=1;
 assert(onTrace(&reply,tag,1,snr,contact.id.pub_key,2)&&trace.elapsed==123);
 // A manual trace keeps its four-byte IDs and can also recover from a lost first attempt.
 uint8_t manual[]={1,2,3,4};
 assert(traceRoute(manual,1,4));sent();expire(manualTrace.due);sent();
 assert(onTrace(&reply,manualTrace.tags[0],2,snr,manual,4)&&manualTrace.state==Done);
 // A delayed path answer can finish the current series, but not a subsequent one.
 assert(discoverPath(id));sent();uint8_t extra[12]={};
 memcpy(extra,&discovery.tags[0],4);expire(discovery.due);sent();
 auto pathReply=[&](){return onDiscovery(contact,path,0x41,path+2,0x42,PAYLOAD_TYPE_RESPONSE,extra,sizeof extra);};
 assert(pathReply()&&discovery.state==Done&&discovery.outbound.length==0x42);
 assert(discoverPath(id));sent();assert(pathReply()&&discovery.state==Waiting);
 expire(discovery.due);sent();expire(discovery.due);sent();expire(discovery.due);assert(discovery.state==Silent);
 // A received status cannot complete an outstanding login. The last login falls back to flood.
 assert(login(id,"",false));sent();auto& s=*find(id);
 uint8_t stats[64]={};assert(!onResponse(contact,stats,sizeof stats));assert(!status(id));
 expire(s.due);sent();expire(s.due);sent();
 assert((loginPaths==std::vector<uint8_t>{64,64,255})&&contact.out_path_len==64);
 uint8_t accepted[13]={};assert(onResponse(contact,accepted,sizeof accepted)&&s.login==Done);
 assert(!saved(id)&&keeps(contact.id.pub_key));
 assert(status(id));sent();memcpy(stats,&s.statusTags[0],4);stats[0]++;
 assert(!onResponse(contact,stats,sizeof stats));
 expire(s.due);sent();memcpy(stats,&s.statusTags[0],4);assert(onResponse(contact,stats,sizeof stats));
 assert(s.status==Done&&s.statusTries==2);
 assert(login(id,"",false));sent();expire(s.due);sent();expire(s.due);sent();expire(s.due);
 assert(s.probing);sent();assert(onTrace(&reply,trace.tags[0],1,snr,contact.id.pub_key,2));
 tick();assert(s.login==Silent&&trace.state==Done);
 assert(traceTo(id));expire(trace.due);assert(trace.state==Silent&&!corePool.getOutboundTotal());
 netfind::scanning=true;assert(!traceTo(id)&&!login(id,"")&&!discoverPath(id));
 puts("M9 remote: login, status, TRACE, discovery, delayed replies, queues and clock wrap passed");
}
