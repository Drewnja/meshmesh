#if defined(MM_BOARD_M9)
 if(getenv("M9_TRACE_CHECK")){
  auto require=[](bool pass,const char* label){if(!pass){printf("FAIL %s: %s\n",label,uiStatus().c_str());exit(1);}};
  auto has=[](const char* value){return uiStatus().indexOf(value)>=0;};
  auto on=[](const char* page){return uiStatus().indexOf(String("\"page\":\"")+page+"\"")>=0;};
  key(0x81);key('c');
  unsigned people=0;
  for(unsigned i=0;i<meshRadio.peerCount;i++)if(meshRadio.peers[i].type==1)++people;
  require(on("nodes")&&has("\"contacts_only\":true")&&has((String("\"visible_nodes\":")+String(people)).c_str()),"only chat contacts");
  shot("check-contacts");key(13);require(on("chat"),"write directly to contact");
  key(0x86);require(on("nodes"),"return to contacts");
  key(0x86);require(on("threads"),"return to chats");
  for(unsigned i=0;i<meshRadio.peerCount;i++)meshRadio.peers[i].position=false;
  for(unsigned i:{0u,1u,4u}){
   auto& p=meshRadio.peers[i];p.position=true;p.latitude=hardware.gps.location.lat();p.longitude=hardware.gps.location.lng()+0.002f*(i==4?2:i);
  }
  auto& r1=meshRadio.peers[1];auto& r2=meshRadio.peers[4];
  r2.type=2;r2.publicKey[0]=r1.publicKey[0];r2.publicKey[1]=0xC8;
  auto history=meshRadio.historyCount;auto delivered=meshRadio.delivered;
  remote::discovery={};remote::manualTrace={};
  key(0x86);key(0x85);maps.center(hardware.gps.location.lat(),hardware.gps.location.lng());key('p');
  require(has("\"map_snap\":true"),"snap engaged");
  key(0xb7);require(uiStatus().indexOf(String("\"map_node\":\"")+meshRadio.idText(r1.id)+"\"")>=0,"right snaps to repeater");
  require(fabs(maps.longitude-r1.longitude)<0.00001,"selected repeater centered");
  shot("check-map-snap-ru");
  key(13);require(on("node"),"Enter opens node");shot("check-node-ru");
  r1.type=1;uiKey(13);
  require(on("node"),"stale Node action cannot open a different screen");
  r1.type=2;fakeMillis+=4000;tick();
  key(13);require(on("remote"),"node management opens");
  key(0xb7);key(0xb7);
  auto* session=remote::find(r1.id);require(session&&session->admin,"admin command selected");
  session->admin=false;auto traces=remote::legacyTraceCalls;uiKey(13);
  require(remote::legacyTraceCalls==traces,"a stale admin command cannot send a different remote operation");
  session->admin=true;fakeMillis+=4000;tick();
  key(0x86);require(on("node"),"management BACK returns to the card");
  key(0xb4);require(has("\"action\":2"),"left wraps in first row");
  key(0xb6);require(has("\"action\":4"),"down clamps in shorter row");
  key(0xb7);require(has("\"action\":3"),"right wraps in second row");
  key(0xb5);require(has("\"action\":0"),"up stays in column");
  key(0xb6);key(0xb7);key(13);
  require(on("trace")&&remote::discovery.state==remote::Idle,"opening Discover Path sends nothing");
  key(13);require(remote::discovery.state==remote::Waiting&&remote::discovery.id==r1.id,"Enter sends one flood request");
  key(13);require(remote::discovery.state==remote::Waiting,"no competing flood while waiting");
  remote::discovery.state=remote::Done;
  remote::discovery.outbound.length=65;memcpy(remote::discovery.outbound.hashes,r2.publicKey,2);
  remote::discovery.inbound.length=1;remote::discovery.inbound.hashes[0]=0xfa;
  key(0xb7);require(fabs(maps.longitude-r2.longitude)<0.00001,"discovery follows the resolved hop");shot("check-discovery-out");key(0xb6);key(0xb7);shot("check-discovery-in");
  require(meshRadio.historyCount==history&&meshRadio.delivered==delivered,"flood diagnostics never create message delivery");
  key(0x86);require(on("node"),"BACK to node");
  key(0x86);require(on("map")&&has("\"map_snap\":true"),"BACK restores snap");
  key('p');double before=maps.longitude;key(0xb7);
  require(has("\"map_snap\":false")&&maps.longitude>before,"arrows pan outside snap");
  // Synthetic overlapping cache, SD and network reads. The preview
  // draws fictional streets without starting the storage worker.
  tick(); // settle the pan before exercising the stationary HUD
  maps.viewTiles=6;maps.ramTiles=1;maps.fromSdTiles=1;maps.netTiles=1;
  maps.sdTiles=2;maps.sdReading=true;maps.fetching=2;maps.lastSdMs=96;maps.lastNetMs=478;
  shot("check-map-sources");
  maps.sdReading=false;maps.fetching=0;maps.fromSdTiles=5;maps.netTiles=0;maps.sdTiles=6;
  shot("check-map-cached");
  maps.ramTiles=0;maps.fromSdTiles=0;maps.netTiles=6;maps.sdTiles=2;
  shot("check-map-web");
  key('m');shot("check-map-times");key('V');shot("check-map-layers");key(0x86);key('m');key('D');shot("check-map-download");key(0x86);
  maps.viewTiles=maps.sdTiles=maps.netTiles=maps.lastSdMs=maps.lastNetMs=0;
  strlcpy(config.apps,"trace",sizeof config.apps);key(0x82);key(13);
  require(on("trace")&&remote::manualTrace.state==remote::Idle,"Trace Path launches without radio");
  maps.center(r1.latitude,r1.longitude);key(0xb4);key(13);key(0xb7);key(13);
  require(has("\"trace_chain\":2")&&remote::manualTrace.state==remote::Idle,"two arbitrary repeaters selected without radio");
  shot("check-trace-chain");
  key('F');require(on("trace")&&has("\"discover_node\""),"manual trace exposes flood alternative");
  require(remote::discovery.id==r1.id,"opening flood alternative sends nothing");
  key(0x86);require(has("\"trace_chain\":2"),"flood BACK keeps the manual chain");
  key('T');const auto& tr=remote::manualTrace;
  require(tr.state==remote::Waiting&&tr.hops==3&&tr.size==2,"trace waits on an actual three-hop route using two-byte hashes");
  require(!memcmp(tr.hashes,r1.publicKey,2)&&!memcmp(tr.hashes+2,r2.publicKey,2)&&!memcmp(tr.hashes+4,r1.publicKey,2),"trace returns on mirrored route");
  shot("check-trace-wait");
  remote::manualTrace.state=remote::Done;remote::manualTrace.elapsed=1462;
  for(unsigned i=0;i<=tr.hops;i++)remote::manualTrace.snr[i]=12-i*4;
  key('H');require(fabs(maps.longitude-r1.longitude)<0.00001,"SNR starts on the first repeater");
  for(int i=0;i<30;i++){fakeMillis+=16;uiTick();}
  uiKey(0xb7);fakeMillis+=48;uiTick();
  extern bool uiMotionBusy();
  require(uiMotionBusy(),"hop selection animates the camera");
  tick();require(fabs(maps.longitude-r2.longitude)<0.00001,"SNR follows the next repeater");shot("check-trace-snr");
  key(0xb7);require(fabs(maps.longitude-r1.longitude)<0.00001,"SNR follows the return route");
  key(0xb7);require(fabs(maps.longitude-hardware.gps.location.lng())<0.00001,"last SNR centers the device");
  key('H');key('E');key('F');key(13);
  require(remote::discovery.state==remote::Waiting,"separate discovery starts from the builder");
  remote::discovery.outbound.length=12;remote::discovery.state=remote::Done;
  for(unsigned i=0;i<10;i++)key(0xb7);
  key(0x86);key('H');shot("check-trace-after-long-discovery");
  require(on("trace")&&has("\"trace_state\":2"),"long discovery selection does not leak into trace results");
  require(meshRadio.historyCount==history&&meshRadio.delivered==delivered,"trace never marks a message delivered");
  puts("M9 node, map snap, trace and flood UI passed");
  return 0;
 }
#endif
