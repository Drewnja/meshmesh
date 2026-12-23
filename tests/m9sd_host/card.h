#pragma once
// An SPI card behind the patched driver, byte by byte, on a bus that may damage them.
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
  // The card of the M9 of 23 December 2026: it accepts High Speed and then gives no valid data at any clock.
  enum {Reads,WrongCrc,NoToken} inFast=Reads;
  bool stuck=false;            // CMD6 does not lead back, only CMD0 does
  uint8_t cid=1;
  unsigned starts=0,switches=0;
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
    if(fast&&inFast==NoToken)return;
    out.push_back(0xff);out.push_back(0xfe);out.insert(out.end(),d.begin(),d.end());
    uint16_t crc=CRC16((const char*)d.data(),d.size());out.push_back(crc>>8);out.push_back(uint8_t(crc));
    if(fast&&inFast==WrongCrc)out[out.size()-10]^=1;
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
    if(cmd==0){powered=idle=true;++starts;fast=crcOn=false;streaming=-1;writing=0;out.push_back(0xff);out.push_back(1);return;}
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
    case 10:{std::vector<uint8_t> v(16,cid);r1();block(v);break;}
    case 6:{
      if(!cmd6){r1(4);break;}
      assert((arg&0x7ffffff0)==0x00fffff0); // no other function group is touched
      std::vector<uint8_t> s(64);s[1]=100;s[13]=3;
      const bool change=arg>>31;const unsigned f=arg&15;
      if(f==15)s[16]=fast; // the current function
      else{
        s[16]=f<2&&!(change&&(f?refuse:stuck))?f:15;
      }
      r1();if(change&&loseSwitch)--loseSwitch;else block(s); // still with the old timing
      if(change&&s[16]<2){fast=s[16];switches+=fast;}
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
