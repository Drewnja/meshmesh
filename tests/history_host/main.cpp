// Synthetic messages only. The card and internal storage are folders, with FatFs rules and failures (HostFiles.h).
#include "HistoryStorage.h"
#include "M9ArchiveLink.h"
#include "Hardware.h"
#include "M9Files.h"
#include <LittleFS.h>
#include <filesystem>
#include <fstream>
#include <functional>
#include <set>
#include <sstream>
#include <vector>
namespace fsys=std::filesystem;
static uint32_t now=100000;uint32_t millis(){return now;}
HardwareSerialShim Serial;EspShim ESP;SPIClass SPI;
Hardware hardware;Config config;MeshRadio meshRadio;
namespace mesh {struct Packet {static bool isValidPathLen(uint8_t n){return (n>>6)<3&&(n&63)*((n>>6)+1)<=64;}};}
#include "path.inc"
constexpr uint64_t Me=0x0000A1B2C3D4E5F6ull,Peer1=0x0000111122223333ull,Room=0x0000444455556666ull,Channel=0xFF00000012345678ull;
constexpr uint32_t T0=1790000000;
static uint32_t nextId=0,clockNow=T0;
bool MeshRadio::clockSet(){return true;}
const channels::Channel* MeshRadio::channel(uint64_t) const{return nullptr;}
String MeshRadio::idText(uint64_t id) const{if(id==meshmesh::Broadcast)return "ALL";char b[17];snprintf(b,sizeof b,"%04lX%08lX",(unsigned long)(id>>32),(unsigned long)(id&0xffffffffu));return b;}
// MeshRadio members with this test's own bodies: the entrance to the private history calls.
bool MeshRadio::sendMessage(const String& text,uint64_t to){
  ChatMessage m;m.source=Me;m.destination=to;m.session=config.bootCounter;m.id=++nextId;m.timestamp=clockNow++;m.sentStamp=m.timestamp;
  m.outgoing=true;m.status=ChatMessage::Queued;strcpy(m.name,"Me");strlcpy(m.text,text.c_str(),sizeof m.text);addMessage(m);return true;
}
void MeshRadio::status(uint32_t id,ChatMessage::Status value,bool){for(unsigned i=0;i<historyCount;i++){auto& m=history[i];if(m.outgoing&&m.id==id&&m.session==config.bootCounter){m.status=value;persist(m);}}}
void MeshRadio::tick(){compactHistoryTick();now+=5;}
static void incoming(MeshRadio& r,uint64_t from,uint64_t to,const String& text); // through diagnosticIngest
static ChatMessage given;bool MeshRadio::diagnosticIngest(const uint8_t*,size_t){addMessage(given);return true;}
bool MeshRadio::resetPath(uint64_t id){status(uint32_t(id),ChatMessage::Delivered);return true;}
void MeshRadio::cancelPending(){for(auto& p:pending)p={};}
static void incoming(MeshRadio& r,uint64_t from,uint64_t to,const String& text){
  ChatMessage m;m.source=from;m.destination=to;m.session=clockNow;m.timestamp=clockNow++;m.id=0x90000000u+ ++nextId;strcpy(m.name,"Собеседник");
  strlcpy(m.text,text.c_str(),sizeof m.text);m.route=ChatMessage::RouteFlood;m.hops=2;m.pathLen=0x42;memcpy(m.path,"\1\2\3\4",4);
  m.signal=true;m.snr=-25;m.rssi=-117;m.heard=2;m.echoes=1;m.echo[0]={{9,8,7},2,-12};given=m;r.diagnosticIngest(nullptr,0);
}
static unsigned checks=0;
#define MUST(x) do{checks++;if(!(x)){printf("FAIL %s:%d %s\n",__FILE__,__LINE__,#x);return 1;}}while(0)
using host::sd;using host::flash;
static std::string slurp(const std::string& p){std::ifstream f(p,std::ios::binary);std::stringstream s;s<<f.rdbuf();return s.str();}
static void spill(const std::string& p,const std::string& v){std::ofstream(p,std::ios::binary)<<v;}
static bool settle(unsigned ticks=200000){
  for(unsigned i=0;i<ticks;i++){meshRadio.tick();auto s=archive::stats();if(!s.importing&&!s.queued)return true;}return false;}
static void boot(bool card){
  config.bootCounter++;nextId=0;meshRadio.historyCount=0;meshRadio.cancelPending();hardware.sdOk=card;hardware.fsOk=true;now+=1000;
  meshRadio.restoreHistory();}
static void wipe(){
  archive::previewRoots("","");fsys::remove_all(sd);fsys::remove_all(flash);fsys::create_directories(sd);fsys::create_directories(flash+"/meshmesh");
  host::faults.clear();host::cardDead=false;archive::previewFlashFree=3*1024*1024;config.bootCounter=0;hardware.sdOk=true;hardware.fsOk=true;
  archive::previewRoots(sd.c_str(),flash.c_str());}
static uint32_t total(uint64_t chat){uint32_t n=0;archive::count(chat,n);return n;}
static std::vector<ChatMessage> all(uint64_t chat){
  std::vector<ChatMessage> v;ChatMessage rows[archive::ReadMax];bool ok[archive::ReadMax];unsigned got;
  for(uint32_t at=0;archive::read(chat,at,archive::ReadMax,rows,ok,got)&&got;at+=got)for(unsigned i=0;i<got;i++)if(ok[i])v.push_back(rows[i]);return v;}
static std::string file(uint64_t chat){char n[64];snprintf(n,sizeof n,"/meshmesh/history/%016llX.mha",(unsigned long long)chat);return sd+n;}
static bool distinct(uint64_t chat){std::set<std::string> s;auto v=all(chat);for(auto& m:v)s.insert(m.text);return s.size()==v.size();}
static std::string row(uint64_t from,uint64_t to,bool out,unsigned session,unsigned id,uint32_t at,const std::string& text,int status){
  char b[600];snprintf(b,sizeof b,"{\"protocol\":2,\"source\":\"%s\",\"destination\":\"%s\",\"session\":%u,\"id\":%u,\"time\":%u,\"name\":\"N\",\"text\":\"%s\",\"outgoing\":%s,\"status\":%d}\n",
    meshRadio.idText(from).c_str(),meshRadio.idText(to).c_str(),session,id,at,text.c_str(),out?"true":"false",status);return b;}
static std::string journal(){return sd+"/meshmesh/history.jsonl";}
static bool holds(uint64_t chat,const std::string& text){for(auto& m:all(chat))if(text==m.text)return true;return false;}
static unsigned missing(uint64_t chat,const std::string& text,unsigned n){std::set<std::string> s;for(auto& m:all(chat))s.insert(m.text);unsigned bad=0;for(unsigned i=0;i<n;i++)bad+=!s.count(text+std::to_string(i));return bad;}
static bool starts(const std::string& s,const std::string& with){return !s.compare(0,with.size(),with);}
static bool viewIdle(){for(int i=0;i<200&&archive::view.loading();i++)archive::view.tick();return !archive::view.loading();}
static bool contiguous(){auto& v=archive::view;for(unsigned i=1;i<v.size();i++)if(v.indexAt(i)!=v.indexAt(i-1)+1)return false;return true;}
static std::string reply(const char* args,bool& ok){
  archive::ArchiveReply r;std::string s;ok=r.begin(args);if(!ok)return r.error();
  while(!r.finished()){size_t n=0;auto b=r.peek(n);if(!b)break;n=std::min(n,size_t(7));s.append((const char*)b,n);r.advance(n);}ok=r.okay()&&r.finished();return s;}

static int everyday(){
  // Everything is kept, far beyond the RAM window; status changes stay in place.
  wipe();boot(true);
  for(unsigned i=0;i<700;i++){
    if(i%3==0)meshRadio.sendMessage("out "+String(i),Peer1);else if(i%3==1)incoming(meshRadio,Peer1,Me,"in "+String(i));else incoming(meshRadio,Room,Channel,"channel "+String(i));
    if(i%3==0){uint32_t id=nextId;meshRadio.tick();meshRadio.resetPath(id);}
    for(int k=0;k<3;k++)meshRadio.tick();
  }
  MUST(settle());MUST(meshRadio.historyCount==64);MUST(archive::ready());
  MUST(total(Peer1)==467&&total(Channel)==233);MUST(distinct(Peer1)&&distinct(Channel));
  {auto v=all(Peer1);for(unsigned i=0;i<v.size();i++){if(i)MUST(v[i].timestamp>v[i-1].timestamp);if(v[i].outgoing)MUST(v[i].status==ChatMessage::Delivered);}
   auto& m=v[1];MUST(!m.outgoing&&m.pathLen==0x42&&m.path[3]==4&&m.signal&&m.snr==-25&&m.rssi==-117&&m.heard==2&&m.echoes==1&&m.echo[0].hash[0]==9&&m.echo[0].size==2&&m.echo[0].snr==-12&&!strcmp(m.name,"Собеседник"));}
  for(int i=0;i<200;i++)meshRadio.tick();
  MUST(slurp(journal()).size()<60*1024); // compacted when there is nothing else to do
  // A companion app corrects the wire time and the origin after the message was recorded.
  meshRadio.sendMessage("from the app",Channel);MUST(settle());
  {auto& m=meshRadio.history[meshRadio.historyCount-1];m.app=true;m.sentStamp+=77;uint32_t stamp=m.sentStamp;meshRadio.resetPath(m.id);MUST(settle());
   auto v=all(Channel);MUST(v.size()==234&&v.back().app&&v.back().sentStamp==stamp&&v.back().status==ChatMessage::Delivered);
   boot(true);auto& r=meshRadio.history[meshRadio.historyCount-1];MUST(!strcmp(r.text,"from the app")&&r.app&&r.sentStamp==stamp);}
  // Restarts neither copy nor lose rows. A power cut between the log and the archive is repaired.
  for(int i=0;i<3;i++){boot(true);MUST(settle());}
  MUST(total(Peer1)==467&&total(Channel)==234);
  incoming(meshRadio,Peer1,Me,"cut");for(int i=0;i<100&&slurp(journal()).find("\"cut\"")==std::string::npos;i++)meshRadio.tick();
  MUST(total(Peer1)==467);boot(true);MUST(settle());MUST(total(Peer1)==468&&!strcmp(all(Peer1).back().text,"cut"));
  // An unconfirmed message of the last boot becomes "failed" in place.
  meshRadio.sendMessage("pending",Peer1);MUST(settle());boot(true);MUST(settle());MUST(total(Peer1)==469&&all(Peer1).back().status==ChatMessage::Failed);
  // The settings were erased: the same boot number, message number and text are a new message.
  {uint32_t before=total(Channel);config.bootCounter=50;nextId=6999;clockNow+=5000;meshRadio.sendMessage("ok",Channel);MUST(settle());
   config.bootCounter=50;nextId=6999;clockNow+=5000;meshRadio.historyCount=0;meshRadio.sendMessage("ok",Channel);MUST(settle());MUST(total(Channel)==before+2);}

  // The window: opens around a RAM row, moves both ways without gaps, never above 64 rows.
  {boot(true);MUST(settle());auto& v=archive::view;const ChatMessage* oldest=nullptr;
   for(unsigned i=0;i<meshRadio.historyCount&&!oldest;i++)if(archive::chatOf(meshRadio.history[i])==Peer1)oldest=&meshRadio.history[i];
   MUST(oldest);MUST(v.open(Peer1,oldest)&&v.active()&&v.loading());MUST(!v.size());v.tick();v.tick();v.tick();MUST(!v.size()&&v.loading());MUST(viewIdle()&&!v.failed()&&v.size()>=32);
   bool found=false;for(unsigned i=0;i<v.size();i++)found=found||archive::same(v.at(i),*oldest);MUST(found&&contiguous()&&v.total()==469);
   uint32_t top=v.indexAt(0);while(v.hasOlder()){MUST(v.older());MUST(!v.older());MUST(viewIdle());MUST(v.size()<=64&&contiguous()&&v.indexAt(0)<top);top=v.indexAt(0);}
   MUST(top==0&&!strcmp(v.at(0).text,"out 0")&&v.size()==64&&v.hasNewer()&&!v.older());
   uint32_t rev=v.revision();meshRadio.sendMessage("while reading",Peer1);MUST(settle());MUST(v.total()==470&&v.revision()!=rev&&v.indexAt(0)==0);
   while(v.hasNewer()){MUST(v.newer());MUST(viewIdle());MUST(v.size()<=64&&contiguous());}
   MUST(!strcmp(v.at(v.size()-1).text,"while reading"));
   meshRadio.resetPath(nextId);MUST(settle());MUST(v.at(v.size()-1).status==ChatMessage::Delivered);
   v.close();MUST(!v.active()&&!v.size());
   MUST(v.open(0x77)&&viewIdle()&&!v.size()&&!v.hasOlder()&&!v.hasNewer());v.close();}

  // BLE and USB pages. Only the matching direct contact has import metadata.
  meshRadio.peerCount=1;
  auto& person=meshRadio.peers[0];person.id=Peer1;person.type=1;strcpy(person.name,"Hill");
  for(int i=0;i<8;i++)person.publicKey[i]=uint8_t(Peer1>>(56-8*i));
  {bool ok;std::string s=reply("chats",ok);DynamicJsonDocument d(200000);MUST(ok&&s.back()=='\n'&&!deserializeJson(d,s)&&d.as<JsonArray>().size()==2);
   unsigned matches=0;
   for(JsonObject chat:d.as<JsonArray>()){
     if(!chat["peer"].isNull()){
       MUST(chat["name"]=="Hill"&&chat["chat"]==meshRadio.idText(Peer1));
       MUST(!strncmp(chat["peer"].as<const char*>(),"0000111122223333",16));matches++;
     }
   }
   MUST(matches==1);meshRadio.peerCount=0;
   std::string id=meshRadio.idText(Peer1).c_str();uint32_t before=~0u,seen=0,last=~0u;
   for(;;){
     std::string args=id+(before==~0u?" - 64":" "+std::to_string(before)+" 64");s=reply(args.c_str(),ok);d.clear();MUST(ok&&!deserializeJson(d,s)&&d["total"]==470);
     JsonArray a=d["messages"];MUST(a.size()&&a.size()<=64);for(size_t i=a.size();i--;){if(a[i]["outgoing"])MUST(a[i]["app"].is<bool>()&&a[i]["sent_stamp"].is<uint32_t>());uint32_t at=a[i]["index"];MUST(last==~0u||at+1==last);last=at;seen++;}
     before=d["first"];if(!before)break;}
   MUST(seen==470&&last==0);
   companion::ArchiveLink<archive::ArchiveReply> link;
   std::string cmd=id+" 66 8",packet="|M9abcd"+std::string(4,0),joined;
   auto pull=[&](uint32_t seq,uint32_t ms){
     memcpy(&packet[7],&seq,4);
     std::string in=packet+(seq?"":cmd);
     uint8_t out[176];size_t n=link.fragment((const uint8_t*)in.data(),in.size(),out,sizeof out,ms);
     MUST(n>=12&&n<=sizeof out&&!memcmp(out,packet.data(),11));
     joined.append((const char*)out+12,n-12);return int(out[11]);
   };
   MUST(pull(0,0)==0&&pull(2,1)==2&&pull(1,15000)==2);
   joined.clear();
   for(uint32_t seq=0;;seq++){
     auto result=pull(seq,seq+16000);MUST(result<2&&seq<100);if(result==1)break;
   }
   MUST(joined==reply(cmd.c_str(),ok)&&ok);
   for(const char* bad:{"","ALL x","zz","ALL 1 0","ALL 1 2 3","-1"}){reply(bad,ok);MUST(!ok);}
   s=reply("ALL",ok);d.clear();MUST(ok&&!deserializeJson(d,s)&&d["total"]==0&&d["messages"].size()==0);}

  // A torn tail and a damaged record: skipped, the rest stays, new messages follow.
  {std::string f=file(Peer1),v=slurp(f);v[512*10+130]^=1;v+=std::string(200,'x');spill(f,v);boot(true);MUST(settle());
   MUST(total(Peer1)==470&&all(Peer1).size()==469);incoming(meshRadio,Peer1,Me,"after damage");MUST(settle());
   MUST(total(Peer1)==471&&fsys::file_size(f)==471*512&&!strcmp(all(Peer1).back().text,"after damage"));
   auto& w=archive::view;MUST(w.open(Peer1)&&viewIdle());while(w.older())MUST(viewIdle());MUST(w.indexAt(9)==9&&w.indexAt(10)==11);w.close();
   bool ok;std::string s=reply((std::string(meshRadio.idText(Peer1).c_str())+" 20 20").c_str(),ok);DynamicJsonDocument d(100000);MUST(ok&&!deserializeJson(d,s)&&d["messages"].size()==19);}

  // The archive is closed to the file manager, over the network and on the screen.
  MUST(m9files::privatePath("/meshmesh/history/0000111122223333.mha")&&!m9files::localReadable("/meshmesh/history/0000111122223333.mha"));
  MUST(m9files::privatePath("/meshmesh/history")&&!m9files::localReadable("/MESHMESH/History/imported")&&m9files::localReadable("/meshmesh/history.jsonl"));

  return 0;
}
static int oldLogs(){
  // Logs of an older firmware: copied once, also after a power cut; the originals are not touched.
  for(unsigned cut:{0u,40u,300u,1500u}){
    wipe();std::string f1,f2,s1,s2;fsys::create_directories(sd+"/meshmesh");
    for(unsigned i=0;i<150;i++)f1+=row(Peer1,Me,false,1000+i,i+1,T0-90000+i,"flash "+std::to_string(i),0);
    for(unsigned i=0;i<900;i++){auto& s=i<600?s1:s2;
      if(i%2){std::string text="card "+std::to_string(i);for(int st:{1,2,3})s+=row(Me,Peer1,true,7,i+1,T0-80000+i,text,i==899&&st>2?2:st);}
      else s+=row(Room,meshmesh::Broadcast,false,5000+i,i+1,T0-80000+i,"public "+std::to_string(i),0);
      if(i==300)s+="{\"source\":broken\n"+std::string(9000,'z')+"\n\n";}
    s2+="{\"protocol\":2,\"sour"; // cut by a reset
    spill(flash+"/meshmesh/history.jsonl",f1);spill(sd+"/meshmesh/history.previous.jsonl",s1);spill(sd+"/meshmesh/history.jsonl",s2);
    boot(true);MUST(archive::importing()&&!archive::ready()&&!archive::view.open(Peer1));
    if(cut){for(unsigned i=0;i<cut;i++)meshRadio.tick();boot(true);}
    incoming(meshRadio,Peer1,Me,"during the copy");MUST(settle());
    MUST(archive::ready()&&!archive::stats().importFailed);
    MUST(total(Peer1)==150+450+1&&total(meshmesh::Broadcast)==450);MUST(distinct(Peer1)&&distinct(meshmesh::Broadcast));
    auto v=all(Peer1);MUST(!strcmp(v[0].text,"flash 0")&&!strcmp(v[150].text,"card 1")&&v[150].status==ChatMessage::Delivered&&v[599].status==ChatMessage::Failed&&!strcmp(v[600].text,"during the copy"));
    MUST(slurp(flash+"/meshmesh/history.jsonl")==f1&&slurp(sd+"/meshmesh/history.previous.jsonl")==s1&&starts(slurp(journal()),s2));
    boot(true);MUST(!archive::importing());MUST(settle());MUST(total(Peer1)==601&&total(meshmesh::Broadcast)==450);
  }

  // No card: rows wait in internal storage, then move to the card. The older flash log goes along.
  {wipe();std::string f1;for(unsigned i=0;i<100;i++)f1+=row(Peer1,Me,false,1000+i,i+1,T0-90000+i,"flash "+std::to_string(i),0);spill(flash+"/meshmesh/history.jsonl",f1);
   boot(false);for(unsigned i=0;i<200;i++){meshRadio.sendMessage("offline "+String(i),Peer1);for(int k=0;k<4;k++)meshRadio.tick();meshRadio.resetPath(nextId);meshRadio.tick();}
   MUST(settle());auto s=archive::stats();MUST(!s.sd&&s.spooled>=300&&!s.dropped&&!archive::ready()&&!archive::view.open(Peer1));
   MUST(meshRadio.historyCount==64&&starts(slurp(flash+"/meshmesh/history.jsonl"),f1));
   bool ok;MUST(reply("chats",ok)=="no SD card"&&!ok);
   archive::flush();boot(false);MUST(settle());uint32_t kept=archive::stats().spooled;MUST(kept==s.spooled); // a second boot without a card adds nothing
   boot(true);MUST(meshRadio.historyCount==64&&!strcmp(meshRadio.history[63].text,"offline 199")); // on the screen at once
   MUST(settle());MUST(total(Peer1)==300&&distinct(Peer1));auto v=all(Peer1);MUST(!strcmp(v[0].text,"flash 0")&&!strcmp(v[299].text,"offline 199")&&v[299].status==ChatMessage::Delivered);
   MUST(!archive::stats().spooled&&!fsys::exists(flash+"/meshmesh/history.spool"));boot(true);MUST(settle());MUST(total(Peer1)==300);}

  // No room for the spool: what it holds is kept, the loss is counted.
  {wipe();boot(false);for(unsigned i=0;i<40;i++){incoming(meshRadio,Peer1,Me,"kept "+String(i));meshRadio.tick();}MUST(settle());
   archive::previewFlashFree=1000;for(unsigned i=0;i<60;i++){incoming(meshRadio,Peer1,Me,"late "+String(i));meshRadio.tick();}MUST(settle());
   auto s=archive::stats();MUST(s.spoolFull&&s.dropped==36&&s.spooled==64);
   boot(true);MUST(settle());auto v=all(Peer1);MUST(v.size()>=64&&!strcmp(v[0].text,"kept 0")&&!strcmp(v[63].text,"late 23"));}

  // Room for the log but not for the spool: nothing is lost, the log is copied when there is a card.
  {wipe();boot(false);archive::previewFlashFree=300*1024;for(unsigned i=0;i<300;i++){incoming(meshRadio,Peer1,Me,"logged "+String(i));meshRadio.tick();}MUST(settle());
   auto s=archive::stats();MUST(s.spoolFull&&!s.dropped);boot(true);MUST(settle());MUST(!missing(Peer1,"logged ",300)&&distinct(Peer1));}

  return 0;
}
static int failures(){
  // The card stops working: nothing is lost, the rest goes to internal storage until a restart.
  for(int full:{0,1}){
   wipe();boot(true);MUST(settle());for(unsigned i=0;i<30;i++)incoming(meshRadio,Peer1,Me,"card "+String(i));MUST(settle());
   if(full)host::fail(".mha",'w',ENOSPC);else host::cardDead=true;
   for(unsigned i=30;i<50;i++)incoming(meshRadio,Peer1,Me,"card "+String(i));MUST(settle());
   MUST(!archive::stats().sd&&archive::stats().spooled==20&&!archive::stats().dropped);
   for(unsigned i=50;i<60;i++)incoming(meshRadio,Peer1,Me,"card "+String(i));MUST(settle());
   host::cardDead=false;host::faults.clear();MUST(total(Peer1)==30);
   boot(true);MUST(settle());MUST(total(Peer1)==60&&!missing(Peer1,"card ",60)&&!archive::stats().spooled);
  }

  // A short failure of the card (or no free file) is only a delay.
  {wipe();boot(true);MUST(settle());incoming(meshRadio,Peer1,Me,"n 0");MUST(settle());
   host::cardDead=true;incoming(meshRadio,Peer1,Me,"n 1");for(int i=0;i<100;i++)meshRadio.tick();host::cardDead=false;MUST(settle());
   host::fail(".mha",'o',EMFILE,30);incoming(meshRadio,Peer1,Me,"n 2");MUST(settle());
   auto s=archive::stats();MUST(s.sd&&!s.spooled&&!s.setAside&&!s.dropped&&total(Peer1)==3&&!missing(Peer1,"n ",3));}

  // One bad file is not the card. An unreadable tail: other chats and this one go on, the file keeps its bytes.
  for(int error:{0,EIO}){
   wipe();boot(true);MUST(settle());for(unsigned i=0;i<40;i++){incoming(meshRadio,Peer1,Me,"p "+String(i));incoming(meshRadio,Room,Me,"r "+String(i));}MUST(settle());
   std::string before=slurp(file(Peer1));boot(true);MUST(settle());
   host::fail(file(Peer1),'r',error,-1,512*36,512*37);
   incoming(meshRadio,Peer1,Me,"p 40");incoming(meshRadio,Room,Me,"r 40");MUST(settle());
   auto s=archive::stats();MUST(s.sd&&!s.spooled&&!s.setAside&&!s.dropped);
   MUST(starts(slurp(file(Peer1)),before)&&total(Peer1)==41&&!missing(Room,"r ",41));
   MUST(all(Peer1).size()==40&&holds(Peer1,"p 40")&&holds(Peer1,"p 35")&&!holds(Peer1,"p 36")); // only this record is skipped
   auto& v=archive::view;MUST(v.open(Peer1,&meshRadio.history[0])&&viewIdle()&&!v.failed()&&v.size()>=9);v.close();MUST(v.open(Peer1)&&viewIdle()&&!v.failed()&&v.size()>=31);v.close();
   host::faults.clear();boot(true);MUST(settle());MUST(!missing(Peer1,"p ",41));
  }
  // The file takes no more records: it is set aside whole, a new one is started, once.
  {wipe();boot(true);MUST(settle());for(unsigned i=0;i<20;i++)incoming(meshRadio,Peer1,Me,"p "+String(i));MUST(settle());
   std::string before=slurp(file(Peer1));spill(file(Peer1)+".bad","older");
   host::fail(file(Peer1),'w',EIO,3);incoming(meshRadio,Room,Me,"r 0");incoming(meshRadio,Peer1,Me,"p 20");incoming(meshRadio,Room,Me,"r 1");MUST(settle());
   auto s=archive::stats();MUST(s.sd&&s.setAside==1&&!s.spooled&&!s.dropped&&s.errors==3);
   MUST(slurp(file(Peer1)+".bad")=="older"&&starts(slurp(file(Peer1)+".bad2"),before));
   MUST(total(Peer1)==1&&holds(Peer1,"p 20")&&total(Room)==2);
   bool ok;std::string list=reply("chats",ok);DynamicJsonDocument d(9000);MUST(ok&&!deserializeJson(d,list)&&d.as<JsonArray>().size()==2);}
  // It cannot even be renamed: its messages wait in internal storage, the other chats stay on the card.
  {wipe();boot(true);MUST(settle());for(unsigned i=0;i<20;i++)incoming(meshRadio,Peer1,Me,"p "+String(i));MUST(settle());
   host::fail(file(Peer1),'w',EIO);host::fail(file(Peer1),'n',EIO);
   for(unsigned i=20;i<30;i++){incoming(meshRadio,Peer1,Me,"p "+String(i));incoming(meshRadio,Room,Me,"r "+String(i-20));}MUST(settle());
   auto s=archive::stats();MUST(s.sd&&s.spooled==10&&!s.dropped&&total(Peer1)==20&&!missing(Room,"r ",10));
   boot(true);MUST(settle());MUST(archive::stats().sd&&archive::stats().spooled>=10); // still bad: the spool stays
   host::faults.clear();boot(true);MUST(settle());MUST(total(Peer1)==30&&!missing(Peer1,"p ",30)&&!archive::stats().spooled);}
  // An update of a record that cannot be read, or is damaged, is added; the old bytes stay.
  for(int damaged:{0,1}){
   wipe();boot(true);MUST(settle());for(unsigned i=0;i<10;i++)meshRadio.sendMessage("u "+String(i),Peer1);MUST(settle());
   if(damaged){auto v=slurp(file(Peer1));v[512*4+130]^=1;spill(file(Peer1),v);}else host::fail(file(Peer1),'r',EIO,-1,512*4,512*5);
   std::string before=slurp(file(Peer1));meshRadio.resetPath(5);MUST(settle());
   auto s=archive::stats();MUST(s.sd&&!s.setAside&&!s.dropped);MUST(total(Peer1)==11&&starts(slurp(file(Peer1)),before));
   auto v=all(Peer1);MUST(v.size()==10&&!strcmp(v.back().text,"u 4")&&v.back().status==ChatMessage::Delivered);
  }
  // The spool cannot be read: not the card's fault. The rest is copied, the file is kept.
  for(int whole:{0,1}){
   wipe();boot(false);for(unsigned i=0;i<100;i++){incoming(meshRadio,Peer1,Me,"s "+String(i));meshRadio.tick();}MUST(settle());
   std::string spool=flash+"/meshmesh/history.spool",before=slurp(spool);MUST(before.size()==100*512);
   if(whole)host::fail("history.spool",'o',EIO);else host::fail("history.spool",'r',EIO,-1,512*50,512*51);
   boot(true);incoming(meshRadio,Room,Me,"on the card");MUST(settle());
   auto s=archive::stats();MUST(s.sd&&!s.importFailed&&!s.spooled&&s.setAside==1&&slurp(spool+".bad")==before&&!fsys::exists(spool));
   MUST(total(Room)==1&&missing(Peer1,"s ",100)<=1); // the log of internal storage has them too
  }

  // The short log: a torn line does not spoil the next one; a log that takes no rows is set aside.
  {wipe();boot(true);MUST(settle());for(unsigned i=0;i<10;i++)incoming(meshRadio,Peer1,Me,"j "+String(i));MUST(settle());
   host::fail("history.jsonl",'w',0,1);incoming(meshRadio,Peer1,Me,"j 10");MUST(settle());for(int i=0;i<100;i++)meshRadio.tick();spill(journal(),slurp(journal())+"{\"protocol\":2,\"sou");
   boot(true);incoming(meshRadio,Peer1,Me,"j 11");MUST(settle());boot(true);MUST(settle());
   MUST(meshRadio.historyCount==12&&!strcmp(meshRadio.history[10].text,"j 10")&&!strcmp(meshRadio.history[11].text,"j 11")&&!archive::stats().setAside);
   std::string before=slurp(journal());host::fail("history.jsonl",'w',EIO,3);incoming(meshRadio,Peer1,Me,"j 12");MUST(settle());for(int i=0;i<200;i++)meshRadio.tick();
   MUST(archive::stats().sd&&archive::stats().setAside==1&&slurp(journal()+".bad")==before);
   boot(true);MUST(settle());MUST(meshRadio.historyCount==13&&!strcmp(meshRadio.history[12].text,"j 12")&&total(Peer1)==13);}

  return 0;
}
static int restarts(){
  // Rows that are only in the log are copied at the next boot, however many. It stays whole until then.
  {wipe();boot(true);MUST(settle());incoming(meshRadio,Room,Me,"stored");MUST(settle());host::fail(".mha",'w',EMFILE);
   for(unsigned i=0;i<700;i++){incoming(meshRadio,i%2?Peer1:Room,Me,"log "+String(i));for(int k=0;k<60;k++)meshRadio.tick();}
   MUST(!total(Peer1)&&!archive::stats().dropped&&slurp(journal()).size()>150*1024);
   archive::flush();host::faults.clear();spill(journal(),slurp(journal())+"\n\n\n\n\n\n"+row(Peer1,Me,false,77,77,clockNow,"after blank lines",0));
   host::fail("history.jsonl",'r',EIO,-1,20000,20001);boot(true);
   MUST(meshRadio.historyCount==64&&!strcmp(meshRadio.history[62].text,"log 699")&&!strcmp(meshRadio.history[63].text,"after blank lines"));MUST(settle());
   MUST(archive::stats().sd&&archive::stats().setAside==1&&fsys::file_size(journal()+".bad")>150*1024); // a damaged sector in it
   unsigned lost=0;for(unsigned i=0;i<700;i++)lost+=!holds(i%2?Peer1:Room,"log "+std::to_string(i));MUST(lost<=4);
   MUST(distinct(Peer1)&&distinct(Room));for(int i=0;i<200;i++)meshRadio.tick();host::faults.clear();boot(true);MUST(settle());MUST(meshRadio.historyCount==64);}

  // A long copy, more new messages than the queue holds, then a restart in the middle: nothing is lost or doubled.
  for(int spool:{0,1})for(int cut:{0,1}){
   wipe();unsigned old=1200;
   if(spool){boot(false);for(unsigned i=0;i<old;i++){incoming(meshRadio,Peer1,Me,"old "+String(i));meshRadio.tick();meshRadio.tick();}MUST(settle());}
   else{fsys::create_directories(sd+"/meshmesh");std::string s;for(unsigned i=0;i<old;i++)s+=row(Peer1,Me,false,1000+i,i+1,T0-90000+i,"old "+std::to_string(i),0);spill(journal(),s.substr(0,s.size()));}
   boot(true);host::fail(spool?"history.spool":"history.jsonl",'r',EMFILE,cut?1000000:1500); // a slow copy
   unsigned fresh=cut?300:900;
   for(unsigned i=0;i<fresh;i++){unsigned calls=host::calls;incoming(meshRadio,Room,Me,"new "+String(i));MUST(host::calls==calls);for(int k=0;k<45;k++)meshRadio.tick();}
   MUST(archive::stats().importing);
   if(cut){host::faults.clear();boot(true);}
   MUST(settle());if(!cut){for(int i=0;i<10;i++)meshRadio.tick();MUST(settle());}
   MUST(!archive::stats().dropped&&!missing(Peer1,"old ",old)&&!missing(Room,"new ",fresh));
   MUST(total(Peer1)==old&&total(Room)==fresh);
   {auto v=all(Room);for(unsigned i=1;i<v.size();i++)MUST(v[i].timestamp>v[i-1].timestamp);v=all(Peer1);for(unsigned i=1;i<v.size();i++)MUST(v[i].timestamp>v[i-1].timestamp);}
   boot(true);MUST(!archive::stats().importing);MUST(settle());MUST(total(Room)==fresh);
  }

  // A room sends a post again after a restart: one record, with the time of the first reception.
  {wipe();boot(true);MUST(settle());incoming(meshRadio,Room,Me,"post");ChatMessage post=given;MUST(settle());
   boot(true);meshRadio.historyCount=0;given=post;given.timestamp+=86400;given.hops=5;meshRadio.diagnosticIngest(nullptr,0);MUST(settle());
   auto v=all(Room);MUST(v.size()==1&&v[0].timestamp==post.timestamp&&v[0].hops==5);
   given=post;given.session++;meshRadio.diagnosticIngest(nullptr,0);MUST(settle());MUST(total(Room)==2);} // the same words, another post

  return 0;
}
static int many(){
  // A burst; and the flush before a restart.
  {wipe();boot(true);MUST(settle());for(unsigned i=0;i<500;i++)incoming(meshRadio,i%2?Peer1:Room,Me,"burst "+String(i));MUST(settle());
   MUST(total(Peer1)==250&&total(Room)==250&&!archive::stats().dropped);
   for(unsigned i=0;i<50;i++)incoming(meshRadio,Peer1,Me,"flushed "+String(i));archive::flush();MUST(!archive::stats().queued&&total(Peer1)==300);}
  // More chats and messages than the search index holds at once.
  {wipe();boot(true);MUST(settle());for(unsigned i=0;i<9000;i++){incoming(meshRadio,0x0000ABCD00000000ull+i%90,Me,"many "+String(i));meshRadio.tick();if(i%50==49)MUST(settle());}MUST(settle());
   for(unsigned i=0;i<90;i++)MUST(total(0x0000ABCD00000000ull+i)==100);boot(true);MUST(settle());for(unsigned i=0;i<90;i++)MUST(total(0x0000ABCD00000000ull+i)==100);}
  return 0;
}
// When running the client integration tests, capture the actual fragment
// boundaries from the synthetic SD. Swift replays them with fresh transfer IDs.
static int clientPages(){
  wipe();boot(true);
  for(unsigned i=0;i<81;i++){
    if(i%2)incoming(meshRadio,Peer1,Me,"вход "+String(i));
    else{meshRadio.sendMessage("out "+String(i),Peer1);meshRadio.tick();meshRadio.resetPath(nextId);}
    for(int k=0;k<4;k++)meshRadio.tick();
  }
  incoming(meshRadio,Room,meshmesh::Broadcast,"public text");MUST(settle());
  MUST(total(Peer1)==81&&total(meshmesh::Broadcast)==1);
  meshRadio.peerCount=1;
  auto& person=meshRadio.peers[0];person.id=Peer1;person.type=1;strcpy(person.name,"Hill");
  memset(person.publicKey,0,32);for(int i=0;i<8;i++)person.publicKey[i]=uint8_t(Peer1>>(56-8*i));
  std::vector<std::string> requests={"chats","ALL 1 1"};
  for(int first=0;first<81;first+=16){
    int end=std::min(first+16,81);
    requests.push_back(std::string(meshRadio.idText(Peer1).c_str())+" "+std::to_string(end)+" "+std::to_string(end-first));
  }
  requests.push_back(std::string(meshRadio.idText(Peer1).c_str())+" 48 16");
  for(const auto& args:requests){
    bool damaged=&args==&requests.back();
    if(damaged){
      auto path=file(Peer1),bytes=slurp(path);bytes[512*34+130]^=1;spill(path,bytes);
    }
    companion::ArchiveLink<archive::ArchiveReply> link;
    std::string header="|M9abcd"+std::string(4,0);
    std::ofstream out;
    if(const char* root=getenv("M9_PAGES"))out.open(std::string(root)+"/"+args+(damaged?".bad":""),std::ios::binary);
    for(uint32_t seq=0;;seq++){
      memcpy(&header[7],&seq,4);
      std::string in=header+(seq?"":args);
      uint8_t frame[176];size_t n=link.fragment((const uint8_t*)in.data(),in.size(),frame,sizeof frame,seq);
      MUST(n>=12&&n<=sizeof frame&&!memcmp(frame,header.data(),11)&&frame[11]<2&&seq<200);
      if(getenv("M9_PAGES")){out.put(char(n));out.write((const char*)frame,n);MUST(out.good());}
      if(frame[11]==1)break;
    }
  }
  return 0;
}

// check FOLDER PART: the parts are independent, run.sh runs them side by side.
int main(int,char** argv){
  int part=atoi(argv[2]);sd=std::string(argv[1])+"/sd"+argv[2];flash=std::string(argv[1])+"/flash"+argv[2];strcpy(config.name,"Me");
  int (*const parts[])()={everyday,oldLogs,failures,restarts,many,clientPages};
  int bad=parts[part]();if(!bad&&(host::opened.size()>1||host::mostOpen>2)){printf("FAIL open files, most %zu\n",host::mostOpen);bad=1;}
  if(!bad)printf("PASS history archive, part %d: %u checks\n",part,checks);return bad;
}
