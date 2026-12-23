// One NVS byte: 0 off, 1 manual, otherwise the battery threshold in percent.
namespace energy {
constexpr uint8_t choices[]={0,1,10,15,20,25,30,40,50};
uint8_t policy=20, draftPolicy=20;
bool active=false;
uint8_t level=0;
uint32_t activated=0,litAt=0;
bool refresh=false,rising=false;
String title(){return t("Battery saver","Энергосбережение");}
String label(uint8_t v){
 if(v<2)return flag(v);
 return t("Auto","Авто")+" · "+String(v)+"%";
}
void load(Preferences& p){
 level=config.brightness;
 uint8_t stored=p.getUChar("saver",20);
 for(auto c:choices)if(c==stored)policy=c;
}
void sample(uint32_t now,bool force=false){
 static uint32_t last=0;
 static int streak=0;
 if(!force&&now-last<1000)return;
 last=now;
 uint16_t mv=hardware.batteryMv;
 if(policy<2){if(policy==1&&!active)activated=now;active=policy==1;streak=0;return;}
 if(!mv)return;
 // Require sustained low voltage and a 10 point recovery margin. A burst of
 // LoRa transmission or the backlight turning off should not flip modes.
 int pct=batteryPercent(mv);
 bool want=active?pct<policy+10:pct<=policy;
 if(want==active)streak=0;
 else if(force||++streak>=(active?60:5)){active=want;if(active)activated=now;streak=0;dirty=true;}
}
// Absolute time instead of one PWM step per loop. Quadratic luminance gives
// finer steps near black. Keep a little time at minimum before panel sleep.
uint8_t ramp(uint8_t from,uint8_t to,uint32_t elapsed,uint32_t duration){
 if(elapsed>=duration)return to;
 uint32_t f=(duration-elapsed)*256/duration;
 return to+((from-to)*f*f+32768)/65536;
}
uint8_t light(uint8_t normal,uint32_t age,uint32_t timeout,bool save){
 uint8_t base=normal;
 if(save){
  if(timeout)timeout=min(timeout,uint32_t(15000));
  if(age>4000)base=ramp(normal,max(1,int(normal)*2/5),age-4000,1400);
 }
 if(!timeout)return base;
 if(age>=timeout)return 0;
 uint32_t left=timeout-age;
 return left>=1900?base:ramp(base,1,1900-left,1700);
}
bool tick(uint32_t now){
 sample(now);
 if(wakeOnly)return true;
 if(!level&&!rising){
#if !defined(MM_UI_PREVIEW)
  if(!hardware.prepareDisplay())return false;
#endif
  refresh=dirty=true;mo::a.kind=mo::Idle;mo::inputFrame=false;mo::panelOk=false;
  return true;
 }
 uint32_t age=now-lastInput;
 if(active)age=min(age,now-activated);
 uint8_t next=light(config.brightness,age,config.dimAfter*1000u,active);
 if(rising){
  uint32_t elapsed=now-litAt;
  rising=elapsed<120;
  if(rising)next=uint8_t(next*(120*120-(120-elapsed)*(120-elapsed))/(120*120));
 }
 if(next!=level){hardware.brightness(next);level=next;}
 if(!next&&!rising)wakeOnly=true;
 return true;
}
void painted(){
 if(refresh){refresh=false;rising=true;litAt=millis();}
}
void wake(){
 if(level&&!rising&&level!=config.brightness){level=config.brightness;hardware.brightness(level);}
}
void adjust(int dir){
 for(int i=0;i<int(sizeof choices);i++)if(choices[i]==draftPolicy){
  draftPolicy=choices[(i+int(sizeof choices)+dir)%int(sizeof choices)];return;
 }
}
void finish(bool save){
 if(save&&draftPolicy!=policy){
  Preferences prefs;
  bool opened=prefs.begin("meshmesh-ui",false);
  bool wrote=opened&&prefs.putUChar("saver",draftPolicy)==1;
  if(opened)prefs.end();
  if(!wrote){notice(t("Settings not saved","Настройки не сохранены"),bad);return;}
  policy=draftPolicy;sample(millis(),true);
 }
 change(Settings,true);selected=8;
}
void draw(){
 int pct=batteryPercent(hardware.batteryMv);
 uint16_t c=active?ok:accent;
 panel(12,33,296,73,card,12);
 g().drawRoundRect(26,52,61,31,6,c);g().fillRoundRect(88,61,4,13,2,c);
 if(hardware.batteryMv&&pct>0)g().fillRoundRect(30,56,max(1,pct*53/100),23,3,c);
 text(106,63,hardware.batteryMv?String(pct)+"%":"—",ink,bold);
 text(106,85,fit(title()+" · "+flag(active),192,small),c,small);
 panel(12,115,296,42,cardHi,10);g().drawRoundRect(12,115,296,42,10,accent);
 tri(29,136,-1,5,accent);tri(289,136,1,5,accent);
 textCenter(160,142,label(draftPolicy),ink,bold);
 textCenter(160,180,fit(t("Dims after 4 s of inactivity","Снижает яркость через 4 с покоя"),300,small),dim,small);
 textCenter(160,199,fit(t("LoRa, Wi-Fi and BLE stay on","LoRa, Wi-Fi и BLE работают как обычно"),300,small),dim,small);
 footer({{"<>",t("Select","Выбор")},{"OK",t("Save","Сохранить")},{"BACK",t("Cancel","Отмена")}});
}
}
