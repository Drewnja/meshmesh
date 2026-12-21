// Device browser for the SD card. A page is read only after
// navigation or a change, never for a frame of a focus animation.
namespace filesui {
enum Layer:uint8_t {Browse,Actions,NewFolder,Rename,Confirm,Share,Preview,Space};
Layer layer=Browse;
m9files::Listing rows;
String path="/",name,target,lines[48];
int pos=0,choice=0,lineAt=0,lineCount=0;
unsigned offset=0,depth=0,trail[64];
bool loaded=false,lastShare=false;
uint32_t revision=0;
String join(const String& leaf){return (path=="/"?path:path+"/")+leaf;}
String bytes(uint64_t n){
 if(n<1024)return String(unsigned(n))+" B";
 if(n<1048576)return String(float(n)/1024,1)+" KB";
 if(n<1073741824)return String(float(n)/1048576,1)+" MB";
 return String(float(n)/1073741824,2)+" GB";
}
void load(unsigned first,int pick){
 rows={};offset=first;
 loaded=m9files::list(path,offset,rows);
 if(loaded&&!rows.count&&offset){offset-=12;loaded=m9files::list(path,offset,rows);pick=11;}
 pos=constrain(pick,0,max(0,int(rows.count)-1));revision=m9share::session().revision;
 dirty=true;
}
void open(){
 depth=0;path="/";layer=Browse;load(0,0);
 if(loaded&&!m9files::usage().running)m9files::scanStart();
}
void tick(){
#if MM_UI_PREVIEW
 m9files::scanTick();
#endif
 static bool scanning=false;
 static uint32_t last=0;
 bool busy=m9files::usage().running;
 if(scanning!=busy||(busy&&millis()-last>=250)){dirty=true;last=millis();scanning=busy;}
 bool active=m9share::session().enabled();
 if(active!=lastShare){dirty=true;lastShare=active;}
 if(revision!=m9share::session().revision){
  String old=pos<int(rows.count)?rows.items[pos].name:String();
  load(offset,pos);
  bool found=false;
  for(unsigned i=0;i<rows.count;i++)if(rows.items[i].name==old){pos=i;found=true;break;}
  if(layer!=Space&&layer!=Share&&layer!=NewFolder&&layer!=Browse&&(!found||layer==Confirm)){
   layer=Browse;notice(t("Retry","Повторить"),warn);
  }
 }
}
void failure(){notice(t("File operation failed","Ошибка операции с файлом"),bad);}
void preview(){
 uint8_t buf[769];size_t n=0;uint32_t size=0;
 if(!m9files::read(target,0,buf,sizeof(buf)-1,n,size)){failure();return;}
 // Never execute or interpret file content. Clip a partial UTF-8 suffix.
 if(n<size&&n){size_t end=n-1;while(end&&(buf[end]&0xc0)==0x80)--end;
  if(buf[end]>=0xc0)n=end;}
 if(n&&!meshmesh::validUtf8(buf,n)){notice(t("Binary file","Двоичный файл"),warn);return;}
 String value;value.reserve(n);
 for(size_t i=0;i<n;i++){
  if(buf[i]=='\r')continue;
  if(buf[i]=='\t'){value+=' ';continue;}
  if(buf[i]<32&&buf[i]!='\n'){notice(t("Binary file","Двоичный файл"),warn);return;}
  value+=char(buf[i]);
 }
 lineCount=wrap(value,lines,48,270);lineAt=0;layer=Preview;
 if((size>n||lineCount==48)&&lineCount)lines[lineCount-1]=fit(lines[lineCount-1],250)+"…";
}
String action(int i){
 switch(i){
 case 0:return t("Open","Открыть");
 case 1:return t("Rename","Переименовать");
 case 2:return t("Remove","Удалить");
 default:return t("New folder","Новая папка");
 }
}
void enter(){
 if(!rows.count&&m9files::protectedPath(path)){notice(t("Read only","Только чтение"),warn);return;}
 if(!rows.count){name="";layer=NewFolder;return;}
 auto& e=rows.items[pos];target=join(e.name);
 if(!e.dir&&m9files::privatePath(target)){notice(t("Read only","Только чтение"),warn);return;}
 if(!e.dir){preview();return;}
 if(depth>=64){failure();return;}
 trail[depth++]=offset+pos;path=target;layer=Browse;load(0,0);
}
bool key(int k){
 if(k==KeyHome||k==KeyMsg||k==KeySet||k==KeyMap)return false;
 if(k==KeyBack){
  if(layer!=Browse){
   if(layer==Confirm||layer==Rename){choice=layer==Confirm?2:1;layer=Actions;}
   else layer=Browse;
   return true;
  }
  if(!depth)return false;
  int i=path.lastIndexOf('/');path=i>0?path.substring(0,i):String("/");
  unsigned index=trail[--depth];load(index/12*12,index%12);return true;
 }
 if(layer==Rename||layer==NewFolder){
  if(k==Enter){
   if(!name.length()||name.indexOf('/')>=0||name.indexOf('\\')>=0){failure();return true;}
   bool ok=layer==Rename?m9files::rename(target,join(name)):m9files::mkdir(join(name));
   if(!ok){failure();return true;}
   ++m9share::session().revision;layer=Browse;load(offset,pos);
  }else if(k==KeyAt)toggleLanguage();
  else if(k==Erase){if(name.length())name.remove(meshmesh::previousCharacter(name.c_str(),name.length()));}
  else if(k==KeyRight)toggleLastCase(name);
  else if(k>=32&&k<127&&!spaceSwitch(name,k)){
   String c=keyboard(k);if(name.length()+c.length()<=96)name+=c;
  }
  return true;
 }
 if(k>='A'&&k<='Z')k+=32;
 if(layer==Space){if(k=='r'){load(offset,pos);if(loaded)m9files::scanStart();}return true;}
 if(layer==Share){
  if(k==Enter){
   auto& service=m9share::session();
   if(service.enabled())service.stop();
   else if(!m9files::available())failure();
   else if(!portalActive()&&!internet.online()){change(Network);return true;}
   else service.start();
  }
  return true;
 }
 if(layer==Preview){
  if(k==KeyDown||k==KeyUp)lineAt=constrain(lineAt+(k==KeyUp?-1:1),0,max(0,lineCount-9));
  if(k==Enter)layer=Browse;
  return true;
 }
 if(layer==Confirm){
  if(k==KeyLeft||k==KeyRight)choice=!choice;
  if(k==Enter){
   if(choice){if(!m9files::remove(target))failure();else ++m9share::session().revision;}
   layer=Browse;load(offset,pos);
  }
  return true;
 }
 if(layer==Actions){
  if(k==KeyDown||k==KeyUp)choice=(choice+(k==KeyDown?1:3))%4;
  if(k==Enter){
   if(!choice)enter();
   else if(choice==1){layer=Rename;name=rows.items[pos].name;}
   else if(choice==2){layer=Confirm;choice=0;}
   else{layer=NewFolder;name="";}
  }
  return true;
 }
 if(k=='w'){layer=Share;return true;}
 if(k=='r'){load(offset,pos);return true;}
 if(!loaded)return true;
 if(k=='s'){layer=Space;return true;}
 if((k=='n'&&m9files::protectedPath(path))||(k=='m'&&rows.count&&m9files::protectedPath(join(rows.items[pos].name)))){
  notice(t("Read only","Только чтение"),warn);return true;
 }
 if(k=='n'){layer=NewFolder;name="";}
 else if(k==Enter||k==KeyRight)enter();
 else if(k==KeyLeft&&depth)return key(KeyBack);
 else if(k=='m'&&rows.count){target=join(rows.items[pos].name);layer=Actions;choice=0;}
 else if(k==KeyDown){
  if(pos+1<int(rows.count))pos++;
  else if(rows.more)load(offset+12,0);
 }else if(k==KeyUp){
  if(pos)pos--;else if(offset)load(offset-12,11);
 }
 return true;
}
void draw(){
 auto& c=g();bool on=m9share::session().enabled();
 if(layer==Space){
  mo::cur.fileDepth=depth+1;
  const auto& u=m9files::usage();
  String labels[]={t("Maps","Карты"),t("Documents","Документы"),t("Media","Медиа"),t("Archives","Архивы"),t("System","Система"),t("Other","Прочее")};
  uint16_t colors[]={accent,info,violet,warn,bad,dim};
  panel(8,25,304,47,card,9);
  text(18,43,t("Files","Файлы")+" · "+String(u.files)+" · "+bytes(u.bytes),ink,bold);
  if(u.running)spinner(296,39,6,accent,card);
  else if(u.skipped)textRight(300,43,"! "+String(u.skipped),warn,small);
  text(18,61,"SD · "+bytes(rows.used)+" / "+bytes(rows.total),dim,small);
  for(unsigned i=0;i<6;i++){
   int y=77+i*23;
   c.fillCircle(18,y+9,4,colors[i]);text(30,y+14,fit(labels[i],118),ink);
   panel(151,y+7,68,5,cardHi,2);
   if(u.category[i])panel(151,y+7,max(2,int(68*u.category[i]/u.bytes)),5,colors[i],2);
   textRight(304,y+13,bytes(u.category[i]),dim,small);
  }
  footer({{"R",t("Refresh","Обновить")},{"BACK",t("Back","Назад")}});return;
 }
 mo::cur.fileDepth=depth;selected=offset+pos; // expose the scrolling row to the compositor
 panel(8,25,304,34,card,9);icon(IcFolder,24,41,9,accent,card);
 String title=depth?path.substring(path.lastIndexOf('/')+1):String("SD /");
 text(41,40,fit(title,189,bold),ink,bold);
 text(41,52,loaded?bytes(rows.used)+" / "+bytes(rows.total):"SD",dim,small);
 if(loaded&&rows.total){
  panel(157,47,67,4,bg,2);
  panel(157,47,constrain(int(rows.used*67/rows.total),3,67),4,accent,2);
 }
 panel(239,31,66,21,on?accent:bg,7);
 icon(IcWifi,251,41,6,on?bg:dim,on?accent:bg);
 text(262,45,fit(on?t("On","Вкл"):t("Off","Выкл"),40,small),on?bg:dim,small);
 int first=constrain(pos-3,0,max(0,int(rows.count)-5));
 for(int i=first;i<min(int(rows.count),first+5);i++){
  auto& e=rows.items[i];int y=63+31*(i-first);bool focus=i==pos;
  listRow(y,29,focus);uint16_t fill=focus?cardHi:bg;
  if(e.dir)icon(IcFolder,27,y+14,9,warn,fill);
  else{
   c.drawRoundRect(21,y+6,13,17,2,info);
   for(int j=0;j<3;j++)c.drawFastHLine(24,y+10+j*4,j==2?4:7,info);
  }
  String child=join(e.name);bool locked=m9files::protectedPath(child);
  if(locked)icon(IcLock,48,y+14,5,dim,fill);
  text(locked?59:44,y+19,fit(e.name,locked?157:172),focus?ink:dim);
  uint64_t size=e.size;
  textRight(301,y+18,!e.dir||m9files::folderSize(child,size)?bytes(size):String("…"),focus?accent:dim,small);
 }
 if(!rows.count){
  icon(loaded?IcFolder:IcHelp,160,103,19,loaded?accent:warn,bg);
  textCenter(160,146,loaded?t("Empty folder","Папка пуста"):t("SD unavailable","SD недоступна"),ink,bold);
  textCenter(160,169,loaded?"N · "+action(3):"R · "+t("Retry","Повторить"),dim);
 }else scrollbar(offset+first,5,offset+rows.count+(rows.more?1:0),63,153);
 if(layer==Browse){
  footer({{"OK",rows.count?action(0):action(3)},{"M",t("Menu","Меню")},{"S",t("Storage","Память")},{"W","LAN"}});return;
 }
 mo::cur.focusCount=0; // the dialog owns focus while the list is dimmed
 for(int i=21*320;i<220*320;i++)c.getBuffer()[i]=motion::half(c.getBuffer()[i]);
 bool wide=layer==Share||layer==Preview||layer==Actions;
 int y=wide?29:64,h=wide?184:135;
 mo::dialogAt(12,y,296,h,13);panel(12,y,296,h,card,13);
 if(layer==Share){
  bool connected=internet.online()||portalActive();
  icon(IcWifi,38,53,11,on?accent:dim,card);
  text(58,58,t("Network access","Доступ по сети"),ink,bold);
  textRight(292,57,on?t("On","Вкл"):t("Off","Выкл"),on?accent:dim);
  if(on&&connected){
   text(25,89,fit("http://"+(internet.online()?internet.address():String("192.168.4.1"))+"/files",270),accent);
   icon(IcKey,34,112,7,dim,card);text(52,117,portalPassword(),ink,bold);
  }else text(25,96,connected?"SD · HTTP":t("Connect to Wi-Fi","Подключитесь к Wi-Fi"),dim);
  text(25,149,fit(t("Auto-off after 15 min idle","Без активности отключится через 15 мин"),270,small),dim,small);
  panel(24,166,272,34,cardHi,9);
  textCenter(160,188,!connected&&!on?"Wi-Fi":on?t("Disable","Выключить"):t("Enable","Включить"),on?warn:accent,bold);
 }else if(layer==Actions){
  auto& e=rows.items[pos];text(24,52,fit(e.name,266,bold),ink,bold);
  text(24,68,fit(e.dir?String("SD")+path:bytes(e.size),260,small),dim,small);
  for(int i=0;i<4;i++){int top=77+i*32;
   if(i==choice){panel(22,top,276,30,cardHi,7);c.drawRoundRect(22,top,276,30,7,accent);focusCard(22,top,276,30,7);}
   text(35,top+20,action(i),i==2?bad:i==choice?accent:ink);
  }
 }else if(layer==Preview){
  text(25,53,fit(rows.items[pos].name,264,bold),accent,bold);
  for(int j=0;j<9&&lineAt+j<lineCount;j++)text(25,73+j*15,fit(lines[lineAt+j],268),ink);
  scrollbar(lineAt,9,lineCount,65,136);
 }else if(layer==Confirm){
  text(26,90,action(2)+"?",bad,bold);text(26,119,fit(rows.items[pos].name,264),ink);
  for(int i=0;i<2;i++){
   int x=23+i*140;panel(x,149,134,35,i==choice?cardHi:bg,8);
   textCenter(x+67,172,i?action(2):t("Cancel","Отмена"),i?bad:ink,bold);
  }
  footer({{"<>",t("Select","Выбор")},{"OK",choice?action(2):t("Cancel","Отмена")},{"BACK",t("Back","Назад")}});return;
 }else{
  text(25,94,layer==Rename?action(1):action(3),ink,bold);
  panel(23,110,274,40,bg,8);String tail=name;
  while(tail.length()&&measure(tail)>248){unsigned i=0;nextCp(tail,i);tail.remove(0,i);}
  text(33,135,tail,ink);c.drawFastVLine(35+measure(tail),121,17,accent);
  text(26,176,keyboardRussian?"RU":"EN",accent,small);
  footer({{"OK",t("Save","Сохранить")},{"BACK",t("Cancel","Отмена")}});return;
 }
 footer({{"OK",layer==Share?t("Toggle","Переключить"):layer==Preview?t("Back","Назад"):t("Select","Выбор")},{"BACK",t("Back","Назад")}});
}
}
