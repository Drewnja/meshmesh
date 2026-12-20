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
 key('h');must(!has("\"compose\":true"),"a letter at home does nothing");
 // Messages: a letter starts a message to the chat shown, the letter first.
 auto go=[&](const char* page){char want[40];snprintf(want,sizeof want,"\"page\":\"%s\"",page);if(!has(want)){key(0x86);key(0x86);}for(int i=0;i<24&&!has(want);i++)key(has("\"page\":\"folder\"")?13:0xb7);must(has(want),page);};
 go("messages");unsigned before=meshRadio.historyCount;
 key('H');must(has("\"compose\":true")&&has("\"draft\":\"H\""),"a letter opens the editor");
 for(const char* c="ello from SlideKB! A longer line wraps over three rows of the screen";*c;c++)key(*c);shot("heltec-kb-compose");
 int bytes=uiStatus().substring(uiStatus().indexOf("\"draft_bytes\":")+14).toInt();key(8);
 must(uiStatus().substring(uiStatus().indexOf("\"draft_bytes\":")+14).toInt()==bytes-1,"Del erases a character");
 key(0x86);must(!has("\"compose\":true"),"Esc leaves the editor");
 key('!');must(has("\"compose\":true")&&has("scree!\""),"the same chat gets its draft back");
 key(13);must(!has("\"compose\":true")&&meshRadio.historyCount==before+1&&!strcmp(meshRadio.history[meshRadio.historyCount-1].text,"Hello from SlideKB! A longer line wraps over three rows of the scree!"),"Enter sends");
 shot("heltec-kb-sent");
 // Home, "Write to channel...": Public first; Up/Down walk the channels and the chat contacts round, the text stays.
 for(int i=0;i<20&&!has("\"page\":\"home\"");i++)key(0x86);
 key(cardkb::Tab);key(13);must(has("\"compose\":true")&&has("\"compose_to\":\"ALL\""),"write to channel: Public");shot("heltec-kb-pick-empty");
 {auto to=[&]{String u=uiStatus();int i=u.indexOf("\"compose_to\":\"")+14;return u.substring(i,u.indexOf('"',i));};
  key(0xb6);must(to()!="ALL","down: the next recipient");String second=to();unsigned n=1;
  bool contact=false;while(to()!="ALL"&&n<channels::Max+MAX_CONTACTS){if(!meshRadio.channel(strtoull(to().c_str(),nullptr,16)))contact=true;key(0xb6);n++;}
  must(to()=="ALL"&&n>2&&contact,"down goes round the channels and the contacts");
  key(0xb5);key(0xb6);key(0xb6);must(to()==second,"up goes back");
  key('h');key('i');key(0xb6);must(has("\"draft\":\"hi\"")&&to()!=second,"the text stays with another recipient");shot("heltec-kb-pick");
  key(0x82);}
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
 plug(false);config.doubleBack=false;
 for(int i=0;i<20&&!has("\"page\":\"home\"");i++)key(0x86);
 printf("slidekb UI checks passed\n");
}
