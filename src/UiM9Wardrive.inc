// WarDrive of the M9 (docs/wardrive.md): a trip with one button, the history of trips, the antennas and their
// comparison. Trips and antennas are WardriveTrips.h, the picture on the map is UiM9Heat.inc, the upload to
// MeshCoreTel is wdshare (UiM9WardriveShare.inc). Included by Ui.cpp inside its namespace, after UiM9Field.inc.
namespace wdui {
namespace heat=field::heat;
using wdtrips::Trip;using wdtrips::Pick;
enum Layer:uint8_t {Dash,Start,Trips,Options,Compare,Detail,Choose,Filter};
enum Ask:uint8_t {NoAsk,AskFinish,AskDelete,AskAntenna};
enum Purpose:uint8_t {ForPlan,ForTrip,ForA,ForB};
enum EditOf:uint8_t {EditPlan,EditTrip,EditNew,EditAntenna};
Layer layer=Dash,origin=Dash,detailFrom=Trips; // origin: the layer under the antenna or trip choice
Ask ask=NoAsk;Purpose purpose=ForPlan;EditOf editOf=EditPlan;
int button=0,startRow=4,tripRow=0,optionRow=0,compareRow=0,actionRow=0,chooseRow=0;
uint32_t tripId=0;uint8_t editId=0;bool finished=false,asked=false; // finished: the detail follows the end of the trip
Pick sideA,sideB;bool sides=false;

// ---- Texts
String two(unsigned n){return n<10?"0"+String(n):String(n);}
String timer(uint32_t s){return String(s/3600)+":"+two(s/60%60)+":"+two(s%60);}
String duration(uint32_t s){return s<60?String(s)+t(" s"," с"):s<3600?String(s/60)+t(" min"," мин"):String(s/3600)+t(" h"," ч")+(s/60%60?" "+String(s/60%60)+t(" min"," мин"):String());}
String way(uint32_t m){return m<1000?String(m)+t(" m"," м"):String(m/1000.f,m<100000?1:0)+t(" km"," км");}
String shortCount(uint32_t n){return n<10000?String(n):String(n/1000)+"k";}
String dayText(uint32_t at){tm v;if(!localTime(at,v))return t("no date","без даты");char b[20];snprintf(b,sizeof b,"%02d.%02d.%02d %02d:%02d",v.tm_mday,v.tm_mon+1,v.tm_year%100,v.tm_hour,v.tm_min);return b;}
String modeName(uint8_t m){return m==wdtrips::MeshCoreTel?String("MeshCoreTel"):m==wdtrips::ListenPing?t("Listening and pings","Приём и пинги"):t("Listening only","Только приём");}
String modeHint(uint8_t m){return m==wdtrips::MeshCoreTel?t("Asks repeaters nearby, no channel messages","Опрос ближних репитеров, без сообщений в канал"):
 m==wdtrips::ListenPing?t("Pings go to the #wardrive channel","Пинги идут в канал #wardrive"):t("Nothing is sent","Ничего не передаётся");}
String title(){
 switch(layer){case Start:return t("New trip","Новая поездка");case Trips:return t("Trips","Поездки");case Options:return t("Wardrive options","Опции WarDrive");
 case Compare:return t("Compare antennas","Сравнение антенн");case Detail:return finished?t("Trip finished","Поездка завершена"):t("Trip","Поездка");
 case Choose:return purpose==ForA||purpose==ForB?t("What to compare","Что сравнить"):t("Antenna","Антенна");case Filter:return t("Repeater","Ретранслятор");default:return "WarDrive";}
}
int depth(){switch(layer){case Dash:return 0;case Detail:return 2;case Choose:case Filter:return 3;default:return 1;}}
bool answered(const String& r){if(r.startsWith("ERR")){notice(r,bad);return false;}return true;}

// ---- Pieces
// The share of measurements by SNR, red to green.
void spread(const Trip& trip,int x,int y,int w,int h){
 uint32_t all=0,sum=0;for(auto b:trip.bins)all+=b;
 if(!all){g().drawFastHLine(x,y+h/2,w,line);return;}
 int from=0;for(unsigned i=0;i<wdtrips::Bins;i++){sum+=trip.bins[i];int to=int(uint64_t(sum)*w/all);if(to>from)g().fillRect(x+from,y,to-from,h,heat::scaleColor(-42+12*int(i)));from=to;}
}
void tile(int x,int y,int w,const String& value,const String& label,uint16_t color=ink){
 panel(x,y,w,38,card,8);textCenter(x+w/2,y+17,fit(value,w-6,bold),color,bold);textCenter(x+w/2,y+31,fit(label,w-6,small),dim,small);}
void compareIcon(int cx,int cy,uint16_t c){g().fillRect(cx-7,cy-3,5,10,c);g().fillRect(cx+2,cy-7,5,14,c);g().drawFastHLine(cx-9,cy+8,19,c);}
const char* const none="";
void buttons(int y){
 auto& d=g();bool live=wdtrips::active();
 {bool focus=!button;uint16_t base=live?bad:accent,fill=focus?base:motion::blend(card,base,9);panel(8,y,105,42,fill,10);
  if(live)d.fillRect(17,y+16,10,10,focus?ink:base);else d.fillTriangle(17,y+14,17,y+28,28,y+21,focus?bg:base);
  text(35,y+26,fit(live?t("Finish","Завершить"):t("Start","Начать"),74,bold),focus?(live?ink:bg):base,bold);
  if(focus){ring(8,y,105,42,10,ink);focusCard(8,y,105,42,10);}}
 const String names[]={t("Map","Карта"),t("Trips","Поездки"),t("Compare","Сравнить"),t("Options","Опции")};const Icon icons[]={IcPin,IcFolder,IcPulse,IcGear};
 for(int i=0;i<4;i++){int x=117+i*49;bool focus=button==i+1;uint16_t fill=focus?cardHi:card;panel(x,y,48,42,fill,9);
  if(i==2)compareIcon(x+24,y+15,focus?accent:dim);else icon(icons[i],x+24,y+15,7,focus?accent:dim,fill);
  textCenter(x+24,y+36,fit(names[i],47,small),focus?ink:dim,small);if(focus){ring(x,y,48,42,9);focusCard(x,y,48,42,9);}}
}
String place(uint16_t& color){
 int32_t lat,lon;bool phone;if(wardrive::position(lat,lon,phone)){color=ok;return phone?t("Phone","Телефон"):"GPS "+String(hardware.gps.satellites.value());}
 color=warn;return config.gps?t("No fix","Нет GPS"):t("GPS off","GPS выкл");}
String troubleText(){
 if(coverage::failed())return t("MeshCoreTel log: write error","Журнал MeshCoreTel: ошибка записи");
 switch(wdtrips::trouble()){
 case wdtrips::NoCard:return t("No SD card: points stay in memory","Нет SD-карты: точки пока в памяти");
 case wdtrips::CardError:return t("SD card error: points stay in memory","Ошибка SD: точки пока в памяти");
 case wdtrips::LogError:return t("Read error","Ошибка чтения");
 case wdtrips::CoverageLost:return t("The MeshCoreTel trip ended at the restart","Поездка MeshCoreTel прервана перезапуском");
 default:return "";}
}
void drawDash(){
 const bool asking=wardrive::pinging()||m9discovery::pending();
 auto& d=g();const Trip* trip=wdtrips::active();uint16_t gpsColor;String gps=place(gpsColor);String trouble=troubleText();
 panel(8,25,304,63,trip?cardHi:card,11);
 if(trip){
  uint32_t beat=millis()%2000;int glow=mo::enabled()&&mo::mode==mo::Full?int(16-16*cosf(beat*float(M_PI)/1000)):0;
  d.fillCircle(23,41,7,motion::blend(cardHi,bad,glow/3));d.fillCircle(23,41,4,bad);
  text(36,45,fit(heat::tripName(*trip),150,bold),ink,bold);textRight(300,45,fit(trip->antenna?heat::antennaName(trip->antenna):modeName(trip->mode),108,small),dim,small);
  text(18,77,timer(trip->seconds),ink,big);textRight(300,77,way(trip->metres),accent,big);
  const wardrive::Repeater* list;unsigned heard=0;for(unsigned i=wardrive::repeaters(list);i--;)heard+=(millis()-list[i].at)/1000<=trip->seconds; // of this trip
  tile(8,92,73,shortCount(trip->points),t("points","точки"));
  tile(85,92,73,trip->mode==wdtrips::Listen?String("-"):String(trip->heard)+"/"+String(trip->pings),t("answers","ответы"),!trip->pings?dim:trip->heard*2>=trip->pings?ok:warn);
  tile(162,92,73,String(heard),t("repeaters","репитеры"));
  tile(239,92,73,gps,t("position","позиция"),gpsColor);
 }else{
  auto& plan=wdtrips::plan();icon(IcTower,34,56,12,accent,card);
  text(62,47,t("Ready to drive","Готов к поездке"),ink,bold);
  text(62,64,fit(heat::antennaName(plan.antenna)+" · "+modeName(plan.mode),238),dim);
  text(62,79,gpsColor==ok?gps:t("Points need GPS or the phone's position","Для точек нужен GPS или позиция телефона"),gpsColor,small);
  uint64_t metres=0;uint32_t points=0;for(unsigned i=0;i<wdtrips::count();i++){metres+=wdtrips::at(i)->metres;points+=wdtrips::at(i)->points;}
  tile(8,92,99,String(wdtrips::count()),t("trips","поездки"));tile(111,92,98,way(metres),t("driven","пройдено"));tile(213,92,99,shortCount(points),t("points","точки"));
 }
 panel(8,134,304,35,card,9);
 if(trouble.length()){d.fillCircle(24,151,8,warn);textCenter(24,156,"!",bg,bold);text(40,155,fit(trouble,264),warn);}
 else if(trip){
  int8_t tail[wdtrips::TailSize];unsigned n=wdtrips::tail(tail);
  if(!n)text(asking?40:20,155,fit(gpsColor==ok?t("Listening for repeaters...","Слушаю ретрансляторы..."):t("Waiting for a position...","Жду позицию..."),250),dim);
  for(unsigned i=0;i<n;i++){int x=300-(n-i)*4;if(tail[i]==-128){d.drawRect(x,160,3,3,dim);continue;}
   int h=constrain((tail[i]+60)*27/110,2,27);d.fillRect(x,164-h,3,h,heat::scaleColor(tail[i]));}
  if(asking)spinner(27,151,7,accent,card);
 }else if(const Trip* last=wdtrips::at(0)){
  text(18,148,fit(heat::tripName(*last),150,bold),ink,bold);textRight(302,148,dayText(last->started),dim,small);
  text(18,162,fit(way(last->metres)+" · "+duration(last->seconds),130,small),dim,small);spread(*last,152,156,150,6);
 }else text(20,155,fit(t("Trips will be kept here","Здесь появятся поездки"),280),faint);
 buttons(173);
 const String actions[]={trip?t("Finish","Завершить"):t("Start","Начать"),t("Map","Карта"),t("Trips","Поездки"),t("Compare","Сравнить"),t("Options","Опции")};
 if(trip&&trip->mode!=wdtrips::Listen)footer({{"OK",actions[button]},{"P",trip->mode==wdtrips::MeshCoreTel?t("Ask now","Опросить"):t("Ping now","Пинг")},{"BACK",t("Back","Назад")}});
 else footer({{"OK",actions[button]},{"<>",t("Select","Выбор")},{"BACK",t("Back","Назад")}});
}
void field2(int y,int h,bool focus,const String& name,const String& value,bool turn){
 listRow(y,h,focus);int x=300;
 if(turn){if(focus){tri(296,y+h/2,1,3,accent);}x=288;}
 String v=fit(value,150,bold);text(20,y+h/2+5,fit(name,x-measure(v,bold)-36),focus?ink:dim);textRight(x,y+h/2+5,v,focus?accent:ink,bold);if(turn&&focus)tri(x-measure(v,bold)-9,y+h/2,3,3,accent);
}
void drawStart(){
 auto& plan=wdtrips::plan();
 field2(26,29,startRow==0,t("Antenna","Антенна"),heat::antennaName(plan.antenna),false);
 field2(56,29,startRow==1,t("Name","Название"),plan.name[0]?String(plan.name):t("by number","по номеру"),false);
 field2(86,29,startRow==2,t("Mode","Режим"),modeName(plan.mode),true);
 field2(116,29,startRow==3,plan.mode==wdtrips::Listen?t("New point every","Точка через"):t("Ping every","Пинг через"),way(plan.mode==wdtrips::Listen?max(25,wardrive::settings.distance/4):wardrive::settings.distance),true);
 textCenter(160,159,fit(plan.mode==wdtrips::MeshCoreTel&&!hardware.sdOk?t("MeshCoreTel needs an SD card","Для MeshCoreTel нужна SD-карта"):modeHint(plan.mode),300,small),plan.mode==wdtrips::MeshCoreTel&&!hardware.sdOk?warn:dim,small);
 bool focus=startRow==4;panel(8,170,304,44,focus?accent:motion::blend(card,accent,9),12);textCenter(160,197,t("Start the trip","Начать поездку"),focus?bg:accent,bold);
 if(focus){ring(8,170,304,44,12,ink);focusCard(8,170,304,44,12);}
 if(startRow==2||startRow==3)footer({{"<>",t("Change","Изменить")},{"BACK",t("Back","Назад")}});
 else footer({{"OK",startRow==4?t("Start","Начать"):t("Select","Выбор")},{"BACK",t("Back","Назад")}});
}
int tripRows(){return wdtrips::count()+(wdtrips::looseCount()?1:0);}
void drawTrips(){
 int rows=tripRows();tripRow=constrain(tripRow,0,max(0,rows-1));selected=tripRow;
 if(!rows){icon(IcFolder,160,95,14,faint);textCenter(160,130,t("No trips yet","Поездок пока нет"),dim,bold);textCenter(160,148,fit(t("Start one on the WarDrive screen","Начните первую на экране WarDrive"),300),faint);footer({{"BACK",t("Back","Назад")}});return;}
 int first=constrain(tripRow-2,0,max(0,rows-4));
 for(int i=first;i<rows&&i<first+4;i++){
  int y=24+(i-first)*49;bool focus=i==tripRow;listRow(y,47,focus);
  if(i==int(wdtrips::count())){text(20,y+19,t("Outside trips","Вне поездок"),ink,bold);text(20,y+36,count(wdtrips::looseCount(),"point","points","точка","точки","точек"),dim,small);continue;}
  const Trip& trip=*wdtrips::at(i);bool live=&trip==wdtrips::active();
  if(live)g().fillCircle(24,y+14,4,bad);
  text(live?34:20,y+18,fit(heat::tripName(trip),live?156:170,bold),ink,bold);textRight(300,y+17,live?t("recording","запись"):dayText(trip.started),live?bad:dim,small);
  text(20,y+31,fit(way(trip.metres)+" · "+duration(trip.seconds)+" · "+shortCount(trip.points)+t(" pts"," тч"),176,small),dim,small);
  textRight(300,y+31,fit(heat::antennaName(trip.antenna),100,small),trip.antenna?accent:faint,small);
  spread(trip,20,y+38,280,4);
 }
 scrollbar(first,4,rows,24,193);
 footer({{"OK",t("Open","Открыть")},{"M",t("On map","На карте")},{"DEL",t("Remove","Удалить")},{"BACK",t("Back","Назад")}});
}
enum Act:uint8_t {ActMap,ActCompare,ActRename,ActAntenna,ActShare,ActDelete};
unsigned acts(const Trip& trip,Act* out){
 unsigned n=0;out[n++]=ActMap;out[n++]=ActCompare;out[n++]=ActRename;out[n++]=ActAntenna;
 if(trip.mode==wdtrips::MeshCoreTel&&!(trip.flags&wdtrips::Recording))out[n++]=ActShare;
 out[n++]=ActDelete;return n;}
String actName(Act a){switch(a){case ActMap:return t("On map","На карте");case ActCompare:return t("Compare","Сравнить");case ActRename:return t("Rename","Переименовать");case ActAntenna:return t("Antenna","Антенна");case ActShare:return "MeshCoreTel";default:return t("Remove","Удалить");}}
void drawDetail(){
 auto& d=g();const Trip* trip=wdtrips::find(tripId);if(!trip){layer=Trips;drawTrips();return;}
 panel(8,25,304,50,card,10);text(18,42,fit(heat::tripName(*trip),180,bold),ink,bold);textRight(302,42,dayText(trip->started),dim,small);
 text(18,57,fit(heat::antennaName(trip->antenna)+" · "+modeName(trip->mode),284),trip->antenna?accent:dim);
 char radio[48];snprintf(radio,sizeof radio,"%.3f / %.4g / SF%u · %d dBm",trip->frequency/1e6,trip->bandwidth/10.,unsigned(trip->sf),int(trip->power));
 text(18,69,radio,faint,small);
 bool saved=wdtrips::saved(trip->id);uint32_t lost=wdtrips::missing(trip->id);textRight(302,69,lost?t("Lost points","Потеряно точек")+String(" · ")+String(lost):saved?t("on the SD card","на SD-карте"):t("not on the card yet","ещё не на карте"),saved&&!lost?faint:warn,small);
 tile(8,79,73,way(trip->metres),t("way","путь"));tile(85,79,73,trip->seconds<3600?String(trip->seconds/60)+t(" min"," мин"):String(trip->seconds/3600)+":"+two(trip->seconds/60%60),t("time","время"));
 tile(162,79,73,shortCount(trip->points),t("points","точки"));
 tile(239,79,73,trip->pings?String(trip->heard*100/trip->pings)+"%":String("-"),t("answers","ответы"),!trip->pings?dim:trip->heard*2>=trip->pings?ok:warn);
 panel(8,121,304,38,card,8);uint32_t peak=1,all=0;for(auto b:trip->bins){peak=max<uint32_t>(peak,b);all+=b;}
 for(unsigned i=0;all&&i<wdtrips::Bins;i++){int x=52+i*31,h=trip->bins[i]?max(2,int(trip->bins[i]*20/peak)):1;d.fillRoundRect(x,146-h,28,h,h>4?2:0,trip->bins[i]?heat::scaleColor(-42+12*int(i)):line);
  if(i)textCenter(x-2,156,String(-12+int(i)*3),faint,small);}
 text(18,all?146:143,all?"SNR":t("No signal measurements","Замеров сигнала нет"),dim,small);
 Act list[6];unsigned n=acts(*trip,list);actionRow=constrain(actionRow,0,int(n)-1);
 for(unsigned i=0;i<n;i++){int w=n==6?98:n==5&&i>2?149:98,x=n==5&&i>2?8+(i-3)*155:8+(i%3)*103,y=163+i/3*28;bool focus=int(i)==actionRow;uint16_t fill=focus?cardHi:card;
  panel(x,y,w,25,fill,8);if(focus){ring(x,y,w,25,8,list[i]==ActDelete?bad:accent);focusCard(x,y,w,25,8);}
  String name=actName(list[i]);const Face& f=measure(name)>w-8?small:body;textCenter(x+w/2,y+16,fit(name,w-8,f),list[i]==ActDelete?bad:list[i]==ActShare?accent:focus?ink:dim,f);}
 footer({{"OK",t("Select","Выбор")},{"<>",t("Actions","Действия")},{"BACK",finished?t("Done","Готово"):t("Back","Назад")}});
}
// ---- Comparison
String sideName(const Pick& p){return heat::pickName(p);}
void defaults(){
 if(sides)return;
 sides=true;sideA=sideB=Pick();uint8_t first=0;
 for(unsigned i=0;i<wdtrips::count();i++){uint8_t a=wdtrips::at(i)->antenna;if(!a||a==first)continue;
  Pick p;p.scope=Pick::OneAntenna;p.antenna=a;if(!first){first=a;sideA=p;}else{sideB=p;return;}}
 if(wdtrips::count()>1){sideA=sideB=Pick();sideA.scope=sideB.scope=Pick::OneTrip;sideA.trip=wdtrips::at(0)->id;sideB.trip=wdtrips::at(1)->id;}
}
bool comparable(){return wdtrips::count()>1&&!(sideA==sideB)&&sideA.scope!=Pick::All&&sideB.scope!=Pick::All;}
void ensure(){
 if(!comparable())return;
 if(heat::versus&&heat::pickA==sideA&&heat::pickB==sideB&&wdtrips::grid())return;
 if(asked)return;
 asked=true;heat::versus=true;heat::pickA=sideA;heat::pickB=sideB;heat::viewLevel=-1;heat::ask();
}
void leaveCompare(){if(!heat::versus)return;heat::versus=false;heat::pickA=Pick();heat::viewLevel=-1;if(!heat::on)wdtrips::release();}
void drawCompare(){
 auto& d=g();defaults();ensure();
 for(int i=0;i<2;i++){int x=8+i*154;bool focus=compareRow==i;uint16_t c=i?heat::deltaColor(-24):heat::deltaColor(24);panel(x,25,150,34,focus?cardHi:card,9);
  d.fillCircle(x+16,42,9,c);textCenter(x+16,47,i?"B":"A",bg,bold);const Pick& p=i?sideB:sideA;text(x+31,46,fit(p.scope==Pick::All?t("Choose","Выберите"):sideName(p),112),focus?ink:dim);if(focus){ring(x,25,150,34,9);focusCard(x,25,150,34,9);}}
 field2(62,24,compareRow==2,t("Repeater","Ретранслятор"),heat::filterName(),false);
 panel(8,89,304,96,card,10);
 bool ready=false;
 if(!comparable())textCenter(160,139,fit(wdtrips::count()<2?t("Two trips are needed","Нужны две поездки"):t("Choose two different sides","Выберите две разные стороны"),288),dim);
 else if(!wdtrips::grid())textCenter(160,139,t("Not enough memory","Недостаточно памяти"),bad);
 else if(wdtrips::loading()){spinner(160,120,8,accent,card);textCenter(160,150,t("Reading trips...","Читаю поездки...")+" "+String(int(wdtrips::progress()*100))+"%",dim);}
 else if(heat::refresh(millis())){
  ready=true;const auto& r=heat::result;auto verdict=r.verdict();using C=wdgrid::Comparison;
  if(!r.cells){textCenter(160,128,t("No common places","Общих мест нет"),ink,bold);textCenter(160,147,fit(t("Drive the same streets with both antennas","Проедьте одними улицами с обеими антеннами"),292,small),dim,small);}
  else{
   String head=verdict==C::TooFew?t("Too little data","Мало данных"):verdict==C::Equal?t("No clear difference","Явной разницы нет"):verdict==C::BetterA?t("A is better","A лучше"):t("B is better","B лучше");
   uint16_t hc=verdict==C::BetterA?heat::deltaColor(24):verdict==C::BetterB?heat::deltaColor(-24):ink;
   text(18,107,fit(head,190,bold),hc,bold);textRight(302,107,String(fabsf(r.mean),1)+" ±"+String(2*r.spread,1)+t(" dB"," дБ"),hc,bold);
   text(18,122,fit("A "+heat::signedDb(r.a*4)+"   B "+heat::signedDb(r.b*4),160,small),dim,small);textRight(302,122,count(r.cells,"common place","common places","общее место","общих места","общих мест"),dim,small);
   unsigned peak=1;for(auto b:r.bins)peak=max(peak,b);
   for(int i=0;i<9;i++){int x=18+i*32,h=r.bins[i]?max(2,int(r.bins[i]*28/peak)):1;d.fillRoundRect(x,160-h,28,h,h>4?2:0,r.bins[i]?heat::deltaColor((i-4)*8):line);}
   text(18,172,t("< B better","< лучше B"),heat::deltaColor(-24),small);textRight(302,172,t("A better >","лучше A >"),heat::deltaColor(24),small);
   auto radios=wdtrips::radios();String note=wdtrips::loadFailed()?t("The SD card was not read whole","SD-карта прочитана не полностью"):!radios.same?t("Different radio settings: not comparable","Разные настройки радио: сравнение неточно"):!radios.power&&r.pings[0]?t("Different power: answers differ by it","Разная мощность влияет на ответы"):
    r.pings[0]&&r.pings[1]?t("Answers: ","Ответы: ")+"A "+String(r.heard[0]*100/r.pings[0])+"%  B "+String(r.heard[1]*100/r.pings[1])+"%":String();
   textCenter(160,181,fit(note,290,small),wdtrips::loadFailed()||!radios.same||!radios.power?warn:dim,small);
  }
 }
 bool focus=compareRow==3,map=ready&&heat::result.cells;panel(8,189,304,27,focus?(map?accent:cardHi):card,9);textCenter(160,207,t("Difference on the map","Разница на карте"),!map?faint:focus?bg:accent,bold);
 if(focus){ring(8,189,304,27,9,ink);focusCard(8,189,304,27,9);}
 footer({{"OK",compareRow==3?t("Map","Карта"):t("Select","Выбор")},{"X",t("Swap","Поменять")},{"BACK",t("Back","Назад")}});
}
// ---- Choice of an antenna (with editing) or of a side of the comparison
int antennaRows(){return wdtrips::antennas()+1+(wdtrips::antennas()<wdtrips::MaxAntennas);}
int chooseRows(){return purpose>=ForA?int(heat::pickRows())-1:antennaRows();} // without "all trips"
void drawChoose(){
 int rows=chooseRows();chooseRow=constrain(chooseRow,0,max(0,rows-1));selected=chooseRow;int first=constrain(chooseRow-3,0,max(0,rows-6));bool side=purpose>=ForA;
 for(int i=first;i<rows&&i<first+6;i++){
  int y=25+(i-first)*32;bool focus=i==chooseRow;listRow(y,30,focus);
  if(side){Pick p=heat::pickAt(i+1);bool chosen=p==(purpose==ForA?sideA:sideB);const Trip* trip=p.scope==Pick::OneTrip?wdtrips::find(p.trip):nullptr;
   icon(p.scope==Pick::OneAntenna?IcTower:IcFolder,24,y+15,6,chosen?accent:faint,focus?cardHi:bg);text(40,y+19,fit(sideName(p),170,bold),focus?ink:dim,bold);
   unsigned n=0;if(!trip)for(unsigned k=0;k<wdtrips::count();k++)n+=p.scope==Pick::OneAntenna&&wdtrips::at(k)->antenna==p.antenna;
   textRight(300,y+19,trip?dayText(trip->started):n?count(n,"trip","trips","поездка","поездки","поездок"):String(),faint,small);continue;}
  int known=wdtrips::antennas();
  if(i==known+1){g().fillRect(18,y+14,13,3,accent);g().fillRect(23,y+9,3,13,accent);text(40,y+19,t("New antenna","Новая антенна"),ink,bold);continue;}
  uint8_t id=i?wdtrips::antenna(i-1)->id:0;const Trip* trip=wdtrips::find(tripId);bool chosen=id==(purpose==ForPlan?wdtrips::plan().antenna:trip?trip->antenna:0);
  g().drawCircle(24,y+15,6,chosen?accent:faint);if(chosen)g().fillCircle(24,y+15,3,accent);text(40,y+19,fit(heat::antennaName(id),240,bold),focus?ink:dim,bold);
 }
 scrollbar(first,6,rows,25,190);
 bool named=!side&&chooseRow>0&&chooseRow<=int(wdtrips::antennas());
 if(named)footer({{"OK",t("Choose","Выбрать")},{"E",t("Rename","Имя")},{"DEL",t("Remove","Удалить")},{"BACK",t("Back","Назад")}});
 else footer({{"OK",t("Choose","Выбрать")},{"BACK",t("Back","Назад")}});
}
const uint16_t distances[]={50,100,200,300,500,1000,2000,5000},intervals[]={15,30,60,120,300,600,1800,3600};
template<size_t N> uint16_t step(const uint16_t (&list)[N],uint16_t now,int dir){
 if(dir>0){for(auto v:list)if(v>now)return v;return list[0];}
 for(int i=N;i--;)if(list[i]<now)return list[i];return list[N-1];}
bool setNumber(const char* key,int v){StaticJsonDocument<96> d;d["action"]="settings";d[key]=v;return answered(wardrive::command(d.as<JsonObjectConst>()));}
bool setFlag(const char* key,bool v){StaticJsonDocument<96> d;d["action"]="settings";d[key]=v;return answered(wardrive::command(d.as<JsonObjectConst>()));}
bool netsOn(){return wdtrips::active()?wardrive::settings.nets:wdtrips::plan().nets;}
void drawOptions(){
 const auto& s=wardrive::settings;
 field2(26,29,optionRow==0,t("Ping every","Пинг через"),way(s.distance),true);
 field2(56,29,optionRow==1,t("Not more often than","Не чаще"),duration(s.interval),true);
 field2(86,29,optionRow==2,"Wi-Fi + Bluetooth",flag(netsOn()),true);
 field2(116,29,optionRow==3,t("Coordinates in pings","Координаты в пинге"),flag(s.coords),true);
 const String hints[]={t("Also the step of listening: a quarter of it","Шаг приёма вчетверо меньше"),t("For channel pings and MeshCoreTel","Для пингов и MeshCoreTel"),
  t("The radar also logs access points and devices","Радар запишет точки доступа и устройства"),t("Everyone in #wardrive will see your position","Вашу позицию увидят все в #wardrive")};
 String lines[2];unsigned n=wrap(hints[optionRow],lines,2,280);panel(8,152,304,20+n*15,card,9);for(unsigned i=0;i<n;i++)text(20,170+i*15,lines[i],optionRow==3&&s.coords?warn:dim);
 footer({{"<>",t("Change","Изменить")},{"BACK",t("Back","Назад")}});
}
void draw(){
 if(wdshare::draw()){mo::cur.fileDepth=4;return;}
 mo::cur.fileDepth=depth();
 switch(layer){
 case Dash:drawDash();break;case Start:drawStart();break;case Trips:drawTrips();break;case Options:drawOptions();break;case Compare:drawCompare();break;
 case Detail:drawDetail();break;case Choose:drawChoose();break;
 case Filter:heat::tab=0;heat::drawChoice(false);break;
 }
 if(ask==NoAsk)return;
 const Trip* trip=ask==AskFinish?wdtrips::active():wdtrips::find(tripId);
 if(ask==AskFinish)tonesui::drawQuestion(t("Finish the trip?","Завершить поездку?"),trip?duration(trip->seconds)+" · "+way(trip->metres)+" · "+count(trip->points,"point","points","точка","точки","точек"):String(),t("Go on","Продолжить"),t("Finish","Завершить"));
 else if(ask==AskDelete)tonesui::drawQuestion(t("Delete the trip and its file?","Удалить поездку и файл?"),trip?heat::tripName(*trip):String(),t("Cancel","Отмена"),t("Remove","Удалить"));
 else tonesui::drawQuestion(t("Delete the antenna?","Удалить антенну?"),heat::antennaName(editId)+" · "+t("trips stay","поездки останутся"),t("Cancel","Отмена"),t("Remove","Удалить"));
}

// ---- Editing of names (the common text field of Ui.cpp)
String editTitle(){return editOf==EditNew||editOf==EditAntenna?t("Antenna name","Название антенны"):t("Trip name","Название поездки");}
unsigned editLimit(){return editOf==EditNew||editOf==EditAntenna?wdtrips::AntennaName:wdtrips::TripName;}
void beginEdit(EditOf what,const String& value){editOf=what;edit=value;editing=true;lastSpace=0;}
void useAntenna(uint8_t id){if(purpose==ForPlan)wdtrips::plan().antenna=id;else wdtrips::setAntenna(tripId,id);layer=origin;}
void editSave(){
 String value=edit;value.trim();
 if(editOf==EditPlan){auto& name=wdtrips::plan().name;memset(name,0,sizeof name);strlcpy(name,value.c_str(),sizeof name);}
 else if(editOf==EditTrip){if(!wdtrips::rename(tripId,value)){notice(t("Name not accepted","Имя не подходит"),bad);return;}notice(t("Name saved","Имя сохранено"),ok);}
 else if(editOf==EditAntenna){if(!wdtrips::renameAntenna(editId,value)){notice(t("Empty or taken name","Имя пустое или занято"),bad);return;}notice(t("Name saved","Имя сохранено"),ok);}
 else{uint8_t id=wdtrips::addAntenna(value);if(!id){notice(t("Enter a name","Введите название"),bad);return;}useAntenna(id);}
 editing=false;
}

// ---- Keys
void open(){layer=Dash;ask=NoAsk;finished=false;button=0;}
void show(Layer next){layer=next;asked=false;dirty=true;}
void toMap(const Pick& a,const Pick* b,bool whole){heat::open(a,b,whole);if(heat::on)change(Map);}
void openTrip(uint32_t id,Layer from,bool done){tripId=id;detailFrom=from;finished=done;actionRow=0;show(Detail);}
void startTrip(){
 switch(wdtrips::start()){
 case wdtrips::Ok:{int32_t lat,lon;bool phone;show(Dash);button=0;bool here=wardrive::position(lat,lon,phone);
  heat::versus=false;heat::pickA=Pick();heat::viewLevel=-1;if(!heat::on)heat::set(true,false);else heat::ask();
  notice(here?t("The trip has started","Поездка началась"):t("Started: waiting for a position","Начали: жду позицию"),here?ok:warn);break;}
 case wdtrips::ListFull:notice(t("100 trips: delete an old one","100 поездок: удалите старую"),warn);break;
 case wdtrips::NoSd:notice(t("MeshCoreTel needs a working SD card","Для MeshCoreTel нужна рабочая SD-карта"),bad);break;
 default:show(Dash);}
}
void pingNow(){
 const Trip* trip=wdtrips::active();if(!trip||trip->mode==wdtrips::Listen)return; // listening sends nothing
 int32_t lat,lon;bool phone;if(!wardrive::position(lat,lon,phone)){notice(t("No position yet","Позиции пока нет"),warn);return;}
 bool sent=trip->mode==wdtrips::MeshCoreTel?m9discovery::ping():wardrive::ping();
 notice(sent?t("Ping queued","Пинг в очереди"):t("Wait a little before the next ping","Подождите немного перед пингом"),sent?accent:warn);
}
void act(Act a){
 const Trip* trip=wdtrips::find(tripId);if(!trip)return;
 Pick p;p.scope=Pick::OneTrip;p.trip=tripId;
 switch(a){
 case ActMap:toMap(p,nullptr,true);break;
 case ActCompare:sides=true;sideA=p;
  if(sideB==p||sideB.scope==Pick::All){sideB=Pick();for(unsigned i=0;i<wdtrips::count()&&sideB.scope==Pick::All;i++)if(wdtrips::at(i)->id!=tripId){sideB.scope=Pick::OneTrip;sideB.trip=wdtrips::at(i)->id;}}
  compareRow=1;show(Compare);break;
 case ActRename:beginEdit(EditTrip,trip->name);break;
 case ActAntenna:purpose=ForTrip;origin=Detail;chooseRow=0;for(unsigned i=0;i<wdtrips::antennas();i++)if(wdtrips::antenna(i)->id==trip->antenna)chooseRow=i+1;show(Choose);break;
 case ActShare:wdshare::open(tripId);break;
 case ActDelete:if(trip==wdtrips::active())notice(t("Finish the trip first","Сначала завершите поездку"),warn);else{ask=AskDelete;tonesui::choice=0;}break;
 }
}
bool askKey(int k){
 if(k==KeyLeft||k==KeyRight||k==KeyUp||k==KeyDown)tonesui::choice=!tonesui::choice;
 else if(k==KeyBack)ask=NoAsk;
 else if(k==Enter){
  Ask was=ask;ask=NoAsk;if(!tonesui::choice)return true;
  if(was==AskFinish){if(uint32_t id=wdtrips::finish())openTrip(id,Dash,true);}
  else if(was==AskDelete){bool done=wdtrips::remove(tripId);notice(done?t("Trip deleted","Поездка удалена"):!hardware.sdOk?t("Insert its SD card first","Сначала вставьте SD-карту"):t("Not deleted: try again later","Не удалено: повторите позже"),done?ok:bad);if(done&&layer==Detail)show(detailFrom);}
  else{wdtrips::removeAntenna(editId);sides=false;}
 }
 return true;
}
void dashKey(int k){
 if(k==KeyLeft||k==KeyUp)button=(button+4)%5;
 else if(k==KeyRight||k==KeyDown)button=(button+1)%5;
 else if(k=='p')pingNow();
 else if(k==Enter)switch(button){
 case 0:if(wdtrips::active()){ask=AskFinish;tonesui::choice=1;}else{startRow=4;show(Start);}break;
 case 1:if(heat::versus)heat::choose(Pick());toMap(heat::pickA,nullptr,false);break;
 case 2:tripRow=0;show(Trips);break;
 case 3:compareRow=0;show(Compare);break;
 default:optionRow=0;show(Options);
 }
}
void startKey(int k){
 auto& plan=wdtrips::plan();int dir=k==KeyRight?1:k==KeyLeft?-1:0;
 if(k==KeyUp||k==KeyDown)startRow=(startRow+(k==KeyDown?1:4))%5;
 else if(startRow==2&&(dir||k==Enter))plan.mode=(plan.mode+(dir<0?2:1))%3;
 else if(startRow==3&&(dir||k==Enter))setNumber("distance",step(distances,wardrive::settings.distance,dir<0?-1:1));
 else if(k!=Enter)return;
 else if(startRow==0){purpose=ForPlan;origin=Start;chooseRow=0;for(unsigned i=0;i<wdtrips::antennas();i++)if(wdtrips::antenna(i)->id==plan.antenna)chooseRow=i+1;show(Choose);}
 else if(startRow==1)beginEdit(EditPlan,plan.name);
 else if(startRow==4)startTrip();
}
void tripsKey(int k){
 int rows=tripRows();if(!rows)return;
 bool loose=tripRow>=int(wdtrips::count());Pick p;p.scope=Pick::OneTrip;p.trip=loose?wdtrips::Loose:wdtrips::at(tripRow)->id;
 if(k==KeyUp||k==KeyDown)tripRow=(tripRow+rows+(k==KeyDown?1:-1))%rows;
 else if(k=='m'||(k==Enter&&loose))toMap(p,nullptr,true);
 else if(k==Enter)openTrip(p.trip,Trips,false);
 else if(k==Erase&&!loose){tripId=p.trip;act(ActDelete);}
}
void detailKey(int k){
 const Trip* trip=wdtrips::find(tripId);if(!trip)return;
 Act list[6];int n=acts(*trip,list);actionRow=min(actionRow,n-1);
 if(k==KeyLeft)actionRow=(actionRow+n-1)%n;
 else if(k==KeyRight)actionRow=(actionRow+1)%n;
 else if(k==KeyDown||k==KeyUp){int to=actionRow+(k==KeyDown?3:-3);if(to>=0)actionRow=to<n?to:actionRow<3?n-1:actionRow;}
 else if(k==Erase)act(ActDelete);
 else if(k==Enter)act(list[actionRow]);
}
void compareKey(int k){
 if(k==KeyLeft||k==KeyRight){if(compareRow<2)compareRow=!compareRow;}
 else if(k==KeyDown)compareRow=compareRow<2?2:3;
 else if(k==KeyUp)compareRow=compareRow==3?2:0;
 else if(k=='x'){std::swap(sideA,sideB);asked=false;}
 else if(k==Enter){
  if(compareRow<2){purpose=compareRow?ForB:ForA;origin=Compare;chooseRow=0;for(unsigned i=1;i<heat::pickRows();i++)if(heat::pickAt(i)==(compareRow?sideB:sideA))chooseRow=i-1;
   if(!chooseRows()){notice(t("No trips yet","Поездок пока нет"),warn);return;}show(Choose);}
  else if(compareRow==2){if(!wdtrips::grid()||wdtrips::loading())return;heat::row=0;show(Filter);}
  else if(comparable()&&wdtrips::grid()&&!wdtrips::loading()&&heat::result.cells)toMap(sideA,&sideB,true);
 }
}
void chooseKey(int k){
 int rows=chooseRows(),known=wdtrips::antennas();if(!rows)return;
 if(k==KeyUp||k==KeyDown){chooseRow=(chooseRow+rows+(k==KeyDown?1:-1))%rows;return;}
 if(purpose>=ForA){if(k==Enter){(purpose==ForA?sideA:sideB)=heat::pickAt(chooseRow+1);show(Compare);}return;}
 bool named=chooseRow>0&&chooseRow<=known;if(named)editId=wdtrips::antenna(chooseRow-1)->id;
 if(k=='n'||(k==Enter&&chooseRow==known+1)){if(known==int(wdtrips::MaxAntennas))notice(t("12 antennas at most","Не больше 12 антенн"),warn);else beginEdit(EditNew,"");}
 else if(k==Enter)useAntenna(named?editId:0);
 else if(named&&k=='e')beginEdit(EditAntenna,heat::antennaName(editId));
 else if(named&&k==Erase){ask=AskAntenna;tonesui::choice=0;}
}
void optionsKey(int k){
 int dir=k==KeyLeft?-1:k==KeyRight||k==Enter?1:0;
 if(k==KeyUp||k==KeyDown)optionRow=(optionRow+(k==KeyDown?1:3))%4;
 else if(!dir)return;
 else if(optionRow==0)setNumber("distance",step(distances,wardrive::settings.distance,dir));
 else if(optionRow==1)setNumber("interval",step(intervals,wardrive::settings.interval,dir));
 else if(optionRow==2){bool want=!netsOn();wdtrips::plan().nets=want;if(wdtrips::active())setFlag("nets",want);}
 else setFlag("coords",!wardrive::settings.coords);
}
bool key(int k){
 if(wdshare::key(k))return true;
 if(k==KeyHome||k==KeyMsg||k==KeyMap||k==KeySet||k==KeyAt||k==KeyAdv||k==KeyGps||k==KeyMic){ask=NoAsk;if(k!=KeyMic&&k!=KeyGps)leaveCompare();return false;}
 if(k>='A'&&k<='Z')k+=32;
 if(ask!=NoAsk)return askKey(k);
 if(k==KeyBack){
  if(layer==Dash)return false;
  if(layer==Compare)leaveCompare();
  Layer to=layer==Detail?detailFrom:layer==Choose?origin:layer==Filter?Compare:Dash;finished=false;show(to);return true;}
 switch(layer){
 case Dash:dashKey(k);break;case Start:startKey(k);break;case Trips:tripsKey(k);break;case Options:optionsKey(k);break;case Compare:compareKey(k);break;
 case Detail:detailKey(k);break;case Choose:chooseKey(k);break;
 case Filter:if(k!=KeyLeft&&k!=KeyRight&&heat::choiceKey(k))show(Compare);break;
 }
 return true;
}
// Every uiTick; shown: this page is on a lit, unlocked screen.
void tick(uint32_t now,bool shown){
 wdshare::tick();if(!shown)return;
 static uint32_t seen=0,at=0;static bool loading=false;
 bool load=layer==Compare&&wdtrips::loading();if(load!=loading){loading=load;dirty=true;}
 uint32_t gap=wdtrips::active()&&layer==Dash?1000:600;
 if(now-at>=gap&&(seen!=wdtrips::revision()||load||(layer==Dash&&wdtrips::active()))){seen=wdtrips::revision();at=now;dirty=true;}
}
// The beat of the recording mark.
bool animating(){return page==WardriveView&&layer==Dash&&ask==NoAsk&&!wdshare::visible&&wdtrips::active()&&mo::enabled()&&mo::mode==mo::Full&&!locked&&!wakeOnly;}
template<class D> void status(D& d){
 static const char* const names[]={"dash","start","trips","options","compare","detail","choose","filter"};
 d["wardrive_layer"]=names[layer];d["wardrive_ask"]=int(ask);d["wardrive_trips"]=wdtrips::count();d["wardrive_recording"]=bool(wdtrips::active());d["wardrive_loading"]=wdtrips::loading();d["share"]=wdshare::visible;
#if defined(MM_UI_PREVIEW)
 if(layer==Detail)d["wardrive_trip"]=String(tripId,16);
 if(layer==Compare){d["wardrive_verdict"]=int(heat::result.verdict());d["wardrive_mean"]=fabsf(heat::result.mean);d["wardrive_cells"]=heat::result.cells;}
#endif
}
}
