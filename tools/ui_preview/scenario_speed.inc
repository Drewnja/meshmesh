// M9 Wi-Fi speed test (src/UiM9Speed.inc) with the scripted test of M9Speed.h: sources, the address, a run, a stop,
// errors. M9_SPEED_CHECK=1. The measurement itself is checked by tests/m9speed_host/run.sh.
#if defined(MM_BOARD_M9)
 if(getenv("M9_SPEED_CHECK")){
  auto must=[](const char* part,const char* what){if(uiStatus().indexOf(part)<0){printf("FAIL speed test %s: %s\n",what,uiStatus().c_str());exit(1);}};
  auto check=[](bool good,const char* what){if(!good){printf("FAIL speed test: %s\n",what);exit(1);}};
  auto type=[](const char* s){for(;*s;s++)key(uint8_t(*s));};
  auto pass=[](unsigned ms){for(unsigned i=0;i<ms;i+=20){fakeMillis+=20;uiTick();}};
  auto state=[]{return speed::report().state;};
  const auto dimAfter=config.dimAfter,autoLock=config.autoLock;config.dimAfter=config.autoLock=0;
  auto enter=[&]{
   key(0x82);key(0x90);for(int i=0;i<20&&uiStatus().indexOf("\"selected\":10,")<0;i++)key(0xb6);key(13);
   for(int i=0;i<6&&uiStatus().indexOf("\"advanced\":\"wifi_speed\"")<0;i++){
    key(13);if(uiStatus().indexOf("\"advanced\":\"wifi_speed\"")>=0)break;
    key(0x86);key(0xb6);
   }
   must("\"advanced\":\"wifi_speed\"","page");pass(500);
  };
  internet.state=Internet::Off;enter();shot("speed-offline");
  key(13);must("\"page\":\"internet\"","networks when offline");
  internet.state=Internet::Online;internet.ssid="Home-WiFi";key(0x86);must("\"advanced\":\"wifi_speed\"","back from the networks");
  pass(1200);shot("speed-ready");
  uiKey(13);check(speed::report().active(),"started");pass(600);save(outDir+"/speed-connecting.ppm");check(state()==speed::State::Connecting,"connecting");
  pass(4600);check(state()==speed::State::Downloading,"data");shot("speed-running");
  key('x');key(0xb7);check(speed::report().active(),"other keys do not disturb it");
  pass(7000);check(state()==speed::State::Done,"done");shot("speed-done");
  key(0xb7);shot("speed-other"); // a result is not shown under another server
  key(0xb4);
  // OK and BACK stop a running test, BACK keeps the page.
  for(int k:{13,0x86}){key(13);pass(3000);check(speed::report().active(),"running");key(k);check(state()==speed::State::Cancelled,"stopped");must("\"advanced\":\"wifi_speed\"","the page stays");}
  shot("speed-stopped");
  // Leaving the page stops it too.
  key(13);pass(2000);key(0x82);check(state()==speed::State::Cancelled,"HOME stops");enter();
  // The PC: digits on their letters, only local addresses, kept in NVS.
  key(0xb4);shot("speed-pc");key(13);shot("speed-address");type("8.8.8.8");key(13);check(!speed::report().active(),"public address refused");shot("speed-address-bad");
  for(int i=0;i<25;i++)key(8);
  type("wcemwfxmw d:x");shot("speed-address-typed");key(13); // 192.168.1.5:8
  key(13);check(speed::report().active()&&speed::report().lan,"PC test");pass(12000);check(state()==speed::State::Done,"PC done");shot("speed-pc-done");
  key(0x86);must("\"advanced\":\"menu\"","BACK");enter();shot("speed-again");
  struct{speed::Fault fault;const char* name;} faults[]={{speed::Fault::Connect,"connect"},{speed::Fault::Certificate,"certificate"},{speed::Fault::Http,"http"},{speed::Fault::Clock,"clock"},{speed::Fault::Stalled,"stalled"}};
  for(auto& f:faults){if(f.fault==speed::Fault::Certificate)key(0xb7);
   speed::outcome=f.fault;key(13);pass(1500);check(state()==speed::State::Failed,f.name);shot((std::string("speed-error-")+f.name).c_str());}
  speed::outcome=speed::Fault::None;internet.state=Internet::Off;config.dimAfter=dimAfter;config.autoLock=autoLock;
  puts("M9 speed test: screens passed");return 0;
 }
#endif
