#include "App.h"
#include "M9Json.h"
#include "M9Storage.h"
#include "Pet.h"
#include "Dice.h"
#include "MeshRadio.h"
#include "BleDiagnostics.h"
#include "Maps.h"
#include "M9Share.h"
#include <memory>
#include "Hardware.h"
#include "Power.h"
#include "Navigation.h"
#include "PortalWeb.h" // made at build time by tools/pio_web.py
#include "WifiDiagnostics.h"
#include "Radar.h"
#include "Internet.h"
#include "People.h"
#include "Wardrive.h"
#include "ChessNet.h"
#include "Duel.h"
#include "ChessTour.h"
#include "Companion.h"
#include "HistoryReply.h"
#include "HistoryStorage.h"
#include <WiFi.h>
#include <WebServer.h>
#include <NimBLEDevice.h>
#include <freertos/queue.h>
#include <bootloader_random.h>
#include <mbedtls/base64.h>
#include "nimble/porting/nimble/include/os/os_mbuf.h"

namespace {
WebServer server(80);
bool wifiOn=false,bluetoothOn=false;
// The page is served on the access point and, while the Wi-Fi client is online, on the home network.
bool serving=false;
String password;
uint32_t pinCode=123456;
NimBLECharacteristic* bleTx=nullptr;
QueueHandle_t commands=nullptr;
String bleResponse;
unsigned bleOffset=0;
// "messages" goes out from a snapshot in small blocks (HistoryReply), as over USB and on the nRF52: the whole
// history as one string (and its copy) did not fit the heap of boards without PSRAM (Heltec V3, BLE + radar).
std::unique_ptr<HistoryReply> bleHistory;
uint32_t nextNotification=0;
#if defined(MM_BOARD_M9)
std::unique_ptr<archive::ArchiveReply> bleArchive; // "archive ...": here and over USB only, never /api/command
#endif
bool bleStreaming(){
#if defined(MM_BOARD_M9)
  if(bleArchive)return true;
#endif
  return bool(bleHistory);
}
void bleStreamStop(){
  bleHistory.reset();
#if defined(MM_BOARD_M9)
  bleArchive.reset();
#endif
}
// One notification of a streamed reply. false: the end; a reply that broke off is followed by an error line.
template<class Reply> bool bleStream(Reply& reply,unsigned room){
  size_t size=0;const uint8_t* bytes=reply.peek(size);
  if(size){size=min(size_t(room),size);bleTx->notify(bytes,size);reply.advance(size);nextNotification=millis()+(size>20?8:15);}
  if(!reply.finished())return true;
  if(!reply.okay()){bleResponse="\nERR history stream\n";bleOffset=0;}
  return false;
}
struct BleCommand {char text[256];};
// MeshCore companion apps: the Nordic UART service of stock MeshCore, one frame per write and notification.
const char* const NusService="6E400001-B5A3-F393-E0A9-E50E24DCCA9E";
NimBLECharacteristic* appTx=nullptr;
QueueHandle_t appFrames=nullptr;
struct AppFrame {uint8_t length;uint8_t data[companion::MaxFrame];};
uint32_t nextAppNotification=0;
// The web radar page holds the radar while it polls; the screen may hold it too (uiRadarPage).
bool webRadar=false;uint32_t webRadarAt=0;
bool wifiOffPending=false; // the web page turns the access point off after its reply is sent
void webRadarRelease(){if(!webRadar)return;webRadar=false;if(!uiRadarPage()&&!wardrive::holdsRadar())radar.close();}
int radarIndex(uint32_t ref,const String& kind){const char* kinds[]={"wifi","ble","lora"};for(unsigned i=0;i<radar.count;i++)if(Radar::placement(radar.targets[i])==ref&&kind==kinds[radar.targets[i].kind])return i;return -1;}
String radarAction(JsonObjectConst v){
  String action=v["action"]|"";
  if(action=="close"){webRadarRelease();return "OK radar released";}
  if(!radar.active)return "ERR radar is not open";
  if(action=="track"){int i=radarIndex(v["ref"]|0u,v["kind"]|"");if(i<0||!radar.track(i))return "ERR signal is gone";return "OK homing";}
  if(action=="untrack"){radar.untrack();return "OK homing stopped";}
  if(action=="peak"){radar.resetPeak();return "OK peak reset";}
  if(action=="csi"){String role=v["role"]|"";if(role!="off"&&role!="beacon"&&role!="sensor")return "ERR CSI role off|beacon|sensor";radar.setCsi(role=="beacon"?Radar::CsiBeacon:role=="sensor"?Radar::CsiSensor:Radar::CsiOff);return "OK CSI "+role;}
  if(action=="calibrate"){if(!radar.beaconHeard())return "ERR needs a heard beacon";radar.calibrate();return "OK calibrating 10 s";}
  return "ERR radar action";
}
bool authorized() {
  if(server.authenticate("meshmesh",password.c_str()))return true;
  server.send(401,"text/plain","Authentication required");return false;
}
#if defined(MM_BOARD_M9)
#include "M9FilesHttp.inc"
#endif
void answer(const String& value,bool success=true) {server.send(success?200:400,"application/json",value);}
#if defined(MM_BOARD_M9)
struct MapChunk {uint8_t* data=(uint8_t*)malloc(2048);MapChunk()=default;MapChunk(const MapChunk&)=delete;~MapChunk(){free(data);}bool ok()const{return data;}}; // PSRAM, not the loop stack
// The page's routes in one handler. WebServer::on() makes three or four small allocations per route, all in internal
// RAM and also while Wi-Fi is off; here a route is a row of a PSRAM table.
class Routes:public RequestHandler {
 static constexpr unsigned Max=64;
 struct Route {const char* path;HTTPMethod method;void(*run)();};
 struct Table {Route rows[Max];};
 Table& table=m9Storage<Table>();unsigned count=0;
 const Route* find(HTTPMethod method,const String& uri) const {
  for(unsigned i=0;i<count;i++)if(table.rows[i].method==method&&uri==table.rows[i].path)return &table.rows[i];
  return nullptr;
 }
 // "/i18n/<lang>.js"
 static const PortalLang* dictionary(const String& uri){
  if(!uri.startsWith("/i18n/")||!uri.endsWith(".js"))return nullptr;
  for(const PortalLang& l:portalLangs){size_t n=strlen(l.code);if(uri.length()==n+9&&!strncmp(uri.c_str()+6,l.code,n))return &l;}
  return nullptr;
 }
 public:
  void on(const char* path,HTTPMethod method,void(*run)()){if(count==Max)abort();table.rows[count++]={path,method,run};} // paths are literals
  bool canHandle(HTTPMethod method,String uri) override {return find(method,uri)||(method==HTTP_GET&&dictionary(uri));}
  bool handle(WebServer&,HTTPMethod method,String uri) override {
    if(const Route* r=find(method,uri)){r->run();return true;}
    const PortalLang* l=method==HTTP_GET?dictionary(uri):nullptr;if(!l)return false;
    server.sendHeader("Content-Encoding","gzip");server.sendHeader("Cache-Control","no-cache");
    server.send_P(200,"application/javascript; charset=utf-8",(PGM_P)l->data,l->size);return true;
  }
} routes;
#else
WebServer& routes=server;
struct MapChunk {uint8_t data[2048];bool ok()const{return true;}};
#endif
// Do not leave an incoming command waiting behind a keyboard or screen-off timer.
template<class T> void postBle(QueueHandle_t queue,const T& item){
  if(xQueueSend(queue,&item,0)==pdTRUE){
#if defined(MM_BOARD_M9)
    powerBleNotify();
#endif
  }
}
class BleCallbacks:public NimBLECharacteristicCallbacks {
 void onWrite(NimBLECharacteristic* c) override {
   auto value=c->getValue();if(value.size()>255 || !commands)return;
   BleCommand command{};memcpy(command.text,value.data(),value.size());postBle(commands,command);
 }
};
BleCallbacks bleCallbacks;
class AppCallbacks:public NimBLECharacteristicCallbacks {
 void onWrite(NimBLECharacteristic* c) override {
   auto value=c->getValue();if(!value.size()||value.size()>companion::MaxFrame||!appFrames)return;
   AppFrame frame{};frame.length=value.size();memcpy(frame.data,value.data(),value.size());postBle(appFrames,frame);
 }
};
AppCallbacks appCallbacks;
// M9 uses the same Nordic UART advert as stock ESP32 MeshCore for the
// MeshCore One picker. MeshMesh checks its own service after connecting.
// Other boards keep the MM marker for previously installed Android apps.
void advertise(){
  String name=bleName();NimBLEDevice::setDeviceName(name.c_str());
  NimBLEAdvertisementData adv,scan;adv.setFlags(BLE_HS_ADV_F_DISC_GEN|BLE_HS_ADV_F_BREDR_UNSUP);
  adv.setCompleteServices(NimBLEUUID(NusService));
  auto* a=NimBLEDevice::getAdvertising();
#if defined(MM_BOARD_M9)
  adv.setPreferredParams(0x20,0x40);
  scan.setName(name.c_str());scan.addTxPower();
  a->setMinInterval(0x20);a->setMaxInterval(0x40);
#else
  adv.setManufacturerData(std::string("\xff\xffMM",4));scan.setName(name.c_str());
#endif
  a->setAdvertisementData(adv);a->setScanResponseData(scan);
}
}
#if defined(MM_BOARD_M9)
String m9share::usb(String body){
 if(!usbReady())return "{\"error\":\"open_files\"}";
 int status;return fileHttp::request(std::move(body),status,true);
}
#endif
String bleName(){
  // The scan response holds 31 bytes: TX power takes 3, the name header 2, "MeshCore-" with the space and 4 hex
  // digits of the node key 14, leaving 12 for the node name; boards with the same name differ by the digits.
#if defined(MM_BOARD_M9)
  constexpr unsigned maxName=12;
#else
  constexpr unsigned maxName=15;
#endif
  String name=config.name;while(name.length()>maxName){unsigned cut=name.length()-1;while(cut&&(uint8_t(name[cut])&0xc0)==0x80)cut--;name.remove(cut);}
  return "MeshCore-"+name+" "+meshRadio.idText(meshRadio.nodeId).substring(0,4);
}
bool webRadarActive() {return webRadar;}
// The page's radar over USB or BLE (the Android app): the same hold, JSON and actions as /api/radar.
// Unlike the diagnostic "radar", it carries network and device names, as the web page does.
String webRadarCommand(const String& line){
  if(line=="radar web"){if(!radar.active)radar.open();webRadar=true;webRadarAt=millis();return radar.webJson();}
  StaticJsonDocument<256>d;if(deserializeJson(d,line.substring(9))||!d.is<JsonObject>())return "ERR radar do {JSON}";
  if(webRadar)webRadarAt=millis();return radarAction(d.as<JsonObjectConst>());
}
bool portalActive() {return wifiOn;}String portalPassword() {return password;}
bool bleActive() {return bluetoothOn;}
#if defined(MM_BOARD_M9)
unsigned bleFreeBuffers(){return bluetoothOn?os_msys_num_free():0;}
bool bleTransferPending(){
  return (commands&&uxQueueMessagesWaiting(commands))||(appFrames&&uxQueueMessagesWaiting(appFrames))||
         bleResponse.length()||bleStreaming()||companion::pendingFrames();
}
#endif
uint32_t blePin() {return pinCode;}
String connectionCredentials() {
  RequestJson<512> d;d["wifi"]=wifiOn;d["ssid"]="MM-"+meshRadio.idText(meshRadio.nodeId).substring(6);
  d["password"]=password;d["ip"]="192.168.4.1";if(internet.online())d["lan_ip"]=internet.address();d["ble"]=bluetoothOn;
  d["ble_name"]=bleName();d["pin"]=pinCode;
  if(bluetoothOn)d["ble_address"]=NimBLEDevice::getAddress().toString().c_str();
  String result;serializeJson(d,result);return result;
}
void portalBegin() {
#if defined(MM_BOARD_M9)
  fileHttp::routes();
#endif
  uint8_t entropy[12];bootloader_random_enable();esp_fill_random(entropy,sizeof(entropy));bootloader_random_disable();
  const char alphabet[]="ABCDEFGHJKLMNPQRSTUVWXYZ23456789";
  for(int i=0;i<12;i++) password+=alphabet[entropy[i]%32];pinCode=config.blePin;
#if defined(MM_BOARD_M9)
  server.addHandler(&routes);
#endif
  // The page and its dictionaries (i18n/<lang>.js), kept compressed in flash and sent as they are.
  routes.on("/",HTTP_GET,[]{server.sendHeader("Content-Encoding","gzip");server.send_P(200,"text/html; charset=utf-8",(PGM_P)portalPage,portalPageSize);});
  routes.on("/networks.json",HTTP_GET,[]{server.sendHeader("Content-Encoding","gzip");server.sendHeader("Cache-Control","no-cache");server.send_P(200,"application/json",(PGM_P)portalNetworks,sizeof(portalNetworks));}); // the catalogue of web/index.html renderNet
  routes.on("/i18n/keys.js",HTTP_GET,[]{server.sendHeader("Content-Encoding","gzip");server.sendHeader("Cache-Control","no-cache");server.send_P(200,"application/javascript; charset=utf-8",(PGM_P)portalKeys,sizeof(portalKeys));}); // the keys of every dictionary (tools/pio_web.py)
#if !defined(MM_BOARD_M9)
  for(const PortalLang& l:portalLangs){const PortalLang* p=&l;server.on(String("/i18n/")+l.code+".js",HTTP_GET,[p]{server.sendHeader("Content-Encoding","gzip");server.sendHeader("Cache-Control","no-cache");server.send_P(200,"application/javascript; charset=utf-8",(PGM_P)p->data,p->size);});}
#endif
  routes.on("/api/clock",HTTP_GET,[]{if(authorized())answer(hardware.clockInfo());});
  routes.on("/api/status",HTTP_GET,[]{if(authorized())answer(statusJson());});
  routes.on("/api/nodes",HTTP_GET,[]{if(authorized())answer(nodesJson());});
  routes.on("/api/navigation",HTTP_GET,[]{if(authorized())answer(navigation.info());});
  routes.on("/api/maps/areas",HTTP_GET,[]{if(authorized())answer(maps.areas());});
  routes.on("/api/maps",HTTP_GET,[]{if(authorized())answer(maps.info());});
  routes.on("/api/maps/chunk",HTTP_POST,[]{if(!authorized())return;DynamicJsonDocument d(4096);if(deserializeJson(d,server.arg("plain"))||!d["data"].is<const char*>()){answer("ERR map chunk JSON",false);return;}String encoded=d["data"];MapChunk bytes;size_t n=0;if(!bytes.ok()||mbedtls_base64_decode(bytes.data,2048,&n,(const uint8_t*)encoded.c_str(),encoded.length())){answer("ERR map base64",false);return;}bool ok=maps.uploadChunk(bytes.data,n);answer(ok?"OK map chunk":"ERR "+maps.error,ok);});
  routes.on("/api/maps/tile",HTTP_GET,[]{if(!authorized())return;if(!server.hasArg("z")||!server.hasArg("x")||!server.hasArg("y")){answer("ERR tile coordinates",false);return;}File f=maps.openTile(server.arg("z").toInt(),server.arg("x").toInt(),server.arg("y").toInt());if(!f){server.send(404,"text/plain","Map tile not saved");return;}server.streamFile(f,"application/octet-stream");f.close();});
  routes.on("/api/connections",HTTP_GET,[]{if(authorized())answer(connectionCredentials());});
  routes.on("/api/radar",HTTP_GET,[]{if(!authorized())return;if(server.arg("open")=="1"){if(!radar.active)radar.open();webRadar=true;webRadarAt=millis();}answer(radar.webJson());});
  routes.on("/api/radar",HTTP_POST,[]{if(!authorized())return;StaticJsonDocument<256>d;if(deserializeJson(d,server.arg("plain"))||!d.is<JsonObject>()){answer("Invalid JSON",false);return;}if(webRadar)webRadarAt=millis();String reply=radarAction(d.as<JsonObjectConst>());answer(reply,reply.startsWith("OK"));});
  // Chess: the list with the latest news, or one game (?id=3F2A); moves go through /api/command.
  routes.on("/api/pet",HTTP_GET,[]{if(authorized())answer(creature.json());}); // actions through /api/command ("pet ...")
  routes.on("/api/dice",HTTP_GET,[]{if(authorized())answer(dicer.json());}); // actions through /api/command ("dice ...")
  routes.on("/api/tour",HTTP_GET,[]{if(!authorized())return;answer(tour::net.json());});
  routes.on("/api/duel",HTTP_GET,[]{if(!authorized())return;if(!server.hasArg("id")){answer(duels.json());return;}String r=duels.command("duel show "+server.arg("id"));answer(r,!r.startsWith("ERR"));}); // checkers and sea battle; actions through /api/command ("duel ...")
  routes.on("/api/chess",HTTP_GET,[]{if(!authorized())return;if(server.hasArg("rating")){answer(chessNet.command("chess rating"));return;}if(!server.hasArg("id")){answer(chessNet.web());return;}char* e=nullptr;unsigned long id=strtoul(server.arg("id").c_str(),&e,16);ChessMatch* m=id&&e&&!*e?chessNet.find(uint16_t(id)):nullptr;if(!m){answer("Unknown game",false);return;}answer(chessNet.detail(*m));});
  // Channels: the private keys only over the access point, as /api/key (the home network carries plain HTTP).
  routes.on("/api/channels",HTTP_GET,[]{if(authorized())answer(channelsJson(wifiOn));});
  routes.on("/api/channels",HTTP_POST,[]{if(!authorized())return;RequestJson<512> d;if(deserializeJson(d,server.arg("plain"))||!d.is<JsonObject>()){answer("Invalid JSON",false);return;}String reply=channelCommand(d.as<JsonObjectConst>());answer(reply,!reply.startsWith("ERR"));});
  routes.on("/api/groupmap",HTTP_GET,[]{if(authorized())answer(executeCommand("groupmap "+String(server.arg("from").toInt())));});
  routes.on("/api/wardrive",HTTP_GET,[]{if(authorized())answer(executeCommand("wardrive"));});
  routes.on("/api/wardrive",HTTP_POST,[]{if(authorized()){String reply=executeCommand("wardrive do "+server.arg("plain"));answer(reply,!reply.startsWith("ERR"));}});
  routes.on("/api/wardrive/log",HTTP_GET,[]{if(authorized()){String reply=executeCommand("wardrive log "+server.arg("kind")+" "+String(server.arg("from").toInt()));answer(reply,!reply.startsWith("ERR"));}});
  routes.on("/api/people",HTTP_GET,[]{if(authorized())server.send(200,"application/json",executeCommand("people"));});
  routes.on("/api/people",HTTP_POST,[]{if(authorized()){String reply=executeCommand("people do "+server.arg("plain"));server.send(reply.startsWith("ERR")?400:200,"text/plain",reply);}});
  routes.on("/api/quick",HTTP_GET,[]{if(authorized())answer(executeCommand("quick"));});
  routes.on("/api/quick",HTTP_POST,[]{if(authorized()){String reply=executeCommand("quick do "+server.arg("plain"));answer(reply,!reply.startsWith("ERR"));}});
  routes.on("/api/messages",HTTP_GET,[]{if(!authorized())return;HistoryReply h;if(!h.begin()){server.send(503,"text/plain","ERR history snapshot memory");return;}
    server.setContentLength(CONTENT_LENGTH_UNKNOWN);server.send(200,"application/json","");
    for(size_t n=0;;){const uint8_t* b=h.peek(n);if(!b||!n)break;server.sendContent((const char*)b,n);h.advance(n);}server.sendContent("");});
  routes.on("/api/config",HTTP_GET,[]{if(authorized())answer(configJson());});
  // The private key only over the access point: on the home network the page is plain HTTP.
  routes.on("/api/key",HTTP_GET,[]{if(!authorized())return;if(!wifiOn){answer("ERR the key is given out on the device access point only",false);return;}answer(configJson(true));});
  routes.on("/api/config",HTTP_POST,[]{if(!authorized())return;RequestJson<2048> d;if(deserializeJson(d,server.arg("plain"))||!d.is<JsonObject>()){answer("Invalid JSON",false);return;}String reply=applySettings(d.as<JsonObjectConst>());answer(reply,reply.startsWith("OK"));});
  // Commands can enter SD/FAT while the WebServer call chain is on the loop stack.
  routes.on("/api/command",HTTP_POST,[]{if(!authorized())return;DynamicJsonDocument d(2048);if(deserializeJson(d,server.arg("plain"))||!d["command"].is<const char*>()){answer("Invalid command",false);return;}if(d["command"]=="wifi"){wifiOffPending=true;answer("OK Wi-Fi off after this reply");return;}String line=d["command"].as<String>();line.trim();if(!wifiOn&&line.startsWith("identity")){answer("ERR the key is given out on the device access point only",false);return;}String reply=executeCommand(d["command"].as<String>());answer(reply,!reply.startsWith("ERR"));});
  routes.on("/api/send",HTTP_POST,[]{if(!authorized())return;RequestJson<1024> d;if(deserializeJson(d,server.arg("plain"))||!d["text"].is<const char*>()||!d["to"].is<const char*>()){answer("Invalid message",false);return;}String reply=executeCommand("send "+d["to"].as<String>()+" "+d["text"].as<String>());answer(reply,reply.startsWith("OK"));});
  server.onNotFound([]{server.send(404,"text/plain","Not found");});
}
void portalToggle() {
  if(wifiProbeActive()){meshRadio.event="Wi-Fi probe busy";meshRadio.dirty=true;return;}
  radar.release(); // the radar stops its Wi-Fi use (sweeps, homing, CSI beacon on the access point)
  if(wifiOn) {server.stop();serving=false;WiFi.softAPdisconnect(true);WiFi.mode(WIFI_OFF);wifiOn=false;webRadarRelease();meshRadio.event="Wi-Fi off";}
  else {
    server.stop();serving=false; // portalTick starts it again on the access point
    people::releaseWifi();internet.yieldRadio(); // the Wi-Fi client resumes when the access point is off
    String ssid="MM-"+meshRadio.idText(meshRadio.nodeId).substring(6);WiFi.mode(WIFI_AP);
    wifiOn=WiFi.softAP(ssid.c_str(),password.c_str(),1,false,2);meshRadio.event=wifiOn?"Wi-Fi: 192.168.4.1":"Wi-Fi failed";
  }
  meshRadio.dirty=true;
}
void bleRename(){if(!bluetoothOn)return;auto* a=NimBLEDevice::getAdvertising();a->stop();advertise();a->start();}
void bleToggle() {
  if(bleProbeActive()) {meshRadio.event="BLE probe busy";meshRadio.dirty=true;return;}
  radar.releaseBle(); // stops the radar scan; it scans on the stack again next tick
  // The Bluetooth controller starts once per boot and is never deinitialised: a deinit and a later
  // init left Wi-Fi CSI data frozen until reboot (ESP32-S3, IDF 4.4). "Off" means no advertising,
  // no connections and no service commands.
  NimBLEServer* b=NimBLEDevice::getInitialized()?NimBLEDevice::getServer():nullptr;
  if(bluetoothOn) {
    if(b){b->advertiseOnDisconnect(false);NimBLEDevice::getAdvertising()->stop();for(uint16_t id:b->getPeerDevices())b->disconnect(id);}
    bluetoothOn=false;bleResponse="";bleStreamStop();bleOffset=0;if(commands){vQueueDelete(commands);commands=nullptr;}
    if(appFrames){vQueueDelete(appFrames);appFrames=nullptr;}companion::disconnected(companion::LinkBle);meshRadio.event="BLE off";
  }
  else {
    commands=xQueueCreate(4,sizeof(BleCommand));appFrames=xQueueCreate(4,sizeof(AppFrame));
    if(!commands||!appFrames){if(commands)vQueueDelete(commands);if(appFrames)vQueueDelete(appFrames);commands=nullptr;appFrames=nullptr;meshRadio.event="BLE: insufficient RAM";return;}
    String name="MeshMesh "+meshRadio.idText(meshRadio.nodeId).substring(6);NimBLEDevice::init(name.c_str());NimBLEDevice::setDeviceName(name.c_str()); // the radar may have started the stack unnamed
    NimBLEDevice::setSecurityAuth(true,true,true);NimBLEDevice::setSecurityIOCap(BLE_HS_IO_DISPLAY_ONLY);NimBLEDevice::setSecurityPasskey(pinCode);
    if(!b){
      b=NimBLEDevice::createServer();NimBLEService* s=b->createService("7a9e0001-98bd-4d56-89a8-c4eab4179010");
      bleTx=s->createCharacteristic("7a9e0003-98bd-4d56-89a8-c4eab4179010",NIMBLE_PROPERTY::READ|NIMBLE_PROPERTY::READ_AUTHEN|NIMBLE_PROPERTY::NOTIFY);
      auto rx=s->createCharacteristic("7a9e0002-98bd-4d56-89a8-c4eab4179010",NIMBLE_PROPERTY::WRITE|NIMBLE_PROPERTY::WRITE_AUTHEN);
      rx->setCallbacks(&bleCallbacks);s->start();
      NimBLEService* nus=b->createService(NusService);
      appTx=nus->createCharacteristic("6E400003-B5A3-F393-E0A9-E50E24DCCA9E",NIMBLE_PROPERTY::READ|NIMBLE_PROPERTY::READ_AUTHEN|NIMBLE_PROPERTY::NOTIFY);
      auto appRx=nus->createCharacteristic("6E400002-B5A3-F393-E0A9-E50E24DCCA9E",NIMBLE_PROPERTY::WRITE|NIMBLE_PROPERTY::WRITE_AUTHEN);
      appRx->setCallbacks(&appCallbacks);nus->start();
    }
    advertise();b->advertiseOnDisconnect(true);NimBLEDevice::getAdvertising()->start();bluetoothOn=true;meshRadio.event="BLE PIN: "+String(pinCode);
  }
  config.saveBle(bluetoothOn);meshRadio.dirty=true;
}
void portalTick() {
  bool serve=wifiOn||internet.online();
#if defined(MM_BOARD_M9)
  m9files::tick();
  if(m9share::session().enabled()&&!serve)m9share::session().stop();
#endif
  if(serve!=serving){if(serve)server.begin();else server.stop();serving=serve;}
  if(serving){
#if defined(MM_M9_PANEL_LAB)
    // Arduino WebServer otherwise sleeps one tick on every empty accept.
    // Power.cpp already yields to the scheduler between frames.
    server.enableDelay(!uiPanelAnimating());
#endif
    server.handleClient();
  }
  if(wifiOffPending){wifiOffPending=false;if(wifiOn)portalToggle();}
  if(webRadar&&millis()-webRadarAt>10000)webRadarRelease(); // the page was closed or the phone left
  if(commands && !bleResponse.length() && !bleStreaming()) {
    BleCommand cmd;
    if(xQueueReceive(commands,&cmd,0)==pdTRUE) {
      powerWake();String line=cmd.text;line.trim();
      if(line=="messages"&&bleTx){bleHistory.reset(new(std::nothrow) HistoryReply);if(!bleHistory||!bleHistory->begin()){bleHistory.reset();bleResponse="ERR history snapshot memory\n";}}
#if defined(MM_BOARD_M9)
      else if(line.startsWith("archive ")&&bleTx){
        bleArchive.reset(new(std::nothrow) archive::ArchiveReply);
        if(!bleArchive)bleResponse="ERR memory\n";
        else if(!bleArchive->begin(line.substring(8))){bleResponse=String("ERR ")+bleArchive->error()+"\n";bleArchive.reset();}}
#endif
      else{String response=executeCommand(cmd.text);if(bleTx){response+='\n';bleResponse=std::move(response);}} // no second copy of a large answer
      bleOffset=0;nextNotification=millis();
    }
  }
  // Companion frames: one per write, one per notification, while the host has spare buffers.
  if(appFrames){AppFrame frame;if(xQueueReceive(appFrames,&frame,0)==pdTRUE){powerWake();companion::command(frame.data,frame.length,companion::LinkBle);}}
  if(appTx&&companion::connected()&&!appTx->getSubscribedCount())companion::disconnected(companion::LinkBle);
  else if(appTx&&int32_t(millis()-nextAppNotification)>=0&&os_msys_num_free()>=6){
    uint8_t frame[companion::MaxFrame];size_t length=companion::next(frame,companion::LinkBle);
    if(length){appTx->notify(frame,length);nextAppNotification=millis()+(length>20?8:15);}
  }
  if(bleTx && (bleResponse.length()||bleStreaming()) && int32_t(millis()-nextNotification)>=0) {
    if(!bleTx->getSubscribedCount()) {bleResponse="";bleStreamStop();bleOffset=0;return;}
    // Notifications as large as the smallest negotiated MTU allows (20 bytes without an exchange),
    // sent only while the host has spare buffers: a dropped notification would corrupt the reply.
    if(os_msys_num_free()<6){nextNotification=millis()+4;return;}
    unsigned room=244;NimBLEServer* s=NimBLEDevice::getServer();
    for(uint16_t id:s->getPeerDevices()){unsigned mtu=s->getPeerMTU(id);if(mtu>=23&&mtu-3<room)room=mtu-3;}
    if(bleHistory){if(!bleStream(*bleHistory,room))bleHistory.reset();return;}
#if defined(MM_BOARD_M9)
    if(bleArchive){if(!bleStream(*bleArchive,room))bleArchive.reset();return;}
#endif
    unsigned length=min(room,bleResponse.length()-bleOffset);
    bleTx->notify((const uint8_t*)bleResponse.c_str()+bleOffset,length);bleOffset+=length;nextNotification=millis()+(length>20?8:15);
    if(bleOffset==bleResponse.length()) {bleResponse="";bleOffset=0;}
  }
}
