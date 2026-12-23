// The benchmark and the clock choice of src/M9SdCard.cpp with a folder as the card.
#include "M9SdCard.h"
#include "Hardware.h"
#include "Maps.h"
#include "SD.h"
#include <Preferences.h>
#include <cassert>
#include <filesystem>
#include <fstream>
#include <vector>
#include <sys/stat.h>
#include <unistd.h>
namespace fs_=std::filesystem;
static uint32_t clockUs=0;
uint32_t micros(){return clockUs+=700;}
uint32_t millis(){return clockUs/1000;}
static uint32_t nextId=0x1234abcd;
uint32_t esp_random(){return nextId;}
uint32_t mapCrc(uint32_t crc,const uint8_t* p,size_t n){while(n--){crc^=*p++;for(int b=0;b<8;b++)crc=(crc>>1)^((crc&1)?0xedb88320:0);}return crc;}
FakeCard SD;FakeHardware hardware;

// ---- the driver part
static uint8_t serial=1;      // another card
static uint32_t base=20000000,quick=0,limitHz=50000000,errors=0;
static bool hs=false,only=false;
static m9sd::Switch reply=m9sd::HighSpeed;
static unsigned rollbacks=0;
static bool rot=false,rotBase=false; // reads return wrong bytes that pass every check of the bus
static unsigned reads=0;
static bool fsinfo=true;
static uint32_t mostBase=0;  // highest write clock since the last check of it
namespace m9sd {
Stats stats(){Stats s;s.readHz=quick?quick:base;s.writeHz=base;s.lastHz=only||!quick?base:quick;s.errors=errors;s.highSpeed=hs;s.card=serial;s.rollbacks=rollbacks;return s;}
Switch switchHighSpeed(){hs=reply!=Unsupported;return reply;}
uint32_t identify(){return serial;}
bool defaultSpeed(bool){hs=false;quick=0;return true;}
void setFast(uint32_t hz){errors=0;quick=base>=Base&&(hz<=Base||hs)?hz:0;}
void setBase(uint32_t hz){base=hz;quick=0;mostBase=std::max(mostBase,hz);}
void forceBase(bool on){only=on;}
bool read(uint8_t* out,uint32_t sector,unsigned count){
  ++reads;
  while(quick&&!only&&quick>limitHz){quick=quick>Medium?Medium:quick>Base?Base:0;++errors;}
  if((!quick||only)&&base>limitHz)base=Slow,quick=0,++errors;
  for(unsigned i=0;i<count*512;i++)out[i]=uint8_t((sector+i/512)*31+i);
  if(sector==0){memset(out,0,512);out[454]=0;out[455]=8;} // the partition starts at 2048
  if(sector==2048){memset(out,0,512);out[14]=32;out[16]=2;out[36]=0;out[37]=4;out[13]=64;out[48]=1;out[67]=serial;}
  if(sector==2049&&fsinfo){memcpy(out+484,"rrAa",4);memset(out+488,0,4);out[488]=9;}
  if(rot&&quick&&!only)out[77]^=4;
  if(rotBase&&base>Slow)out[78]^=uint8_t(1+reads%7);
  return true;
}
Attempt attempt(uint8_t* out,uint32_t sector,unsigned count,uint32_t hz){
  Attempt a;a.hz=hz;a.highSpeed=hs;a.reply=0;a.token=0xfe;a.result=hz>limitHz?Attempt::BadCrc:Attempt::Good;
  const auto b=base,q=quick,l=limitHz,e=errors;base=Base;quick=hz;limitHz=~0u;read(out,sector,count);base=b;quick=q;limitHz=l;errors=e;
  return a;
}
bool readCached(uint8_t* out,uint32_t sector){return read(out,sector,1);}
}
using namespace m9sd;
static const std::string root=M9SD_ROOT;
static size_t files(){size_t n=0;for(auto& f:fs_::directory_iterator(root)){(void)f;++n;}return n;}
static std::string temporary(){for(auto& f:fs_::directory_iterator(root))if(f.path().string().find("sdtest")!=std::string::npos)return f.path().string();return "";}
// The list of files that may still exist: {number, card}.
static std::vector<uint32_t> list(){Preferences p;p.begin("meshmesh-ui");std::vector<uint32_t> v(p.getBytesLength("sd_tests")/4);p.getBytes("sd_tests",v.data(),v.size()*4);return v;}
static void store(const std::vector<uint32_t>& v){Preferences p;p.begin("meshmesh-ui");p.putBytes("sd_tests",v.data(),v.size()*4);}
static uint32_t stored(){auto v=list();return v.empty()?0:v[0];}
static void put(const std::string& name,const std::string& text){std::ofstream(name,std::ios::binary)<<text;}

int main(){
  fs_::create_directories(root);
  put(root+"/photo.jpg","mine");
  // Clock choice
  m9sd::begin();
  assert(limit()==Base&&tune(limit())&&stats().readHz==Base&&!hs); // nothing chosen: no High Speed
  assert(setLimit(Fast)==Accepted);m9sd::begin();
  assert(limit()==Fast&&tune(limit())&&stats().readHz==Fast&&stats().writeHz==Base);
  limitHz=30000000;assert(tune(Fast)&&stats().readHz==Medium&&stats().writeHz==Base);
  limitHz=25000000;assert(tune(Fast)&&stats().readHz==Base);
  limitHz=50000000;
  assert(setLimit(Slow)==Accepted&&limit()==Slow&&stats().readHz==Slow&&stats().writeHz==Slow);
  assert(setLimit(Fast)==Accepted&&stats().readHz==Fast&&stats().writeHz==Base);
  // 20 MHz itself does not hold: the slow clock stays.
  limitHz=10000000;base=Slow;quick=0;assert(tune(Fast)&&stats().writeHz==Slow&&stats().readHz==Slow);
  limitHz=50000000;base=1000000;assert(tune(Fast)&&stats().readHz==1000000);
  base=Base;hs=false;reply=Unknown;assert(tune(Fast)&&!hs&&stats().readHz==Base);
  // While running: 20 MHz instead of 4, and the answer is not a plain success.
  assert(setLimit(Fast)==Lowered&&stats().readHz==Base&&stats().writeHz==Base&&limit()==Fast);
  assert(command("sd speed auto")=="OK SD read clock 20000000 below the limit");
  limitHz=10000000;assert(setLimit(Fast)==Lowered&&stats().readHz==Slow);limitHz=50000000;
  reply=Unsupported;assert(tune(Fast)&&stats().readHz==Base);
  reply=HighSpeed;rot=true;assert(tune(Fast)&&stats().readHz==Base&&!quick);rot=false; // wrong data despite good CRCs
  assert(setLimit(Medium)&&stats().readHz==Medium);
  m9sd::begin();assert(limit()==Medium&&setLimit(Fast));
  puts("PASS clock limit, fallbacks and saved choice");

  // File test
  assert(startBench()&&running()&&stored()==nextId);
  unsigned steps=0;
  while(running()){m9sd::tick();++steps;assert(steps<2000);}
  assert(bench().phase==Done&&bench().write>0&&bench().read>0&&bench().check>0&&bench().size==4194304);
  assert(steps==3*256&&files()==1&&!stored()&&bench().checkHz==Base);
  assert(startBench());
  assert(!startBench()&&running()); // one at a time
  assert(!setLimit(Slow));
  for(int i=0;i<300;i++)m9sd::tick();
  assert(bench().phase==Reading&&files()==2);
  cancel();
  assert(bench().phase==Cancelled&&files()==1&&!stored());
  // Damaged data
  assert(startBench());
  while(bench().phase==Writing)m9sd::tick();
  {std::fstream f(temporary(),std::ios::in|std::ios::out|std::ios::binary);f.seekp(1000000);f.put(1);f.put(2);f.put(3);}
  while(running())m9sd::tick();
  assert(bench().phase==Failed&&bench().fault==WrongData&&files()==1&&!stored());
  // The bytes are wrong at 20 MHz too: 4 MHz from now on, also after a restart.
  assert(stats().readHz==Slow&&stats().writeHz==Slow&&limit()==Slow);
  m9sd::begin();assert(limit()==Slow&&setLimit(Fast)==Accepted);
  SD.space=3000000;assert(!startBench()&&bench().fault==NoSpace&&files()==1&&!stored());
  // No count of free space on the card: it is not asked for, a full card ends the write.
  fsinfo=false;assert(startBench());cancel();fsinfo=true;SD.space=64000000;
  hardware.sdOk=false;assert(!startBench()&&bench().fault==NoCard);hardware.sdOk=true;
  puts("PASS file test: result, cancel, damage, no space; the temporary file is always removed");

  // After a power cut
  char name[64];snprintf(name,sizeof name,"/meshmesh-sdtest-%08x.tmp",nextId);
  assert(startBench());m9sd::tick();
  const auto own=list();assert(own.size()==2&&own[0]==nextId);
  const std::string left=temporary();
  std::string copy;{std::ifstream f(left,std::ios::binary);copy.assign(std::istreambuf_iterator<char>(f),{});}
  cancel();
  put(left,copy);store(own);clean();
  assert(files()==1&&!stored());
  put(left,"");store(own);clean();assert(files()==1&&!stored());
  // Not our contents, or a name that is already taken: leave it alone.
  put(left,"somebody else's file");store(own);clean();
  assert(files()==2&&!stored());
  assert(!startBench()&&bench().fault==CardError&&files()==2&&!stored());
  std::ifstream same(left);std::string text;std::getline(same,text);assert(text=="somebody else's file");
  fs_::remove(left);
  // Another card in the slot: the number waits for its own card and does not stop a test here.
  store(own);serial=2;clean();assert(list()==own);
  ++nextId;assert(startBench()&&list().size()==4);cancel();assert(list()==own&&!bench().leftover);
  put(left,copy);serial=1;clean();assert(files()==1&&list().empty());
  // Cards that never return leave the list after four newer ones.
  for(uint8_t i=10;i<16;i++){serial=i;++nextId;assert(startBench());auto now=list();cancel();store(now);}
  assert(list().size()==8&&list()[6]==nextId);store({});serial=1;
  // A file that cannot be removed keeps its number, is reported and stops the next test.
  if(geteuid()){
    assert(startBench());m9sd::tick();const auto kept=list();
    chmod(root.c_str(),0555);cancel();
    assert(bench().phase==Cancelled&&bench().leftover&&list()==kept&&files()==2);
    assert(command("sd").indexOf("\"leftover\":true")>0);
    ++nextId;assert(!startBench()&&bench().fault==CardError&&list()==kept);
    chmod(root.c_str(),0755);
    assert(startBench()&&files()==2&&stored()==nextId);cancel();assert(files()==1&&list().empty()&&!bench().leftover);
  }
  puts("PASS leftover removed only with its own number; other files untouched");

  assert(startRaw());
  steps=0;while(running()){m9sd::tick();++steps;}
  assert(bench().phase==Done&&steps==96&&files()==1&&bench().read>0);
  // Wrong bytes at 40 MHz only: 20 MHz at once, saved.
  rot=true;assert(startRaw());m9sd::tick();assert(bench().phase==Failed&&bench().fault==WrongData&&!bench().errors);rot=false;
  assert(stats().readHz==Base&&stats().writeHz==Base&&limit()==Base);
  m9sd::begin();assert(limit()==Base);
  // Not even 20 MHz: 4 MHz for writes as well.
  assert(setLimit(Fast)==Accepted&&startRaw());rotBase=true;mostBase=0;m9sd::tick();
  assert(bench().fault==WrongData&&stats().writeHz==Slow&&limit()==Slow&&mostBase<=Slow);rotBase=false;
  // The 1 MHz fallback of a difficult card is not raised.
  base=1000000;quick=0;rot=true;assert(startRaw());quick=1000000;m9sd::tick();rot=false;
  assert(bench().fault==WrongData&&stats().writeHz==1000000);
  base=Base;assert(setLimit(Fast)==Accepted&&startRaw());cancel();assert(bench().raw&&!bench().leftover);
  rot=true;assert(startRaw());m9sd::tick();rot=false;
  assert(command("sd").indexOf("\"fault\":\"mismatch\"")>0&&command("sd speed 7").startsWith("ERR"));
  puts("PASS read-only comparison, lower clock after wrong data, USB report");
  std::ifstream mine(root+"/photo.jpg");std::getline(mine,text);assert(text=="mine");
  fs_::remove_all(root);
}
