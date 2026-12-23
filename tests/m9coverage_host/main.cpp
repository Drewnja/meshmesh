#include <cassert>
#include <cstdlib>
#include <string>
#include <ArduinoJson.h>
#include "M9Coverage.h"
#include "Version.h"
#define COVERAGE_DIR "sd"
#define M9_COVERAGE_TEST
struct {bool sdOk=true;} hardware;
struct {
 std::string body;
 bool wifi=false,busy=false;
 bool online(){return wifi;}
 bool sendCoverage(const char* data){if(busy)return false;body=data;return true;}
} internet;
uint32_t nowMs=1;
uint32_t millis(){return nowMs;}
uint32_t esp_random(){return 123;}
void* ps_malloc(size_t size){return malloc(size);}
namespace m9discovery {bool pending(){return false;} void start(){} void stop(){} void tick(){}}
#include "../../src/M9Coverage.cpp"
#include "../../src/M9CoverageResponse.inc"
int main(){
 using namespace coverage;
 char cell[9];geohash(42600000,-5600000,cell);assert(!strcmp(cell,"ezs42e44"));
 auto ack=[](const char* s){return coverageAccepted((const uint8_t*)s,strlen(s));};
 assert(ack(R"({"totalCells":0})")&&ack(R"({"success":true})"));
 for(auto s:{"","{}",R"({"ok":false})","{\"success\":false,\"totalCells\":1}","{\"error\":\"busy\",\"ok\":true}","<html>","{\"ok\":1}"})assert(!ack(s));
 std::string large=R"({"totalCells":123,"stats":")"+std::string(3000,'x')+R"("})";
 assert(ack(large.c_str()));
 assert(begin(16));assert(!begin(16));inspect(16);assert(report().state==State::Recording);
 uint8_t key[32]={0xab};
 auto add=[&](int i){sample(1767225600+i,1234567,-3456789,i?key:nullptr,-13,-99);};
 for(int i=0;i<24;i++)add(i);
 stop();assert(begin(16));add(24);stop();inspect(16);
 assert(report().total==25&&report().sent==0);publish();assert(report().state==State::Offline);
 internet.wifi=true;internet.busy=true;inspect(16);publish();tick();cancel();assert(internet.body.empty());
 internet.busy=false;inspect(16);publish();tick();assert(!forget(16)&&!begin(20));
 DynamicJsonDocument doc(20000);assert(!deserializeJson(doc,internet.body));
 auto rows=doc["samples"].as<JsonArray>();assert(rows.size()==12&&rows[0]["rssi"].isNull());
 assert(rows[0]["nodeId"]=="Unknown"&&rows[0]["pingSuccess"]==false);
 assert(rows[0]["timestamp"]=="2026-01-01T00:00:00.000Z");
 assert(rows[1]["nodeId"].as<std::string>()=="AB"+std::string(62,'0'));
 assert(rows[1]["snr"]==-3&&rows[1]["rssi"]==-99&&rows[1]["pingSuccess"]==true);
 assert(rows[1]["latitude"].as<double>()==1.234567&&rows[1]["longitude"].as<double>()==-3.456789);
 auto batch=internet.body;
 completed(200,false);tick();assert(report().state==State::Rejected);
 inspect(16);publish();tick();assert(internet.body==batch);
 cancel();completed(200,true);tick();assert(report().state==State::Cancelled);
 inspect(16);assert(report().sent==12);publish();tick();completed(-2,false);tick();
 assert(report().state==State::Network);
 inspect(16);assert(report().sent==12);publish();tick();completed(200,true);tick();
 assert(report().sent==24);tick();completed(200,true);tick();inspect(16);
 assert(report().state==State::Sent&&report().sent==25);
 FILE* f=fopen("sd/mct-00000010.ack","r+b");assert(f);fputc(0,f);fclose(f);
 inspect(16);assert(report().sent==24);
 f=fopen("sd/mct-00000010.dat","r+b");assert(f);fseek(f,24*64,SEEK_SET);fputc(0,f);fclose(f);
 inspect(16);publish();tick();assert(report().state==State::Storage);
 assert(forget(16));inspect(16);assert(report().state==State::Empty);
 assert(begin(17));add(0);stop();
 f=fopen("sd/mct-00000011.dat","ab");assert(f);fputs("torn",f);fclose(f);
 assert(begin(17));add(1);add(2);stop();
 f=fopen("sd/mct-00000011.dat","r+b");assert(f);fseek(f,64+20,SEEK_SET);fputc(77,f);fclose(f);
 inspect(17);assert(report().total==3);publish();tick();completed(200,true);tick();
 assert(report().sent==1);tick();completed(200,true);tick();
 assert(report().state==State::Sent&&report().skipped==1);
 inspect(16);assert(report().state==State::Empty);
 assert(begin(18));add(1);add(2);stop();inspect(18);
 internet.busy=true;publish();nowMs+=30001;tick();assert(report().state==State::Network);
 inspect(18);assert(report().sent==0);internet.busy=false;publish();tick();
 completed(503,false);tick();assert(report().state==State::Rejected&&report().http==503);
 inspect(18);publish();tick();completed(200,true);tick();assert(report().state==State::Sent);
 internet.body.clear();inspect(18);publish();tick();assert(internet.body.empty());
 hardware.sdOk=false;inspect(18);assert(report().state==State::Storage&&!begin(19));
 puts("m9coverage: OK");
}
