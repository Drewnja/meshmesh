#include "card.h"

int main(){
  using namespace m9sd;
  {
    Card c;mount(c);
    assert(stats().writeHz==Base&&!stats().highSpeed&&c.crcOn);
    setFast(Fast);
    assert(stats().readHz==Base); // 40 MHz is refused before CMD6
    assert(switchHighSpeed()==Unsupported&&!c.fast); // not before the card is known
    assert(identify()&&switchHighSpeed()==HighSpeed&&c.fast);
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
    assert(identify()&&switchHighSpeed()==HighSpeed);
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
    Card refused;refused.refuse=true;mount(refused);identify();
    assert(switchHighSpeed()==Unsupported&&!refused.fast&&stats().writeHz==Base);
    Card once;once.loseSwitch=1;mount(once);identify();
    assert(switchHighSpeed()==HighSpeed&&once.fast);setFast(Fast);assert(sameRead(1,8)&&stats().lastHz==Fast);
    Card lost;lost.loseSwitch=3;mount(lost);identify();
    assert(switchHighSpeed()==Unknown&&lost.fast&&stats().highSpeed&&stats().readHz==Base);
    assert(defaultSpeed(false)&&!lost.fast&&!stats().highSpeed&&sameRead(1,8)&&lost.starts==1);
    puts("PASS cards without CMD6, refused switch, lost reply");
    sdcard_uninit(0);card=nullptr;
  }
  for(auto kind:{Card::WrongCrc,Card::NoToken})for(bool stuck:{false,true}){
    // Back to default speed without a mount, by CMD6 or by a restart, and in bounded time.
    Card c;c.inFast=kind;c.stuck=stuck;mount(c);setFast(0);
    assert(identify()&&switchHighSpeed()==HighSpeed&&c.fast);
    std::vector<uint8_t> block(4096);
    auto a=attempt(block.data(),8,8,Slow);
    assert(a.result==(kind==Card::NoToken?Attempt::NoData:Attempt::BadCrc)&&a.highSpeed&&!a.reply&&stats().writeHz==Base&&!stats().errors);
    double began=now;
    assert(defaultSpeed(false)&&!c.fast&&!stats().highSpeed&&stats().writeHz==Base&&stats().card);
    assert(now-began<600000&&c.starts==(stuck?2u:1u));
    assert(sameRead(5,16)&&!stats().errors&&stats().writeHz==Base);
    // The same in the middle of work: the transfer itself leaves the mode and still succeeds.
    assert(switchHighSpeed()==HighSpeed);setFast(Fast);
    assert(sameRead(700,8)&&!c.fast&&stats().rollbacks);
    const auto before=stats().rollbacks;
    assert(sameRead(701,1)&&stats().rollbacks==before);
    // Another card must not be taken for this one.
    c.cid=2;setBase(Base);
    assert(!defaultSpeed(true)&&disk->read(0,block.data(),1,1)==RES_NOTRDY);
    assert(!disk->init(0)&&sameRead(1,1));
    sdcard_uninit(0);card=nullptr;
  }
  puts("PASS card that does not read in High Speed: default speed again by CMD6 or a restart, no new mount");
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
