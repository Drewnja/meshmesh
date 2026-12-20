#include "UiGazetteModel.inc"
namespace gazette {
void section(int x,int y,int w,const String& name){
 int n=min(w,measure(name,bold)*2+22);
 screen().fillRect(x,y,n,32,0);caption(x+6,y+23,n-12,name,1,true);
 if(n<w-8)screen().fillRect(x+n+8,y+15,w-n-8,2,0);
}
void paragraph(int x,int y,int w,String value,int lines,bool lead=false){
 String rows[9];value.replace("\n"," ");value.trim();
 auto& face=lead?bold:body;
 int zoom=lead?3:2;
 int spacing=lead?35:27;
 if(tall()&&w>400){
  int larger=zoom+1;
  int room=lead?(lines==4?3:5):3;
  if(wrap(value,rows,room+1,w/larger,face)<=unsigned(room)){
   zoom=larger;spacing=lead?46:35;lines=room;y+=lead?16:10;
  }
 }
 int n=wrap(value,rows,lines+1,w/zoom,face);
 for(int j=0;j<min(lines,n);j++){
  if(j==lines-1&&n>lines){rows[j].trim();while(rows[j].endsWith("."))rows[j].remove(rows[j].length()-1);rows[j]+="...";}
  label(x,y+j*spacing,w,rows[j],face,0,false,zoom);
 }
}
void story(int i,int x,int y,int w,int h,int lines,bool lead=false){
 auto& a=shown[i];if(!a.channel)return;
 char buf[12];tm date;
 localTime(a.stamp,date);snprintf(buf,sizeof buf,"%02d:%02d",date.tm_hour,date.tm_min);
 String by=nameOf(a.channel);if(a.author[0])by+=" / "+String(a.author);
 label(x,y+21,w-68,by,bold);
 label(x+w-64,y+21,64,buf,body,2);
 paragraph(x,y+(lead?63:53),w,a.text,lines,lead);
 spot(x,y,w,h,PaperStory,i);
}
void network(const Issue& a,int x,int y,int w){
 section(x,y,w,t("Network","Сеть"));
 auto stat=[&](int dy,const String& name,int n){
  caption(x,y+dy,w-60,name);
  caption(x+w-58,y+dy,58,String(n),2);
 };
 unsigned peak=1,total=0;
 for(unsigned n:a.hours){peak=max(peak,n);total+=n;}
 stat(65,t("Repeaters","Репитеры"),a.repeaters);
 stat(96,t("New nodes","Новые узлы"),a.fresh);
 stat(127,t("Packets","Пакеты"),total);
 for(int j=0;j<24;j++){
  int bar=max(2,int(57u*a.hours[j]/peak));
  screen().fillRect(x+j*w/24,y+198-bar,w/24-2,bar,0);
 }
 for(int j=0;j<4;j++)label(x+j*w/4,y+221,w/4,j<2?(j?"06":"00"):(j==2?"12":"18"),small);
 screen().drawFastHLine(x,y+237,w,0);
 symbol(IcPaw,x+16,y+267,14);
 if(a.petName[0]){
  label(x+44,y+275,w-98,a.petName,bold);
  label(x+w-52,y+275,52,String(a.health)+"%",body,2);
 }else caption(x+44,y+275,w-46,t("No pet","Нет питомца"));
}
void draw(){
 auto& d=screen();int w=d.width(),h=d.height();
 const auto& a=age?archive:today;
 if(choosing){
  chevron(36,34,-1);spot(0,0,72,70,KeyBack);
  label(80,48,w-100,t("Channels","Каналы"),big);
  d.fillRect(20,70,w-40,2,0);
  int step=tall()?88:58;
  for(unsigned i=0;i<meshRadio.channelCount;i++){
   auto id=meshRadio.channelList[i].id;int y=72+i*step,cy=y+step/2;
   if(i)d.drawFastHLine(20,y,w-40,0);
   d.drawRect(34,cy-14,28,28,0);d.drawRect(35,cy-13,26,26,0);
   if(enabled(id))d.fillRect(40,cy-8,16,16,0);
   label(84,cy+8,w-104,nameOf(id),bold);
   spot(0,y,w,step,PaperToggle,i);
  }
  if(meshRadio.channelCount)d.drawFastHLine(20,72+meshRadio.channelCount*step,w-40,0);
  return;
 }
 chevron(36,38,-1);spot(0,0,72,74,KeyBack);
 useFont(u8g2_font_timB24_tr);hardware.font.setForegroundColor(0);
 surface.scale=2;surface.ox=w/2-hardware.font.getUTF8Width("MeshGazette");surface.oy=60;
 hardware.font.setCursor(0,0);hardware.font.print("MeshGazette");
 symbol(IcGear,w-36,38,16);spot(w-76,0,76,74,PaperFeeds);
 d.fillRect(20,77,w-40,4,0);d.drawFastHLine(20,84,w-40,0);
 char date[32]="";time_t noon=time_t(a.day)*86400+43200;
 if(a.day){
  auto dt=gmtime(&noon);
  strftime(date,sizeof date,"%d.%m.%Y",dt);
  const char* names[]={tr("Sunday","воскресенье"),tr("Monday","понедельник"),tr("Tuesday","вторник"),tr("Wednesday","среда"),tr("Thursday","четверг"),tr("Friday","пятница"),tr("Saturday","суббота")};
  if(!failed)caption(158,112,w-316,names[dt->tm_wday],1);
 }
 caption(22,112,a.day?w/2-24:w-44,a.day?String(date):t("Clock not set","Время не установлено"));
 if(a.day)caption(w/2,112,w/2-22,failed?t("Save failed","Ошибка сохранения"):String("No. ")+String(a.day%10000),2);
 d.drawFastHLine(20,124,w-40,0);
 memcpy(shown,a.stories,sizeof shown);
 for(auto& v:shown)if(!enabled(v.channel))v={};
 if(!shown[0].channel){shown[0]=shown[1];shown[1]={};}
 int left=tall()?496:386,x=tall()?22:440,y=tall()?554:142,b=tall()?232:230;
 int right=tall()?288:700;
 if(!tall())d.drawFastVLine(424,142,316,0);
 else d.fillRect(20,534,w-40,2,0);
 d.drawFastVLine(right-15,y,316,0);
 section(22,142,left,t("Headlines","Главное"));
 if(shown[0].channel){
  story(0,22,182,left,shown[1].channel?(tall()?186:150):(tall()?345:275),shown[1].channel?(tall()?4:3):(tall()?7:6),true);
  if(shown[1].channel){
   int split=tall()?372:335;
   d.drawFastHLine(22,split,left,0);
   story(1,22,split+9,left,tall()?146:118,tall()?4:3);
  }
 }else{
  symbol(IcMail,22+left/2,tall()?256:235,32);
  label(22,tall()?343:308,left,t("No posts yet","Пока нет публикаций"),bold,1);
  action(42,tall()?376:343,left-40,68,t("Choose channels","Выбрать каналы"),PaperFeeds,true);
 }
 section(x,y,b,t("Calendar","Афиша"));
 if(shown[2].channel)story(2,x,y+40,b,a.champion[0]?150:272,a.champion[0]?4:8);
 else{
  symbol(IcHash,x+20,y+66,15);
  paragraph(x,y+112,b,t("Add #event and a date (DD.MM)","Укажите #встреча и дату (ДД.ММ)"),a.champion[0]?3:4);
 }
 if(a.champion[0]){
  section(x,y+194,b,t("Chess","Шахматы"));
  label(x,y+254,b,a.cup,bold);
  label(x,y+288,b-60,String("1. ")+a.champion);
  label(x+b-58,y+288,58,String(a.half/2)+(a.half%2?".5":""),bold,2);
 }
 network(a,right,y,w-right-22);
 d.drawFastHLine(20,h-71,w-40,0);d.fillRect(20,h-67,w-40,3,0);
 // Cache adjacent dates so redrawing the page never scans storage for each packet.
 static int cachedAge=-1,older=-1,newer=-1;
 static uint32_t cachedDay=0;
 if(cachedDay!=today.day||cachedAge!=age){
  Issue candidate;
  cachedDay=today.day;cachedAge=age;
  older=adjacent(1,candidate);newer=adjacent(-1,candidate);
 }
 auto link=[&](int index,bool back){
  if(index<0)return;
  time_t t=time_t(today.day-index)*86400+43200;
  char date[12];strftime(date,sizeof date,"%d.%m",gmtime(&t));
  chevron(back?35:w-35,h-32,back?-1:1);
  label(back?60:w-130,h-24,70,date,bold,1);
  spot(back?0:w-135,h-63,135,63,back?KeyLeft:KeyRight);
 };
 link(older,true);link(newer,false);
 action(w/2-135,h-63,270,63,t("Channels","Каналы"),PaperFeeds);
}
} // namespace gazette
