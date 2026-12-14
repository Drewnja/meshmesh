// The channel and the edited revision are captured before drawing. Never redirect a
// draft if the channel list changes while the keyboard is open.
namespace gm {
using namespace groupmap;
enum Mode {Closed,Overview,Picker,Drawing,Review,Detail,Confirm};
Mode mode=Closed;
enum Action {Open,Close,Cycle,Add,Sync,Undo,Finish,Name,Send,Show,Modify,Delete,EraseObject,More,Resume,ReturnDetail,Choose=20,Row=40};
Object draft;
uint64_t channel=0,rows[12];
int offset=0;
String title(int k){
 switch(k){
 case Camp:return t("Camp","Лагерь");
 case Water:return t("Water","Вода");
 case Danger:return t("Danger","Опасность");
 case Meet:return t("Meet","Встреча");
 case Car:return t("Car","Машина");
 case Flag:return t("Flag","Флаг");
 case Route:return t("Route","Маршрут");
 default:return t("Zone","Зона");
 }
}
void glyph(int k,int x,int y){
 auto& d=screen();
 d.fillCircle(x,y,23,255);d.fillCircle(x,y,20,0);
 switch(k){
 case Camp:d.fillTriangle(x,y-13,x-14,y+10,x+14,y+10,255);d.fillTriangle(x,y-3,x-5,y+10,x+5,y+10,0);break;
 case Water:d.fillTriangle(x,y-14,x-9,y+2,x+9,y+2,255);d.fillCircle(x,y+3,9,255);d.fillCircle(x+4,y+5,2,0);break;
 case Danger:d.fillRect(x-2,y-12,5,15,255);d.fillCircle(x,y+9,3,255);break;
 case Meet:for(int a:{-7,7}){d.fillCircle(x+a,y-6,5,255);d.fillRoundRect(x+a-5,y+1,11,10,4,255);}break;
 case Car:d.fillRoundRect(x-13,y-3,27,10,3,255);d.fillRect(x-8,y-9,17,8,255);for(int a:{-8,8})d.fillCircle(x+a,y+8,3,255);break;
 case Flag:d.fillRect(x-7,y-12,3,25,255);d.fillTriangle(x-4,y-12,x-4,y+1,x+13,y-6,255);break;
 case Route:for(int a=-1;a<=1;a++)d.drawLine(x-10,y+9+a,x+10,y-9+a,255);for(int a:{-1,1})d.fillCircle(x+a*10,y-a*9,4,255);break;
 default:d.drawRoundRect(x-11,y-10,23,21,5,255);d.drawRoundRect(x-10,y-9,21,19,4,255);d.fillRect(x-6,y-5,13,11,255);
 }
}
void plot(const PaperProjection& proj,const Object& o,bool sketch=false){
 if(!o.count||o.kind==Removed)return;
 int x=0,y=0,ax=0,ay=0;
 for(int i=0;i<o.count+(o.kind==Zone&&o.count>=3);i++){
  auto p=o.p[i%o.count];proj.project(p.lat/1e5,p.lon/1e5,x,y);
  if(i&&abs(x-ax)<proj.scale/2)paperSegment(ax,ay,x,y,o.kind==Zone);
  ax=x;ay=y;
 }
 for(int i=o.count-1;i>=0;i--){
  if(!proj.project(o.p[i].lat/1e5,o.p[i].lon/1e5,x,y))continue;
  auto& d=screen();
  if(i||(sketch&&o.kind>=Route)){d.fillCircle(x,y,11,255);d.fillCircle(x,y,8,0);d.fillCircle(x,y,4,255);}
  else{
   glyph(o.kind,x,y);
   if(o.label[0]){
    int w=min(200,measure(o.label,small)*2+20),left=x+w+26<proj.w-90||x<w+22?x+22:x-w-22;
    mapPanel(left,y-19,w,38);label(left+6,y+7,w-12,o.label,small,1);
   }
  }
 }
}
int index(){
 for(unsigned i=0;i<meshRadio.channelCount;i++)if(meshRadio.channelList[i].id==channel)return i;
 return -1;
}
void overlay(const PaperProjection& proj){
 if(!data||mapPathShown)return;
 if(index()<0&&meshRadio.channelCount)channel=meshRadio.channelList[0].id;
 for(unsigned i=0;i<data->size;i++)if(data->items[i].channel==channel&&
   (mode!=Drawing||draft.id!=data->items[i].id))plot(proj,data->items[i]);
}
bool hit(int x,int y){
 if(!data||mapPathShown)return false;
 PaperProjection proj;
 for(unsigned i=data->size;i>0;i--){
  auto& o=data->items[i-1];int a,b;
  if(o.channel!=channel||!o.count||!proj.project(o.p[0].lat/1e5,o.p[0].lon/1e5,a,b))continue;
  if(abs(x-a)<=26&&abs(y-b)<=26){draft=o;mode=Detail;dirty=true;lastInput=millis();return true;}
 }
 return false;
}
void button(int x,int y,int w,int h,int action,String s,bool dark=false){
 mapPanel(x,y,w,h,dark);caption(x+6,y+h/2+9,w-12,s,1,dark);spot(x,y,w,h,Group,action);
}
void draw(){
 auto& d=screen();int w=d.width(),h=d.height(),half=w/2;
 int ci=index();if(ci<0){mode=Closed;return;}
 String name=meshRadio.channelList[ci].name;
 int bottom=h-80;
 if(mode==Drawing){
  maps.drawPaper(d,0,0,w,h);PaperProjection proj;overlay(proj);plot(proj,draft,true);
  d.fillRect(0,0,w,76,255);d.fillRect(0,74,w,2,0);
  glyph(draft.kind,42,37);
  caption(76,32,w-202,title(draft.kind));
  label(76,61,w-202,t("Tap the map","Коснитесь карты"),small);
  label(w-120,46,100,String(draft.count)+"/"+String(draft.kind<Route?1:12),bold,2);
  d.fillRect(0,bottom,w,80,255);
  button(10,bottom+6,w/3-14,64,Open,t("Cancel","Отмена"));
  button(w/3+4,bottom+6,w/3-8,64,Undo,t("Undo point","Убрать точку"));
  button(2*w/3+4,bottom+6,w/3-14,64,Finish,t("Done","Готово"),true);
  return;
 }
 d.fillScreen(255);
 button(12,12,126,60,mode==Overview?Close:mode==Confirm?ReturnDetail:mode==Review?Resume:Open,t("Back","Назад"));
 caption(152,51,w-168,t("Group map","Общая карта"));
 if(mode==Overview){
  int total=0;for(unsigned i=0;i<data->size;i++)if(data->items[i].channel==channel&&data->items[i].kind!=Removed)total++;
  if(offset>=total)offset=0;
  button(12,86,w-24,62,Cycle,t("Channel","Канал")+"  ·  "+name+"   >");
  int n=0,limit=(bottom-160)/72;
  for(unsigned i=0;i<data->size;i++){
   auto& o=data->items[i];if(o.channel!=channel||o.kind==Removed)continue;
   int j=n++-offset;if(j<0||j>=limit)continue;
   int y=156+j*72;rows[j]=o.id;
   glyph(o.kind,46,y+35);caption(86,y+44,w-250,o.label[0]?String(o.label):title(o.kind));
   label(w-156,y+43,104,timeText(o.stamp),small,2);chevron(w-30,y+36,1);
   d.drawFastHLine(18,y+71,w-36,0);spot(0,y,w,72,Group,Row+j);
  }
  if(!n){symbol(IcPin,half,h/2-12,35);caption(12,h/2+54,w-24,t("Add","Добавить")+"  ·  "+name,1);}
  int edge=n>limit?w/3:half;
  button(12,bottom,edge-18,66,Sync,t("Sync","Сверить"));
  if(n>limit)button(edge+4,bottom,edge-8,66,More,String(offset/limit+1)+"/"+String((n+limit-1)/limit)+"  >");
  button(w-edge+6,bottom,edge-18,66,Add,"+  "+t("Add","Добавить"),true);
  return;
 }
 caption(18,119,w-36,t("Channel","Канал")+"  ·  "+name,1);
 if(mode==Picker){
  int cols=tall()?2:4,cw=(w-24)/cols,rh=(h-156)/(8/cols);
  for(int i=0;i<8;i++){
   int x=12+i%cols*cw,y=142+i/cols*rh;
   mapPanel(x+6,y+6,cw-12,rh-12);
   glyph(i,x+cw/2,y+rh/2-23);caption(x+10,y+rh/2+43,cw-20,title(i),1);
   spot(x,y,cw,rh,Group,Choose+i);
  }
  return;
 }
 int y=bottom-159;
 if(tall()){
  // Fit the draft itself, even after the map has been panned away.
  auto p=draft.p[0];int west=p.lon,east=p.lon,north=p.lat,south=p.lat;
  for(unsigned i=1;i<draft.count;i++){
   auto pt=draft.p[i];west=min(west,int(pt.lon));east=max(east,int(pt.lon));
   north=max(north,int(pt.lat));south=min(south,int(pt.lat));
  }
  double scale=min(412./max(1,east-west),250./max(1,north-south));
  for(int x=30;x<w;x+=48)for(int j=169;j<502;j+=48)d.fillCircle(x,j,1,0);
  int ax=0,ay=0;
  for(int i=0;i<draft.count+(draft.kind==Zone);i++){
   auto pt=draft.p[i%draft.count];
   int x=half+lround((pt.lon-(east+west)*.5)*scale),cy=335-lround((pt.lat-(north+south)*.5)*scale);
   if(i)paperSegment(ax,ay,x,cy,draft.kind==Zone);
   d.fillCircle(x,cy,10,0);d.fillCircle(x,cy,5,255);
   if(draft.count==1){d.fillCircle(x,cy,49,255);d.drawCircle(x,cy,48,0);glyph(draft.kind,x,cy);}
   ax=x;ay=cy;
  }
 }
 mapPanel(16,y-140,w-32,279);
 glyph(draft.kind,half,y-103);caption(28,y-45,w-56,title(draft.kind)+(draft.label[0]?"  ·  "+String(draft.label):String()),1);
 label(24,y+2,w-48,String(draft.p[0].lat/1e5,5)+", "+String(draft.p[0].lon/1e5,5)+"  × "+String(draft.count),body,1);
 if(mode==Review){
  button(42,y+28,w-84,60,Name,t("Name","Название")+"  ·  16"+t(" bytes"," байт"));
  button(12,bottom,w-24,66,Send,t("Send","Отправить")+"  ·  "+name+"  ·  24"+t(" h"," ч"),true);
 }else{
  char author[12];snprintf(author,sizeof author,"%08X",unsigned(draft.writer));
  label(22,y+51,w-44,String(author)+"   ·   "+timeText(draft.stamp)+"   +24"+t(" h"," ч"),body,1);
  if(mode==Confirm)button(12,bottom,w-24,66,EraseObject,t("Remove","Удалить")+"  ·  "+name+" ?",true);
  else{
   button(12,bottom,w/3-18,66,Delete,t("Remove","Удалить"));
   button(w/3+4,bottom,w/3-8,66,Modify,t("Edit","Изменить"));
   button(2*w/3+6,bottom,w/3-18,66,Show,t("Map","Карта"),true);
  }
 }
}
void action(int a){
 if(!data||!meshRadio.channelCount)return;
 if(index()<0){channel=meshRadio.channelList[0].id;mode=Overview;offset=0;return;}
 if(a>=Row){auto o=data->find(channel,rows[a-Row]);if(o&&o->kind!=Removed){draft=*o;mode=Detail;}return;}
 if(a>=Choose&&a<Choose+8){draft={};draft.kind=a-Choose;draft.channel=channel;mode=Drawing;maps.follow=false;return;}
 switch(a){
 case Open:offset=0;mode=Overview;break;
 case Close:mode=Closed;break;
 case Cycle:channel=meshRadio.channelList[(index()+1)%meshRadio.channelCount].id;offset=0;break;
 case Add:if(maps.haveCenter)mode=Picker;else notice(t("Connect Wi-Fi or load a map","Подключите Wi-Fi или загрузите карту"));break;
 case More:{
  int n=0;for(unsigned i=0;i<data->size;i++)if(data->items[i].channel==channel&&data->items[i].kind!=Removed)n++;
  offset+=((tall()?960:540)-240)/72;if(offset>=n)offset=0;break;
 }
 case Undo:if(draft.count)draft.count--;break;
 case Finish:{Object test=draft;test.id=1;test.version=1;if(valid(test))mode=Review;else notice(t("Tap the map","Коснитесь карты"));break;}
 case Name:editing=true;edit=draft.label;break;
 case Modify:
  maps.follow=false;maps.center(draft.p[0].lat/1e5,draft.p[0].lon/1e5);mode=Drawing;break;
 case Delete:mode=Confirm;break;
 case ReturnDetail:mode=Detail;break;
 case Resume:mode=Drawing;break;
 case Show:maps.follow=false;maps.center(draft.p[0].lat/1e5,draft.p[0].lon/1e5);mode=Closed;break;
 case Send:case EraseObject:case Sync:{
  Object o=draft;if(a==EraseObject)o.kind=Removed;
  if(a==Sync?request(channel):publish(o)){mode=Overview;offset=0;notice(t("Queued","В очереди"),ok);}
  else if(time(nullptr)<1700000000)notice(t("Clock not set","Время не установлено"),warn);
  else if(waitSeconds())notice(t("Not sent","Не отправлено")+"  ·  "+String(waitSeconds())+t(" s"," с"),warn);
  else if(a!=Sync&&data->size==Capacity&&!draft.id)notice(t("Group map","Общая карта")+"  ·  64/64",warn);
  else notice(t("Not sent","Не отправлено"),bad);
  break;
 }
 }
}
void point(int x,int y){
 if(mode!=Drawing||y<76||y>=(tall()?960:540)-80)return;
 PaperProjection p;
 double lat=atan(sinh(M_PI*(1-2*(p.cy+(y-p.h/2)/p.scale))))*180/M_PI;
 double lon=remainder(maps.longitude+(x-p.w/2)*360/p.scale,360.0);
 if(!groupmap::append(draft,{int32_t(lround(lat*1e5)),int32_t(lround(lon*1e5))}))
  notice(t("Zoom","Масштаб")+" +",warn);
 dirty=true;lastInput=millis();
}
}
