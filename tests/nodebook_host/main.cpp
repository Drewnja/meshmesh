// The M9 node catalogue: thousands of synthetic nodes, limits, power cuts at every storage operation.
#include "NodeBook.h"
#include "M9CatalogPage.h"
#include "Hardware.h"
#include <LittleFS.h>
#include <SD.h>
#include <esp_heap_caps.h>
#include <map>
#include <set>
static uint32_t now=1000;
uint32_t millis(){return now;}
#define CHECK(x) do{if(!(x)){printf("FAIL %s:%d: %s\n",__FILE__,__LINE__,#x);exit(1);}}while(0)
using namespace nodebook;
struct Key{uint8_t b[32];};
static Key key(uint32_t i){Key k;uint32_t x=i*2654435761u+12345;for(auto& b:k.b){x^=x<<13;x^=x>>17;x^=x<<5;b=x>>9;}memcpy(k.b+28,&i,4);return k;}
static uint64_t id(uint32_t i){Node n;memcpy(n.key,key(i).b,32);return n.id();}
static bool hear(uint32_t i,uint8_t type=2,uint32_t advert=100,const char* name=nullptr,int32_t shift=0){
 char text[32];snprintf(text,sizeof text,"Node %u",i);Heard h;h.now=true;h.rssi=-90;h.snr=5.25f;h.hops=3;
 uint8_t path[4]={1,2,3,uint8_t(i)};
 return note(key(i).b,name?name:text,type,advert,55000000+int32_t(i*100)+shift,49000000+int32_t(i*50),0x42,path,h);}
static void run(unsigned ms){for(uint32_t end=now+ms;int32_t(now-end)<0;now+=5)tick();}
static void settle(){for(int i=0;i<400000;i++){now+=5;tick();auto s=status();if(!s.loading&&!s.saving&&!s.unsaved)return;}CHECK(!"settles");}
static void boot(){fakePsram=8<<20;power::cut=false;power::budget=-1;begin();}
static void reboot(){boot();for(int i=0;i<400000&&status().loading;i++){now+=5;tick();}CHECK(!status().loading);}
static void wipe(){SD=fs::FS();LittleFS=fs::FS();hardware.sdOk=hardware.fsOk=true;boot();settle();CHECK(!count());}

static void basics(){
 wipe();CHECK(hear(1));CHECK(!persisted(key(1).b));CHECK(hear(2,1));CHECK(count()==2&&status().unsaved==2&&status().card);
 auto* n=find(id(1));CHECK(n&&n==find(key(1).b)&&!strcmp(n->name,"Node 1")&&n->type==2&&n->pathLength==0x42&&n->path[3]==1&&n->snr==21&&n->rssi==-90&&n->seen&&n->first);
 settle();reboot();CHECK(count()==2&&persisted(key(1).b));n=find(id(1));CHECK(n&&n->pathLength==0x42&&n->hops==3&&n->flags&FlagSignal);
 // A replayed or older advert does not move or rename a node, a newer one does; a missing position keeps the old.
 uint32_t seen=n->seen;int32_t lat=n->lat;
 hear(1,2,50,"Replay",9000);n=find(id(1));CHECK(!strcmp(n->name,"Node 1")&&n->lat==lat&&n->seen>=seen);
 hear(1,2,200,"Renamed",9000);n=find(id(1));CHECK(!strcmp(n->name,"Renamed")&&n->lat==lat+9000);
 note(key(1).b,"No place",2,300,0,0,255,nullptr,{});n=find(id(1));CHECK(n->lat==lat+9000&&!strcmp(n->name,"No place")&&n->pathLength==0x42);
 note(key(1).b,"Tournament",1,0,0,0,255,nullptr,{});CHECK(find(id(1))->type==2);
 resetPath(key(1).b);settle();reboot();CHECK(find(id(1))->pathLength==255&&!strcmp(find(id(1))->name,"No place"));
 // Bad input.
 uint8_t zero[32]={};CHECK(!note(zero,"x",2,1,0,0,255,nullptr,{})&&!note(key(9).b,"x",0,1,0,0,255,nullptr,{})&&!note(key(9).b,"x",5,1,0,0,255,nullptr,{}));
 uint8_t longPath[64]={};note(key(9).b,"Far",2,1,0,0,0x40|40,longPath,{});CHECK(find(id(9))->pathLength==255);
 // Deleted by the user: stays deleted, comes back with its next advert.
 CHECK(forget(id(2))&&!find(id(2))&&!forget(id(2)));settle();reboot();CHECK(!find(id(2))&&count()==2);
 hear(2,1,1);CHECK(find(id(2))&&find(id(2))->advert==1);settle();reboot();CHECK(find(id(2)));
 const Node* first;auto k=key(1);CHECK(match(k.b,2,&first)==1&&first==find(id(1))&&match(key(2).b,2)==0);
 CHECK(status().damaged==0&&!SD.exists("/meshmesh/nodes.next")&&!SD.exists("/meshmesh/nodes.old"));
}
static void thousands(){
 wipe();for(unsigned i=0;i<4000;i++){CHECK(hear(i));if(i%40==0)run(50);}
 settle();CHECK(count()==4000);reboot();CHECK(count()==4000&&!status().dropped);
 for(unsigned i=0;i<4000;i++)CHECK(find(id(i))&&find(id(i))->lat==55000000+int32_t(i*100));
 // A long session: only the time changes. The journal stays bounded and is written rarely.
 for(int hour=0;hour<60;hour++){for(unsigned i=0;i<200;i++)hear(i,2,1000+hour);run(3600000/20);for(int j=0;j<20;j++){now+=90000;tick();}settle();}
 for(int i=0;i<2000;i++){now+=60000;tick();run(100);}
 CHECK(SD.disk["/meshmesh/nodes.bin"].size()<=(2*4000+1024)*sizeof(Node));reboot();CHECK(count()==4000&&find(id(5))->advert==1059);
 // Full: the longest unheard repeater gives way, chat contacts stay.
 time_t t=time(nullptr);(void)t;
 for(unsigned i=5000;i<5400;i++)CHECK(hear(i,1));CHECK(count()==Max&&status().dropped==304);
 for(unsigned i=5000;i<5400;i++)CHECK(find(id(i)));
 settle();reboot();CHECK(count()==Max);
 {
  CatalogPage page;CHECK(!page.begin("nodes 4096 0")&&!page.begin("nodes 1 0"));
  CHECK(page.begin("nodes 0 0"));size_t n=0;auto b=page.peek(n);
  CHECK(n==12+32*106&&!memcmp(b,"N9",2)&&b[2]&&!b[3]&&!memcmp(b+12,at(0)->key,32));
  if(const char* root=getenv("M9_PAGES")){
   FILE* file=fopen((std::string(root)+"/catalog").c_str(),"wb");
   CHECK(file&&fwrite(b,1,n,file)==n&&!fclose(file));
  }
  unsigned long long fingerprint;memcpy(&fingerprint,b+4,8);char cmd[64];
  snprintf(cmd,sizeof cmd,"nodes 0 %016llx",fingerprint);
  CHECK(page.begin(cmd));b=page.peek(n);CHECK(n==12&&b[3]);
  CHECK(page.begin("nodes 4064 0"));b=page.peek(n);CHECK(!b[2]&&n==12+32*106);
 }
 for(unsigned i=5000;i<5400;i++)CHECK(find(id(i)));
 CHECK(power::most==1&&power::bytes<=2048);
 // Deletions in a crowded hash table leave every other node reachable.
 std::set<uint32_t> gone;for(unsigned i=5000;i<5400;i+=3){CHECK(forget(id(i)));gone.insert(i);}
 settle();for(int i=0;i<3;i++)reboot();
 for(unsigned i=5000;i<5400;i++)CHECK(!!find(id(i))==!gone.count(i));
 unsigned seen=0;for(unsigned i=0;i<slots();i++)if(at(i)){seen++;CHECK(find(at(i)->id())==at(i)&&spotAt(i));}CHECK(seen==count());
}
// Whatever was reported saved survives a cut at any operation; deleted nodes do not return after a finished swap.
static void cuts(){
 wipe();for(unsigned i=0;i<150;i++)hear(i);settle();
 for(unsigned r=0;r<9;r++){for(unsigned i=0;i<60;i++)hear(i,2,500+r,nullptr,r+1);settle();}
 CHECK(forget(id(149)));settle();
 Disk before=SD.disk;unsigned points=0;bool swapped=false,finished=false;
 for(long budget=0;!finished;budget++)for(size_t torn:{size_t(0),size_t(1),size_t(128),size_t(700),size_t(1920)}){
  SD.disk=before;reboot();power::budget=budget;power::torn=torn;
  std::map<unsigned,uint32_t> saved;for(unsigned i=0;i<149;i++)saved[i]=find(id(i))->advert;
  uint32_t advert=2000;
  for(int round=0;round<25&&!power::cut;round++){
   ++advert;for(unsigned i=0;i<70;i++)hear(i,2,advert,nullptr,round+20);
   if(round==3)hear(1000);
   for(int i=0;i<2000&&!power::cut;i++){now+=50;tick();if(!status().unsaved&&!status().saving)break;}
   if(!power::cut&&!status().unsaved){for(unsigned i=0;i<70;i++)saved[i]=advert;if(round>=3)saved[1000]=100;}
  }
  finished=!power::cut;points++;
  for(int again=0;again<2;again++){
   reboot();
   for(auto& s:saved){auto* n=find(id(s.first));if(!n||n->advert<s.second){printf("budget %ld torn %zu again %d node %u: %d %u < %u, files",budget,torn,again,s.first,n!=nullptr,n?n->advert:0,s.second);for(auto& f:SD.disk)printf(" %s=%zu",f.first.c_str(),f.second.size());puts("");}CHECK(n&&n->advert>=s.second);}
   CHECK(!find(id(149))&&!status().damaged);swapped|=!SD.exists("/meshmesh/nodes.old");settle();
  }
  CHECK(!SD.exists("/meshmesh/nodes.next")&&!SD.exists("/meshmesh/nodes.old"));
 }
 CHECK(swapped);printf("  power cuts at %u points\n",points);
}
static void damage(){
 wipe();for(unsigned i=0;i<100;i++)hear(i);settle();
 auto& f=SD.disk["/meshmesh/nodes.bin"];f[128*10+5]^=1;f.resize(f.size()-30); // one bad record and a torn tail
 reboot();CHECK(count()==98&&status().damaged==1);hear(200);settle();
 CHECK(SD.exists("/meshmesh/nodes.damaged")&&SD.disk["/meshmesh/nodes.bin"].size()%128==0);reboot();CHECK(count()==99&&!status().damaged);
 // A full or removed card: nodes stay in memory and are saved when it works again; no growing file.
 SD.full=true;for(unsigned i=300;i<330;i++)hear(i);run(120000);CHECK(status().failed&&count()==129&&status().unsaved>=30);
 SD.full=false;run(40000);settle();CHECK(!status().failed);reboot();CHECK(count()==129);
}
static void fallback(){
 // No card: the internal storage, fewer nodes; the card takes them over later.
 wipe();for(unsigned i=0;i<50;i++)hear(i,2,900);settle();
 hardware.sdOk=false;reboot();CHECK(count()==0&&!status().card);CHECK(hear(39)&&toggleFavorite(id(39)));for(unsigned i=40;i<700;i++)hear(i,2,901);CHECK(count()==MaxInternal);settle();
 CHECK(LittleFS.disk["/meshmesh/nodes.bin"].size()<=(2*MaxInternal+1100)*sizeof(Node));reboot();CHECK(count()==MaxInternal);
 CHECK(find(id(39))&&(find(id(39))->flags&FlagFavorite));
 CHECK(hear(39,2,999)&&(find(id(39))->flags&FlagFavorite));
 CHECK(toggleFavorite(id(39)));settle();reboot();CHECK(find(id(39))&&!(find(id(39))->flags&FlagFavorite));
 hear(9999,1);settle();hardware.sdOk=true;reboot();CHECK(count()>=MaxInternal&&find(id(0))&&find(id(9999))&&status().card);
 settle();run(10000);CHECK(!LittleFS.exists("/meshmesh/nodes.bin"));reboot();CHECK(find(id(0))&&find(id(9999)));
 // No storage and too little memory: a list for the session, never a crash.
 hardware.sdOk=hardware.fsOk=false;boot();CHECK(hear(1)&&!persisted(key(1).b)&&count()==1&&forget(id(1))&&!count());flush();
 boot();fakePsram=(768<<10)+20000;for(unsigned i=0;i<500;i++)hear(i);CHECK(count()>0&&count()<=128);fakePsram=8<<20;
}
static void early(){
 // Contacts restored before the files are read, and a restart right after.
 wipe();for(unsigned i=0;i<300;i++)hear(i,2,100);settle();
 boot();CHECK(status().loading);CHECK(hear(5,2,300,"Early"));CHECK(hear(777));
 note(key(6).b,"Active",2,100,0,0,255,nullptr,{});flush();
 CHECK(count()==301&&!strcmp(find(id(5))->name,"Early")&&find(id(6))->lat);reboot();CHECK(count()==301&&!strcmp(find(id(5))->name,"Early")&&find(id(777)));
 // Power off while the snapshot is being written.
 for(unsigned r=0;r<5;r++){for(unsigned i=0;i<300;i++)hear(i,2,400+r,nullptr,r+1);for(int i=0;i<3000&&!status().saving;i++){now+=50;tick();if(!status().unsaved)break;}
  if(status().saving)hear(888);flush();CHECK(!status().unsaved);}
 reboot();CHECK(find(id(299))->advert==404);
}
static void geometry(){
 Spot a=spot(55.75,179.9999),b=spot(55.75,-179.9999);CHECK(int32_t(b.x-a.x)>0&&int32_t(b.x-a.x)<3000);
 CHECK(spot(85.05112878,0).y<100&&spot(-85.05112878,0).y>UINT32_MAX-100&&spot(0,0).x==0x80000000u);
 Node n;n.lat=90000000;n.lon=1;CHECK(!n.positioned());n.lat=0;n.lon=0;CHECK(!n.positioned());
}
#include "radio.inc"
int main(){extendedRadio();puts("extended radio catalogue");basics();puts("basics");thousands();puts("thousands");cuts();puts("cuts");damage();puts("damage");fallback();puts("fallback");early();puts("early");geometry();puts("node catalogue passed");}
