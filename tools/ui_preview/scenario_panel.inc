// Fixed time steps keep transitions at the same phase across render modes.
// For each demo compare the entire LCD after each update, including settled rows.
static void panelScenario(){
 auto check=[](bool pass,const char* what){if(!pass){printf("FAIL panel %s\n",what);exit(1);}};
 auto command=[&](const String& s){
  String result=uiPanelCommand("panel"+s);
  check(result.startsWith("{"),s.c_str());
  return result;
 };
 key(0x82);key('e');
 check(command("").indexOf("\"lab\":false")>=0,"no engineering shortcut on Home");
 check(hardware.panelDmaOn()&&hardware.panelHz()==80000000&&hardware.panelTeMode()==1&&
       command("").indexOf("\"scan\":0")>=0&&command("").indexOf("\"render\":1")>=0&&
       command("").indexOf("\"lcd_hz\":60")>=0,"boot preset");
 key('@');key('e');check(command("").indexOf("\"lab\":false")>=0,"removed diagnostic shortcut");key(0x86);
 key(0x90);key(0xb5);key(0xb5);key(13);
 check(uiStatus().indexOf("\"advanced\":\"menu\"")>=0&&uiStatus().indexOf("\"selected\":0")>=0,"display row of the advanced menu");
 key(13);check(command("").indexOf("\"lab\":true")>=0,"open advanced");key('g');
 check(command("").indexOf("\"period_us\":20000")>=0&&!hardware.panelTeMode(),"50 FPS timer");
 key('m');check(command("").indexOf("\"render\":2")>=0,"adaptive preset");
 key('r');check(!hardware.panelDmaOn()&&hardware.panelHz()==40000000,"restore");
 key('f');panelSave(std::string(outDir)+"/panel-lab.ppm");
 check(command("").indexOf("\"lab\":true")>=0&&hardware.panelDmaOn(),"open fast mode");
 for(int demo=0;demo<4;demo++){
  std::vector<uint16_t> reference;
  for(int mode=0;mode<5;mode++){
   int renderer=mode<3?mode:2;
   command(mode<3?" scan rows":mode==3?" scan left":" scan right");
   check(command(" render "+String(renderer)).indexOf(String("\"render\":")+String(renderer))>=0,"render mode");
   uiKey('1'+demo);uiTick();
   check(command("").indexOf("\"steps\":6")>=0,"start");
   panelCheck("demo start");
   int moves=0,updates=0;uint32_t start=panelPixels;
   for(int frame=0;frame<220;frame++){
    bool moving=uiMotionBusy();uint32_t before=panelPixels;
    fakeMillis+=20;uiTick();
    if(panelPixels!=before)updates++;
    if(!mode)reference.insert(reference.end(),previewPanel,previewPanel+320*240);
    else if(size_t(frame+1)*320*240>reference.size()||memcmp(reference.data()+frame*320*240,previewPanel,sizeof previewPanel)){
     printf("FAIL panel demo %d mode %d frame %d\n",demo+1,mode,frame);exit(1);
    }
    if(moving&&!uiMotionBusy()){
     panelCheck("demo transition");
     if(++moves==6){
      check(reference.size()==size_t(frame+1)*320*240,"same duration");
      break;
     }
    }
   }
   check(moves==6&&updates>=24&&command("").indexOf("\"steps\":0")>=0,"six transitions");
   StaticJsonDocument<2048> stats;
   check(!deserializeJson(stats,command(""))&&stats["demo_pixels"]==panelPixels-start,"pixel count");
   printf("panel demo %d mode %d pixels %u\n",demo+1,mode,panelPixels-start);
   fakeMillis+=120;uiTick();panelCheck("demo result");
  }
 }
 command(" scan rows");
 key('b');
 for(int i=0;i<160;i++){fakeMillis+=20;uiTick();}
 check(command("").indexOf("\"render\":1")>=0,"second run");
 key(0x86);
 check(command("").indexOf("\"render\":2")>=0&&!uiMotionBusy(),"cancel and restore mode");
 key('b');
 std::vector<unsigned> gaps;
 uint32_t previous=0;
 int moves=0;
 for(int i=0;i<520;i++){
  bool moving=uiMotionBusy();uint32_t before=panelPixels;
  fakeMillis+=20;uiTick();
  if(!moving)previous=0;
  if(panelPixels!=before){
   if(previous)gaps.push_back(fakeMillis-previous);
   previous=fakeMillis;
  }
  if(moving&&!uiMotionBusy()&&++moves==18)break;
 }
 check(moves==18&&!gaps.empty(),"comparison");
 std::sort(gaps.begin(),gaps.end());
 StaticJsonDocument<2048> result;
 check(!deserializeJson(result,command(""))&&result["render"]==2&&result["compare"]==false,"restore mode");
 for(auto name:{"fps","p95","max_ms","sent"})check(result[name].size()==3,name);
 for(int i=0;i<3;i++){
  check(result["fps"][i].as<float>()>0&&result["max_ms"][i]==gaps.back(),"comparison timing");
  check(result["p95"][i]==gaps[(95*gaps.size()-1)/100],"95th percentile");
 }
 fakeMillis+=200;uiTick();panelCheck("comparison results");panelSave(std::string(outDir)+"/panel-compare.ppm");
 key(0x86);check(command("").indexOf("\"lab\":true")>=0,"back from comparison");
 key('b');hardware.panelDma(false);fakeMillis+=20;uiTick();
 check(command("").indexOf("\"compare\":false")>=0&&!uiMotionBusy(),"DMA fallback cancels comparison");
 hardware.panelDma(true);
 key('t');fakeMillis+=120;uiTick();check(uiMotionBusy(),"replay");
 key(0x86);check(!uiMotionBusy()&&command("").indexOf("\"lab\":true")>=0,"stop");
 key(0x86);check(command("").indexOf("\"lab\":false")>=0,"exit display lab");
 check(uiStatus().indexOf("\"advanced\":\"menu\"")>=0,"back to advanced");
 key(0x86);check(uiStatus().indexOf("\"page\":\"settings\"")>=0,"back to settings");
 key(0x86);check(uiStatus().indexOf("\"page\":\"home\"")>=0,"back");
 for(int mode=0;mode<3;mode++){
  command(" render "+String(mode));
  motionRun(("lab-push-"+std::to_string(mode)).c_str(),0x81,4);
  motionRun(("lab-pop-"+std::to_string(mode)).c_str(),0x86,4);
 }
 command(" te 0");
 // Exercise the real key route and the backlight timeout with an artificial clock.
 auto light=[](){StaticJsonDocument<2048> j;if(deserializeJson(j,uiStatus()))abort();return j["backlight"].as<int>();};
 uint16_t oldDim=config.dimAfter;
 // No saver, static launcher. Count real compositions rather than bytes on
 // SPI: the old framebuffer diff could suppress writes but still redraw.
 {
  auto counter=[](const char* field){StaticJsonDocument<2048> j;if(deserializeJson(j,uiStatus()))abort();return j[field].as<unsigned>();};
  const auto timeout=config.autoLock;config.autoLock=0;config.dimAfter=0;
  key(0x82);for(int i=0;i<6;i++)tick();
  check(!counter("saver")&&light()==config.brightness,"normal full brightness");
  unsigned before=counter("ui_draws"),skips=counter("ui_skipped");
  for(int i=0;i<30;i++)tick();
  unsigned saved=counter("ui_skipped")-skips;
  printf("normal idle: %u redraws, %u skipped over 30 s\n",counter("ui_draws")-before,saved);
  check(saved>=27&&light()==config.brightness,"normal idle avoids unchanged draws");
  auto mv=hardware.batteryMv;hardware.batteryMv=mv>3800?3600:4150;
  before=counter("ui_draws");tick();check(counter("ui_draws")>before,"battery refresh");
  hardware.batteryMv=mv;tick();tick();before=counter("ui_draws");
  meshRadio.rxCount++;tick();check(counter("ui_draws")>before,"counter refresh");meshRadio.rxCount--;
  before=counter("ui_draws");meshRadio.dirty=true;fakeMillis+=160;uiTick();
  check(counter("ui_draws")>before,"radio event bypasses idle timer");
  config.autoLock=timeout;
 }
 config.dimAfter=10;
 for(int i=0;i<4;i++)key(i?0xb5:0x90);key(0xb5); // power off, advanced, melodies, battery saver
 key(13);check(uiStatus().indexOf("\"page\":\"energy\"")>=0,"energy screen");
 key(0xb7);key(0x86);check(uiStatus().indexOf("\"saver_policy\":20")>=0,"cancel threshold");
 key(13);key(0xb7);key(13);check(uiStatus().indexOf("\"saver_policy\":25")>=0,"save threshold");
 key(13);key(0xb4);key(13);
 key(0x82);
 int initial=light();
 fakeMillis+=7900;uiTick();int mid=light();
 check(mid>1&&mid<initial,"fade to idle");
 uiKey(0x82);uiTick();check(light()==initial,"key cancels fade");
 fakeMillis+=9900;uiTick();check(light()==1&&!uiScreenOff(),"minimum before sleep");
 fakeMillis+=101;uiTick();check(uiScreenOff()&&light()==0,"sleep after fade");
 key(0x81);check(!light(),"replace stale frame in the dark");fakeMillis+=150;uiTick();check(light()==initial&&uiStatus().indexOf("\"page\":\"home\"")>=0,"wake only");
 command(" hz 72");
 auto mv=hardware.batteryMv;
 config.dimAfter=60;
 fakeMillis+=16000;uiTick();
 hardware.batteryMv=3400;
 for(int i=0;i<5;i++){fakeMillis+=1001;uiTick();}
 check(uiStatus().indexOf("\"saver\":true")>=0&&light()==initial,"low battery keeps idle page visible");
 check(command("").indexOf("\"lcd_hz\":40")>=0,"saver panel scan");
 check(previewPanel[8*320+313]==0xfea1,"yellow battery terminal");
 panelSave(std::string(outDir)+"/saver-yellow.ppm");
 fakeMillis+=5500;uiTick();check(light()==initial*2/5,"saver dim");
 hardware.batteryMv=mv;config.dimAfter=0;
 for(int i=0;i<59;i++){fakeMillis+=1001;uiTick();}
 check(uiStatus().indexOf("\"saver\":true")>=0&&!uiScreenOff(),"recovery hysteresis and disabled timeout");
 fakeMillis+=1001;uiTick();check(uiStatus().indexOf("\"saver\":false")>=0,"sustained recovery");
 check(command("").indexOf("\"lcd_hz\":72")>=0,"user scan rate restored");command(" hz 60");
 check(previewPanel[8*320+313]!=0xfea1,"normal battery after recovery");
 auto oldLock=config.autoLock;
 config.dimAfter=10;config.autoLock=15;key(0x82);
 fakeMillis+=10100;uiTick();check(uiScreenOff(),"sleep before auto-lock");
 fakeMillis+=5100;uiTick();check(uiStatus().indexOf("\"locked\":true")>=0,"auto-lock in the dark");
 uint32_t pixelsBeforeWake=panelPixels;
 key(0x81);
 check(!light()&&panelPixels-pixelsBeforeWake>=320*240&&!uiMotionBusy(),"full locked frame before backlight");
 fakeMillis+=60;uiTick();check(light()>0&&light()<initial,"wake gradient");
 fakeMillis+=60;uiTick();check(light()==initial,"wake brightness");
 key(0xa3);key(0x82);config.autoLock=oldLock;
 config.dimAfter=oldDim;
 puts("panel checks passed (simulated clock)");
}
