#if defined(MM_BOARD_M9)
// The M9 route scheme (src/UiM9Route.inc): positions, then none at all, unknown and ambiguous hashes, hidden hops,
// a path longer than the screen, other copies of the packet.
static void m9RouteScenario(ChatMessage& m){
 auto has=[](const char* part){return uiStatus().indexOf(part)>=0;};
 auto must=[&](bool ok,const char* what){if(!ok){printf("FAIL m9 route %s: %s\n",what,uiStatus().c_str());exit(1);}};
 must(has("\"view\":\"scheme\"")&&has("\"stops\":5")&&has("\"unresolved\":1"),"scheme opens");
 shot("message-path");
 key(0xb6);key(0xb6);must(has("\"sel\":2"),"select the ambiguous hop");
 shot("message-path-ambiguous");
 key(13);must(has("\"view\":\"map\"")&&has("\"sel\":3"),"map moves to a located hop");
 shot("message-path-map");
 key('n');must(has("\"sel\":4"),"next located stop");key('p');key('p');must(has("\"sel\":1"),"previous located stop");
 shot("message-path-map-hop");
 key(13);must(has("\"view\":\"scheme\""),"back to the scheme");
 key(0x86);must(has("\"page\":\"chat\""),"back to the chat");
 ChatMessage original=m;
 // No positions: the contacts have none and there is no GPS fix. The scheme still opens.
 auto gps=hardware.gps.location;hardware.gps.location={false,0,0};
 for(unsigned i=0;i<meshRadio.peerCount;i++)meshRadio.peers[i].position=false;
 m.pathLen=2;m.path[0]=9;m.path[1]=2;m.hops=5;
 key(0x85);must(has("\"page\":\"map\"")&&has("\"view\":\"scheme\"")&&has("\"located\":0")&&has("\"stops\":5")&&has("\"unresolved\":3"),"opens without coordinates");
 shot("message-path-nocoords");
 key(13);must(has("\"view\":\"scheme\""),"no map without coordinates");
 key(0xb5);must(has("\"sel\":4"),"selection wraps up");
 key(0x86);
 // A long path with other copies and the signal: scrolls.
 m.pathLen=8;for(int i=0;i<8;i++)m.path[i]=i+1;m.hops=8;m.route=ChatMessage::RouteFlood;
 m.signal=true;m.snr=22;m.rssi=-93;m.heard=3;m.echoes=2;
 m.echo[0]={{1,0,0},1,-12};m.echo[1]={{7,0,0},1,6};
 key(0x85);must(has("\"stops\":12"),"long path");
 shot("message-path-long");
 for(int i=0;i<8;i++)key(0xb6);must(has("\"sel\":8")&&has("\"first\":4"),"scrolls with the selection");
 for(int i=0;i<12;i++)tick();shot("message-path-scrolled");
 for(int i=0;i<3;i++)key(0xb6);key(0xb6);must(has("\"sel\":0")&&has("\"first\":0"),"wraps to the top");
 key(0x86);
 // Direct, and a path that was not recorded.
 m.pathLen=0;m.hops=0;m.echoes=0;m.heard=0;
 key(0x85);must(has("\"stops\":2")&&has("\"hops\":0"),"direct");
 shot("message-path-direct");key(0x86);
 m.pathLen=255;m.hops=255;
 key(0x85);must(has("\"stops\":3"),"path not recorded");
 shot("message-path-unknown");key(0x86);
 // The synthetic message again, as the caller expects it.
 hardware.gps.location=gps;for(unsigned i=0;i<meshRadio.peerCount;i++)meshRadio.peers[i].position=true;
 m=original;key(0x85);must(has("\"view\":\"scheme\"")&&has("\"hops_located\":2"),"reopened");
}
#endif
// The current public post, two uniquely resolved repeaters and an ambiguous middle hash.
static void mapPathScenario(){
 auto must=[](bool ok){if(!ok){printf("FAIL message path: %s\n",uiStatus().c_str());exit(1);}};
 auto gps=hardware.gps.location;hardware.gps.location={true,0.001,0.005};
 unsigned peers=meshRadio.peerCount,count=meshRadio.historyCount;
 Peer saved[5];memcpy(saved,meshRadio.peers,sizeof saved);meshRadio.peerCount=5;
 for(int i=0;i<5;i++){
  auto& p=meshRadio.peers[i];p={};p.id=i+1;p.type=i?2:1;p.position=true;
  p.latitude=i%2?0.002:-0.002;p.longitude=-0.005+0.0025*i;
  p.publicKey[0]=i==4?2:i;snprintf(p.name,sizeof p.name,"Demo %d",i);
 }
 unsigned slot=min(count,63u);auto& m=meshRadio.history[slot];auto old=m;m={};
 strcpy(m.name,"Demo 0");strcpy(m.text,"Map test");m.destination=meshmesh::Broadcast;
 m.pathLen=3;m.path[0]=1;m.path[1]=2;m.path[2]=3;m.hops=3;m.timestamp=time(nullptr);
 meshRadio.historyCount=slot+1;
 key(0x81);key(13);key(0x85);
 must(uiStatus().indexOf("\"hops_located\":2")>=0&&uiStatus().indexOf("\"located\":3")>=0);
#if defined(MM_BOARD_T5)
 bool portrait=t5screen::portrait();
 shot(portrait?"portrait-message-path":"message-path");
 // This synthetic route spans 0.01° of longitude. The side controls leave less room in portrait.
 int z=maps.zoom;must(z==(portrait?15:16));
 if(portrait)uiTouch('t',959-433,212);else uiTouch('t',363,177);
 tick();shot(portrait?"portrait-message-path-pin":"message-path-pin");
 key('-');must(maps.zoom<z);
 if(portrait)uiTouch('t',959-36,170);else uiTouch('t',204,36);
 tick();must(maps.zoom==z);
 auto topTap=[&](int fromRight){if(portrait)uiTouch('t',959-42,540-fromRight);else uiTouch('t',960-fromRight,42);tick();};
 topTap(69);must(uiStatus().indexOf("\"page\":\"library\"")>=0);
 key(0x86);must(uiStatus().indexOf("\"hops_located\":2")>=0);
 topTap(213);must(uiStatus().indexOf("\"page\":\"internet\"")>=0);
 key(0x86);key(0x86);must(uiStatus().indexOf("\"hops_located\":2")>=0);
#elif defined(MM_BOARD_M9)
 m9RouteScenario(m);
#else
 shot("message-path");
#endif
 key(0x86);must(uiStatus().indexOf("\"page\":\"chat\"")>=0);
#if defined(MM_BOARD_T5)
 if(portrait)uiTouch('t',959-825,100);else uiTouch('t',100,410);tick(); // newest incoming bubble on the native T5
 must(uiStatus().indexOf("\"hops_located\":2")>=0);
#elif defined(MM_BOARD_TDECK)
 uiTouch('t',20,170);tick();must(uiStatus().indexOf("\"hops_located\":2")>=0);
#endif
 key(0x82);must(uiStatus().indexOf("\"map_path\"")<0);hardware.gps.location=gps;meshRadio.peerCount=peers;memcpy(meshRadio.peers,saved,sizeof saved);
 meshRadio.historyCount=count;m=old;
}
