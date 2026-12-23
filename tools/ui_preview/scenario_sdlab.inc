// M9 SD card settings (src/UiM9SdLab.inc) with the simulated card of M9SdCard.h: the read clock, a run, stops, errors.
// M9_SD_CHECK=1. The driver, the clock choice and the file test are checked by tests/m9sd_host/run.sh.
#if defined(MM_BOARD_M9)
 if(getenv("M9_SD_CHECK")){
  auto must=[](const char* part,const char* what){if(uiStatus().indexOf(part)<0){printf("FAIL SD settings %s: %s\n",what,uiStatus().c_str());exit(1);}};
  auto check=[](bool good,const char* what){if(!good){printf("FAIL SD settings: %s\n",what);exit(1);}};
  auto pass=[](unsigned ticks){while(ticks--){fakeMillis+=20;uiTick();}};
  auto phase=[]{return m9sd::bench().phase;};
  const char* page="\"advanced\":\"sd\"";
  config.dimAfter=config.autoLock=0;
  auto enter=[&]{
   key(0x82);key(0x90);for(int i=0;i<20&&uiStatus().indexOf("\"selected\":10,")<0;i++)key(0xb6);key(13);
   for(int i=0;i<6;i++){key(13);if(uiStatus().indexOf(page)>=0)break;key(0x86);key(0xb6);}
   must(page,"page");pass(25);
  };
  enter();shot("sd-default");check(m9sd::limit()==m9sd::Base,"20 MHz until the owner chooses");
  m9sd::setLimit(m9sd::Fast);key(0x86);enter();shot("sd-ready");
  // The choice takes effect only after OK.
  key(0xb7);check(m9sd::limit()==m9sd::Fast,"a draft changes nothing");shot("sd-draft");
  key(13);check(m9sd::limit()==m9sd::Medium,"applied");shot("sd-applied");
  key(0xb4);key(13);check(m9sd::limit()==m9sd::Fast,"automatic again");
  key(0xb6);uiKey(13);check(phase()==m9sd::Writing,"started");pass(30);shot("sd-writing");
  key(0xb7);key('x');key(0xb5);check(m9sd::running()&&m9sd::limit()==m9sd::Fast,"other keys do not disturb the test");
  for(int i=0;i<200&&phase()!=m9sd::Checking;i++)pass(1);pass(20);shot("sd-checking");
  for(int i=0;i<200&&m9sd::running();i++)pass(1);check(phase()==m9sd::Done,"done");shot("sd-done");
  pass(200);shot("sd-result");
  // OK and BACK stop a running test, BACK keeps the page.
  for(int k:{13,0x86}){key(13);pass(5);check(m9sd::running(),"running");key(k);check(phase()==m9sd::Cancelled,"stopped");must(page,"the page stays");}
  pass(200);shot("sd-stopped");
  // Leaving the page stops its test, but not one started over USB.
  key(13);pass(5);key(0x82);check(phase()==m9sd::Cancelled,"HOME stops");
  enter();check(m9sd::startBench(),"USB test");key(0x82);check(m9sd::running(),"a USB test goes on");m9sd::cancel();
  enter();
  struct{m9sd::Fault fault;const char* name;} faults[]={{m9sd::NoSpace,"sd-no-space"},{m9sd::WrongData,"sd-mismatch"},{m9sd::CardError,"sd-error"}};
  for(auto& f:faults){auto& b=m9sd::hostBench();b.phase=m9sd::Failed;b.fault=f.fault;b.errors=f.fault==m9sd::CardError?3:0;pass(10);shot(f.name);}
  // The page says "removed" only when it is: a stopped read-only test and a file that has stayed.
  {auto& b=m9sd::hostBench();b=m9sd::Bench();b.phase=m9sd::Cancelled;b.raw=true;pass(10);shot("sd-raw-stopped");
   b.phase=m9sd::Idle;pass(1);b.raw=false;b.leftover=true;b.phase=m9sd::Cancelled;pass(10);shot("sd-leftover");b.leftover=false;}
  // Wrong data lowers the limit: the row follows it.
  key(0xb5);key(0xb7);{auto& b=m9sd::hostBench();b=m9sd::Bench();pass(1);b.phase=m9sd::Failed;b.fault=m9sd::WrongData;m9sd::hostLimit()=m9sd::Base;pass(10);shot("sd-lowered");m9sd::hostLimit()=m9sd::Fast;}
  key(0x86);key(13);pass(10);
  hardware.sdOk=false;key(0xb6);shot("sd-no-card");key(13);hardware.sdOk=true;pass(200);
  key(0x86);must("\"advanced\":\"menu\"","BACK");
  puts("SD settings checks passed");return 0;
 }
#endif
