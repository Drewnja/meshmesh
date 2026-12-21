// Engineering build only. Draw synthetic frames without navigating or touching the inbox.
namespace lab {
bool fromHome=false,active=false,redraw=false;
uint8_t row=0,demo=0,steps=0,hz=60;
uint32_t due=0,elapsed=0,gap=0,samples=0;
constexpr uint8_t rates[]={40,50,60,72,75,82,90};
constexpr uint8_t codes[]={30,21,15,10,9,7,5};
constexpr uint8_t limits[]={0,30,40,50,60};
String name(){
 switch(demo){
 case 0:return t("Pages","Экраны");
 case 1:return t("Scroll","Прокрутка");
 case 2:return t("Grid","Сетка");
 default:return t("Fade","Затухание");
 }
}
String title(){return t("Display lab","Тест экрана");}
template<size_t N> uint8_t cycle(const uint8_t (&values)[N],int current,int dir){
 for(int i=0;i<int(N);++i)if(values[i]==current)return values[(i+dir+int(N))%N];
 return values[0];
}
bool refresh(int value){
 for(unsigned i=0;i<sizeof rates;i++)if(value==rates[i]){
  hardware.panelRefresh(codes[i]);hz=value;redraw=true;return true;
 }
 return false;
}
int fps(){return mo::intervalUs?1000000/mo::intervalUs:0;}
void pace(int limit){
 mo::intervalUs=limit?1000000u/limit:0;mo::nextFrameUs=mo::usNow();
 if(limit)hardware.panelTe(0);
}
void preset(bool fast){
 hardware.panelDma(false);
 hardware.panelClock(fast?80000000:40000000);
 if(fast)hardware.panelDma(true);
 refresh(60);pace(0);hardware.panelTe(fast?1:0);
 mo::stripeDirection=0;mo::panelOk=false;
}
void adjust(int dir){
 switch(row){
 case 0:demo=(demo+4+dir)%4;break;
 case 1:hardware.panelClock(hardware.panelHz()==40000000?80000000:40000000);mo::panelOk=false;break;
 case 2:hardware.panelDma(!hardware.panelDmaOn());mo::panelOk=false;break;
 case 3:refresh(cycle(rates,hz,dir));break;
 case 4:pace(0);hardware.panelTe((hardware.panelTeMode()+3+dir)%3);break;
 case 5:mo::stripeDirection=(int(mo::stripeDirection)+4+dir)%3-1;break;
 case 6:pace(cycle(limits,fps(),dir));break;
 }
}
void stop(){
 if(steps)elapsed=gap=samples=0;
 steps=0;mo::a.kind=mo::Idle;mo::inputFrame=false;mo::last=mo::Frame();
 motionNoToast();redraw=true;
}
void key(int k){
 if(k>='A'&&k<='Z')k+='a'-'A';
 if(steps){stop();if(k!=KeyHome)return;}
 redraw=true;
 if(k==KeyBack||k==KeyHome){stop();active=false;if(k==KeyHome||fromHome)change(Home,true);return;}
 if(k==KeyUp||k==KeyDown)row=(row+(k==KeyUp?6:1))%7;
 else if(k==KeyLeft||k==KeyRight||(k==Enter&&row)){elapsed=gap=samples=0;adjust(k==KeyLeft?-1:1);}
 else if(k=='r'||k=='f'){elapsed=gap=samples=0;preset(k=='f');}
 else if(k=='t'||k==Enter||(k>='1'&&k<='4')){
  if(k>='1'&&k<='4')demo=k-'1';
  if(mo::enabled()){steps=6;due=millis();elapsed=gap=samples=0;}
 }
}
void menu(){
 g().fillScreen(bg);
 text(12,18,title(),ink,bold);
 uint32_t period=hardware.panelTePeriod();
 textRight(307,18,hardware.panelTeReady()&&period?"TE "+String(1000000.f/period,1)+" Hz":"TE --",accent,small);
 const String labels[]={t("Test","Тест"),"SPI","DMA","LCD","TE","XY","FPS"};
 const String values[]={name(),String(hardware.panelHz()/1000000)+" MHz",flag(hardware.panelDmaOn()),
  String(hz)+" Hz",hardware.panelTeMode()?String("1 / ")+hardware.panelTeMode():flag(false),
  mo::stripeDirection<0?t("Left","Влево"):mo::stripeDirection>0?t("Right","Вправо"):"320 x 1",
  hardware.panelTeMode()?String("TE"):fps()?String(fps()):t("Auto","Само")};
 for(int i=0;i<7;i++){
  int y=26+23*i;
  if(i==row){panel(6,y,308,22,cardHi);panel(8,y+4,3,14,accent,1);}
  text(18,y+16,labels[i],i==row?ink:dim,body);
  textRight(302,y+16,fit(values[i],184,body),i==row?accent:ink,body);
 }
 panel(6,190,308,26,card);
 String status=elapsed?String(samples*1000000.f/elapsed,1)+" FPS    max "+String(gap/1000.f,1)+" ms":"1 - 4   /   T";
 if(!mo::enabled())status=t("Animations","Анимации")+"  "+flag(false);
 if(hardware.panelDmaError())status="DMA ! "+String(hardware.panelDmaError());
 textCenter(160,208,status,ink,bold);
 footer({{"T",t("Test","Тест")},{"R","40"},{"F","80 + DMA"},{"BACK",t("Back","Назад")}});
}
void scene(bool b){
 if(demo==2){
  g().fillScreen(b?0x0010:0);
  for(int x=0;x<320;x+=20)g().drawFastVLine(x,0,240,0xffff);
  for(int y=0;y<240;y+=20)g().drawFastHLine(0,y,320,0x8410);
  for(int x=8;x<320;x+=80)g().fillRect(x,0,5,240,b?0xffe0:0x07ff);
  g().drawLine(0,0,319,239,0xffff);g().drawLine(0,239,319,0,0xffff);
  g().fillRect(0,0,320,mo::Bar,bar); // The normal title band fades instead of sliding.
  return;
 }
 g().fillScreen(bg);
 bool tiles=b&&demo!=1;
 text(14,22,tiles?t("Menu","Меню"):t("Chats","Чаты"),ink,bold);
 textRight(304,22,"M9   /   "+name(),accent,small);
 const uint16_t colors[]={accent,violet,ok,warn,info,bad};
 const Icon icons[]={IcChat,IcTower,IcRoom,IcSensor,IcPin,IcHelp};
 for(int i=0;i<6;i++){
  int n=(i+(b&&!tiles))%6;
  if(tiles){
   int x=9+i%3*102,y=36+i/3*96;
   panel(x,y,96,88,cardHi,12);icon(icons[n],x+48,y+34,18,colors[n],cardHi);
   textCenter(x+48,y+72,String("M9  /  0")+String(n+1),ink,small);
  }else{
   int y=32+i*34;
   panel(8,y,304,31,card);
   g().fillCircle(26,y+15,10,colors[n]);text(46,y+21,String("M9   0")+String(n+1),ink,bold);
   panel(120,y+13,42+n*15,5,cardHi,2);textRight(300,y+20,String(12+n)+" dB",dim,small);
  }
 }
}
void tick(uint32_t now){
 mo::inputFrame=false;
 if(steps&&!mo::enabled())stop();
 if(steps&&mo::a.kind!=mo::Idle){
  motionTick(now);
  if(mo::a.kind==mo::Idle){
   const auto& s=mo::panelStats;
   if(s.frames>1){samples+=s.frames-1;elapsed+=s.lastAt-s.firstAt;gap=max(gap,s.maxGap);}
   --steps;redraw=true;due=millis()+95;
  }
  return;
 }
 if(!redraw&&int32_t(now-due)<0)return;
 if(steps){
  if(steps==6&&redraw){scene(false);mo::frame(millis());redraw=false;due=millis()+95;return;}
  if(int32_t(now-due)<0)return;
  bool forward=!(steps&1);
  memcpy(mo::shown,mo::panel,mo::W*mo::H*2);
  scene(forward);
  mo::a=mo::Anim();
  now=millis();
  mo::start(demo==1?mo::Scroll:demo==3?mo::Fade:forward?mo::Push:mo::Pop,now,340);
  if(demo==1){
   mo::a.top=mo::a.y0=32;mo::a.y1=236;mo::a.slots=6;mo::a.pitch=34;mo::a.dir=forward?1:-1;
  }
  mo::panelStats={};mo::panelStats.firstDmaChunk=hardware.panelDmaChunks();
  mo::hold(now);mo::frame(now);
 }else{
  menu();mo::hold(now);mo::frame(now);due=now+600;redraw=false;
 }
}
}
