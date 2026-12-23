// M9: Settings > Advanced settings. A menu with four sections: the display lab (UiM9Lab.inc), the SD card lab
// (UiM9SdLab.inc, namespace sdlab), the Wi-Fi speed test (UiM9Speed.inc, namespace speedlab) and the device resources.
// One UI page (AdvancedView) with layers. The contract of sdlab and speedlab:
//  open()   the section is shown (also when BACK returns to it from the network settings);
//  draw()   the page between the status bar and the footer (rows 21-219) and its footer();
//  key(k)   every key but HOME, MSG, MAP, CTRL and the lock, BACK included; false: back to the Advanced menu;
//  tick(t)  every uiTick, on any page and with the screen off;
//  leave()  the section is left in any way: BACK, another page, the lock, power off. It must stop its work.
namespace advanced {
enum Layer:uint8_t {Menu,Panel,Storage,Speed,Vitals};
Layer layer=Menu;
int row=0; // the menu row of the open section
constexpr Layer sections[]={
#if defined(MM_M9_PANEL_LAB)
 Panel,
#endif
 Storage,Speed,Vitals};
constexpr int Sections=sizeof sections/sizeof *sections;

// ---- Resources: sampled only while they are on the screen; the largest block walks the heap.
struct Sample {uint32_t mhz=0,ram=0,ramAll=0,ramMin=0,block=0,psram=0,psramAll=0,stack=0,stackAll=0,ble=0,waits=0;};
Sample live;
constexpr unsigned Trace=60;constexpr uint32_t Step=500;
uint16_t trace[Trace];unsigned traced=0; // free internal RAM, KB, oldest first
uint32_t sampledAt=0,grownAt=0;bool grow=false;
uint8_t cells=0; // which four numbers are under the graph
void sample(uint32_t now){
 sampledAt=now;
#if defined(MM_UI_PREVIEW)
 live={240,ESP.getFreeHeap()-uint32_t(now/Step%7)*2048,318*1024,121*1024,96*1024,ESP.getFreePsram(),ESP.getPsramSize(),3284,8192,24,1840};
#else
 live.mhz=powerMhz();
 live.ram=ESP.getFreeHeap();live.ramAll=ESP.getHeapSize();live.ramMin=ESP.getMinFreeHeap();live.block=ESP.getMaxAllocHeap();
 live.psram=ESP.getFreePsram();live.psramAll=ESP.getPsramSize();
 live.stack=uxTaskGetStackHighWaterMark(nullptr);live.stackAll=getArduinoLoopTaskStackSize(); // uiTick runs in the loop task; bytes
 live.ble=bleFreeBuffers();live.waits=powerIdleWaits();
#endif
 if(traced==Trace){memmove(trace,trace+1,(Trace-1)*sizeof *trace);--traced;}
 trace[traced++]=live.ram/1024;
}
// The gauges fill once the page has slid in.
float grown(uint32_t now){return !mo::enabled()||mo::mode!=mo::Full?1:!grow?0:motion::EaseOut(min(1.f,(now-grownAt)/420.f));}
bool animating(uint32_t now){return page==AdvancedView&&layer==Vitals&&mo::enabled()&&mo::mode==mo::Full&&grow&&now-grownAt<460;}

// ---- Icons that the common set lacks
void sliders(int cx,int cy,uint16_t c,uint16_t hole){
 const int knob[]={-3,3,-1};
 for(int i=0;i<3;i++){int y=cy+(i-1)*6;g().fillRect(cx-8,y,17,2,c);g().fillCircle(cx+knob[i],y,3,hole);g().fillCircle(cx+knob[i],y,2,c);}
}
void cardIcon(int cx,int cy,uint16_t c,uint16_t hole){
 auto& d=g();d.fillRoundRect(cx-6,cy-8,13,17,2,c);d.fillTriangle(cx-6,cy-8,cx-2,cy-8,cx-6,cy-4,hole);
 for(int i=0;i<3;i++)d.fillRect(cx-1+i*3,cy-6,2,4,hole);
 d.fillRect(cx-3,cy+3,8,2,hole);
}
void speedIcon(int cx,int cy,uint16_t c){
 for(int r=8;r<10;r++)for(int a=-110;a<=110;a+=5){float f=a*float(M_PI)/180;g().drawPixel(cx+lroundf(r*sinf(f)),cy+2-lroundf(r*cosf(f)),c);}
 thickLine(cx,cy+2,cx+4,cy-4,c);g().fillCircle(cx,cy+2,2,c);
}
void chipIcon(int cx,int cy,uint16_t c,uint16_t hole){
 for(int i=-1;i<=1;i++){g().fillRect(cx-8,cy+i*4,17,2,c);g().fillRect(cx+i*4,cy-8,2,17,c);}
 g().fillRoundRect(cx-6,cy-6,13,13,2,c);g().fillRect(cx-3,cy-3,7,7,hole);
}
void sectionIcon(Layer s,int cx,int cy,uint16_t hole){
 switch(s){
 case Panel:icon(IcScreen,cx,cy,8,info,hole);break;
 case Storage:cardIcon(cx,cy,hardware.sdOk?warn:faint,hole);break;
 case Speed:speedIcon(cx,cy,ok);break;
 case Vitals:chipIcon(cx,cy,violet,hole);break;
 default:break;
 }
}

// ---- Texts
String menuTitle(){return t("Advanced settings","Дополнительные настройки");}
String sectionName(Layer s){
 switch(s){
 case Panel:return t("Advanced display settings","Расширенные настройки экрана");
 case Storage:return t("Advanced SD card settings","Расширенные настройки SD-карты");
 case Speed:return t("Wi-Fi speed test","Тест скорости Wi-Fi");
 default:return t("Device resources","Ресурсы устройства");
 }
}
String title(){ // the status bar has room for a short one
 switch(layer){
 case Panel:return t("Display lab","Тест экрана");
 case Storage:return t("SD card","SD-карта");
 case Speed:return t("Wi-Fi speed","Скорость Wi-Fi");
 case Vitals:return t("Resources","Ресурсы");
 default:return menuTitle();
 }
}
String kb(uint32_t bytes){return bytes>=1024*1024?String(bytes/1048576.f,1)+" MB":String(bytes/1024)+" KB";}
String detail(Layer s){
 switch(s){
#if defined(MM_M9_PANEL_LAB)
 case Panel:return String(hardware.panelHz()/1000000)+" MHz"+(hardware.panelDmaOn()?" · DMA":"")+" · LCD "+String(lab::hz)+" Hz · "+
   (hardware.panelTeMode()?"TE 1/"+String(hardware.panelTeMode()):"TE "+flag(false));
#endif
 case Storage:return hardware.sdOk?t("Card found","Карта найдена"):t("No SD card","Нет SD-карты");
 case Speed:return internet.online()?internet.ssid:portalActive()?t("Access point is on","Включена точка доступа"):t("Not connected","Нет подключения");
 case Vitals:return t("Processor, memory, stack","Процессор, память, стек");
 default:return "";
 }
}

// ---- Drawing
uint16_t ramColor(uint32_t freeBytes){return freeBytes<20*1024?bad:freeBytes<40*1024?warn:ok;}
void gauge(int x,int y,int w,int h,uint32_t part,uint32_t whole,uint16_t color,float k){
 g().fillRoundRect(x,y,w,h,h/2,line);
 int fill=whole?int(uint64_t(min(part,whole))*w/whole*k):0;
 if(part&&whole&&k>0)g().fillRoundRect(x,y,max(fill,h),h,h/2,color); // a small part is still a dot
}
void drawMenu(){
 const String heads[]={"CPU","RAM","PSRAM"},values[]={String(live.mhz)+" MHz",kb(live.ram),kb(live.psram)};
 const uint16_t colors[]={accent,ramColor(live.ram),info};
 for(int i=0;i<3;i++){
  int x=8+i*103;panel(x,26,98,36,card,8);g().fillRoundRect(x+8,33,3,22,1,colors[i]);
  text(x+17,40,heads[i],dim,small);text(x+17,55,fit(values[i],78,bold),ink,bold);
 }
 selected=constrain(selected,0,Sections-1);
 for(int i=0;i<Sections;i++){
  int y=68+i*37;bool focus=i==selected;listRow(y,35,focus);
  g().fillRoundRect(17,y+4,27,27,7,card);sectionIcon(sections[i],30,y+17,card);
  text(54,y+15,fit(sectionName(sections[i]),236,bold),ink,bold);
  text(54,y+28,fit(detail(sections[i]),236,small),dim,small);
  tri(302,y+17,1,4,focus?accent:faint);
 }
 footer({{"OK",t("Open","Открыть")},{"^v",t("Select","Выбор")},{"BACK",t("Back","Назад")}});
}
void drawDial(int cx,int cy,float k){ // the clock as a 270-degree ring
 int lit=int(270*k*min<uint32_t>(live.mhz,240)/240);
 for(int a=0;a<=270;a++){
  float f=(a-135)*float(M_PI)/180,sx=sinf(f),sy=cosf(f);
  for(int r=60;r<70;r++)g().drawPixel(cx+lroundf(sx*r*.5f),cy-lroundf(sy*r*.5f),a<lit?accent:line);
 }
 textCenter(cx,cy+6,String(live.mhz),ink,big);textCenter(cx,cy+20,"MHz",dim,small);
}
void drawVitals(){
 uint32_t now=millis();float k=grown(now);
 panel(8,25,92,90,card,9);drawDial(54,70,k);
 auto memory=[&](int y,const String& name,uint32_t freeBytes,uint32_t all,uint16_t color){
  panel(105,y,207,43,card,9);text(114,y+15,name,dim,small);
  textRight(303,y+16,kb(freeBytes),ink,bold);
  gauge(114,y+22,189,7,all-min(all,freeBytes),all,color,k);
  text(114,y+39,t("used ","занято ")+String(all?uint32_t(uint64_t(all-min(all,freeBytes))*100/all):0)+"%",faint,small);
  textRight(303,y+39,t("of ","из ")+kb(all),faint,small);
 };
 memory(25,t("Free internal RAM","Свободно RAM внутри"),live.ram,live.ramAll,ramColor(live.ram));
 memory(72,t("Free PSRAM","Свободно PSRAM"),live.psram,live.psramAll,info);
 // Free internal RAM over the last half a minute.
 panel(8,119,304,44,card,9);
 uint16_t low=65535,high=0;for(unsigned i=0;i<traced;i++){low=min(low,trace[i]);high=max(high,trace[i]);}
 text(16,130,t("RAM, last 30 s","RAM за 30 с"),dim,small);
 if(traced)textRight(303,130,String(low)+" - "+String(high)+" KB",faint,small);
 int span=max(8,high-low),px=0,py=0;
 for(unsigned i=0;i<traced;i++){
  int x=16+int(Trace-traced+i)*287/int(Trace-1),y=157-int(trace[i]-low)*20/span;
  g().drawFastVLine(x,y+1,159-y,cardHi);
  if(i)thickLine(px,py,x,y,ramColor(live.ram));
  px=x;py=y;
 }
 if(traced)g().fillCircle(px,py,2,ink);
 uint32_t up=now/1000;char uptime[16];snprintf(uptime,sizeof uptime,"%lu:%02lu:%02lu",(unsigned long)(up/3600),(unsigned long)(up/60%60),(unsigned long)(up%60));
 const String names[2][4]={{t("Max block","Макс. блок"),t("Stack free","Своб. стек"),t("RAM minimum","Минимум RAM"),t("BLE buffers","Буферы BLE")},
  {t("Last frame","Кадр"),t("LCD rows","Строки LCD"),t("Idle waits","Ожидания"),t("Uptime","Работа")}};
 const String values[2][4]={{kb(live.block),String(live.stack)+" B",kb(live.ramMin),String(live.ble)},
  {String(mo::frameMs)+" ms",String(mo::sentRows),String(live.waits),uptime}};
 const uint16_t colors[]={live.block<12*1024?warn:ink,live.stack<1024?bad:live.stack<2048?warn:ink,live.ramMin<20*1024?warn:ink,ink};
 int side=(292-constrain(measure(names[cells][3],small)+8,73,88))/3; // 73 each; a long last name (Arabic) widens its tile
 for(int i=0;i<4;i++){
  int x=8+i*(side+4),w=i<3?side:312-x;panel(x,167,w,42,card,8);
  int pad=constrain((w-measure(names[cells][i],small))/2,2,7); // a long name takes the side margins
  text(x+pad,180,fit(names[cells][i],w-2*pad,small),dim,small);
  text(x+7,196,fit(values[cells][i],62,bold),cells?ink:colors[i],bold);
  if(!cells&&i==1)gauge(x+7,201,59,4,live.stackAll-min(live.stackAll,live.stack),live.stackAll,colors[1]==ink?ok:colors[1],k);
  if(!cells&&i==0)gauge(x+7,201,59,4,live.block,live.ram,colors[0]==ink?info:colors[0],k);
 }
 for(int i=0;i<2;i++)g().fillCircle(155+i*10,214,2,i==cells?accent:line);
 footer({{"<>",t("More","Ещё")},{"BACK",t("Back","Назад")}});
}
void draw(){
 mo::cur.fileDepth=layer!=Menu; // sections slide in over the menu (UiMotion.inc)
 switch(layer){
 case Menu:drawMenu();break;
 case Storage:sdlab::draw();break;
 case Speed:speedlab::draw();break;
 case Vitals:drawVitals();break;
 default:break; // the display lab sends its own frames (lab::tick)
 }
}

// ---- Navigation
void leave(){
 Layer was=layer;layer=Menu;
 if(was==Menu)return;
 if(was==Storage)sdlab::leave();
 if(was==Speed)speedlab::leave();
#if defined(MM_M9_PANEL_LAB)
 if(was==Panel){
  bool input=mo::inputFrame;lab::stop();lab::active=false;mo::inputFrame=input;
  mo::last.page=int8_t(AdvancedView);mo::last.fileDepth=1; // the lab's screen slides back as any section
 }
#endif
 selected=row;dirty=true;
}
void show(Layer next){
#if defined(MM_M9_PANEL_LAB)
 if(next==Panel){
  if(!mo::allocate()){notice(t("Not enough memory","Недостаточно памяти"),bad);return;}
  row=selected;layer=Panel;lab::open();return;
 }
#endif
 row=selected;layer=next;dirty=true;
 if(next==Storage)sdlab::open();
 if(next==Speed)speedlab::open();
 if(next==Vitals){traced=0;cells=0;grow=false;sample(millis());}
}
void enter(){change(AdvancedView);layer=Menu;sample(millis());}
bool key(int k){
 if(k==KeyHome||k==KeyMsg||k==KeyMap||k==KeySet)return false; // change() leaves the section
 if(layer!=Menu){
  bool stay=true;
  switch(layer){
#if defined(MM_M9_PANEL_LAB)
  case Panel:stay=lab::key(k);break;
#endif
  case Storage:stay=sdlab::key(k);break;
  case Speed:stay=speedlab::key(k);break;
  default:
   if(k==KeyLeft||k==KeyRight)cells^=1;
   stay=k!=KeyBack;
  }
  if(!stay&&page==AdvancedView)leave();
  return true;
 }
 if(k=='@'||k==KeyAdv||k==KeyGps)return false;
 if(k==KeyUp||k==KeyDown)selected=(selected+(k==KeyUp?Sections-1:1))%Sections;
 else if(k==Enter||k==KeyHold||k==KeyRight)show(sections[constrain(selected,0,Sections-1)]);
 else if(k==KeyBack)change(Settings,true);
 return true;
}
void tick(uint32_t now){
 if(page==AdvancedView&&(locked||powerOffPending()))leave();
 sdlab::tick(now);speedlab::tick(now);
 if(page!=AdvancedView||locked||wakeOnly)return;
 if(layer==Menu){if(now-sampledAt>=1000)sample(now);return;} // drawn with the clock, once a second
 if(layer!=Vitals||motionBusy(now))return;
 if(!grow){grow=true;grownAt=now;dirty=true;}
 if(now-sampledAt>=Step){sample(now);dirty=true;}
}
const char* layerName(){static const char* const names[]={"menu","display","sd","wifi_speed","resources"};return names[layer];}
}
