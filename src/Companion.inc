// MeshCore companion protocol (include/Companion.h), included at the end of MeshRadio.cpp: the frames of
// examples/companion_radio/MyMesh.cpp, MeshCore companion-v1.17.1 (MIT), over this node's contacts, channels
// and history, with logins to repeaters and rooms, their CLI, status, telemetry, room posts, path trace and path
// discovery, region scopes (the session's, the default) and zero-hop control data (node discovery). Not here: raw
// data, signing and the private key; those commands answer "unsupported".
#include "App.h"
#include "Version.h"
#if defined(MM_BOARD_M9)
#include "CompanionQueue.h"
#include "HistoryStorage.h"
#include "M9ArchiveLink.h"
#include "M9CatalogPage.h"
#include <esp_heap_caps.h>
#include <new>
#endif
namespace {
enum:uint8_t {CmdAppStart=1,CmdSendText,CmdSendChannelText,CmdGetContacts,CmdGetTime,CmdSetTime,CmdSendAdvert,CmdSetName,CmdAddContact,
 CmdSyncNext,CmdSetRadio,CmdSetPower,CmdResetPath,CmdSetPosition,CmdRemoveContact,CmdShareContact,CmdExportContact,CmdImportContact,CmdReboot,
 CmdBattery,CmdSetTuning,CmdDeviceQuery,CmdExportKey,CmdImportKey,CmdSendRaw,CmdLogin,CmdStatusReq,CmdHasConnection,CmdLogout,CmdContactByKey,
 CmdGetChannel,CmdSetChannel,CmdSignStart,CmdSignData,CmdSignFinish,CmdTrace,CmdTelemetryReq=39,CmdCustomVars,CmdGetAdvertPath=42,CmdGetTuning=43,CmdBinaryReq=50,CmdPathDiscovery=52,CmdSetScope=54,CmdControlData,CmdStats,CmdAnonReq,CmdGetAutoAdd=59,CmdSetPathHashMode=61,
 CmdSetDefaultScope=63,CmdGetDefaultScope};
enum:uint8_t {RespOk,RespErr,RespContactsStart,RespContact,RespContactsEnd,RespSelfInfo,RespSent,RespContactMsgOld,RespChannelMsgOld,RespTime,
 RespNoMore,RespExport,RespBattery,RespDeviceInfo,RespDisabled=15,RespContactMsg,RespChannelMsg,RespChannelInfo,RespCustomVars=21,RespAdvertPath=22,
 RespTuning=23,RespStats,RespAutoAdd,RespDefaultScope=28};
enum:uint8_t {PushAdvert=0x80,PushSendConfirmed=0x82,PushMsgWaiting=0x83,PushLoginOk=0x85,PushLoginFail,PushStatus,PushLogRx=0x88,PushTrace=0x89,PushNewAdvert,PushTelemetry,PushBinary,PushDiscovery,PushControl};
enum:uint8_t {TextPlain=0,TextCli=1,TextSigned=2};
constexpr uint8_t RequestTelemetry=0x03; // REQ_TYPE_GET_TELEMETRY_DATA of the companion
// Path discovery asks for base telemetry via flood, regardless of the stored route.
static int sendPathDiscovery(MeshCoreBackend* backend,const ContactInfo& contact,uint32_t& tag,uint32_t& timeout){
  uint8_t request[9]={RequestTelemetry,uint8_t(~TELEM_PERM_BASE)};
  coreRandom.random(request+5,4);
  ContactInfo target=contact;
  target.out_path_len=OUT_PATH_UNKNOWN;
  return backend->sendRequest(target,request,sizeof(request),tag,timeout);
}
enum:uint8_t {ErrUnsupported=1,ErrNotFound,ErrTableFull,ErrBadState,ErrFileIo,ErrIllegalArg};
constexpr uint8_t ProtocolVersion=10; // the frames of version 10; later commands answer "unsupported"
#if defined(MM_BOARD_M9)
const char* const QueuePath="/meshmesh/app.queue";const char* const QueueTemp="/meshmesh/app.queue.tmp";
// The waiting messages in the internal storage: a new file replaces the old one only when it is complete.
struct QueueFile:companion::QueueStore {
 File file;size_t at=0;bool appending=false;
 size_t load(size_t offset,void* out,size_t size) override{
  if(!hardware.fsOk)return 0;
  if(!file){if(!LittleFS.exists(QueuePath))return 0;file=LittleFS.open(QueuePath,FILE_READ);at=0;if(!file)return 0;}
  if(offset>=file.size()||(offset!=at&&!file.seek(offset)))return 0;
  size_t n=file.read((uint8_t*)out,size);at=offset+n;return n;
 }
 void close(){if(file)file.close();file=File();}
 bool begin(bool append) override{
  if(!hardware.fsOk)return false;
  appending=append;if(!LittleFS.exists("/meshmesh"))LittleFS.mkdir("/meshmesh");
  file=LittleFS.open(append?QueuePath:QueueTemp,append?FILE_APPEND:FILE_WRITE);
  at=append&&file?file.size():0;return bool(file);
 }
 bool write(const void* data,size_t size) override{at+=size;return file.write((const uint8_t*)data,size)==size;}
 bool end(bool commit) override{
  close();
  // File::close() cannot report a buffered short write. Check the persisted
  // length before replacing the old queue or marking new frames as saved.
  if(commit){
   File check=LittleFS.open(appending?QueuePath:QueueTemp,FILE_READ);
   commit=check&&check.size()==at;if(check)check.close();
  }
  if(appending)return commit;
  if(!commit){LittleFS.remove(QueueTemp);return false;}
  return LittleFS.rename(QueueTemp,QueuePath);
 }
};
#endif
}
struct CompanionCore {
 struct Frame {uint8_t length=0;uint8_t data[companion::MaxFrame];};
 Frame out[6];unsigned outHead=0,outCount=0;  // replies and pushes for the linked app
#if defined(MM_BOARD_M9)
 // Received messages until the app takes them, kept over a restart (CompanionQueue.h). mc1: the linked app is
 // MeshCore One. It recognises a repeated message (sender, sender's time, text), so an unconfirmed frame is sent
 // to it again after a lost link, and it also gets what this node wrote to channels and rooms.
 companion::Queue* box=nullptr;bool boxTried=false,mc1=false,m9Direct=false;uint32_t storeAt=0;
 uint32_t appName=0,listedApps[4]={};unsigned nextListed=0;bool listAll=false; // contact list, see list()
#else
 Frame inbox[12];unsigned inHead=0,inCount=0; // received messages until the app takes them (also while away)
#endif
 companion::Link link=companion::LinkNone;uint8_t appVersion=0;
 bool listing=false;unsigned listNext=0;uint32_t listSince=0,listNewest=0;
 // The app's direct messages: its retries keep one history row; the ACK is announced as the app expects it.
 struct Sent {uint64_t to=0;uint32_t stamp=0,id=0,ack=0,at=0;} sent[8];unsigned nextSent=0;
 // The one request awaiting its answer, as in stock MeshCore: a login and a status by the server's key, the others by tag.
 uint32_t pendingLogin=0,pendingStatus=0,pendingTelemetry=0,pendingReq=0,pendingDiscovery=0;
 // The app's region for our floods while it is linked (CMD_SET_FLOOD_SCOPE_KEY): 0 - not set, 1 - none, 2 - scopeKey.
 uint8_t scope=0,scopeKey[16]={};
 // Inbound advert paths (stock companion advert_paths[]); the app resolves path info via CmdGetAdvertPath.
 struct AdvertPathEntry {bool valid=false;uint8_t pubkey_prefix[7];uint8_t path_len;uint32_t recv_timestamp;uint8_t path[MAX_PATH_SIZE];};
 static constexpr unsigned AdvertPathCount=16;
 AdvertPathEntry advertPaths[AdvertPathCount]={};
 void clearPending(){pendingLogin=pendingStatus=pendingTelemetry=pendingReq=pendingDiscovery=0;}
 void storeAdvertPath(const ContactInfo& c,uint8_t pathLen,const uint8_t* path){
  if(!path||!mesh::Packet::isValidPathLen(pathLen))return;
  AdvertPathEntry* slot=advertPaths;uint32_t oldest=0xFFFFFFFF;
  for(unsigned i=0;i<AdvertPathCount;i++){if(advertPaths[i].valid&&!memcmp(advertPaths[i].pubkey_prefix,c.id.pub_key,7)){slot=&advertPaths[i];break;}
   if(!advertPaths[i].valid){slot=&advertPaths[i];break;}
   if(advertPaths[i].recv_timestamp<oldest){oldest=advertPaths[i].recv_timestamp;slot=&advertPaths[i];}}
  slot->valid=true;memcpy(slot->pubkey_prefix,c.id.pub_key,7);
  slot->recv_timestamp=coreRtc.getCurrentTime();slot->path_len=mesh::Packet::copyPath(slot->path,path,pathLen);
 }
 void pushLogRx(float snr,float rssi,const uint8_t* raw,int len){
  if(!link||!raw||len<=0||size_t(len)>companion::MaxFrame-3||outCount>=5)return;
  start(PushLogRx);u8(uint8_t(int8_t(constrain(lroundf(snr*4),-128,127))));u8(uint8_t(int8_t(constrain(lroundf(rssi),-128,127))));put(raw,len);send();
 }
 uint8_t f[companion::MaxFrame];size_t n=0;
 MeshCoreBackend* core() const{return meshRadio.core;}
 void start(uint8_t code){f[0]=code;n=1;}
 void put(const void* data,size_t size){size=min(size,companion::MaxFrame-n);memcpy(f+n,data,size);n+=size;}
 void u8(uint8_t v){put(&v,1);}
 void u16(uint16_t v){put(&v,2);} // both chips are little-endian, as the protocol
 void u32(uint32_t v){put(&v,4);}
 void field(const char* text,size_t size){uint8_t zero[40]={};size_t k=min(strnlen(text,size-1),size-1);put(text,k);put(zero,size-k);}
 void send(){
#if defined(MM_BOARD_M9)
  // A full queue gives up its oldest push: a lost reply would leave the app waiting.
  if(outCount>=6)for(unsigned i=0;i<outCount;i++)if(out[(outHead+i)%6].data[0]>=0x80){
   for(;i+1<outCount;i++)out[(outHead+i)%6]=out[(outHead+i+1)%6];outCount--;break;}
#endif
  if(outCount>=6)return;auto& o=out[(outHead+outCount++)%6];o.length=n;memcpy(o.data,f,n);}
 void ok(){start(RespOk);send();}
 void err(uint8_t code){start(RespErr);u8(code);send();}
#if defined(MM_BOARD_M9)
 struct ExtendedReply {
  archive::ArchiveReply messages;
  nodebook::CatalogPage nodes;
  bool catalog=false;
  bool begin(const String& args){
   catalog=!strncmp(args.c_str(),"nodes ",6);
   return catalog?nodes.begin(args.c_str()):messages.begin(args);
  }
  bool okay()const{return catalog||messages.okay();}
  const uint8_t* peek(size_t& amount){return catalog?nodes.peek(amount):messages.peek(amount);}
  void advance(size_t amount){if(catalog)nodes.advance(amount);else messages.advance(amount);}
  bool finished()const{return catalog?nodes.finished():messages.finished();}
 };
 companion::ArchiveLink<ExtendedReply> historyLink;
 void clearLink(){historyLink.cancel();outHead=outCount=0;listing=false;scope=0;if(box)box->release();mc1=m9Direct=false;appName=0;}
 companion::Queue* queue(){
  if(!boxTried&&core()){boxTried=true;void* memory=heap_caps_malloc(sizeof(companion::Queue),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
   if(memory){box=new(memory) companion::Queue;QueueFile file;box->load(file,aliasOf(core()->self_id.pub_key));file.close();}}
  return box;
 }
 // Stored a little later: a message the linked app takes at once causes no write.
 void store(bool now=false){
  historyLink.tick(millis());
  if(!box||!box->dirty()){storeAt=0;return;}
  if(!storeAt){storeAt=millis()+2000;if(!storeAt)storeAt=1;}
  if(!now&&int32_t(millis()-storeAt)<0)return;
  QueueFile file;bool saved=box->flush(file);storeAt=saved?0:millis()+15000;
 }
 void tickle(){if(link){start(PushMsgWaiting);send();}}
 // Opt-in extension for the M9 build of MC1. Stock clients never see
 // this frame. Replay recent terminal sends on reconnect, with no writes
 // to flash and without taking any slots from the incoming queue.
 struct OfferedDM {uint32_t stamp;uint8_t status;};
 OfferedDM mirrored[64]={};
 bool directCopy(){
  if(!m9Direct)return false;
  for(unsigned i=0;i<meshRadio.historyCount;i++){
   const auto& m=meshRadio.history[i];
   if(!m.outgoing||m.source!=meshRadio.nodeId||m.protocol!=2||m.game||m.app||!m.sentStamp||
      channels::isChannel(m.destination)||(m.status!=ChatMessage::Delivered&&m.status!=ChatMessage::Failed))continue;
   OfferedDM* slot=nullptr;
   for(auto& old:mirrored)if(old.stamp==m.sentStamp){slot=&old;break;}
   if(slot&&slot->status==m.status)continue;
   const Peer* peer=meshRadio.findContact(m.destination);
   if(!peer||peer->type!=ADV_TYPE_CHAT||!m.text[0])continue;
   // Never evict a still-visible record (ACKs can arrive out of order).
   if(!slot)for(auto& old:mirrored){
    bool active=false;
    if(old.stamp)for(unsigned j=0;j<meshRadio.historyCount;j++){
     if(meshRadio.history[j].sentStamp==old.stamp){active=true;break;}
    }
    if(!active){slot=&old;break;}
   }
   if(!slot||strlen(m.text)>companion::MaxFrame-16)continue;
   start(0x7d);u8('M');u8('9');u8(m.status);put(peer->publicKey,8);u32(m.sentStamp);put(m.text,strlen(m.text));
   send();*slot={m.sentStamp,uint8_t(m.status)};return true;
  }
  return false;
 }
 // The next waiting message. The request itself confirms the previous one.
 void syncNext(){
  auto* q=queue();if(q)q->confirm();
  for(int i;q&&(i=q->first(mc1))>=0;){
   const auto& e=q->at(i);n=e.length;memcpy(f,e.data,n);
   if(e.flags&companion::Queue::Channel){ // the channel list may have changed while it waited
    int index=meshRadio.channelIndex(e.channel);if(index<0){q->remove(i);continue;}
    f[f[0]==RespChannelMsg?4:1]=uint8_t(index);
   }
   send();q->offer(i);if(!mc1)q->confirm();return;
  }
  if(directCopy())return;
  start(RespNoMore);send();
 }
 // What this node itself wrote and the mesh has: a channel message on air, a post the room confirmed. The frames
 // name their author truthfully: "name: text" in a channel, the node's key in a room. A direct message has no such
 // frame (a contact's frame always comes from the contact), so it is not sent. The older frame codes: no signal.
 void ownMessage(const ChatMessage& m,uint32_t stamp){
  auto* q=queue();if(!q||m.game||m.app)return; // an app has its own
  uint8_t flags=companion::Queue::Mirror;
  if(channels::isChannel(m.destination)){
   int index=meshRadio.channelIndex(m.destination);if(index<0)return;flags|=companion::Queue::Channel;
   start(RespChannelMsgOld);u8(index);u8(0);u8(TextPlain);u32(stamp);put(config.name,strlen(config.name));put(": ",2);
  }else{
   const Peer* room=meshRadio.findContact(m.destination);if(!room||room->type!=ADV_TYPE_ROOM)return;
   start(RespContactMsgOld);put(room->publicKey,6);u8(0);u8(TextSigned);u32(stamp);put(core()->self_id.pub_key,4);
  }
  put(m.text,strlen(m.text));q->push(f,n,flags,m.destination);if(mc1)tickle();
 }
 // Once per node key: received messages of the history an earlier firmware may not have delivered. Only those that
 // can be told exactly as they were received; room posts lack their author's key, own ones may be the app's.
 void backfill(){
  auto* q=queue();auto& r=meshRadio;if(!q||q->backfilled||q->size()+r.historyCount>companion::Queue::Max)return;
  for(unsigned i=0;i<r.historyCount;i++){
   const auto& m=r.history[i];if(m.outgoing||m.protocol!=2||m.game||!m.session||!m.text[0])continue;
   bool channel=channels::isChannel(m.destination);uint8_t path=m.route==ChatMessage::RouteFlood?(m.pathLen!=255?m.pathLen:m.hops!=255?m.hops:0):0xFF;
   int index=channel?r.channelIndex(m.destination):0;const Peer* from=channel?nullptr:r.findContact(m.source);
   if(channel?index<0||strlen(m.name)+1>=sizeof(m.name)||!strcmp(m.name,r.channelList[index].name)||!strcmp(m.name,"?"):!from||from->type!=ADV_TYPE_CHAT)continue;
   if(m.signal){start(channel?RespChannelMsg:RespContactMsg);u8(uint8_t(m.snr));u8(0);u8(0);}else start(channel?RespChannelMsgOld:RespContactMsgOld);
   if(channel)u8(index);else put(from->publicKey,6);
   u8(path);u8(TextPlain);u32(m.session);if(channel){put(m.name,strlen(m.name));put(": ",2);}put(m.text,strlen(m.text));
   q->push(f,n,companion::Queue::Mirror|(channel?companion::Queue::Channel:0),m.destination);
  }
  q->setBackfilled(true);
 }
 void appStart(const uint8_t* frame,size_t len){
  historyLink.cancel();
  if(box)box->release();
  // MeshCore One gives the first five letters of "MeshCore-Swift"; MeshCore Open and the libraries differ.
  m9Direct=len==13&&!memcmp(frame+8,"M9DM1",5);
  mc1=m9Direct||(len==13&&!memcmp(frame+8,"MeshC",5));
  if(m9Direct){memset(mirrored,0,sizeof mirrored);}
  appName=2166136261u;for(size_t i=8;i<len;i++){appName^=frame[i];appName*=16777619u;}
  if(mc1)backfill();
 }
#else
 void clearLink(){outHead=outCount=0;listing=false;scope=0;}
#endif
 void contactFrame(uint8_t code,const ContactInfo& c){
  start(code);put(c.id.pub_key,32);u8(c.type);u8(c.flags);u8(c.out_path_len);put(c.out_path,MAX_PATH_SIZE);field(c.name,32);
  u32(c.last_advert_timestamp);u32(c.gps_lat);u32(c.gps_lon);u32(c.lastmod);
 }
#if defined(MM_BOARD_M9)
 void keep(uint8_t flags=0,uint64_t channel=0){if(auto* q=queue()){q->push(f,n,flags,channel);tickle();}}
#else
 // A received message waits in the inbox; a full one drops its oldest channel message, else the oldest.
 void keep(){
  if(inCount==12){unsigned drop=0;for(unsigned i=0;i<inCount;i++){uint8_t c=inbox[(inHead+i)%12].data[0];if(c==RespChannelMsg||c==RespChannelMsgOld){drop=i;break;}}
   for(unsigned i=drop;i+1<inCount;i++)inbox[(inHead+i)%12]=inbox[(inHead+i+1)%12];inCount--;}
  auto& m=inbox[(inHead+inCount++)%12];m.length=n;memcpy(m.data,f,n);
  if(link){start(PushMsgWaiting);send();}
 }
#endif
 // type: plain, CLI reply of a repeater or room, or a room post (extra: 4 bytes of its author's key).
 void message(bool channel,const uint8_t* who,int index,const mesh::Packet* packet,uint32_t stamp,const char* text,uint8_t type=TextPlain,const uint8_t* extra=nullptr){
  if(appVersion>=3||!link){start(channel?RespChannelMsg:RespContactMsg);u8(uint8_t(int8_t(packet->getSNR()*4)));u8(0);u8(0);}else start(channel?RespChannelMsgOld:RespContactMsgOld);
  if(channel)u8(index);else put(who,6);
  u8(packet->isRouteFlood()?packet->path_len:0xFF);u8(type);u32(stamp);if(extra)put(extra,4);put(text,strlen(text));
#if defined(MM_BOARD_M9)
  // CLI replies answer a request of this session and may hold passwords: not stored.
  keep(channel?companion::Queue::Channel:type==TextCli?companion::Queue::Volatile:0,channel?meshRadio.channelList[index].id:0);
#else
  keep();
#endif
 }
 // The answer of a server to a login or a request (onContactResponse of the stock companion).
 void response(const ContactInfo& c,const uint8_t* data,uint8_t len){
  if(len<4)return;uint32_t tag;memcpy(&tag,data,4);
  if(pendingLogin&&!memcmp(&pendingLogin,c.id.pub_key,4)){pendingLogin=0;
   if(len>=6&&!memcmp(data+4,"OK",2)){start(PushLoginOk);u8(0);put(c.id.pub_key,6);} // older servers
   else if(len>=13&&data[4]==RESP_SERVER_LOGIN_OK){uint16_t keepAlive=uint16_t(data[5])*16;if(keepAlive)core()->startConnection(c,keepAlive);
    start(PushLoginOk);u8(data[6]);put(c.id.pub_key,6);u32(tag);u8(data[7]);u8(data[12]);} // admin, server time, ACL permissions, firmware level
   else{start(PushLoginFail);u8(0);put(c.id.pub_key,6);}
   if(link)send();return;}
  if(len<=4)return;
  if(pendingStatus&&!memcmp(&pendingStatus,c.id.pub_key,4)){pendingStatus=0;start(PushStatus);u8(0);put(c.id.pub_key,6);}
  else if(pendingTelemetry&&tag==pendingTelemetry){pendingTelemetry=0;start(PushTelemetry);u8(0);put(c.id.pub_key,6);}
  else if(pendingReq&&tag==pendingReq){pendingReq=0;start(PushBinary);u8(0);u32(tag);}
  else return;
  put(data+4,len-4);if(link)send();
 }
 void sentReply(int result,uint32_t tag,uint32_t timeout){if(result==MSG_SEND_FAILED){err(ErrTableFull);return;}start(RespSent);u8(result==MSG_SEND_SENT_FLOOD);u32(tag);u32(timeout);send();}
 // Requests to a server (repeater, room, sensor) found by its whole key.
 void request(uint8_t cmd,const uint8_t* frame,size_t len){
  auto* d=core();const uint8_t* key=frame+(cmd==CmdTelemetryReq?4:1);ContactInfo* c=d->lookupContactByPubKey(key,32);
  ContactInfo anon;
  if(!c&&cmd==CmdAnonReq){anon={};memcpy(anon.id.pub_key,key,32);anon.out_path_len=0;anon.type=ADV_TYPE_NONE;anon.lastmod=coreRtc.getCurrentTime();if(d->addContact(anon))c=&anon;else{err(ErrTableFull);return;}}
  if(!c){err(ErrNotFound);return;}
  if(!meshRadio.ready){err(ErrBadState);return;}
  uint32_t tag=0,timeout=0;int result;
  if(cmd==CmdLogin){char password[companion::MaxFrame]={};memcpy(password,frame+33,min(len-33,sizeof(password)-1));
   result=d->sendLogin(*c,password,timeout);if(result!=MSG_SEND_FAILED){clearPending();memcpy(&pendingLogin,c->id.pub_key,4);tag=pendingLogin;}}
  else if(cmd==CmdStatusReq){result=d->sendRequest(*c,REQ_TYPE_GET_STATUS,tag,timeout);if(result!=MSG_SEND_FAILED){clearPending();memcpy(&pendingStatus,c->id.pub_key,4);}}
  else if(cmd==CmdTelemetryReq){result=d->sendRequest(*c,RequestTelemetry,tag,timeout);if(result!=MSG_SEND_FAILED){clearPending();pendingTelemetry=tag;}}
  else if(cmd==CmdAnonReq){result=d->sendAnonReq(*c,frame+33,len-33,tag,timeout);if(result!=MSG_SEND_FAILED){clearPending();pendingReq=tag;}}
  else{result=d->sendRequest(*c,frame+33,len-33,tag,timeout);if(result!=MSG_SEND_FAILED){clearPending();pendingReq=tag;}}
  sentReply(result,tag,timeout);
 }
 // Path trace: the app gives the hashes of the repeaters to pass; each adds the SNR it heard, the last
 // node sends it back the same way (Mesh::onTraceRecv).
 void trace(const uint8_t* frame,size_t len){
  uint8_t pathLen=len-10,flags=frame[9],size=flags&3;
  if((pathLen>>size)>MAX_PATH_SIZE||pathLen%(1<<size)){err(ErrIllegalArg);return;}
  if(!meshRadio.ready){err(ErrBadState);return;}
  uint32_t tag,auth;memcpy(&tag,frame+1,4);memcpy(&auth,frame+5,4);auto* d=core();mesh::Packet* p=d->createTrace(tag,auth,flags);
  if(!p){err(ErrTableFull);return;}
  d->sendDirect(p,frame+10,pathLen);uint32_t air=coreRadio.getEstAirtimeFor(p->payload_len+p->path_len+2);
  start(RespSent);u8(0);u32(tag);u32(d->calcDirectTimeoutMillisFor(air,pathLen>>size));send();
 }
 void traced(const mesh::Packet* packet,uint32_t tag,uint32_t auth,uint8_t flags,const uint8_t* snrs,const uint8_t* hashes,uint8_t pathLen){
  uint8_t size=flags&3;if(!link||12+pathLen+(pathLen>>size)+1>companion::MaxFrame)return;
  start(PushTrace);u8(0);u8(pathLen);u8(flags);u32(tag);u32(auth);put(hashes,pathLen);put(snrs,pathLen>>size);u8(uint8_t(int8_t(packet->getSNR()*4)));send();
 }
 // Path discovery: a flooded telemetry request; the reply brings both paths (onContactPathRecv), which are not stored.
 void discover(const uint8_t* frame){
  auto* d=core();ContactInfo* c=d->lookupContactByPubKey(frame+2,32);if(!c){err(ErrNotFound);return;}
  if(!meshRadio.ready){err(ErrBadState);return;}
  uint32_t tag=0,timeout=0;int result=sendPathDiscovery(d,*c,tag,timeout);
  if(result!=MSG_SEND_FAILED){clearPending();pendingDiscovery=tag;}
  sentReply(result,tag,timeout);
 }
 bool discovered(const ContactInfo& c,const uint8_t* inPath,uint8_t inLen,const uint8_t* outPath,uint8_t outLen,uint8_t extraType,const uint8_t* extra,uint8_t extraLen){
  if(extraType!=PAYLOAD_TYPE_RESPONSE||extraLen<=4||!pendingDiscovery||memcmp(extra,&pendingDiscovery,4))return false;
  pendingDiscovery=0;if(!mesh::Packet::isValidPathLen(inLen)||!mesh::Packet::isValidPathLen(outLen))return true;
  start(PushDiscovery);u8(0);put(c.id.pub_key,6);u8(outLen);n+=mesh::Packet::writePath(f+n,outPath,outLen);u8(inLen);n+=mesh::Packet::writePath(f+n,inPath,inLen);if(link)send();
  return true;
 }
 // The node's own telemetry (a request without a key): the battery, as CayenneLPP.
 void selfTelemetry(){
  CayenneLPP lpp(16);lpp.addVoltage(TELEM_CHANNEL_SELF,hardware.batteryMv/1000.0f);
  start(PushTelemetry);u8(0);put(core()->self_id.pub_key,6);put(lpp.getBuffer(),lpp.getSize());send();
 }
 uint32_t confirm(uint32_t ack,uint64_t& to){
  if(!ack)return 0;
  for(auto& s:sent)if(s.ack==ack){s.ack=0;to=s.to;if(link){start(PushSendConfirmed);u32(ack);u32(millis()-s.at);send();}return s.id;}
  return 0;
 }
 static uint8_t channelError(MeshRadio::ChannelResult r){return r==MeshRadio::ChannelFull?ErrTableFull:r==MeshRadio::ChannelStorage?ErrFileIo:r==MeshRadio::ChannelUnavailable?ErrBadState:ErrIllegalArg;}
 String apply(JsonDocument& d){return applySettings(d.as<JsonObjectConst>());}
 void settingsReply(const String& r){if(r.startsWith("OK"))ok();else err(r.indexOf("busy")>=0?ErrBadState:ErrIllegalArg);}
 // A direct message of the app: one attempt with its timestamp and attempt byte; the app retries itself.
 void sendText(const uint8_t* frame,size_t len){
  uint8_t type=frame[1],attempt=frame[2];uint32_t stamp;memcpy(&stamp,frame+3,4);
  ContactInfo* c=core()->lookupContactByPubKey(frame+7,6);
#if MM_NODEBOOK
  if(type==TextPlain){
   const nodebook::Node* match=nullptr;
   for(unsigned i=0;i<nodebook::slots();i++){
    auto* n=nodebook::at(i);if(!n||memcmp(n->key,frame+7,6))continue;
    if(match||(c&&memcmp(c->id.pub_key,n->key,32))){err(ErrIllegalArg);return;}
    match=n;
   }
   if(!c&&match)c=core()->messageContact(match->id());
  }
#endif
  if(!c){err(ErrNotFound);return;}
  if(type!=TextPlain&&type!=TextCli){err(ErrUnsupported);return;}
  const char* text=(const char*)frame+13;size_t size=len-13;
  if(!size||size>MAX_TEXT_LEN||memchr(text,0,size)||!meshmesh::validUtf8((const uint8_t*)text,size)){err(ErrIllegalArg);return;}
  auto& r=meshRadio;uint64_t to=aliasOf(c->id.pub_key);Peer* p=r.contact(to);
  if(!r.ready||!config.bootCounter||(!p&&type!=TextPlain)){err(ErrBadState);return;}
  // A CLI command to a repeater or room: one packet with this node's time (the server's replay check), no ACK.
  if(type==TextCli){char line[MAX_TEXT_LEN+1];memcpy(line,text,size);line[size]=0;uint32_t timeout;
   sentReply(core()->sendCommandData(*c,coreRtc.getCurrentTimeUnique(),attempt,line,timeout),0,timeout);return;}
  MeshRadio::Pending* slot=nullptr;for(auto& w:r.pending)if(!w.active){slot=&w;break;}if(!slot){err(ErrTableFull);return;}
  Sent* again=nullptr;for(auto& s:sent)if(s.id&&s.to==to&&s.stamp==stamp){again=&s;break;}
  auto& w=*slot;w={};w.active=true;w.app=true;w.appAttempt=attempt;w.wireTimestamp=stamp;w.scoped=r.scopeKey(-1,w.scopeKey);
  auto& m=w.message;m.source=r.nodeId;m.destination=to;m.session=config.bootCounter;m.id=again?again->id:++r.sequence;m.timestamp=time(nullptr);m.outgoing=true;
  m.status=ChatMessage::Queued;strcpy(m.name,config.name);memcpy(m.text,text,size);m.text[size]=0;
#if defined(MM_BOARD_M9)
  m.sentStamp=w.wireTimestamp;m.app=true;
#endif
  if(again)r.status(m.id,ChatMessage::Queued);else r.addMessage(m);
  uint8_t bytes[5+MAX_TEXT_LEN];meshmesh::put32(bytes,stamp);bytes[4]=attempt&3;memcpy(bytes+5,text,size);
  uint32_t ack;mesh::Utils::sha256((uint8_t*)&ack,4,bytes,5+size,core()->self_id.pub_key,32);w.ack[0]=ack;
  bool flood=(attempt&3)||c->out_path_len==OUT_PATH_UNKNOWN||!core()->pathTrusted(*c);
  uint32_t air=coreRadio.getEstAirtimeFor(2+(flood?0:(c->out_path_len&63))+3+(size+5+15)/16*16+2);
  uint32_t timeout=flood?core()->calcFloodTimeoutMillisFor(air):core()->calcDirectTimeoutMillisFor(air,c->out_path_len);
  Sent& s=again?*again:sent[nextSent];if(!again)nextSent=(nextSent+1)%8;s={to,stamp,m.id,ack,uint32_t(millis())};
  r.event="Queued: waiting for delivery";r.dirty=true;
  start(RespSent);u8(flood);u32(ack);u32(timeout);send();
 }
 void setChannel(const uint8_t* frame){
  auto& r=meshRadio;uint8_t index=frame[1];char name[33]={};memcpy(name,frame+2,32);const uint8_t* key=frame+34;
  static const uint8_t none[16]={};
  if(index>=channels::Max){err(ErrNotFound);return;}
  if(!name[0]||!memcmp(key,none,16)){ // an empty slot: the channel leaves
   if(!index){err(ErrIllegalArg);return;}if(index>=r.channelCount){ok();return;}
   if(r.removeChannel(r.channelList[index].id))ok();else err(ErrBadState);return;}
  if(index<r.channelCount&&!memcmp(r.channelList[index].secret,key,16)){ok();return;} // the same channel; its name stays
  if(r.channel(channels::idOf(key))){ok();return;}
  if(!index){err(ErrIllegalArg);return;} // Public stays the first
  if(index<r.channelCount&&!r.removeChannel(r.channelList[index].id)){err(ErrBadState);return;}
  auto result=r.addChannel(String(name),key);if(result==MeshRadio::ChannelAdded||result==MeshRadio::ChannelExists)ok();else err(channelError(result));
 }
 void updateContact(const uint8_t* frame,size_t len){
  ContactInfo c={};uint32_t lastmod=coreRtc.getCurrentTime();
  memcpy(c.id.pub_key,frame+1,32);c.type=frame[33];c.flags=frame[34];c.out_path_len=frame[35];memcpy(c.out_path,frame+36,MAX_PATH_SIZE);
  memcpy(c.name,frame+100,32);c.name[31]=0;memcpy(&c.last_advert_timestamp,frame+132,4);
  if(len>=144){memcpy(&c.gps_lat,frame+136,4);memcpy(&c.gps_lon,frame+140,4);if(len>=148)memcpy(&lastmod,frame+144,4);}
  if((!mesh::Packet::isValidPathLen(c.out_path_len)&&c.out_path_len!=OUT_PATH_UNKNOWN)||!meshmesh::validUtf8((const uint8_t*)c.name,strlen(c.name))){err(ErrIllegalArg);return;}
  ContactInfo* old=core()->lookupContactByPubKey(c.id.pub_key,32);
  if(old){old->type=c.type;old->flags=c.flags;old->out_path_len=c.out_path_len;memcpy(old->out_path,c.out_path,MAX_PATH_SIZE);memcpy(old->name,c.name,32);
   old->last_advert_timestamp=c.last_advert_timestamp;old->gps_lat=c.gps_lat;old->gps_lon=c.gps_lon;old->lastmod=lastmod;core()->updateContact(*old,false);}
  else{c.lastmod=lastmod;if(!core()->addContact(c)){err(ErrTableFull);return;}core()->updateContact(c,false);}
  core()->contactsDue=millis()+2000;ok();
 }
 void stats(uint8_t type){
  auto* d=core();start(RespStats);u8(type);
  if(type==0){u16(hardware.batteryMv);u32(millis()/1000);u16(0);u8(corePool.getOutboundTotal());}
  else if(type==1){u16(0);u8(int8_t(meshRadio.lastRssi));u8(int8_t(meshRadio.lastSnr*4));u32(d->getTotalAirTime()/1000);u32(d->getReceiveAirTime()/1000);}
  else if(type==2){u32(meshRadio.rxCount);u32(meshRadio.txCount);u32(d->getNumSentFlood());u32(d->getNumSentDirect());u32(d->getNumRecvFlood());u32(d->getNumRecvDirect());u32(meshRadio.rejected);}
  else{err(ErrIllegalArg);return;}
  send();
 }
 void selfInfo(){
  bool fix=config.gps&&hardware.gpsFix();int32_t lat=fix?int32_t(hardware.gps.location.lat()*1e6):0,lon=fix?int32_t(hardware.gps.location.lng()*1e6):0;
  start(RespSelfInfo);u8(ADV_TYPE_CHAT);u8(config.power);u8(MM_MAX_POWER);put(core()->self_id.pub_key,32);u32(lat);u32(lon);
  u8(0);u8(config.gps?1:0);u8(0);u8(0); // multi ACKs, position in adverts, telemetry, contacts added automatically
  u32(uint32_t(lroundf(config.frequency*1000)));u32(uint32_t(lroundf(config.bandwidth*1000)));u8(config.sf);u8(config.cr);put(config.name,strlen(config.name));send();
 }
 void deviceInfo(){
  start(RespDeviceInfo);u8(ProtocolVersion);u8(MAX_CONTACTS/2);u8(channels::Max);u32(blePin());field(__DATE__,12);field(MM_BOARD_NAME,40);
  field("MeshMesh " MESHMM_VERSION,20);u8(config.relay?1:0);u8(config.pathHash-1);send();
 }
 void handle(const uint8_t* frame,size_t len){
  uint8_t cmd=frame[0];auto& r=meshRadio;
  if(cmd==CmdDeviceQuery&&len>=2){appVersion=frame[1];deviceInfo();return;}
  if(!core()){err(ErrBadState);return;} // repeater and room roles: no chat contacts
  auto* d=core();
#if defined(MM_BOARD_M9)
  if(cmd==0x7c&&m9Direct){
   n=historyLink.fragment(frame,len,f,sizeof f,millis());
   if(n)send();else err(ErrIllegalArg);
   return;
  }
#endif
  switch(cmd){
   case CmdAppStart:if(len<8)break;listing=false;
#if defined(MM_BOARD_M9)
    appStart(frame,len);
#endif
    selfInfo();return;
   case CmdSendText:if(len<14)break;sendText(frame,len);return;
   case CmdSendChannelText:{if(len<8)break;if(frame[1]){err(ErrUnsupported);return;}if(frame[2]>=r.channelCount){err(ErrNotFound);return;}
    char raw[companion::MaxFrame+1]={};memcpy(raw,frame+7,len-7);String text(raw);if(r.sendMessage(text,r.channelList[frame[2]].id)){
#if defined(MM_BOARD_M9)
     // The app's own time goes on air, as from stock MeshCore: the app matches the repeats it hears by it.
     uint32_t stamp;memcpy(&stamp,frame+3,4);uint32_t id=r.sequence;bool timed=stamp>=1735689600U;
     for(auto& w:r.pending)if(w.active&&!w.started&&w.message.id==id){w.message.app=true;if(timed)w.wireTimestamp=w.message.sentStamp=stamp;}
     for(unsigned i=r.historyCount;i--;){auto& m=r.history[i];if(m.outgoing&&m.id==id&&m.session==config.bootCounter){m.app=true;if(timed)m.sentStamp=stamp;break;}}
#endif
     ok();}else err(r.ready?ErrIllegalArg:ErrBadState);return;}
   case CmdGetContacts:if(listing){err(ErrBadState);return;}listSince=0;if(len>=5)memcpy(&listSince,frame+1,4);
    start(RespContactsStart);u32(d->getNumContacts());send();listing=true;listNext=0;listNewest=0;
#if defined(MM_BOARD_M9)
    listAll=listSince!=0;for(uint32_t a:listedApps)if(a&&a==appName)listAll=false;
#endif
    return;
   case CmdGetTime:start(RespTime);u32(coreRtc.getCurrentTime());send();return;
   case CmdSetTime:{if(len<5)break;uint32_t t;memcpy(&t,frame+1,4);if(hardware.setUtc(t,"manual",true))ok();else err(ErrIllegalArg);return;}
   case CmdSendAdvert:if(!r.ready)err(ErrBadState);else if(d->advertise(false,!(len>=2&&frame[1]==1)))ok();else err(ErrTableFull);return;
   case CmdSetName:{if(len<2)break;char name[25];size_t k=min(len-1,size_t(32));char raw[33]={};memcpy(raw,frame+1,k);copyUtf8(name,raw,sizeof(name));
    StaticJsonDocument<96> j;j["name"]=name;settingsReply(apply(j));return;}
   case CmdAddContact:if(len<136)break;updateContact(frame,len);return;
#if defined(MM_BOARD_M9)
   case CmdSyncNext:syncNext();return;
#else
   case CmdSyncNext:if(inCount){auto& m=inbox[inHead];inHead=(inHead+1)%12;inCount--;n=m.length;memcpy(f,m.data,n);send();}else{start(RespNoMore);send();}return;
#endif
   case CmdSetRadio:{if(len<11)break;uint32_t freq,bw;memcpy(&freq,frame+1,4);memcpy(&bw,frame+5,4);StaticJsonDocument<192> j;
    j["frequency"]=freq/1000.0f;j["bandwidth"]=bw/1000.0f;j["sf"]=frame[9];j["cr"]=frame[10];if(len>11)j["relay"]=frame[11]!=0;settingsReply(apply(j));return;}
   case CmdSetPower:{if(len<2)break;StaticJsonDocument<64> j;j["power"]=int8_t(frame[1]);settingsReply(apply(j));return;}
   case CmdResetPath:if(len<33)break;if(r.resetPath(aliasOf(frame+1)))ok();else err(ErrNotFound);return;
   case CmdRemoveContact:if(len<33)break;
#if defined(MM_BOARD_M9)
    if(r.removeContact(aliasOf(frame+1),false))ok();else err(ErrNotFound);return; // the node stays in the catalogue and on the map
#else
    if(r.removeContact(aliasOf(frame+1)))ok();else err(ErrNotFound);return;
#endif
   case CmdShareContact:{if(len<33)break;ContactInfo* c=d->lookupContactByPubKey(frame+1,32);if(!c)err(ErrNotFound);else if(d->shareContactZeroHop(*c))ok();else err(ErrTableFull);return;}
   case CmdContactByKey:{if(len<33)break;ContactInfo* c=d->lookupContactByPubKey(frame+1,32);if(c){contactFrame(RespContact,*c);send();}else err(ErrNotFound);return;}
   case CmdExportContact:{uint8_t size=0;
    if(len<33){mesh::Packet* p=d->createSelfAdvert(config.name);if(p){p->header|=ROUTE_TYPE_FLOOD;start(RespExport);size=p->writeTo(f+1);d->releasePacket(p);}}
    else{ContactInfo* c=d->lookupContactByPubKey(frame+1,32);if(c){start(RespExport);size=d->exportContact(*c,f+1);}}
    if(size){n=1+size;send();}else err(ErrNotFound);return;}
   case CmdImportContact:if(len<=98)break;if(d->importContact(frame+1,len-1))ok();else err(ErrIllegalArg);return;
   case CmdReboot:if(len<7||memcmp(frame+1,"reboot",6))break;r.flush();executeCommand("restart");return;
   case CmdBattery:{uint32_t used=0,total=0;
#if !defined(MM_NRF52)
    if(hardware.fsOk){used=LittleFS.usedBytes()/1024;total=LittleFS.totalBytes()/1024;}
#endif
    start(RespBattery);u16(hardware.batteryMv);u32(used);u32(total);send();return;}
   case CmdGetTuning:start(RespTuning);u32(0);u32(uint32_t(d->getAirtimeBudgetFactor()*1000));send();return;
   case CmdExportKey:case CmdImportKey:start(RespDisabled);send();return;
   case CmdLogin:case CmdStatusReq:case CmdAnonReq:case CmdBinaryReq:if(len<33||((cmd==CmdAnonReq||cmd==CmdBinaryReq)&&len<34))break;request(cmd,frame,len);return;
   case CmdTelemetryReq:if(len==4){selfTelemetry();return;}if(len<36)break;request(cmd,frame,len);return;
   case CmdTrace:if(len<=10||len-10>=MAX_PACKET_PAYLOAD-5)break;trace(frame,len);return;
   case CmdPathDiscovery:if(len<34||frame[1])break;discover(frame);return;
   case CmdHasConnection:if(len<33)break;if(d->hasConnectionTo(frame+1))ok();else err(ErrNotFound);return;
   case CmdLogout:if(len<33)break;d->stopConnection(frame+1);ok();return;
   case CmdGetChannel:{if(len<2)break;uint8_t i=frame[1];if(i>=channels::Max){err(ErrNotFound);return;}
    start(RespChannelInfo);u8(i);if(i<r.channelCount){field(r.channelList[i].name,32);put(r.channelList[i].secret,16);}else{field("",32);uint8_t zero[16]={};put(zero,16);}send();return;}
   case CmdSetChannel:if(len<50)break;if(len>=66){err(ErrUnsupported);return;}setChannel(frame);return; // 256-bit keys: not in MeshCore either
   case CmdGetAdvertPath:{if(len<PUB_KEY_SIZE+2)break;const uint8_t* key=frame+2;AdvertPathEntry* found=nullptr;
    for(unsigned i=0;i<AdvertPathCount;i++){auto& e=advertPaths[i];if(e.valid&&!memcmp(e.pubkey_prefix,key,7)){found=&e;break;}}
    if(!found){err(ErrNotFound);return;}
    start(RespAdvertPath);u32(found->recv_timestamp);u8(found->path_len);
    n+=mesh::Packet::writePath(f+n,found->path,found->path_len);send();return;}
   case CmdCustomVars:start(RespCustomVars);send();return;
   case CmdStats:if(len<2)break;stats(frame[1]);return;
   case CmdSetPathHashMode:{if(len<3||frame[1])break;if(frame[2]>=3){err(ErrIllegalArg);return;}StaticJsonDocument<32> j;j["path_hash"]=frame[2]+1;settingsReply(apply(j));return;}
   case CmdGetAutoAdd:start(RespAutoAdd);u8(0x1F);u8(0);send();return; // every type, the oldest replaced when full
   case CmdSetScope:{if(len<2||frame[1]>1)break;static const uint8_t none[16]={};
    if(frame[1]==1)scope=1;else if(len>=18&&memcmp(frame+2,none,16)){memcpy(scopeKey,frame+2,16);scope=2;}else scope=0;ok();return;}
   case CmdControlData:{if(len<2||!(frame[1]&0x80))break;if(!r.ready){err(ErrBadState);return;}
    mesh::Packet* p=d->createControlData(frame+1,len-1);if(!p){err(ErrTableFull);return;}d->sendZeroHop(p);ok();return;}
   case CmdSetDefaultScope:{ // name (31 bytes) and key; shorter: none
    if(len>=1+31+16){char name[32]={};memcpy(name,frame+1,31);size_t k=strlen(name);if(!k||k>30||!meshmesh::validUtf8((const uint8_t*)name,k)){err(ErrIllegalArg);return;}
     strcpy(config.region,name);memcpy(config.regionKey,frame+32,16);}else{config.region[0]=0;memset(config.regionKey,0,16);}
    config.save();r.event="Settings saved";r.dirty=true;ok();return;}
   case CmdGetDefaultScope:start(RespDefaultScope);if(config.region[0]){field(config.region,31);put(config.regionKey,16);}send();return;
  }
  err(cmd==CmdSendText||cmd==CmdAddContact||cmd==CmdSetChannel||cmd==CmdGetChannel?ErrIllegalArg:ErrUnsupported);
 }
 // The contact list goes out one frame at a time, as the link takes them.
 void list(){
  auto* d=core();if(!d){listing=false;return;}
  while(listNext<unsigned(d->getNumContacts())){ContactInfo c;
   if(!d->getContactByIdx(listNext++,c))continue;
#if defined(MM_BOARD_M9)
   // A complete companion sync must include peers learned before clock sync.
   // Change times are not stored (a loaded contact has its last advert's), so the first partial list
   // of each app after a restart is complete: the app would miss what changed before it.
   if(listSince&&!listAll&&c.lastmod<=listSince)continue;
#else
   if(c.lastmod<=listSince)continue;
#endif
   if(c.lastmod>listNewest)listNewest=c.lastmod;contactFrame(RespContact,c);send();return;}
#if defined(MM_BOARD_M9)
  bool known=false;for(uint32_t a:listedApps)known|=a==appName;
  if(appName&&!known){listedApps[nextListed]=appName;nextListed=(nextListed+1)%4;}
  if(listAll&&listNewest&&listNewest<listSince)listNewest=listSince; // the app's mark does not go back
#endif
  start(RespContactsEnd);u32(listNewest);send();listing=false;
 }
};
// On the heap at first use: the classic ESP32 boards have no static DRAM to spare for its 3.5 KB.
static CompanionCore* appCore=nullptr;
static CompanionCore& app(){if(!appCore)appCore=new CompanionCore;return *appCore;}
namespace appLink {
void contactMessage(const ContactInfo& from,const mesh::Packet* packet,uint32_t stamp,const char* text){app().message(false,from.id.pub_key,0,packet,stamp,text);}
void channelMessage(int index,const mesh::Packet* packet,uint32_t stamp,const char* text){if(index>=0)app().message(true,nullptr,index,packet,stamp,text);}
void advert(const ContactInfo& c,bool added){
 auto& a=app();if(!a.link)return;
 if(added)a.contactFrame(PushNewAdvert,c);else{a.start(PushAdvert);a.put(c.id.pub_key,32);}a.send();
}
void cliMessage(const ContactInfo& from,const mesh::Packet* packet,uint32_t stamp,const char* text){app().message(false,from.id.pub_key,0,packet,stamp,text,TextCli);}
void roomPost(const ContactInfo& room,const mesh::Packet* packet,uint32_t stamp,const uint8_t* author,const char* text){app().message(false,room.id.pub_key,0,packet,stamp,text,TextSigned,author);}
void response(const ContactInfo& c,const uint8_t* data,uint8_t len){app().response(c,data,len);}
void traced(const mesh::Packet* packet,uint32_t tag,uint32_t auth,uint8_t flags,const uint8_t* snrs,const uint8_t* hashes,uint8_t pathLen){app().traced(packet,tag,auth,flags,snrs,hashes,pathLen);}
bool discovered(const ContactInfo& c,const uint8_t* inPath,uint8_t inLen,const uint8_t* outPath,uint8_t outLen,uint8_t extraType,const uint8_t* extra,uint8_t extraLen){return app().discovered(c,inPath,inLen,outPath,outLen,extraType,extra,extraLen);}
void keyEvent(uint8_t code,const uint8_t* key){auto& a=app();if(!a.link)return;a.start(code);a.put(key,32);a.send();}
uint32_t confirm(uint32_t ack,uint64_t& destination){return app().confirm(ack,destination);}
int scope(uint8_t key[16]){if(!appCore||!appCore->link)return 0;if(appCore->scope==2)memcpy(key,appCore->scopeKey,16);return appCore->scope;}
void control(const mesh::Packet* p){
 if(!appCore||!appCore->link||p->payload_len+4>companion::MaxFrame)return;auto& a=*appCore;
 a.start(PushControl);a.u8(uint8_t(int8_t(p->getSNR()*4)));a.u8(uint8_t(int8_t(meshRadio.lastRssi)));a.u8(p->path_len);a.put(p->payload,p->payload_len);a.send();
}
void storeAdvertPath(const ContactInfo& c,uint8_t pathLen,const uint8_t* path){app().storeAdvertPath(c,pathLen,path);}
void logRxRaw(float snr,float rssi,const uint8_t* raw,int len){app().pushLogRx(snr,rssi,raw,len);}
#if defined(MM_BOARD_M9)
void ownMessage(const ChatMessage& m,uint32_t stamp){app().ownMessage(m,stamp);}
void localDMReady(){if(appCore&&appCore->m9Direct)appCore->tickle();}
#endif
}
namespace companion {
void command(const uint8_t* frame,size_t length,Link from){
 if(!length||length>MaxFrame)return;
 auto& a=app();
 if(a.link!=from){a.clearLink();a.link=from;}
 a.handle(frame,length);
}
size_t next(uint8_t out[MaxFrame],Link to){
 auto& a=app();
#if defined(MM_BOARD_M9)
 a.store();
#endif
 if(a.link!=to||to==LinkNone)return 0;
 if(!a.outCount&&a.listing)a.list();
 if(!a.outCount)return 0;
 auto& o=a.out[a.outHead];a.outHead=(a.outHead+1)%6;a.outCount--;memcpy(out,o.data,o.length);return o.length;
}
void disconnected(Link link){auto& a=app();if(a.link==link){a.clearLink();a.link=LinkNone;}}
bool connected(){return app().link!=LinkNone;}
#if defined(MM_BOARD_M9)
bool pendingFrames(){return appCore&&appCore->link&&(appCore->outCount||appCore->listing);}
void flush(){if(appCore)appCore->store(true);}
#endif
}
