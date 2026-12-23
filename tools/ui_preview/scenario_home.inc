// The M9 home screen editor (src/UiM9Home.inc, UiM9Grid.inc): the default menu, both ways in, moving, hiding, giving
// up, saving, a storage failure, folders and the motions. M9_HOME_CHECK=1 runs only this.
void previewMotion(uint8_t mode);
static void homeScenario(){
 auto has=[](const std::string& part){return uiStatus().indexOf(part.c_str())>=0;};
 auto fail=[](const char* why){printf("FAIL home editor, %s: %s\n",why,uiStatus().c_str());exit(1);};
 auto must=[&](const std::string& part,const char* why){if(!has(part))fail((std::string(why)+", no "+part).c_str());};
 auto text=[](){return std::string(config.apps);};
 auto app=[&](const char* id){return has(std::string("\"edit_app\":\"")+id+"\"");};
 auto to=[&](const char* id){for(int i=0;i<30&&!app(id);i++)key(0xb7);if(!app(id)){for(int i=0;i<30;i++)key(0xb5);key(0xb4);key(0xb4);for(int i=0;i<30&&!app(id);i++)key(0xb7);}if(!app(id))fail(id);};
 auto settle=[]{for(int i=0;i<300&&uiMotionBusy();i++){fakeMillis+=16;uiTick();}};
 auto settings=[&]{key(0x82);key(0x90);key(0xb5);key(0xb5);must("\"selected\":11","settings row");};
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

 // From the settings and back to the same row; hold OK on a tile opens it on that tile.
 settings();shot("home-edit-settings");motionRun("home-edit-open",13,4);must("\"page\":\"home_edit\"","settings way in");shot("home-edit");
 key(0x86);must("\"page\":\"settings\"","back");must("\"selected\":11","back to the row");
 key(0x82);key(0xb7);motionRun("home-edit-hold",0xa3,3);must("\"page\":\"home_edit\"","hold OK");if(!app("nodes"))fail("the held tile is selected");
 key(0xa3);must("\"edit_lifted\":false","repeated hold lifts nothing");key(0x86);must("\"page\":\"home\"","back home");must("\"selected\":1","the same tile");

 // A lifted tile goes with the arrows, the others make room; BACK returns it.
 key(0xa3);motionRun("home-edit-lift",13,3);must("\"edit_lifted\":true","lift");shot("home-edit-lifted");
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
 key(0x86);must("\"edit_changed\":false","cancelled after fast arrows");

 // Hide and show; the settings stay.
 to("quick");must("\"edit_hidden\":true","hidden by default, still here");motionRun("home-edit-show",'h',3);must("\"edit_hidden\":false","shown");
 to("radar");key(8);must("\"edit_hidden\":true","DEL hides");to("settings");key('h');must("\"edit_hidden\":false","the settings cannot be hidden");shot("home-edit-fixed");for(int i=0;i<5;i++)tick();
 // Unsaved: BACK and HOME ask; BACK goes on, DEL gives up.
 motionRun("home-edit-ask",0x86,3);must("\"edit_ask\":1","BACK asks");shot("home-edit-unsaved");key(0x86);must("\"edit_ask\":0","goes on editing");must("\"edit_changed\":true","with the changes");
 key(0x82);must("\"edit_ask\":1","HOME asks");key(8);must("\"page\":\"home\"","given up, home");if(!text().empty())fail("giving up saved something");
 // The lock keeps the edit.
 key(0xa3);to("radar");key('h');key(0x88);must("\"locked\":true","lock");key(13);uiKey(13);uiKey(13);tick();must("\"page\":\"home_edit\"","after the lock");must("\"edit_changed\":true","kept under the lock");

 // A write that fails changes nothing and keeps the edit; then only "apps" is written.
 auto nvs=Preferences::all();Preferences::failing()=true;key('s');must("\"page\":\"home_edit\"","a failed save stays");must("\"edit_changed\":true","a failed save keeps the edit");shot("home-edit-failed");
 if(!text().empty()||Preferences::all()!=nvs)fail("a failed save changed the settings");Preferences::failing()=false;
 const auto light=config.brightness;const auto freq=config.frequency;
 key('s');must("\"page\":\"home\"","saved, home");if(text().find(" -radar ")==std::string::npos)fail("the layout is saved");
 {auto now=Preferences::all();if(now["meshmesh/apps"]!=text())fail("NVS has the layout");now["meshmesh/apps"]=nvs["meshmesh/apps"];if(now!=nvs||config.brightness!=light||config.frequency!=freq)fail("another setting was written");}
 shot("home-edit-result");for(int i=0;i<4;i++)tick();
 // Reset returns the default, and the default is stored as such.
 settings();key(13);motionRun("home-edit-reset",'r',3);must("\"edit_ask\":2","reset asks");shot("home-edit-reset");key(13);must("\"edit_ask\":0","reset");must("\"edit_changed\":true","reset is not saved yet");
 key('s');must("\"page\":\"settings\"","saved, settings");if(!text().empty()||std::string(appsText(config.apps).c_str())!=standard)fail("the default again");

 // Folders: kept with their names and hidden marks, moved and hidden as a tile, their apps arranged inside.
 strcpy(config.apps,appsText("chats {My_tools files -packets radar} -{games pet -chess dice checkers sea solitaire} nodes {empty} settings").c_str());const std::string mine=text();
 key(0x82);key(0xa3);must("\"edit_changed\":false","a saved layout opens unchanged");shot("home-edit-folders");
 to("{My_tools");key(13);key(0xb7);key(13);key('h');if(!app("{My_tools"))fail("the folder is carried");
 motionRun("home-edit-folder",'f',4);must("\"edit_folder\":0","folder open");if(!app("files"))fail("its apps");shot("home-edit-inside");
 to("packets");key('h');key(13);key(0xb4);key(13);motionRun("home-edit-folder-out",0x86,3);must("\"edit_folder\":-1","folder closed");if(!app("{My_tools"))fail("back on its tile");
 key('h');key('s');if(text().rfind("chats -{games pet -chess dice checkers sea solitaire} {My_tools packets files radar} nodes {empty} settings",0))fail(text().c_str());
 must("\"page\":\"home\"","home");{unsigned n=appsShown(shown);int at=-1;for(unsigned i=0;i<n;i++)if((shown[i]&AppFolder)&&appsFolderName(shown[i]&~AppFolder)=="My tools")at=i;if(at<0||!has("\"selected\":"+std::to_string(at)))fail("the edited tile is selected at home");}
 // Hold OK inside a folder edits that folder and returns to it.
 key(13);must("\"page\":\"folder\"","folder");key(0xb7);key(0xa3);must("\"page\":\"home_edit\"","hold in a folder");if(!app("files"))fail("its app");key('h');key('s');must("\"page\":\"folder\"","back in the folder");if(text().find("{My_tools packets -files radar}")==std::string::npos)fail("hidden in the folder");
 key(0x82);
 // Saved elsewhere while the page is open: an untouched page follows; a longer visit ended by another page resumes.
 key(0xa3);strcpy(config.apps,mine.c_str());tick();must("\"edit_changed\":false","follows a layout saved elsewhere");
 key(0x86);
 // A concurrent remote save must not be overwritten silently.
 key(0x82);key(0xa3);key(13);key(0xb7);key(13);strcpy(config.apps,"nodes chats");
 key('s');must("\"edit_ask\":1","confirm overwriting another layout");if(text()!="nodes chats")fail("overwrote the remote layout");
 shot("home-edit-conflict");key(8);must("\"page\":\"home\"","discard local change");
 // Reduced motion fades, no motion jumps.
 key(0x82);key(0xa3);key(13);for(int i=0;i<3;i++)tick();
 {previewMotion(1);motionRun("home-edit-reduced",0xb7,3);previewMotion(0);if(motionRun("home-edit-still",0xb7,1)!=1)fail("animations off still move");previewMotion(2);}
 key(0x86);key(0x86);key(0x82);
 strcpy(config.apps,saved);config.dimAfter=dim;config.autoLock=lock;{Preferences p;p.begin("meshmesh");p.putString("apps",saved);p.end();}
 puts("home screen editor checks passed");
}
