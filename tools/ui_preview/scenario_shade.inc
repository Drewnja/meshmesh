// Message banner and notification shade of the M9 (src/UiM9Banner.inc, src/UiM9Shade.inc). M9_SHADE_CHECK=1; made-up
// messages through the real notification queue, no radio.
// uiStatus(): "banner" - a card is out, "notifications" - messages kept in the shade (not stacks), "shade..." - shade::status().
// The words of messages are only looked for in the reply a chat writes: the status of the shade has none.
#if defined(MM_BOARD_M9)
 if(getenv("M9_SHADE_CHECK")){
  auto has=[](const String& part){return uiStatus().indexOf(part)>=0;};
  auto must=[&](const String& part,const char* what){if(!has(part)){printf("FAIL shade: %s, no %s: %s\n",what,part.c_str(),uiStatus().c_str());exit(1);}};
  auto check=[](bool good,const char* what){if(!good){printf("FAIL shade: %s: %s\n",what,uiStatus().c_str());exit(1);}};
  auto pass=[](unsigned ms){for(unsigned i=0;i<ms;i+=20){fakeMillis+=20;uiTick();}};
  auto press=[&](int k){uiKey(k);pass(700);}; // key() jumps a second at once: a banner would lose a sixth of its time
  auto look=[&](const char* name){pass(700);panelCheck(name);save(outDir+"/"+name+".ppm");puts(name);}; // as shot(), without its second
  auto banner=[&](bool on,const char* what){must(String("\"banner\":")+(on?"true":"false"),what);};
  auto shade=[&](bool on,const char* what){must(String("\"shade\":")+(on?"true":"false"),what);};
  auto field=[&](const char* name,int v,const char* what){String part=String("\"")+name+"\":"+String(v);must(part+",",what);};
  auto kept=[&]{int at=uiStatus().indexOf("\"notifications\":");check(at>=0,"the number of notifications is in the status");return int(uiStatus().substring(at+16).toInt());};
  auto count=[&](int n,const char* what){if(kept()!=n){printf("FAIL shade: %s: %d notifications, expected %d\n",what,kept(),n);exit(1);}};
  auto in=[&](uint64_t chat,const char* what){must("\"page\":\"chat\"",what);must("\"recipient\":\""+(chat==meshmesh::Broadcast?String("ALL"):meshRadio.idText(chat))+"\"",what);};
  // The face of the banner's card (UiM9Banner.inc) at its place at rest.
  auto cardOut=[]{const uint16_t* px=hardware.canvas->getBuffer();unsigned n=0;for(int y=28;y<84;y++)for(int x=66;x<300;x++)n+=px[y*320+x]==0x2167;return n>6000;};
  const uint64_t all=meshmesh::Broadcast,first=peerId(0),second=peerId(3),third=peerId(5);
  key(0x82);pass(800);must("\"unread\":39","saved unread badge");count(39,"restored from history");banner(false,"silent restoration");
  previewMotion(2);
  auto slide=[&](int k){
   uiKey(k);pass(20);
   static uint16_t last[320*240],layer[320*240];
   memcpy(layer,hardware.canvas->getBuffer(),sizeof layer);
   int changes=0;
   for(int i=0;i<10;i++){
    memcpy(last,previewPanel,sizeof last);pass(20);
    changes+=memcmp(last,previewPanel,sizeof last)!=0;
    check(!memcmp(layer,hardware.canvas->getBuffer(),sizeof layer),"static canvas during slide");
   }
   check(changes>=9,"at least nine different panel frames in 200 ms");
   pass(550);panelCheck("settled slide");
  };
  slide('n');slide(0x83);shade(false,"bubble closes");
  uiKey(0x83);pass(80);uiKey(0x83);pass(60);uiKey(0x83);pass(650);shade(true,"reverse mid-slide");panelCheck("reversed slide");
  field("shade_stacks",1,"saved messages grouped");look("shade-restored");
  press(0xb7);press(0x82);press('n');count(0,"dismissal lasts across visits");press(0x82);
  meshRadio.historyCount=0;const uint32_t clock=uint32_t(time(nullptr))+60;
  auto receive=[&](uint64_t from,uint64_t to,const char* body){
   check(meshRadio.historyCount<64,"the scenario fits the history");
   auto& m=meshRadio.history[meshRadio.historyCount++];m={};
   m.source=from;m.destination=to;m.id=0x7000+meshRadio.historyCount;m.session=m.timestamp=clock+meshRadio.historyCount;
   m.signal=true;m.rssi=-87;m.snr=19;const Peer* p=meshRadio.findContact(from);strlcpy(m.name,p?p->name:"Preview",sizeof m.name);strlcpy(m.text,body,sizeof m.text);
   notifications::incoming(m);pass(700);
  };
  auto direct=[&](uint64_t from,const char* body){receive(from,meshRadio.nodeId,body);};
  auto open=[&]{key(0x82);must("\"page\":\"home\"","home");press('n');shade(true,"N opens the shade");};
  auto close=[&]{for(int i=0;i<4&&has("\"shade\":true");i++)press(0x86);shade(false,"BACK closes the shade");};
  // The selected message of the chat, by the reply its details write; the draft is erased.
  auto selected=[&](const char* body,const char* what){
   must("\"browsing\":true",what);press(13);must("\"sheet\":2",what);press('r');must(body,what);
   for(int i=0;i<200&&!has("\"composer_bytes\":0");i++)uiKey(8);must("\"composer_bytes\":0","the draft is erased");
  };
  // The saved notification rule of a chat: inbox::Rules of UiM9Mute.inc, 16-byte entries from offset 8.
  auto rule=[&](uint64_t chat,uint32_t& until){
   for(size_t at=8;at+16<=alertStore.size();at+=16){uint64_t id;memcpy(&id,alertStore.data()+at,8);if(id==chat){memcpy(&until,alertStore.data()+at+8,4);return int(uint8_t(alertStore[at+12]));}}
   until=0;return 0;
  };
  config.dimAfter=config.autoLock=0;config.notifyPopup=config.notifyWake=notifications::All;config.notifyWords[0]=0;
  for(unsigned i=0;i<meshRadio.channelCount;i++)meshRadio.channelList[i].policy=channels::Channel().policy;
  previewMotion(2);key(0x82);pass(8000);banner(false,"nothing yet");shade(false,"closed at first");count(0,"empty at first");
  press('n');shade(true,"N on Home");look("shade-empty");
  internet.enabled=true;internet.state=Internet::Online;internet.ssid="Home-WiFi";
  look("shade-lan");press('s');shade(true,"S no longer opens settings");press(0xa3);
  check(internet.enabled&&internet.online(),"hold does not toggle the connection");must("\"page\":\"network\"","hold OK shows the LAN credentials");
  must("\"selected\":1","the connected network card");look("shade-network");press(0x82);
  internet.enabled=false;internet.state=Internet::Off;internet.ssid="";press('n');
  press(13);shade(true,"short Wi-Fi press stays in the shade");check(internet.enabled,"Wi-Fi on");
  press(13);shade(true,"short Wi-Fi press does not open a list");check(!internet.enabled,"Wi-Fi off");
  const bool radioBefore=bleActive(),soundBefore=config.sound;
  press(0xb7);press(13);check(bleActive()!=radioBefore,"BLE tile");press(13);
  press(0xb7);press(13);check(config.sound!=soundBefore,"sound tile");press(13);
  int light=config.brightness;press(0xb6);press(0xb4);
  check(config.brightness<light,"brightness down");look("shade-brightness");press(0xb7);
  check(config.brightness==light&&bleActive()==radioBefore&&config.sound==soundBefore,"quick settings restored");
  close();

  // The banner: at the top, no toast below it, gone by itself; its notification stays.
  direct(first,"Встречаемся у моста через 10 минут");banner(true,"a message shows the banner");check(cardOut(),"the card is under the status bar");look("banner-direct");
  static uint16_t with[320*240];memcpy(with,hardware.canvas->getBuffer(),sizeof with);
  pass(9000);banner(false,"the banner leaves by itself");check(!cardOut(),"the card is gone");panelCheck("banner gone");
  {const uint16_t* px=hardware.canvas->getBuffer();for(int y=140;y<240;y++)if(memcmp(px+y*320,with+y*320,640)){printf("FAIL shade: row %d changes with the banner: it is only at the top\n",y);exit(1);}}
  count(1,"kept after the banner");must("\"unread\":1","still unread");
  // MSG opens the message the banner shows; without a banner it is the chat list as before.
  receive(third,all,"Кто сегодня на Кабане?");look("banner-channel");direct(second,"Длинное сообщение: три строки, эмодзи 🔥 и многоточие, но не весь экран целиком");
  banner(true,"the next message takes the place");look("banner-replaced");count(3,"three kept");
  press(0x81);in(second,"MSG opens the last message");banner(false,"the banner leaves with MSG");count(2,"its chat leaves the shade, the others stay");panelCheck("banner opened");
  // In its open chat a message is read on arrival.
  {int n=kept();direct(second,"Уже читаю");banner(false,"no banner over its own chat");count(n,"nor a notification");}
  {bool ru=has("\"keyboard_language\":\"RU\"");press('a');press(0x83);shade(true,"bubble while composing");
   press(0x83);shade(false,"bubble closes shade");in(second,"same chat");check(!has("\"composer_bytes\":0"),"draft preserved");
   press(8);uiKey(' ');uiKey(' ');pass(400);check(has("\"keyboard_language\":\"RU\"")!=ru,"double space switches language");must("\"composer_bytes\":0","no extra spaces");}
  key(0x82);pass(8000);press(0x81);must("\"page\":\"threads\"","MSG without a banner");press(0x83);shade(true,"@ outside of typing");close();must("\"page\":\"threads\"","the page under the shade stays");
  key(0x82);receive(third,all,"@[M9] ответь, пожалуйста");banner(true,"mention");look("banner-mention");pass(9500);banner(false,"the mention leaves");

  // Empties the shade the way a person does.
  auto clear=[&]{open();for(int i=0;i<64&&kept();i++)press(0xb7);count(0,"RIGHT removes everything");shade(true,"an empty shade stays open");close();};
  clear();
  // Stacks: three messages of one sender, one of another, the stack on top.
  direct(third,"Одиночное");const char* bodies[]={"Первое в стопке","Второе в стопке","Третье в стопке"};for(auto body:bodies)direct(first,body);pass(8000);
  unsigned history=meshRadio.historyCount;count(4,"four kept");open();field("shade_stacks",2,"one stack for a sender");field("shade_focus",0,"the newest stack has the focus");look("shade-stacks");
  static uint16_t folded[320*240];memcpy(folded,hardware.canvas->getBuffer(),sizeof folded);
  press(13);shade(true,"OK on a stack does not leave");count(4,"nor removes");check(memcmp(folded,hardware.canvas->getBuffer(),sizeof folded),"the stack opens");must("\"shade_expanded\":true","expanded");look("shade-expanded");
  press(0x86);shade(true,"BACK folds the stack first");must("\"shade_expanded\":false","folded");press(13);
  press(0xb6);press(0xb6);field("shade_focus",2,"the third of the stack");look("shade-expanded-oldest");press(13);shade(false,"a message opens its chat");in(first,"the sender's chat");look("shade-opened-message");
  must("\"chat_offset\":2","the oldest of three is selected");selected("Первое в стопке","this very message");check(meshRadio.historyCount==history,"nothing is sent or lost");count(1,"an opened chat leaves the shade");
  clear();
  // An author is stacked within one chat: not with others of a channel, nor with own direct messages. A packet heard twice is one.
  receive(first,all,"Канал, автор один");receive(first,all,"Канал, он же");receive(third,all,"Канал, автор другой");direct(first,"Лично");notifications::incoming(meshRadio.history[meshRadio.historyCount-1]);pass(8000);
  count(4,"a repeated message is not another one");open();field("shade_stacks",3,"author and chat");look("shade-authors");close();clear();
  // One message of an open stack, then a closed stack; the chats keep them.
  for(auto body:bodies)direct(first,body);direct(third,"Останется");direct(second,"Новее всех");pass(8000);history=meshRadio.historyCount;count(5,"five kept");
  open();uiKey(0xb7);pass(120);save(outDir+"/shade-delete-moving.ppm");pass(900);panelCheck("delete");count(4,"RIGHT removes the single one");look("shade-deleted");
  press(0xb6);press(13);press(0xb6);press(0xb7);pass(500);count(3,"only one of the open stack");look("shade-deleted-inside");close();
  open();press(0xb6);press(0xb7);pass(500);count(1,"a closed stack goes whole");look("shade-deleted-stack");close();
  check(meshRadio.historyCount==history,"the chats keep the messages");{bool found=false;for(unsigned i=0;i<history;i++)found|=!strcmp(meshRadio.history[i].text,"Новее всех");check(found,"the removed one is in the chat");}
  clear();

  // Mute from the notification: 8 hours for a person, forever for a channel. BACK leaves the menu without a rule.
  uint32_t until=0;direct(second,"Замолчу на 8 часов");pass(8000);open();press(0xb4);field("shade_mute",1,"LEFT offers 8 hours");look("shade-mute");
  press(0x86);shade(true,"BACK leaves only the menu");field("shade_mute",0,"no menu");check(rule(second,until)==0&&!until,"no rule without OK");
  press(0xb4);press(13);pass(500);check(rule(second,until)==0&&labs(long(until)-long(time(nullptr))-8*3600)<30,"8 hours, the former mode is kept");look("shade-muted-8h");close();clear();
  receive(third,all,"Канал замолчит совсем");pass(8000);open();press(0xb4);press(0xb7);field("shade_mute",2,"then forever");look("shade-mute-forever");count(1,"RIGHT in the menu removes nothing");press(13);pass(500);
  check(rule(all,until)==3&&!until,"forever");close();clear();
  direct(second,"Тихо");banner(false,"a muted person");count(0,"nor in the shade");receive(third,all,"Тихо в канале");banner(false,"a muted channel");count(0,"nor in the shade");
  direct(third,"А этот чат не тронут");banner(true,"the other chat still tells");pass(8000);
  config.notifyPopup=notifications::Off;{int n=kept();direct(third,"Без баннера");banner(false,"pop-ups are off");count(n+1,"the shade still keeps it");}config.notifyPopup=notifications::All;clear();

  // The lock screen: nothing of the message, no way into the shade; a banner and the shade do not outlive locking.
  direct(first,"Секрет до блокировки");banner(true,"out before locking");press(0x88);must("\"locked\":true","locked");banner(false,"locking takes the banner away");check(!cardOut(),"no card on the lock screen");
  {int n=kept();direct(first,"Секрет на блокировке");must("\"locked\":true","still locked");banner(false,"no banner while locked");check(!cardOut(),"no card while locked");count(n+1,"kept for later");look("shade-locked");
   for(int k:{int('n'),0x83,0x81}){press(k);must("\"locked\":true","only the unlock keys work");shade(false,"no shade while locked");}
   check(!cardOut(),"still no card");press(0xa3);must("\"locked\":false","unlocked");count(n+1,"still kept");}
  open();look("shade-after-lock");press(0x88);must("\"locked\":true","locks over the shade");check(!cardOut(),"no card over the lock screen");look("shade-lock-over");press(0xa3);must("\"locked\":false","unlocked again");close();clear();

  // Many: a message while the shade is open, the list end to end, reduced and no motion.
  open();direct(first,"Пришло в открытую шторку");shade(true,"stays open");banner(false,"no banner over the shade");count(1,"joins the list");must("\"unread\":","the status is whole");close();
  // Not in the history: the shade has copies of its own, the newest 64.
  for(int i=0;i<72;i++){ChatMessage m;const Peer* p=meshRadio.findContact(i%3==1?third:first);m.source=p->id;m.destination=meshRadio.nodeId;m.id=0x9000+i;m.session=m.timestamp=clock+100+i;strlcpy(m.name,p->name,sizeof m.name);snprintf(m.text,sizeof m.text,"Поток %d",i);notifications::incoming(m);pass(100);}
  count(64,"the newest 64");pass(8000);open();field("shade_stacks",2,"two stacks of the flood");press(0xb6);press(13);look("shade-many");for(int i=0;i<66;i++)uiKey(0xb6),pass(60);look("shade-many-end");for(int i=0;i<66;i++)uiKey(0xb5),pass(60);field("shade_focus",-1,"UP from the list reaches the switches");look("shade-many-top");close();clear();
  for(uint8_t mode:{uint8_t(1),uint8_t(0)}){
   previewMotion(mode);direct(first,"Без лишнего движения");banner(true,"without motion");panelCheck("banner without motion");pass(9000);banner(false,"leaves without motion");panelCheck("banner gone without motion");
   open();panelCheck("shade without motion");press(0xb7);count(0,"removes without motion");panelCheck("delete without motion");close();panelCheck("closed without motion");
  }
  previewMotion(2);key(0x82);
  // A full list evicts the oldest selected card, never retarget an open mute action.
  meshRadio.historyCount=0;for(int i=0;i<64;++i)direct(first,"Overflow");
  open();press(13);for(int i=1;i<64;i++){uiKey(0xb6);pass(60);}
  press(0xb4);field("shade_mute",1,"mute is open");
  meshRadio.historyCount=0;direct(first,"Replacement");field("shade_mute",0,"eviction cancels mute");
  key(0x82);previewSaver(1);pass(500);
  unsigned start=previewFrameCount();
  for(int i=0;i<100;i++){if(i%3==0)uiKey(i%2?0xb7:0xb4);fakeMillis+=10;uiTick();}
  unsigned frames=previewFrameCount()-start;
  check(frames>=8&&frames<=10,"10 fps under constant input");pass(500);panelCheck("saver settled");
  previewSaver(0);pass(300);start=previewFrameCount();uiKey(0x90);pass(500);
  check(previewFrameCount()-start>5,"page animation restored");key(0x82);puts("shade UI checks passed");return 0;
 }
#endif
