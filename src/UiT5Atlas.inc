// Included by UiT5Map.inc. Heights and the scan are confined to the T5.
struct LinkScan {
 enum Mode {Off,PickA,PickB,Running,Ready,Missing,Range} mode=Off;
 atlas::Point a{},b{};
 String target;
 bool overlay=false;
 int ha=2,hb=10;
 float mhz=0;
 static constexpr int N=256;
 float raw[N+1];
 atlas::Sample profile[N+1];
 atlas::Clearance result;
 struct Step {int metres,degrees;float score;};
 Step best[3];
 int count=0,trial=0,index=0;
 atlas::Path path{{0,0},{0,0}};
 void close(){overlay=false;mode=Off;maps.resetHeights();}
 void open(){
  Preferences p;
  if(p.begin("mm-map",true)){ha=constrain(int(p.getUChar("antA",2)),1,100);hb=constrain(int(p.getUChar("antB",10)),1,100);p.end();}
  int32_t lat,lon;bool phone;
  mode=PickA;
  if(wardrive::position(lat,lon,phone)&&abs(lat)<=85051128){a={lat/1e6,lon/1e6};mode=PickB;}
 }
 void start(){
  overlay=false;count=trial=index=0;mhz=config.frequency;path=atlas::Path(a,b);
  mode=path.length<100||path.length>50000||!(mhz>0)?Range:Running;
 }
 void next(){
  index=0;
  if(++trial>16){mode=Ready;dirty=true;return;}
  path=atlas::Path(atlas::step(a,trial<=8?150:300,(trial-1)%8*45),b);
 }
 void tick(){
  if(mode<Running)return;
  if(mhz!=config.frequency){start();dirty=true;}
  if(mode!=Running)return;
  if(path.length<100){next();return;}
  for(int n=0;n<16;n++){
   auto pt=path.at(double(index)/N);
   if(!maps.heightAt(pt.lat,pt.lon,raw[index]))return;
   if(!isfinite(raw[index])){
    if(!trial){mode=Missing;maps.resetHeights();dirty=true;}else next();
    return;
   }
   if(++index>N){
    atlas::Clearance c;
    for(int i=0;i<=N;i++){
     auto s=atlas::sample(path.length,double(i)/N,mhz,raw[0]+ha,raw[N]+hb,raw[i]);
     if(!trial)profile[i]=s;
     if(i&&i<N)c.add(s,i);
    }
    if(!trial)result=c;
    else{
     int at=0;while(at<count&&best[at].score>=c.los)at++;
     if(at<3){
      for(int j=2;j>at;j--)best[j]=best[j-1];
      best[at]={trial<=8?150:300,(trial-1)%8*45,c.los};
      if(count<3)count++;
     }
    }
    next();return;
   }
  }
 }
 void adjust(int arg){
  int& val=abs(arg)==1?ha:hb;
  val=constrain(val+(arg>0?1:-1),1,100);
  Preferences p;if(p.begin("mm-map",false)){p.putUChar(abs(arg)==1?"antA":"antB",val);p.end();}
  if(mode>=Running)start();
 }
 void marker(int x,int y,String s){
  auto& d=screen();d.fillCircle(x,y,19,255);d.fillCircle(x,y,16,0);
  label(x-15,y+7,30,s,small,1,true);
 }
 void pin(const PaperProjection& proj,atlas::Point pt,String s){
  int x,y;if(proj.project(pt.lat,pt.lon,x,y))marker(x,y,s);
 }
 void command(int arg){
  switch(arg){
   case 0:close();break;
   case 3:open();break;
   case 4:mode=PickA;break;
   case 5:mode=PickB;break;
   case 6:
    overlay=!overlay;
    if(overlay){
     maps.follow=false;maps.center(a.lat,a.lon);
     // Keep the 300 m ring between the map controls at any latitude.
     double width=40075016.686*cos(a.lat*atlas::Rad);
     int z=Maps::MaxZoom;
     while(z>Maps::MinZoom&&300*(256.0*(1UL<<z))/width>154)--z;
     maps.changeZoom(z-maps.zoom);
    }
    break;
   default:adjust(arg);
  }
  pinId=0;
 }
 void hold(int x,int y,uint64_t id){
  PaperProjection p;
  auto* peer=id?meshRadio.findContact(id):nullptr;
  atlas::Point point{atan(sinh(M_PI*(1-2*(p.cy+(y-p.h/2)/p.scale))))/atlas::Rad,
                     remainder(maps.longitude+(x-p.w/2)*360/p.scale,360.)};
  if(peer&&peer->position)point={peer->latitude,peer->longitude};
  if(fabs(point.lat)>85.05112878)return;
  if(mode==PickA){a=point;mode=PickB;}
  else{b=point;target=peer?String(peer->name):String("B");start();}
  dirty=true;lastInput=millis();
 }
 void controls(int x,int y,int w){
  auto& d=screen();
  d.fillRect(x+w/2-1,y+10,2,42,0);
  for(int i=0;i<2;i++){
   int l=x+w*i/2+(i?6:0),g=w/2-6;
   action(l,y,58,62,"-",Atlas,true,-1-i);
   label(l+58,y+38,g-116,String(i?"B ":"A ")+String(i?hb:ha)+t(" m"," м"),small,1);
   action(l+g-58,y,58,62,"+",Atlas,true,1+i);
  }
 }
 void mapOverlay(const PaperProjection& proj){
  auto& d=screen();
  int ax=0,ay=0,bx=0,by=0;
  proj.project(a.lat,a.lon,ax,ay);proj.project(b.lat,b.lon,bx,by);
  if(abs(ax-bx)<proj.scale/2)paperSegment(ax,ay,bx,by,true);
  pin(proj,a,"A");pin(proj,b,"B");
  for(int i=0;i<count;i++)pin(proj,atlas::step(a,best[i].metres,best[i].degrees),String(i+1));
  int y=proj.h-76;
  d.fillRect(0,y,proj.w,76,255);d.fillRect(0,y,proj.w,2,0);
  action(0,y,76,76,"X",Atlas,true,0);
  label(80,y+31,proj.w-248,t("Prediction","Прогноз")+(count?" · 1–"+String(count):String("")),small,1);
  label(80,y+60,proj.w-248,"© OpenStreetMap",small,1);
  action(proj.w-164,y,164,76,t("Link","Связь"),Atlas,true,6);
 }
 void picker(){
  auto& d=screen();int w=d.width(),y=d.height()-76;
  if(mode==PickB)pin(PaperProjection(),a,"A");
  d.fillRect(0,y,w,76,255);d.fillRect(0,y,w,2,0);
  action(0,y,76,76,"X",Atlas,true,0);
  label(80,y+32,w-175,mode==PickA?t("Hold point A","Удерживайте точку A"):t("Hold B or a node","Удерживайте B или узел"),small,1);
  label(80,y+60,w-175,"© OpenStreetMap",small,1);
  if(mode==PickB)action(w-94,y,94,76,"A",Atlas,true,4);
 }
 void chart(int top,int bottom){
  auto& d=screen();int w=d.width(),left=48,right=w-49;
  float low=INFINITY,high=-INFINITY;
  for(auto s:profile){low=min(low,min(s.terrain,s.line-s.radius));high=max(high,max(s.terrain,s.line+s.radius));}
  auto Y=[&](float v){return bottom-5-int((bottom-top-17)*(v-low)/max(1.f,high-low));};
  auto X=[&](int i){return left+i*(right-left)/N;};
  for(int x=left;x<=right;x++){
   float f=float(x-left)*N/(right-left);int i=min(N-1,int(f));
   auto s=profile[i],e=profile[i+1];
   int y=Y(s.terrain+(e.terrain-s.terrain)*(f-i));
   d.drawFastVLine(x,y,3,0);
   if(x%4==0)d.drawFastVLine(x,y,bottom-y,0);
  }
  for(int i=1;i<=N;i++){
   auto s=profile[i-1],e=profile[i];
   for(int sign:{-1,1,0}){
    if(sign&&i%4>=2)continue;
    int y=Y(s.line+sign*s.radius),z=Y(e.line+sign*e.radius);
    for(int j=-2;j<=2;j++)d.drawLine(X(i-1),y+j,X(i),z+j,abs(j)<=int(!sign)?0:255);
   }
  }
  for(int i:{0,N}){
   auto s=profile[i];int x=X(i),y=Y(s.line);
   d.fillRect(x-2,y,5,Y(s.terrain)-y+1,0);d.fillCircle(x,y,5,0);
   label(i?right+4:0,y+7,44,i?"B":"A",small,1);
  }
  if(result.los<=0){
   int i=result.worst,x=X(i),y=Y(profile[i].terrain);
   d.fillCircle(x,y,11,255);
   for(int j=-1;j<=1;j++)for(int k:{-1,1})d.drawLine(x-8,y+j-8*k,x+8,y+j+8*k,0);
  }
  d.fillRect(left,bottom,right-left+1,2,0);
  // A separate strip for recorded RX positions. Never infer a transmitter from RSSI.
  const wardrive::Recent* points;int hits=0;
  unsigned n=wardrive::recent(points);atlas::Path link(a,b);
  int track=bottom+14;
  for(int x=left;x<=right;x+=10)d.drawPixel(x,track,0);
  for(unsigned i=0;i<n;i++){
   const auto& p=points[i];if(p.kind!=wardrive::Rx)continue;
   atlas::Path rx(a,{p.lat/1e6,p.lon/1e6});
   double angle=(rx.bearing-link.bearing)*atlas::Rad,along=rx.length*cos(angle);
   if(along<0||along>link.length||fabs(rx.length*sin(angle))>100)continue;
   d.fillCircle(left+lround(along/link.length*(right-left)),track,5,0);hits++;
  }
  label(8,bottom+42,w-16,t("Measured","Замеры")+" · RX ±100"+t(" m"," м")+" · "+String(hits)+" · "+t("All nodes","Все узлы"),small,1);
 }
 void panel(){
  auto& d=screen();int w=d.width(),h=d.height();bool v=tall();
  d.fillScreen(255);
  action(0,0,70,64,"X",Atlas,true,0);
  for(int i=0;i<2;i++){
   int bx=70+i*72;
   for(int j=0;j<2;j++)d.drawRoundRect(bx+5+j,6+j,62-2*j,52-2*j,12-j,0);
   action(bx,0,72,64,i?"B":"A",Atlas,false,4+i);
  }
  if(mode==Ready)action(214,0,110,64,t("Map","Карта"),Atlas,true,6);
  caption(mode==Ready?328:224,40,w-(mode==Ready?340:236),t("Link","Связь")+" · "+target,2);
  d.fillRect(0,64,w,2,0);
  atlas::Path link(a,b);
  if(mode!=Ready){
   int cw=min(w-48,520),ch=136,cx=(w-cw)/2,cy=(h+66-ch)/2;
   for(int j=0;j<2;j++)d.drawRoundRect(cx+j,cy+j,cw-2*j,ch-2*j,14-j,0);
   String head=mode==Running?(maps.terrainBusy?String("Wi-Fi → SD…"):t("Reading map from SD...","Чтение карты с SD...")):
               mode==Range?"A–B · 100"+t(" m"," м")+" – 50"+t(" km"," км"):
               t("Load relief on SD","Загрузите рельеф на SD");
   caption(cx+16,cy+56,cw-32,head,1);
   if(mode==Missing&&mhz>0)
    label(cx+16,cy+100,cw-32,String(link.length/1000,2)+t(" km"," км")+" · "+String(mhz,2)+" MHz · FSPL "+String(atlas::fspl(link.length,mhz),1)+" dB",small,1);
   else if(mode==Range)
    label(cx+16,cy+100,cw-32,link.length<1000?String(lround(link.length))+t(" m"," м"):String(link.length/1000,2)+t(" km"," км"),small,1);
   if(mode==Missing)label(2,h-9,w-4,t("No trees/buildings. RSSI gives no range/bearing.","Без леса и зданий. RSSI не даёт дальность и азимут."),small,1);
   return;
  }
  int mw=v?w:360,mh=v?332:212,cx=mw/2,cy=66+mh/2,r=mh/2-22;
  // North-up local inset around A. The rings stay legible even for long links.
  d.drawCircle(cx,cy,r,0);d.drawCircle(cx,cy,r/2,0);
  for(int i=0;i<r;i+=6)d.fillCircle(cx+lround(i*sin(link.bearing*atlas::Rad)),cy-lround(i*cos(link.bearing*atlas::Rad)),1,0);
  marker(cx,cy,"A");
  label(12,94,60,"N",small);label(12,cy+12,68,"300"+t(" m"," м"),small);
  for(int i=0;i<count;i++){
   auto s=best[i];double rad=r*s.metres/300.;
   marker(cx+lround(rad*sin(s.degrees*atlas::Rad)),cy-lround(rad*cos(s.degrees*atlas::Rad)),String(i+1));
  }
  int x=v?0:mw,y=v?66+mh:66,bw=w-x;
  if(!v)d.fillRect(x-2,y,2,mh,0);
  auto state=result.verdict();
  String verdict=state==atlas::Blocked?t("Blocked","Перекрыто"):state==atlas::Partial?t("Partially obstructed","Частично перекрыто"):t("Line of sight","Прямая видимость");
  d.fillRect(x,y,bw,40,0);
  caption(x+6,y+29,bw-12,t("Prediction","Прогноз")+" · "+verdict,1,true);
  label(x+6,y+69,bw-12,String(link.length/1000,2)+t(" km"," км")+" · "+String(mhz,2)+" MHz · FSPL "+String(atlas::fspl(link.length,mhz),1)+" dB",small,1);
  label(x+6,y+100,bw-12,t("From A","От A")+" · "+String(count)+" / 3 · LOS",small,1);
  for(int i=0;i<count;i++){
   auto s=best[i];int l=x+i*bw/3;
   label(l,y+126,bw/3,String(i+1)+"  "+String(s.metres)+t(" m"," м")+" "+String(s.degrees)+"°",small,1);
   label(l,y+148,bw/3,String(s.score,1)+t(" m"," м"),small,1);
  }
  controls(x,y+150,bw);
  int top=y+212;
  d.fillRect(0,top,w,2,0);
  label(4,top+26,w-8,"LOS "+String(result.los,1)+t(" m"," м")+"   ·   - - F1 60%   ·   © Mapzen",small,1);
  if(!v){
   label(14,top+26,164,"A "+String(profile[0].terrain,0)+t(" m"," м"),small);
   label(w-178,top+26,164,"B "+String(profile[N].terrain,0)+t(" m"," м"),small,2);
  }
  chart(top+40,h-78);
  label(2,h-9,w-4,t("No trees/buildings. RSSI gives no range/bearing.","Без леса и зданий. RSSI не даёт дальность и азимут."),small,1);
 }
} scan;
