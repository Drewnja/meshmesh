#include "Internet.h"
Internet internet;
#if !defined(MM_NO_WIFI)
#include "App.h"
#include "Hardware.h"
#include "Radar.h"
#include "People.h"
#include "Version.h"
#include "WifiDiagnostics.h"
#include "RootCerts.h"
#if defined(MM_BOARD_M9)
#include "M9Vector.h"
#include "M9Coverage.h"
#include <algorithm>
bool decodeTerrain(const uint8_t*,size_t,uint16_t*,String&);
#endif
#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <Preferences.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <esp_heap_caps.h>
#if defined(MM_BOARD_M9)
#include <mbedtls/platform.h>
#endif
#include <esp_sntp.h>
#include <esp_wifi.h>
bool decodePngTile(const uint8_t* png,size_t size,uint16_t* out,String& error);
namespace {
const char* DefaultTiles="https://tile.openstreetmap.org/{z}/{x}/{y}.png";
// OSM tile policy: identify the application; tiles are cached on SD.
const char* Agent="MeshMesh/" MESHMM_VERSION " (" MM_BOARD_NAME " map viewer)";
char tileTemplate[160]="";
volatile uint32_t ntpReceived=0;
void ntpReady(struct timeval* tv){ntpReceived=uint32_t(tv->tv_sec);}
#if !defined(MM_COMPACT)
const size_t BodyMax=768*1024;
// Worker hand-off: the loop fills a job and sets Busy; the worker sets Done;
// the loop reads the result and sets Idle. Buffers belong to whoever holds the phase.
enum Phase {Idle,Busy,Done};
enum Kind {JobTile,JobLocate,JobQuery,JobRender,JobCoverage,JobSpeed}; // JobSpeed: M9 only
#if defined(MM_BOARD_M9)
String yandexKey,queryUrl;
#endif
struct Job {Kind kind;int z,x,y;bool ok;int code;double lat,lon;uint32_t bytes;char error[64];char url[256];
#if defined(MM_BOARD_M9)
  uint32_t httpMs,decodeMs;bool reused;
#endif
};
volatile Phase phase=Idle;Job job;portMUX_TYPE guard=portMUX_INITIALIZER_UNLOCKED;
TaskHandle_t worker=nullptr;uint16_t* pixels=nullptr;uint8_t* body=nullptr;

#if defined(MM_BOARD_M9)
// The SDK defaults to internal RAM. With BLE and Wi-Fi up even a single
// 16 KiB TLS record may not fit. Only the map worker uses external RAM.
void* tlsCalloc(size_t count,size_t size){
  bool mapTask=worker && xTaskGetCurrentTaskHandle()==worker;
  return heap_caps_calloc(count,size,MALLOC_CAP_8BIT|(mapTask?MALLOC_CAP_SPIRAM:MALLOC_CAP_INTERNAL));
}
#endif
Phase current(){taskENTER_CRITICAL(&guard);Phase p=phase;taskEXIT_CRITICAL(&guard);return p;}
void setPhase(Phase p){taskENTER_CRITICAL(&guard);phase=p;taskEXIT_CRITICAL(&guard);}
// Collects a response body in bounded PSRAM storage.
class Sink:public Stream{
 public:
  size_t size=0;bool overflow=false;
  uint8_t* buffer=body;size_t capacity=BodyMax;
  size_t write(const uint8_t* bytes,size_t n) override{if(n>capacity-size){overflow=true;return 0;}memcpy(buffer+size,bytes,n);size+=n;return n;}
  size_t write(uint8_t c) override{return write(&c,1);}
  int available() override{return 0;}int read() override{return -1;}int peek() override{return -1;}void flush() override{}
};
#if defined(MM_BOARD_M9)
#include "M9TileClient.inc"
#else
using TileClient=HTTPClient;
#endif
WiFiClientSecure* tls=nullptr;WiFiClient* plain=nullptr;TileClient* http=nullptr;bool lastSecure=true;
bool get(const char* url,Sink& sink,int& code,char* error,bool* reused=nullptr){
  bool secure=!strncmp(url,"https://",8);
  if(secure!=lastSecure){http->end();tls->stop();plain->stop();lastSecure=secure;}
#if defined(MM_BOARD_M9)
  http->prepare();
#endif
  if(!(secure?http->begin(*tls,url):http->begin(*plain,url))){strlcpy(error,"Bad URL",64);code=0;return false;}
#if defined(MM_BOARD_M9)
  http->checkPort();
#endif
  http->setUserAgent(Agent);http->setConnectTimeout(10000);http->setTimeout(strstr(url,"/interpreter?")?32000:12000);
#if defined(MM_BOARD_M9)
  if(reused)*reused=http->connected();
#endif
  code=http->GET();
#if defined(MM_BOARD_M9)
  // Idle keep-alive sockets can close between the liveness probe and GET.
  // Retry one idempotent tile request only if no response headers arrived.
  if(reused&&*reused&&(code==HTTPC_ERROR_CONNECTION_LOST||code==HTTPC_ERROR_SEND_HEADER_FAILED)){
    tls->stop();plain->stop();*reused=false;
    code=http->GET();
  }
#endif
  if(code!=200){
    if(code<0)snprintf(error,64,"%s",HTTPClient::errorToString(code).c_str());else snprintf(error,64,"HTTP %d",code);
#if defined(MM_BOARD_M9)
    if(secure&&code<0){char reason[96]={};int rc=tls->lastError(reason,sizeof(reason));
      if(rc)snprintf(error,64,"TLS %d %.44s",rc,reason);}
    // An unread error body must not leak into the next keep-alive response.
    if(code>=0){tls->stop();plain->stop();}
#endif
    http->end();if(code<0){tls->stop();plain->stop();}return false;
  }
  int length=http->getSize();
  if(length>int(sink.capacity)){
#if defined(MM_BOARD_M9)
    tls->stop();plain->stop();
#endif
    http->end();strlcpy(error,"Response too large",64);return false;
  }
#if defined(MM_BOARD_M9)
  int got=http->receive(sink);
#else
  int got=http->writeToStream(&sink);
#endif
  // Discard the socket before end() can retain a partial response.
  if(got<0||sink.overflow||(length>=0&&got!=length)){
    snprintf(error,64,"Transfer error %d",got);
    tls->stop();plain->stop();http->end();return false;
  }
  http->end();return true;
}
double number(JsonVariantConst v){return v.is<const char*>()?atof(v.as<const char*>()):v.as<double>();}
bool locateBy(const char* url,Job& j){
  Sink sink;if(!get(url,sink,j.code,j.error))return false;
  StaticJsonDocument<96> filter;filter["latitude"]=true;filter["longitude"]=true;
  DynamicJsonDocument d(512);if(deserializeJson(d,(const char*)body,sink.size,DeserializationOption::Filter(filter))){strlcpy(j.error,"Location JSON",64);return false;}
  j.lat=number(d["latitude"]);j.lon=number(d["longitude"]);
  if(!isfinite(j.lat)||!isfinite(j.lon)||fabs(j.lat)>85||fabs(j.lon)>180||(j.lat==0&&j.lon==0)){strlcpy(j.error,"No location",64);return false;}
  return true;
}
#if defined(MM_BOARD_M9)
// The body stays owned by the loop until completed(). Never forward locations to a redirect.
#include "M9CoverageResponse.inc"
const char* coverageBody=nullptr;
void uploadCoverage(){
 int code=-1;bool accepted=false;
 if(time(nullptr)>=1735689600){
  WiFiClientSecure client;HTTPClient request;
  client.setCACert(rootCertificates);client.setHandshakeTimeout(12);
  request.setTimeout(60000);request.setConnectTimeout(10000);request.setReuse(false);
  request.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);
  if(request.begin(client,"https://meshcoretel.ru/wardrive/samples")){
   request.addHeader("Content-Type","application/json");
   request.setUserAgent("MeshMesh/" MESHMM_VERSION " M9");
   code=request.POST((uint8_t*)coverageBody,strlen(coverageBody));
   if(code==200&&request.getSize()<=4096){
    Sink sink;sink.capacity=4096;
    int n=request.writeToStream(&sink);
    if(n>0&&!sink.overflow&&size_t(n)==sink.size){
     accepted=coverageAccepted(body,sink.size);
    }
   }
   request.end();
  }
 }
 coverage::completed(code,accepted);
}
#endif
void work(void*){
  tls=new WiFiClientSecure();plain=new WiFiClient();http=new TileClient();
  tls->setCACert(rootCertificates);tls->setHandshakeTimeout(15);http->setReuse(true);
  for(;;){
    ulTaskNotifyTake(pdTRUE,portMAX_DELAY);if(current()!=Busy)continue;
#if defined(MM_BOARD_M9)
    // Its own sockets and report: the loop has nothing to collect, so the worker is free again at once.
    if(job.kind==JobCoverage){uploadCoverage();setPhase(Idle);continue;}
    if(job.kind==JobSpeed){speed::run(body,BodyMax);setPhase(Idle);continue;}
#endif
    Job j=job;j.ok=false;j.code=0;j.bytes=0;j.error[0]=0;
#if defined(MM_BOARD_M9)
    j.httpMs=j.decodeMs=0;j.reused=false;
#endif
    // Certificate validity needs the date; NTP normally sets it within seconds.
    if(j.kind!=JobRender&&time(nullptr)<1735689600)strlcpy(j.error,"Clock not set",64);
#if defined(MM_BOARD_M9)
    else if(j.kind==JobQuery){
      Sink sink;sink.capacity=1536*1024;
      sink.buffer=(uint8_t*)heap_caps_malloc(sink.capacity,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
      if(!sink.buffer)strlcpy(j.error,"Region RAM",64);
      else{
        // A public instance can reject a small query while its worker queue
        // is full. Try each independent service at most once, on this task only.
        const char* const backups[]={"https://overpass.private.coffee/api/","https://overpass-api.de/api/"};
        const int suffix=queryUrl.indexOf("interpreter?data=");
        for(unsigned attempt=0;attempt<=sizeof backups/sizeof backups[0];attempt++){
          String mirror;
          if(attempt){
            if(suffix<0)break;
            mirror=String(backups[attempt-1])+queryUrl.substring(suffix);
            if(mirror.length()!=strlen(backups[attempt-1])+queryUrl.length()-suffix)break;
            tls->stop();sink.size=0;sink.overflow=false;j.error[0]=0;
          }
          j.ok=get(attempt?mirror.c_str():queryUrl.c_str(),sink,j.code,j.error);
          j.bytes+=sink.size;
          if(j.ok){
            // Some overloaded instances send XHTML or an XML runtime
            // error with status 200. Only retry these, not a local size limit.
            auto contains=[&](const char* marker){
              return std::search(sink.buffer,sink.buffer+sink.size,marker,marker+strlen(marker))!=sink.buffer+sink.size;
            };
            bool unavailable=contains("<html")||contains("<remark");
            String reason;j.ok=m9vector::parse(sink.buffer,sink.size,reason);
            if(j.ok)break;
            strlcpy(j.error,reason.c_str(),64);
            if(!unavailable)break;
          }else if(j.code>=0&&j.code<500)break; // Includes rate limits and oversized responses.
        }
        free(sink.buffer);
      }
    }else if(j.kind==JobRender){m9vector::render(j.z,j.x,j.y,pixels);j.ok=true;}
#endif
    else if(j.kind==JobTile){
      Sink sink;
#if defined(MM_BOARD_M9)
      uint32_t started=millis();
      j.ok=get(j.url,sink,j.code,j.error,&j.reused);
      j.httpMs=millis()-started;
      started=millis();
#else
      j.ok=get(j.url,sink,j.code,j.error);
#endif
      j.bytes=sink.size;
      if(j.ok){String reason;
#if defined(MM_BOARD_M9)
        if(j.z==19)j.ok=decodeTerrain(body,sink.size,pixels,reason);
        else
#endif
        j.ok=decodePngTile(body,sink.size,pixels,reason);
#if defined(MM_BOARD_M9)
        j.decodeMs=millis()-started;
#endif
        if(!j.ok)strlcpy(j.error,reason.c_str(),64);
      }
    }
    else j.ok=locateBy("https://get.geojs.io/v1/ip/geo.json",j)||locateBy("https://ipapi.co/json/",j);
    job=j;setPhase(Done);
  }
}
uint32_t workerFailedAt=0;
// 12 KB of internal RAM for the stack and 896 KB of PSRAM, kept once created. M9 starts the worker
// with its first job. After a failed allocation idle() reports busy for a while, then a job retries.
bool startWorker(String& error){
  if(worker)return true;
  pixels=(uint16_t*)heap_caps_malloc(256*256*2,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);body=(uint8_t*)heap_caps_malloc(BodyMax,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
  // Core 0 beside the Wi-Fi stack, below its priority; the loop (LoRa, UI, SD) keeps core 1.
  if(pixels&&body&&xTaskCreatePinnedToCore(work,"internet",12288,nullptr,1,&worker,0)==pdPASS)return true;
  free(pixels);free(body);pixels=nullptr;body=nullptr;worker=nullptr;
  workerFailedAt=millis();if(!workerFailedAt)workerFailedAt=UINT32_MAX;error="Internet task RAM";return false;
}
#endif
String urlFor(int z,int x,int y){String u=tileTemplate;u.replace("{z}",String(z));u.replace("{x}",String(x));u.replace("{y}",String(y));return u;}
esp_err_t scanStart(){WiFi.scanDelete();wifi_scan_config_t c={};c.show_hidden=false;c.scan_type=WIFI_SCAN_TYPE_ACTIVE;c.scan_time.active.min=100;c.scan_time.active.max=300;return esp_wifi_scan_start(&c,false);}
bool othersUseWifi(){return portalActive()||radar.active||wifiProbeActive();}
}
void Internet::begin(){
#if defined(MM_BOARD_M9)
  Preferences provider;
  if(provider.begin("mm-map",true)){yandexKey=provider.getString("ya","");provider.end();}
  hasYandex=yandexKey.length()>0;
#endif
  loadNames();Preferences p;if(p.begin("mm-wifi",true)){enabled=p.getBool("on",false)&&config.role==RoleNormal;ntpEnabled=p.getBool("ntp",false);preferred=p.getString("pref","");String t=p.getString("tiles","");strlcpy(tileTemplate,t.length()?t.c_str():DefaultTiles,sizeof tileTemplate);p.end();}
  else strlcpy(tileTemplate,DefaultTiles,sizeof tileTemplate);
  sntp_set_time_sync_notification_cb(ntpReady);ntpDue=millis()+60000;
#if !defined(MM_COMPACT)
#if defined(MM_BOARD_M9)
  // Installed at boot, before any TLS user. Until the map worker exists every caller gets internal RAM.
  if(psramFound())mbedtls_platform_set_calloc_free(tlsCalloc,heap_caps_free);
#else
  startWorker(error);
#endif
#endif
}
void Internet::load(unsigned i,String& name,String& password){Preferences p;name="";password="";if(p.begin("mm-wifi",true)){name=p.getString(("s"+String(i)).c_str(),"");password=p.getString(("p"+String(i)).c_str(),"");p.end();}}
void Internet::loadNames(){Preferences p;bool open=p.begin("mm-wifi",true);for(unsigned i=0;i<MaxSaved;i++)names[i]=open?p.getString(("s"+String(i)).c_str(),""):String();if(open)p.end();}
unsigned Internet::savedCount(){unsigned n=0;for(unsigned i=0;i<MaxSaved;i++)if(names[i].length())n=i+1;return n;}
String Internet::savedName(unsigned i){return i<MaxSaved?names[i]:String();}
bool Internet::isSaved(const String& name){for(auto& n:names)if(name.length()&&n==name)return true;return false;}
// Saved networks stay in order of use; the sixth replaces the oldest.
bool Internet::store(String* list,String* words,unsigned n){
  Preferences p;if(!p.begin("mm-wifi",false)){error="NVS unavailable";return false;}
  for(unsigned i=0;i<MaxSaved;i++){String k=String(i);if(i<n){p.putString(("s"+k).c_str(),list[i]);p.putString(("p"+k).c_str(),words[i]);}else{p.remove(("s"+k).c_str());p.remove(("p"+k).c_str());}}
  if(preferred.length())p.putString("pref",preferred);else p.remove("pref");p.end();loadNames();return true;
}
bool Internet::save(const String& name,const String& password){
  if(!name.length()||name.length()>32||password.length()>63||(password.length()&&password.length()<8)){error="SSID 1-32 bytes, password empty or 8-63";return false;}
  String list[MaxSaved],words[MaxSaved];unsigned n=0;
  for(unsigned i=0;i<MaxSaved;i++){String a,b;load(i,a,b);if(a.length()&&a!=name){list[n]=a;words[n]=b;n++;}}
  if(n==MaxSaved){for(unsigned i=1;i<n;i++){list[i-1]=list[i];words[i-1]=words[i];}n--;}
  list[n]=name;words[n]=password;n++;preferred=name;
  if(!store(list,words,n))return false;
  for(unsigned i=0;i<seenCount;i++)if(name==seen[i].ssid)seen[i].saved=true;
  error="";dirty=true;return true;
}
bool Internet::forget(const String& name){
  String list[MaxSaved],words[MaxSaved];unsigned n=0;bool found=false;
  for(unsigned i=0;i<MaxSaved;i++){String a,b;load(i,a,b);if(!a.length())continue;if(a==name){found=true;continue;}list[n]=a;words[n]=b;n++;}
  if(!found)return false;if(preferred==name)preferred="";if(!store(list,words,n))return false;
  for(unsigned i=0;i<seenCount;i++)if(name==seen[i].ssid)seen[i].saved=false;
  if(owned&&ssid==name&&(state==Online||state==Connecting)){WiFi.disconnect();ssid="";state=Scanning;startScan();}
  dirty=true;return true;
}
void Internet::setPeriodic(bool on){ntpEnabled=on;ntpDue=millis();Preferences p;if(p.begin("mm-wifi",false)){p.putBool("ntp",on);p.end();}if(!on&&temporary){sntp_stop();temporary=false;stop(true);}dirty=true;}
void Internet::setEnabled(bool on){
  enabled=on;if(on)temporary=false;Preferences p;if(p.begin("mm-wifi",false)){p.putBool("on",on);p.end();}
  if(!on&&owned)stop(true);dirty=true;
}
void Internet::rescan(){retryAt=0;if(owned&&(state==Online||state==NoNetwork))startScan();}
void Internet::connectTo(const String& name){
  if(!enabled)setEnabled(true);preferred=name;Preferences p;if(p.begin("mm-wifi",false)){p.putString("pref",name);p.end();}
  if(!owned)return; // tick() scans and picks the preferred network first
  if(scanning){esp_wifi_scan_stop();WiFi.scanDelete();scanning=false;}
  WiFi.disconnect();candidateCount=1;strlcpy(candidates[0],name.c_str(),33);candidate=0;nextCandidate();
}
void Internet::startScan(){
  if(scanning)return;
  if(scanStart()!=ESP_OK){error="Wi-Fi scan failed";if(state!=Online){state=NoNetwork;retryAt=millis()+15000;}return;}
  scanning=true;stateAt=millis();if(state!=Online)state=Scanning;dirty=true;
}
void Internet::finishScan(){
  int n=WiFi.scanComplete();scanning=false;scannedAt=millis();seenCount=0;
  for(int i=0;i<n;i++){
    String name;uint8_t security;int32_t rssi,channel;uint8_t* mac;
    if(!WiFi.getNetworkInfo(i,name,security,rssi,mac,channel)||!name.length()||name.length()>32)continue;
    int at=-1;for(unsigned k=0;k<seenCount;k++)if(name==seen[k].ssid)at=k;
    if(at>=0){if(rssi>seen[at].rssi)seen[at].rssi=rssi;continue;}
    if(seenCount<MaxSeen){Seen& s=seen[seenCount++];strlcpy(s.ssid,name.c_str(),sizeof s.ssid);s.rssi=constrain(rssi,-127,0);s.open=security==WIFI_AUTH_OPEN;s.saved=isSaved(name);}
  }
  WiFi.scanDelete();
  for(unsigned i=1;i<seenCount;i++)for(unsigned j=i;j>0&&seen[j].rssi>seen[j-1].rssi;j--){Seen t=seen[j];seen[j]=seen[j-1];seen[j-1]=t;}
  dirty=true;
  if(state==Online)return;
  // Saved networks in range, strongest first, the last used one ahead of the rest.
  candidateCount=0;candidate=0;
  for(unsigned i=0;i<seenCount&&candidateCount<MaxSaved;i++)if(seen[i].saved&&preferred==seen[i].ssid)strlcpy(candidates[candidateCount++],seen[i].ssid,33);
  for(unsigned i=0;i<seenCount&&candidateCount<MaxSaved;i++)if(seen[i].saved&&preferred!=seen[i].ssid)strlcpy(candidates[candidateCount++],seen[i].ssid,33);
  if(candidateCount)nextCandidate();else{state=NoNetwork;retryAt=millis()+30000;if(savedCount())error="No saved network in range";}
}
void Internet::nextCandidate(){
  if(candidate>=candidateCount){state=NoNetwork;retryAt=millis()+30000;dirty=true;return;}
  String name,password;for(unsigned i=0;i<MaxSaved;i++){load(i,name,password);if(name==candidates[candidate])break;name="";}
  candidate++;if(!name.length()){nextCandidate();return;}
  ssid=name;WiFi.begin(name.c_str(),password.length()?password.c_str():nullptr);state=Connecting;stateAt=millis();dirty=true;
}
void Internet::stop(bool radioOff){
  if(scanning){esp_wifi_scan_stop();WiFi.scanDelete();scanning=false;}
  WiFi.disconnect();if(radioOff&&!othersUseWifi())WiFi.mode(WIFI_OFF);
  owned=false;ssid="";state=enabled?Paused:Off;dirty=true;
}
void Internet::yieldRadio(){if(owned){stop(false);state=Paused;}if(temporary){sntp_stop();temporary=false;ntpDue=millis()+60000;}}
void Internet::tick(){
  uint32_t now=millis();
  if(ntpReceived){uint32_t stamp=ntpReceived;ntpReceived=0;timeSynced=hardware.setUtc(stamp,"NTP",true);if(timeSynced){ntpFailures=0;ntpDue=now+3600000;}dirty=true;}
  if(temporary&&(timeSynced||hardware.clockAge()<3600000||now-temporaryAt>=45000||!ntpEnabled)){bool success=timeSynced||hardware.clockAge()<3600000;temporary=false;sntp_stop();stop(true);if(!success){ntpFailures=min<unsigned>(ntpFailures+1,4);ntpDue=now+min<uint32_t>(3600000u,300000u<<ntpFailures);error="NTP connection/sync timed out";}return;}
  if(!enabled&&!temporary){
    if(!ntpEnabled||!savedCount()||int32_t(now-ntpDue)<0||hardware.clockAge()<3600000||othersUseWifi()){if(owned)stop(true);if(state!=Off){state=Off;dirty=true;}return;}
    temporary=true;temporaryAt=now;timeSynced=false;
  }
  if(othersUseWifi()){if(owned){owned=false;scanning=false;ssid="";}if(state!=Paused){state=Paused;dirty=true;}return;}
  if(!owned){
    people::releaseWifi();
#if defined(MM_BOARD_M9)
    // Reserve the task stack before Wi-Fi fragments internal RAM. NTP-only wakeups do not need it.
    if(!temporary&&!worker&&idle())startWorker(error);
#endif
    if(!WiFi.mode(WIFI_STA)){error="Wi-Fi start failed";return;}
    WiFi.setSleep(true); // required with BLE on ESP32-S3; see AGENTS.md
    owned=true;state=Scanning;
#if defined(MM_BOARD_M9)
    if(worker||temporary)
#endif
      error="";
    startScan();return;
  }
  if(scanning){
    if(WiFiGenericClass::getStatusBits()&WIFI_SCAN_DONE_BIT)finishScan();
    else if(now-stateAt>8000){esp_wifi_scan_stop();WiFi.scanDelete();scanning=false;if(state!=Online){state=NoNetwork;retryAt=now+15000;error="Wi-Fi scan timed out";}}
    return;
  }
  wl_status_t link=WiFi.status();
  if(state==Scanning||(state==NoNetwork&&int32_t(now-retryAt)>=0))startScan();
  else if(state==Connecting){
    if(link==WL_CONNECTED){state=Online;lostAt=0;error="";timeSynced=false;dirty=true;
      configTime(0,0,"pool.ntp.org","time.google.com","time.cloudflare.com");}
    else if(link==WL_CONNECT_FAILED||now-stateAt>20000){error=link==WL_CONNECT_FAILED?"Wrong password or refused: "+ssid:"No answer from "+ssid;WiFi.disconnect();ssid="";nextCandidate();}
  }
  else if(state==Online){
    if(link==WL_CONNECTED)lostAt=0;
    else if(!lostAt)lostAt=now;
    else if(now-lostAt>15000){error="Connection lost";ssid="";state=Scanning;dirty=true;WiFi.disconnect();startScan();}

  }
}
#if !defined(MM_COMPACT)
bool Internet::idle(){
#if defined(MM_BOARD_M9)
  // Not created yet: ready for a first job.
  if(!worker)return !workerFailedAt||millis()-workerFailedAt>=30000;
#endif
  return worker&&current()==Idle;
}
bool Internet::backingOff(){return int32_t(millis()-backoffUntil)<0;}
bool Internet::fetchTile(int z,int x,int y){
  if(!online()||!idle()||backingOff())return false;
  String url=urlFor(z,x,y);
#if defined(MM_BOARD_M9)
  if(z==19)url="https://elevation-tiles-prod.s3.amazonaws.com/terrarium/12/"+String(x)+"/"+String(y)+".png";
  else if(style>=3 && style<=5){
    if(!hasYandex)return false;
    url=String("https://tiles.api-maps.yandex.ru/v1/tiles/?lang=ru_RU&l=map&projection=web_mercator&maptype=")
       +(style==4?"driving":style==5?"transit":"map")+"&z="+String(z)+"&x="+String(x)+"&y="+String(y)+"&apikey="+yandexKey;
  }
#endif
  if(!url.length()||url.length()>=sizeof job.url||!startWorker(error))return false;
  job.kind=JobTile;job.z=z;job.x=x;job.y=y;strlcpy(job.url,url.c_str(),sizeof job.url);setPhase(Busy);xTaskNotifyGive(worker);return true;
}
#if defined(MM_BOARD_M9)
bool Internet::setYandex(const String& key){
  if(key.length()>64)return false;
  for(char c:key)if(!isalnum(c)&&c!='-'&&c!='_')return false;
  Preferences p;if(!p.begin("mm-map",false))return false;
  bool saved=key.length()?p.putString("ya",key)==key.length():p.remove("ya");
  p.end();if(saved){yandexKey=key;hasYandex=key.length()>0;}return saved;
}
bool Internet::queryVector(const String& url){
  if(!online()||!idle()||backingOff()||!url.length()||!startWorker(error))return false;
  queryUrl=url;if(queryUrl.length()!=url.length())return false;
  job.kind=JobQuery;setPhase(Busy);xTaskNotifyGive(worker);return true;
}
bool Internet::renderVector(int z,int x,int y){
  if(!idle()||!startWorker(error))return false;
  job.kind=JobRender;job.z=z;job.x=x;job.y=y;setPhase(Busy);xTaskNotifyGive(worker);return true;
}
bool Internet::sendCoverage(const char* payload){
  if(!online()||!idle()||!startWorker(error))return false;
  coverageBody=payload;job.kind=JobCoverage;setPhase(Busy);xTaskNotifyGive(worker);return true;
}
bool Internet::speedTest(){
  if(!online()||!idle()||!startWorker(error))return false;
  job.kind=JobSpeed;setPhase(Busy);xTaskNotifyGive(worker);return true;
}
const char* Internet::roots(){return rootCertificates;}
const uint16_t* Internet::exchange(uint16_t*& tile){
  if(current()==Done)std::swap(pixels,tile);
  return tile;
}
#endif
bool Internet::locate(){if(!online()||!idle()||!startWorker(error))return false;job.kind=JobLocate;setPhase(Busy);xTaskNotifyGive(worker);return true;}
Internet::Result Internet::result(int& z,int& x,int& y,const uint16_t*& out,double& lat,double& lon){
  if(!worker||current()!=Done)return None;
  z=job.z;x=job.x;y=job.y;out=pixels;lat=job.lat;lon=job.lon;bytes+=job.bytes;
  if(job.ok)error="";
  if(!job.ok){error=job.error;if(job.code==403||job.code==418||job.code==429)backoffUntil=millis()+120000;}
  if(job.kind==JobQuery)return job.ok?VectorOk:VectorFailed;
  if(job.kind==JobRender)return job.ok?RenderOk:VectorFailed;
  if(job.kind==JobLocate)return job.ok?Located:LocateFailed;
#if defined(MM_BOARD_M9)
  tileHttpMs=job.httpMs;tileDecodeMs=job.decodeMs;tileBytes=job.bytes;
  tileHttpCode=job.code;tileReused=job.reused;
#endif
  if(job.ok)tiles++;else tileErrors++;return job.ok?TileOk:TileFailed;
}
void Internet::release(){if(current()==Done)setPhase(Idle);}
#else
bool Internet::idle(){return false;}bool Internet::backingOff(){return false;}bool Internet::fetchTile(int,int,int){return false;}bool Internet::locate(){return false;}Internet::Result Internet::result(int&,int&,int&,const uint16_t*&,double&,double&){return None;}void Internet::release(){}
#endif
String Internet::tileUrl(){return tileTemplate;}
bool Internet::setTileUrl(const String& value){
  String v=value=="default"?String(DefaultTiles):value;
  if(v.length()>=sizeof tileTemplate||!(v.startsWith("https://")||v.startsWith("http://"))||v.indexOf("{z}")<0||v.indexOf("{x}")<0||v.indexOf("{y}")<0||!idle())return false;
  strlcpy(tileTemplate,v.c_str(),sizeof tileTemplate);Preferences p;if(p.begin("mm-wifi",false)){if(v==DefaultTiles)p.remove("tiles");else p.putString("tiles",v);p.end();}return true;
}
String Internet::address(){return online()?WiFi.localIP().toString():String();}
String Internet::stateText(){
  switch(state){
  case Off:return tr("Off","Выключен");
  case Paused:return portalActive()?tr("Paused: access point on","Пауза: включена точка доступа"):radar.active?tr("Paused: radar open","Пауза: открыт радар"):tr("Paused","Пауза");
  case Scanning:return tr("Scanning...","Поиск сетей...");
  case Connecting:return tr("Connecting: ","Подключение: ")+ssid;
  case Online:return ssid+" · "+WiFi.localIP().toString();
  default:return savedCount()?tr("No saved network in range","Сохранённых сетей рядом нет"):tr("Choose a network","Выберите сеть");
  }
}
// No passwords and no names of other people's networks: only the saved ones.
String Internet::info(){
  static const char* names[]={"off","no_network","scanning","connecting","online","paused"};
  DynamicJsonDocument d(1536);d["enabled"]=enabled;d["state"]=names[state];d["online"]=online();d["ssid"]=ssid;d["error"]=error;
  if(online()){d["ip"]=WiFi.localIP().toString();d["rssi"]=WiFi.RSSI();}
  d["time_synced"]=timeSynced;d["clock_source"]=hardware.clockSource;d["visible"]=seenCount;d["scan_age"]=scannedAt?int32_t((millis()-scannedAt)/1000):-1;
  JsonArray a=d.createNestedArray("saved");for(unsigned i=0;i<MaxSaved;i++){String n=savedName(i);if(!n.length())continue;JsonObject o=a.createNestedObject();o["ssid"]=n;bool inRange=false;for(unsigned k=0;k<seenCount;k++)if(n==seen[k].ssid)inRange=true;o["in_range"]=inRange;}
  d["ntp_enabled"]=ntpEnabled;d["ntp_active"]=temporary;d["ntp_retry_seconds"]=int32_t(ntpDue-millis())>0?(ntpDue-millis())/1000:0;d["clock_age_seconds"]=hardware.clockAge()/1000;
  d["preferred"]=preferred;
#if !defined(MM_COMPACT)
  d["tile_url"]=tileTemplate;d["tiles"]=tiles;d["tile_errors"]=tileErrors;d["bytes"]=bytes;d["worker"]=worker!=nullptr;d["busy"]=worker&&current()!=Idle;d["backoff"]=backingOff();
#endif
  d["heap"]=ESP.getFreeHeap();d["heap_min_block"]=heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT);
  String s;serializeJson(d,s);return s;
}
String Internet::command(const String& line){
  if(line=="internet"||line=="internet info")return info();
#if defined(MM_BOARD_M9)
  if(line=="internet speed"){char text[320];speed::json(text,sizeof text);return text;} // read only: the test starts on the screen
#endif
  if(line=="internet ntp on"||line=="internet ntp off"){setPeriodic(line.endsWith("on"));return "OK periodic NTP set";}
  if(line=="internet on"){setEnabled(true);return "OK internet on";}
  if(line=="internet off"){setEnabled(false);return "OK internet off";}
  if(line=="internet scan"){if(!enabled)return "ERR internet off";rescan();return "OK scan requested";}
  if(line.startsWith("internet save ")){StaticJsonDocument<256>d;if(deserializeJson(d,line.substring(14))||!d["ssid"].is<const char*>())return "ERR internet save JSON";return save(d["ssid"],d["password"]|"")?"OK network saved":"ERR "+error;}
  if(line.startsWith("internet add ")){StaticJsonDocument<256>d;if(deserializeJson(d,line.substring(13))||!d["ssid"].is<const char*>())return "ERR internet add JSON";
    String name=d["ssid"].as<String>(),password=d["password"]|"";if(!save(name,password))return "ERR "+error;connectTo(name);return "OK network saved";}
  if(line.startsWith("internet forget "))return forget(line.substring(16))?"OK network forgotten":"ERR network not saved";
  if(line.startsWith("internet connect ")){String name=line.substring(17);if(!isSaved(name))return "ERR network not saved";connectTo(name);return "OK connecting";}
  if(line.startsWith("internet tiles "))return setTileUrl(line.substring(15))?"OK tile server set":"ERR tile URL: http(s) with {z} {x} {y}, worker idle";
  return "ERR internet: info|on|off|scan|add {json}|forget SSID|connect SSID|tiles URL|default";
}
#endif
