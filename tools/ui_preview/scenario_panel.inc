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
       command("").indexOf("\"scan\":1")>=0&&command("").indexOf("\"render\":1")>=0&&
       command("").indexOf("\"lcd_hz\":60")>=0,"boot preset");
 key(0x83);key('e');key('g');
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
 key(0x86);check(command("").indexOf("\"lab\":false")>=0,"exit to diagnostics");
 key(0x86);check(uiStatus().indexOf("\"page\":\"home\"")>=0,"back");
 for(int mode=0;mode<3;mode++){
  command(" render "+String(mode));
  motionRun(("lab-push-"+std::to_string(mode)).c_str(),0x81,4);
  motionRun(("lab-pop-"+std::to_string(mode)).c_str(),0x86,4);
 }
 command(" te 0");
 puts("panel checks passed (simulated clock)");
}
