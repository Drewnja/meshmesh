// The zero-hop discovery of src/M9Discovery.cpp with a simulated clock, queue and synthetic answers.
#include "MeshRadio.h"
#include "Config.h"
#include "Wardrive.h"
#include "M9Discovery.h"
#include <stdio.h>
#include <string.h>
#include <vector>
static uint32_t testNow=1000;uint32_t millis(){return testNow;}
Config config;MeshRadio meshRadio;
bool MeshRadio::clockSet(){return meshRadio.clock;}
static uint32_t randoms=0x10;uint32_t esp_random(){return randoms++;}
static bool regionSearch=false,netSearch=false,fix=true;static int32_t posLat=10000000,posLon=20000000; // synthetic
namespace regions {bool searching(){return regionSearch;}}
namespace netfind {bool running(){return netSearch;}}
namespace wardrive {Settings settings;bool discoveryPosition(int32_t& a,int32_t& b,bool& phone){if(!fix)return false;a=posLat;b=posLon;phone=false;return true;}}
struct Row {int32_t lat,lon;bool ok;uint8_t key;int8_t snr,rssi;};
static std::vector<Row> rows;
namespace coverage {void sample(uint32_t utc,int32_t lat,int32_t lon,const uint8_t* key,int8_t snr,int8_t rssi){if(!utc)puts("FAIL utc");rows.push_back({lat,lon,key!=nullptr,key?key[0]:uint8_t(0),snr,rssi});}}
static int failures=0;
#define CHECK(x) do{if(!(x)){printf("FAIL %d: %s\n",__LINE__,#x);failures++;}}while(0)
static void step(uint32_t ms){testNow+=ms;m9discovery::tick();}
static void request(uint8_t* d,uint32_t tag){memset(d,0,10);d[0]=0x80;d[1]=4;memcpy(d+2,&tag,4);}
static void sent(){uint8_t d[10];request(d,meshRadio.queuedTag);meshRadio.queued=meshRadio.onAir=false;m9discovery::onSent(d,10);}
static bool answer(uint32_t tag,uint8_t key,uint8_t type=2,size_t size=38){uint8_t d[38]={};d[0]=0x90|type;memcpy(d+2,&tag,4);memset(d+6,key,32);return m9discovery::onControl(d,size);}
// A new session without a used-up discovery allowance.
static void fresh(){m9discovery::stop();testNow+=200000;rows.clear();fix=true;meshRadio=MeshRadio();memset(meshRadio.key,0xee,32);wardrive::settings={};m9discovery::start();}
int main(){
 // Nothing without start().
 step(1000);CHECK(!meshRadio.sends&&!m9discovery::ping());
 // Answers: one sample per repeater, ours only, at the position of the transmission.
 fresh();step(1);CHECK(meshRadio.sends==1&&m9discovery::pending()&&!m9discovery::ping());
 uint32_t tag=meshRadio.queuedTag;CHECK(answer(tag,1)&&rows.empty()); // not sent yet
 posLat+=500;step(3000);sent();
 posLat+=500;meshRadio.lastSnr=-7.25f;meshRadio.lastRssi=-111.6f;
 CHECK(answer(tag,1)&&rows.size()==1&&rows[0].ok&&rows[0].key==1&&rows[0].snr==-29&&rows[0].rssi==-112&&rows[0].lat==posLat-500);
 CHECK(answer(tag,1)&&rows.size()==1);                       // a repeat
 CHECK(!answer(tag+77,2)&&rows.size()==1);                   // the app's or the region search's
 CHECK(answer(tag,3,3)&&answer(tag,4,2,14)&&answer(tag,0xee)&&rows.size()==1); // a room, a short key, ourselves
 CHECK(!m9discovery::onControl((const uint8_t*)"\x90",1));
 CHECK(answer(tag,5)&&rows.size()==2);
 step(9999);CHECK(m9discovery::pending());step(1);CHECK(!m9discovery::pending()&&rows.size()==2);
 CHECK(answer(tag,6)&&rows.size()==2);                       // late
 // Interval and distance.
 step(60000);CHECK(meshRadio.sends==1);posLat+=1200;step(1);CHECK(meshRadio.sends==1); // about 190 m, then over 200
 posLat+=200;step(1);CHECK(meshRadio.sends==2);
 // Silence: one negative, 10 s after the end of the transmission.
 fresh();step(1);step(4000);sent();step(9999);CHECK(rows.empty());step(1);CHECK(rows.size()==1&&!rows[0].ok);step(20000);CHECK(rows.size()==1);
 // Not sent: no sample, withdrawn after 5 s, repeated later.
 fresh();step(1);tag=meshRadio.queuedTag;step(5000);CHECK(!m9discovery::pending()&&!meshRadio.queued);step(4999);CHECK(meshRadio.sends==1);step(1);CHECK(meshRadio.sends==2&&rows.empty()&&meshRadio.queuedTag!=tag);
 {uint8_t d[10];request(d,meshRadio.queuedTag);meshRadio.queued=false;m9discovery::onSendFailed(d,10);}CHECK(!m9discovery::pending());step(4000);CHECK(rows.empty());
 // On air at the 5 s limit: its end still counts.
 fresh();step(1);tag=meshRadio.queuedTag;meshRadio.queued=false;meshRadio.onAir=true;step(5000);CHECK(m9discovery::pending());meshRadio.queuedTag=tag;sent();step(10000);CHECK(rows.size()==1);
 // Someone else's request sent while ours waits is not ours.
 fresh();step(1);{uint8_t d[10];request(d,0x12345678);m9discovery::onSent(d,10);}step(4999);CHECK(rows.empty()&&m9discovery::pending());
 // A reset, a spectrum sweep, a deaf receiver, stop: no negative.
 fresh();step(1);sent();m9discovery::abort();step(20000);CHECK(rows.empty()&&!m9discovery::pending());
 fresh();step(1);sent();meshRadio.held=true;step(1);meshRadio.held=false;step(20000);CHECK(rows.empty());
 fresh();step(1);sent();meshRadio.radioError=-2;step(10000);CHECK(rows.empty()&&!m9discovery::pending());
 fresh();step(1);m9discovery::stop();CHECK(!meshRadio.queued&&!m9discovery::pending());step(100000);CHECK(meshRadio.sends==1&&rows.empty());
 fresh();step(1);sent();m9discovery::transmitting();step(10000);CHECK(rows.empty());
 fresh();config.trial.active=true;step(1);CHECK(!meshRadio.sends);config.trial.active=false;
 fresh();step(1);fix=false;sent();step(10000);CHECK(rows.empty());fix=true;
 // No ping without a position, a clock, a free radio or the normal mode.
 fresh();fix=false;step(1);CHECK(!meshRadio.sends);fix=true;meshRadio.clock=false;step(1);CHECK(!meshRadio.sends);meshRadio.clock=true;
 meshRadio.occupied=true;step(1);CHECK(!meshRadio.sends);meshRadio.occupied=false;regionSearch=true;step(1);CHECK(!meshRadio.sends);regionSearch=false;
 netSearch=true;step(1);CHECK(!meshRadio.sends);netSearch=false;config.role=RoleRepeater;step(1);CHECK(!meshRadio.sends);config.role=RoleNormal;step(1);CHECK(meshRadio.sends==1);
 // Repeaters answer 4 discoveries in 2 minutes: no fifth, others' requests count too.
 fresh();uint32_t first=testNow;for(int i=0;i<3;i++){step(1);if(!i){}else CHECK(m9discovery::ping());sent();step(10000);}
 CHECK(rows.size()==3);{uint8_t d[10];request(d,0x55);m9discovery::onSent(d,10);}CHECK(!m9discovery::ping());
 testNow=first+120000;CHECK(!m9discovery::ping());testNow=first+121001;CHECK(m9discovery::ping());
 fresh();meshRadio.replyMs=2000;step(1);sent();step(15000);CHECK(rows.empty()&&m9discovery::pending());
 CHECK(answer(meshRadio.queuedTag,6)&&rows.size()==1);step(9000);CHECK(!m9discovery::pending());
 // The counter of milliseconds wraps.
 fresh();testNow=0xffffff00;step(1);sent();step(9999);CHECK(rows.empty());step(1);CHECK(rows.size()==1);
 puts(failures?"m9discovery: FAILED":"m9discovery: OK");return failures!=0;
}
