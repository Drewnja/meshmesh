// Display choices never modify the SD tiles or the RAM cache.
namespace layers {
enum Sheet { Closed, Menu, Area, Progress };
Sheet sheet=Closed;
enum Choice { Open, Close, Normal, Mono, Peers, Relays, Names, Trail, Region, Smaller, Larger, Start, Stop, Live };
bool mono=false,peers=true,relays=true,names=true,trail=true;
int side=128;
T5Area box;
void load(){
 static bool loaded=false;if(loaded)return;
 loaded=true;Preferences prefs;
 if(!prefs.begin("mm-map",true))return;
 uint8_t bits=prefs.getUChar("layers",30);prefs.end();
 mono=bits&1;peers=bits&2;relays=bits&4;names=bits&8;trail=bits&16;
}
void contrast(){
 auto* pixels=screen().getBuffer();
 // 16 panel levels. Keep light roads distinct from the OSM background.
 static const uint8_t tone[16]={0,0,0,0,0,0,17,34,51,68,85,119,153,187,221,255};
 for(int i=0;i<960*540;i++)pixels[i]=tone[pixels[i]>>4];
}
void button(int x,int y,int w,int h,String title,Choice c,bool on=false){
 mapPanel(x+5,y+5,w-10,h-10,on);
 caption(x+12,y+h/2+8,w-24,title,1,on);
 spot(x,y,w,h,Layer,c);
}
void draw(){
 auto& d=screen();int w=d.width(),h=d.height();
 bool area=sheet==Area;
 if(area){
  maps.drawPaper(d,0,0,w,h);
  if(mono)contrast();
  for(int n=0;n<6;n++)d.drawRect((w-side)/2-n,(h-side)/2-n,side+2*n,side+2*n,n<3?0:255);
  d.fillRect(0,0,w,88,255);d.fillRect(0,h-146,w,146,255);
 }else d.fillScreen(255);
 action(8,6,150,72,t("Back","Назад"),Layer,true,Close);
 caption(166,51,w-178,sheet==Menu?t("Layers","Слои"):"OSM · Overpass",1);
 d.fillRect(0,84,w,2,0);
 if(sheet==Menu){
  int row=(h-108)/5,half=(w-24)/2;
  String text[]={t("Standard","Обычный"),t("Monochrome","Монохром"),t("Nodes","Узлы"),t("Repeaters","Репитеры"),t("Labels","Подписи"),t("Wardrive","Вардрайв")};
  bool state[]={!mono,mono,peers,relays,names,trail};
  for(int i=0;i<6;i++){
   button(12+i%2*half,96+i/2*row,half,row,text[i],Choice(Normal+i),state[i]);
  }
  int y=96+3*row;
  if(maps.style==Maps::Region)button(12,y,w-24,row,"OpenStreetMap · Wi-Fi",Live);
  else label(16,y+row/2+8,w-32,"© OpenStreetMap contributors",small,1);
  button(12,y+row,w-24,row,maps.working()?String(maps.completed)+" / "+String(maps.area.count):"OSM · Overpass → SD",Region);
 }else if(area){
  bool valid=box.square(maps.latitude,maps.longitude,maps.zoom,side,min(18,maps.zoom+4));
  String detail=!maps.available?t("No SD card","Нет SD-карты"):!valid?t("Zoom","Масштаб")+" ≥ 10":
   "z"+String(box.first)+"–"+String(box.last)+" · "+String(box.count)+" MMT1";
  label(10,h-106,w-20,detail,body,1);
  button(10,h-88,92,80,"−",Smaller);
  button(102,h-88,92,80,"+",Larger);
  if(!internet.online())action(202,h-88,w-212,80,t("Internet over Wi-Fi","Интернет по Wi-Fi"),MapNetwork,true);
  else if(valid&&maps.available)button(202,h-88,w-212,80,t("Download","Скачать"),Start,true);
 }else{
  int cy=h/2;
  caption(16,cy-50,w-32,maps.stage==Maps::Failed?maps.error:maps.stage==Maps::Finished?t("Done","Готово"):maps.stage==Maps::Query?"Overpass…":"SD",1);
  d.drawRect(40,cy,w-80,16,0);
  if(maps.area.count)d.fillRect(42,cy+2,(w-84)*maps.completed/maps.area.count,12,0);
  label(14,cy+60,w-28,String(maps.completed)+" / "+String(maps.area.count),body,1);
  if(maps.working())button(14,h-96,w-28,84,t("Cancel","Отмена"),Stop);
 }
}
void tap(int c){
 switch(c){
 case Open:sheet=Menu;break;
 case Close:sheet=sheet==Area?Menu:Closed;break;
 case Normal:case Mono:mono=c==Mono;break;
 case Peers:peers=!peers;pinId=0;break;
 case Relays:relays=!relays;pinId=0;break;
 case Names:names=!names;break;
 case Trail:trail=!trail;break;
 case Region:sheet=maps.working()?Progress:Area;break;
 case Smaller:side=max(64,side-32);break;
 case Larger:side=min(192,side+32);break;
 case Start:if(maps.download(box))sheet=Progress;else notice(t("Busy","Занято"),bad);break;
 case Stop:maps.cancelRegion();sheet=Closed;break;
 case Live:if(maps.setStyle(Maps::Standard))sheet=Closed;else notice(t("Busy","Занято"),bad);break;
 }
 if(c>=Normal&&c<=Trail){
  Preferences prefs;
  if(prefs.begin("mm-map",false)){
   prefs.putUChar("layers",mono|(peers<<1)|(relays<<2)|(names<<3)|(trail<<4));prefs.end();
  }
 }
}
}
