// Exercise the production touch targets in both orientations on a fictional map.
static void groupScenario(bool vertical){
 static groupmap::Store store;
 store.size=0;groupmap::data=&store;
 double lat=maps.latitude,lon=maps.longitude;bool follow=maps.follow;
 maps.follow=false;maps.center(.001,.002);
 int w=vertical?540:960,h=vertical?960:540;
 auto tap=[&](int x,int y){
  if(!vertical)t5Tap(x,y);
  else if(config.rotate180)t5Tap(y,539-x);else t5Tap(959-y,x);
 };
 auto capture=[&](const char* s){
  std::string name=std::string(vertical?"group-p-":"group-l-")+s;
  shot(name.c_str());
  // Also inspect the stricter single-bit rendering even on gray map tiles.
  static uint8_t mono[paperframe::Width*paperframe::Height];
  paperframe::preview(t5screen::frame(),960,540,paperframe::Depth::Mono,mono);
  FILE* f=fopen((outDir+"/"+name+"-mono.pgm").c_str(),"wb");
  if(!f)t5Fail("group screenshot");
  fprintf(f,"P5 960 540 255\n");fwrite(mono,1,sizeof mono,f);fclose(f);
 };
 key(0x85);tick();tap(84,maps.haveCenter?194:124);
 for(int kind:{0,6,7}){
  tap(w-100,h-48);
  if(!kind)capture("picker");
  int cols=vertical?2:4;
  tap(12+(kind%cols*2+1)*((w-24)/cols)/2,142+(kind/cols*2+1)*((h-156)/(8/cols))/2);
  if(!kind){tap(w/4,h/3);capture("pin");}
  else if(kind==6){
   tap(w/8,h*3/4);tap(w/3,h/2);tap(w/2,h*3/5);tap(w*3/4,h/3);capture("route");
  }else{
   tap(w/2,h/4);tap(4*w/5,h/4);tap(7*w/8,h/2);tap(2*w/3,h*3/5);capture("zone");
  }
  tap(w-88,h-48);
  if(!kind){
   tap(w/2,h-184);t5Type("Base");key(13);
   capture("review");
  }
  tap(w/2,h-48);for(int i=0;i<5;i++)tick();
 }
 if(store.size!=3||strcmp(store.items[0].label,"Base"))t5Fail("group map edits");
 double unit=360.0/(256UL<<maps.zoom);
 if(fabs(store.items[0].p[0].lon/1e5-(maps.longitude-w/4*unit))>.000006||
    fabs(store.items[0].p[0].lat/1e5-(maps.latitude+(h/2-h/3)*unit))>.000006)t5Fail("group projection");
 capture("list");tap(144,192);capture("detail");tap(66,40);tap(66,40);
 maps.center(lat,lon);maps.follow=follow;store.size=0;key(0x85);
}
