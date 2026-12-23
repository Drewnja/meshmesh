// M9 keyboard views of the shared map tools and the daily edition.
namespace field {
enum {PaperFeeds,PaperToggle,PaperStory};
#include "UiGazetteModel.inc"
#include "UiLinkScan.inc"
namespace gm {int pageSize(){return 4;}}
#include "UiGroupModel.inc"
#if MM_M9_EXTERNAL_OBJECTS
LinkModel& scan=m9Storage<LinkModel>();
#else
LinkModel scan;
#endif
int paperRow=0,groupRow=0,antenna=1;
bool toolsOpen=false;
uint64_t picked=0;
bool snap=false;
void downloadMenu();
void layerMenu();

void paperDraw(){
 using namespace gazette;
 if(choosing){
  int first=max(0,paperRow-5);
  for(int i=first;i<int(meshRadio.channelCount)&&i<first+6;i++){
   auto id=meshRadio.channelList[i].id;
   int y=26+32*(i-first);
   listRow(y,30,i==paperRow);
   text(22,y+20,fit(nameOf(id),210),ink);
   textRight(296,y+20,flag(enabled(id)),enabled(id)?accent:dim);
  }
  footer({{"OK",t("Select","Выбор")},{"BACK",t("Back","Назад")}});
  return;
 }
 const Issue& issue=age?archive:today;
 char date[24]="";
 if(issue.day){time_t noon=time_t(issue.day)*86400+43200;strftime(date,sizeof date,"%d.%m.%Y",gmtime(&noon));}
 text(12,40,issue.day?String(date):t("Clock not set","Время не установлено"),dim,small);
 textRight(307,40,failed?t("Save failed","Ошибка сохранения"):paperRow==3?t("Network","Сеть"):t("Headlines","Главное"),accent,bold);
 memcpy(shown,issue.stories,sizeof shown);
 for(auto& story:shown)if(!enabled(story.channel))story={};
 if(paperRow==3){
  uint16_t peak=1;
  for(auto h:issue.hours)peak=max(peak,h);
  for(int i=0;i<24;i++){
   int h=1+65*issue.hours[i]/peak;
   g().fillRoundRect(16+i*12,120-h,9,h,2,accent);
  }
  text(16,136,"00           06           12           18",dim,small);
  text(16,156,"RX · "+String(issue.repeaters)+"   +"+String(issue.fresh),ink,bold);
  if(issue.champion[0])text(16,178,fit(String(issue.cup)+" · "+issue.champion,284),ink);
  if(issue.petName[0])text(16,199,fit(String(issue.petName)+" · "+String(issue.health)+"%",284),accent);
 }else for(int i=0;i<3;i++){
  int y=47+i*56;auto& story=shown[i];
  listRow(y,54,i==paperRow);
  text(18,y+15,fit(i==2?t("Calendar","Афиша"):story.channel?nameOf(story.channel)+" · "+story.author:"—",225,small),accent,small);
  if(story.channel)textRight(300,y+15,timeText(story.stamp),dim,small);
  String lines[2];int n=wrap(story.channel?String(story.text):t("No posts yet","Пока нет публикаций"),lines,2,280);
  for(int j=0;j<n;j++)text(18,y+32+j*14,lines[j],story.channel?ink:faint);
 }
 footer({{"<>",t("Daily paper","Газета дня")},{"OK",t("Open","Открыть")},{"C",t("Channels","Каналы")}});
}
bool paperKey(int k){
 using namespace gazette;
 if(k==KeyBack&&choosing){choosing=false;paperRow=0;return true;}
 if(k=='c'||k=='C'){paperRow=0;choosing=!choosing;return true;}
 int n=choosing?int(meshRadio.channelCount):4;
 if(k==KeyUp||k==KeyDown){if(n)paperRow=(paperRow+n+(k==KeyUp?-1:1))%n;return true;}
 if(k==Enter){
  if(choosing){if(paperRow<n)tap(PaperToggle,paperRow);}
  else if(paperRow<3&&shown[paperRow].channel)tap(PaperStory,paperRow);
  else {choosing=true;paperRow=0;}
  return true;
 }
 return key(k);
}
struct Pixel {double x,y;};
Pixel project(atlas::Point p){
 double scale=256.0*(1UL<<maps.zoom);
 return {160+remainder(p.lon-maps.longitude,360.)/360*scale,120+(mercatorY(p.lat)-mercatorY(maps.latitude))*scale};
}
void pin(Pixel p,const String& title,uint16_t color){
 if(p.x<6||p.x>313||p.y<30||p.y>205)return;
 int w=measure(title,small)+10,x=constrain(int(p.x)-w/2,1,319-w);
 panel(x,p.y-17,w,15,bar,5);text(x+5,p.y-6,title,color,small);
 g().fillCircle(p.x,p.y,3,color);
}
void plot(const groupmap::Object& o,bool sketch){
 if(!o.count||o.kind==groupmap::Removed)return;
 Pixel first{},prev{};
 for(int i=0;i<o.count;i++){
  auto pt=project({o.p[i].lat/1e5,o.p[i].lon/1e5});
  if(i==0)first=pt;
  else if(abs(pt.x-prev.x)<128.0*(1UL<<maps.zoom))pathSegment(prev.x,prev.y,pt.x,pt.y,sketch);
  prev=pt;
 }
 if(o.kind==groupmap::Zone&&o.count>2&&abs(prev.x-first.x)<128.0*(1UL<<maps.zoom))pathSegment(prev.x,prev.y,first.x,first.y,sketch);
 pin(first,fit(o.label[0]?String(o.label):gm::title(o.kind),110,small),sketch?warn:accent);
}
void profile(){
 auto& d=g();auto link=atlas::Path(scan.a,scan.b);
 String summary=String(link.length/1000,2)+t(" km"," км")+" · "+String(scan.mhz,2)+" MHz";
 if(link.length>0&&scan.mhz>0)summary+=" · FSPL "+String(atlas::fspl(link.length,scan.mhz),1)+" dB";
 text(11,39,fit(summary,298,small),dim,small);
 if(scan.mode!=LinkModel::Ready){
  textCenter(160,115,scan.mode==LinkModel::Running?(maps.terrainBusy?t("Downloading terrain","Загрузка высот"):t("Reading map from SD...","Чтение карты с SD...")):
    scan.mode==LinkModel::Range?"A–B · 100"+t(" m"," м")+" – 50"+t(" km"," км"):(internet.online()?t("Elevation unavailable","Нет данных высот"):t("Connect to Wi-Fi","Подключитесь к Wi-Fi")),ink);
  if(scan.mode==LinkModel::Running)spinner(160,82,8,accent,bg);
  footer({{"A","A"},{"B","B"},{"BACK",t("Back","Назад")}});
  return;
 }
 auto verdict=scan.result.verdict();
 text(11,56,fit(t("Prediction","Прогноз")+" · "+(verdict==atlas::Clear?t("Line of sight","Прямая видимость"):
  verdict==atlas::Blocked?t("Blocked","Перекрыто"):t("Partially obstructed","Частично перекрыто")),300,bold),verdict==atlas::Clear?ok:warn,bold);
 float lo=INFINITY,hi=-INFINITY;
 for(auto s:scan.profile){lo=min(lo,min(s.terrain,s.line-s.radius));hi=max(hi,max(s.terrain,s.line+s.radius));}
 auto y=[&](float v){return 121-int(56*(v-lo)/max(1.f,hi-lo));};
 for(int i=0;i<=scan.N;i++){
  auto s=scan.profile[i];int x=31+i;
  d.drawFastVLine(x,y(s.terrain),123-y(s.terrain),cardHi);
  d.drawPixel(x,y(s.terrain),dim);
  d.drawPixel(x,y(s.line),accent);
  if(i%4<2)for(int sign:{-1,1})d.drawPixel(x,y(s.line+sign*s.radius),warn);
 }
 if(scan.result.los<=0){
  int i=scan.result.worst;
  d.drawCircle(31+i,y(scan.profile[i].terrain),3,bad);
 }
 const wardrive::Recent* points;unsigned n=wardrive::recent(points),hits=0;
 for(unsigned i=0;i<n;i++){
  auto& pt=points[i];if(pt.kind!=wardrive::Rx)continue;
  atlas::Path rx(scan.a,{pt.lat/1e6,pt.lon/1e6});
  double rad=(rx.bearing-link.bearing)*atlas::Rad,x=rx.length*cos(rad);
  if(x>=0&&x<=link.length&&abs(rx.length*sin(rad))<=100){d.fillCircle(31+int(256*x/link.length),126,2,info);hits++;}
 }
 text(10,141,t("Measured","Замеры")+" RX ±100 m · "+String(hits),info,small);
 textRight(310,141,"LOS "+String(scan.result.los,1)+" m · F1 60%",dim,small);
 for(int i=0;i<scan.count;i++){
  auto s=scan.best[i];text(10+i*102,159,String(i+1)+"  "+String(s.metres)+"m "+String(s.degrees)+"°",ink,small);
  text(10+i*102,172,String(s.score,1)+" m",dim,small);
 }
 for(int i=1;i<=2;i++)text(12+(i-1)*100,193,String(i==1?"A ":"B ")+String(i==1?scan.ha:scan.hb)+" m",antenna==i?accent:dim,bold);
 textRight(310,193,"© Mapzen",faint,small);
 text(10,211,fit(t("No trees/buildings. RSSI gives no range/bearing.","Без леса и зданий. RSSI не даёт дальность и азимут."),302,small),dim,small);
 footer({{"<>","A/B"},{"I/O","m"},{"OK",t("Map","Карта")},{"BACK",t("Back","Назад")}});
}
int groupCount=0;
void groupDraw(){
 using namespace gm;
 text(14,42,fit(t("Group map","Общая карта")+" · "+nameOf(channel),295,bold),accent,bold);
 groupCount=0;
 if(mode==Overview){
  int total=0;
  if(data)for(unsigned i=0;i<data->size;i++){
   auto& o=data->items[i];if(o.channel!=channel||o.kind==Removed||total++<offset)continue;
   if(groupCount==pageSize())continue;
   int y=51+groupCount*40;
   rows[groupCount]=o.id;listRow(y,38,groupRow==groupCount);
   text(18,y+16,fit(o.label[0]?String(o.label):title(o.kind),210,bold),ink,bold);
   text(18,y+31,title(o.kind)+" · "+String(o.count),dim,small);
   textRight(300,y+23,timeText(o.stamp),dim,small);groupCount++;
  }
  if(groupRow>=groupCount)groupRow=0;
  if(!groupCount&&offset){offset=0;dirty=true;}
  if(!groupCount)textCenter(160,122,t("Add","Добавить")+"  +",dim);
  footer({{"<>",t("Channel","Канал")},{"+",t("Add","Добавить")},{"S",t("Sync","Сверить")},{"N",t("Next","Далее")}});
 }else if(mode==Picker){
  for(int i=0;i<8;i++){
   int x=10+i%2*151,y=52+i/2*40;
   panel(x,y,147,36,i==groupRow?cardHi:card,7);
   if(i==groupRow){g().drawRoundRect(x,y,147,36,7,accent);focusCard(x,y,147,36,7);}
   text(x+12,y+23,title(i),i==groupRow?accent:ink);
  }
  footer({{"OK",t("Select","Выбор")},{"BACK",t("Back","Назад")}});
 }else{
  panel(10,53,300,150,card,11);
  text(23,80,title(draft.kind)+" · "+String(draft.count),accent,bold);
  text(23,105,fit(draft.label[0]?String(draft.label):nameOf(draft.channel),268,bold),ink,bold);
  text(23,128,String(draft.p[0].lat/1e5,5)+", "+String(draft.p[0].lon/1e5,5),dim);
  text(23,150,(draft.stamp?timeText(draft.stamp)+"  ·  ":String())+"24"+t(" h"," ч"),dim);
  if(mode==Confirm){text(23,185,t("Remove","Удалить")+"?",bad,bold);footer({{"OK",t("Remove","Удалить")},{"BACK",t("Cancel","Отмена")}});}
  else if(mode==Review)footer({{"N",t("Name","Название")},{"OK",t("Send","Отправить")},{"BACK",t("Edit","Изменить")}});
  else footer({{"OK",t("Map","Карта")},{"E",t("Edit","Изменить")},{"DEL",t("Remove","Удалить")},{"BACK",t("Back","Назад")}});
 }
}
String providerName();
#include "UiM9Map.inc"
#include "UiM9Heat.inc"
#include "UiM9Layers.inc"
#include "UiM9Trace.inc"
void mapDraw(){
 if(overlay!=None){overlayDraw();return;}
 if(mapPathShown){
  mo::cur.mapScene=m9RouteMapVisible()?2:1;
  if(m9RouteMapVisible()){
   baseMap();drawMapPathLines();drawMapPathStops();
   mapHud(true);
  }
  m9RouteDraw();return;
 }
 if(gm::mode!=gm::Closed&&gm::mode!=gm::Drawing){mo::cur.mapScene=10+gm::mode;groupDraw();return;}
 if(scan.mode>=LinkModel::Running&&!scan.overlay){mo::cur.mapScene=20;profile();return;}
 baseMap();heat::draw();mapNodes(picked);
 if(gm::index()<0&&meshRadio.channelCount)gm::channel=meshRadio.channelList[0].id;
 if(groupmap::data)for(unsigned i=0;i<groupmap::data->size;i++){
  auto& o=groupmap::data->items[i];
  if(o.channel==gm::channel&&(gm::mode!=gm::Drawing||gm::draft.id!=o.id))plot(o,false);
 }
 if(gm::mode==gm::Drawing){
  plot(gm::draft,true);mapHud();
  footer({{"OK",t("Add","Добавить")},{"DEL",t("Undo point","Убрать точку")},{"D",t("Done","Готово")}});return;
 }
 if(scan.mode!=LinkModel::Off){
  if(scan.mode!=LinkModel::PickA)pin(project(scan.a),"A",accent);
  if(scan.overlay){
   auto a=project(scan.a),b=project(scan.b);pathSegment(a.x,a.y,b.x,b.y,true);pin(b,"B",accent);
   for(int i=0;i<scan.count;i++)pin(project(atlas::step(scan.a,scan.best[i].metres,scan.best[i].degrees)),String(i+1),warn);
  }
  mapHud();
  footer({{"P",t("Nodes","Узлы")},{"OK",scan.overlay?t("Prediction","Прогноз"):scan.mode==LinkModel::PickA?"A":"B"},{"<>",t("Pan","Сдвиг")},{"BACK",t("Back","Назад")}});return;
 }
 mapHud();
 if(toolsOpen){mapTools();return;}
 heat::legend();liveDraw();
 if(snap)mapTooltip(anyPeer(picked));
 footer({{"<>",snap?t("Nodes","Узлы"):t("Pan","Сдвиг")},{"M",t("Menu","Меню")},{"OK",snap?t("Details","Карточка"):t("To GPS","К GPS")},{"P",snap?t("Pan","Сдвиг"):t("Snap","К узлам")}});

}
bool groupKey(int k){
 using namespace gm;
 if(k==KeyBack){action(mode==Overview?Close:mode==Confirm?ReturnDetail:mode==Review?Resume:Open);groupRow=0;return true;}
 if(mode==Drawing){
  if(k==Enter){
   if(!groupmap::append(draft,{int32_t(lround(maps.latitude*1e5)),int32_t(lround(maps.longitude*1e5))}))notice(t("Zoom","Масштаб")+" +",warn);
   else if(draft.kind<groupmap::Route)action(Finish);
  }else if(k=='d'){if(draft.count>=(draft.kind==groupmap::Zone?3:2))action(Finish);}
  else if(k==Erase)action(Undo);
  else return false;
 }else if(mode==Overview){
  if(k==KeyLeft||k==KeyRight){action(Cycle);groupRow=0;}
  if(k=='+'||k=='='||(!groupCount&&k==Enter)){action(Add);groupRow=0;}
  else if(k=='s')action(Sync);
  else if(k=='n'){action(More);groupRow=0;}
  else if(groupCount&&k==Enter&&groupRow<groupCount)action(Row+groupRow);
  else if(groupCount&&(k==KeyUp||k==KeyDown))groupRow=(groupRow+groupCount+(k==KeyDown?1:-1))%groupCount;
 }else if(mode==Picker){
  if(k==Enter)action(Choose+groupRow);
  else if(k==KeyUp||k==KeyDown)groupRow=(groupRow+(k==KeyUp?6:2))%8;
  else if(k==KeyLeft||k==KeyRight)groupRow^=1;
 }else if(mode==Review){
  if(k==Enter){action(Send);groupRow=0;}
  if(k=='n')action(Name);
 }else if(mode==Confirm){if(k==Enter){action(EraseObject);groupRow=0;}}
 else if(k==Enter)action(Show);
 else if(k=='e')action(Modify);
 else if(k==Erase)action(Delete);
 return true;
}
bool mapKey(int k){
 if(k==KeyHome||k==KeyMsg||k==KeySet||k==KeyMap)return false;
 if(k>='A'&&k<='Z')k+=32;
 if(overlayKey(k))return true;
 if(mapPathShown&&m9RouteKey(k))return true;
 // Physical I and O are printed with minus and plus on the M9 keyboard.
 if(k=='i'||k=='o'){
  int delta=k=='i'?-1:1;
  if(toolsOpen)return true;
  if(scan.mode>=LinkModel::Running&&!scan.overlay)scan.adjust(delta*antenna);
  else if(gm::mode==gm::Closed||gm::mode==gm::Drawing)maps.changeZoom(delta);
  return true;
 }
 if(mapPathShown){
  if(k=='w'){change(Network);return true;}
  return false;
 }
 if(toolsOpen){
  if(k==KeyBack||k=='m'){toolsOpen=false;return true;}
  if(k==KeyDown||k==KeyUp)groupRow=(groupRow+(k==KeyUp?8:2))%10;
  if(k==KeyLeft||k==KeyRight)groupRow^=1;
  const char* shortcuts="agslwpdvcf";
  for(int i=0;i<10;i++)if(k==shortcuts[i]){groupRow=i;k=Enter;break;}
  if(k!=Enter)return true;
  toolsOpen=false;
  if(groupRow==9){heat::openChoice();overlay=Choice;return true;}
  if(groupRow==8){heat::toggle();return true;}
  if(groupRow==7){layerMenu();return true;}
  if(groupRow==6){downloadMenu();return true;}
  if(groupRow==5){toggleSnap();return true;}
  if(groupRow==4){change(Network);return true;}
  if(groupRow==3){change(Library);return true;}
  if(groupRow==2){bool saved=maps.savePaperView(t("Map","Карта"));notice(saved?t("Done","Готово"):t("Save failed","Ошибка сохранения"),saved?ok:warn);return true;}
  k=groupRow?'g':'a';
 }
 if(gm::mode!=gm::Closed)return groupKey(k);
 if(scan.mode!=LinkModel::Off){
  if(k=='p'&&(scan.mode<LinkModel::Running||scan.overlay)){
   bool after=!picked;
   for(int pass=0;pass<2;pass++,after=true)for(unsigned i=0;i<meshRadio.peerCount;i++){
    const Peer& peer=meshRadio.peers[i];
    if(after&&mapPosition(&peer)){picked=peer.id;centerOnPeer(peer);return true;}
    if(peer.id==picked)after=true;
   }
   notice(t("No nodes with a position","Нет узлов с координатами"),warn);return true;
  }
  if(arrowKey(k))picked=0;
  if(k==KeyBack){if(scan.overlay)scan.overlay=false;else scan.close();return true;}
  if(k=='a'||k=='b'){scan.overlay=false;scan.mode=k=='a'?LinkModel::PickA:LinkModel::PickB;maps.follow=false;return true;}
  if(scan.mode>=LinkModel::Running&&!scan.overlay){
   if(k==KeyLeft||k==KeyRight)antenna=3-antenna;
   if(k=='+'||k=='='||k=='-')scan.adjust(k=='-'?-antenna:antenna);
   if(k==Enter&&scan.mode==LinkModel::Ready){scan.overlay=true;maps.follow=false;maps.center(scan.a.lat,scan.a.lon);
    int z=Maps::MaxZoom;
    while(z>Maps::MinZoom&&300*(256.0*(1UL<<z))>75*40075016.686*cos(scan.a.lat*atlas::Rad))--z;
    maps.changeZoom(z-maps.zoom);}
   return true;
  }
  if(k!=Enter)return false;
  if(scan.overlay)scan.overlay=false;
  else if(maps.haveCenter){
   atlas::Point p{maps.latitude,maps.longitude};
   if(scan.mode==LinkModel::PickA){scan.a=p;scan.mode=LinkModel::PickB;}
   else{scan.b=p;scan.start();}
  }
  return true;
 }
 if(k=='h'){live=!live;notice("Live Map · "+(live?t("On","Вкл"):t("Off","Выкл")),accent);return true;}
 if(k=='c'){heat::toggle();return true;}
 if(k=='f'){heat::openChoice();overlay=Choice;return true;}
 if(k=='d'){downloadMenu();return true;}
 if(k=='v'){layerMenu();return true;}
 if(k=='p'){toggleSnap();return true;}
 if(k==' '){snap=false;picked=0;k=Enter;}
 if(snap&&arrowKey(k)){snapPeer(k,false,picked);return true;}
 if(snap&&k==Enter){
  if(!mapPosition(anyPeer(picked)))snapPeer(0,false,picked);
  if(picked){focusNode=picked;change(Node);}
  return true;
 }
 if(k==Enter){maps.follow=true;if(hardware.gpsFix())maps.center(hardware.gps.location.lat(),hardware.gps.location.lng());else notice(t("Waiting for GPS fix","Ожидание GPS-позиции"),warn);return true;}
 if(k=='w'){change(Network);return true;}
 if(k=='s'){bool saved=maps.savePaperView(t("Map","Карта"));notice(saved?t("Done","Готово"):t("Save failed","Ошибка сохранения"),saved?ok:warn);return true;}
 if(k=='m'){toolsOpen=true;groupRow=0;return true;}
 if(k=='a'){snap=false;picked=0;scan.open();maps.follow=false;return true;}
 if(k=='g'){snap=false;picked=0;gm::action(gm::Open);groupRow=0;return true;}
 return false;
}
void tick(uint32_t now){
 static bool wasViewing=false;
 bool viewing=page==Map||page==TraceView;
 if(wasViewing&&!viewing)maps.leaveView();
 wasViewing=viewing;
 // Nodes read from the SD card appear on an open map or list.
 static unsigned known=0;static uint32_t shownAt=0;
 if(known!=nodebook::count()&&(viewing||page==Nodes)&&now-shownAt>=1000){known=nodebook::count();shownAt=now;dirty=true;}
 gazette::tick(now);heat::tick(now);
 if(page==Map)scan.tick();
 else{
  overlay=None;
  if(scan.mode!=LinkModel::Off)scan.close();
  if(page!=Node&&page!=Remote&&page!=TraceView){picked=0;snap=false;}
  toolsOpen=false;gm::mode=gm::Closed;
 }
}
}
