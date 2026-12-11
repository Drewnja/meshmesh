// T5 (T5Screen.h): taps in 960x540 panel coordinates on the composed frame - the key strip, the chat and the
// on-screen keyboard. Each step checks the state the production UI reached; text goes in as UTF-8 from the keyboard.
static void t5Fail(const char* what){printf("FAIL t5 %s: %s\n",what,uiStatus().c_str());exit(1);}
static void t5Expect(const char* what,const char* part){if(uiStatus().indexOf(part)<0)t5Fail(what);}
static void t5Tap(int x,int y){uiTouch('t',x,y);tick();}
// A strip key by its code, found through the compositor's own hit test.
static void t5Press(int code){
 for(int y=5;y<t5screen::Height;y+=10)for(int x=t5screen::StripX+5;x<t5screen::Width;x+=10){int a,b;
  if(t5screen::hit(x,y,a,b)==t5screen::Area::Key&&a==code){t5Tap(x,y);return;}}
 char b[48];snprintf(b,sizeof b,"no strip key 0x%x",code);t5Fail(b);}
static int t5KeyOf(touchkb::Type type,const String& text=String()){auto& kb=t5screen::keyboard();
 for(int i=0;i<kb.count();i++)if(kb.key(i).type==type&&(!text.length()||kb.legend(i)==text))return i;return -1;}
static void t5TapKey(int i){if(i<0)t5Fail("no keyboard key");auto& k=t5screen::keyboard().key(i);t5Tap(k.x+k.w/2,k.y+k.h/2);}
// Types one character: the language, the page and Shift are switched by their keys as a person would.
static void t5TypeChar(const String& ch){
 auto& kb=t5screen::keyboard();uint8_t c0=ch[0];bool cyr=c0==0xd0||c0==0xd1,latin=isalpha(c0);
 if((cyr||latin)&&kb.page()!=touchkb::Page::Letters)t5TapKey(t5KeyOf(touchkb::Type::Symbols));
 if((cyr&&!kb.russian())||(latin&&kb.russian()))t5TapKey(t5KeyOf(touchkb::Type::Lang));
 for(int tries=0;tries<4;tries++){
  int i=t5KeyOf(touchkb::Type::Char,ch);if(i<0&&ch==" ")i=t5KeyOf(touchkb::Type::Space);
  if(i>=0){t5TapKey(i);return;}
  t5TapKey(t5KeyOf(cyr||latin?touchkb::Type::Shift:touchkb::Type::Symbols));
 }
 t5Fail(("cannot type "+ch).c_str());}
static void t5Type(const char* s){String t(s);for(unsigned i=0;i<t.length();){unsigned n=(uint8_t(t[i])<0x80)?1:(uint8_t(t[i])&0xe0)==0xc0?2:(uint8_t(t[i])&0xf0)==0xe0?3:4;t5TypeChar(t.substring(i,i+n));i+=n;}}
static void t5Scenario(){
 config.autoLock=config.dimAfter=0;
 auto status=[](const char* key){StaticJsonDocument<1024>d;deserializeJson(d,uiStatus());return String(d[key].as<const char*>());};
 key(0x82);t5Expect("home","\"page\":\"home\"");t5Expect("no keyboard on home","\"t5_keyboard\":false");shot("t5-home");
 t5Press(0x81);t5Expect("MSG key","\"page\":\"threads\"");shot("t5-threads");
 t5Press(0x82);t5Expect("HOME key","\"page\":\"home\"");t5Press(0x81);
 // The first conversation (Public): canvas row 44 is panel y 30+88.
 t5Tap(320,t5screen::UiTop+44*2);t5Expect("chat opens by a tap","\"page\":\"chat\"");t5Expect("keyboard for the composer","\"t5_keyboard\":true");
 t5Expect("window over the composer","\"t5_window\":99");shot("t5-chat-keyboard");
 if(!t5screen::keyboard().russian()){t5TapKey(t5KeyOf(touchkb::Type::Lang));}t5Expect("Russian keyboard","\"keyboard_language\":\"RU\"");
 const char* text="Привет, мир! Ёжик съел 33 буквы ЪЫЭЮ ъыэю, MeshMesh OK";
 t5Type(text);t5Type("й");
 if(status("composer")!=String(text)+"й")t5Fail("typed text");
 {StaticJsonDocument<1024>d;deserializeJson(d,uiStatus());if(d["composer_bytes"].as<unsigned>()!=strlen(text)+2)t5Fail("composer bytes");}
 shot("t5-chat-typed");
 t5TapKey(t5KeyOf(touchkb::Type::Erase));
 if(status("composer")!=text)t5Fail("erase removes one Cyrillic letter (2 bytes)");
 {StaticJsonDocument<1024>d;deserializeJson(d,uiStatus());if(d["composer_bytes"].as<unsigned>()!=strlen(text))t5Fail("composer bytes after erase");}
 t5TapKey(t5KeyOf(touchkb::Type::Lang));t5Expect("language key: English","\"keyboard_language\":\"EN\"");
 {Preferences p;p.begin("meshmesh-ui",true);if(p.getBool("kb_ru",true))t5Fail("language saved as kb_ru");p.end();}
 t5Type("!");shot("t5-chat-en");
 t5TapKey(t5KeyOf(touchkb::Type::Hide));t5Expect("hide key","\"t5_keyboard\":false");shot("t5-chat-hidden");
 t5Tap(300,t5screen::UiTop+210*2);t5Expect("a tap on the composer brings it back","\"t5_keyboard\":true");
 unsigned before=meshRadio.historyCount;t5TapKey(t5KeyOf(touchkb::Type::Enter));
 if(meshRadio.historyCount!=before+1||String(meshRadio.history[before].text)!=String(text)+"!")t5Fail("Enter sends the composer");
 if(status("composer").length())t5Fail("composer empty after sending");
 t5Press(0xb5);t5Expect("strip up scrolls the chat","\"chat_offset\":1");t5Press(0xb6);
 t5TapKey(t5KeyOf(touchkb::Type::Hide));t5Press(0x83);t5Expect("RU/EN key","\"keyboard_language\":\"RU\"");if(!t5screen::keyboard().russian())t5Fail("keyboard follows RU/EN");
 t5Press(0x86);t5Expect("BACK key","\"page\":\"threads\"");t5Expect("no keyboard on the list","\"t5_keyboard\":false");
 t5Press(0x83);t5Expect("RU/EN is off without a text field","\"page\":\"threads\"");
 // An edited field: the device name (Settings > Screen > Name); the window shows the dialog.
 t5Press(0x90);t5Press(0xb6);t5Press(13);t5Expect("screen settings","\"page\":\"display\"");t5Press(13);t5Expect("name editor","\"editing\":true");
 t5Expect("dialog window","\"t5_window\":63");
 {StaticJsonDocument<1024>d;deserializeJson(d,uiStatus());unsigned b0=d["edit_bytes"];t5Type("Ёж");deserializeJson(d,uiStatus());if(d["edit_bytes"].as<unsigned>()!=b0+4)t5Fail("edit bytes");}
 shot("t5-edit-name");
 for(int i=0;i<40;i++)t5TapKey(t5KeyOf(touchkb::Type::Erase));t5Expect("erased","\"edit_bytes\":0");
 t5Press(0x86);t5Expect("BACK closes the editor","\"editing\":false");t5Press(0x86);
 t5Press(0x85);t5Expect("MAP key","\"page\":\"map\"");shot("t5-map");
 t5Press(0x82);t5Press(0xb6);t5Press(0xb7);t5Expect("arrows","\"selected\":4");
 t5Tap(260*2,t5screen::UiTop+100*2);t5Expect("tile tap","\"page\":\"nodes\"");shot("t5-nodes");
 t5Press(0x82);
 printf("t5 touch and keyboard checks passed\n");
}
