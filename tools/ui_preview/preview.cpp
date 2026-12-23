#include <iostream>
// Host renderer for the production screen UI. It links the real src/Ui.cpp
// (or src/UiHeltec.cpp) against in-memory state and writes PPM frames, so
// layout can be reviewed without a device. It is not a hardware check.
#include "App.h"
#if defined(MM_BOARD_M9)
#include "M9Tones.h"
#include "NodeBook.h"
#include "M9Coverage.h"
#include "WardriveTrips.h"
#include "HistoryStorage.h"
#endif
#include <chrono>
#include "HistoryReply.h"
#include "Notifications.h"
#include "QuickSend.h"
#include "People.h"
#include "BlobStore.h"
#include "Hardware.h"
#include "PacketLog.h"
#include "Palette.h"
#include "MeshRadio.h"
#include "Wardrive.h"
#include "Remote.h"
#include "Maps.h"
#include "Pet.h"
#include "ChessTour.h"
#include "Dice.h"
#include "Duel.h"
#include "Navigation.h"
#include "Wire.h"
#include <time.h>
#include <string>
#include <vector>
HardwareSerialShim Serial;EspShim ESP;SPIClass SPI;TwoWire Wire,Wire1;
size_t Print::print(const String& s){return write((const uint8_t*)s.c_str(),s.length());}
static uint32_t fakeMillis=100000;
uint32_t millis(){return fakeMillis;}
Config config;Hardware hardware;MeshRadio meshRadio;Maps maps;Navigation navigation;
void Config::load(){}bool Config::save(){return true;}bool Config::valid() const{return true;}
String Config::keyHex() const{return String("00");}bool Config::setKey(const String&){return false;}
static bool wifiOn=false,bleOn=false;
bool portalActive(){return wifiOn;}String portalPassword(){return "preview-pass";}void portalToggle(){wifiOn=!wifiOn;}
bool bleActive(){return bleOn;}void bleToggle(){bleOn=!bleOn;}uint32_t blePin(){return 123456;}
// Repeater and room sessions (src/Remote.inc): fake answers, set up with the nodes below.
namespace remote{Session sessions[MaxSessions];Trace trace;unsigned legacyTraceCalls=0;
#if defined(MM_BOARD_M9)
ManualTrace manualTrace;Discovery discovery;
bool statusOnce(uint64_t id){return status(id);}
bool traceRoute(const uint8_t* hashes,uint8_t hops,uint8_t size){
 if(manualTrace.state==Waiting)return false;
 manualTrace=ManualTrace();manualTrace.state=Waiting;manualTrace.hops=hops;manualTrace.size=size;
 memcpy(manualTrace.hashes,hashes,hops*size);return true;
}
bool discoverPath(uint64_t id){
 if(discovery.state==Waiting)return false;
 discovery=Discovery();discovery.id=id;discovery.state=Waiting;return true;
}
#endif
Session* find(uint64_t id){for(auto& x:sessions)if(x.id&&x.id==id)return &x;return nullptr;}
bool login(uint64_t,const String&,bool){return true;}bool status(uint64_t){return true;}bool command(uint64_t,const String&){return true;}bool traceTo(uint64_t){legacyTraceCalls++;return true;}
bool traceable(uint64_t id){Peer* p=nullptr;for(unsigned i=0;i<meshRadio.peerCount;i++)if(meshRadio.peers[i].id==id)p=&meshRadio.peers[i];return p&&(p->type==2||(p->pathLength!=255&&(p->pathLength&63)));}
bool saved(uint64_t){return true;}void tick(){}String json(){return "{}";}String usbCommand(const String&){return "OK";}}
String bleName(){return String("MeshCore-")+config.name+" 5EA1";}void bleRename(){}
String configJson(bool){return "{}";}
String applySettings(JsonObjectConst v){if(v.containsKey("double_back"))config.doubleBack=v["double_back"];if(v.containsKey("rotate180"))config.rotate180=v["rotate180"];return "OK settings saved";} // the switches the checks read back
// Hardware
void Hardware::brightness(uint8_t){}void Hardware::beep(){}void Hardware::setGps(bool){}
#if defined(MM_BOARD_T5)
#include "T5Screen.h"
#include "PaperFrame.h"
void Hardware::flush(){t5screen::compose(canvas->getBuffer());} // the panel frame, as HardwareT5.cpp hands it to paper::show
// The panel driver as Ui.cpp sees it: idle unless a check holds it busy (paper::idle gates composing on the T5).
namespace paper{bool previewBusy=false;bool idle(){return !previewBusy;}}
#elif defined(MM_COMPACT)
void Hardware::flush(){} // shots read the compact canvas directly
#else
// The panel as UiMotion.inc writes it: windows filled row by row. The motion checks compare it with the canvas and
// save the frames between two pages (MOTION=DIR).
uint16_t previewPanel[320*240];static int panelX,panelY,panelW,panelH,panelRowAt;uint32_t panelPixels=0;
void Hardware::flush(){memcpy(previewPanel,canvas->getBuffer(),sizeof previewPanel);panelPixels+=320*240;}
void Hardware::panelBegin(int x,int y,int w,int h){
 if(x<0||y<0||w<=0||h<=0||x+w>320||y+h>240)abort();
 panelX=x;panelY=y;panelW=w;panelH=h;panelRowAt=0;
}
void Hardware::panelRow(const uint16_t* px,int w){
 if(panelRowAt>=panelH||w!=panelW)abort();
 memcpy(previewPanel+(panelY+panelRowAt)*320+panelX,px,w*2);panelRowAt++;panelPixels+=w;
}
void Hardware::panelEnd(){panelH=0;}
#if defined(MM_M9_PANEL_LAB)
// Fake edges every 20 ms. This checks scheduling and pixel output, never device FPS.
static uint32_t panelClockHz=40000000;
static bool panelDmaMock=false;
static uint8_t panelSync=0;
void Hardware::panelRefresh(uint8_t code){if(code<5||code>30)abort();}
void Hardware::panelTe(uint8_t mode){panelSync=mode;}
uint8_t Hardware::panelTeMode()const{return panelSync;}
uint32_t Hardware::panelTeEdges()const{return fakeMillis/20;}
uint32_t Hardware::panelTePeriod()const{return panelSync?20000:0;}
bool Hardware::panelTeReady()const{return panelSync!=0;}
bool Hardware::panelDma(bool on){panelDmaMock=on;return true;}
bool Hardware::panelClock(uint32_t hz){panelClockHz=hz;return true;}
bool Hardware::panelVectorReady()const{return false;}
bool Hardware::panelDmaOn()const{return panelDmaMock;}
uint32_t Hardware::panelHz()const{return panelClockHz;}
uint32_t Hardware::panelDmaChunks()const{return 0;}
int Hardware::panelDmaError()const{return 0;}
#endif
#endif
void Hardware::text(int x,int y,const String& v,uint16_t color){font.setForegroundColor(color);font.setCursor(x,y);font.print(v);}
void Hardware::line(int y,const String& v,uint16_t color){text(
#if defined(MM_HELTEC_V4)
0
#else
12
#endif
,y,v,color);}
// Radio
static uint32_t nextId=900;
bool MeshRadio::sendMessage(const String& text,uint64_t destination){ChatMessage m;m.source=nodeId;m.destination=destination;m.outgoing=true;m.status=ChatMessage::Queued;m.timestamp=time(nullptr);m.id=++nextId;strncpy(m.name,"M9",24);strncpy(m.text,text.c_str(),160);addMessage(m,true);event="Queued: waiting for delivery";return true;}
bool MeshRadio::sendHello(){txCount++;return true;}
static uint32_t previewProbe=0;
uint32_t MeshRadio::sendProbe(const String&,uint64_t channel){txCount++;return channels::isChannel(channel)?++previewProbe:0;}
bool MeshRadio::sendPosition(){return hardware.gpsFix();}
bool MeshRadio::selfTest(){return true;}
bool MeshRadio::busy() const{return false;}
String MeshRadio::idText(uint64_t id) const{if(id==meshmesh::Broadcast)return "ALL";char b[17];snprintf(b,sizeof b,"%012llX",(unsigned long long)id);return b;}
String MeshRadio::publicKeyText() const{return "5a1f0c9e77d24b0e8a41c3f2d9b6e0717a3c55e2b1d04f86c9e2a7b3d1f06e44";}
unsigned MeshRadio::messageLimit(uint64_t d) const{return d==meshmesh::Broadcast?151-4:151;}
void MeshRadio::tick(){compactHistoryTick();}
void MeshRadio::pathJson(JsonObject,const ChatMessage&){}
void MeshRadio::pathRead(JsonObjectConst,ChatMessage&){}
Peer* MeshRadio::contact(uint64_t id){for(unsigned i=0;i<peerCount;i++)if(peers[i].id==id)return &peers[i];return nullptr;}
#include "preview_hooks.inc"
// Maps: a synthetic street grid instead of SD tiles.
void Maps::begin(){}void Maps::tick(){}
void Maps::center(double lat,double lon){latitude=lat;longitude=lon;haveCenter=true;dirty=true;}
void Maps::pan(int dx,int dy){follow=false;double scale=256.0*(1<<zoom);longitude+=dx*360.0/scale;latitude-=dy*360.0/scale*cos(latitude*M_PI/180);dirty=true;}
void Maps::changeZoom(int d){zoom=constrain(int(zoom)+d,10,17);dirty=true;}
String Maps::areas(){return "[{\"id\":\"kazan\",\"name\":\"Казань\",\"tiles\":1022},{\"id\":\"center\",\"name\":\"Центр 4×4 км\",\"tiles\":218}]";}
bool Maps::selectArea(const String&){title="Казань";return true;}
String Maps::info(){return "{}";}
#if defined(MM_BOARD_T5) || defined(MM_BOARD_M9)
void Maps::resetHeights(){}
bool Maps::heightAt(double lat,double lon,float& height){
 if(!available){height=NAN;return true;}
 // Synthetic metre grid, centred at the equator. A ridge runs across the link.
 double u=lon*111195/76,v=lat*111195/76;
 int x=floor(u),y=floor(v);u-=x;v-=y;
 auto cell=[](int x,int y){return lround(120+18*exp(-x*x/7.)+4*sin(x*.5)+.6*y+3*cos((x+y)*.7));};
 height=(1-v)*((1-u)*cell(x,y)+u*cell(x+1,y))+v*((1-u)*cell(x,y+1)+u*cell(x+1,y+1));
 return true;
}
bool Maps::canSavePaperView() const{return available&&viewTiles&&viewTiles==sdTiles;}
bool Maps::savePaperView(const String&){return canSavePaperView();}
#endif
#if defined(MM_BOARD_T5)
void Maps::drawPaper(GFXcanvas8& d,int x,int y,int w,int h){
 visibleTiles=viewTiles=sdTiles=fetching=0;waiting=false;
 if(!haveCenter||!available)return;
 visibleTiles=viewTiles=sdTiles=12;
 // A fictional neighbourhood, deliberately without geographic data.
 d.fillRect(x,y,w,h,238);
 int ox=int(longitude*10000)%120,oy=int(latitude*10000)%104;
 for(int i=-1;i<w/120+2;i++)for(int j=-1;j<h/104+2;j++){
  int l=i*120-ox,t=j*104+oy-104;
  if(l<0||t<0||l+108>w||t+94>h)continue;
  d.fillRoundRect(x+l,y+t,108,94,5,(i+j)%5?221:187);
  for(int b=0;b<3;b++)d.fillRect(x+l+10+b*32,y+t+12,21,66,204);
 }
 for(int i=0;i<w;i++){
  int sy=h*2/3+int(32*sin((i+ox)/94.0));
  if(sy>=0&&sy+35<h)d.drawFastVLine(x+i,y+sy,35,153);
 }
 for(int i=0;i<14;i++)d.drawLine(x+i,y+h/5,x+w-15+i,y+h*4/5,255);
}
#endif
void Maps::draw(int x,int y,int w,int h){
 auto& c=*hardware.canvas;visibleTiles=available&&haveCenter?4:0;waiting=false;if(!visibleTiles)return;
#if defined(MM_BOARD_M9)
 // Fictional streets in world coordinates. A pan must move the same pixels
 // as the real tiles, including where the next viewport comes into view.
 double factor=ldexp(1.,zoom-15),world=256.*(1<<15);
 double ox=longitude/360.*world,oy=-asinh(tan(latitude*M_PI/180.))/(2*M_PI)*world;
 auto mod=[](double v,int period){int n=int(floor(v))%period;return n<0?n+period:n;};
 for(int j=y;j<y+h;j++){
  double v=oy+(j-120)/factor;
  double river=55+18*sin(v/46.);
  for(int i=x;i<x+w;i++){
   double u=ox+(i-160)/factor;
   int a=mod(u+v*.19,72),b=mod(v-u*.19,54);
   bool park=mod(u+v*.19,216)<72&&mod(v-u*.19,108)<54;
   uint16_t color=park?0xc738:0xef5c;
   if(!park&&a>9&&a<65&&b>10&&b<47&&a%20>4&&b%19>3)color=0xd699;
   if(a<5||b<5)color=0xffff;
   if(fabs(mod(u,480)-river)<15)color=0x9e7e;
   double road=fabs(mod(v+.42*u+50,220)-110);
   if(road<5)color=road<4?0xff32:0xe60e;
   c.drawPixel(i,j,color);
  }
 }
#else
 c.fillRect(x,y,w,h,0xef5b);
 for(int i=0;i<14;i++){int ry=i*29+(zoom*7)%29,rx=i*37+(zoom*5)%37;if(ry<h-4)c.fillRect(x,y+ry,w,4,0xffff);if(rx<w-3)c.fillRect(x+rx,y,3,h,0xffff);}
 c.fillRect(x+40,y+60,70,40,0xb7d6);c.fillRect(x+180,y+20,60,90,0xc618);c.fillRect(x+220,y+110,90,30,0x9e7f);
 c.fillRect(x,y+h-40,w,14,0xfee0);
#endif
}
void Navigation::begin(){}void Navigation::tick(){}void Navigation::start(){calibrating=true;}bool Navigation::finish(){calibrating=false;return true;}String Navigation::info(){return "{}";}
static void save(const std::string& path){
#if defined(MM_BOARD_T5)
 {const uint8_t* px=t5screen::frame();std::string pgm=path.substr(0,path.size()-4)+".pgm";FILE* f=fopen(pgm.c_str(),"wb");fprintf(f,"P5 %d %d 255\n",t5screen::Width,t5screen::Height);
  if(px)fwrite(px,1,t5screen::Width*t5screen::Height,f);fclose(f);
  // What the panel shows (PaperT5.cpp policy: 16 levels for a map or a picture, otherwise 1 bit with the Bayer dither): next to it, "-panel".
  if(px){static uint8_t shown[paperframe::Width*paperframe::Height];bool gray=t5screen::view.grayFrame||paperframe::needsGray(px,t5screen::Width,t5screen::Height);
   paperframe::preview(px,t5screen::Width,t5screen::Height,gray?paperframe::Depth::Gray4:paperframe::Depth::Mono,shown);
   std::string panel=path.substr(0,path.size()-4)+"-panel.pgm";f=fopen(panel.c_str(),"wb");fprintf(f,"P5 %d %d 255\n",t5screen::Width,t5screen::Height);fwrite(shown,1,sizeof shown,f);fclose(f);}
  return;}
#endif
#if defined(MM_HIRES)
 {const uint8_t* px=hardware.canvas->getBuffer();FILE* f=fopen(path.c_str(),"wb");fprintf(f,"P6 %d %d 255\n",HiresCanvas::Width,HiresCanvas::Height);
  for(int i=0;i<HiresCanvas::Width*HiresCanvas::Height;i++){uint16_t p=palette565[px[i]<ColCount?px[i]:ColInk];uint8_t rgb[3]={uint8_t((p>>11&31)*255/31),uint8_t((p>>5&63)*255/63),uint8_t((p&31)*255/31)};fwrite(rgb,1,3,f);}
  fclose(f);}
#else
 auto& c=*hardware.canvas;FILE* f=fopen(path.c_str(),"wb");fprintf(f,"P6 %d %d 255\n",c.width(),c.height());
 for(int y=0;y<c.height();y++)for(int x=0;x<c.width();x++){uint16_t p=c.getPixel(x,y);
#if defined(MM_HELTEC_V4)
  uint8_t v=p?255:0;uint8_t rgb[3]={v,v,v};
#else
  uint8_t rgb[3]={uint8_t((p>>11&31)*255/31),uint8_t((p>>5&63)*255/63),uint8_t((p&31)*255/31)};
#endif
  fwrite(rgb,1,3,f);}
 fclose(f);
#endif
}
static std::string outDir;
static void tick(){fakeMillis+=1000;radar.tick();uiTick();}
// Wardrive along a street: packets heard through repeater 3A and a zero-hop advert, pings repeated by C7 and 3A,
// the middle one by nobody.
static void wardriveData(){
 const double track[][2]={{55.7963,49.1088},{55.7968,49.1112},{55.7973,49.1137},{55.7979,49.1161},{55.7984,49.1186}};
 const uint8_t viaA[]={0x3A},viaB[]={0x3A,0xC7},advert[]={0xB2,0x41,0x09};auto saved=hardware.gps.location;
 for(unsigned i=0;i<5;i++){hardware.gps.location.la=track[i][0];hardware.gps.location.lo=track[i][1];
  wardrive::heard(0x1000+i,5,true,1,viaA,nullptr,0,6.5f-i*3,-92-int(i)*4);wardrive::heard(0x2000+i,4,true,0,nullptr,advert,3,-2.0f,-104);
  fakeMillis+=130000;
  if(wardrive::ping()){wardrive::probeSent(previewProbe,0x5000+i);if(i!=2)wardrive::echo(0x5000+i,2,viaB,9.0f-i*3);if(i!=2&&i!=3)wardrive::echo(0x5000+i,1,viaA,3.0f);fakeMillis+=31000;wardrive::tick();}}
 hardware.gps.location=saved;
}
static void key(int k){uiKey(k);tick();}
static void shot(const char* name){tick();std::string n=name;
#if defined(MM_HIRES)
 if(n.rfind("heltec-",0)==0)n="t114-"+n.substr(7); // the one-button scenario of the Heltec, on the T114 TFT
#endif
 save(outDir+"/"+n+".ppm");printf("%s\n",n.c_str());}
static uint64_t peerId(int i){return (uint64_t(0x1F+i*0x2B)<<56)|0xB2C3D4E5F600ULL|uint64_t(i*0x1111);} // 8-byte IDs as MeshCore keys give
static void scenario();
#if defined(MM_BOARD_T5)
static void gazetteScenario();
#endif
#include "wishlist_checks.inc"
#include "live.inc"
#if defined(MM_BOARD_M9)
static void panelSave(const std::string&);
static void panelCheck(const char*);
static void homeScenario();
void previewMotion(uint8_t mode);uint32_t previewFrameCount();uint8_t previewSaver(uint8_t);
#endif
int main(int argc,char** argv){
 outDir=argc>1?argv[1]:".";
 config.lang=argc>2?max(0,langFromCode(argv[2])):LangRu; // a language code, Russian by default
#if defined(MM_HIRES)
 hardware.canvas=new HiresCanvas();strcpy(config.name,"T114");
#elif defined(MM_HELTEC_V4)
 hardware.canvas=new GFXcanvas16(128,64);strcpy(config.name,"Heltec V4");
#if defined(MM_JOYSTICK)
 strcpy(config.name,"GAT562");
#endif
#else
 hardware.canvas=new GFXcanvas16(320,240);strcpy(config.name,"M9");
#endif
 hardware.font.begin(*hardware.canvas);hardware.font.setFont(u8g2_font_6x13_t_cyrillic);hardware.font.setFontMode(1);
#if !defined(MM_TOUCH_UI) && !defined(MM_COMPACT)
 hardware.keyboardAt=0x6d;
#endif
 hardware.keyboardOk=hardware.sdOk=hardware.fsOk=hardware.rtcOk=hardware.rtcValid=hardware.compassOk=hardware.imuOk=hardware.compassSample=hardware.imuSample=true;
 hardware.batteryMv=3980;hardware.gps.location={true,55.7963,49.1088};hardware.gps.satellites.v=9;hardware.gps.hdop.v=1.1;hardware.gps.date.valid=true;hardware.gps.sentences=1200;
 meshRadio.ready=true;meshRadio.nodeId=0x5A1F0C9E77D2A1B3ULL;meshRadio.rxCount=148;meshRadio.txCount=37;meshRadio.relayed=12;meshRadio.rejected=2;meshRadio.lastRssi=-71;meshRadio.lastSnr=9.5;meshRadio.lastRxAt=fakeMillis-20000;
 // Node names fit Peer::name (24 bytes, as the firmware allows).
 const char* names[]={"Heltec V4","Kazan RPT-1","Комн. Казань","Игорь T-Deck","Sensor-12","Марат"};uint8_t types[]={1,2,3,1,4,1};
 for(int i=0;i<6;i++){auto& p=meshRadio.peers[meshRadio.peerCount++];p.id=peerId(i);strcpy(p.name,names[i]);p.type=types[i];p.heard=i!=4;p.seen=fakeMillis-(i*47000+3000);p.rssi=-58-i*11;p.snr=11-i*3.5f;p.hops=i==0?0:i;p.pathLength=i==0?0:i==2?255:i;p.position=i==0||i==1||i==3;p.latitude=55.7963+0.0011*(i+1)*(i%2?1:-1);p.longitude=49.1088+0.0013*(i+1)*(i%3?1:-1);for(int k=0;k<8;k++)p.publicKey[k]=uint8_t(p.id>>(56-8*k));p.publicKey[8]=0x10*i+3;}
 {auto& r=remote::sessions[0];r.id=peerId(1);r.login=r.status=r.command=remote::Done;r.admin=true;r.battery=4170;r.uptime=93780;r.received=1520;r.sent=611;r.airtime=4210;r.noise=-112;r.rssi=-79;r.snr=38;
  strcpy(r.reply[0],"> Kazan RPT-1");strcpy(r.reply[1],"v1.17.1-meshmesh (Build: Oct  8 2026)");r.replies=2;
  auto& tr=remote::trace;tr.id=peerId(1);tr.state=remote::Done;tr.hops=1;tr.hashes[0]=uint8_t(peerId(1)>>56);tr.snr[0]=49;tr.snr[1]=34;}
 time_t now=time(nullptr);
 auto add=[&](uint64_t src,uint64_t dst,const char* name,const char* text,bool out,ChatMessage::Status st,int ago){ChatMessage m;m.source=src;m.destination=dst;strcpy(m.name,name);strcpy(m.text,text);m.outgoing=out;m.status=st;m.timestamp=now-ago;m.id=++nextId;meshRadio.history[meshRadio.historyCount++]=m;};
 uint64_t B=meshmesh::Broadcast;
 add(peerId(5),B,"Марат","Всем привет! 👋 Кто на связи в районе Кремля?",false,ChatMessage::Received,5400);
 add(meshRadio.nodeId,B,"M9","Я на связи, M9 у Кремлёвской",true,ChatMessage::Sent,5300);
 add(peerId(0),meshRadio.nodeId,"Heltec V4","Радиотест V4 → M9: 1790746076",false,ChatMessage::Received,3600);
 add(meshRadio.nodeId,peerId(0),"M9","Принято, слышу хорошо. SNR около 9 дБ",true,ChatMessage::Delivered,3500);
 add(meshRadio.nodeId,peerId(0),"M9","Проверка длинного сообщения: переносы строк должны аккуратно помещаться внутри пузыря",true,ChatMessage::Failed,1200);
 add(peerId(0),meshRadio.nodeId,"Heltec V4","OK 👍🏽",false,ChatMessage::Received,300);
 add(peerId(3),meshRadio.nodeId,"Игорь T-Deck","Буду через 10 минут 🚗💨",false,ChatMessage::Received,120);
 add(meshRadio.nodeId,peerId(3),"M9","Жду у входа 😊☕️",true,ChatMessage::Sent,60);
 // Channels: Public, a hashtag and a private one with messages; two more heard on air.
 meshRadio.channelCount=1;strcpy(meshRadio.channelList[0].name,"Public");memcpy(meshRadio.channelList[0].secret,channels::publicSecret,16);meshRadio.channelList[0].id=meshmesh::Broadcast;
 {uint64_t tag,priv;meshRadio.joinHashtag("kazan",&tag);uint8_t k[16];for(int i=0;i<16;i++)k[i]=uint8_t(200-i*9);meshRadio.addChannel("Друзья",k,&priv);
  add(peerId(3),tag,"Игорь T-Deck","Кто едет на Кабан в субботу?",false,ChatMessage::Received,2400);
  add(peerId(5),priv,"Марат","Встречаемся в 19:00 🔥🎉 🇷🇺🦖",false,ChatMessage::Received,900);
  meshRadio.heard[0].hash=0x5A;meshRadio.heard[0].packets=3;meshRadio.heard[0].at=fakeMillis-120000;strcpy(meshRadio.heard[0].name,"#ru");
  meshRadio.heard[1].hash=0x07;meshRadio.heard[1].packets=1;meshRadio.heard[1].at=fakeMillis-600000;meshRadio.heardCount=2;meshRadio.heardSamples=4;
  channels::Channel invite{};strcpy(invite.name,"Походы");for(int i=0;i<16;i++)invite.secret[i]=uint8_t(i*13+5);
  add(peerId(5),meshRadio.nodeId,"Марат",channels::link(invite).c_str(),false,ChatMessage::Received,200);}
 maps.available=true;maps.tileCount=1240;maps.title="Казань";maps.zoom=15;maps.center(55.7963,49.1088);
 navigation.headingValid=true;navigation.heading=37;navigation.calibrated=true;
 // "--dice LANG": the dice of src/Dice.cpp as a server for the web page checks: a command a line on stdin, its answer
 // a line on stdout. "loopback" delivers the sheet parts sent so far and hands them back as if the contact sent them.
 if(std::string(outDir)=="--dice"){dicer.begin();std::string line;size_t done=0;
  while(std::getline(std::cin,line)){fakeMillis+=2500;
   if(line=="loopback"){while(done<previewSent.size()){PreviewSent p=previewSent[done++];if(p.text.rfind("\xf0\x9f\x8e\xb2",0)!=0)continue;dicer.delivery(p.id,ChatMessage::Delivered);
     const Peer* from=meshRadio.findContact(p.peer);dicer.receive(p.peer,from?from->name:"",p.text.c_str());}dicer.tick();printf("OK loopback\n");fflush(stdout);continue;}
   String r=dicer.command(String(line.c_str()));dicer.tick();printf("%s\n",r.c_str());fflush(stdout);}
  return 0;}
 // "--duel": checkers and sea battle (src/Duel.cpp) as a server for the protocol and web page checks: a line on stdin,
 // a line on stdout. "recv PEER TEXT" - a direct message from a contact; "ack ID" / "fail ID" - the delivery of a sent
 // message; "sent" - the messages sent since the last "sent" as JSON; "wait SECONDS" - time passes; anything else is a
 // "duel ..." command. tools/duel_check.py runs two of them against each other.
 if(std::string(outDir)=="--duel"){duels.begin();std::string line;size_t done=0;
  while(std::getline(std::cin,line)){fakeMillis+=500;String r;
   if(line.rfind("recv ",0)==0){size_t sp=line.find(' ',5);uint64_t from=strtoull(line.substr(5,sp-5).c_str(),nullptr,16);const Peer* p=meshRadio.findContact(from);
    r=duels.receive(from,p?p->name:"?",line.substr(sp+1).c_str())?"OK game":"OK chat";}
   else if(line.rfind("ack ",0)==0||line.rfind("fail ",0)==0){bool ack=line[0]=='a';uint32_t id=strtoul(line.c_str()+(ack?4:5),nullptr,10);r=duels.delivery(id,ack?ChatMessage::Delivered:ChatMessage::Failed)?"OK":"OK unknown";}
   else if(line=="sent"){DynamicJsonDocument d(8192);JsonArray a=d.to<JsonArray>();for(;done<previewSent.size();done++){JsonObject o=a.createNestedObject();o["id"]=previewSent[done].id;o["peer"]=meshRadio.idText(previewSent[done].peer);o["text"]=previewSent[done].text.c_str();}serializeJson(d,r);}
   else if(line.rfind("wait ",0)==0){fakeMillis+=strtoul(line.c_str()+5,nullptr,10)*1000;r="OK";}
   else r=duels.command(String(line.c_str()));
   duels.tick();printf("%s\n",r.c_str());fflush(stdout);}
  return 0;}
 // "--live LANG [DIR]": the interactive T5 simulator (live.inc, tools/ui_preview/live.py): no scenario, commands on stdin.
 if(std::string(outDir)=="--live"){quickSend::begin();people::begin();wardrive::begin();uiBegin();return liveMain(argc>3?argv[3]:".");}
 quickSend::begin();people::begin();wardrive::begin();wishlistChecks();
#if defined(MM_BOARD_M9)
 if(getenv("M9_SHADE_CHECK")){
  meshRadio.historyCount=41;
  for(unsigned i=0;i<41;i++){
   auto& m=meshRadio.history[i];m={};m.source=peerId(0);m.destination=meshmesh::Broadcast;
   m.id=m.session=m.timestamp=1000+i;m.seen=i==39;m.outgoing=i==40;
   strcpy(m.name,"Camp");snprintf(m.text,sizeof m.text,"Saved %u",i);
  }
 }
#endif
 uiBegin();
#if defined(MM_BOARD_T5)
 if(getenv("MM_GAZETTE")){gazetteScenario();return 0;}
#endif
#include "scenario_saved.inc"
#include "scenario_trace.inc"
#include "scenario_tones.inc"
#include "scenario_speed.inc"
#include "scenario_sdlab.inc"
#include "scenario_storage.inc"
#include "scenario_wardrive.inc"
#include "scenario_shade.inc"
#if defined(MM_BOARD_M9)
 if(getenv("M9_HOME_CHECK")){homeScenario();return 0;}
#endif
 scenario();return 0;
}
#include "scenario.inc"

namespace people {void wifiTick(){}void releaseWifi(){}bool wifiRunning(){return false;}const char* wifiState(){return "off";}}
