#include "M9Discovery.h"
#if defined(MM_BOARD_M9)
#include "Config.h"
#include "MeshRadio.h"
#include "NetFind.h"
#include "Regions.h"
#include "Wardrive.h"
#include <esp_system.h>
#include <math.h>
#include <time.h>
// The coverage log (M9Coverage.h): called from the radio's receive path, it only queues the sample.
namespace coverage {
extern void sample(uint32_t utc,int32_t lat,int32_t lon,const uint8_t* key,int8_t snr,int8_t rssi);
}
namespace m9discovery {
namespace {
constexpr uint8_t DiscoverReq=0x80,DiscoverResp=0x90,Repeater=2; // Repeater: ADV_TYPE_REPEATER
constexpr size_t KeyAt=6,KeySize=32;
// A packet that has not left the queue by QueueMs is withdrawn: its position would be stale.
uint32_t listenMs=10000;
constexpr uint32_t QueueMs=5000,RetryMs=5000;
// A stock repeater answers 4 discoveries in 2 minutes, whoever asks: a fifth one would look like lost coverage.
// Our own requests are counted here, those of the region search and the app too.
constexpr uint32_t LimitMs=121000;constexpr unsigned LimitCount=4;
enum Phase:uint8_t {Idle,Queued,Listening} phase=Idle;
bool interrupted=false,active=false,havePing=false,retry=false;
uint32_t tag=0,since=0,retryAt=0,utc=0,pingAt=0;
int32_t lat=0,lon=0;                    // of the current ping, then of the last one sent
int32_t pingLat=0,pingLon=0;
uint32_t requests[LimitCount];unsigned nextRequest=0,requestCount=0;
wardrive::Fix at;
uint8_t strongest[32];float bestSnr,bestRssi;
uint8_t heard[32][8];unsigned heardCount=0; // key prefixes: a repeater gives one sample per ping
uint32_t tagOf(const uint8_t* data){uint32_t t;memcpy(&t,data+2,4);return t;}
bool ours(const uint8_t* data,size_t size,uint8_t type){return tag&&size>=KeyAt&&(data[0]&0xf0)==type&&tagOf(data)==tag;}
bool limited(){return requestCount==LimitCount&&millis()-requests[nextRequest]<LimitMs;}
float metres(int32_t aLat,int32_t aLon,int32_t bLat,int32_t bLon){
 const double k=M_PI/180e6;double x=double(int64_t(bLon)-aLon);if(x>180e6)x-=360e6;else if(x<-180e6)x+=360e6;
 x*=k*cos((double(aLat)+bLat)*0.5*k);double y=(double(bLat)-aLat)*k;return float(sqrt(x*x+y*y)*6371000.0);
}
int8_t byteOf(float v){return int8_t(constrain(lroundf(v),-128L,127L));}
void later(){retry=true;retryAt=millis()+RetryMs;}
}
void transmitting(){if(phase==Listening)interrupted=true;}
bool ownResponse(const uint8_t* data,size_t size){return ours(data,size,DiscoverResp);}
void start(){if(active)return;active=true;havePing=retry=false;}
void stop(){abort();active=false;}
bool pending(){return phase!=Idle;}
void abort(){
 if(phase==Idle)return;bool queued=phase==Queued;phase=Idle;later();
 if(queued)meshRadio.cancelDiscovery(tag);
}
bool ping(){
 if(!active||phase!=Idle||limited()||!meshRadio.ready||meshRadio.held||config.role!=RoleNormal||config.trial.set())return false;
 if(meshRadio.busy()||regions::searching()||netfind::running()||!MeshRadio::clockSet())return false;
 bool phone;if(!wardrive::discoveryPosition(lat,lon,phone))return false;
 at.phone=phone;
 uint32_t next;do next=esp_random();while(!next||next==tag);
 if(!meshRadio.sendDiscovery(next)){later();return false;}
 tag=next;heardCount=0;phase=Queued;since=millis();retry=false;meshRadio.dirty=true;return true;
}
void tick(){
 uint32_t now=millis();
 if(phase!=Idle&&(!meshRadio.ready||meshRadio.held))abort();
 // Withdrawn from the queue; false: it is on air, its end is reported by onSent or onSendFailed.
 if(phase==Queued&&now-since>=QueueMs&&(meshRadio.cancelDiscovery(tag)||!meshRadio.busy())){phase=Idle;later();meshRadio.dirty=true;}
 if(phase==Listening&&now-since>=listenMs){
  phase=Idle;meshRadio.dirty=true;
  if(heardCount||(!interrupted&&!meshRadio.radioError)){
   wardrive::round(at,heardCount,heardCount?strongest:nullptr,bestSnr,bestRssi);
   if(!heardCount)coverage::sample(utc,lat,lon,nullptr,0,0);
  } // an error: the receiver may be off
 }
 if(!active||phase!=Idle||(retry&&int32_t(now-retryAt)<0))return;
 if(havePing){
  if(now-pingAt<wardrive::settings.interval*1000UL)return;
  int32_t a,b;bool phone;if(!wardrive::discoveryPosition(a,b,phone)||metres(pingLat,pingLon,a,b)<wardrive::settings.distance)return;
 }
 ping();
}
void onSent(const uint8_t* data,size_t size){
 uint32_t now=millis();
 if(size>=KeyAt&&(data[0]&0xf0)==DiscoverReq&&data[1]&(1<<Repeater)){
  requests[nextRequest]=now;nextRequest=(nextRequest+1)%LimitCount;if(requestCount<LimitCount)requestCount++;}
 if(phase!=Queued||!ours(data,size,DiscoverReq))return;
 int32_t a,b;bool phone;if(!wardrive::discoveryPosition(a,b,phone)||!MeshRadio::clockSet()||config.trial.set()){phase=Idle;later();return;}
 lat=a;lon=b;at.phone=phone;interrupted=meshRadio.radioError!=0; // where it was sent, not where it was queued
 // Allow delayed responses at slow spreading factors, bounded even on very narrow profiles.
 listenMs=constrain(12u*meshRadio.discoveryReplyMs(),10000u,60000u);
 phase=Listening;since=pingAt=now;pingLat=lat;pingLon=lon;havePing=true;utc=uint32_t(time(nullptr));at.lat=lat;at.lon=lon;at.time=utc;bestSnr=bestRssi=0;meshRadio.dirty=true;
}
void onSendFailed(const uint8_t* data,size_t size){
 if(phase==Queued&&ours(data,size,DiscoverReq)){phase=Idle;later();meshRadio.dirty=true;}
}
bool onControl(const uint8_t* data,size_t size){
 if(!ours(data,size,DiscoverResp))return false;
 if(phase!=Listening||millis()-since>=listenMs||(data[0]&0x0f)!=Repeater||size<KeyAt+KeySize)return true; // late, or not what we asked for
 const uint8_t* key=data+KeyAt;const uint8_t* self=meshRadio.nodeKey();if(self&&!memcmp(self,key,KeySize))return true;
 for(unsigned i=0;i<heardCount;i++)if(!memcmp(heard[i],key,sizeof(heard[i])))return true;
 if(heardCount==sizeof(heard)/sizeof(heard[0]))return true;
 memcpy(heard[heardCount++],key,sizeof(heard[0]));meshRadio.dirty=true;
 if(heardCount==1||meshRadio.lastSnr>bestSnr){
  memcpy(strongest,key,KeySize);bestSnr=meshRadio.lastSnr;bestRssi=meshRadio.lastRssi;
 }
 wardrive::reply(at,key,meshRadio.lastSnr,meshRadio.lastRssi);
 coverage::sample(utc,lat,lon,key,byteOf(meshRadio.lastSnr*4),byteOf(meshRadio.lastRssi));return true;
}
}
#endif
