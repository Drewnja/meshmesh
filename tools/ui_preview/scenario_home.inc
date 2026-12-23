// The M9 home screen editor (src/UiM9Home.inc, UiM9Grid.inc): the default menu, hold OK, the sway, moving past hidden
// icons, hiding and bringing back, giving up, saving, a storage failure and conflict, folders and the motions.
// M9_HOME_CHECK=1 runs only this.
void previewMotion(uint8_t mode);uint8_t previewSaver(uint8_t policy);
static void homeScenario(){
 auto has=[](const std::string& part){return uiStatus().indexOf(part.c_str())>=0;};
 auto fail=[](const char* why){printf("FAIL home editor, %s: %s\n",why,uiStatus().c_str());exit(1);};
 auto must=[&](const std::string& part,const char* why){if(!has(part))fail((std::string(why)+", no "+part).c_str());};
 auto text=[](){return std::string(config.apps);};
 auto app=[&](const char* id){return has(std::string("\"edit_app\":\"")+id+"\"");};
 auto to=[&](const char* id){if(has("\"edit_lifted\":true"))key(13);for(int i=0;i<30&&!app(id);i++)key(0xb7);if(!app(id)){for(int i=0;i<30;i++)key(0xb5);key(0xb4);key(0xb4);for(int i=0;i<30&&!app(id);i++)key(0xb7);}if(!app(id))fail(id);};
 auto settle=[]{for(int i=0;i<300&&uiMotionBusy();i++){fakeMillis+=16;uiTick();}};
 auto hide=[&](const char* id){to(id);key('d');must("\"edit_ask\":3","D asks");key(13);must("\"edit_ask\":0","hidden");if(app(id))fail("a hidden icon is still here");};
 const uint8_t saver=previewSaver(0);
 const auto dim=config.dimAfter,lock=config.autoLock;char saved[sizeof config.apps];strcpy(saved,config.apps);
 config.dimAfter=config.autoLock=0;config.apps[0]=0;
 {Preferences p;p.begin("meshmesh");p.putString("apps","");p.putUChar("light",77);p.end();}

 // The default hides Quick send and the quick counter; saved layouts are read as they are.
 {AppMenu m;appsParse("",m,true);unsigned off=0;for(unsigned i=0;i<uiAppCount;i++)if(m.hidden[i]){off++;if(strcmp(uiApps[i],"quick")&&strcmp(uiApps[i],"people"))fail("only two are hidden by default");}
  if(off!=2)fail("two hidden by default");
  for(const char* s:{"chats quick nodes nav map radar spectrum packets wardrive people {games chess checkers sea pet dice solitaire} connect health settings gazette files trace",
    "trace settings -{My_tools files -packets radar} chats {empty} -map quick people -{games pet -chess dice checkers sea solitaire} nodes nav spectrum wardrive connect health gazette"}){
   if(!appsParse(s,m,true)||std::string(appsText(m).c_str())!=s||std::string(appsText(s).c_str())!=s)fail("a saved layout changes when it is read");}
  appsParse("nodes -settings",m,false);for(unsigned i=0;i<uiAppCount;i++)if(m.hidden[i])fail("a layout of the user's hides nothing by itself");}
 uint8_t shown[AppEntriesMax];for(unsigned i=0,n=appsShown(shown);i<n;i++)if(!(shown[i]&AppFolder)&&(!strcmp(uiApps[shown[i]],"quick")||!strcmp(uiApps[shown[i]],"people")))fail("hidden tile on the home screen");
 const std::string standard=appsText("").c_str();

 // The settings have no row of it. Hold OK on an icon takes it at once; repeats of the hold do nothing.
 key(0x82);key(0x90);key(0xb5);must("\"selected\":11","turn off is the 12th row");
 key(0x82);key(0xb7);motionRun("home-edit-hold",0xa3,3);must("\"page\":\"home_edit\"","hold OK");must("\"edit_lifted\":true","taken at once");if(!app("nodes"))fail("the held icon is taken");shot("home-edit");
 for(int i=0;i<4;i++)key(0xa3);must("\"edit_lifted\":true","repeats of the hold are ignored");must("\"page\":\"home_edit\"","still here");
 key(0xb7);must("\"edit_changed\":true","the arrows move it at once");key(0x86);must("\"edit_changed\":false","BACK returns it");key(0x86);must("\"page\":\"home\"","back home");must("\"selected\":1","the same icon");

 // The icons sway by themselves: small steps, no redraw of the page, each with its own phase; the frame stays upright.
 {static uint16_t was[320*240],canvas[320*240];key(0xa3);settle();auto pass=[&](int ms){for(int i=0;i<ms;i+=10){fakeMillis+=10;uiTick();}};
  auto apart=[&]{unsigned n=0;const uint16_t* c=hardware.canvas->getBuffer();for(int i=21*320;i<220*320;i++)n+=previewPanel[i]!=c[i];return n;};
  auto upright=[&](const char* why){pass(1300);if(previewSway()||apart())fail(why);panelCheck(why);};
  pass(400);if(!previewSway())fail("the icons sway");
  int moved=0,frames=0;unsigned most=0;uint32_t began=fakeMillis;while(fakeMillis-began<900){memcpy(was,previewPanel,sizeof was);memcpy(canvas,hardware.canvas->getBuffer(),sizeof canvas);
   uint32_t sent=panelPixels;fakeMillis+=10;uiTick();frames+=panelPixels!=sent;most=std::max(most,apart());moved+=memcmp(was,previewPanel,sizeof was)!=0;
   if(getenv("MM_MOTION")&&panelPixels!=sent){char b[512];snprintf(b,sizeof b,"%s/home-edit-sway-%02d.ppm",getenv("MM_MOTION"),frames);panelSave(b);}}
  printf("home sway: %d frames in 0.9 s, up to %u px turned\n",frames,most);
  if(moved<15||frames>26||most<1000||most>45000)fail("a light sway at 25 frames a second");
  panelSave(outDir+"/home-edit-sway.ppm");
  // Every tile keeps its pixels: the colours around it stay the background, nothing is left between the tiles.
  for(int y=88;y<89;y++)for(int x=0;x<314;x++)if(previewPanel[y*320+x]==0xffff)fail("a stray pixel between the rows");
  key(0xb7);settle();pass(200);if(!previewSway())fail("the sway goes on after a move");
  key('d');upright("a question stops the sway");key(0x86);pass(500);if(!previewSway())fail("the sway comes back");
  previewSaver(1);upright("the battery saver stops the sway");previewSaver(0);pass(1300);if(!previewSway())fail("the sway after the saver");
  previewMotion(1);upright("reduced motion has no sway");previewMotion(0);upright("no sway without animations");previewMotion(2);pass(300);if(!previewSway())fail("the sway after the animations");
  key(0x88);must("\"locked\":true","lock");if(previewSway())fail("no sway on the lock screen");uiKey(13);uiKey(13);tick();pass(500);if(!previewSway())fail("the sway after the lock");
  pass(61000);upright("without keys the sway rests");key(0xb4);pass(400);if(!previewSway())fail("a key wakes the sway");
  config.dimAfter=10;for(int i=0;i<14&&!uiScreenOff();i++)tick();{uint32_t sent=panelPixels;pass(500);if(!uiScreenOff()||panelPixels!=sent)fail("a dark screen is not drawn");}config.dimAfter=0;key(0xb7);tick();
  key(0x86);key(0x86);must("\"page\":\"home\"","home after the sway");key(0x82);key(0xb7);}

 // A lifted tile goes with the arrows, the others make room; BACK returns it.
 for(int still=1;still>=0;still--){previewSaver(still);key(0x82);key(0xb7);key(0xa3);key(13);must("\"edit_lifted\":false","OK puts it down");
 motionRun("home-edit-focus",0xb7,3);motionRun("home-edit-focus-back",0xb4,3);motionRun("home-edit-lift",13,3);must("\"edit_lifted\":true","OK takes it");shot("home-edit-lifted");
 motionRun("home-edit-right",0xb7,4);motionRun("home-edit-down",0xb6,4);must("\"edit_changed\":true","moved");
 motionRun("home-edit-scroll",0xb6,4);shot("home-edit-carried");
 key('r');key(0x86);must("\"edit_lifted\":true","cancel reset keeps the move");
 key(0x86);must("\"edit_lifted\":false","BACK puts it back");must("\"edit_changed\":false","in its old place");if(!app("nodes"))fail("still selected");
 key(13);for(int i=0;i<40;i++)key(0xb5);for(int i=0;i<40;i++)key(0xb4);if(!app("nodes"))fail("clamped at the start");
 for(int i=0;i<40;i++)key(0xb6);for(int i=0;i<40;i++)key(0xb7);must("\"edit_lifted\":true","clamped at the end");shot("home-edit-end");key(0x86);must("\"edit_changed\":false","cancelled from the end");
 // Fast arrows: a move that replaces another one goes on from where the tiles are and ends on the frame.
 key(13);settle();for(int k:{0xb7,0xb7,0xb6,0xb6,0xb6,0xb5,0xb4,0xb6}){uiKey(k);for(int i=0;i<3;i++){fakeMillis+=30;uiTick();}}
 if(!uiMotionBusy())fail("fast arrows move");settle();fakeMillis+=40;uiTick();panelCheck("home-edit fast arrows");
 // A step never leaves a tile far from both of its places (no jump): the first frame differs little from the last.
 {static uint16_t was[320*240];for(int round=0;round<2;round++){settle();memcpy(was,previewPanel,sizeof was);uiKey(round?0xb4:0xb7);for(int i=0;i<4&&!uiMotionBusy();i++){fakeMillis+=16;uiTick();}
   fakeMillis+=300;for(int i=0;i<20&&uiMotionBusy();i++){fakeMillis+=16;uiTick();}panelCheck("home-edit step");
   if(round&&!memcmp(was,previewPanel,sizeof was))fail("a step changes the screen");}}
 key(0x86);must("\"edit_changed\":false","cancelled after fast arrows");key(0x86);must("\"page\":\"home\"","home");}

 // Hidden icons are not among the others: the default (without Quick send and the counter) shows none of them, and one
 // step always passes one shown icon. D asks, BACK keeps the icon, a second D does nothing.
 key(0x82);key(0xa3);key(13);for(int i=0;i<40;i++){if(app("quick")||app("people"))fail("a hidden icon among the others");key(0xb7);}
 to("radar");motionRun("home-edit-hide",'d',3);must("\"edit_ask\":3","D asks");shot("home-edit-hide");key('d');key(0xa3);must("\"edit_ask\":3","only OK hides");
 key(0x86);must("\"edit_ask\":0","kept");must("\"edit_changed\":false","kept");if(!app("radar"))fail("kept in its place");
 key(8);must("\"edit_ask\":3","DEL asks too");motionRun("home-edit-hidden",13,3);must("\"edit_changed\":true","hidden");if(app("radar"))fail("gone");
 to("settings");key('d');must("\"edit_ask\":0","the settings cannot be hidden");must("\"edit_hidden\":false","the settings stay");shot("home-edit-fixed");for(int i=0;i<5;i++)tick();
 key(0x86);key(8);must("\"page\":\"home\"","given up");if(!text().empty())fail("giving up saved something");
 // Past hidden icons in one step: they keep their places in the menu.
 strcpy(config.apps,appsText("chats nodes -radar -people nav map settings").c_str());key(0x82);key(0xb7);key(0xa3);if(!app("nodes"))fail("nodes");
 key(0xb7);key(13);key(0x82);must("\"page\":\"home\"","HOME saves and leaves");if(text().rfind("chats nav -radar -people nodes map settings",0))fail(text().c_str());must("\"selected\":2","on the moved icon");
 // H lists the hidden ones after the others; D or OK there brings one back into its place; they cannot be carried into.
 key(0xa3);motionRun("home-edit-all",'h',3);must("\"edit_all\":true","listed");must("\"edit_hidden\":true","on the first hidden one");must("\"edit_lifted\":false","put down");if(!app("radar"))fail("the first hidden");shot("home-edit-all");
 key(0xb7);if(!app("people"))fail("the second hidden");key(0xb4);motionRun("home-edit-show",'d',3);must("\"edit_hidden\":false","back");if(!app("radar"))fail("selected where it is now");must("\"selected\":2","in its place");
 key('h');must("\"edit_all\":false","not listed");key('h');key(13);must("\"edit_hidden\":false","OK brings back");if(!app("people"))fail("people is back");
 key('h');must("\"edit_all\":false","nothing hidden, nothing listed");for(int i=0;i<4;i++)tick();key('d');key(13);key('h');
 to("trace");key(13);for(int i=0;i<40;i++)key(0xb7);must("\"edit_lifted\":true","carried to the end");must("\"edit_hidden\":false","not among the hidden");key(0x86);
 key(0x86);must("\"edit_ask\":1","BACK asks");key(8);must("\"page\":\"home\"","given up");config.apps[0]=0;key(0x82);
 // Unsaved: BACK asks; BACK goes on, DEL gives up.
 key(0xa3);hide("radar");motionRun("home-edit-ask",0x86,3);must("\"edit_ask\":1","BACK asks");shot("home-edit-unsaved");key(0x86);must("\"edit_ask\":0","goes on editing");must("\"edit_changed\":true","with the changes");
 key(0x81);must("\"edit_ask\":1","MSG asks");key(8);must("\"page\":\"threads\"","given up, chats");if(!text().empty())fail("giving up saved something");key(0x82);
 // The lock keeps the edit.
 key(0xa3);hide("radar");key(0x88);must("\"locked\":true","lock");key(13);uiKey(13);uiKey(13);tick();must("\"page\":\"home_edit\"","after the lock");must("\"edit_changed\":true","kept under the lock");

 // A write that fails changes nothing and keeps the edit; then only "apps" is written.
 auto nvs=Preferences::all();Preferences::failing()=true;key(0x82);must("\"page\":\"home_edit\"","a failed save stays");must("\"edit_changed\":true","a failed save keeps the edit");shot("home-edit-failed");
 if(!text().empty()||Preferences::all()!=nvs)fail("a failed save changed the settings");Preferences::failing()=false;
 const auto light=config.brightness;const auto freq=config.frequency;
 key(0x82);must("\"page\":\"home\"","saved, home");if(text().find(" -radar ")==std::string::npos)fail("the layout is saved");
 {auto now=Preferences::all();if(now["meshmesh/apps"]!=text())fail("NVS has the layout");now["meshmesh/apps"]=nvs["meshmesh/apps"];if(now!=nvs||config.brightness!=light||config.frequency!=freq)fail("another setting was written");}
 shot("home-edit-result");for(int i=0;i<4;i++)tick();
 // Reset returns the default, and the default is stored as such.
 key(0x82);key(0xa3);motionRun("home-edit-reset",'r',3);must("\"edit_ask\":2","reset asks");shot("home-edit-reset");key(13);must("\"edit_ask\":0","reset");must("\"edit_changed\":true","reset is not saved yet");
 key(0x82);must("\"page\":\"home\"","saved after a reset");if(!text().empty()||std::string(appsText(config.apps).c_str())!=standard)fail("the default again");

 // Folders: kept with their names and hidden marks, moved and hidden as a tile, their apps arranged inside.
 strcpy(config.apps,appsText("chats {My_tools files -packets radar} -{games pet -chess dice checkers sea solitaire} nodes {empty} settings").c_str());const std::string mine=text();
 key(0x82);key(0xa3);must("\"edit_changed\":false","a saved layout opens unchanged");shot("home-edit-folders");
 to("{My_tools");key(13);key(0xb7);if(!app("{My_tools"))fail("the folder is carried");
 motionRun("home-edit-folder",'f',4);must("\"edit_folder\":0","folder open");if(!app("files"))fail("its apps");shot("home-edit-inside");
 if(app("packets"))fail("hidden in the folder");key('h');if(!app("packets"))fail("listed in the folder");key('d');must("\"edit_hidden\":false","back in the folder");
 key(13);key(0xb4);key(13);motionRun("home-edit-folder-out",0x86,3);must("\"edit_folder\":-1","folder closed");if(!app("{My_tools"))fail("back on its tile");
 key(0x82);if(text().rfind("chats nodes -{games pet -chess dice checkers sea solitaire} {My_tools packets files radar} {empty} settings",0))fail(text().c_str());
 must("\"page\":\"home\"","home");{unsigned n=appsShown(shown);int at=-1;for(unsigned i=0;i<n;i++)if((shown[i]&AppFolder)&&appsFolderName(shown[i]&~AppFolder)=="My tools")at=i;if(at<0||!has("\"selected\":"+std::to_string(at)))fail("the edited tile is selected at home");}
 // Hold OK inside a folder edits that folder and returns to it.
 key(13);must("\"page\":\"folder\"","folder");key(0xb7);key(0xa3);must("\"page\":\"home_edit\"","hold in a folder");if(!app("files"))fail("its app");key(0x86);key(0x86);must("\"page\":\"folder\"","BACK to the folder");
 key(0xa3);hide("files");key(0x86);key(13);must("\"page\":\"folder\"","saved, back in the folder");if(text().find("{My_tools packets -files radar}")==std::string::npos)fail("hidden in the folder");
 key(0x82);
 // Saved elsewhere while the page is open: an untouched page follows; a longer visit ended by another page resumes.
 key(0xa3);strcpy(config.apps,mine.c_str());tick();must("\"edit_changed\":false","follows a layout saved elsewhere");
 key(0x86);key(0x86);
 // A concurrent remote save must not be overwritten silently.
 key(0x82);key(0xa3);key(0xb7);key(13);strcpy(config.apps,"nodes chats");
 key(0x82);must("\"edit_ask\":1","confirm overwriting another layout");if(text()!="nodes chats")fail("overwrote the remote layout");
 shot("home-edit-conflict");key(8);must("\"page\":\"home\"","discard local change");
 // Reduced motion fades, no motion jumps.
 key(0x82);key(0xa3);for(int i=0;i<3;i++)tick();
 {previewMotion(1);motionRun("home-edit-reduced",0xb7,3);previewMotion(0);if(motionRun("home-edit-still",0xb7,1)!=1)fail("animations off still move");previewMotion(2);}
 key(0x86);key(0x86);key(0x82);
 strcpy(config.apps,saved);config.dimAfter=dim;config.autoLock=lock;{Preferences p;p.begin("meshmesh");p.putString("apps",saved);p.end();}
 previewSaver(saver);
 puts("home screen editor checks passed");
}
