// M9 node catalogue on the screens: M9_SAVED_CHECK=1 bash tools/ui_preview/build.sh m9 OUT. Everything is synthetic:
// the SD card is the preview's in-memory file map, the nodes are made up here, no file of a device is read.
#if defined(MM_BOARD_M9)
 if(getenv("M9_SAVED_CHECK")){
  auto require=[](bool pass,const char* label){if(!pass){printf("FAIL %s: %s\n",label,uiStatus().c_str());exit(1);}};
  auto has=[](const String& value){return uiStatus().indexOf(value)>=0;};
  auto on=[](const char* page){return uiStatus().indexOf(String("\"page\":\"")+page+"\"")>=0;};
  auto savedCard=[]{String s=uiStatus();int a=s.indexOf("\"selected_node\":\"");return a>=0&&!meshRadio.findContact(strtoull(s.substring(a+17,a+33).c_str(),nullptr,16));};
  auto pump=[](unsigned steps){for(unsigned i=0;i<steps;i++){fakeMillis+=50;nodebook::tick();}};
  require(previewFs::files().count("/meshmesh/nodes.bin")==0,"the preview starts without a catalogue");
  const double lat=hardware.gps.location.lat(),lon=hardware.gps.location.lng();
  constexpr unsigned Total=1500;
  {
   // The card as an earlier session left it: records in the file format, heard over the last months.
   std::vector<uint8_t> file;uint32_t now=time(nullptr);
   const char* names[]={"Тополь","Ridge RPT","Берег","Hill Room","Маяк","North RPT","Скала","Lake"};
   for(unsigned i=0;i<Total;i++){
    nodebook::Node n;uint32_t x=(i+7)*2654435761u;
    for(auto& b:n.key){x^=x<<13;x^=x>>17;x^=x<<5;b=x>>11;}
    snprintf(n.name,sizeof n.name,"%s %u",names[i%8],i);n.type=i%8==3?3:i%5==0?1:2;
    if(i%6){ // a wide cloud with a few nodes close to the device
     double r=i<13?0.003+0.0006*i:0.02+0.0009*(i%700);
     n.lat=lround((lat+r*sin(i*2.4))*1e6);n.lon=lround((lon+1.7*r*cos(i*2.4))*1e6);}
    n.seen=now-600-i*7200;n.first=n.seen-86400;n.advert=n.seen;n.rev=i+1;n.rssi=-70-int(i%50);n.snr=30-int(i%70);n.flags=nodebook::FlagSignal;
    n.hops=i%7;n.pathLength=i%3?(0x40|(i%4)):255;n.kind=0xA1;
    uint32_t crc=0xffffffff;for(size_t k=0;k<offsetof(nodebook::Node,crc);k++){crc^=((uint8_t*)&n)[k];for(int b=0;b<8;b++)crc=crc>>1^(0xedb88320&-(crc&1));}n.crc=~crc;
    file.insert(file.end(),(uint8_t*)&n,(uint8_t*)&n+sizeof n);
   }
   previewFs::files()["/meshmesh/nodes.bin"]=file;
  }
  hardware.sdOk=true;nodebook::begin();
  key(0x82);
  for(unsigned i=0;i<meshRadio.peerCount;i++){auto& p=meshRadio.peers[i];for(int k=0;k<8;k++)p.publicKey[k]=uint8_t(p.id>>(56-8*k));
   nodebook::Heard h;h.now=p.heard;h.rssi=p.rssi;h.snr=p.snr;h.hops=p.hops;
   nodebook::note(p.publicKey,p.name,p.type,1,lroundf(p.latitude*1e6f),lroundf(p.longitude*1e6f),255,nullptr,h);}
  require(nodebook::status().loading,"the card is read in the background");
  pump(400);
  require(nodebook::count()==Total+meshRadio.peerCount&&!nodebook::status().loading,"all saved nodes are back");
  unsigned active=meshRadio.peerCount;

  // The map: every saved node is drawn, arrows reach one, OK opens its card.
  key(0x85);maps.haveCenter=true;maps.follow=false;maps.zoom=14;maps.center(lat,lon);shot("saved-map");
  maps.zoom=10;maps.center(lat,lon);shot("saved-map-wide");
  maps.zoom=14;maps.center(lat,lon);key('p');require(has("\"map_snap\":true"),"snap engaged");
  auto picked=[&]{String s=uiStatus();int a=s.indexOf("\"map_node\":\"");return a<0?uint64_t(0):uint64_t(strtoull(s.substring(a+12,a+28).c_str(),nullptr,16));};
  for(int i=0;i<40&&(!picked()||meshRadio.findContact(picked()));i++)key(i%4==0?0xb7:i%4==1?0xb5:i%4==2?0xb4:0xb6);
  uint64_t id=picked();auto* node=nodebook::find(id);
  require(node&&!meshRadio.findContact(id),"arrows select a saved node");
  require(fabs(maps.latitude-node->lat/1e6)<0.00002&&fabs(maps.longitude-node->lon/1e6)<0.00002,"the map is centred on it");
  shot("saved-map-pick");
  key(13);require(on("node")&&savedCard()&&!meshRadio.findContact(id),"OK opens a full card from the map");shot("saved-card");
  key(0x86);require(on("map")&&picked()==id,"BACK keeps the selection");
  require(meshRadio.peerCount==active,"viewing does not evict anyone");

  key(0x82);strlcpy(config.apps,"nodes",sizeof config.apps);key(13);
  require(on("nodes")&&has(String("\"visible_nodes\":")+String(nodebook::count())),"active and saved listed once");shot("saved-nodes");
  key(0xb7);key(0xb7);require(has("\"node_filter\":2"),"repeater filter");
  auto selection=[](){String s=uiStatus();int a=s.indexOf("\"selected_node\":\"");return s.substring(a+17,a+33);};
  auto fav=strtoull(selection().c_str(),nullptr,16);key(13);key('f');
  require(nodebook::find(fav)&&(nodebook::find(fav)->flags&nodebook::FlagFavorite),"star from repeater card");
  key(0x86);key(0xb7);key(0xb7);
  require(has("\"visible_nodes\":1")&&strtoull(selection().c_str(),nullptr,16)==fav,"favorites only");shot("saved-favorite");
  key('F');require(has("\"visible_nodes\":0"),"remove last favorite");key(0xb7);
  key(0xb7);require(has("\"node_filter\":1"),"people filter");shot("saved-list-people");
  for(int i=0;i<20&&!savedCard();i++)key(0xb6);
  require(savedCard(),"a saved person is selectable");
  String who=selection();
  key(13);require(on("node")&&savedCard()&&selection()==who,"full card from list");shot("saved-card-chat");
  key(0x86);require(on("nodes")&&selection()==who,"focus survives viewing");
  key(0x81);key('m');require(has("\"searching\":true"),"typing starts chat search");key(0x86);
  key('c');for(char k:std::string("MaYaK"))key(k);
  require(on("nodes")&&savedCard()&&!has("\"visible_nodes\":0,"),"transliterated contact");shot("contact-find");
  key('x');require(has("\"visible_nodes\":0"),"no false match");key(8);
  who=selection();key(13);require(on("chat"),"filtered DM");key(0x86);
  require(on("nodes")&&selection()==who,"return to filtered list");key(0x86);key(0xb5);
  require(on("nodes")&&savedCard(),"saved people also in contacts");
  who=selection();key(13);require(on("chat")&&!meshRadio.findContact(strtoull(who.c_str(),nullptr,16)),"open DM directly");
  key(0x86);require(on("nodes")&&selection()==who,"DM returns to selected person");
  key(0x86);require(on("threads"),"one back to chat list");
  active=meshRadio.peerCount;

  // The trace builder may use a saved repeater; nothing is sent by choosing one.
  strlcpy(config.apps,"trace",sizeof config.apps);key(0x82);key(13);
  require(on("trace")&&remote::manualTrace.state==remote::Idle,"trace opens");
  maps.zoom=14;key(0xb7);key(13);key(0xb7);key(13);require(has("\"trace_chain\":2"),"two repeaters chosen");shot("saved-trace");
  require(meshRadio.peerCount==active,"choosing does not change the contacts");

  // Drawing cost with thousands of nodes on the host: a guard against accidental quadratic work.
  key(0x85);maps.zoom=9;maps.center(lat,lon);
  auto started=std::chrono::steady_clock::now();for(int i=0;i<50;i++){maps.pan(1,0);tick();}
  double ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-started).count()/50;
  printf("saved nodes: %u, map frame %.2f ms on the host\n",nodebook::count(),ms);require(ms<60,"map frame time");
  pump(3000);require(!nodebook::status().unsaved&&!nodebook::status().failed,"changes are saved");
  puts("M9 saved nodes UI passed");
  return 0;
 }
#endif
