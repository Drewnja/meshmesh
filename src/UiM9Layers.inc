// Keyboard overlays for native map layers, region preparation and live traffic.
enum Overlay {None,Layers,Square,Progress,Choice};
Overlay overlay=None;
int layerRow=0,boxSize=112,deepest=16;
bool live=false;
String providerName(){
 switch(maps.style){
 case Maps::Driving:return "Яндекс · "+t("Driving","Авто");
 case Maps::Transit:return "Яндекс · "+t("Transit","Транспорт");
 case Maps::Yandex:return "Yandex";
 case Maps::Region:return "OSM · SD";
 case Maps::Night:return "OSM · "+t("Night","Ночь");
 case Maps::Mono:return "OSM · "+t("Monochrome","Монохром");
 default:return "OpenStreetMap";
 }
}
void layerMenu(){layerRow=maps.style;overlay=Layers;}
void downloadMenu(){
 if(maps.working()||maps.stage==Maps::Finished||maps.stage==Maps::Failed){overlay=Progress;return;}
 if(!maps.haveCenter){notice(t("Waiting for GPS fix","Ожидание GPS-позиции"),warn);return;}
 if(maps.zoom<10){notice(t("Zoom in to z10","Приблизьте до z10"),warn);return;}
 deepest=min(18,int(maps.zoom)+2);overlay=Square;maps.follow=false;
}
bool overlayKey(int k){
 if(overlay==None)return false;
 if(k==KeyBack){
  if(overlay==Progress&&!maps.working())maps.stage=Maps::Idle;
  overlay=None;return true;
 }
 if(overlay==Layers){
  if(k==KeyDown||k==KeyUp)layerRow=(layerRow+(k==KeyDown?1:8))%9;
  if(k==Enter){
   if(layerRow==8){heat::toggle();overlay=None;return true;}
   if(layerRow==7){live=!live;overlay=None;}
   else if(layerRow>=3&&layerRow<=5&&!internet.hasYandex)notice(t("API key required","Нужен ключ API"),warn);
   else if(layerRow==6){overlay=None;change(Library);}
   else if(maps.setStyle(Maps::Style(layerRow)))overlay=None;
   else notice(t("Retry","Повторить"),warn);
  }
 }else if(overlay==Choice){if(heat::choiceKey(k))overlay=None;
 }else if(overlay==Square){
  if(arrowKey(k))maps.pan(k==KeyLeft?-20:k==KeyRight?20:0,k==KeyUp?-20:k==KeyDown?20:0);
  if(k=='i'||k=='o')boxSize=constrain(boxSize+(k=='i'?-16:16),32,144);
  if(k=='z'||k=='x')deepest=constrain(deepest+(k=='z'?-1:1),int(maps.zoom),18);
  if(k==Enter){
   M9Area a;
   if(!a.square(maps.latitude,maps.longitude,maps.zoom,boxSize,deepest))notice(t("Reduce the area","Уменьшите область"),warn);
   else if(!maps.available)notice(t("No SD card","Нет SD-карты"),warn);
   else if(maps.download(a))overlay=Progress;
   else notice(t("Retry","Повторить"),warn);
  }
 }else if(overlay==Progress){
  if(k==Erase&&maps.working())maps.cancelRegion();
  if(k==Enter&&!maps.working()){maps.stage=Maps::Idle;overlay=None;}
 }
 return true;
}
void overlayDraw(){
 auto& d=g();mo::cur.mapScene=36+int(overlay);
 if(overlay==Square){
  baseMap();M9Area a;
  bool valid=a.square(maps.latitude,maps.longitude,maps.zoom,boxSize,deepest);
  int x=160-boxSize/2,y=120-boxSize/2;
  for(int j=21;j<220;j++)for(int i=0;i<320;i++)if(i<x||j<y||i>=x+boxSize||j>=y+boxSize){
   auto& c=d.getBuffer()[j*320+i];c=motion::half(c);
  }
  uint16_t color=valid?accent:warn;
  d.drawRect(x,y,boxSize,boxSize,color);
  for(int i:{x,x+boxSize-1})for(int j:{y,y+boxSize-1})d.fillCircle(i,j,3,color);
  panel(7,23,306,20,card,7);
  float side=boxSize*cos(maps.latitude*atlas::Rad)*40075016.686/(256UL<<maps.zoom);
  text(15,37,(maps.isYandex()?"Яндекс · ":"OSM · ")+String(side/1000,2)+t(" km"," км")+" · z"+String(maps.zoom)+"–"+String(deepest),ink,small);
  textRight(304,37,valid?String(a.count)+" / 400":t("Reduce the area","Уменьшите область"),color,small);
  panel(6,191,308,26,card,8);textCenter(160,208,fit(t("I/O size · Z/X max zoom · arrows move","I/O размер · Z/X зум · стрелки сдвиг"),294,small),ink,small);
  footer({{"OK",t("Download","Скачать")},{"BACK",t("Back","Назад")}});return;
 }
 if(overlay==Choice){heat::drawChoice();return;}
 if(overlay==Layers){
  String names[]={"OpenStreetMap","OSM · "+t("Night","Ночь"),"OSM · "+t("Monochrome","Монохром"),
    "Яндекс · "+t("Map","Карта"),"Яндекс · "+t("Driving","Авто"),"Яндекс · "+t("Transit","Транспорт"),"OSM · SD","Live Map",t("Coverage","Покрытие")};
  for(int i=0;i<9;i++){
   int y=23+22*i-(i==8);listRow(y,21,i==layerRow);
   bool active=i==8?heat::on:i==7?live:i==int(maps.style);
   d.drawCircle(23,y+10,5,active?accent:dim);if(active)d.fillCircle(23,y+10,3,accent);
   text(38,y+15,fit(names[i],208),i==layerRow?ink:dim);
   textRight(299,y+14,i==8?"C":i==7?"H":i>=3&&i<=5?(internet.hasYandex?"SD + Wi-Fi":"API"):i==6?"SD":"SD + Wi-Fi",active?accent:dim,small);
  }
  footer({{"OK",t("Select","Выбор")},{"BACK",t("Back","Назад")}});return;
 }
 panel(12,48,296,141,card,12);
 String state=maps.stage==Maps::Finished?t("Done","Готово"):maps.stage==Maps::Failed?(maps.error=="Wi-Fi"?t("Connect to Wi-Fi","Подключитесь к Wi-Fi"):maps.error):
  maps.stage==Maps::Cancel?t("Cancel","Отмена"):maps.stage==Maps::Query?"OpenStreetMap · Overpass":t("Saving to SD","Запись на SD");
 text(26,76,fit(state,263,bold),ink,bold);
 text(26,107,"z"+String(maps.area.first)+"–"+String(maps.area.last),dim);
 textRight(292,107,String(maps.completed)+" / "+String(maps.area.count),accent);
 panel(26,119,266,7,bg,3);
 if(maps.completed)panel(26,119,max(4,int(maps.completed*266/maps.area.count)),7,accent,3);
 text(26,160,fit(maps.working()?t("Back keeps downloading","Назад — продолжить в фоне"):t("Maps","Карты"),260),dim);
 if(maps.working())footer({{"DEL",t("Cancel","Отмена")},{"BACK",t("Back","Назад")}});
 else footer({{"OK",t("Back","Назад")}});
}

// The log is ordered newest first. Only observed hashes belong to a route.
// Unresolved or truncated segments break the polyline.
bool flying(){
 return live&&page==Map&&overlay==None&&!toolsOpen&&!mapPathShown&&gm::mode==gm::Closed&&scan.mode==LinkModel::Off&&!locked&&!wakeOnly&&mo::enabled()&&mo::mode==mo::Full&&
        packetlog::count()&&millis()-packetlog::at(0).at<3000;
}
void liveDraw(){
 if(!live)return;
 auto& d=g();uint32_t now=millis();
 for(int i=int(min(4u,packetlog::count()))-1;i>=0;i--){
  auto& e=packetlog::at(i);unsigned age=now-e.at;
  if(age>=3000)continue;
  uint16_t color=e.tx?warn:accent;
  Pixel last{};bool known=false;
  bool trace=e.type==packetlog::Trace;
  int hops=trace?min(8,int(min(e.hops,e.d.trace.hops))):packetlog::flood(e)&&e.hashSize?min(int(e.hops),int(sizeof e.path/e.hashSize)):0;
  auto point=[&](int index,bool valid,atlas::Point pos){
   if(!valid){known=false;return;}
   auto p=project(pos);
   if(known&&fabs(p.x-last.x)<128.0*(1UL<<maps.zoom)){
    pathSegment(last.x,last.y,p.x,p.y,true);
    float t=flying()?age*(hops+1)/2400.f-index+1:1;
    if(t>=0&&t<=1){
     int x=lround(last.x+(p.x-last.x)*t),y=lround(last.y+(p.y-last.y)*t);
     if(x>=0&&x<320&&y>=23&&y<219){d.fillCircle(x,y,5,bar);d.fillCircle(x,y,3,color);}
    }
   }
   if(p.x>=0&&p.x<320&&p.y>24&&p.y<216)d.drawCircle(p.x,p.y,5+(flying()?age/130%6:0),color);
   last=p;known=true;
  };
  if(e.type==packetlog::Advert&&e.d.advert.position&&abs(double(e.d.advert.lat))<=85051128&&abs(double(e.d.advert.lon))<=180000000)
   point(0,true,{e.d.advert.lat/1e6,e.d.advert.lon/1e6});
  else if(e.tx&&!e.hops&&hardware.gpsFix())point(0,true,{hardware.gps.location.lat(),hardware.gps.location.lng()});
  for(int j=0;j<hops;j++){
   const Peer* p=trace?(e.d.trace.hashSize==1?repeaterByHash(e.d.trace.hash+j,1):nullptr):repeaterByHash(e.path+j*e.hashSize,e.hashSize);
   point(j+1,mapPosition(p),p?atlas::Point{p->latitude,p->longitude}:atlas::Point{});
  }
  if(!e.tx&&hardware.gpsFix()&&hops==e.hops&&(packetlog::flood(e)||trace))
   point(hops+1,true,{hardware.gps.location.lat(),hardware.gps.location.lng()});
 }
 String msg="LIVE";
 if(packetlog::count()){
  auto& e=packetlog::at(0);msg+=String(e.tx?" ↑ ":" ↓ ")+packetlog::typeName(e.type)+" · "+String(e.hops);
  if(!e.tx)msg+=" · "+String(e.rssi)+" dBm";
 }
 int width=min(304,measure(msg,small)+18);
 bool animate=flying();
 const int top=heat::legendBottom();
 panel(8,top,width,animate?28:18,card,7);text(17,top+13,fit(msg,width-18,small),accent,small);
 // Schematic replay of the latest packet, independent of GPS availability.
 if(animate){
  const auto& e=packetlog::at(0);
  int steps=min(9,int(e.hops)+1),span=width-20;
  uint16_t color=e.tx?warn:accent;
  d.drawLine(18,top+22,18+span,top+22,dim);
  for(int j=0;j<=steps;j++)d.drawCircle(18+j*span/steps,top+22,2,dim);
  int dx=span*min(2400u,unsigned(now-e.at))/2400;
  d.fillCircle(18+dx,top+22,3,color);
 }
}
