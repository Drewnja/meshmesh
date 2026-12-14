// The same fictional ridge in both orientations. Exercise gestures, contact snapping
// and real Wardrive filtering (including an out-of-corridor record).
static void atlasScenario(bool vertical){
 auto title=maps.title;maps.title="Atlas 00";
 auto old=meshRadio.peers[1];auto gps=hardware.gps.location;
 bool enabled=config.gps,passive=wardrive::settings.passive;
 auto& p=meshRadio.peers[1];p.position=true;p.latitude=0;p.longitude=.007;strcpy(p.name,"Ridge 02");
 config.gps=true;wardrive::settings.passive=true;
 if(vertical)for(int i=-3;i<=3;i++){
  hardware.gps.location={true,i==0?.003:0.,i*.002};
  wardrive::heard(900+i,5,false,0,nullptr,nullptr,0,-3,-102);
 }
 hardware.gps.location={true,0.,-.007};
 key(0x82);key(0x85);maps.follow=false;maps.zoom=15;maps.center(0,0);tick();
 auto touch=[&](char g,int x,int y){uiTouch(g,vertical?959-y:x,vertical?x:y);tick();};
 int w=vertical?540:960,h=vertical?960:540;
 touch('t',48,120);
 touch('t',w-44,h-36);
 touch('h',w/2-163,h/2);
 touch('h',w/2+163,h/2);
 for(int i=0;i<320;i++)uiTick();
 t5Expect("atlas length","\"atlas_m\":1556");
 t5Expect("atlas candidates","\"atlas_steps\":3");
 shot(vertical?"atlas-portrait":"atlas-landscape");
 touch('t',260,32);t5Expect("atlas overlay","\"atlas_overlay\":true");
 shot(vertical?"atlas-map-portrait":"atlas-map-landscape");
 touch('t',w-70,h-38);t5Expect("atlas profile","\"atlas_overlay\":false");
 // No-elevation-data state (SD unavailable / layer 19 absent): show clear prompt, no fake LOS.
 bool hadSd=maps.available;maps.available=false;
 touch('t',178,32);touch('h',w/2+163,h/2);
 for(int i=0;i<10;i++)uiTick();
 tick();
 t5Expect("atlas missing","\"atlas_missing\":true");
 shot(vertical?"atlas-missing-portrait":"atlas-missing-landscape");
 maps.available=hadSd;
 touch('t',30,30);key(0x82);
 maps.title=title;p=old;hardware.gps.location=gps;config.gps=enabled;wardrive::settings.passive=passive;
}
