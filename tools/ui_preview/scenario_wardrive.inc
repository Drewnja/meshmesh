// WarDrive of the M9 (src/UiM9Wardrive.inc, src/UiM9Heat.inc): trips, antennas, the coverage on the map, the
// comparison. M9_WARDRIVE_CHECK=1; made-up streets and repeaters, no radio. Storage is tests/wardrive_host/run.sh.
#if defined(MM_BOARD_M9)
 if(getenv("M9_WARDRIVE_CHECK")){
  using namespace wdtrips;
  auto has=[](const String& part){return uiStatus().indexOf(part)>=0;};
  auto must=[&](const String& part,const char* what){if(!has(part)){printf("FAIL wardrive %s, no %s: %s\n",what,part.c_str(),uiStatus().c_str());exit(1);}};
  auto check=[](bool good,const char* what){if(!good){printf("FAIL wardrive: %s: %s\n",what,uiStatus().c_str());exit(1);}};
  auto pass=[](unsigned ms){for(unsigned i=0;i<ms;i+=20){fakeMillis+=20;wardrive::tick();uiTick();}};
  auto layer=[&](const char* name){must(String("\"wardrive_layer\":\"")+name+"\"",name);};
  auto type=[](const char* s){for(;*s;s++)uiKey(uint8_t(*s));};
  auto look=[&](const char* name){pass(700);panelCheck(name);shot(name);};
  auto settle=[&]{for(int i=0;i<4000&&loading();i++)pass(20);check(!loading(),"the grid is loaded");pass(1500);};
  config.dimAfter=config.autoLock=0;
  const auto start=hardware.gps.location;const double la0=start.la,lo0=start.lo;
  // Streets: a loop of 1.4 by 0.9 km. gain: of the antenna, dB.
  auto drive=[&](unsigned steps,float gain,unsigned from=0){
   for(unsigned i=from;i<from+steps;i++){
    float k=(i%200)/200.f,x,y;if(k<.3f){x=k/.3f;y=0;}else if(k<.5f){x=1;y=(k-.3f)/.2f;}else if(k<.8f){x=1-(k-.5f)/.3f;y=1;}else{x=0;y=1-(k-.8f)/.2f;}
    hardware.gps.location.la=la0+(y-.5)*.008;hardware.gps.location.lo=lo0+(x-.5)*.022;
    struct {float x,y;uint8_t path[2];} towers[]={{.2f,.3f,{0x3A,0xC7}},{.9f,.8f,{0x51,0x0E}},{.6f,-.4f,{0x7D,0x22}}};
    for(unsigned j=0;j<3;j++){float d=hypotf(x-towers[j].x,(y-towers[j].y)*.8f);float snr=13+gain-24*d+(int((i*7+j*5)%5)-2)*.7f;
     if(snr<-14||(i+j)%2)continue;
     meshRadio.lastRssi=-105+snr;wardrive::heard(0x9000+i*4+j,5,true,0x40|1,towers[j].path,nullptr,0,snr,-105+snr);}
    if(i%9==0){wardrive::Fix at;if(wardrive::fixNow(at)){uint8_t key[32]={0x3A,0xC7,0x14};float d=hypotf(x-.2f,(y-.3f)*.8f),snr=9+gain-22*d;bool heard=snr>-9;if(heard)wardrive::reply(at,key,snr,-104+snr);wardrive::round(at,heard,heard?key:nullptr,snr,-104+snr);}}
    fakeMillis+=4000;wardrive::tick();if(i%8==0)uiTick();
   }
   hardware.gps.location=start;
  };
  // Nothing recorded yet.
  strlcpy(config.apps,"wardrive",sizeof config.apps);key(0x82);key(13);must("\"page\":\"wardrive\"","opens");layer("dash");look("wd-dash-empty");
  key(0xb7);key(0xb7);key(13);layer("trips");look("wd-trips-empty");key(0x86);layer("dash");
  // A trip: a new antenna, a name, the mode and the step; OK starts it.
  key(0xb4);key(0xb4);key(13);layer("start");look("wd-start");
  key(0xb6);key(13);layer("choose");look("wd-antennas-empty");key(0xb6);key(13);must("\"editing\":true","antenna name");if(config.lang==LangRu||config.lang==LangUk){uiKey(' ');uiKey(' ');::tick();}type("Whip 17 cm");look("wd-antenna-name");key(13);
  layer("start");check(antennas()==1&&plan().antenna==antenna(0)->id,"the new antenna is chosen");
  key(0xb6);key(13);type("Old town");key(13);check(!strcmp(plan().name,"Old town"),"trip name");
  key(0xb6);key(0xb7);check(plan().mode==MeshCoreTel,"mode");look("wd-start-meshcoretel");
  key(0xb4);key(0xb4);check(plan().mode==Listen,"mode back");key(0xb7);check(plan().mode==ListenPing,"mode with pings");look("wd-start-filled");
  key(0xb6);key(0xb6);key(13);layer("dash");must("\"wardrive_recording\":true","started");check(!coverage::recording(),"an ordinary trip starts no discovery");look("wd-dash-wait");
  drive(200,0);hardware.gps.location.la+=.001;look("wd-dash-recording");uint32_t first=active()->id;
  // The map: the layer came on with the trip; the filter; without the layer.
  key(0xb7);key(13);must("\"page\":\"map\"","map");must("\"coverage\":true","coverage on");settle();maps.follow=false;maps.center(la0,lo0);maps.zoom=14;look("wd-map");
  static uint16_t with[320*240];memcpy(with,hardware.canvas->getBuffer(),sizeof with);
  key('c');must("\"coverage\":false","coverage off");pass(700);unsigned tinted=0,far=0;auto* px=hardware.canvas->getBuffer();
  for(int y=100;y<190;y++)for(int x=0;x<320;x++)tinted+=px[y*320+x]!=with[y*320+x];
  for(int y=105;y<135;y++)for(int x=145;x<175;x++)far+=px[y*320+x]!=with[y*320+x]; // the middle of the loop: not driven
  check(tinted>1500,"coverage is visible");check(!far,"no colour where nothing was measured");look("wd-map-off");
  key('c');settle();key('f');must("\"map_overlay\":4","filter");look("wd-filter");key(0xb6);key(13);must("\"map_overlay\":0","filter chosen");look("wd-map-filter");
  key('f');key(0xb7);look("wd-filter-trips");key(0x86);key('f');key(0xb5);key(13);
  key('i');look("wd-map-far");key('o');key('o');key('o');look("wd-map-near");maps.center(la0,lo0+.011);key('o');look("wd-map-street");key('i');key('i');key('i');maps.center(la0,lo0);
  key('m');look("wd-map-tools");key(0x86);key('v');look("wd-map-layers");key(0x86);key('h');look("wd-map-live");key('h');
  key(0x86);must("\"page\":\"wardrive\"","back from the map");
  // The end of the trip: a question, the summary.
  key(0xb4);key(13);must("\"wardrive_ask\":1","asks");look("wd-finish");key(0x86);check(active(),"BACK goes on");key(13);key(13);layer("detail");check(!active()&&!wardrive::running(),"finished");look("wd-finished");
  pass(3000);check(saved(first),"on the card");key(0x86);layer("dash");look("wd-dash-last");
  // The second antenna on the same streets, 3 dB better; MeshCoreTel mode.
  key(13);key(0xb6);key(13);key(0xb6);key(13);type("Yagi 5 el");key(13);layer("start");check(antennas()==2&&plan().antenna==antenna(1)->id,"second antenna");
  key(0xb6);key(0xb6);key(0xb7);check(plan().mode==MeshCoreTel,"MeshCoreTel");key(0xb6);key(0xb6);key(13);layer("dash");check(active()&&coverage::recording(),"discovery only in this mode");
  drive(130,3.2f,30);look("wd-dash-meshcoretel");key(13);key(13);layer("detail");check(!coverage::recording(),"stopped with the trip");uint32_t second=at(0)->id;look("wd-detail-meshcoretel");
  pass(3000);key(0xb6);key(0xb7);key(13);must("\"wardrive_layer\":\"detail\"","upload over the trip");must("\"share\":true","upload window");look("wd-share");check(coverage::report().state==coverage::State::Ready,"nothing is sent by opening it");
  key(13);look("wd-share-confirm");check(!coverage::report().busy(),"OK only asks");key(0x86);check(!coverage::report().busy(),"BACK cancels the question");key(13);key(13);check(!coverage::report().busy(),"a second OK does not publish");
  key('p');check(coverage::report().state!=coverage::State::Ready,"P publishes");pass(4000);check(coverage::report().state==coverage::State::Sent,"sent");look("wd-share-sent");key(0x86);must("\"share\":false","closed");layer("detail");
  key(0x86);key(0xb7);key(0xb7);key(13);layer("trips");look("wd-trips");
  key(0xb6);key(13);layer("detail");must(String("\"wardrive_trip\":\"")+String(first,16)+"\"","the older trip");look("wd-detail");
  key(0xb7);key(0xb7);key(13);must("\"editing\":true","rename");look("wd-rename");key(0x86);key(0x86);layer("trips");key(0x86);
  // The comparison of the two antennas.
  key(0xb7);key(13);layer("compare");settle();look("wd-compare");
  must("\"wardrive_verdict\":2","the newer antenna is better");
  {float mean=uiStatus().substring(uiStatus().indexOf("\"wardrive_mean\":")+16).toFloat();check(mean>2&&mean<4.5f,"about 3 dB");}
  key('x');settle();must("\"wardrive_verdict\":3","swapped sides");look("wd-compare-swapped");
  key(0xb6);key(13);layer("filter");look("wd-compare-filter");key(0xb6);key(13);layer("compare");look("wd-compare-one");key(13);key(0xb5);key(13);
  key(0xb5);key(13);layer("choose");look("wd-compare-choose");key(0x86);
  key(0xb6);key(0xb6);key(13);must("\"page\":\"map\"","difference on the map");settle();look("wd-map-difference");key(0x86);layer("compare");key(0x86);layer("dash");
  key(0xb7);key(13);layer("options");look("wd-options");key(0xb7);key(0xb6);key(0xb6);key(0xb6);look("wd-options-coords");key(0x86);
  // A missing card; deleting.
  hardware.sdOk=false;plan().mode=ListenPing;key(0xb7);key(13);key(13);check(active(),"starts without a card");pass(4000);look("wd-dash-no-card");hardware.sdOk=true;pass(6000);finish();pass(3000);uint32_t third=at(0)->id;
  key(0xb7);key(0xb7);key(13);layer("trips");key(8);must("\"wardrive_ask\":2","asks before deleting");look("wd-delete");key(13);check(find(third),"Cancel is the default");key(8);key(0xb7);key(13);check(!find(third)&&find(first)&&find(second),"only this one");look("wd-trips-after");
  // Reduced and no motion end on the same pages.
  for(uint8_t mode:{uint8_t(1),uint8_t(0)}){previewMotion(mode);key(13);pass(500);panelCheck("detail");key(0x86);pass(500);panelCheck("trips");}previewMotion(2);
  key(0x82);puts("wardrive UI checks passed");return 0;
 }
#endif
