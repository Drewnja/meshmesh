// M9: MeshCore One reactions (src/UiM9Reactions.inc) through the message sheet. Called from the M9 part of
// scenario_motion.inc; shots chat-reaction-sheet and chat-reactions.
#include <SHA256.h>
#include "../../src/UiM9Reactions.inc"
extern String previewReactions(unsigned);
static void reactionChecks(){
 auto fail=[](const char* what){printf("FAIL reactions %s: %s\n",what,uiStatus().c_str());exit(1);};
 auto arrive=[](uint64_t from,const char* name,const char* body,uint32_t stamp){
  auto& m=meshRadio.history[meshRadio.historyCount++];m={};
  m.source=from;m.destination=meshmesh::Broadcast;m.id=meshRadio.historyCount;m.session=stamp;
  m.timestamp=time(nullptr)+200+m.id;m.signal=true;m.rssi=-80;m.snr=20;
  strcpy(m.name,name);strcpy(m.text,body);notifications::incoming(m);tick();
 };
 key(0x82);meshRadio.historyCount=0;
 key(0x81);key(13);if(uiStatus().indexOf("\"page\":\"chat\"")<0)fail("chat");
 arrive(peerId(0),"North","Hello",1704067200);
 key(0xb5);key(13);
 if(uiStatus().indexOf("\"sheet\":2")<0)fail("sheet");
 key(0xb7);shot("chat-reaction-sheet"); // ❤️
 unsigned before=meshRadio.historyCount;key(13);
 if(meshRadio.historyCount!=before+1)fail("not sent");
 const char* wire=meshRadio.history[meshRadio.historyCount-1].text;
 if(strcmp(wire,"@[North]❤️\nb45pc4ek")){printf("FAIL reactions wire %s\n",wire);exit(1);}
 // Another node in the pre-1.4.1 order, then the same reaction relayed again: counted once.
 arrive(peerId(1),"South","❤️@[North]\nB45PC4EK",1704067300);
 arrive(peerId(1),"South","❤️@[North]\nb45pc4ek",1704067301);
 // A reaction to another author's message with the same text does not count.
 arrive(peerId(2),"West","@[West]👍\nb45pc4ek",1704067302);
 key(0x86);key(0x81);key(13);shot("chat-reactions");
 if(previewReactions(0)!="❤️ 2")fail("deduplication");
 // A received reaction can target our own message using its saved sender time.
 unsigned own=meshRadio.historyCount;
 meshRadio.sendMessage("Hello",meshmesh::Broadcast);
 auto& mine=meshRadio.history[own];mine.sentStamp=1704067200;strcpy(mine.name,"M9");
 arrive(peerId(2),"West","@[M9]👍\nb45pc4ek",1704067303);
 if(previewReactions(own)!="👍")fail("own target");
 // No self-reactions.
 meshRadio.sendMessage("mine",meshmesh::Broadcast);tick();
 before=meshRadio.historyCount;key(0xb5);key(13);key(13);
 if(meshRadio.historyCount!=before)fail("reacted to own message");
 key(0x86);key(0x82);
}
