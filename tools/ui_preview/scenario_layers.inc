 // Switching palettes, opening a download and cancelling must keep the original map.
 key('v');expect("\"map_overlay\":1");shot("m9-layers");key(0xb6);key(13);
 if(maps.style!=Maps::Night){puts("FAIL night layer");exit(1);}
 shot("m9-night");key('v');key(0xb5);key(13);
 key('h');expect("\"map_live\":true");shot("m9-live");key('h');
 key('d');expect("\"map_overlay\":2");key('o');key('x');shot("m9-region");
 {auto before=internet.state;internet.state=Internet::Online;key(13);
  expect("\"map_overlay\":3");shot("m9-download");
  key(8);key(0x86);internet.state=before;}
 expect("\"map_overlay\":0");
