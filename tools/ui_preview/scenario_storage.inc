#if defined(MM_BOARD_M9)
 if(getenv("M9_STORAGE_CHECK")){
  auto check=[](bool pass,const char* why){if(!pass){printf("FAIL M9 storage: %s\n",why);exit(1);}};
  auto has=[](const char* json){return uiStatus().indexOf(json)>=0;};
  config.dimAfter=config.autoLock=0;
  key(0x82);
  key(0x90);for(int i=0;i<5;i++)key(0xb5);key(13);
  check(has("\"page\":\"energy\""),"settings");
  shot("energy");
  key(0x82);
  nodebook::begin();
  for(int n=0;n<40&&nodebook::status().loading;n++){fakeMillis+=100;nodebook::tick();}
  uint8_t synthetic[32]={0x22,0x33,0x44,0x55,0x66};
  check(nodebook::note(synthetic,"Hill",2,1735689700,1000000,2000000,255,nullptr,{}),"catalogue seed");
  key(0xb7);key(13); // the second tile
  check(has("\"page\":\"nodes\""),"nodes");
  check(has("\"saved_nodes\":true"),"unified catalogue");
  for(int i=0;i<MAX_CONTACTS&&!has("2233445566000000");++i)key(0xb6);shot("catalogue");
  key(13);check(has("\"page\":\"node\""),"saved card");shot("saved-node");
  check(!meshRadio.findContact(0x2233445566000000ULL),"view without activation");
  key(13);check(meshRadio.findContact(0x2233445566000000ULL)!=nullptr,"activate for node access");
  key(0x82);
  check(getenv("M9_TEST_STORAGE"),"temporary storage");
  std::string dir=getenv("M9_TEST_STORAGE");
  archive::previewRoots((dir+"/sd").c_str(),(dir+"/flash").c_str());
  for(int n=0;n<100&&!archive::ready();n++)archive::tick();
  check(archive::ready(),"mount");
  meshRadio.historyCount=0;
  for(unsigned i=1;i<=110;i++){
   ChatMessage m;m.id=i;m.source=peerId(5);m.destination=meshmesh::Broadcast;
   m.session=m.timestamp=1735689600+i;m.status=ChatMessage::Received;
   strcpy(m.name,"Hill");snprintf(m.text,sizeof m.text,"Example %u",i);
   archive::enqueue(m,false,false);
   for(int n=0;n<50&&archive::stats().queued;n++)archive::tick();
   if(i>106)meshRadio.history[meshRadio.historyCount++]=m;
  }
  check(archive::stats().written==110,"archive seed");
  auto settleSearch=[](){for(int t=0;t<80;t++){fakeMillis+=25;uiTick();}};
  key(0x81);key('/');for(char c:std::string("example"))key(c);
  settleSearch();check(has("\"matches\":110")&&has("\"scanning\":false"),"whole archive without recent duplicates");
  key(0x86);key('/');for(char c:std::string("example 23"))key(c);
  settleSearch();check(has("\"matches\":1"),"one old match");shot("search-archive");
  key(13);key(13);check(has("\"sheet\":0"),"ignore actions until result loaded");
  key(0x86);check(has("\"searching\":true"),"cancel open");
  key(13);settleSearch();
  check(archive::view.active()&&has("\"chat_offset\":8")&&has("\"browsing\":true")&&
        archive::view.at(archive::view.size()-9).id==23,"archive result in context");
  shot("search-context");
  key(0x86);key(0x86);check(has("\"searching\":true")&&has("\"matches\":1"),"return to results");
  key(0x86);
  key(0x81);key(13);check(has("\"page\":\"chat\""),"public chat");
  auto scroll=[&](int direction){
   key(direction);
   for(int t=0;t<40;t++){fakeMillis+=20;uiTick();}
  };
  for(int i=0;i<98;i++)scroll(0xb5);
  check(archive::view.active()&&archive::view.hasNewer()&&archive::view.indexAt(0)<15,"older windows");
  shot("archive");key(13);check(has("\"sheet\":2"),"archive details");key(0x86);
  for(int i=0;i<120;i++)scroll(0xb6);
  check(!archive::view.active()&&has("\"browsing\":false"),"return to live");
  key(0x86);meshRadio.historyCount=0;key(13);
  for(int i=0;i<50;i++){fakeMillis+=20;uiTick();}
  check(archive::view.size()&&archive::view.at(archive::view.size()-1).id==110&&!has("\"browsing\":true"),"display archive without recent rows");
  scroll(0xb5);scroll(0xb5);key(0x86);
  for(int i=0;i<50;i++){fakeMillis+=20;uiTick();}
  check(archive::view.size()&&archive::view.at(archive::view.size()-1).id==110,"back to latest on SD");
  key(0x86);
  for(unsigned i=111;i<=150;i++){
   ChatMessage m;m.id=i;m.source=peerId(5);m.destination=meshmesh::Broadcast;
   m.session=m.timestamp=1735689600+i;m.status=ChatMessage::Received;
   strcpy(m.name,"Hill");snprintf(m.text,sizeof m.text,"Example %u",i);
   archive::enqueue(m,false,false);
   for(int n=0;n<50&&archive::stats().queued;n++)archive::tick();
  }
  key('/');for(char c:std::string("example"))key(c);
  settleSearch();check(has("\"matches\":128"),"first search page");
  for(int n=0;n<128;n++)key(0xb6);
  settleSearch();check(has("\"matches\":150"),"next search page");
  key(13);settleSearch();
  check(archive::view.size()>=9&&archive::view.at(archive::view.size()-9).id==22,"page boundary exact match");
  key(0x86);key(0x86);key(0xb5);settleSearch();key(13);settleSearch();
  check(archive::view.size()>=9&&archive::view.at(archive::view.size()-9).id==23,"previous page exact match");
  puts("M9 storage UI checks passed");return 0;
 }
#endif
