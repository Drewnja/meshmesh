// Interface motion on the M9 / T-Deck screen (src/UiMotion.inc): what the panel receives between two frames.
// The panel is the preview's copy of what Hardware::panelRow writes (preview.cpp). Time runs as on the device: each
// frame takes the SPI time of the pixels it sent (40 MHz, 16 bits a pixel, 12 % overhead), at least 16 ms.
// Every motion must end with the panel equal to the canvas (no row left composed). With MM_MOTION=DIR the frames are
// saved as DIR/<name>-NN.ppm and DIR/<name>.txt (milliseconds each frame stays); tools/ui_preview/motion_gif.py makes
// GIFs of them.
extern uint16_t previewPanel[320*240];extern uint32_t panelPixels;
bool uiMotionBusy();
#if defined(MM_BOARD_M9)
bool previewSway();
#endif
static void panelSave(const std::string& path){
 FILE* f=fopen(path.c_str(),"wb");fprintf(f,"P6 320 240 255\n");
 for(int i=0;i<320*240;i++){uint16_t p=previewPanel[i];uint8_t rgb[3]={uint8_t((p>>11&31)*255/31),uint8_t((p>>5&63)*255/63),uint8_t((p&31)*255/31)};fwrite(rgb,1,3,f);}
 fclose(f);
}
static void panelCheck(const char* name){
 const uint16_t* c=hardware.canvas->getBuffer();int skip=240;
#if defined(MM_BOARD_M9)
 if(previewSway())skip=21; // the home screen editor: its tiles sway on the panel, not in the frame (scenario_home.inc)
#endif
 for(int y=0;y<240;y++)if((y<skip||y>=220)&&memcmp(previewPanel+y*320,c+y*320,640)){printf("FAIL motion %s: panel row %d differs from the frame after the motion\n",name,y);exit(1);}
}
// Lets the screen settle (timers, toasts), runs one key and the motion it starts; returns the frames shown.
static int motionRun(const char* name,int k,int expectMin=2){
 for(int i=0;i<8;i++){fakeMillis+=500;uiTick();}
 for(int i=0;i<200&&uiMotionBusy();i++){fakeMillis+=16;uiTick();}
 panelCheck("settle");
 const char* dir=getenv("MM_MOTION");std::string list;
 uiKey(k);int frames=0;uint32_t start=fakeMillis,elapsed=0;
 for(int i=0;i<120;i++){
  uint32_t before=panelPixels;uiTick();uint32_t sent=panelPixels-before;
  uint32_t ms=std::max<uint32_t>(16,uint32_t(sent*16.0*1.12/40000.0+.999));
  if(sent){frames++;if(dir){char b[512];snprintf(b,sizeof b,"%s/%s-%02d.ppm",dir,name,frames);panelSave(b);list+=std::to_string(ms)+"\n";}}
  fakeMillis+=ms;elapsed=fakeMillis-start;
  if(frames&&!uiMotionBusy()){uiTick();break;}
 }
 panelCheck(name);
 if(dir){FILE* f=fopen((std::string(dir)+"/"+name+".txt").c_str(),"w");fputs(list.c_str(),f);fclose(f);}
 printf("motion %-16s %2d frames in %3u ms (%2.0f fps)\n",name,frames,elapsed,frames*1000.0/std::max<uint32_t>(1,elapsed));
 if(frames<expectMin){printf("FAIL motion %s: %d frames, expected a motion\n",name,frames);exit(1);}
 return frames;
}
// A second key while a motion runs: the motion must go on (not snap to the end) and still end on the canvas.
static void motionInterrupt(const char* name,int k1,int framesBefore,int k2){
 for(int i=0;i<8;i++){fakeMillis+=500;uiTick();}
 for(int i=0;i<200&&uiMotionBusy();i++){fakeMillis+=16;uiTick();}
 uiKey(k1);int frames=0;
 for(int i=0;i<60&&frames<framesBefore;i++){uint32_t b=panelPixels;uiTick();if(panelPixels!=b)frames++;fakeMillis+=34;}
 uiKey(k2);fakeMillis+=34;uiTick();
 bool same=!memcmp(previewPanel,hardware.canvas->getBuffer(),sizeof previewPanel);
 if(!uiMotionBusy()||same){printf("FAIL motion %s: the second key cut the motion short\n",name);exit(1);}
 for(int i=0;i<200&&uiMotionBusy();i++){fakeMillis+=34;uiTick();}
 fakeMillis+=34;uiTick();panelCheck(name);
 printf("motion %-16s goes on after the second key\n",name);
}
#if defined(MM_BOARD_M9)
#include "scenario_scroll.inc"
#endif
static void motionScenario(){
 auto at=[](const char* p){if(uiStatus().indexOf(String("\"page\":\"")+p+"\"")<0){printf("FAIL motion: not on %s: %s\n",p,uiStatus().c_str());exit(1);}};
 key(0x82);at("home");
#if !defined(MM_TOUCH_UI)
 if(hardware.keyboardAt==0x6d){
  key(0x88);
  if(uiStatus().indexOf("\"locked\":true")<0){puts("FAIL M9 triangle to lock");exit(1);}
  key(0xa3);
  if(uiStatus().indexOf("\"locked\":false")<0){puts("FAIL M9 hold to unlock");exit(1);}
  key(0x82);
 }
#endif
 motionRun("tile-right",0xb7,4);motionRun("tile-down",0xb6,4);
 motionRun("grid-scroll",0xb6,4); // the third row: the grid scrolls one row under the focus
 key(0x82);
 motionRun("push-chats",0x81,4);at("threads");
 motionRun("row-down",0xb6,4);
 motionRun("pop-home",0x86,4);at("home");
 key(0x90);at("settings");
 for(int i=0;i<5;i++)key(0xb6);
 motionRun("list-scroll",0xb6,4);
 key(0x86);key(0x90);key(0xb6);
 motionRun("push-screen",13,4);at("display");
 motionRun("dialog-in",13,4); // the device name
 motionRun("dialog-out",0x86,3);
 motionRun("toast",0x84,4); // "Node announced"
 motionRun("lock",0x88,3);
 motionRun("unlock",0xa3,4);
 key(0x90);key(0xb6);key(13);at("display"); // an unlock may open a game waiting on the lock screen
 auto saveMotion=[](){
  key(0xb6);key(13);
 };
 // Reduced motion: fades, no slides; off: one frame.
 for(int i=0;i<12;i++)key(0xb6);if(uiStatus().indexOf("\"selected\":12")<0){printf("FAIL motion: Animations row: %s\n",uiStatus().c_str());exit(1);}
 key(0xb4);saveMotion();if(uiStatus().indexOf("\"motion\":1")<0){printf("FAIL motion: reduced not saved: %s\n",uiStatus().c_str());exit(1);}
 key(0x82);motionRun("reduced-push",0x81,3);
 key(0x90);key(0xb6);key(13);for(int i=0;i<12;i++)key(0xb6);key(0xb4);saveMotion();
 if(uiStatus().indexOf("\"motion\":0")<0){printf("FAIL motion: off not saved: %s\n",uiStatus().c_str());exit(1);}
 key(0x82);if(motionRun("off-push",0x81,1)!=1){printf("FAIL motion: animations off still move\n");exit(1);}
 key(0x90);key(0xb6);key(13);for(int i=0;i<12;i++)key(0xb6);key(0xb7);key(0xb7);saveMotion();
 if(uiStatus().indexOf("\"motion\":2")<0){printf("FAIL motion: full not restored: %s\n",uiStatus().c_str());exit(1);}
 key(0x82);
 motionInterrupt("push+key",0x81,3,0xb6);at("threads"); // a key during a push: the push goes on over the new focus
 key(0x82);motionInterrupt("push+back",0x81,3,0x86);at("home"); // back during a push: slides back from where it is
 key(0x90);key(0xb6);key(13);at("display");
 motionInterrupt("dialog+back",13,2,0x86);at("display"); // closing a dialog while it opens
 key(0x82);
 // A loading spinner (Settings > Radio > Find regions while it listens): it turns by itself, one step each 125 ms.
 key(0x90);key(13);at("radio");for(int i=0;i<9;i++)key(0xb6);
 {static regions::Found none[1];regions::search=regions::Search();regions::search.found=none;regions::search.state=regions::Search::Listening;regions::search.at=fakeMillis;for(int i=0;i<30&&uiMotionBusy();i++){fakeMillis+=16;uiTick();}
  const char* dir=getenv("MM_MOTION");std::string list;int steps=0;
  for(int i=0;i<80;i++){uint32_t p=panelPixels;fakeMillis+=16;uiTick();if(panelPixels!=p)break;} // the row starts listening
  uint32_t before=panelPixels,end=fakeMillis+1000;
  while(fakeMillis<end){uint32_t p=panelPixels;fakeMillis+=16;uiTick();if(panelPixels!=p){steps++;if(dir&&steps<=8){char b[512];snprintf(b,sizeof b,"%s/spinner-%02d.ppm",dir,steps);panelSave(b);list+="125\n";}}}
  if(dir){FILE* f=fopen((std::string(dir)+"/spinner.txt").c_str(),"w");fputs(list.c_str(),f);fclose(f);}
  printf("motion spinner: %d steps in 1 s, %u px\n",steps,panelPixels-before);
  if(steps<6||steps>9||panelPixels-before>steps*320*16){printf("FAIL motion: the spinner should step about 8 times a second and send only its rows\n");exit(1);}
  regions::search.state=regions::Search::Done;}
 key(0x86);key(0x82);
#if defined(MM_BOARD_M9)
 // Exercise the real event queue. A visible arrival is read, an arrival behind
 // a selected message must neither move the selection nor be marked as read.
 auto expect=[](const char* field){if(uiStatus().indexOf(field)<0){printf("FAIL messenger %s: %s\n",field,uiStatus().c_str());exit(1);}};
 meshRadio.historyCount=0;meshRadio.channelList[0].policy.muted=false;
 key(0x81);key(13);at("chat");
 auto receive=[](const char* body){
  auto& m=meshRadio.history[meshRadio.historyCount++];m={};
  m.source=peerId(0);m.destination=meshmesh::Broadcast;m.id=meshRadio.historyCount;
  m.timestamp=time(nullptr)+100+m.id;m.signal=true;m.rssi=-87;m.snr=19;
  strcpy(m.name,"North");strcpy(m.text,body);notifications::incoming(m);tick();
 };
 receive("Base camp");receive("Meet at the bridge in 10 minutes");
 key(0x86);expect("\"unread\":0");key(13);
 motionRun("chat-profile",13,4);expect("\"sheet\":1");shot("chat-profile");
 key(0xb6);key(0xb6);key(13);expect("\"alerts\":2");
 key(13);key(0xb6);key(0xb6);key(13);expect("\"alerts\":3");
 key(13);for(int i=0;i<5;i++)key(0xb6);key(13);expect("\"alerts\":0");
 motionRun("chat-focus",0xb5,3);motionRun("chat-up",0xb5,3);shot("chat-focus");
 receive("OK");expect("\"new_messages\":1");expect("\"unread\":1");expect("\"chat_offset\":2");
 motionRun("chat-info",13,4);shot("chat-info");key(0xb7);key('r');
 expect("Base camp");expect("\"unread\":0");
 motionRun("chat-send",13,4);shot("chat-sent");
 key('a');key('b');key(0xb4);key(8);key(0xb7);key(8);expect("\"composer_bytes\":0");
 if(uiStatus().indexOf("\"keyboard_language\":\"RU\"")>=0){uiKey(' ');uiKey(' ');tick();}
 for(char c:std::string(":fire:"))key(c);
 expect("🔥");key(8);expect("\"composer_bytes\":0");
 key(0x86);key('/');for(char c:std::string("bridge"))key(c);
 shot("chat-search");key(13);expect("\"browsing\":true");expect("\"chat_offset\":2");
 key(0x86);key(0x86);at("threads");expect("\"searching\":true");key(0x86);expect("\"searching\":false");
 key(0x82);tile("gazette");key(13);at("gazette");shot("m9-gazette");key('c');shot("m9-feeds");key(0x86);
 key(0x85);at("map");maps.center(0,-.005);maps.available=true;maps.zoom=15;
 tick();shot("m9-camera");
#include "scenario_layers.inc"
 motionRun("map-pan",0xb7,4);motionRun("map-zoom",'o',4);
 if(maps.zoom!=16){puts("FAIL plain O zoom in");exit(1);}
 motionRun("map-out",'I',4);
 if(maps.zoom!=15){puts("FAIL plain I zoom out");exit(1);}
 motionInterrupt("map-retarget",0xb4,2,0xb4);
 maps.center(0,-.005);tick();motionRun("map-menu",'m',3);shot("m9-tools");key(13);key('a');key(13);
 maps.center(0,.005);key(13);
 for(int i=0;i<330;i++){fakeMillis+=16;uiTick();}
 expect("\"atlas_ready\":true");expect("\"atlas_steps\":3");shot("m9-atlas");key(0x86);
 static groupmap::Store store;groupmap::data=&store;
 key('g');key('+');shot("m9-group");key(13);key(13);expect("\"group_mode\":4");shot("m9-object");
 key(0x82);
 scrollScenario();
 reactionChecks();
#include "scenario_files.inc"
#endif
 printf("motion checks passed\n");
}
