// The M9 route workspace. The builder and the flood result share the map projection,
// but discovery keeps the two observed paths separate from a manually planned trace.
namespace traceui {
constexpr unsigned ChainMax=remote::TraceChainMax;
uint64_t chain[ChainMax]={},focus=0,destination=0;
unsigned count=0,resultRow=0;
bool editingRoute=true,review=false,sentTrace=false,fitPending=false,fromBuilder=false;

String title(){return destination?t("Discover path","Поиск пути"):t("Trace Path","Трассировка");}

void open(uint64_t id=0){
 destination=id;resultRow=0;review=false;fromBuilder=false;
 if(id){
  fitPending=remote::discovery.id==id&&remote::discovery.state==remote::Done;
  if(auto* peer=anyPeer(id);mapPosition(peer))centerOnPeer(*peer);
 }else{
  editingRoute=true;
  if(!mapPosition(anyPeer(focus)))snapPeer(0,true,focus);
  else centerOnPeer(*anyPeer(focus));
 }
}

struct Stop {
 double lat=0,lon=0;
 const Peer* peer=nullptr;
 const uint8_t* hash=nullptr;
 uint8_t size=0;
 bool own=false,located=false,ambiguous=false;
};
Stop node(const Peer* peer){
 Stop stop;stop.peer=peer;
 if(mapPosition(peer)){stop.located=true;stop.lat=peer->latitude;stop.lon=peer->longitude;}
 return stop;
}
Stop own(){
 Stop stop;stop.own=true;stop.located=hardware.gpsFix();
 if(stop.located){stop.lat=hardware.gps.location.lat();stop.lon=hardware.gps.location.lng();
  stop.located=isfinite(stop.lat)&&isfinite(stop.lon)&&fabs(stop.lat)<=85.05112878&&fabs(stop.lon)<=180;}
 return stop;
}
struct Bounds {
 double ref=0,minX=0,maxX=0,minY=1,maxY=0;
 bool empty=true;
 void add(const Stop& stop){
  if(!stop.located)return;
  if(empty){ref=stop.lon;empty=false;}
  double x=remainder(stop.lon-ref,360.),y=mercatorY(stop.lat);
  minX=min(minX,x);maxX=max(maxX,x);minY=min(minY,y);maxY=max(maxY,y);
 }
 void show()const{
  if(empty)return;
  maps.follow=false;
  maps.center(atan(sinh(M_PI*(1-minY-maxY)))*180/M_PI,remainder(ref+(minX+maxX)/2,360.));
  int z=15;
  while(z>Maps::MinZoom&&((maxX-minX)/360*256*(1UL<<z)>269||(maxY-minY)*256*(1UL<<z)>110))--z;
  maps.changeZoom(z-maps.zoom);
  maps.pan(0,5);
 }
};
String stopName(const Stop& stop){
 if(stop.own)return t("This device","Это устройство");
 if(stop.peer)return stop.peer->name;
 if(!stop.hash)return t("Contact missing","Контакт удалён");
 char hash[9]={};
 for(unsigned i=0;i<stop.size;i++)snprintf(hash+2*i,3,"%02X",stop.hash[i]);
 return String(hash)+" · "+(stop.ambiguous?t("several matches","несколько совпадений"):t("unknown","неизвестен"));
}
void drawLeg(const Stop& from,const Stop& to,bool gap,uint16_t hue){
 if(!from.located||!to.located)return;
 auto p=project({from.lat,from.lon}),q=project({to.lat,to.lon});
 if(fabs(q.x-p.x)>128.0*(1UL<<maps.zoom))return; // do not draw across the side of the wrapped world
 pathSegment(p.x,p.y,q.x,q.y,gap,hue);
}
void marker(const Stop& stop,int number,uint16_t hue,bool active){
 if(!stop.located)return;
 auto p=project({stop.lat,stop.lon});
 if(p.x<12||p.x>307||p.y<53||p.y>174)return;
 int x=lround(p.x),y=lround(p.y);
 g().fillCircle(x,y,9,bar);
 g().fillCircle(x,y,7,hue);
 if(active)g().drawCircle(x,y,11,ink);
 if(number)textCenter(x,y+4,String(number),bg,small);
 else g().fillCircle(x,y,2,ink);
}
void statusPanel(const String& label,const String& value,uint16_t color){
 panel(7,178,306,39,card,9);
 text(16,193,fit(label,288,bold),ink,bold);
 text(16,208,fit(value,288,small),color,small);
}

// Trace supports 1-, 2- and 4-byte hashes. Use the smallest width that identifies
// each selected repeater among all known repeaters and rooms, or among the active
// contacts when a long route has no room for that.
void fitManual();
bool sendTrace(){
 const Peer* route[ChainMax];
 for(unsigned i=0;i<count;i++){
  route[i]=anyPeer(chain[i]);
  if(!route[i]||route[i]->type!=2)return false;
 }
 if(!count)return false;
 for(bool all:{true,false})for(uint8_t size:{1,2,4}){
  bool unique=true;
  for(unsigned i=0;i<count&&unique&&all;i++){
   unsigned same=nodebook::match(route[i]->publicKey,size);
   unique=same<=(nodebook::find(route[i]->id)?1u:0u);
  }
  for(unsigned i=0;i<count&&unique;i++)for(unsigned j=0;j<meshRadio.peerCount;j++){
   const auto& candidate=meshRadio.peers[j];
   if(candidate.id!=chain[i]&&(candidate.type==2||candidate.type==3)&&!memcmp(route[i]->publicKey,candidate.publicKey,size)){unique=false;break;}
  }
  if(!unique)continue;
  uint8_t hashes[(2*ChainMax-1)*4],hops=2*count-1;
  for(unsigned i=0;i<hops;i++)memcpy(hashes+i*size,route[i<count?i:hops-1-i]->publicKey,size);
  if(!remote::traceRoute(hashes,hops,size))continue;
  sentTrace=true;editingRoute=false;review=false;resultRow=0;
  fitManual();
  return true;
 }
 return false;
}
void centerStop(const Stop& stop){
 if(!stop.located)return;
 maps.follow=false;
 maps.center(stop.lat,stop.lon);
}
void fitManual(){
 Bounds bounds;
 bounds.add(own());
 for(unsigned i=0;i<count;i++)bounds.add(node(anyPeer(chain[i])));
 bounds.show();
}
// The last SNR sample belongs to this receiver, after the mirrored return leg.
Stop manualStop(){
 const auto& trace=remote::manualTrace;
 if(!count||trace.hops!=2*count-1||resultRow>trace.hops)return {};
 if(resultRow==trace.hops)return own();
 unsigned index=resultRow<count?resultRow:trace.hops-1-resultRow;
 return node(anyPeer(chain[index]));
}
void drawManual(){
 const auto& trace=remote::manualTrace;
 auto state=sentTrace?trace.state:remote::Idle;
 bool inspecting=review&&state==remote::Done&&count&&trace.hops==2*count-1&&trace.hops<sizeof trace.snr;
 if(inspecting)resultRow=min(resultRow,unsigned(trace.hops));
 Stop stop=inspecting?manualStop():Stop{};
 baseMap();mapNodes(editingRoute?focus:0,true);
 Stop previous=own();
 for(unsigned i=0;i<count;i++){
  Stop next=node(anyPeer(chain[i]));
  drawLeg(previous,next,state!=remote::Done,mapRoute);
  previous=next;
 }
 for(unsigned i=0;i<count;i++)marker(node(anyPeer(chain[i])),i+1,mapRoute,editingRoute&&chain[i]==focus);
 if(inspecting)marker(stop,stop.own?0:resultRow<count?resultRow+1:trace.hops-resultRow,mapRoute,true);
 mapHud(true);
 if(inspecting){
  String leg=resultRow<count?t("Out","Туда"):t("Back","Обратно");
  statusPanel(leg+" · "+String(resultRow+1)+"/"+String(trace.hops+1)+" · "+stopName(stop),
              "SNR "+String(trace.snr[resultRow]/4.0f,2)+" dB · "+String(trace.elapsed)+" ms",ok);
  footer({{"<>",t("Hops","Переходы")},{"H",t("Map","Карта")},{"BACK",t("Back","Назад")}});
  return;
 }
 if(editingRoute)mapTooltip(anyPeer(focus),true);
 String summary=count?String(count)+"/"+String(ChainMax)+" · "+t("Return along the same route","Возврат тем же путём"):t("Select repeaters on the map","Выберите репитеры на карте");
 String result=state==remote::Waiting?t("Waiting for the trace to return","Ждём возврата трассы"):
               state==remote::Done?t("Trace returned · H for SNR","Трасса вернулась · H покажет SNR"):
               state==remote::Silent?t("No trace reply","Трасса не вернулась"):
               focus?t("OK adds the focused repeater","OK добавляет выбранный репитер"):t("No repeaters with a position","Нет репитеров с координатами");
 if(state==remote::Waiting)result=remoteAttempt(trace.tries)+result;
 statusPanel(summary,result,state==remote::Done?ok:state==remote::Silent?warn:dim);
 if(state==remote::Waiting)footer({{"BACK",t("Back","Назад")}});
 else if(editingRoute)footer({{"OK",t("Add","Добавить")},{"U",t("Undo","Убрать")},{"T",t("Send trace","Отправить")},{"F",t("Flood","Флуд")}});
 else footer({{"E",t("Edit","Изменить")},{"T",t("Send again","Повторить")},{"H","SNR"},{"BACK",t("Back","Назад")}});
}

// The same among the saved nodes. The answer is kept: a route is drawn many times.
unsigned savedMatches(const uint8_t* hash,uint8_t size,const Peer** peer){
 struct Answer {uint8_t hash[3]={},size=0;uint8_t matches=0;uint64_t id=0;};
 static Answer answers[16];static unsigned next=0,nodes=0;
 if(!size||size>3)return 0;
 if(nodes!=nodebook::count()){nodes=nodebook::count();for(auto& a:answers)a.size=0;}
 Answer* found=nullptr;
 for(auto& a:answers)if(a.size==size&&!memcmp(a.hash,hash,size))found=&a;
 if(!found){
  const nodebook::Node* first=nullptr;
  found=&answers[next++%16];*found=Answer();
  found->matches=min(nodebook::match(hash,size,&first),255u);found->size=size;memcpy(found->hash,hash,size);
  if(first)found->id=first->id();
 }
 if(found->matches)*peer=anyPeer(found->id);
 return found->matches;
}
unsigned hops(const remote::DiscoveryPath& path){return path.length&63;}
Stop routeStop(const remote::DiscoveryPath& path,unsigned at,bool inbound){
 if(at==0)return inbound?node(anyPeer(destination)):own();
 if(at>hops(path))return inbound?own():node(anyPeer(destination));
 uint8_t size=(path.length>>6)+1;
 const uint8_t* hash=path.hashes+(at-1)*size;
 const Peer* peer=nullptr;
 unsigned matches=repeaterMatches(hash,size,&peer);
 if(!matches)matches=savedMatches(hash,size,&peer);
 Stop stop=node(matches==1?peer:nullptr);
 stop.hash=hash;stop.size=size;stop.ambiguous=matches>1;
 return stop;
}
void fitDiscovery(){
 Bounds bounds;
 for(bool inbound:{false,true}){
  const auto& path=inbound?remote::discovery.inbound:remote::discovery.outbound;
  for(unsigned i=0;i<hops(path)+2;i++)bounds.add(routeStop(path,i,inbound));
 }
 bounds.show();
}
void drawObserved(const remote::DiscoveryPath& path,bool inbound,bool active){
 uint16_t hue=inbound?info:mapRoute;
 Stop previous;
 unsigned previousIndex=0;
 for(unsigned i=0;i<hops(path)+2;i++){
  auto stop=routeStop(path,i,inbound);
  if(!stop.located)continue;
  drawLeg(previous,stop,inbound||i>previousIndex+1,hue);
  previous=stop;previousIndex=i;
 }
 for(unsigned i=0;i<hops(path)+2;i++)marker(routeStop(path,i,inbound),i<=hops(path)?i:0,hue,active&&resultRow==i);
}
void drawDiscovery(){
 const auto& found=remote::discovery;
 auto state=found.id==destination?found.state:remote::Idle;
 auto* peer=anyPeer(destination);
 if(state==remote::Done&&fitPending){fitPending=false;fitDiscovery();}
 baseMap();
 if(state==remote::Done){
  drawObserved(review?found.outbound:found.inbound,!review,false);
  const auto& path=review?found.inbound:found.outbound;
  resultRow=min(resultRow,hops(path)+1);
  drawObserved(path,review,true);
  auto stop=routeStop(path,resultRow,review);
  String leg=review?t("Back","Обратно"):t("Out","Туда");
  String summary=leg+" · "+String(resultRow+1)+"/"+String(hops(path)+2)+" · "+stopName(stop);
  mapHud(true);
  statusPanel(summary,stop.located?t("Path received via flood","Путь получен флудом"):t("No position for this stop","Для этой точки нет координат"),review?info:mapRoute);
  footer({{"<>",t("Hops","Переходы")},{"^v",t("Direction","Направление")},{"T",t("Retry flood","Повторить")},{"I/O",t("Zoom","Масштаб")}});
  return;
 }
 marker(node(peer),0,mapRoute,true);
 mapHud(true);
 String detail=state==remote::Waiting?t("Waiting for a route response","Ждём ответ с маршрутом"):
               state==remote::Silent?t("The node did not return a path","Узел не вернул маршрут"):
               t("Ask the node for both paths via flood","Запросить оба пути флудом");
 if(state==remote::Waiting)detail=remoteAttempt(found.tries)+detail;
 statusPanel(peer?String(peer->name):stopName(node(nullptr)),detail,state==remote::Silent?warn:dim);
 if(state==remote::Waiting)footer({{"BACK",t("Back","Назад")}});
 else footer({{"OK",t("Send flood request","Отправить флуд")},{"BACK",t("Back","Назад")}});
}
void draw(){if(destination)drawDiscovery();else drawManual();}

bool key(int key){
 if(key==KeyHome||key==KeyMsg||key==KeyMap||key==KeySet)return false;
 if(key>='A'&&key<='Z')key+=32;
 if(key==KeyBack){
  if(fromBuilder){
   destination=0;fromBuilder=false;review=false;resultRow=0;
   if(auto* peer=anyPeer(focus);mapPosition(peer))centerOnPeer(*peer);
   return true;
  }
  if(!destination&&review){review=false;fitManual();return true;}
  return false;
 }
 if(key=='i'||key=='o'||key=='+'||key=='='||key=='-'){
  maps.changeZoom(key=='i'||key=='-'?-1:1);return true;
 }
 if(destination){
  const auto& found=remote::discovery;
  auto state=found.id==destination?found.state:remote::Idle;
  if(state==remote::Waiting)return true;
  if(key=='t'||(key==Enter&&state!=remote::Done)){
   // MeshCore asks only an active contact.
   if(savedNode(destination)&&!restoreNode(destination))return true;
   if(!remote::discoverPath(destination))notice(t("Request not sent: radio or contact","Запрос не отправлен: радио или контакт"),warn);
   else{review=false;resultRow=0;fitPending=true;}
  }else if(state==remote::Done){
   if(key==KeyUp||key==KeyDown){review=!review;resultRow=0;}
   auto& path=review?found.inbound:found.outbound;
   if(key==KeyLeft&&resultRow)resultRow--;
   if(key==KeyRight&&resultRow<hops(path)+1)resultRow++;
   if(arrowKey(key)){
    if(fitPending){fitPending=false;fitDiscovery();}
    centerStop(routeStop(path,resultRow,review));
   }
  }
  return true;
 }
 auto state=sentTrace?remote::manualTrace.state:remote::Idle;
 if(state==remote::Waiting)return true;
 if(key=='h'&&state==remote::Done&&!editingRoute){
  review=!review;
  if(review)centerStop(manualStop());else fitManual();
  return true;
 }
 if(review){
  if(key==KeyLeft&&resultRow)resultRow--;
  if(key==KeyRight&&resultRow<remote::manualTrace.hops)resultRow++;
  if(arrowKey(key))centerStop(manualStop());
  return true;
 }
 if(key=='t'){
  if(!count)notice(t("Add a repeater first","Сначала добавьте репитер"),warn);
  else if(!sendTrace())notice(t("Trace not sent: radio or route","Трасса не отправлена: радио или маршрут"),warn);
 }else if(key=='f'&&editingRoute){
  auto* peer=anyPeer(focus);
  if(peer&&peer->type==2){open(focus);fromBuilder=true;}
  else notice(t("Select a repeater first","Сначала выберите репитер"),warn);
 }else if(key=='e'){
  editingRoute=true;
  if(auto* peer=anyPeer(focus);mapPosition(peer))centerOnPeer(*peer);
 }
 else if(editingRoute&&arrowKey(key))snapPeer(key,true,focus);
 else if(editingRoute&&key==Enter){
  if(!mapPosition(anyPeer(focus)))snapPeer(0,true,focus);
  bool used=false;
  for(unsigned i=0;i<count;i++)used|=chain[i]==focus;
  if(focus&&count<ChainMax&&!used){chain[count++]=focus;sentTrace=false;}
  else if(used)notice(t("Repeater already in the route","Репитер уже в маршруте"),warn);
  else if(count==ChainMax)notice(t("Route is full","Маршрут заполнен"),warn);
 }else if(editingRoute&&key=='u'&&count){focus=chain[--count];sentTrace=false;if(auto* peer=anyPeer(focus);mapPosition(peer))centerOnPeer(*peer);}
 return true;
}
}
