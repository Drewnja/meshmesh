// Isolated fixture: run the T5 preview with MM_GAZETTE=1.
void previewEdition(time_t,bool,bool);
static void gazetteScenario(){
 config.autoLock=config.dimAfter=0;config.utcOffset=0;
 bool ru=config.lang==LangRu;
 time_t now=1797278400; // 14 December 2026, 20:00 UTC
 meshRadio.historyCount=meshRadio.peerCount=0;meshRadio.channelCount=1;
 creature.s.stage=pet::Empty;
 for(auto& c:tour::net.tours)c={};
 previewEdition(now-86400,false,false);
 key(0x82);tile("gazette");key(13);
 t5Expect("gazette tile","\"page\":\"gazette\"");
 shot("gazette-empty");
 previewEdition(now-86400,true,false);shot("gazette-empty-portrait");
 previewEdition(now,false,false);tick();
 auto post=[&](const char* name,const char* text,int ago){
  auto& m=meshRadio.history[meshRadio.historyCount++];m=ChatMessage{};
  m.timestamp=now-ago;m.id=meshRadio.historyCount;strlcpy(m.name,name,sizeof m.name);strlcpy(m.text,text,sizeof m.text);
 };
 post("Nova",ru?"В парке открыли каток. Сегодня до десяти вечера, прокат у входа.":"The park ice rink is open until ten tonight. Skate hire at the gate.",4500);
 post("Pax",ru?"#встреча 19.12 в 15:00 у маяка":"#event 19.12 at 15:00 by the lighthouse",2760);
 post("Luna",ru?"Маяк на холме снова в эфире":"Hilltop beacon back on the air",720);
 post("DM","Private",300);meshRadio.history[3].destination=meshRadio.nodeId;
 auto& c=tour::net.tours[0];c.state=tour::Over;c.playerCount=c.standCount=1;
 c.players[0].id=c.standId[0]=peerId(0);c.standHalf[0]=9;
 strcpy(c.players[0].name,"Orion");strcpy(c.name,ru?"Зимний кубок":"Winter Cup");
 creature.s.stage=pet::Adult;strcpy(creature.s.name,"Pico");creature.s.health=940;
 previewEdition(now,false,true);shot("gazette");
 t5Tap(158,385);t5Expect("second story","\"chat_offset\":2");key(0x86);
 t5Tap(521,235);t5Expect("calendar","\"chat_offset\":1");key(0x86);
 t5Tap(48,507);t5Tap(158,242);t5Expect("yesterday empty","\"page\":\"gazette\"");t5Tap(900,506);
 uiTouch('r',480,200);tick();t5Tap(521,235);t5Expect("swipe back","\"page\":\"gazette\"");
 uiTouch('l',480,200);tick();
 previewEdition(now,true,true);shot("gazette-portrait");
 t5Tap(959-255,150);t5Expect("portrait lead","\"page\":\"chat\"");key(0x86);
 previewEdition(now,false,false);tick();t5Tap(474,512);t5Tap(95,99);key(0x86);
 t5Tap(150,252);t5Expect("disabled channel","\"page\":\"gazette\"");
 auto& extra=meshRadio.channelList[1];extra.id=meshmesh::Broadcast-1;
 strcpy(extra.name,"#weekend");meshRadio.channelCount=2;
 post("Very long author name","📡 #Event 31.12 20:30 Radio club",120);meshRadio.history[4].destination=extra.id;
 post("Alexander_North_Repeater",ru?"🔥 Длинный заголовок с эмодзи 🏔️ и переносом строк в колонке газеты T5":"🔥 Long headline with emoji 🏔️ and wrapping across lines in the T5 gazette column",60);meshRadio.history[5].destination=extra.id;
 t5Tap(474,512);t5Tap(100,155);shot("gazette-channels");key(0x86);
 t5Tap(521,235);t5Expect("chosen feed","\"page\":\"chat\"");key(0x86);
 previewEdition(now+86400,false,false);tick();
 t5Tap(45,500);shot("gazette-archive");t5Tap(521,235);t5Expect("archived post","\"page\":\"chat\"");key(0x86);
 meshRadio.historyCount=0;tick();t5Tap(521,235);t5Expect("expired post","\"page\":\"gazette\"");
 if(uiStatus().indexOf("\"toast\":\"\"")>=0)t5Fail("missing expiry notification");
 printf("gazette checks passed\n");
}
