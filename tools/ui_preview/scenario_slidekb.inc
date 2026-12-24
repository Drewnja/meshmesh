// Heltec V4 with the plug-in keyboard (CardKB / SlideKB, Board.h MM_CARDKB; statements of scenario()): the codes of
// the keyboard, the switch to the joystick's interface and back as it is plugged in and pulled out (in the middle of a
// message and of a game too), writing from Messages and Nodes, Esc keeping the draft, Tab opening the menu.
{
 auto has=[](const char* part){return uiStatus().indexOf(part)>=0;};
 auto must=[&](bool ok,const char* why){if(!ok){printf("FAIL slidekb %s: %s\n",why,uiStatus().c_str());exit(1);}};
 auto plug=[&](bool in){hardware.keyboardOk=in;tick();must(has(in?"\"keyboard_mode\":true":"\"keyboard_mode\":false"),in?"plugged in":"pulled out");};
 // Codes: Esc is Back, Fn keys never act as the virtual keys 0x82/0x86/0xA3, a floating bus (0xFF) and 0 are no key.
 must(cardkb::translate(0x1b)==0x86&&cardkb::translate(0x82)==cardkb::Fn+0x82&&cardkb::translate(0x86)==cardkb::Fn+0x86&&
  cardkb::translate(0xa3)==cardkb::Fn+0xa3&&!cardkb::translate(0)&&!cardkb::translate(0xff)&&cardkb::translate('a')=='a'&&
  cardkb::translate(0xb5)==0xb5&&cardkb::translate(9)==cardkb::Tab&&cardkb::translate(0x7f)==8&&cardkb::translate(8)==8&&
  cardkb::translate(13)==13&&cardkb::fn(cardkb::translate(0x90))&&!cardkb::fn('a'),"key codes");
 config.dimAfter=0;config.doubleBack=true; // the click wait of the button must not hold back Enter
 for(int i=0;i<20&&!has("\"page\":\"home\"");i++)key(0x86);
 plug(true);shot("heltec-kb-plugged");
 key(0xb7);must(!has("\"page\":\"home\""),"right: the next screen");key(0xb4);must(has("\"page\":\"home\""),"left: back home");
 key(cardkb::Tab);must(has("\"menu\":true"),"Tab: the menu");shot("heltec-kb-menu");key(0xb6);must(has("\"menu_index\":1"),"down: the next item");
 key(0x86);must(!has("\"menu\":true"),"Esc closes the menu");
 key('h');must(has("\"field\":\"chat\"")&&has("\"line\":\"h\""),"a letter at home starts chat search");
 key(0x86);key(13);must(has("\"page\":\"messages\"")&&has("\"thread_count\":"),"Enter at home opens the inbox");
 shot("heltec-kb-inbox");
 // Messages: a letter starts a message to the chat shown, the letter first.
 auto go=[&](const char* page){char want[40];snprintf(want,sizeof want,"\"page\":\"%s\"",page);if(!has(want)){key(0x86);key(0x86);}for(int i=0;i<24&&!has(want);i++)key(has("\"page\":\"folder\"")?13:0xb7);must(has(want),page);};
 go("messages");unsigned before=meshRadio.historyCount;
 key('H');must(has("\"compose\":true")&&has("\"draft\":\"H\""),"a letter opens the editor");
 for(const char* c="ello from SlideKB! A longer line wraps over three rows of the screen";*c;c++)key(*c);shot("heltec-kb-compose");
 int bytes=uiStatus().substring(uiStatus().indexOf("\"draft_bytes\":")+14).toInt();key(8);
 must(uiStatus().substring(uiStatus().indexOf("\"draft_bytes\":")+14).toInt()==bytes-1,"Del erases a character");
 key(0x86);must(!has("\"compose\":true"),"Esc leaves the editor");
 key('!');must(has("\"compose\":true")&&has("scree!\""),"the same chat gets its draft back");
 key(13);must(has("\"compose\":true")&&has("\"draft\":\"\"")&&meshRadio.historyCount==before+1&&!strcmp(meshRadio.history[meshRadio.historyCount-1].text,"Hello from SlideKB! A longer line wraps over three rows of the scree!"),"Enter sends, the chat stays");
 shot("heltec-kb-sent");key(0x86);must(!has("\"compose\":true"),"Esc leaves the chat");
 // Home, "Write to channel...": Public.
 for(int i=0;i<20&&!has("\"page\":\"home\"");i++)key(0x86);
 key(cardkb::Tab);key(13);must(has("\"compose\":true")&&has("\"compose_to\":\"ALL\""),"write to channel: Public");shot("heltec-kb-pick-empty");key(0x82);
 // The chat: Enter on Messages opens the chat of the message shown, picked; Up/Down go through the messages, the view
 // glides (frames in between: heltec-kb-glide-N), new ones slide in or, with a message picked, are counted.
 {auto num=[&](const char* k){String u=uiStatus();int i=u.indexOf(String("\"")+k+"\":");return i<0?-99:int(u.substring(i+strlen(k)+3).toInt());};
  // Keys pressed one by one, a frame every 20 ms for 0.3 s after each (NAME-NNN.ppm, for the animation of the guide).
  auto film=[&](const char* name,std::initializer_list<int> keys){int n=0;for(int k:keys){if(k)uiKey(k);for(int t=0;t<15;t++){fakeMillis+=20;uiTick();char f[64];snprintf(f,sizeof f,"%s-%03d",name,n++);save(outDir+"/"+f+".ppm");}}printf("%s-*\n",name);};
  uint64_t tag=0;for(unsigned i=0;i<meshRadio.channelCount;i++)if(strstr(meshRadio.channelList[i].name,"kazan"))tag=meshRadio.channelList[i].id;must(tag,"#kazan");
  unsigned id=900;auto say=[&](uint64_t src,const char* name,const char* text,bool out){ChatMessage m;m.source=out?meshRadio.nodeId:src;m.destination=tag;strcpy(m.name,out?config.name:name);strcpy(m.text,text);m.outgoing=out;m.status=out?ChatMessage::Sent:ChatMessage::Received;m.timestamp=time(nullptr);m.id=++id;if(!out){m.route=ChatMessage::RouteFlood;m.hops=2;m.pathLen=2;m.path[0]=0x42;m.path[1]=0xA7;m.signal=true;m.rssi=-104;m.snr=-15;}meshRadio.history[meshRadio.historyCount++]=m;};
  say(peerId(5),"Marat","Me! The ice holds \xe2\x9d\x84\xef\xb8\x8f",false);say(peerId(5),"Marat","Bring tea \xe2\x98\x95",false);
  say(0,"","Count me in \xf0\x9f\x91\x8d",true);say(peerId(3),"Igor T-Deck","Great, 10:00 at the pier",false);
  go("messages");for(int i=0;i<64;i++)key(0xb5);
  must(num("thread_unread")>0,"new messages show a thread unread badge");
  key(13);int n=num("chat_count");must(has("\"compose\":true")&&n>=4&&num("chat_focus")==-1,"Enter opens the newest messages in the selected chat");
  must(num("thread_unread")==0,"opening the chat clears its badge");shot("heltec-kb-chat");
  film("heltec-kb-scroll",{0,0xb5,0xb5,0xb5,0xb5,0xb5,0xb6,0xb6,0xb6,0xb6,0xb6,0});must(num("chat_focus")==-1&&num("chat_scroll")==0,"filmed: back at the newest");
  key(0xb5);must(num("chat_focus")==0,"up: the newest picked");shot("heltec-kb-chat-focus");
  for(int i=0;i<n+2;i++)key(0xb5);must(num("chat_focus")==n-1&&num("chat_scroll")>0,"up to the oldest, the view scrolled");shot("heltec-kb-chat-top");
  for(int i=0;i<3*n&&num("chat_focus")>2;i++)key(0xb6);must(num("chat_focus")==2,"down");
  key(13);must(has("\"message_details\":true")&&has("\"draft\":\"\""),"Enter opens message details");
  key(0xb6);must(num("details_offset")==1,"details scroll");
  shot("heltec-kb-message-details");key(0x86);
  must(!has("\"message_details\":true")&&num("chat_focus")==2,"Esc returns to the selected message");
  key(13);key(cardkb::Tab);
  must(has("\"draft\":\"@[Marat] \"")&&num("chat_focus")==-1,"Tab in details mentions the sender");
  for(const char* c="see you!";*c;c++)key(*c);film("heltec-kb-glide",{0,13,0});
  must(num("chat_count")==n+1&&num("chat_scroll")==0&&has("\"draft\":\"\""),"sent: in the chat at once");
  key(0xb5);key(0xb5);say(peerId(3),"Igor T-Deck","Who has a drill?",false);notifications::incoming(meshRadio.history[meshRadio.historyCount-1]);tick();
  must(num("chat_focus")==2&&num("chat_unseen")==1&&!has("\"popup\":true"),"a new message under the picked one: counted, no popup over the chat");shot("heltec-kb-chat-unseen");
  key(0x86);must(num("chat_focus")==-1&&num("chat_unseen")==0&&has("\"compose\":true"),"Esc: to the newest");
  // A contact's chat: a tall message scrolls in steps; Enter on ours puts its text back to send again.
  key(cardkb::Tab);for(const char* c="heltec";*c;c++)key(*c);key(13);must(!has("\"compose_to\":\"ALL\"")&&num("chat_count")==4&&num("chat_focus")==-1,"Tab: the contact's chat");shot("heltec-kb-chat-contact");
  key(0xb5);key(0xb5);must(num("chat_focus")==1,"up to the long one");int was=num("chat_scroll");
  key(0xb5);must(num("chat_focus")==1&&num("chat_scroll")>was,"a tall message scrolls first");shot("heltec-kb-chat-tall");
  for(int i=0;i<6&&num("chat_focus")==1;i++)key(0xb5);must(num("chat_focus")==2,"then the older one");
  key(0xb6);was=num("chat_scroll");must(num("chat_focus")==1,"down: the tall one");key(0xb6);must(num("chat_focus")==1&&num("chat_scroll")<was,"down through the tall one");
  key(13);must(has("\"message_details\":true"),"Enter on a sent message opens its details");key(cardkb::Tab);
  must(has("\"draft\":\"Проверка длинного")&&num("chat_focus")==-1,"Tab in details copies the sent text");
  key(0x82);}
 // Reactions (MeshCore One), quotes, the chat's notifications, read marks over a restart, finding messages (UiKbChat.inc).
 {auto num=[&](const char* k){String u=uiStatus();int i=u.indexOf(String("\"")+k+"\":");return i<0?-99:int(u.substring(i+strlen(k)+3).toInt());};
  auto home=[&]{for(int i=0;i<20&&(!has("\"page\":\"home\"")||has("\"compose\":true"));i++)key(0x86);must(has("\"page\":\"home\"")&&!has("\"compose\":true"),"back home");};
  auto type=[&](const char* s){for(;*s;s++)key(*s);};
  uint64_t tag=0;for(unsigned i=0;i<meshRadio.channelCount;i++)if(strstr(meshRadio.channelList[i].name,"kazan"))tag=meshRadio.channelList[i].id;
  unsigned id=1900;auto hear=[&](uint64_t src,const char* name,const char* text,uint32_t stamp,bool tell=false){ChatMessage m;m.source=src;m.destination=tag;m.session=stamp;m.id=++id;m.timestamp=time(nullptr);
   strcpy(m.name,name);strcpy(m.text,text);m.route=ChatMessage::RouteFlood;m.hops=1;const unsigned room=sizeof meshRadio.history/sizeof meshRadio.history[0];if(meshRadio.historyCount==room)memmove(&meshRadio.history[0],&meshRadio.history[1],(--meshRadio.historyCount)*sizeof(ChatMessage));meshRadio.history[meshRadio.historyCount++]=m;if(tell){notifications::incoming(m);tick();}};
  auto last=[&]()->ChatMessage&{return meshRadio.history[meshRadio.historyCount-1];};
  auto openTag=[&]{home();key('k');type("azan");key(13);must(has("\"compose\":true")&&!has("\"compose_to\":\"ALL\""),"#kazan opened");};
  hear(peerId(5),"AlphaNode","Hello",1704067200); // the example of MeshCore One: b45pc4ek
  openTag();int n=num("chat_count");
  hear(peerId(3),"Igor","@[AlphaNode]\xf0\x9f\x91\x8d\nb45pc4ek",1704067300);hear(peerId(1),"Marat","@[AlphaNode]\xf0\x9f\x91\x8d\nb45pc4ek",1704067301);
  hear(peerId(1),"Marat","@[AlphaNode]\xf0\x9f\x91\x8d\nb45pc4ek",1704067302);hear(peerId(1),"Marat","@[AlphaNode]\xf0\x9f\x94\xa5\nb45pc4ek",1704067303);tick();
  must(num("chat_count")==n,"reactions are no messages of the chat");shot("heltec-kb-reactions");
  hear(peerId(1),"Marat","@[Nobody]\xf0\x9f\x94\xa5\nb45pc4ek",1704067304);tick();must(num("chat_count")==n+1,"one to an unknown message stays as a line");shot("heltec-kb-reaction-unknown");
  meshRadio.historyCount--;tick();
  key(0xb5);must(num("chat_focus")==0,"the newest picked");key(13);must(num("reaction")==-1,"no reaction chosen yet");shot("heltec-kb-details-reactions");
  unsigned was=meshRadio.historyCount;key(13);must(!has("\"message_details\":true")&&meshRadio.historyCount==was,"Enter alone sends nothing");
  key(13);key(0xb7);key(0xb7);must(num("reaction")==1,"right: the second one");shot("heltec-kb-react");key(0x86);must(num("reaction")==-1&&has("\"message_details\":true"),"Esc: none");
  key(0xb4);must(num("reaction")==5,"left: the last one");key(0xb7);must(num("reaction")==0,"a ring");key(13);
  must(!strcmp(last().text,"@[AlphaNode]\xf0\x9f\x91\x8d\nb45pc4ek")&&last().destination==tag&&num("chat_count")==n,"the reaction on air as MeshCore One writes it");shot("heltec-kb-reacted");
  // A quote before the draft.
  key(0x86);type("ok");key(0xb5);key(13);key('r');must(has("\"draft\":\"@[AlphaNode] \xc2\xabHello\xc2\xbb ok\"")&&!has("\"message_details\":true"),"R quotes");shot("heltec-kb-quote");key(0x82);
  // Our own message: no reaction from here, one of others is told, not a new message.
  openTag();type("mine");key(13);strcpy(last().name,"V4");String wire;
  {char h[9]={};SHA256 s;s.update((const uint8_t*)"mine",4);uint32_t at=last().sentStamp;s.update((const uint8_t*)&at,4);uint8_t d[5];s.finalize(d,5);uint64_t bits=0;for(int i=0;i<5;i++)bits=bits<<8|d[i];for(int i=0;i<8;i++)h[i]="0123456789abcdefghjkmnpqrstvwxyz"[(bits>>(35-5*i))&31];wire=String("@[V4]\xe2\x9d\xa4\xef\xb8\x8f\n")+h;}
  key(0xb5);key(13);key(0xb7);must(num("reaction")==-1,"none for our own");key(0x86);key(0x86);key(0x86);
  home();int unread=num("unread");
  hear(peerId(3),"Igor",wire.c_str(),1704067400,true);must(has("Igor \xe2\x9d\xa4")&&!has("\"popup\":true")&&num("unread")==unread,"a reaction to ours: told, no popup, not unread");shot("heltec-kb-reaction-ours");
  // Read marks outlive a restart: seen is lost, the mark is not.
  openTag();key(0x86);for(unsigned i=0;i<meshRadio.historyCount;i++)meshRadio.history[i].seen=false;uiBegin();home();
  go("messages");for(int i=0;i<64;i++)key(0xb5);must(num("thread_unread")==0,"read marks outlive a restart");
  fakeMillis+=2000;hear(peerId(5),"AlphaNode","Rendezvous at the lighthouse",time(nullptr));last().timestamp+=5;tick();must(num("thread_unread")==1,"a newer one is unread");
  // The notifications of a chat.
  auto rule=[&](int choice){openTag();key(13);must(has("\"alerts_open\":true"),"Enter on an empty field: notifications");for(int i=0;i<8&&num("alerts_choice")!=choice;i++)key(0xb6);must(num("alerts_choice")==choice,"choice");
   shot(("heltec-kb-alerts-"+String(choice)).c_str());key(13);must(!has("\"alerts_open\":true")&&num("alerts")==(choice>3?3:choice),"rule kept");home();};
  auto rings=[&](const char* text){hear(peerId(5),"AlphaNode",text,1704068000+id,true);bool on=has("\"popup\":true");if(on)key(0x86);home();return on;};
  String mention=String("@[")+config.name+"] hi";uint8_t popups=config.notifyPopup;config.notifyPopup=notifications::All;
  must(rings("a"),"default: a popup");rule(3);must(!rings("b")&&!rings(mention.c_str()),"muted: none");go("messages");for(int i=0;i<64;i++)key(0xb5);shot("heltec-kb-inbox-muted");must(num("thread_unread")>=2,"still counted in the list");
  rule(2);must(!rings("c")&&rings(mention.c_str()),"mentions only");
  config.notifyPopup=notifications::Off;rule(1);must(rings("d"),"all: over the device's setting");
  config.notifyPopup=notifications::All;rule(4);must(!rings("e"),"a pause of 2 hours");rule(0);must(rings("f"),"back to the settings");config.notifyPopup=popups;
  // A message by its text: Latin finds it, Enter opens its chat with it picked.
  home();type("lightho");must(num("matches")==1&&num("match_message")>=0,"a word of a message");shot("heltec-kb-find-message");
  key(13);must(has("\"compose\":true")&&num("chat_focus")>0,"its chat, the message picked");shot("heltec-kb-found-message");
  home();}
 // The editor's extras: the cursor, ":name:" emoji, "@" mentions with Tab, Tab finding the recipient by name.
 {auto field=[&](const char* k,const char* want){String u=uiStatus();int i=u.indexOf(String("\"")+k+"\":\"");if(i<0)return String();i+=strlen(k)+4;return u.substring(i,u.indexOf('"',i));};
  auto menuTo=[&](const String& item){key(cardkb::Tab);for(int i=0;i<16&&field("menu_item","")!=item;i++)key(0xb6);must(field("menu_item","")==item,item.c_str());key(13);};
  auto type=[&](const char* s){for(;*s;s++)key(*s);};
  for(int i=0;i<20&&!has("\"page\":\"home\"");i++)key(0x86);
  menuTo(tr("Write to channel...","Написать в канал..."));must(has("\"compose_to\":\"ALL\""),"editor for the extras");
  type("hello world");for(int i=0;i<5;i++)key(0xb4);key('X');must(has("\"draft\":\"hello Xworld\""),"left moves the cursor, a key goes in there");
  key(8);must(has("\"draft\":\"hello world\""),"Del erases before the cursor");shot("heltec-kb-cursor");
  for(int i=0;i<9;i++)key(0xb7);type(" :fire:");must(has("hello world \xf0\x9f\x94\xa5\""),":fire: turns into the emoji");
  type(" :nosuch:");must(has(":nosuch:\""),"an unknown name stays");
  for(int i=0;i<9;i++)key(8);type(" @hel");key(cardkb::Tab);must(has("@[Heltec V4] \""),"@hel + Tab: the mention");shot("heltec-kb-mention");
  key(cardkb::Tab);must(has("@[")&&has("] \""),"Tab again: the next mention");
  // Tab without "@": find the recipient; Latin finds a Cyrillic name; the text stays.
  key(' ');String text=field("draft","");key(cardkb::Tab);must(has("\"field\":\"chat\""),"Tab: find a chat");
  type("druz");must(has("\"matches\":1"),"dru finds Друзья");shot("heltec-kb-find");
  String want=field("match","");key(13);must(!has("\"field\"")&&field("compose_to","")==want&&field("draft","")==text,"Enter: that chat, the text kept");
  key(cardkb::Tab);type("zzzz");must(has("\"matches\":0"),"no match");key(0x86);must(!has("\"field\"")&&has("\"compose\":true"),"Esc: back to the editor");
  key(0x82);
  // Nodes: find a node by name and show it.
  go("nodes");String shown=field("node","");menuTo(tr("Find node...","Найти узел..."));must(has("\"field\":\"node\""),"find node");type("rpt");shot("heltec-kb-find-node");
  String found=field("match","");key(13);must(has("\"page\":\"nodes\"")&&!has("\"field\"")&&field("node","")==found&&found!=shown,"Enter shows the node");
  for(int i=0;i<MAX_CONTACTS&&field("node","")!=shown;i++)key(0xb6); // back to the node the games scenario expects
  // Favourites: any node from the menu of Nodes, first in the list; a contact also in the chats, before it has messages.
  {auto peer=[](uint64_t id)->Peer*{for(unsigned i=0;i<meshRadio.peerCount;i++)if(meshRadio.peers[i].id==id)return &meshRadio.peers[i];return nullptr;};Peer* node=nullptr;for(int i=0;i<MAX_CONTACTS;i++){key(0xb6);node=peer(strtoull(field("node","").c_str(),nullptr,16));if(node&&node->type==2)break;}
   must(node&&node->type==2,"a repeater");uint64_t repeater=node->id;menuTo(tr("Add to favorites","В избранное"));must(node->favorite&&field("node","")==meshRadio.idText(repeater),"a favourite repeater, still shown");
   for(int i=0;i<120;i++)tick();shot("heltec-kb-favorite");
   Peer* mate=&meshRadio.peers[meshRadio.peerCount++];*mate=Peer();mate->id=0x7700112233445566ULL;strcpy(mate->name,"Nadia Tracker");mate->type=1; // no messages with this one
   {String id=meshRadio.idText(mate->id);auto listed=[&]{for(int i=0;i<80;i++)key(0xb5);for(int i=0;i<80;i++){if(field("chat","")==id)return true;key(0xb6);}return false;};
    go("messages");must(!listed(),"a contact without messages is not in the chats");mate->favorite=true;must(listed(),"a favourite one is");for(int i=0;i<20;i++)tick();shot("heltec-kb-favorite-chat");
    menuTo(tr("Unfavorite","Убрать из избр."));must(!mate->favorite&&!listed(),"removed from the chats");}
   *mate=Peer();meshRadio.peerCount--;
   go("nodes");for(int i=0;i<MAX_CONTACTS&&field("node","")!=meshRadio.idText(repeater);i++)key(0xb6);
   menuTo(tr("Unfavorite","Убрать из избр."));must(!peer(repeater)->favorite,"removed on Nodes");
   for(int i=0;i<MAX_CONTACTS&&field("node","")!=shown;i++)key(0xb6);}
  // Home: join a hashtag channel; Settings: the node name.
  for(int i=0;i<20&&!has("\"page\":\"home\"");i++)key(0x86);
  unsigned channelsBefore=meshRadio.channelCount;menuTo(tr("Join #channel...","Вступить в #канал..."));must(has("\"line\":\"#\""),"join starts with #");
  type("slidekb-test");shot("heltec-kb-join");key(13);must(meshRadio.channelCount==channelsBefore+1||meshRadio.channelCount==channels::Max,"joined");
  for(int i=0;i<20&&!has("\"page\":\"home\"");i++)key(0x86);key(0xb4);
  menuTo(tr("Node name...","Имя узла..."));must(has("\"field\":\"name\""),"name field");
  for(int i=0;i<30;i++)key(8);type("SlideKB node");shot("heltec-kb-name");key(13);must(previewCommands.indexOf("set {\"name\":\"SlideKB node\"}")>=0,"the name goes to set");}
 // Nodes: a letter writes to the contact shown; down goes to the next node.
 go("nodes");key('x');if(has("\"compose\":true")){must(!has("\"compose_to\":\"ALL\""),"to the contact");shot("heltec-kb-node-compose");key(0x82);}
 key(0xb6);shot("heltec-kb-nodes");key(0xb5); // back to the node the games scenario expects
 // The radio editor: Tab and letters do nothing there, Del leaves it as Esc does (not the page behind it).
 for(int i=0;i<20&&!has("\"page\":\"home\"");i++)key(0x86);key(0xb4);must(has("\"page\":\"settings\""),"left of Home: Settings");key(cardkb::Tab);key(13);must(has("\"page\":\"radio\""),"Settings, Radio...: the editor");
 key(cardkb::Tab);key('r');must(has("\"page\":\"radio\"")&&!has("\"menu\":true"),"Tab and letters stay in the radio editor");
 key(8);must(has("\"page\":\"settings\"")&&!has("\"menu\":true"),"Del leaves the radio editor");
 // Every screen of the cycle and of the Games folder with the keyboard's hints (pictures for docs/slidekb.md).
 for(int i=0;i<20&&!has("\"page\":\"home\"");i++)key(0x86);
 bool entered=false;for(int i=0;i<30;i++){String u=uiStatus();int at=u.indexOf("\"page\":\"")+8;String pg=u.substring(at,u.indexOf('"',at));
  shot(("heltec-kbtour-"+String(i<10?"0":"")+String(i)+"-"+pg).c_str());
  if(pg=="folder"&&!entered){entered=true;key(13);continue;}
  key(0xb7);if(has("\"page\":\"home\""))break;}
 // Quick send: the row chosen with up/down is drawn selected.
 go("quick");key(0xb6);must(has("\"quick_row\":1"),"quick send: down");shot("heltec-kb-quick");
 // Pulled out while writing: the editor closes, the draft stays, the button works as before (a click: the next screen).
 go("messages");key('Q');must(has("\"compose\":true"),"editor again");
 plug(false);must(!has("\"compose\":true"),"pulled out: editor closed");shot("heltec-kb-unplugged");
 plug(true);key('!');must(has("Q!\""),"plugged in again: the draft is back");key(0x86);plug(false);
 key(0x86);for(int i=0;i<4;i++)tick();must(has("\"page\":\"home\""),"button: back home");key(13);for(int i=0;i<2;i++)tick();must(!has("\"page\":\"home\""),"button click: the next screen");
 // A game with the keyboard: the cursor on the board with the arrows; pulled out in the game, the button's choices.
 {ChessMatch* g=chessNet.invite(peerId(3),chess::White);char t[48];snprintf(t,sizeof t,"\xe2\x99\x9f%04X yes",g->id);chessNet.receive(peerId(3),"Игорь T-Deck",t);chessNet.events=0;
  key(0x86);for(int i=0;i<4;i++)tick();plug(true);go("chess");
  for(int i=0;i<6&&!has("\"chess_game\"");i++){key(13);}must(has("\"chess_game\""),"OK opens a game");
  int cursor=uiStatus().substring(uiStatus().indexOf("\"chess_cursor\":")+15).toInt();key(0xb5);
  must(uiStatus().substring(uiStatus().indexOf("\"chess_cursor\":")+15).toInt()!=cursor,"up moves the cursor");shot("heltec-kb-chess");
  key(cardkb::Tab);must(has("\"chess_menu\":true"),"Tab: the game menu");key(0x86);
  plug(false);must(has("\"chess_game\"")&&!has("\"chess_menu\":true"),"pulled out: the game stays open");shot("heltec-kb-chess-button");
  plug(true);key(0x86);key(0x86);}
 // Motion (src/UiAnim.inc): a page change, a menu, a message, the chat, a popup and a notice move through frames
 // between the screens they join (checked: the frame 80 ms after the key is neither); frames every 20 ms as
 // heltec-motion-NAME-NNN.ppm for the guide's animations.
 {static uint16_t before[128*64],mid[128*64];auto& cv=*hardware.canvas;
  auto step=[&](int k,int ms){uiKey(k);for(int t=0;t<ms;t+=20){fakeMillis+=20;uiTick();}};
  auto moves=[&](int k,const char* why){for(int i=0;i<30;i++){fakeMillis+=20;uiTick();}memcpy(before,cv.getBuffer(),sizeof before);
   step(k,80);memcpy(mid,cv.getBuffer(),sizeof mid);for(int i=0;i<30;i++){fakeMillis+=20;uiTick();}
   must(memcmp(mid,before,sizeof mid)&&memcmp(mid,cv.getBuffer(),sizeof mid),why);};
  auto reel=[&](const char* name,std::initializer_list<std::pair<int,int>> steps){int n=0;for(auto s:steps){if(s.first)uiKey(s.first);
   for(int t=0;t<s.second;t+=20){fakeMillis+=20;uiTick();char f[64];snprintf(f,sizeof f,"%s-%03d",name,n++);save(outDir+"/"+f+".ppm");}}printf("%s-*\n",name);};
  for(int i=0;i<20&&!has("\"page\":\"home\"");i++)key(0x86);
  moves(0xb7,"a page slides in");moves(0xb4,"and back");moves(cardkb::Tab,"the menu rises");moves(0xb6,"the lit row slides");moves(0x86,"the menu dissolves");
  reel("heltec-motion-pages",{{0,200},{0xb7,500},{0xb7,500},{0xb7,500},{0xb4,500},{0x86,700}});
  reel("heltec-motion-menu",{{0,200},{cardkb::Tab,500},{0xb6,350},{0xb6,350},{0xb6,350},{0xb5,350},{0x86,600}});
  go("messages");for(int i=0;i<10;i++)tick();moves(0xb6,"inbox highlight slides down");moves(0xb5,"inbox highlight slides up");moves(13,"the chat pushes in");moves(0x86,"and goes back");for(int i=0;i<5;i++)tick();
  reel("heltec-motion-messages",{{0,200},{0xb5,450},{0xb5,450},{0xb6,450},{13,600},{0xb5,450},{0x86,450},{0x86,700}});
  for(int i=0;i<20&&!has("\"page\":\"home\"");i++)key(0x86);for(int i=0;i<10;i++)tick();
  {ChatMessage m{};m.source=peerId(1);m.destination=peerId(1);strcpy(m.name,"Marat");strcpy(m.text,"Ice is thick, see you at the pier!");m.timestamp=time(nullptr);m.id=4242;m.status=ChatMessage::Received;
   if(meshRadio.historyCount<sizeof meshRadio.history/sizeof meshRadio.history[0])meshRadio.history[meshRadio.historyCount++]=m;notifications::incoming(m);}
  reel("heltec-motion-popup",{{0,700},{0x86,600}});must(!has("\"popup\":true"),"the popup closed");
  hardware.keyboardOk=false;reel("heltec-motion-notice",{{0,3900}});must(has("\"keyboard_mode\":false"),"pulled out");}
 // The keyboard plugged in or pulled out while the screen is dark: the screen wakes and says so.
 config.dimAfter=5;for(int i=0;i<7;i++)tick();must(uiScreenOff(),"the screen dims");
 hardware.keyboardOk=true;tick();must(!uiScreenOff()&&has("\"keyboard_mode\":true"),"plugging the keyboard in wakes the screen");
 for(int i=0;i<7;i++)tick();must(uiScreenOff(),"dark again");
 hardware.keyboardOk=false;tick();must(!uiScreenOff()&&has("\"keyboard_mode\":false"),"pulling it out wakes the screen too");config.dimAfter=0;
 config.doubleBack=false;
 for(int i=0;i<20&&!has("\"page\":\"home\"");i++)key(0x86);
 // The battery guard's last screen (Power.cpp, the V4): its own words instead of "Device is off".
 {static uint16_t off[128*64];previewOff=true;uiFarewell();memcpy(off,hardware.canvas->getBuffer(),sizeof off);
  previewLowOff=1;uiFarewell();must(memcmp(off,hardware.canvas->getBuffer(),sizeof off),"battery low: its own last screen");shot("heltec-battery-low");
  memcpy(off,hardware.canvas->getBuffer(),sizeof off);previewLowOff=2;uiFarewell();must(memcmp(off,hardware.canvas->getBuffer(),sizeof off),"battery empty differs");shot("heltec-battery-empty");
  previewLowOff=0;previewOff=false;tick();}
 printf("slidekb UI checks passed\n");
}
