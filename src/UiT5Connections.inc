void libraryList(){
 int n=library.size(),size=tall()?8:4,w=screen().width(),h=tall()?90:96;
 if(!n){
  int y=screen().height()/2;
  symbol(IcFolder,w/2,y-70,36);
  caption(20,y,w-40,t("No saved maps","Сохранённых карт нет"),1);
  label(20,y+38,w-40,t("Upload a map via Wi-Fi or USB","Загрузите карту по Wi-Fi или USB"),small,1);
  return;
 }
 selected=constrain(selected,0,n-1);
 int first=selected/size*size;
 for(int i=first;i<min(n,first+size);i++){
  int y=74+(i-first)*h;String name=library[i]["name"].as<String>();
  if(i!=first)screen().drawFastHLine(94,y,w-118,0);
  bool current=name==maps.title;
  if(current)screen().fillCircle(50,y+h/2,30,0);
  symbol(IcPin,50,y+h/2,18,current);
  caption(96,y+h/2-5,w-164,name);
  label(96,y+h/2+23,w-164,count(library[i]["tiles"].as<unsigned>(),"tile on SD","tiles on SD","тайл на SD","тайла на SD","тайлов на SD"),small);
  chevron(w-40,y+h/2,1);spot(0,y,w,h,Pick,i);
 }
 pages(n,size);
}
void toggleAt(int x,int y,bool on){
 auto& d=screen();
 d.fillRoundRect(x,y,66,36,18,0);
 if(!on)d.fillRoundRect(x+2,y+2,62,32,16,255);
 d.fillCircle(x+(on?48:18),y+18,13,on?255:0);
}
void connections(){
 auto& d=screen();int w=d.width(),h=tall()?194:96;
 bool wifi=portalActive(),ble=bleActive(),online=internet.online();
 Icon icons[]={IcWifi,IcWifi,IcBle,IcKey};
 String names[]={t("Wi-Fi access point","Точка доступа Wi-Fi"),t("Internet over Wi-Fi","Интернет по Wi-Fi"),"Bluetooth LE",t("MeshCore identity","Ключ MeshCore")};
 String status[]={wifi?"MM-"+meshRadio.idText(meshRadio.nodeId).substring(6)+" · 192.168.4.1":t("Off","Выключена"),
   internet.stateText(),ble?bleName():t("Off","Выключен"),meshRadio.publicKeyText()};
 for(int i=0;i<4;i++){
  int y=74+i*h,mid=y+h/2;
  if(i)d.drawFastHLine(24,y,w-48,0);
  symbol(icons[i],48,mid,20);
  String access;
  if((i==0&&wifi)||(i==1&&online))access=portalPassword();
  if(i==2&&ble)access="PIN "+String(blePin());
  int left=92,base=mid-(tall()&&access.length()?26:6);
  caption(left,base,w-208,names[i]);
  int room=w-208;
  if(access.length()){
   int width=measure(access,bold)*2;
   int x=tall()?left:w-120-width;
   int ay=tall()?base+75:mid+8;
   symbol(IcKey,tall()?x+13:x-25,ay-8,12);
   label(tall()?x+42:x,ay,tall()?w-left-60:width,access,bold);
   if(!tall())room-=width+54;
  }
  label(left,base+32,room,status[i],small);
  if(i==0||i==2)toggleAt(w-94,mid-18,i?ble:wifi);
  else chevron(w-54,mid,1);
  spot(8,y,w-16,h,Pick,i);
 }
}
String shownSsid[8],forgetSsid;
bool shownSaved[8],shownOpen[8];
void wifiList(){
 auto& d=screen();int w=d.width(),size=tall()?8:4,h=tall()?78:72,top=tall()?172:164;
 bool failed=internet.enabled&&!internet.online()&&internet.error.length()&&internet.state!=Internet::Connecting&&internet.state!=Internet::Scanning;
 symbol(IcWifi,48,119,18);
 caption(90,112,w-198,t("Wi-Fi client","Wi-Fi-клиент"));
 label(90,142,w-196,failed?netError():internet.stateText(),small);
 toggleAt(w-94,104,internet.enabled);spot(0,74,w,top-74,Pick,0);
 d.fillRect(22,top-2,w-44,2,0);
 NetRow rows[Internet::MaxSeen+Internet::MaxSaved];
 int n=internet.enabled?netRows(rows,Internet::MaxSeen+Internet::MaxSaved):0;
 selected=constrain(selected,0,n);
 if(!n)label(20,(top+d.height()-76)/2,w-40,!internet.enabled?t("Turn the client on to find networks","Включите клиент, чтобы найти сети"):
    internet.state==Internet::Paused?internet.stateText():t("Searching for networks...","Поиск сетей..."),small,1);
 int first=max(0,selected-1)/size*size;
 for(int i=first;i<min(n,first+size);i++){
  int k=i-first,y=top+k*h,mid=y+h/2;
  auto& r=rows[i];shownSsid[k]=r.ssid;shownSaved[k]=r.saved;shownOpen[k]=r.open;
  if(k)d.drawFastHLine(92,y,w-116,0);
  if(r.visible){
   int strength=r.rssi>=-55?4:r.rssi>=-67?3:r.rssi>=-78?2:1;
   for(int j=0;j<4;j++)if(j<strength)d.fillRect(30+10*j,mid+16-(j+1)*8,7,(j+1)*8,0);
    else d.drawRect(30+10*j,mid+16-(j+1)*8,7,(j+1)*8,0);
  }else label(20,mid+7,56,"--",small,1);
  bool current=internet.online()&&internet.ssid==r.ssid;
  String tag=current?t("connected","подключено"):r.saved?(r.visible?t("saved","сохранена"):t("saved, away","сохр., не рядом")):r.open?t("open","открытая"):"";
  int right=r.saved?166:78;
  caption(92,mid-3,w-92-right,r.ssid);
  String detail=r.visible?String(r.rssi)+" dBm":String();
  if(tag.length())detail+=(detail.length()?" · ":"")+tag;
  label(92,mid+23,w-92-right,detail,small);
  if(r.saved){
   bool armed=forgetSsid==r.ssid;
   action(w-162,y,154,h,armed?t("Sure?","Удалить?"):t("Forget","Забыть"),ForgetWifi,armed,k);
  }else if(!r.open)symbol(IcLock,w-46,mid,14);
  else chevron(w-46,mid,1);
  spot(0,y,w-right+4,h,JoinWifi,k);
 }
 // The switch occupies index zero independently of the network pages.
 int index=selected;selected=max(0,index-1);pages(n,size);selected=index;
 if(previous>=0)previous++;
 if(next>=0)next++;
 if(internet.enabled)footerAction(t("Rescan","Обновить"),RescanWifi);
}
int networkIndex(int k){
 NetRow rows[Internet::MaxSeen+Internet::MaxSaved];
 int n=netRows(rows,Internet::MaxSeen+Internet::MaxSaved);
 for(int i=0;i<n;i++)if(rows[i].ssid==shownSsid[k]&&rows[i].open==shownOpen[k]&&rows[i].saved==shownSaved[k])return i+1;
 return -1;
}
void networkTap(int k,bool forget){
 int index=networkIndex(k);
 if(!internet.enabled||index<1){forgetSsid="";return;}
 selected=index;
 if(forget&&forgetSsid!=shownSsid[k]){forgetSsid=shownSsid[k];return;}
 forgetSsid="";uiKey(forget?Erase:Enter);
}
void nodeCard(){
 auto* p=focusedPeer();auto& d=screen();int w=d.width();
 if(!p){caption(20,d.height()/2,w-40,t("Node was removed","Узел удалён"),1);return;}
 if(playMenu){
  Icon icons[]={IcChess,IcCheckers,IcShip};
  String names[]={t("Chess","Шахматы"),t("Checkers","Шашки"),t("Sea battle","Морской бой")};
  String detail[]={t("Rated or friendly","На рейтинг или товарищеская"),t("Russian draughts","Русские шашки"),t("Ten ships each","Десять кораблей")};
  int h=tall()?202:126;
  for(int i=0;i<3;i++){
   int y=74+i*h;
   if(i)d.drawFastHLine(28,y,w-56,0);
   symbol(icons[i],60,y+h/2,24);caption(112,y+h/2-5,w-180,names[i]);
   label(112,y+h/2+28,w-180,detail[i],small);chevron(w-42,y+h/2,1);
   spot(0,y,w,h,PickGame,i);
  }
  return;
 }
 float m,b;
 String names[]={t("Node","Узел"),t("Last heard","Последний приём"),t("Signal","Сигнал"),t("Route","Маршрут"),t("Position","Позиция"),"ID"};
 String values[]={typeText(p->type),p->heard?(millis()-p->seen<60000?ago(0):ago(millis()-p->seen)+t(" ago"," назад")):t("not since boot","после запуска не слышен"),
  p->heard?String(int(p->rssi))+" dBm · SNR "+String(p->snr,1):String("-"),pathText(*p)+(p->pathLength==255?t(" · flood"," · flood"):String()),
  distanceTo(*p,m,b)?distanceText(m,b):p->position?String(p->latitude,5)+", "+String(p->longitude,5):t("not shared","не передана"),meshRadio.idText(p->id)};
 for(int i=0;i<6;i++){
  int x=tall()?26:26+i%2*470,y=74+(tall()?i*88:i/2*76);
  if(i>=(tall()?1:2))d.drawFastHLine(x,y,tall()?488:430,0);
  label(x,y+26,428,names[i],small);caption(x,y+58,tall()?488:430,values[i]);
 }
 NodeAction acts[6];int n=nodeActions(*p,acts);
 String buttons[]={p->type==3?t("Room","Комната"):t("Message","Написать"),t("On map","На карте"),t("Reset path","Сброс пути"),deleteArmed?t("Sure?","Удалить?"):t("Forget","Удалить"),t("Server","Сервер"),t("Trace","Трасса"),t("Play","Играть")};
 int cols=tall()?2:3,h=tall()?86:76;
 for(int i=0;i<n;i++){
  int col=i%cols,y=(tall()?612:306)+i/cols*h,width=(w-32)/min(cols,n-i+col),x=16+width*col;
  bool active=deleteArmed?acts[i]==ActForget:i==0&&acts[i]!=ActForget;
  d.drawRoundRect(x+5,y+6,width-10,h-12,12,0);
  action(x,y,width,h,buttons[acts[i]],NodeButton,active,acts[i]);
 }
}
void nodeTap(int kind){
 auto* p=focusedPeer();if(!p||playMenu)return;
 NodeAction acts[6];int n=nodeActions(*p,acts);
 for(int i=0;i<n;i++)if(acts[i]==kind){::action=i;uiKey(Enter);return;}
}

// A chat node has no server controls. Give its trace the entire display.
bool tracePage(){auto* p=focusedPeer();return page==Remote&&p&&p->type==1;}
void traceCard(){
 auto& d=screen();int w=d.width(),h=d.height();
 auto& tr=remote::trace;
 action(8,6,150,72,t("Back","Назад"),KeyBack,true);
 caption(168,50,w-188,focusedPeer()->name,1);
 d.fillRect(0,84,w,2,0);
 if(tr.id==focusNode&&tr.state==remote::Done&&tr.hops<=16){
  int rows=tall()?17:9,cols=tall()?1:2;
  for(int i=0;i<=tr.hops;i++){
   int x=20+(i/rows)*(w/cols),y=121+(i%rows)*(tall()?43:37);
   char hash[4];snprintf(hash,sizeof hash,"%02X",tr.hashes[min(i,15)]);
   label(x,y,62,String(i+1),small);
   caption(x+62,y,124,i==tr.hops?t("you ","вы "):String(hash));
   label(x+190,y,w/cols-224,"SNR "+String(tr.snr[i]/4.f,1)+" dB",body,2);
  }
 }else caption(18,h/2,w-36,tr.id==focusNode&&tr.state!=remote::Idle?remoteState(tr.state,""):t("No route through repeaters to trace","Нет маршрута через ретрансляторы"),1);
 if(tr.id!=focusNode||tr.state!=remote::Waiting)action(16,h-90,w-32,82,t("Trace","Трасса"),Enter,true);
}
