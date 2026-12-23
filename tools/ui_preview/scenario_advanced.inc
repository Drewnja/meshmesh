// M9 Settings > Advanced settings (src/UiM9Advanced.inc): the menu, its sections, BACK from each of them, and the ways
// that leave a section at once (HOME, the lock). Section contents have their own checks.
static void advancedScenario(){
 auto must=[](const char* field,const char* what){if(uiStatus().indexOf(field)<0){printf("FAIL advanced %s: %s\n",what,uiStatus().c_str());exit(1);}};
 auto no=[](const char* field,const char* what){if(uiStatus().indexOf(field)>=0){printf("FAIL advanced %s: %s\n",what,uiStatus().c_str());exit(1);}};
 const auto dimAfter=config.dimAfter,autoLock=config.autoLock;config.dimAfter=config.autoLock=0;
 auto enter=[&]{key(0x82);key(0x90);for(int i=0;i<3;i++)key(0xb5);must("\"selected\":10","settings row");};
 enter();shot("settings-advanced");
 motionRun("advanced-open",13,4);must("\"page\":\"advanced\"","open");must("\"advanced\":\"menu\"","menu");shot("advanced");
 motionRun("advanced-focus",0xb6,4);key(0xb5);
 std::vector<const char*> names;
#if defined(MM_M9_PANEL_LAB)
 names.push_back("display");
#endif
 for(auto name:{"sd","wifi_speed","resources"})names.push_back(name);
 for(unsigned i=0;i<names.size();i++){
  std::string field=std::string("\"advanced\":\"")+names[i]+"\"",image=std::string("advanced-")+names[i],sel="\"selected\":"+std::to_string(i);
  motionRun((image+"-in").c_str(),13,3);must(field.c_str(),"section");
  if(!strcmp(names[i],"display"))panelSave(outDir+"/advanced-display.ppm");else shot(image.c_str());
  motionRun((image+"-out").c_str(),0x86,3);must("\"advanced\":\"menu\"","back to the menu");must(sel.c_str(),"the row stays");
  // The lock and HOME close a section.
  key(13);must(field.c_str(),"open again");key(0x88);must("\"locked\":true","lock");uiKey(13);key(13);
  must("\"locked\":false","unlock");must("\"advanced\":\"menu\"","the lock closes a section");
  key(13);key(0x82);must("\"page\":\"home\"","home");no("\"advanced\"","left");
  key(0x90);must("\"page\":\"settings\"","settings");enter();key(13);
  for(unsigned k=0;k<=i;k++)key(0xb6);
 }
 must("\"selected\":0","the rows wrap");key(0xb5); // the last section: resources
 key(13);must("\"advanced\":\"resources\"","resources");
 for(int i=0;i<40;i++){fakeMillis+=500;uiTick();}
 shot("advanced-resources-graph");key(0xb7);shot("advanced-resources-more");key(0xb4);
 key(0x86);key(0x83);must("\"page\":\"diagnostics\"","module health from the menu");
 key(0x86);must("\"page\":\"advanced\"","back from module health");
 key(0x86);must("\"page\":\"settings\"","back to the settings");must("\"selected\":10","settings row again");
 // A dark screen: the display lab closes (it draws past the page), the other sections stay open.
 enter();key(13);
 for(unsigned i=0;i<names.size();i++){
  key(0x82);key(0x90);for(int up=0;up<3;up++)key(0xb5);key(13);for(unsigned k=0;k<i;k++)key(0xb6);
  key(13);config.dimAfter=10;for(int k=0;k<12&&!uiScreenOff();k++)tick();
  if(!uiScreenOff()){printf("FAIL advanced: the screen stays lit on %s\n",names[i]);exit(1);}
  config.dimAfter=0;key(0xb6);for(int k=0;k<4;k++)tick();panelCheck("wake");
  must(strcmp(names[i],"display")?(std::string("\"advanced\":\"")+names[i]+"\"").c_str():"\"advanced\":\"menu\"","after a dark screen");
 }
 // The screen settings no longer have the engineering row.
 key(0x82);key(0x90);key(0xb6);key(13);key(0xb5);must("\"selected\":13","Save is the last row");key(0x86);
 key(0x82);config.dimAfter=dimAfter;config.autoLock=autoLock;
 puts("advanced settings checks passed");
}
