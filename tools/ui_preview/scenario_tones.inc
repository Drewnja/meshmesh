// M9 melodies (src/UiM9Tones.inc): the list, the choice, the RTTTL editor and its errors. M9_TONES_CHECK=1; no sound.
#if defined(MM_BOARD_M9)
 if(getenv("M9_TONES_CHECK")){
  auto has=[](const String& part){return uiStatus().indexOf(part)>=0;};
  auto must=[&](const String& part){if(!has(part)){printf("FAIL melodies, no %s: %s\n",part.c_str(),uiStatus().c_str());exit(1);}};
  auto type=[](const char* s){for(;*s;s++)key(uint8_t(*s));};
  auto pass=[](unsigned ms){for(unsigned i=0;i<ms;i+=20){fakeMillis+=20;uiTick();}};
  auto snap=[](const char* name){save(outDir+"/"+name+".ppm");printf("%s\n",name);}; // the frame now: shot() lets a second pass
  auto toList=[&]{key(0x90);for(int i=0;i<20&&!has("\"page\":\"tones\"");i++){if(has("\"selected\":9"))key(13);else key(0xb6);}must("\"page\":\"tones\"");};
  tones::begin();
  key(0x82);pass(500);config.sound=true;
  auto hud=[&](const char* name){panelSave(outDir+"/"+name+".ppm");};
  uiKey('m');pass(180);must("\"sound_hud\":true");hud("mute-cut");
  pass(350);must("\"sound\":false");hud("mute");
  pass(1100);must("\"sound_hud\":false");hud("mute-rest");panelCheck("mute expired");
  uiKey('M');pass(250);must("\"sound\":true");hud("unmute");
  key(0x88);pass(500);uiKey('m');pass(100);must("\"sound\":true");
  key(0xa3);key(0x82);pass(500);
  key(0x81);pass(500);uiKey(0x86);pass(100);uiKey('m');pass(350);
  must("\"sound_hud\":true");
  for(int y=80;y<240;y++)if(memcmp(previewPanel+y*320,hardware.canvas->getBuffer()+y*320,640)){
   printf("FAIL mute interrupted final row %d\n",y);exit(1);
  }
  uiKey('m');pass(100);uiKey(0xb7);pass(450);
  must("\"sound_hud\":false");panelCheck("mute then focus");
  toList();must("\"tones_selected\":0");must("\"tones_row\":0");shot("tones-list");
  // Listening does not choose; OK does. Leaving the page stops the sound.
  for(int i=0;i<6;i++)key(0xb6);uiKey(' ');must("\"tones_playing\":true");must("\"tones_selected\":0");
  pass(300);uiKey(' ');must("\"tones_playing\":false");
  uiKey(' ');pass(400);snap("tones-play");pass(3000);must("\"tones_playing\":false");
  uiKey(13);pass(500);must("\"tones_selected\":6");must("\"tones_playing\":true");snap("tones-chosen");
  uiKey(0x86);uiTick();if(tones::playing()){puts("FAIL melodies: the sound outlived the page");exit(1);}
  must("\"page\":\"settings\"");must("\"selected\":9");shot("tones-settings");
  // Silent device: an explanation instead of a sound, the choice still works.
  key(13);config.sound=false;uiKey(' ');must("\"tones_playing\":false");key(13);must("\"tones_selected\":6");shot("tones-muted");config.sound=true;
  // A new melody; "+" types "=", an unfinished text plays and saves nothing.
  key('n');must("\"tones_layer\":1");must("Tone 1:d=8,o=7,b=140:");must("\"tones_error\":4");shot("tones-new");
  key(13);must("\"tones_layer\":1");type("c,e,x");must("\"tones_error\":5");shot("tones-error");
  key(0xb4);key(0xb4);key(' ');must("\"tones_playing\":false");must("\"tones_cursor\":25");
  key(0xb7);key(8);must("Tone 1:d=8,o=7,b=140:c,e,\"");type("g,4c8,p,8g#.,32a,a,b,c8");must("\"tones_error\":0");
  uiKey(' ');pass(700);must("\"tones_playing\":true");snap("tones-editor");pass(5000);must("\"tones_playing\":false");
  // The cursor by rows, the name with a space, settings through "+".
  key(0xb5);must("\"tones_cursor\":0");key('M');key('y');key(' ');must("My Tone 1:");must("\"tones_playing\":false");
  for(int i=0;i<7;i++)key(0xb7);type("o+6,");must("My Tone 1:o=6,d=8");
  key(13);must("\"tones_layer\":0");must("\"tones_row\":10");must("\"tones_selected\":6");key(13);must("\"tones_selected\":64");shot("tones-own");
  // BACK asks about unsaved changes; HOME keeps the text for the next visit.
  key('e');type(",d");key(0x86);must("\"tones_layer\":3");shot("tones-discard");key(13);must("\"tones_layer\":1");
  key(0x82);must("\"page\":\"home\"");toList();must("\"tones_layer\":1");must("c8,d\"");
  key(0x86);key(0xb7);key(13);must("\"tones_layer\":0");key('e');must(",c8\"");key(0x86);must("\"tones_layer\":0");
  // The longest text scrolls.
  key('e');for(int i=0;i<200;i++)type(",64c");must("\"tones_error\":0");shot("tones-long");key(0xb5);key(0xb5);key(0x86);key(0xb7);key(13);
  // Built-in melodies are copied, not changed or deleted; a storage failure keeps the editor open.
  for(int i=0;i<10;i++)key(0xb5);must("\"tones_row\":0");key(8);must("\"tones_layer\":0");key('e');must("Drop:");
  hardware.fsOk=false;key(13);must("\"tones_layer\":1");shot("tones-nostore");hardware.fsOk=true;key(13);must("\"tones_row\":11");
  for(int i=0;i<6;i++){key('n');type("c");key(13);must("\"tones_layer\":0");}must("\"tones_total\":76");
  key('n');must("\"tones_layer\":0");shot("tones-full");
  // Deleting the chosen one returns the first built-in melody.
  for(int i=0;i<30&&!has("\"tones_row\":10,");i++)key(0xb5);key(8);must("\"tones_layer\":2");shot("tones-delete");key(13);must("\"tones_total\":76");
  key(8);key(0xb7);key(13);must("\"tones_total\":75");must("\"tones_selected\":0");
  key('/');type("birds");must("\"tones_total\":2");shot("tones-find");key(0x86);
  key('w');must("\"tones_row\":17");key(0xb7);must("\"tones_row\":23");key('i');must("\"tones_volume\":90");must("\"tones_selected\":0");snap("whoosh");
  key('o');must("\"tones_volume\":100");
  key('o');must("\"tones_volume\":110");snap("tones-max");
  key('i');must("\"tones_volume\":100");
  key(13);must("\"tones_selected\":78");key(8);must("\"tones_layer\":0");key(0x86);
  puts("M9 melodies: screens passed");return 0;
 }
#endif
