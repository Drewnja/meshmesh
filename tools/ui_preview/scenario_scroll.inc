static void scrollScenario(){
 auto check=[](bool pass,const char* why){
  if(!pass){printf("FAIL chat scroll: %s (%s)\n",why,uiStatus().c_str());exit(1);}
 };
 auto offset=[&](int n){
  check(uiStatus().indexOf(String("\"chat_offset\":")+String(n)+",")>=0,"wrong message selected");
 };
 auto add=[](const char* body){
  static uint32_t id=200;
  auto& m=meshRadio.history[meshRadio.historyCount++];m={};
  m.source=peerId(0);m.destination=meshmesh::Broadcast;m.id=++id;
  m.timestamp=time(nullptr)+id;strcpy(m.name,"North");strcpy(m.text,body);
  notifications::incoming(m);tick();
 };
 meshRadio.historyCount=0;
 key(0x82);key(0x81);key(13);
 add("Earlier message");
 add("Start\n01\n02\n03\n04\n05\n06\n07\n08\n09\n10\n11\n12\n13\n14\nEnd");
 motionRun("scroll-focus",0xb5,3);
 offset(0);
 shot("scroll-long-bottom");
 std::vector<uint16_t> resting(previewPanel,previewPanel+320*240);
 const char* dir=getenv("MM_MOTION");
 uiKey(0xb5);
 unsigned changes=0;
 for(int i=0;i<24;i++){
  uint32_t pixels=panelPixels;fakeMillis+=16;uiTick();if(panelPixels!=pixels)changes++;
  check(!memcmp(previewPanel+21*320,resting.data()+21*320,(39-21)*320*2),"message painted over the subtitle");
  check(!memcmp(previewPanel+189*320,resting.data()+189*320,(240-189)*320*2),
        "message painted over the composer or footer");
  if(dir&&i==4)panelSave(std::string(dir)+"/scroll-long-mid.ppm");
 }
 check(changes>=4,"moving inside a long message needs intermediate frames");
 check(memcmp(previewPanel+39*320,resting.data()+39*320,(189-39)*320*2)!=0,
       "an arrow inside a long message must move the text");
 panelCheck("long message step");offset(0);
 // Redirect an upward glide before it ends, then read the whole message in both directions.
 uiKey(0xb5);
 for(int i=0;i<3;i++){fakeMillis+=16;uiTick();}
 check(uiMotionBusy(),"Up should still be moving before the reversal");
 uiKey(0xb6);
 changes=0;
 for(int i=0;i<24;i++){
  uint32_t pixels=panelPixels;fakeMillis+=16;uiTick();if(panelPixels!=pixels)changes++;
 }
 check(changes>=4,"reversing direction should glide from the displayed position");
 panelCheck("scroll reverse");
 offset(0);
 motionRun("scroll-long-up-2",0xb5,4);offset(0);
 motionRun("scroll-long-up-3",0xb5,4);offset(0);shot("scroll-long-top");
 motionRun("scroll-earlier",0xb5,3);offset(1);
 std::vector<uint16_t> selected(previewPanel,previewPanel+320*240);
 add("An unread arrival");
 offset(2);
 check(uiStatus().indexOf("\"new_messages\":1")>=0,"arrival behind the focus needs a badge");
 check(uiStatus().indexOf("\"unread\":1")>=0,"arrival behind the focus must stay unread");
 check(!memcmp(previewPanel+39*320,selected.data()+39*320,(165-39)*320*2),
       "arrival moved the selected message");
 key(0x85);check(uiStatus().indexOf("\"view\":\"scheme\"")>=0,"route from selected message");
 key(0x86);offset(2);check(uiStatus().indexOf("\"browsing\":true")>=0,"route lost focus");
 motionRun("scroll-tall-from-top",0xb6,4);offset(1);
 motionRun("scroll-long-down-1",0xb6,4);offset(1);
 motionRun("scroll-long-down-2",0xb6,4);offset(1);
 motionRun("scroll-long-down-3",0xb6,4);offset(1);
 motionRun("scroll-newer",0xb6,3);offset(0);
 check(uiStatus().indexOf("\"unread\":1")>=0,"selection keeps the arrival unread");
 key(0xb6);
 check(uiStatus().indexOf("\"browsing\":false")>=0&&uiStatus().indexOf("\"unread\":0")>=0,
       "Down from the newest message must restore the composer and mark the chat read");
 key(0xb5);key(0xb5);key(0xb5);offset(1);
 motionRun("scroll-back-latest",0x86,4);
 check(uiStatus().indexOf("\"browsing\":false")>=0,"Back must return to the composer");
 key(0x82);
}
