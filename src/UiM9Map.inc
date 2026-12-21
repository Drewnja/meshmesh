// North-up map. Keep tile coordinates, nodes and lines in one moving layer.
// The compass, controls and attribution stay fixed as the camera moves.
void baseMap(){
 auto& d=g();
 double scale=256.0*(1UL<<maps.zoom);
 int left=int(floor((maps.longitude+180)/360*scale))-160;
 int top=int(floor(mercatorY(maps.latitude)*scale))-99;
 d.fillRect(0,21,320,199,rgb(0x101d29));
 for(int x=(-left)&31;x<320;x+=32)d.drawFastVLine(x,21,199,rgb(0x182b39));
 for(int y=21+((-top)&31);y<220;y+=32)d.drawFastHLine(0,y,320,rgb(0x182b39));
 maps.draw(0,21,320,199);
}
void mapNodes(){
 if(!maps.haveCenter)return;
 auto& d=g();
 auto visible=[](Pixel p){return p.x>=7&&p.y>=29&&p.x<=312&&p.y<=211;};
 const wardrive::Recent* pts=nullptr;
 unsigned count=wardrive::recent(pts);
 for(unsigned i=0;i<count;i++){
  const auto& item=pts[i];Pixel p=project({item.lat/1e6,item.lon/1e6});
  if(!visible(p))continue;
  bool ping=item.kind==wardrive::Ping;
  d.fillCircle(p.x,p.y,ping?4:2,bar);d.fillCircle(p.x,p.y,ping?3:1,snrColor(item.snr));
 }
 // Limit labels, never suppress the actual dots. Prefer the selected peer.
 struct Label {int x,y,w;};
 Label labels[8];int used=0;
 for(int pass=0;pass<2;pass++)for(unsigned i=0;i<meshRadio.peerCount;i++){
  auto& node=meshRadio.peers[i];bool active=picked==node.id;
  if(!node.position||fabs(node.latitude)>85.05112878||active!=(pass==0))continue;
  Pixel p=project({node.latitude,node.longitude});if(!visible(p))continue;
  int x=lround(p.x),y=lround(p.y);
  uint16_t color=typeColor(node.type);
  if(!active){d.fillCircle(x,y,6,bar);d.fillCircle(x,y,4,color);d.fillCircle(x,y,1,ink);}
  if(used>=8)continue;
  String name=fit(node.name,active?112:76,small);
  int w=measure(name,small)+14,l=constrain(x-w/2,4,316-w),t=y-26;
  if(t<52)t=y+10;
  if(t>176)continue;
  bool overlap=false;
  for(int j=0;j<used;j++){
   auto r=labels[j];if(abs(r.y-t)<18&&l<r.x+r.w+3&&l+w+3>r.x)overlap=true;
  }
  if(overlap)continue;
  labels[used++]={l,t,w};
  panel(l,t,w,15,active?accent:card,6);text(l+7,t+11,name,active?bg:ink,small);
 }
 if(hardware.gpsFix()){
  Pixel p=project({hardware.gps.location.lat(),hardware.gps.location.lng()});
  if(visible(p)){
   int x=p.x,y=p.y;
   if(navigation.headingValid){
    float a=navigation.heading*M_PI/180;
    d.fillTriangle(x+16*sinf(a),y-16*cosf(a),x+8*sinf(a-.8f),y-8*cosf(a-.8f),
                   x+8*sinf(a+.8f),y-8*cosf(a+.8f),info);
   }
   d.fillCircle(x,y,7,ink);d.fillCircle(x,y,5,info);
  }
 }
}
void mapHud(bool route=false){
 auto& d=g();
 if(maps.haveCenter)mo::camera::capture(maps.longitude/360,mercatorY(maps.latitude),maps.zoom,maps.visibleTiles);
 bool fix=hardware.gpsFix();
 String name=maps.inArea()?maps.title:internet.online()?"OpenStreetMap":t("Offline map","Офлайн-карта");
 name=fit(name,119,bold);int w=measure(name,bold)+54;
 panel(7,28,w,23,card,11);
 text(16,44,name,ink,bold);d.drawFastVLine(w-21,34,11,line);
 textRight(w-1,43,"z"+String(maps.zoom),accent,small);
 if(maps.waiting||maps.fetching)spinner(w+20,39,6,accent,card);
 String gps=!config.gps?t("GPS off","GPS выкл"):fix?"GPS "+String(hardware.gps.satellites.value()):
   hardware.clockConflict?t("GPS: old date","GPS: старая дата"):t("GPS: searching","GPS: поиск");
 gps=fit(gps,82,small);int gw=measure(gps,small)+22;
 panel(313-gw,28,gw,22,card,11);d.fillCircle(323-gw,39,3,fix?ok:warn);
 textRight(305,42,gps,ink,small);
 if(navigation.headingValid){
  float a=navigation.heading*M_PI/180;int x=297,y=71;
  d.fillCircle(x,y,15,card);
  for(int sign:{1,-1})d.fillTriangle(x+sign*11*sinf(a),y-sign*11*cosf(a),
    x-4*cosf(a),y-4*sinf(a),x+4*cosf(a),y+4*sinf(a),sign>0?bad:ink);
 }
 if(route)return;
 if(!maps.haveCenter){
  panel(17,85,286,70,card,13);
  icon(IcCompass,160,103,10,accent,card);
  textCenter(160,129,fit(internet.online()?t("Finding location by IP...","Определяю положение по IP..."):t("Connect Wi-Fi or load a map","Подключите Wi-Fi или загрузите карту"),268),ink);
  textCenter(160,145,fit(t("Connections > Internet over Wi-Fi","Связь > Интернет по Wi-Fi"),266,small),dim,small);
 }else{
  if(!maps.follow||picked){
   int r=picked?9:5;
   for(int sign:{-1,1}){
    int a=sign<0?-r-5:r;
    d.fillRect(160+a,119,6,3,bar);d.fillRect(159,120+a,3,6,bar);
    d.drawFastHLine(160+a,120,6,ink);d.drawFastVLine(160,120+a,6,ink);
   }
   d.drawCircle(160,120,r,bar);d.drawCircle(160,120,r-1,accent);
   if(picked){d.fillCircle(160,120,6,card);d.fillCircle(160,120,4,accent);}
  }
  double mpp=cos(maps.latitude*M_PI/180)*40075016.686/(256UL<<maps.zoom);
  int distance=1;
  for(int unit=1;unit<=1000000;unit*=10)for(int n:{1,2,5})if(unit*n<=70*mpp)distance=unit*n;
  int length=constrain(int(distance/mpp),1,70);
  String scale=distance>=1000?String(distance/1000)+t(" km"," км"):String(distance)+t(" m"," м");
  int bw=max(length,measure(scale,small))+16;
  panel(313-bw,191,bw,24,card,8);textCenter(313-bw/2,202,scale,ink,small);
  int start=313-(bw+length)/2;
  d.drawFastHLine(start,209,length,accent);for(int x:{start,start+length-1})d.drawFastVLine(x,206,4,accent);
  if(!maps.visibleTiles){
   String state=maps.fetching?t("Downloading map...","Загрузка карты из интернета..."):
    maps.waiting?t("Reading map from SD...","Чтение карты с SD..."):
    internet.online()&&internet.error.length()?String("Wi-Fi · ")+internet.error:t("This zoom is not downloaded","Этот масштаб не загружен");
   state=fit(state,194,small);panel(7,173,measure(state,small)+16,18,card,8);
   text(15,185,state,maps.waiting||maps.fetching?dim:warn,small);
  }
 }
 panel(7,196,98,19,card,8);text(14,209,"© OpenStreetMap",dim,small);
}
void mapTools(){
 auto& d=g();
 const Icon icons[]={IcRadio,IcMesh,IcPin,IcFolder,IcWifi,IcPerson};
 const char* keys[]={"A","G","S","L","W","P"};
 String names[]={"A–B · "+t("Link","Связь"),t("Group map","Общая карта"),t("Save view","Сохранить вид"),t("Maps","Карты"),"Wi-Fi",t("Nodes","Узлы")};
 for(int i=21*320;i<220*320;i++)d.getBuffer()[i]=motion::half(d.getBuffer()[i]);
 mo::dialogAt(7,55,306,161,13);panel(7,55,306,161,bg,13);
 d.fillRoundRect(143,61,34,3,2,faint);
 text(19,80,t("Map","Карта"),ink,bold);
 textRight(299,80,"SD "+String(maps.sdTiles)+"/"+String(maps.viewTiles),maps.sdTiles&&maps.sdTiles==maps.viewTiles?accent:dim,small);
 for(int i=0;i<6;i++){
  int x=14+(i%2)*148,y=88+i/2*41;bool active=i==groupRow;
  uint16_t fill=active?cardHi:card;
  panel(x,y,144,37,fill,9);
  if(active){d.drawRoundRect(x,y,144,37,9,accent);focusCard(x,y,144,37,9);}
  icon(icons[i],x+15,y+18,7,active?accent:dim,fill);
  text(x+29,y+23,fit(names[i],94),active?ink:dim);
  textRight(x+136,y+22,keys[i],accent,small);
 }
 footer({{"OK",t("Open","Открыть")},{"<>",t("Select","Выбор")},{"BACK",t("Back","Назад")}});
}
