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
 shot("message-path");key(0x86);must(uiStatus().indexOf("\"page\":\"chat\"")>=0);
#if defined(MM_BOARD_T5)
 for(int y=1;y<540;y+=2){
  int a,b;
  if(t5screen::hit(40,y,a,b)==t5screen::Area::Ui&&b==170){uiTouch('t',40,y);tick();break;}
 }
 must(uiStatus().indexOf("\"hops_located\":2")>=0);
#elif defined(MM_BOARD_TDECK)
 uiTouch('t',20,170);tick();must(uiStatus().indexOf("\"hops_located\":2")>=0);
#endif
 key(0x82);must(uiStatus().indexOf("\"map_path\"")<0);hardware.gps.location=gps;meshRadio.peerCount=peers;memcpy(meshRadio.peers,saved,sizeof saved);
 meshRadio.historyCount=count;m=old;
}
