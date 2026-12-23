// Wi-Fi speed test (M9Speed.h): a public HTTPS server or tools/m9_speed.py on a PC of the local network.
// Included by Ui.cpp inside its namespace; M9Speed.h comes with Internet.h. A section of UiM9Advanced.inc, which
// describes when open(), draw(), key(), tick() and leave() are called.
namespace speedlab {
constexpr unsigned Lan=speed::ServerCount; // the source after the public servers
unsigned source=0;bool shown=false,typing=false;
String address,typed; // the PC, kept in NVS
uint32_t revision=0,redrawn=0;

bool running(){return speed::report().active();}
void load(){
 Preferences p;if(!p.begin("meshmesh-ui",true))return;
 source=min<unsigned>(p.getUChar("spd_src",0),Lan);address=p.getString("spd_ip","");p.end();
}
void store(){
 Preferences p;if(!p.begin("meshmesh-ui",false))return;
 if(p.getUChar("spd_src",0)!=source)p.putUChar("spd_src",uint8_t(source));
 if(p.getString("spd_ip","")!=address)p.putString("spd_ip",address);
 p.end();
}
void open(){load();shown=true;typing=false;dirty=true;}
void leave(){if(running())speed::cancel();shown=typing=false;}
void tick(uint32_t now){
 speed::tick(now);
 if(!shown)return;
 auto r=speed::report();
 if(r.revision!=revision||(!r.active()&&now-redrawn>=1000)){ // while idle: the signal once a second
  if(now-redrawn<100)return;
  revision=r.revision;redrawn=now;dirty=true;
 }
}
void edit(){typed=address;typing=true;}
void launch(){
 if(!internet.online()){change(NetList);return;} // BACK returns here
 if(source==Lan&&!address.length()){edit();return;}
 bool begun=source==Lan?speed::startLan(address.c_str()):speed::start(source);
 if(begun)store();else notice(t("The test did not start","Тест не запустился"),bad);
}
// The digits are printed on the letter keys of the M9 (W 1, E 2, R 3, S 4...): in the address they work without Sym.
char digit(int k){
 if((k>='0'&&k<='9')||k=='.'||k==':')return char(k);
 if(k>='A'&&k<='Z')k+=32;
 static const char keys[]="wersdfzxc";
 if(const char* at=k>='a'&&k<='z'?strchr(keys,k):nullptr)return char('1'+(at-keys));
 return k=='m'||k==' '?'.':k=='h'?':':0;
}
bool typeKey(int k){
 if(k==KeyBack)typing=false;
 else if(k==Erase){if(typed.length())typed.remove(typed.length()-1);}
 else if(k==Enter){
  uint8_t ip[4];uint16_t port;
  if(!speed::parseAddress(typed.c_str(),ip,port)){notice(t("Enter a local address, e.g. 192.168.1.5","Введите локальный адрес, например 192.168.1.5"),bad);return true;}
  address=typed;typing=false;store();
 }else if(char c=digit(k)){if(typed.length()<21)typed+=c;}
 return true;
}
// False: the page is left (back to the advanced settings). BACK first closes the address and stops a running test.
bool key(int k){
 dirty=true;
 if(typing)return typeKey(k);
 if(running()){if(k==KeyBack||k==Enter||k==Erase)speed::cancel();return true;}
 if(k==KeyBack)return false;
 if(k==KeyLeft||k==KeyRight||k==KeyUp||k==KeyDown)source=(source+(k==KeyLeft||k==KeyUp?Lan:1))%(Lan+1);
 else if(k==Enter)launch();
 else if((k=='e'||k=='E')&&source==Lan)edit();
 return true;
}

String rate(uint32_t kbps){return kbps>=99950?String((kbps+500)/1000):String(kbps/1000.f,1);}
String faultText(const speed::Report& r){
 using speed::Fault;
 switch(r.fault){
 case Fault::Offline:return t("Wi-Fi is not connected","Wi-Fi не подключён");
 case Fault::Busy:return t("Map download is in progress, try later","Идёт загрузка карты, попробуйте позже");
 case Fault::Clock:return t("Clock not set: certificate cannot be checked","Часы не установлены: сертификат не проверить");
 case Fault::Memory:return t("Not enough memory","Недостаточно памяти");
 case Fault::Dns:return t("Server name not found","Имя сервера не найдено");
 case Fault::Connect:return r.lan?t("No answer: is m9_speed.py running?","Нет ответа: запущен ли m9_speed.py?"):t("Server does not answer","Сервер не отвечает");
 case Fault::Certificate:return t("Server certificate rejected","Сертификат сервера не принят");
 case Fault::Tls:return t("Secure connection error ","Ошибка защищённого соединения ")+String(r.code);
 case Fault::Http:return r.code?t("Server refused: HTTP ","Сервер отказал: HTTP ")+String(r.code):t("Not a speed test server","Это не сервер теста скорости");
 case Fault::Stalled:return t("No data for 4 s","Нет данных 4 с");
 case Fault::Closed:return t("Server closed the connection","Сервер закрыл соединение");
 case Fault::Short:return t("Too little data for a result","Слишком мало данных для результата");
 case Fault::Cancelled:return t("Test stopped","Тест остановлен");
 default:return "";
 }
}
// Rounds the top of the graph up to 1, 2 or 5 of a decade, in kbit/s.
uint32_t scaleTop(uint32_t v){
 for(uint32_t d=1000;;d*=10)for(uint32_t m:{1u,2u,5u})if(v<=d*m||d>=1000000)return d*m;
}
void graph(const speed::Report& r,int x,int y,int w,int h,uint16_t color){
 using namespace speed;
 auto& d=g();panel(x,y,w,h,card,8);
 const int left=x+8,right=x+w-34,base=y+h-8,high=h-18;
 unsigned full=r.meter.full();uint32_t most=0;
 for(unsigned i=0;i<full;i++)most=max(most,r.meter.bucket[i]*8/BucketMs);
 uint32_t top=scaleTop(max<uint32_t>(most,1000));
 for(int k=0;k<=2;k++){if(k==1&&!full)continue;int yy=base-high*k/2;for(int i=left;i<right;i+=4)d.drawFastHLine(i,yy,2,line);}
 if(!full){textCenter((left+right)/2,base-high/2+4,r.active()?"":t("Up to 10 seconds","До 10 секунд"),faint,small);return;}
 text(right+5,base-high+3,String(top/1000),dim,small);text(right+5,base-high/2+3,top>=2000?String(top/2000):String("0.5"),dim,small);text(right+5,base+3,"0",dim,small);
 // One column per quarter of a second; the time axis is always the full 10 s.
 int px=0,py=0;uint16_t under=motion::blend(card,color,9);
 for(unsigned i=0;i<full;i++){
  int x0=left+int(i)*(right-left)/int(Buckets),x1=left+int(i+1)*(right-left)/int(Buckets);
  uint32_t v=r.meter.bucket[i]*8/BucketMs;int up=int(uint64_t(v)*high/top),cx=(x0+x1)/2;
  if(up)d.fillRect(x0,base-up,x1-x0,up,under);
  if(i){d.drawLine(px,py,cx,base-up,color);d.drawLine(px,py-1,cx,base-up-1,color);}
  px=cx;py=base-up;
 }
 d.fillCircle(px,py,2,color);
 if(!r.active()){int yy=base-int(uint64_t(r.meter.average())*high/top);for(int i=left;i<right;i+=6)d.drawFastHLine(i,yy,3,ink);}
}
void stat(int y,const String& name,const String& value,uint16_t color=ink){text(196,y,fit(name,62,small),dim,small);textRight(306,y,value,color,body);}
void drawTyping(){
 uint16_t* px=g().getBuffer();for(int i=0;i<320*240;i++)px[i]=(px[i]>>1)&0x7bef;
 mo::dialogAt(12,64,296,112,10);
 panel(12,64,296,112,cardHi,10);g().drawRoundRect(12,64,296,112,10,line);
 text(26,85,t("PC address","Адрес ПК"),ink,bold);
 panel(24,94,272,26,bg,6);g().drawRoundRect(24,94,272,26,6,accent);
 int x=typed.length()?text(34,112,typed,ink,bold):34;g().fillRect(x+1,100,2,14,accent);
 if(!typed.length())text(40,112,"192.168.1.5",faint);
 text(26,138,fit(t("Shown by tools/m9_speed.py on the PC","Его показывает tools/m9_speed.py на ПК"),270,small),dim,small);
 text(26,154,fit(t("Digits work without Sym, space is a dot","Цифры без Sym, пробел ставит точку"),270,small),dim,small);
 footer({{"OK",t("Save","Сохранить")},{"DEL",t("Erase","Стереть")},{"BACK",t("Cancel","Отмена")}});
}
void draw(){
 using speed::State;
 auto r=speed::report();auto& d=g();bool active=r.active();
 // A result belongs to the source it was measured on.
 bool mine=active||(r.state!=State::Idle&&(r.lan?source==Lan:source==r.server));
 if(!mine)r=speed::Report();
 bool done=r.state==State::Done,failed=r.state==State::Failed;
 // Source and signal.
 panel(8,25,304,34,cardHi,8);if(!active)d.drawRoundRect(8,25,304,34,8,accent);
 if(!active){tri(20,42,3,4,accent);tri(208,42,1,4,accent);}
 bool lan=source==Lan;
 icon(lan?IcScreen:IcWifi,38,42,7,accent,cardHi);
 text(54,40,fit(lan?t("PC on this network","ПК в этой сети"):String(speed::servers[source].name),146,bold),ink,bold);
 text(54,53,fit(lan?(address.length()?address:t("address not set","адрес не задан")):String(speed::servers[source].host),146,small),dim,small);
 int8_t level=!internet.online()?0:active&&r.rssi?r.rssi:speed::signal();
 d.drawFastVLine(220,31,22,line);
 if(level){
  unsigned n=level>=-55?4:level>=-67?3:level>=-78?2:1;
  bars(229,47,n,n>2?ok:n>1?warn:bad);textRight(306,40,String(int(level))+" dBm",ink,small);
  textRight(306,53,fit(internet.ssid,56,small),dim,small);
 }else textCenter(264,46,fit(t("No Wi-Fi","Нет Wi-Fi"),80,small),bad,small);
 // The number: the last second while running, the mean at the end.
 uint32_t kbps=active?r.meter.current():done?r.meter.average():0;
 uint16_t color=done?ok:failed?bad:accent;
 bool number=done||r.state==State::Downloading;
 int x=text(14,109,number?rate(kbps):String("--"),number?ink:faint,digits);
 text(x+6,109,t("Mbit/s","Мбит/с"),number?color:faint,bold);
 if(active&&!number)spinner(170,86,9,accent,bg);
 bool measured=number&&r.meter.elapsed;
 stat(74,t("Peak","Пик"),measured?rate(r.meter.peak()):String("--"));
 stat(88,t("Answer","Ответ"),measured?String(r.responseMs)+t(" ms"," мс"):String("--"));
 stat(102,t("Data","Данные"),measured?String(r.meter.total/1000000.f,1)+t(" MB"," МБ"):String("--"));
 stat(116,t("Streams","Потоки"),r.streams?String(int(r.streams)):String("--"));
 graph(r,8,123,304,72,color);
 // Progress by whichever limit is nearer: 10 s or the traffic.
 if(active){
  uint32_t part=0;
  if(r.meter.running)part=max<uint32_t>(uint64_t(r.meter.elapsed)*304/speed::DurationMs,r.limit?uint64_t(r.meter.total)*304/r.limit:0);
  d.fillRoundRect(8,199,304,4,2,line);if(part>3)d.fillRoundRect(8,199,min<uint32_t>(part,304),4,2,accent);
 }
 String status;uint16_t tone=dim;
 if(active&&r.stopping)status=t("Stopping...","Останавливаем...");
 else if(r.state==State::Waiting)status=t("Waiting for the map download...","Ждём загрузку карты...");
 else if(r.state==State::Connecting)status=t("Connecting...","Подключаемся...");
 else if(active)status=t("Measuring the download","Измеряем загрузку");
 else if(done){status=t("Average download speed","Средняя скорость загрузки");tone=ok;}
 else if(r.state==State::Idle)status=(lan?t("Traffic up to 40 MB, stays local","До 40 МБ внутри локальной сети"):t("Uses up to 25 MB of traffic","Израсходует до 25 МБ трафика"));
 else{status=faultText(r);tone=failed?bad:warn;}
 textCenter(160,214,fit(status,304,small),tone,small);
 if(typing){drawTyping();return;}
 String act=internet.online()?t("Start","Старт"):t("Networks","Сети");
 if(active)footer({{"OK",t("Stop","Стоп")},{"BACK",t("Stop","Стоп")}});
 else if(lan)footer({{"OK",act},{"<>",t("Server","Сервер")},{"E",t("Address","Адрес")},{"BACK",t("Back","Назад")}});
 else footer({{"OK",act},{"<>",t("Server","Сервер")},{"BACK",t("Back","Назад")}});
}
}
