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
