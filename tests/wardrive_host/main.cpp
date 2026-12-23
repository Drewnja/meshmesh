// Wardrive trips on the M9 (src/WardriveTrips.cpp, include/WardriveGrid.h): synthetic points around a made-up place.
#include "WardriveTrips.h"
#include "Hardware.h"
#include "Config.h"
#include "MeshRadio.h"
#include "M9Coverage.h"
#include "Radar.h"
#include <LittleFS.h>
#include <SD.h>
#include <esp_heap_caps.h>
#include <memory>
#include <vector>
FakeHardware hardware;Config config;MeshRadio meshRadio;FakeRadar radar;
static uint32_t now=1000;uint32_t millis(){return now+power::spent;}
static int32_t clockShift=0;
extern "C" time_t time(time_t* out){time_t t=1790000000+millis()/1000+clockShift;if(out)*out=t;return t;} // the clock of the board: set at will
bool uiMotionBusy(){return false;}
bool MeshRadio::clockSet(){return true;}
#define CHECK(x) do{if(!(x)){printf("FAIL %s:%d: %s\n",__FILE__,__LINE__,#x);exit(1);}}while(0)
using wardrive::Point;
constexpr int32_t Lat=12000000,Lon=34000000; // synthetic
static float north(float m){return m/111195.f*1e6f;}
static Point rx(int32_t lat,int32_t lon,uint32_t repeater,float snr,uint8_t size=3,uint8_t kind=wardrive::Rx){
 Point p{};p.lat=lat;p.lon=lon;p.kind=kind;p.size=size;p.snr=lroundf(snr*4);p.hash[0]=repeater>>16;p.hash[1]=repeater>>8;p.hash[2]=repeater;for(int i=size;i<3;i++)p.hash[i]=0;return p;}
static Point pinged(int32_t lat,int32_t lon,uint8_t count){Point p{};p.lat=lat;p.lon=lon;p.kind=wardrive::Ping;p.count=count;return p;}

static void gridBasics(){
 auto g=std::make_unique<wdgrid::Grid>();auto v=std::make_unique<wdgrid::View>();g->revision=0;g->clear();uint8_t all[wdgrid::MaxSources];memset(all,1,sizeof all);
 g->add(rx(Lat,Lon,0x3AC714,4));g->add(rx(Lat,Lon,0x3AC714,8));g->add(rx(Lat,Lon,0x510000,-6));
 g->add(pinged(Lat,Lon,1));g->add(pinged(Lat,Lon,0));
 g->view(*v,wdgrid::Level,-1,all);CHECK(v->count==1&&v->items[0].value()==24&&v->items[0].pings==2&&v->items[0].heard==1); // the best repeater's mean
 int weak=g->sources[1].group;g->view(*v,wdgrid::Level,weak,all);CHECK(v->items[0].value()==-24);
 // Unknown and direct senders give no coverage; a place with silent pings only has no value.
 Point unknown=rx(Lat+int32_t(north(500)),Lon,0,9);unknown.size=0;g->add(unknown);g->add(pinged(Lat+int32_t(north(1000)),Lon,0));
 g->view(*v,wdgrid::Level,-1,all);CHECK(v->count==2);unsigned empty=0;for(unsigned i=0;i<v->count;i++)empty+=v->items[i].value()==wdgrid::NoValue;CHECK(empty==1);
 auto at=wdgrid::square(Lat+int32_t(north(500)),Lon);CHECK(!v->find(at.x,at.y));at=wdgrid::square(Lat,Lon);CHECK(v->find(at.x,at.y));
 // An advert heard from its sender is a source that is not a repeater by itself.
 Point advert=rx(Lat,Lon,0x778899,11);advert.flags=wardrive::SenderKey;g->add(advert);CHECK(!g->sources[2].hop&&g->sources[0].hop);
 advert.flags|=wardrive::Reply;g->add(advert);CHECK(g->sources[2].hop);
 // Coordinates out of range are not placed.
 unsigned cells=g->cellCount;g->add(rx(0,0,1,1));g->add(rx(89000000,Lon,1,1));g->add(rx(Lat,181000000,1,1));CHECK(g->cellCount==cells);
 // Positions at the edges of the world stay in range.
 g->add(rx(85051128,180000000,1,1));g->add(rx(-85051128,-180000000,1,1));CHECK(g->cellCount==cells+2);
}
static void gridNames(){
 auto g=std::make_unique<wdgrid::Grid>();g->revision=0;g->clear();
 g->add(rx(Lat,Lon,0x3A0000,1,1));g->add(rx(Lat,Lon,0x3AC714,1));g->group();
 CHECK(g->sources[0].joined&&g->sources[0].group==g->sources[1].group);
 g->add(rx(Lat,Lon,0x3AFFFF,1));g->group();CHECK(!g->sources[0].joined&&g->sources[0].group==0&&g->sources[1].group!=g->sources[2].group); // two fit: not guessed
 // More repeaters than the table holds: counted, not mixed up.
 for(unsigned i=0;i<400;i++)g->add(rx(Lat,Lon,0x100000+i,1));CHECK(g->sourceCount==wdgrid::MaxSources&&g->dropped==400-(wdgrid::MaxSources-3));
}
static void gridCoarser(){
 auto g=std::make_unique<wdgrid::Grid>();auto v=std::make_unique<wdgrid::View>();g->revision=0;g->clear();uint8_t all[wdgrid::MaxSources];memset(all,1,sizeof all);
 // 40000 places, each measured by two repeaters: far more than cells and links.
 uint32_t count=0;int32_t step=north(25);
 for(int y=0;y<200;y++)for(int x=0;x<200;x++){g->add(rx(Lat+y*step,Lon+x*step,0xA00001,5));g->add(rx(Lat+y*step,Lon+x*step,0xB00001,-5));g->add(pinged(Lat+y*step,Lon+x*step,x&1));count++;}
 CHECK(g->level<wdgrid::Level&&!g->dropped);uint64_t a=0,pings=0,heard=0;int64_t sum=0;
 for(unsigned i=0;i<g->cellCount;i++){auto& c=g->cells[i];pings+=c.pings[0];heard+=c.heard[0];CHECK(g->index[(wdgrid::mixed(c.x,c.y)>>18)]!=wdgrid::None);
  for(uint16_t l=c.head;l!=wdgrid::None;l=g->links[l].next)if(g->links[l].source==0){a+=g->links[l].count;sum+=g->links[l].sum;}}
 CHECK(a==count&&sum==int64_t(count)*20&&pings==count&&heard==count/2); // joining loses nothing
 g->view(*v,14,-1,all);uint32_t shown=0;for(unsigned i=0;i<v->count;i++){CHECK(v->items[i].value()==20);shown+=v->items[i].pings;}CHECK(shown==count&&v->level==14);
}
static void gridCompare(){
 auto g=std::make_unique<wdgrid::Grid>();auto v=std::make_unique<wdgrid::View>();g->revision=0;g->clear();uint8_t all[wdgrid::MaxSources];memset(all,1,sizeof all);
 auto none=g->compare(*v,-1,all);CHECK(!none.cells&&none.verdict()==none.TooFew);
 srand(3);
 for(int i=0;i<60;i++){int32_t lat=Lat+int32_t(north(300*i));
  float path=(i%7)-3;
  if(i<40){g->add(rx(lat,Lon,0xA00001,path+3+(rand()%3-1)*.25f),0);g->add(pinged(lat,Lon,1),0);}
  if(i>=20){g->add(rx(lat+int32_t(north(5)),Lon,0xA00001,path),1);g->add(pinged(lat,Lon,i&1),1);}
  if(i<10)g->add(rx(lat,Lon,0xC00001,20),0);}                       // heard by one side only: does not count
 auto r=g->compare(*v,-1,all);if(getenv("WD_VERBOSE"))printf("%u cells %.2f +- %.2f better %u of %u\n",r.cells,r.mean,r.spread,r.better,r.cells);CHECK(r.cells>=14&&r.cells<=22&&fabsf(r.mean-3)<.3f&&r.verdict()==r.BetterA&&r.better==r.cells);
 CHECK(fabsf(r.a-r.b-r.mean)<.01f&&r.pings[0]>=14&&r.pings[0]==r.heard[0]&&r.heard[1]<r.pings[1]);
 CHECK(v->count==r.cells);for(unsigned i=0;i<v->count;i++){CHECK(v->find(v->items[i].x,v->items[i].y)==&v->items[i]);CHECK(abs(v->items[i].value()-12)<=2);}
 auto again=g->compare(*v,g->sources[0].group,all);CHECK(again.cells==r.cells);
 // Different places give nothing to compare, however strong the signal.
 g->clear();for(int i=0;i<30;i++){g->add(rx(Lat+int32_t(north(300*i)),Lon,1,9),0);g->add(rx(Lat+int32_t(north(300*i)),Lon+200000,1,-9),1);}
 CHECK(!g->compare(*v,-1,all).cells);
 // Noise without a difference is not a verdict.
 g->clear();for(int i=0;i<30;i++){g->add(rx(Lat+int32_t(north(300*i)),Lon,1,rand()%9),0);g->add(rx(Lat+int32_t(north(300*i)),Lon,1,rand()%9),1);}
 CHECK(g->compare(*v,-1,all).verdict()==wdgrid::Comparison::Equal);
}

static void run(unsigned ms){for(uint32_t end=now+ms;int32_t(now-end)<0;now+=10)wardrive::tick();}
static uint32_t boots=0;
static void boot(){power::cut=false;power::budget=-1;coverage::trip=0;boots++;wardrive::settings=wardrive::Settings();wardrive::begin();}
static void wipe(){
 {StaticJsonDocument<64> d;d["action"]="stop";wardrive::command(d.as<JsonObjectConst>());}
 wdtrips::release();SD=fs::FS();LittleFS=fs::FS();hardware.sdOk=hardware.fsOk=true;coverage::refuse=false;fakePsram=8<<20;
 StaticJsonDocument<64> d;d["action"]="clear";wardrive::command(d.as<JsonObjectConst>());SD=fs::FS();LittleFS=fs::FS();
 now+=100000;boot();wdtrips::plan()=wdtrips::Plan();hardware.gps.fix=true;hardware.gps.la=Lat/1e6;hardware.gps.lo=Lon/1e6;CHECK(!wdtrips::count());}
static unsigned serial=0;
// One packet of a repeater every 30 m to the north: always new to the log.
static void drive(unsigned points,unsigned ms=1000){
 for(unsigned i=0;i<points;i++){serial++;hardware.gps.la+=.0003;uint8_t path[3]={0xA0,uint8_t(serial%5),1};uint8_t load[4]={};
  meshRadio.lastRssi=-100;wardrive::heard(serial,2,true,0x80|1,path,load,4,(serial%40)/4.f-5,-100);run(ms);}
}
static std::vector<Point> stored(uint32_t id){
 char b[48];snprintf(b,sizeof b,"/meshmesh/wardrive/%08lX.wdt",(unsigned long)id);std::vector<Point> out;auto it=SD.disk.find(b);if(it==SD.disk.end())return out;
 CHECK(it->second.size()>=512&&(it->second.size()-512)%24==0);out.resize((it->second.size()-512)/24);if(!out.empty())memcpy(out.data(),it->second.data()+512,out.size()*24);return out;}
static void ordered(const std::vector<Point>& p){for(size_t i=1;i<p.size();i++)CHECK(p[i].lat>=p[i-1].lat);}
static unsigned gridPoints(){unsigned n=0;auto* g=wdtrips::grid();for(unsigned i=0;i<g->sourceCount;i++)n+=g->sources[i].count;return n;}
static void loaded(){for(int i=0;i<200000&&wdtrips::loading();i++)run(10);CHECK(!wdtrips::loading()&&!wdtrips::loadFailed());}

static void trips(){
 wipe();uint8_t whip=wdtrips::addAntenna("  Whip 17 cm ");CHECK(whip&&wdtrips::addAntenna("Whip 17 cm")==whip&&!wdtrips::addAntenna("  "));
 wdtrips::plan().antenna=whip;wdtrips::plan().mode=wdtrips::Listen;strcpy(wdtrips::plan().name,"Bridge");
 CHECK(wdtrips::start()==wdtrips::Ok&&wdtrips::start()==wdtrips::Already&&wardrive::settings.passive&&!wardrive::settings.ping&&!coverage::begun);
 uint32_t id=wdtrips::active()->id;CHECK(id>=16);drive(100);
 auto* t=wdtrips::active();CHECK(t->points==100&&t->seconds>=98&&t->seconds<=101&&t->metres>3000&&t->metres<3500);
 CHECK(!stored(id).empty()&&!wdtrips::remove(id));
 CHECK(wdtrips::finish()==id&&!wdtrips::active()&&!wardrive::running());run(3000);CHECK(wdtrips::saved(id));
 auto p=stored(id);CHECK(p.size()==100);ordered(p);t=wdtrips::find(id);CHECK(!strcmp(t->name,"Bridge")&&t->antenna==whip&&t->ended&&t->flags&wdtrips::OnCard);
 unsigned bins=0;for(auto b:t->bins)bins+=b;CHECK(bins==100);
 // The list survives a restart, and a renamed trip and antenna.
 CHECK(wdtrips::rename(id,"Мост и набережная, вечер пятницы")&&strlen(wdtrips::find(id)->name)<=31&&meshmesh::validUtf8((const uint8_t*)wdtrips::find(id)->name,strlen(wdtrips::find(id)->name)));
 CHECK(wdtrips::renameAntenna(whip,"Whip"));run(3000);boot();CHECK(wdtrips::count()==1&&wdtrips::find(id)->points==100&&!strcmp(wdtrips::antennaById(whip)->name,"Whip"));
 CHECK(wdtrips::plan().antenna==whip&&wdtrips::plan().mode==wdtrips::Listen);
 // The grid: from the file, then points outside trips, then live ones.
 CHECK(wdtrips::show({}));loaded();CHECK(gridPoints()==100);
 StaticJsonDocument<96> d;d["action"]="settings";d["passive"]=true;CHECK(wardrive::command(d.as<JsonObjectConst>()).startsWith("OK"));run(20);
 CHECK(wdtrips::active()&&wdtrips::active()->mode==wdtrips::Listen);uint32_t second=wdtrips::active()->id;drive(10);CHECK(gridPoints()==110&&!wdtrips::loading()); // the web switched it on: a trip of its own
 d["passive"]=false;wardrive::command(d.as<JsonObjectConst>());run(5000);CHECK(!wdtrips::active()&&wdtrips::saved(second)&&stored(second).size()==10);
 wdtrips::Pick one;one.scope=wdtrips::Pick::OneTrip;one.trip=second;CHECK(wdtrips::show(one));loaded();CHECK(gridPoints()==10);
 CHECK(wdtrips::setAntenna(second,wdtrips::addAntenna("Yagi")));wdtrips::Pick a,b;a.scope=b.scope=wdtrips::Pick::OneAntenna;a.antenna=whip;b.antenna=wdtrips::find(second)->antenna;
 CHECK(wdtrips::compare(a,b));loaded();CHECK(gridPoints()==110&&wdtrips::radios().same&&wdtrips::radios().power);
 // Removed: the file as well, and it does not come back.
 CHECK(wdtrips::remove(second)&&stored(second).empty());run(3000);boot();run(3000);CHECK(wdtrips::count()==1);
 hardware.sdOk=false;CHECK(!wdtrips::remove(id));hardware.sdOk=true;
 CHECK(wdtrips::json().indexOf("\"lat\"")<0);
}
static void coverageMode(){
 wipe();auto begun=coverage::begun,stopped=coverage::stopped;wdtrips::plan().mode=wdtrips::MeshCoreTel;coverage::refuse=true;
 CHECK(wdtrips::start()==wdtrips::NoSd&&!wdtrips::count()&&!wardrive::running());
 coverage::refuse=false;CHECK(wdtrips::start()==wdtrips::Ok&&coverage::trip==wdtrips::active()->id&&coverage::begun==begun+1&&wardrive::settings.passive&&!wardrive::settings.ping);
 uint32_t id=coverage::trip;wardrive::Fix at;CHECK(wardrive::fixNow(at));uint8_t key[32]={0xAB,0xCD,0xEF};
 CHECK(wardrive::reply(at,key,7.5f,-88)&&wardrive::round(at,1,key,7.5f,-88));at.lat+=5000;CHECK(wardrive::round(at,0,nullptr,0,0));
 auto* t=wdtrips::active();CHECK(t->points==3&&t->pings==2&&t->heard==1);run(3000);boot();run(100);CHECK(wdtrips::active()&&coverage::trip==id&&wdtrips::active()->points==3);wdtrips::finish(); // the settings are kept: it goes on
 CHECK(wdtrips::find(id)&&wdtrips::find(id)->mode==wdtrips::MeshCoreTel);
 CHECK(wdtrips::start()==wdtrips::Ok);id=wdtrips::active()->id;run(3000);auto keep=wardrive::settings;
 coverage::trip=0;wardrive::begin();wardrive::settings=keep;run(50);CHECK(wdtrips::active()&&coverage::trip==id);            // goes on after a restart
 coverage::trip=0;coverage::refuse=true;wardrive::begin();run(50);CHECK(!wdtrips::active()&&wdtrips::trouble()==wdtrips::CoverageLost&&!wardrive::running());
 coverage::refuse=false;CHECK(wdtrips::remove(id)&&coverage::forgotten==id&&coverage::stopped>stopped);
 CHECK(!wardrive::reply(at,key,1,1));
}
static void noCard(){
 wipe();hardware.sdOk=false;wdtrips::plan().mode=wdtrips::Listen;CHECK(wdtrips::start()==wdtrips::Ok);uint32_t id=wdtrips::active()->id;
 drive(60);CHECK(wdtrips::trouble()==wdtrips::NoCard&&wdtrips::active()->points==60);
 CHECK(wdtrips::show({}));loaded();CHECK(gridPoints()==60);                  // from the log
 hardware.sdOk=true;drive(30);run(25000);CHECK(wdtrips::trouble()==wdtrips::Fine&&stored(id).size()==90);
 hardware.sdOk=false;drive(20);wdtrips::finish();CHECK(!wdtrips::saved(id));run(5000);boot();hardware.sdOk=true;run(5000);
 CHECK(wdtrips::saved(id));auto p=stored(id);CHECK(p.size()==110);ordered(p);wdtrips::show({});loaded();CHECK(gridPoints()==110);
 // A card that refuses writes: the trip goes on, then the file catches up.
 CHECK(wdtrips::start()==wdtrips::Ok);id=wdtrips::active()->id;drive(5);SD.full=true;drive(60);CHECK(wdtrips::trouble()==wdtrips::CardError&&wdtrips::active()->points==65);
 SD.full=false;run(60000);CHECK(wdtrips::trouble()==wdtrips::Fine&&stored(id).size()==65);wdtrips::finish();
}
static void powerCuts(long from){
 // Power goes at every storage operation of a drive, with every kind of torn write; nothing whole is lost or doubled.
 unsigned done=0;
 for(long budget=from+1;budget<40;budget+=3)for(size_t torn:{0u,7u,24u,100u,511u}){
  wipe();wdtrips::plan().mode=wdtrips::Listen;CHECK(wdtrips::start()==wdtrips::Ok);run(1500);
  uint32_t id=wdtrips::active()->id;power::torn=torn;power::budget=budget;
  drive(120);if(power::cut)done++;auto keep=wardrive::settings;
  power::cut=false;power::budget=-1;coverage::trip=0;wardrive::begin();wardrive::settings.passive=keep.passive;run(200);
  if(!wdtrips::find(id))continue; // the list itself was cut before the trip was in it: seen as a found file below
  drive(40);if(wdtrips::active())wdtrips::finish();run(40000);
  auto p=stored(id);unsigned good=0;std::vector<Point> whole;for(auto& x:p)if(x.kind<=2&&x.lat){good++;whole.push_back(x);}
  CHECK(wdtrips::saved(id)||wdtrips::count()>1);CHECK(good<=160);
  for(size_t i=1;i<whole.size();i++)if(memcmp(&whole[i],&whole[i-1],23)==0)CHECK(!"a point twice");
  ordered(whole);
 }
 CHECK(done>15);
}
static void bigTrip(){
 // More than the log holds: the file has everything, the map as well.
 wipe();wdtrips::plan().mode=wdtrips::Listen;CHECK(wdtrips::start()==wdtrips::Ok);uint32_t id=wdtrips::active()->id;drive(9500,250);
 CHECK(wardrive::points()<9000&&wardrive::logFirst()>0);
 CHECK(wdtrips::show({}));for(int i=0;i<5;i++)drive(1,30);loaded();CHECK(gridPoints()==9505);     // points of the loading time once
 drive(20);CHECK(gridPoints()==9525);wdtrips::finish();run(5000);auto p=stored(id);CHECK(p.size()==9525);ordered(p);
 wdtrips::release();CHECK(!wdtrips::grid());wdtrips::show({});loaded();CHECK(gridPoints()==9525);
 fakePsram=1000;wdtrips::release();CHECK(!wdtrips::show({})&&wdtrips::loadFailed());fakePsram=8<<20;
}
static void foundFiles(){
 wipe();uint8_t yagi=wdtrips::addAntenna("Yagi");wdtrips::plan().antenna=yagi;wdtrips::plan().mode=wdtrips::Listen;strcpy(wdtrips::plan().name,"Hill");
 wdtrips::start();uint32_t id=wdtrips::active()->id;drive(200);wdtrips::finish();run(3000);auto before=*wdtrips::find(id);
 SD.disk["/meshmesh/wardrive/readme.txt"]={1,2,3};SD.disk["/meshmesh/wardrive/00000099.wdt"]=std::vector<uint8_t>(700,0x55); // not ours
 LittleFS=fs::FS();{StaticJsonDocument<64> d;d["action"]="clear";wardrive::command(d.as<JsonObjectConst>());}LittleFS=fs::FS();boot();CHECK(!wdtrips::count());
 run(5000);CHECK(wdtrips::count()==1);auto* t=wdtrips::find(id);CHECK(t&&!strcmp(t->name,"Hill")&&t->points==200&&!memcmp(t->bins,before.bins,sizeof before.bins));
 CHECK(t->antenna&&!strcmp(wdtrips::antennaById(t->antenna)->name,"Yagi"));CHECK(SD.disk.count("/meshmesh/wardrive/00000099.wdt"));
 // A full list: points go on in the log, outside trips.
 wdtrips::plan().mode=wdtrips::Listen;while(wdtrips::count()<wdtrips::MaxTrips){CHECK(wdtrips::start()==wdtrips::Ok);wdtrips::finish();}
 CHECK(wdtrips::start()==wdtrips::ListFull);run(60000);StaticJsonDocument<96> d;d["action"]="settings";d["passive"]=true;wardrive::command(d.as<JsonObjectConst>());
 uint32_t loose=wdtrips::looseCount();drive(7);run(1000);CHECK(!wdtrips::active()&&wdtrips::looseCount()==loose+7);
 boot();CHECK(wdtrips::count()==wdtrips::MaxTrips);run(3000);CHECK(wdtrips::looseCount()==loose+7);
}
static uint32_t begin1(uint8_t mode=wdtrips::Listen){wdtrips::plan().mode=mode;CHECK(wdtrips::start()==wdtrips::Ok);return wdtrips::active()->id;}
static String send(const char* json){StaticJsonDocument<128> d;deserializeJson(d,json);return wardrive::command(d.as<JsonObjectConst>());}
static std::string fileOf(uint32_t id){char b[48];snprintf(b,sizeof b,"/meshmesh/wardrive/%08lX.wdt",(unsigned long)id);return b;}
static void reboot(){auto keep=wardrive::settings;coverage::trip=0;wardrive::begin();wardrive::settings=keep;} // settings as they were
static void once(const std::vector<Point>& p){ordered(p);for(size_t i=1;i<p.size();i++)CHECK(memcmp(&p[i],&p[i-1],23));}
static void whole(uint32_t id,size_t points){
 auto* t=wdtrips::find(id);auto p=stored(id);
 if(!t||t->points!=points||p.size()!=points||!wdtrips::saved(id)||wdtrips::missing(id))printf("points %u, stored %u, file %zu, expected %zu\n",t?t->points:0,t?t->stored:0,p.size(),points);
 CHECK(t&&t->points==points&&t->stored==points&&p.size()==points&&wdtrips::saved(id)&&!wdtrips::missing(id));once(p);}
static void cardFaults(){
 // The card fails, and then says once that the file is not there: the file must not be begun anew.
 for(unsigned misses=1;misses<8;misses++){
  wipe();uint32_t id=begin1();drive(300);SD.full=true;drive(30);SD.full=false;SD.misses=misses;run(60000);
  CHECK(!SD.misses&&stored(id).size()==330);wdtrips::finish();run(5000);whole(id,330);}
 // More than the log holds is in the file only.
 wipe();uint32_t id=begin1();drive(9000,250);SD.full=true;drive(30);SD.full=false;SD.misses=1;run(60000);wdtrips::finish();run(20000);whole(id,9030);
 // Another card in the middle of a trip: what the log holds goes there, and the rest is reported.
 wipe();id=begin1();drive(200);SD.disk.clear();SD.full=true;drive(20);SD.full=false;run(60000);wdtrips::finish();run(5000);CHECK(stored(id).size()==220);whole(id,220);
 // A pulled card: the picture is not whole and says so; with the card back it is read again.
 wipe();id=begin1();drive(9000,250);wdtrips::finish();run(5000);whole(id,9000);SD.gone=true;CHECK(wdtrips::show({}));
 for(int i=0;i<200000&&wdtrips::loading();i++)run(10);
 CHECK(!wdtrips::loading()&&wdtrips::loadFailed()&&gridPoints()<9000);CHECK(!wdtrips::remove(id)&&wdtrips::find(id));
 SD.gone=false;run(5000);CHECK(wdtrips::show({}));loaded();CHECK(gridPoints()==9000);
 // Shown while the trip ends: the points that were not in the file yet are not left out.
 wipe();id=begin1();drive(1000,100);wdtrips::release();CHECK(wdtrips::show({}));run(30);drive(1,10);CHECK(wdtrips::loading());wdtrips::finish();loaded();CHECK(gridPoints()==1001);
 // Not deleted while the card fails; a trip whose file is gone can be deleted.
 SD.misses=2;SD.full=true;bool gone=wdtrips::remove(id);SD.full=false;SD.misses=0;CHECK(gone==!SD.disk.count(fileOf(id))&&gone==!wdtrips::find(id));
 run(3000);boot();run(5000);CHECK(bool(wdtrips::find(id))==bool(SD.disk.count(fileOf(id))));
 wipe();id=begin1();drive(20);wdtrips::finish();run(3000);SD.misses=1;CHECK(wdtrips::remove(id)&&!SD.disk.count(fileOf(id)));boot();run(5000);CHECK(!wdtrips::count());
 id=begin1();drive(20);wdtrips::finish();run(3000);SD.disk.erase(fileOf(id));CHECK(wdtrips::remove(id)&&!SD.disk.count(fileOf(id)));
}
static void logFaults(){
 const char* now_="/meshmesh/wd-mesh.bin";const char* old="/meshmesh/wd-mesh.old";
 // The log cannot be read for a moment: tried again, nothing is left out.
 for(unsigned fails=1;fails<5;fails++){
  wipe();hardware.sdOk=false;uint32_t id=begin1();drive(1000,100);hardware.sdOk=true;LittleFS.failRead=now_;LittleFS.fails=fails;run(60000);wdtrips::finish();run(5000);CHECK(!LittleFS.fails);whole(id,1000);}
 // The search for the last record of the file meets the failure: nothing twice.
 wipe();uint32_t id=begin1();drive(500);SD.full=true;drive(40);SD.full=false;LittleFS.failRead=now_;LittleFS.fails=3;run(90000);wdtrips::finish();run(5000);whole(id,540);
 // One of the two files of the log is lost for good: the other is copied, and the loss is reported.
 wipe();hardware.sdOk=false;id=begin1();drive(5000,50);hardware.sdOk=true;LittleFS.failRead=old;LittleFS.fails=100000;run(60000);wdtrips::finish();run(5000);
 {size_t left=5000-4096;CHECK(stored(id).size()==left&&!wdtrips::saved(id)&&wdtrips::missing(id)==4096&&wdtrips::find(id)->points==5000);}
 LittleFS.fails=0;
 // The clock goes back by an hour, or a year, in the middle of a trip.
 for(int32_t back:{3600,31536000}){
  wipe();clockShift=back;id=begin1();drive(60);clockShift=0;drive(60);wdtrips::show({});loaded();CHECK(gridPoints()==120);wdtrips::finish();run(5000);whole(id,120);
  auto* t=wdtrips::find(id);CHECK(t->ended>=t->started&&t->ended-t->started<=t->seconds+2);}
 // Tags come round, or the list is lost with the log still full: a new trip gets no point of an old one.
 wipe();id=begin1();drive(50);wdtrips::finish();run(3000);LittleFS.disk.erase("/meshmesh/wd-trips.0");LittleFS.disk.erase("/meshmesh/wd-trips.1");SD.disk.clear();boot();
 CHECK(!wdtrips::count());id=begin1();drive(10);wdtrips::finish();run(5000);whole(id,10);
 for(int i=0;i<300;i++){uint32_t x=begin1();wdtrips::finish();CHECK(wdtrips::remove(x));}
 uint32_t next=begin1();drive(5);wdtrips::finish();run(5000);whole(next,5);whole(id,10);
}
static void clearing(){
 // Trips that wait for the card are not erased by the way.
 wipe();hardware.sdOk=false;uint32_t id[3];for(auto& x:id){x=begin1();drive(2500,60);wdtrips::finish();}
 CHECK(wdtrips::unsaved()&&send("{\"action\":\"clear\"}").startsWith("ERR")&&wardrive::points()==7500);
 hardware.sdOk=true;power::cost=10;uint32_t from=millis();CHECK(send("{\"action\":\"clear\"}").startsWith("ERR"));CHECK(millis()-from<700);power::cost=0;
 run(60000);CHECK(!wdtrips::unsaved()&&send("{\"action\":\"clear\"}").startsWith("OK")&&!wardrive::points());for(auto x:id)whole(x,2500);
 // Forced: gone, and the list does not call it saved.
 hardware.sdOk=false;uint32_t lost=begin1();drive(100);wdtrips::finish();CHECK(send("{\"action\":\"clear\",\"force\":true}").startsWith("OK"));hardware.sdOk=true;run(20000);
 CHECK(!wdtrips::saved(lost)&&wdtrips::missing(lost)==100&&!wdtrips::unsaved()&&stored(lost).empty());
 // In the middle of a trip: the log goes, the file has all.
 uint32_t live=begin1();drive(100);CHECK(send("{\"action\":\"clear\"}").startsWith("OK"));drive(50);wdtrips::finish();run(5000);whole(live,150);
}
static void probes(){
 // The antenna is changed at once after a ping: the ping stays with its trip, and a ping cut short is no silence.
 for(int heard=0;heard<2;heard++){
  wipe();uint32_t a=begin1(wdtrips::ListenPing);run(100);CHECK(wardrive::pinging());wardrive::probeSent(meshRadio.probe,77);run(1000);
  uint8_t path[3]={9,8,7};if(heard)wardrive::echo(77,0x80|1,path,3);
  wdtrips::finish();CHECK(!wardrive::pinging());uint32_t b=begin1();run(40000);wdtrips::finish();run(5000);
  auto* t=wdtrips::find(a);CHECK(t->pings==unsigned(heard)&&t->heard==unsigned(heard)&&!wdtrips::find(b)->pings&&!wdtrips::looseCount());whole(a,heard*2);whole(b,0);}
 wipe();uint32_t a=begin1(wdtrips::ListenPing);run(100);wardrive::probeSent(meshRadio.probe,78);run(31000);wdtrips::finish();CHECK(wdtrips::find(a)->pings>=1&&!wdtrips::find(a)->heard); // a whole window of silence
}
static void recovery(){
 // The numbers after a reset are those of the file, during the trip and after it.
 for(int stop=0;stop<2;stop++){
  wipe();uint32_t id=begin1();drive(150);reboot();if(stop){wardrive::settings.passive=false;run(5000);whole(id,150);}
  else{run(3000);CHECK(wdtrips::active()&&wdtrips::active()->points>=134&&!(wdtrips::active()->flags&wdtrips::Recount));drive(30);CHECK(wdtrips::active()->points>=164&&wdtrips::active()->points<=180);wdtrips::finish();run(5000);CHECK(wdtrips::find(id)->points==stored(id).size()&&stored(id).size()>=164);}
  unsigned bins=0;for(auto b:wdtrips::find(id)->bins)bins+=b;CHECK(bins==wdtrips::find(id)->points&&wdtrips::find(id)->seconds>=100);}
 // A list that was lost comes back whole, past any number of files without points.
 wipe();std::vector<uint32_t> ids;for(int i=0;i<40;i++){ids.push_back(begin1());drive(3,10);wdtrips::finish();run(500);}run(5000);
 auto head=SD.disk[fileOf(ids[0])];head.resize(512);for(int i=0;i<50;i++)SD.disk[fileOf(0x100+i)]=head;
 LittleFS=fs::FS();send("{\"action\":\"clear\",\"force\":true}");LittleFS=fs::FS();boot();SD.misses=0;run(60000);
 CHECK(wdtrips::count()==40);for(auto id:ids)whole(id,3);
}
static void quickStop(){
 // A long backlog and a slow card (8 ms for every file operation): the end of a trip and a turn of the loop stay short.
 for(int web=0;web<2;web++){
  wipe();hardware.sdOk=false;uint32_t id=begin1();drive(8000,30);hardware.sdOk=true;power::cost=8;
  auto from=millis();if(web)send("{\"action\":\"stop\"}");else wdtrips::finish();uint32_t took=millis()-from,most=0;
  for(int i=0;i<30000&&!wdtrips::saved(id);i++){from=millis();wardrive::tick();most=max(most,millis()-from);now+=10;}
  power::cost=0;if(getenv("WD_VERBOSE"))printf("stop %u ms, longest turn %u ms\n",took,most);
  CHECK(took<=150&&most<=150);whole(id,8000);}
 // Power off waits for the card, but not longer than half a second and a step.
 wipe();hardware.sdOk=false;begin1();drive(8000,30);hardware.sdOk=true;power::cost=8;auto from=millis();wdtrips::flush();CHECK(millis()-from<700);power::cost=0;
}
int main(int,char** argv){
 std::string part=argv[1];hardware.gps.fix=true;
 if(part=="grid"){gridBasics();gridNames();gridCoarser();gridCompare();}
 else if(part=="trips"){trips();coverageMode();noCard();foundFiles();}
 else if(part=="big")bigTrip();
 else if(part=="card")cardFaults();
 else if(part=="log")logFaults();
 else if(part=="end"){clearing();probes();quickStop();}
 else if(part=="reset")recovery();
 else powerCuts(part[4]-'0');
 CHECK(power::bytes<=12*1024);printf("wardrive %s: ok\n",part.c_str());
}
