#include "M9Speed.h"
#include "Board.h"
#if defined(MM_BOARD_M9)
#include "Internet.h"
#include "Version.h"
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <esp_heap_caps.h>
#include <memory>
#include <new>
#include <time.h>
namespace speed {
namespace {
// "shared" is what the screen sees. The worker keeps its own Report and copies it here under the lock.
portMUX_TYPE lock=portMUX_INITIALIZER_UNLOCKED;
Report shared;
std::atomic<uint8_t> stopReason{0};
uint32_t waitingSince=0;
// Written by the loop before the worker is woken (Internet::speedTest), read only by the worker after that.
uint8_t lanIp[4];uint16_t lanPort=LanPort;
struct Clock{static uint32_t now(){return millis();}static void rest(){delay(1);}};

void publish(Report& r){
 taskENTER_CRITICAL(&lock);
 r.revision=shared.revision+1;r.stopping=shared.stopping;r.rssi=shared.rssi;shared=r;
 taskEXIT_CRITICAL(&lock);
}
void finish(Report& r,Fault fault){
 r.fault=fault;r.state=fault==Fault::None?State::Done:fault==Fault::Cancelled?State::Cancelled:State::Failed;publish(r);
}
bool begin(bool lan,unsigned server){
 Report r;r.state=State::Waiting;r.lan=lan;r.server=uint8_t(server);r.limit=lan?LanBytes:InternetBytes;
 waitingSince=millis();stopReason=0;publish(r);
 taskENTER_CRITICAL(&lock);shared.stopping=false;taskEXIT_CRITICAL(&lock);
 return true;
}
bool open(WiFiClient& c,Report& r){
 if(c.connect(IPAddress(lanIp[0],lanIp[1],lanIp[2],lanIp[3]),lanPort,4000))return true;
 r.fault=Fault::Connect;return false;
}
bool open(WiFiClientSecure& c,Report& r){
 c.setCACert(Internet::roots());c.setHandshakeTimeout(10);
 if(c.connect(servers[r.server].host,443,6000))return true;
 char text[2];int rc=c.lastError(text,sizeof text);
 // The client leaves the code at 0 when the name was not resolved and gives -1 for the socket and time-outs.
 r.fault=!rc?Fault::Dns:rc==-1?Fault::Connect:rc==MBEDTLS_ERR_X509_CERT_VERIFY_FAILED?Fault::Certificate:Fault::Tls;
 r.code=r.fault==Fault::Tls?rc:0;return false;
}
// A connection receives at most 5.7 KB per round trip (lwIP window of the Arduino core), so several share the test.
template<class Socket> Fault session(Report& r,unsigned wanted,const char* request,uint8_t* buffer,size_t size){
 std::unique_ptr<Socket> own[MaxStreams];Socket* links[MaxStreams]={};
 for(unsigned i=0;i<wanted;i++){
  if(uint8_t why=stopReason.load())return Fault(why);
  // The first connection is the test itself; the others must leave internal RAM to Wi-Fi, BLE and the radio.
  if(i&&heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT)<16*1024)break;
  own[i].reset(new(std::nothrow) Socket());
  if(!own[i]){if(i)break;return Fault::Memory;}
  if(!open(*own[i],r)){own[i].reset();if(i){r.fault=Fault::None;r.code=0;break;}return r.fault;}
  links[i]=own[i].get();r.streams=uint8_t(i+1);publish(r);
 }
 r.state=State::Downloading;publish(r);
 return transfer<Clock>(links,r.streams,request,buffer,size,stopReason,r,[&]{publish(r);});
}
}
bool start(unsigned server){return server<ServerCount&&!report().active()&&begin(false,server);}
bool startLan(const char* address){
 uint8_t ip[4];uint16_t port;
 if(report().active()||!parseAddress(address,ip,port))return false;
 memcpy(lanIp,ip,4);lanPort=port;return begin(true,0);
}
void cancel(){
 Report r=report();if(!r.active())return;
 if(r.state==State::Waiting){finish(r,Fault::Cancelled);return;} // the worker has not seen it
 stopReason=uint8_t(Fault::Cancelled);
 taskENTER_CRITICAL(&lock);if(shared.active()){shared.stopping=true;shared.revision++;}taskEXIT_CRITICAL(&lock);
}
void tick(uint32_t now){
 static uint32_t sampled=0;
 State state;taskENTER_CRITICAL(&lock);state=shared.state;taskEXIT_CRITICAL(&lock);
 if(state!=State::Waiting&&state!=State::Connecting&&state!=State::Downloading)return;
 if(state==State::Waiting){
  Report r=report();
  if(!internet.online()){finish(r,Fault::Offline);return;}
  // A map tile may be on its way: take the worker when it is free. The state changes first, the worker second.
  if(internet.idle()){
   r.state=State::Connecting;publish(r);
   if(internet.speedTest())return;
   r.state=State::Waiting;publish(r);
  }
  if(now-waitingSince>=20000&&int32_t(now-waitingSince)>0)finish(r,Fault::Busy);
  return;
 }
 // The access point or the radar took the radio, or the network went away.
 if(!internet.online()&&!stopReason.load())stopReason=uint8_t(Fault::Offline);
 if(now-sampled>=1000){
  sampled=now;int8_t level=signal();
  taskENTER_CRITICAL(&lock);if(level)shared.rssi=level;taskEXIT_CRITICAL(&lock);
 }
}
Report report(){taskENTER_CRITICAL(&lock);Report r=shared;taskEXIT_CRITICAL(&lock);return r;}
int json(char* out,size_t size){
 static const char* const states[]={"idle","waiting","connecting","downloading","done","failed","cancelled"};
 static const char* const faults[]={"","offline","busy","clock","memory","dns","connect","certificate","tls","http","stalled","closed","short","cancelled"};
 Report r=report();
 return snprintf(out,size,"{\"state\":\"%s\",\"error\":\"%s\",\"code\":%d,\"server\":\"%s\",\"streams\":%u,\"kbps\":%lu,\"peak_kbps\":%lu,\"response_ms\":%lu,\"bytes\":%lu,\"ms\":%lu,\"rssi\":%d}",
  states[int(r.state)],faults[int(r.fault)],r.code,r.lan?"lan":servers[r.server].name,r.streams,(unsigned long)r.meter.average(),
  (unsigned long)r.meter.peak(),(unsigned long)r.responseMs,(unsigned long)r.meter.total,(unsigned long)r.meter.elapsed,r.rssi);
}
int8_t signal(){return internet.online()?int8_t(WiFi.RSSI()):0;}

void run(uint8_t* buffer,size_t size){
 Report r=report();size=min(size,size_t(16384)); // one TLS record
 // Certificates are checked against the date, so an unset clock is an error rather than an unchecked connection.
 if(!r.lan&&time(nullptr)<1735689600){finish(r,Fault::Clock);return;}
 char host[72],path[40],request[224];
 if(r.lan){
  snprintf(host,sizeof host,"%u.%u.%u.%u:%u",lanIp[0],lanIp[1],lanIp[2],lanIp[3],lanPort);
  snprintf(path,sizeof path,"/speed?bytes=%lu",(unsigned long)LanBytes);
 }else{strlcpy(host,servers[r.server].host,sizeof host);strlcpy(path,servers[r.server].path,sizeof path);}
 snprintf(request,sizeof request,"GET %s HTTP/1.1\r\nHost: %s\r\nUser-Agent: MeshMesh/" MESHMM_VERSION " (speed test)\r\nAccept-Encoding: identity\r\nConnection: close\r\n\r\n",path,host);
 Fault fault=r.lan?session<WiFiClient>(r,MaxStreams,request,buffer,size):session<WiFiClientSecure>(r,3,request,buffer,size);
 // A stop that raced with the last bytes is still a stop.
 if(uint8_t why=stopReason.load())fault=Fault(why);
 finish(r,fault);
}
}
#endif
