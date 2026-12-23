// North-up, in logical panel pixels. Keep hit testing tied to the last rendered contacts.
struct MapPin {uint64_t id;int16_t x,y,labelWidth;};
MapPin pins[MAX_CONTACTS];int pinCount=0;
uint64_t pinId=0;
// The shared route opens with a fit for 320x240. Fit once on entry, leaving subsequent pans alone.
void fitPaperRoute(){
 double west=360,east=-360,north=1,south=0,origin=0;
 for(unsigned i=0;i<mapPath.count;i++){
  const auto& s=mapPath.stop[i];if(!s.located)continue;
  if(east<west)origin=s.lon;
  double lon=remainder(s.lon-origin,360.0),y=mercatorY(s.lat);
  west=min(west,lon);east=max(east,lon);north=min(north,y);south=max(south,y);
 }
 if(east<west)return;
 double dx=(east-west)/360,dy=south-north;
 int z=dx||dy?Maps::MaxZoom:15;
 // Leave the right-hand controls, top and bottom bars and the 24 px stop rings clear.
 int width=(tall()?540:960)-2*(90+30),height=(tall()?960:540)-2*(86+30);
 while(z>Maps::MinZoom&&((256UL<<z)*dx>width||(256UL<<z)*dy>height))--z;
 maps.follow=false;
 maps.center(atan(sinh(M_PI*(1-north-south)))*180/M_PI,remainder(origin+(west+east)/2,360.0));
 maps.changeZoom(z-maps.zoom);
}
struct PaperProjection {
 int w=tall()?540:960,h=tall()?960:540; // canvas rotation resets between frames
 double scale=256.0*(1UL<<maps.zoom),cy=mercatorY(maps.latitude);
 bool project(double lat,double lon,int& x,int& y)const{
  if(!isfinite(lat)||!isfinite(lon)||fabs(lat)>85.05112878||fabs(lon)>180)return false;
  x=w/2+lround(remainder(lon-maps.longitude,360.0)*scale/360);
  y=h/2+lround((mercatorY(lat)-cy)*scale);
  return x>=0&&x<w&&y>=0&&y<h;
 }
};
// Clip before drawing. At street zoom a remote endpoint may be millions of pixels away.
void paperSegment(int ax,int ay,int bx,int by,bool gap){
 auto& d=screen();
 double dx=bx-ax,dy=by-ay,lo=0,hi=1;
 auto clip=[&](double a,double delta,int bound){
  if(!delta)return a>=0&&a<bound;
  double l=-a/delta,r=(bound-a)/delta;
  lo=max(lo,min(l,r));hi=min(hi,max(l,r));return lo<hi;
 };
 if(!clip(ax,dx,d.width())||!clip(ay,dy,d.height()))return;
 double length=hypot(dx,dy);
 if(length<1)return;
 for(int pass=0;pass<2;pass++){
  int radius=pass?2:5;
  for(double s=lo*length;s<=hi*length;s+=1){
   if(gap&&int(s)%30>=16)continue;
   d.fillCircle(lround(ax+dx*s/length),lround(ay+dy*s/length),radius,pass?0:255);
  }
 }
}
void paperTrail(const PaperProjection& proj){
 auto& d=screen();int x=0,y=0;
 if(!mapPathShown){
  const wardrive::Recent* pts;unsigned n=wardrive::recent(pts);
  for(unsigned i=0;i<n;i++)if(proj.project(pts[i].lat/1e6,pts[i].lon/1e6,x,y)){
   int r=pts[i].kind==wardrive::Ping?6:3;
   d.fillCircle(x,y,r+2,255);d.fillCircle(x,y,r,0);
   if(pts[i].snr<0)d.fillCircle(x,y,r-2,255);
  }
  return;
 }
 int prev=-1,ax=0,ay=0;
 for(int i=0;i<mapPath.count;i++){
  const auto& s=mapPath.stop[i];if(!s.located||s.kind==MapPath::Echo)continue;
  proj.project(s.lat,s.lon,x,y);
  if(prev>=0&&abs(x-ax)<proj.scale/2)
   paperSegment(ax,ay,x,y,i-prev>1||(s.kind==MapPath::Receiver&&i<=mapPath.hops));
  prev=i;ax=x;ay=y;
 }
}
void paperStops(const PaperProjection& proj){
 auto& d=screen();int x,y;
 if(mapPathShown){
  for(int pass=0;pass<2;pass++)for(int i=0;i<mapPath.count;i++){
   const auto& s=mapPath.stop[i];
   if(!s.located||(s.kind==MapPath::Echo)!=(!pass)||!proj.project(s.lat,s.lon,x,y))continue;
   if(!pass){for(int r=21;r<=24;r++)d.drawCircle(x,y,r,0);continue;}
   d.fillCircle(x,y,21,255);d.fillCircle(x,y,18,0);
   if(s.kind==MapPath::Hop)label(x-17,y+7,34,String(s.hop),small,1,true);
   else{d.fillCircle(x,y,13,255);if(s.self)d.fillCircle(x,y,8,0);}
  }
 }else if(hardware.gpsFix()&&proj.project(hardware.gps.location.lat(),hardware.gps.location.lng(),x,y)){
  if(navigation.headingValid){
   double a=navigation.heading*M_PI/180;
   d.fillTriangle(x+32*sin(a),y-32*cos(a),x+14*sin(a-.8),y-14*cos(a-.8),x+14*sin(a+.8),y-14*cos(a+.8),0);
  }
  d.fillCircle(x,y,17,255);d.fillCircle(x,y,14,0);d.fillCircle(x,y,10,255);d.fillCircle(x,y,6,0);
 }
}
void mapPanel(int x,int y,int w,int h,bool inv=false){
 auto& d=screen();d.fillRoundRect(x,y,w,h,16,inv?0:255);
 for(int j=0;j<2;j++)d.drawRoundRect(x+j,y+j,w-2*j,h-2*j,16-j,0);
}
#include "UiT5Layers.inc"
void paperPins(const PaperProjection& proj){
 auto& d=screen();
 for(unsigned i=0;i<meshRadio.peerCount;i++){
  const auto& p=meshRadio.peers[i];int x,y;
  if(!mapPathShown&&!(p.type==2?layers::relays:layers::peers))continue;
  if(!p.position||!proj.project(p.latitude,p.longitude,x,y))continue;
  pins[pinCount++]={p.id,int16_t(x),int16_t(y),0};
 }
 // Prefer clean dots to names on top of a neighbouring marker or label.
 for(int i=0;i<pinCount;i++){
  auto& pt=pins[i];int x=pt.x,y=pt.y;
  auto* p=meshRadio.findContact(pt.id);if(!p)continue;
  // The footer identifies a tapped stop. Keep even its own label off the dashed path.
  String name;int w=0;
  bool show=layers::names&&!mapPathShown&&y>94&&y<proj.h-92;
  if(show){name=fit(p->name,80,small);w=measure(name,small)*2+18;show=x+w+20<proj.w-94;}
  for(int k=0;k<pinCount&&show;k++)if(i!=k&&abs(pins[k].y-y)<36&&
    pins[k].x<x+w+38&&pins[k].x+pins[k].labelWidth>=x-4)show=false;
  bool selectedPin=pt.id==pinId;
  if(show){
   pt.labelWidth=w+16;
   d.fillRoundRect(x+14,y-16,w,32,8,selectedPin?0:255);
   d.drawRoundRect(x+14,y-16,w,32,8,0);
   label(x+16,y+7,w-4,name,small,1,selectedPin);
  }
  d.fillCircle(x,y,16,255);d.fillCircle(x,y,13,0);
  if(p->type==2)d.fillTriangle(x,y-9,x-8,y+6,x+8,y+6,255);
  else if(p->type==3)d.fillRect(x-6,y-6,13,13,255);
  if(selectedPin)for(int r=19;r<23;r++)d.drawCircle(x,y,r,0);
 }
}
void paperScale(const PaperProjection& proj){
 auto& d=screen();int y=proj.h-12;
 double metres=cos(maps.latitude*M_PI/180)*40075016.686/proj.scale;
 int dist=1;
 for(int unit=1;unit<=1000000;unit*=10)for(int factor:{1,2,5})if(unit*factor<=metres*138)dist=unit*factor;
 int px=lround(dist/metres);
 label(18,y-34,160,dist>=1000?String(dist/1000)+t(" km"," км"):String(dist)+t(" m"," м"),small);
 d.fillRect(18,y-24,px,3,0);d.fillRect(18,y-30,3,9,0);d.fillRect(15+px,y-30,3,9,0);
 label(18,y,176,"© OpenStreetMap",small);
}
#include "UiT5Atlas.inc"
#include "UiT5Group.inc"
void paperMap(){
 layers::load();
 if(layers::sheet!=layers::Closed){layers::draw();return;}
 if(scan.mode>=LinkScan::Running&&!scan.overlay){scan.panel();return;}
 if(gm::mode!=gm::Closed){gm::draw();return;}
 auto& d=screen();int w=d.width(),h=d.height();
 maps.drawPaper(d,0,0,w,h);
 if(layers::mono)layers::contrast();
 pinCount=0;
 if(maps.haveCenter){
  PaperProjection proj;
  if(!maps.follow&&!mapPathShown&&!scan.overlay){
   d.fillRect(w/2-17,h/2-3,35,7,255);d.fillRect(w/2-3,h/2-17,7,35,255);
   d.fillRect(w/2-16,h/2-1,33,3,0);d.fillRect(w/2-1,h/2-16,3,33,0);
  }
  if(scan.overlay)scan.mapOverlay(proj);
  else{if(mapPathShown||layers::trail)paperTrail(proj);paperPins(proj);paperStops(proj);gm::overlay(proj);}
 }else{
  symbol(IcPin,w/2,h/2-56,32);
  caption(16,h/2+12,w-32,internet.online()?t("Finding location by IP...","Определяю положение по IP..."):t("Connect Wi-Fi or load a map","Подключите Wi-Fi или загрузите карту"),1);
  label(16,h/2+50,w-32,t("GPS will take over after a fix","После GPS-фиксации карта перейдёт к ней"),small,1);
 }
 if(!mapPathShown&&groupmap::data&&scan.mode==LinkScan::Off)gm::button(12,maps.haveCenter?164:94,208,60,gm::Open,t("Group map","Общая карта"),true); // under the A–B button
 bool online=internet.online(),fix=hardware.gpsFix();
 mapPanel(12,12,66,66);chevron(44,45,-1);spot(0,0,84,86,KeyBack);
 int right=w-258;
 int panelWidth=min(320,right-102);
 mapPanel(90,12,panelWidth,66);
 String title=mapPathShown?t("Route","Маршрут"):maps.inArea()?maps.title:t("Map","Карта");
 if(mapPathShown&&mapPath.hops)title+=" "+String(mapPath.hopsLocated)+"/"+String(mapPath.hops);
 caption(98,41,panelWidth-16,title,1);
 label(98,66,panelWidth-16,mapPathShown?t("Zoom","Масштаб"):!config.gps?t("GPS off","GPS выкл"):fix?"GPS "+String(hardware.gps.satellites.value()):hardware.clockConflict?t("GPS: old date","GPS: старая дата"):t("GPS: searching","GPS: поиск"),small,1);
 spot(88,8,panelWidth+4,74,mapPathShown?RefitMap:MapLocate);
 mapPanel(right,12,246,66);
 symbol(IcWifi,right+48,34,14);
 if(!online)for(int j=0;j<3;j++)d.drawLine(right+32+j,19,right+62+j,48,0);
 label(right+2,67,92,maps.fetching?"Wi-Fi...":"Wi-Fi",small,1);
 spot(right,4,96,80,MapNetwork);
 d.drawFastVLine(right+96,20,50,0);
 symbol(IcFolder,right+122,34,14);
 caption(right+140,41,102,t("Maps","Карты"),1);
 label(right+100,67,142,maps.available&&maps.viewTiles?"SD "+String(maps.sdTiles)+"/"+String(maps.viewTiles):maps.available?"SD":"SD —",small,1);
 spot(right+96,4,150,80,'l');
 if(maps.haveCenter){
  int y=h/2-90;
  mapPanel(w-84,y,72,180);
  for(int i=0;i<2;i++){
   int cy=y+35+110*i;
   d.fillRect(w-64,cy-2,32,5,0);
   if(!i)d.fillRect(w-50,cy-16,5,32,0);
   spot(w-90,cy-37,90,74,i?'-':'+');
  }
  label(w-82,y+98,68,"z"+String(maps.zoom),small,1);
  int gy=h-162;bool following=maps.follow&&fix;
  mapPanel(w-84,gy,72,72,following);
  symbol(IcCompass,w-48,gy+36,21,following);spot(w-90,gy-4,90,80,MapLocate);
 }
 if(scan.overlay)return;
 if(scan.mode!=LinkScan::Off){scan.picker();return;}
 if(!mapPathShown&&maps.haveCenter){
  layers::button(116,89,140,70,t("Layers","Слои"),layers::Open,layers::mono);
  mapPanel(12,94,96,60,true);
  caption(14,132,92,"A–B",1,true);spot(8,90,104,68,Atlas,3);
 }
 int y=h-76;d.fillRect(0,y,w,76,255);d.fillRect(0,y,w,2,0);
 if(maps.haveCenter)paperScale(PaperProjection());
 auto* p=pinId?meshRadio.findContact(pinId):nullptr;
 if(p&&p->position){
  caption(198,y+32,w-284,p->name);
  float distance,bearing;
  label(198,y+60,w-284,distanceTo(*p,distance,bearing)?distanceText(distance,bearing):typeText(p->type),small);
  chevron(w-42,y+38,1);spot(190,y,w-190,76,MapContact);
 }else{
  String state=maps.fetching?t("Downloading map...","Загрузка карты из интернета..."):maps.waiting?t("Reading map from SD...","Чтение карты с SD..."):
   !maps.available&&!online?t("Needs Wi-Fi internet or an SD card","Нужен интернет по Wi-Fi или SD-карта"):
   !maps.visibleTiles&&maps.haveCenter?(online?t("Tiles unavailable","Тайлы недоступны"):t("This zoom is not downloaded","Этот масштаб не загружен")):t("Pan","Сдвиг")+" · "+t("Zoom","Масштаб");
  if(maps.canSavePaperView()){
   int width=min(264,w-272),x=192+(w-272-width)/2;
   d.fillRoundRect(x,y+6,width,36,12,0);
   symbol(IcFolder,x+24,y+24,12,true);
   caption(x+42,y+32,width-54,t("Save view","Сохранить вид"),1,true);
   spot(x,y,width,76,SaveMap);
  }else label(192,y+31,w-272,state,small,1);
  if(maps.haveCenter)label(192,y+66,w-272,String(maps.latitude,5)+", "+String(maps.longitude,5),small,1);
  symbol(IcRoom,w-42,y+38,20);spot(w-82,y,82,76,KeyHome);
 }
}
void mapTap(char gesture,int x,int y){
 if(scan.mode>=LinkScan::Running)return;
 int w=tall()?540:960,h=tall()?960:540;
 if(!maps.haveCenter||y<86||y>=h-76||(x>=w-90&&y>=h/2-92&&y<=h/2+92))return;
 if(gesture=='t'&&gm::hit(x,y))return;
 int best=33*33;uint64_t id=0;
 for(int i=0;i<pinCount;i++){
  auto& pt=pins[i];int dx=x-pt.x,dy=y-pt.y,r=dx*dx+dy*dy;
  if(dx>=14&&dx<pt.labelWidth&&abs(dy)<=17)r=0;
  if(r<best){best=r;id=pt.id;}
 }
 if(scan.mode!=LinkScan::Off&&(gesture=='h'||id)){scan.hold(x,y,id);return;}
 if(gesture=='h'||(!id&&!pinId)){
  maps.pan(x-w/2,y-h/2);if(gesture=='h')maps.changeZoom(1);
 }
 pinId=gesture=='h'?0:id;dirty=true;lastInput=millis();
}
