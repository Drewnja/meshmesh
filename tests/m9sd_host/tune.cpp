// The clock choice of src/M9SdCard.cpp on the patched driver: the start, the owner's choice, reads and writes.
#include "card.h"
uint32_t micros(){return uint32_t(now);}
void setSectors(uint32_t);uint32_t saved(const char*);void forgetAll();std::string report(const char*);

using namespace m9sd;
static bool has(const char* part){return report("sd").find(part)!=std::string::npos;}
static void works(){
  std::vector<uint8_t> text(2048);
  for(int i=0;i<40;i++){
    const uint32_t at=5000+rng()%64;for(auto& b:text)b=uint8_t(rng());
    assert(disk->write(0,text.data(),at,4)==RES_OK&&!memcmp(truth(at,4).data(),text.data(),2048)&&sameRead(at,1+rng()%8));
  }
}
static void boot(Card& c){mount(c);m9sd::begin();assert(tune(limit()));}

int main(){
  setSectors(Card::Sectors);
  {
    Card c;boot(c);
    assert(!c.switches&&stats().readHz==Base&&has("\"hs_trial\":\"not_tried\"")); // nothing chosen
    assert(setLimit(Fast)==Accepted&&stats().readHz==Fast&&has("\"hs_trial\":\"works\""));works();
    boot(c);assert(c.fast&&stats().readHz==Fast);works();
    assert(setLimit(Base)==Accepted&&!c.fast&&stats().readHz==Base);works();
    sdcard_uninit(0);card=nullptr;
  }
  puts("PASS good card: 20 MHz by default, 40 MHz by choice, back to default speed at 20");
  for(auto kind:{Card::WrongCrc,Card::NoToken})for(bool stuck:{false,true}){
    forgetAll();
    Card c;c.inFast=kind;c.stuck=stuck;boot(c);
    const auto mounted=disk;
    const double began=now;
    assert(setLimit(Fast)==Lowered);
    const double took=now-began;
    assert(took<1500000);
    assert(!c.fast&&stats().readHz==Base&&stats().writeHz==Base&&!stats().errors&&!stats().rollbacks&&disk==mounted);
    assert(c.starts==(stuck?2u:1u)&&saved("sd_hs_bad"));
    assert(has("\"hs_trial\":\"failed\"")&&has(kind==Card::NoToken?"no_data":"bad_crc")&&has("\"hz\":4000000,\"hs\":true"));
    works();
    // Again by hand, 20 MHz by hand, the sector comparison.
    assert(setLimit(Fast)==Lowered&&!c.fast&&setLimit(Base)==Accepted&&stats().readHz==Base);
    assert(startRaw());while(running())m9sd::tick();assert(bench().phase==Done);
    // The next starts leave the card alone, although 40 MHz stays chosen.
    assert(setLimit(Fast)==Lowered);
    const auto tries=c.switches;
    for(int i=0;i<3;i++){boot(c);assert(limit()==Fast&&!c.fast&&c.switches==tries&&stats().readHz==Base&&has("known_bad"));works();}
    // Another card is tried.
    Card good;good.cid=9;boot(good);assert(good.fast&&stats().readHz==Fast);
    printf("PASS card without data in High Speed (%s, %s): 20 MHz after %.0f ms, remembered\n",kind==Card::NoToken?"no token":"bad CRC",stuck?"restart":"CMD6",took/1000);
    sdcard_uninit(0);card=nullptr;
  }
  {
    // High Speed fails later, during work.
    forgetAll();
    Card c;boot(c);assert(setLimit(Fast)==Accepted&&c.fast);
    c.inFast=Card::WrongCrc;
    assert(sameRead(900,8)&&!c.fast&&stats().rollbacks==1);works();
    m9sd::tick();
    assert(stats().readHz==Base&&stats().writeHz==Base&&saved("sd_hs_bad"));works();
    boot(c);assert(!c.fast&&stats().readHz==Base);
    // Faster clocks give nothing: the mode is left too.
    forgetAll();
    Card slow;slow.cid=3;slow.cleanHz=22000000;slow.noise=.01;boot(slow);
    assert(setLimit(Fast)==Lowered&&!slow.fast&&stats().readHz==Base&&!stats().errors&&has("no_gain"));works();
    puts("PASS failure during work, and a card that gains nothing: 20 MHz in default speed");
    sdcard_uninit(0);card=nullptr;
  }
}
