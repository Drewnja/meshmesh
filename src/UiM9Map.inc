// North-up map. Keep tile coordinates, nodes and lines in one moving layer.
// The compass, controls and attribution stay fixed as the camera moves.
bool arrowKey(int key){return key==KeyLeft||key==KeyRight||key==KeyUp||key==KeyDown;}
bool mapPosition(const Peer* peer){
 return peer&&peer->position&&isfinite(peer->latitude)&&isfinite(peer->longitude)&&
        fabs(peer->latitude)<=85.05112878&&fabs(peer->longitude)<=180;
}
void centerOnPeer(const Peer& peer){
 maps.follow=false;
 maps.center(peer.latitude,peer.longitude);
}
// Map choices: active contacts and the catalogue on the SD card. Integer world positions keep thousands of nodes
// cheap and nodes at one place exactly equal.
nodebook::Spot peerSpot(const Peer& peer){
 auto* saved=nodebook::find(peer.id);
 return saved&&saved->positioned()?nodebook::spot(saved->lat/1e6,saved->lon/1e6):nodebook::spot(peer.latitude,peer.longitude);
}
template<class Visit>void eachPlace(bool repeaters,Visit visit){
 uint64_t unplaced[MAX_CONTACTS];unsigned hidden=0;
 for(unsigned i=0;i<meshRadio.peerCount;i++){
  const Peer& peer=meshRadio.peers[i];
  if(!mapPosition(&peer))unplaced[hidden++]=peer.id;
  else if(!repeaters||peer.type==2)visit(peer.id,peerSpot(peer));
 }
 // Active contacts come here a second time with the same place.
 for(unsigned i=0;i<nodebook::slots();i++){
  auto* place=nodebook::spotAt(i);if(!place)continue;
  auto* node=nodebook::at(i);if(repeaters&&node->type!=2)continue;
  uint64_t id=node->id();bool skip=false;
  for(unsigned j=0;j<hidden;j++)skip|=unplaced[j]==id;
  if(!skip)visit(id,*place);
 }
}
// Use screen bearings in the same wrapped Mercator space as the markers.
bool snapPeer(int key,bool repeaters,uint64_t& focus){
 const Peer* current=anyPeer(focus);
 bool directional=arrowKey(key)&&mapPosition(current);
 auto origin=directional?peerSpot(*current):nodebook::spot(maps.latitude,maps.longitude);
 uint64_t best=0;
 float bestScore=INFINITY;
 bool horizontal=key==KeyLeft||key==KeyRight;
 int sign=key==KeyLeft||key==KeyUp?-1:1;
 eachPlace(repeaters,[&](uint64_t id,nodebook::Spot at){
  if(directional&&id==focus)return;
  float dx=int32_t(at.x-origin.x),dy=float(int64_t(at.y)-int64_t(origin.y));
  float score=maps.haveCenter?hypotf(dx,dy):0;
  if(directional){
   float forward=(horizontal?dx:dy)*sign,across=horizontal?dy:dx;
   // Contacts at the same coordinates are still reachable in stable ID order.
   if(at.x==origin.x&&at.y==origin.y){
    if((sign>0&&id<focus)||(sign<0&&id>focus))return;
    score=0;
   }else{
    if(forward<=0)return;
    score*=1+fabsf(across)/forward;
   }
  }
  if(score<bestScore||(score==bestScore&&(directional&&sign<0?id>best:id<best))){best=id;bestScore=score;}
 });
 const Peer* found=best?anyPeer(best):nullptr;
 if(!found){if(!directional)focus=0;return false;}
 focus=best;centerOnPeer(*found);return true;
}
void toggleSnap(){
 snap=!snap;picked=0;
 if(snap&&!snapPeer(0,false,picked)){snap=false;notice(t("No nodes with a position","Нет узлов с координатами"),warn);}
}

void baseMap(){
 auto& d=g();
 double scale=256.0*(1UL<<maps.zoom);
 int left=int(floor((maps.longitude+180)/360*scale))-160;
 int top=int(floor(mercatorY(maps.latitude)*scale))-99;
 d.fillRect(0,21,320,199,rgb(0x101d29));
 for(int x=(-left)&31;x<320;x+=32)d.drawFastVLine(x,21,199,rgb(0x182b39));
 for(int y=21+((-top)&31);y<220;y+=32)d.drawFastHLine(0,y,320,rgb(0x182b39));
 maps.draw(0,21,320,199);
 if(maps.style==Maps::Night||maps.style==Maps::Mono){
  for(int i=21*320;i<220*320;i++){
   auto& c=d.getBuffer()[i];
   int v=((c>>11)*6+((c>>5)&63)*6+(c&31)*2)>>5;
   if(maps.style==Maps::Night){
    int l=24-v;
    c=(l<<11)|((l*2+5)<<5)|(l+5);
   }else c=(v<<11)|(v<<6)|v;
  }
 }
}
namespace heat {extern bool on;}
void mapNodes(uint64_t focus=0,bool repeaters=false){
 if(!maps.haveCenter)return;
 auto& d=g();
 auto visible=[](Pixel p){return p.x>=7&&p.y>=29&&p.x<=312&&p.y<=211;};
 const wardrive::Recent* pts=nullptr;
 unsigned count=wardrive::recent(pts);
 for(unsigned i=0;i<count&&!heat::on;i++){ // the coverage layer shows the same points
  const auto& item=pts[i];Pixel p=project({item.lat/1e6,item.lon/1e6});
  if(!visible(p))continue;
  bool ping=item.kind==wardrive::Ping;
  d.fillCircle(p.x,p.y,ping?4:2,bar);d.fillCircle(p.x,p.y,ping?3:1,snrColor(item.snr));
 }
 // Limit labels, never suppress the actual dots. The selection has its own tooltip.
 struct Label {int x,y,w;};
 Label labels[8];int used=0;
 const Peer* selected=anyPeer(focus);
 bool tooltip=mapPosition(selected);
 Pixel focusAt=tooltip?project({selected->latitude,selected->longitude}):Pixel{};
 auto label=[&](int x,int y,const char* title,uint16_t color){
  if(used>=8)return;
  String name=fit(title,76,small);
  int w=measure(name,small)+14,l=constrain(x-w/2,4,316-w),t=y-26;
  if(t<52)t=y+10;
  if(t>176)return;
  if(tooltip&&focusAt.y>=65&&focusAt.y<=211){
   int tooltipY=max(52,int(focusAt.y)-53);
   if(t<tooltipY+36&&t+15>tooltipY&&l<focusAt.x+116&&l+w>focusAt.x-116)return;
  }
  for(int j=0;j<used;j++){
   auto r=labels[j];if(abs(r.y-t)<18&&l<r.x+r.w+3&&l+w+3>r.x)return;
  }
  labels[used++]={l,t,w};
  panel(l,t,w,15,card,6);text(l+7,t+11,name,color,small);
 };
 // Saved nodes that are not active contacts: small hollow marks under the live ones, one for each 6 px cell.
 struct Mark {int16_t x,y;uint16_t slot;} marks[8];unsigned markCount=0,savedCount=0;
 {
  uint8_t cells[(54*34+7)/8]={};
  auto centre=nodebook::spot(maps.latitude,maps.longitude);
  float scale=256.f*(1UL<<maps.zoom)/4294967296.f;
  for(unsigned i=0;i<nodebook::slots();i++){
   auto* place=nodebook::spotAt(i);if(!place)continue;
   float px=160+int32_t(place->x-centre.x)*scale,py=120+float(int64_t(place->y)-int64_t(centre.y))*scale;
   if(!(px>=7&&px<=312&&py>=29&&py<=211))continue;
   int x=lroundf(px),y=lroundf(py),cell=y/6*54-4*54+x/6;
   if(cells[cell/8]&1<<cell%8)continue;
   auto* node=nodebook::at(i);
   if((repeaters&&node->type!=2)||peerOf(node->id()))continue;
   cells[cell/8]|=1<<cell%8;
   uint16_t color=typeColor(node->type);
   d.fillCircle(x,y,4,bar);d.drawCircle(x,y,3,color);d.drawPixel(x,y,color);
   if(savedCount++<8)marks[markCount++]={int16_t(x),int16_t(y),uint16_t(i)};
  }
 }
 if(tooltip&&savedNode(focus)&&visible(focusAt)){
  int x=lround(focusAt.x),y=lround(focusAt.y);
  d.fillCircle(x,y,6,bar);d.fillCircle(x,y,4,typeColor(selected->type));d.fillCircle(x,y,2,bar);
  d.drawCircle(x,y,8,ink);d.drawCircle(x,y,9,accent);
 }
 for(unsigned i=0;i<meshRadio.peerCount;i++){
  auto& node=meshRadio.peers[i];bool active=focus==node.id;
  if(!mapPosition(&node)||(repeaters&&node.type!=2))continue;
  Pixel p=project({node.latitude,node.longitude});if(!visible(p))continue;
  int x=lround(p.x),y=lround(p.y);
  uint16_t color=typeColor(node.type);
  d.fillCircle(x,y,6,bar);d.fillCircle(x,y,4,color);d.fillCircle(x,y,1,ink);
  if(active){d.drawCircle(x,y,8,ink);d.drawCircle(x,y,9,accent);continue;}
  label(x,y,node.name,ink);
 }
 // Names of saved nodes only while there are few of them in view.
 if(savedCount<=8)for(unsigned i=0;i<markCount;i++){
  auto* node=nodebook::at(marks[i].slot);
  if(node->id()!=focus)label(marks[i].x,marks[i].y,node->name,dim);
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
void mapTooltip(const Peer* peer,bool compact=false){
 if(!mapPosition(peer))return;
 auto p=project({peer->latitude,peer->longitude});
 if(p.x<7||p.x>312||p.y<65||p.y>211)return;
 String detail=typeText(peer->type)+" · "+pathText(*peer);
 if(auto* saved=savedNode(peer->id)){
  String age=savedAge(*saved);
  detail=typeText(peer->type)+" · "+t("saved","сохранён")+(age.length()?" · "+age:String());
 }
 if(peer->heard)detail+=" · "+String(int(peer->rssi))+" dBm";
 float metres,bearing;
 if(!compact&&distanceTo(*peer,metres,bearing))detail+=" · "+distanceText(metres,bearing);
 detail=fit(detail,210,small);
 String name=fit(peer->name,194,bold);
 int w=max(measure(detail,small),measure(name,bold)+16)+20;
 int x=constrain(int(p.x)-w/2,6,314-w),y=max(52,int(p.y)-53);
 auto& d=g();
 d.fillTriangle(p.x-5,y+35,p.x+5,y+35,p.x,y+42,cardHi);
 panel(x,y,w,36,cardHi,8);
 d.drawRoundRect(x,y,w,36,8,accent);
 icon(peer->type==2?IcTower:peer->type==3?IcRoom:IcPerson,x+12,y+12,6,typeColor(peer->type),cardHi);
 text(x+23,y+15,name,ink,bold);text(x+10,y+29,detail,dim,small);
}
// Source counts refer only to exact visible tiles. A stretched neighbouring
// zoom is a placeholder, and an SD copy of a network tile is not a second hit.
String tileTime(uint32_t ms){
 if(!ms)return "";
 return ms<1000?String(ms)+" ms":String(ms/1000.f,ms<10000?2:1)+" s";
}
void mapSources(){
 if(!maps.viewTiles)return;
 const unsigned counts[]={maps.ramTiles,maps.fromSdTiles,maps.netTiles};
 const uint16_t colors[]={violet,ok,info};
 const char* labels[]={"RAM","SD","Wi-Fi"};
 int sources=0;
 for(unsigned n:counts)if(n)++sources;
 if(!sources)return;
 // The space between the attribution and scale is 122 px at minimum.
 int width=0;
 String values[3];
 for(int i=0;i<3;i++)if(counts[i]){
  values[i]=String(labels[i])+" "+String(counts[i]);
  if(sources==1)values[i]+="/"+String(maps.viewTiles);
  width+=measure(values[i],small)+8;
 }
 String time=sources==1?tileTime(counts[1]?maps.lastSdMs:counts[2]?maps.lastNetMs:0):String();
 if(time.length())width+=measure(time,small)+8;
 width+=4;
 int x=166-width/2;
 panel(x,196,width,19,card,8);
 x+=6;
 for(int i=0;i<3;i++)if(counts[i]){
  text(x,209,values[i],colors[i],small);
  x+=measure(values[i],small)+8;
 }
 if(time.length())text(x,209,time,ink,small);
}
void mapHud(bool route=false){
 auto& d=g();
 if(maps.haveCenter)mo::camera::capture(maps.longitude/360,mercatorY(maps.latitude),maps.zoom,maps.visibleTiles);
 bool fix=hardware.gpsFix();
 String name=maps.style!=Maps::Standard?String(providerName()):maps.inArea()?maps.title:internet.online()?"OpenStreetMap":t("Offline map","Офлайн-карта");
 bool paused=maps.fetching&&(maps.waitingClock||maps.networkPaused);
 bool loading=maps.haveCenter&&maps.viewTiles&&(maps.waiting||maps.fetching||maps.sdReading);
 String progress;
 unsigned ready=maps.ramTiles+maps.fromSdTiles+maps.netTiles;
 if(loading){
  if(maps.sdReading)progress="SD";
  if(maps.fetching){
   if(maps.sdReading)progress+="+";
   progress+=maps.waitingClock?"NTP":maps.networkPaused?"Wi-Fi II":"Wi-Fi";
  }
  if(progress.length())progress+=" ";
  progress+=String(ready)+"/"+String(maps.viewTiles);
 }
 int pw=loading?measure(progress,small)+28:0;
 name=fit(name,loading?min(119,138-pw):119,bold);int w=measure(name,bold)+54;
 panel(7,28,w,23,card,11);
 text(16,44,name,ink,bold);d.drawFastVLine(w-21,34,11,line);
 textRight(w-1,43,"z"+String(maps.zoom),accent,small);
 if(loading){
  int x=w+12;
  panel(x,28,pw,23,card,10);
  uint16_t color=maps.fetching?info:maps.sdReading?ok:accent;
  if(paused&&!maps.sdReading)text(x+9,43,"!",warn,small);
  else spinner(x+11,39,5,color,card);
  text(x+20,41,progress,ink,small);
  d.drawFastHLine(x+20,45,pw-28,line);
  if(ready)d.drawFastHLine(x+20,45,(pw-28)*min(ready,unsigned(maps.viewTiles))/maps.viewTiles,color);
 }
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
  mapSources();
  if((!maps.visibleTiles&&!loading)||(paused&&!maps.sdReading)){
   String state=internet.online()&&internet.error.length()?String("Wi-Fi · ")+internet.error:t("This zoom is not downloaded","Этот масштаб не загружен");
   if(maps.waitingClock)state=t("Clock not set","Время не установлено");
   else if(maps.isYandex()&&!internet.hasYandex)state=t("API key required","Нужен ключ API");
   state=fit(state,194,small);panel(7,173,measure(state,small)+16,18,card,8);
   text(15,185,state,warn,small);
  }
 }
 panel(7,196,98,19,card,8);text(14,209,maps.isYandex()?"© Яндекс":"© OpenStreetMap",dim,small);
}
void mapTools(){
 auto& d=g();
 const Icon icons[]={IcRadio,IcMesh,IcPin,IcFolder,IcWifi,IcPerson,IcFolder,IcScreen,IcTower,IcPulse};
 const char* keys[]={"A","G","S","L","W","P","D","V","C","F"};
 String names[]={"A–B · "+t("Link","Связь"),t("Group map","Общая карта"),t("Save view","Сохранить вид"),t("Maps","Карты"),"Wi-Fi",snap?t("Pan map","Двигать карту"):t("Snap to nodes","Выбор узлов"),t("Download","Скачать"),t("Layers","Слои"),heat::on?t("Hide coverage","Скрыть покрытие"):t("Coverage","Покрытие"),t("Repeater","Ретранслятор")};
 for(int i=21*320;i<220*320;i++)d.getBuffer()[i]=motion::half(d.getBuffer()[i]);
 mo::dialogAt(7,43,306,173,13);panel(7,43,306,173,bg,13);
 d.fillRoundRect(143,49,34,3,2,faint);
 text(19,68,fit(t("Map","Карта"),72,bold),ink,bold);
 if(maps.lastSdMs)text(98,68,"SD "+tileTime(maps.lastSdMs),ok,small);
 if(maps.lastNetMs)text(164,68,"Wi-Fi "+tileTime(maps.lastNetMs),info,small);
 textRight(299,68,"SD "+String(maps.sdTiles)+"/"+String(maps.viewTiles),maps.sdTiles&&maps.sdTiles==maps.viewTiles?accent:dim,small);
 for(int i=0;i<10;i++){
  int x=14+(i%2)*148,y=74+i/2*28;bool active=i==groupRow;
  uint16_t fill=active?cardHi:card;
  panel(x,y,144,26,fill,9);
  if(active){d.drawRoundRect(x,y,144,26,9,accent);focusCard(x,y,144,26,9);}
  icon(icons[i],x+15,y+13,6,active?accent:dim,fill);
  text(x+29,y+17,fit(names[i],94),active?ink:dim);
  textRight(x+136,y+16,keys[i],accent,small);
 }
 footer({{"OK",t("Open","Открыть")},{"<>",t("Select","Выбор")},{"BACK",t("Back","Назад")}});
}
