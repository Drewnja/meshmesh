#include "driver.cpp"
#include <map>
#include <random>
#include <deque>
#include <vector>

// ---- clock, bus and card
static double now=0; // microseconds
uint32_t millis(){return uint32_t(now/1000);}
void delay(uint32_t ms){now+=ms*1000.0;}
void pinMode(int,int){}
spi_t fakeBus;FakeSpi GPSPI2;const ff_diskio_impl_t* disk=nullptr;
static std::mt19937 rng(7);

struct Card {
  static constexpr uint32_t Sectors=65536;
  // Faults
  bool present=true,cmd6=true,class10=true,refuse=false;
  int loseSwitch=0;             // replies to CMD6 that get lost
  bool noCrc=false;            // an old card: CMD59 is unknown
  uint32_t cleanHz=50000000;  // the wiring: above it bytes get damaged
  double noise=.01;
  uint32_t badSector=~0u;
  // State
  bool powered=false,selected=false,idle=true,appNext=false,crcOn=false,fast=false;
  int streaming=-1;           // sector of the running CMD18
  int writing=0;              // 1: one block, 2: several
  uint32_t writeAt=0;
  std::vector<uint8_t> in,packet;
  std::deque<uint8_t> out;
  std::map<uint32_t,std::vector<uint8_t>> cells;
  unsigned commands=0,multi=0,writes=0;

  std::vector<uint8_t>& cell(uint32_t n){
    auto& c=cells[n];
    if(c.empty()){c.resize(512);std::mt19937 r(n*7919+1);for(auto& b:c)b=uint8_t(r());}
    return c;
  }
  void block(const std::vector<uint8_t>& d){
    out.push_back(0xff);out.push_back(0xfe);out.insert(out.end(),d.begin(),d.end());
    uint16_t crc=CRC16((const char*)d.data(),d.size());out.push_back(crc>>8);out.push_back(uint8_t(crc));
  }
  void readBlock(uint32_t n){if(n==badSector){out.push_back(0xff);out.push_back(4);streaming=-1;}else block(cell(n));}
  void run(){
    const uint8_t cmd=packet[0]&63;
    const uint32_t arg=uint32_t(packet[1])<<24|packet[2]<<16|packet[3]<<8|packet[4];
    const bool app=appNext;appNext=false;
    const bool crcOk=uint8_t(CRC7((const char*)packet.data(),5)<<1|1)==packet[5];
    ++commands;
    out.clear();
    const uint8_t base=idle?1:0;
    if((crcOn||cmd==0||cmd==8)&&!crcOk){streaming=streaming<0?-1:streaming;out.push_back(base|8);return;}
    if(!powered&&cmd!=0)return;
    if(streaming>=0&&cmd!=12){out.push_back(base|4);return;} // still sending: anything else is illegal
    auto r1=[&](uint8_t v=0){out.push_back(0xff);out.push_back(base|v);};
    if(cmd==0){powered=idle=true;fast=crcOn=false;streaming=-1;writing=0;out.push_back(0xff);out.push_back(1);return;}
    if(app&&cmd==41){idle=false;out.push_back(0);return;}
    if(app&&(cmd==42||cmd==23)){r1();return;}
    switch(cmd){
    case 8:r1();out.insert(out.end(),{0,0,1,0xaa});break;
    case 58:r1();out.insert(out.end(),{0xc0,0xff,0x80,0});break;
    case 59:if(noCrc)r1(4);else{crcOn=arg&1;r1();}break;
    case 55:appNext=true;r1();break;
    case 13:r1();out.push_back(0);break;
    case 9:{
      std::vector<uint8_t> csd(16);
      csd[0]=0x40;csd[3]=fast?0x5a:0x32;csd[4]=class10?0x5b:0x1b;csd[5]=0x59;
      const uint32_t size=Sectors/1024-1;csd[7]=size>>16;csd[8]=size>>8;csd[9]=size;
      r1();block(csd);break;}
    case 6:{
      if(!cmd6){r1(4);break;}
      assert((arg&0x7ffffff0)==0x00fffff0); // no other function group is touched
      std::vector<uint8_t> s(64);s[1]=100;s[13]=3;
      const bool change=arg>>31,ok=(arg&15)==1&&!(change&&refuse);
      s[16]=ok?1:15;
      if(change&&ok)fast=true;
      r1();if(change&&loseSwitch)--loseSwitch;else block(s);
      break;}
    case 12:streaming=-1;out.insert(out.end(),{0xff,base,0,0});break;
    case 16:r1();break;
    case 17:r1();readBlock(arg);break;
    case 18:r1();streaming=arg;++multi;break;
    case 24:case 25:
      assert(fakeBus.divider<=25000000); // the write clock never rises
      r1();writing=cmd-23;writeAt=arg;in.clear();break;
    default:r1(4);
    }
  }
  uint8_t swap(uint8_t mosi){
    if(!present||!selected)return 0xff;
    uint8_t miso=0xff;
    if(streaming>=0&&out.empty()&&packet.empty())readBlock(streaming++);
    if(!out.empty()){miso=out.front();out.pop_front();}
    if(writing&&packet.empty()){
      if(in.empty()&&mosi==0xfd){writing=0;out.push_back(0);return miso;}
      if(!in.empty()||mosi==(writing==1?0xfe:0xfc)){
        in.push_back(mosi);
        if(in.size()==515){
          const uint16_t crc=CRC16((const char*)in.data()+1,512);
          const bool good=!crcOn||(in[513]==crc>>8&&in[514]==uint8_t(crc));
          if(good){cells[writeAt++].assign(in.begin()+1,in.begin()+513);++writes;}
          out.push_back(good?0xe5:0xeb);out.push_back(0);
          in.clear();if(writing==1)writing=0;
        }
        return miso;
      }
    }
    if(!packet.empty()||(mosi&0xc0)==0x40){
      packet.push_back(mosi);
      if(packet.size()==6){run();packet.clear();}
    }
    return miso;
  }
  uint8_t damage(uint8_t v){
    const uint32_t hz=fakeBus.divider;
    // Default speed answers on the falling edge and has no time for more than 25 MHz.
    const bool bad=hz>cleanHz||hz>(fast?50000000u:25000000u);
    if(bad&&std::uniform_real_distribution<>(0,1)(rng)<(hz>cleanHz?noise:.3))v^=1<<(rng()&7);
    return v;
  }
  void select(bool on){selected=on;packet.clear();if(!on&&streaming<0)out.clear();}
};
static Card* card=nullptr;
uint8_t exchange(uint8_t v){
  assert(fakeBus.divider);now+=8e6/fakeBus.divider;
  return card->damage(card->swap(card->damage(v)));
}
void digitalWrite(int,int level){card->select(!level);}
void FakeSpi::Usr::operator=(int){
  auto* bytes=(uint8_t*)GPSPI2.data_buf;
  for(unsigned i=0;i<(GPSPI2.ms_dlen.ms_data_bitlen+1)/8;i++)bytes[i]=exchange(bytes[i]);
}

// ---- checks
static SPIClass spi;
static void mount(Card& c){
  if(card)sdcard_uninit(0);
  card=&c;
  assert(!sdcard_init(48,&spi,m9sd::Base));
  assert(!disk->init(0));
  m9sd::setBase(m9sd::Base);
}
static std::vector<uint8_t> truth(uint32_t sector,unsigned count){
  std::vector<uint8_t> all;
  for(unsigned i=0;i<count;i++){auto& c=card->cell(sector+i);all.insert(all.end(),c.begin(),c.end());}
  return all;
}
static bool sameRead(uint32_t sector,unsigned count){
  std::vector<uint8_t> got(count*512+1);
  // An odd address: the block loop must not depend on the buffer's alignment.
  return disk->read(0,got.data()+1,sector,count)==RES_OK&&!memcmp(got.data()+1,truth(sector,count).data(),count*512);
}

int main(){
  using namespace m9sd;
  {
    Card c;mount(c);
    assert(stats().writeHz==Base&&!stats().highSpeed&&c.crcOn);
    setFast(Fast);
    assert(stats().readHz==Base); // 40 MHz is refused before CMD6
    assert(switchHighSpeed()==HighSpeed&&c.fast);
    setFast(Fast);
    for(int i=0;i<300;i++){
      const unsigned count=1+rng()%32;
      assert(sameRead(rng()%(Card::Sectors-64),count));
    }
    assert(stats().readHz==Fast&&stats().lastHz==Fast&&!stats().errors);
    // Writes stay at 20 MHz (the card asserts it) and are visible at once through the cache.
    std::vector<uint8_t> text(512*4);
    for(int i=0;i<400;i++){
      const uint32_t at=100+rng()%64;const unsigned count=1+rng()%4;
      if(rng()%3)assert(sameRead(at,1+rng()%4));
      for(auto& b:text)b=uint8_t(rng());
      assert(disk->write(0,text.data(),at,count)==RES_OK);
      assert(!memcmp(truth(at,count).data(),text.data(),count*512)&&sameRead(at,1)&&sameRead(at,count));
    }
    assert(!stats().errors&&stats().writeHz==Base);
    forceBase(true);assert(sameRead(9000,8)&&stats().lastHz==Base);
    forceBase(false);assert(sameRead(9000,8)&&stats().lastHz==Fast);
    puts("PASS High Speed reads at 40 MHz, writes at 20 MHz, coherent cache");

    // A folder walk: one sector per request, as FatFs does it.
    c.commands=0;
    for(uint32_t s=20000;s<20160;s++)assert(sameRead(s,1));
    const unsigned first=c.commands;
    for(uint32_t s=20000;s<20160;s++)assert(sameRead(s,1));
    assert(first<=2*22&&c.commands==first);
    printf("PASS 160-sector folder walk: %u commands instead of 160, again 0\n",first);

    // Sectors ahead that cannot be read are not an error of the sector asked for.
    c.badSector=30005;
    assert(sameRead(30000,1));
    c.commands=0;
    assert(sameRead(30001,1)&&c.commands<=5); // one attempt ahead, then the sector itself
    c.commands=0;
    assert(sameRead(30002,1)&&sameRead(30003,1)&&sameRead(30004,1)&&c.commands==3); // no more attempts here
    assert(stats().readHz==Fast&&stats().writeHz==Base&&!stats().errors);
    // A bad sector that is asked for is an error, but the clock is not to blame.
    std::vector<uint8_t> several(512*8);
    assert(disk->read(0,several.data(),30005,1)==RES_ERROR&&disk->read(0,several.data(),30000,8)==RES_ERROR);
    assert(stats().readHz==Fast&&stats().writeHz==Base&&!stats().errors&&sameRead(30006,8)&&stats().lastHz==Fast);
    c.badSector=~0u;
    // The last sectors of the card: nothing is requested past the end.
    for(uint32_t s=Card::Sectors-20;s<Card::Sectors;s++)assert(sameRead(s,1));

    // Another card in the slot: the old directory must not survive the new start.
    c.present=false;
    assert(disk->status(0)&STA_NOINIT);
    Card other;for(uint32_t s=20000;s<20016;s++)other.cells[s].assign(512,uint8_t(s));
    card=&other;
    assert(!disk->init(0));
    assert(sameRead(20000,1)&&sameRead(20001,1)&&sameRead(20002,1)&&!stats().highSpeed&&stats().readHz<=Base);
    puts("PASS read-ahead limits, bad sector, replaced card");
    card=&other;sdcard_uninit(0);card=nullptr;
  }
  struct Case {uint32_t clean;double noise;uint32_t expected;};
  for(auto v:{Case{39000000,.01,Medium},Case{39000000,.0005,Medium},Case{39000000,1,Medium},Case{25000000,.02,Base},Case{19000000,.02,Slow}}){
    Card c;mount(c);
    assert(switchHighSpeed()==HighSpeed);
    c.cleanHz=v.clean;c.noise=v.noise;
    setFast(Fast);
    for(int i=0;i<400;i++)assert(sameRead(rng()%(Card::Sectors-64),1+rng()%32)); // never wrong, never an error
    assert(stats().readHz==v.expected&&stats().errors);
    assert(stats().writeHz==(v.expected==Slow?Slow:Base));
    printf("PASS noise above %u MHz (%g per byte): data intact, reads settle at %.1f MHz\n",v.clean/1000000,v.noise,v.expected/1e6);
    sdcard_uninit(0);card=nullptr;
  }
  {
    Card old;old.class10=old.cmd6=false;mount(old);
    assert(switchHighSpeed()==Unsupported&&!stats().highSpeed);
    setFast(Fast);assert(stats().readHz==Base);
    setFast(Base);assert(sameRead(500,16)&&sameRead(77,1)&&stats().readHz==Base&&!stats().errors);
    Card no6;no6.cmd6=false;mount(no6);
    assert(switchHighSpeed()==Unsupported&&stats().writeHz==Base);
    Card refused;refused.refuse=true;mount(refused);
    assert(switchHighSpeed()==Unsupported&&!refused.fast&&stats().writeHz==Base);
    Card once;once.loseSwitch=1;mount(once);
    assert(switchHighSpeed()==HighSpeed&&once.fast);setFast(Fast);assert(sameRead(1,8)&&stats().lastHz==Fast);
    Card lost;lost.loseSwitch=99;mount(lost);
    assert(switchHighSpeed()==Unknown&&!stats().highSpeed&&stats().writeHz==Base);
    // The owner of the driver restarts the card after Unknown.
    lost.loseSwitch=0;mount(lost);
    assert(!lost.fast&&sameRead(1,8));
    puts("PASS cards without CMD6, refused switch, lost reply");
    sdcard_uninit(0);card=nullptr;
  }
  {
    // Without CRC neither side notices a damaged block: such a card never leaves the driver's 4 MHz.
    Card old;old.noCrc=true;old.cleanHz=19000000;old.noise=.001;mount(old);
    assert(!old.crcOn&&stats().writeHz==Slow);
    setBase(Base);assert(stats().writeHz==Slow);
    assert(switchHighSpeed()==Unsupported);setFast(Fast);assert(stats().readHz==Slow);
    std::vector<uint8_t> text(512*4);
    for(int i=0;i<200;i++){
      const uint32_t at=100+rng()%64;const unsigned count=1+rng()%4;
      for(auto& b:text)b=uint8_t(rng());
      assert(disk->write(0,text.data(),at,count)==RES_OK);
      assert(!memcmp(truth(at,count).data(),text.data(),count*512)&&sameRead(at,count));
    }
    puts("PASS card without CRC: 4 MHz only, 200 writes intact on a bus that is noisy at 20 MHz");
    sdcard_uninit(0);card=nullptr;
  }
}
