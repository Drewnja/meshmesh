// Quick settings of the M9 pull-down shade: a block 320x78 with four switches and the screen brightness.
// Included by Ui.cpp inside its namespace after UiM9Wardrive.inc. The shade owns the page, the slide and the pacing:
// it calls draw() with the moving top edge, key() while the block has the focus, tick() on every loop, leave() on closing.
// Everything here switches without a restart, through the same calls as the settings pages. An open Display draft
// follows only the values its user has not changed.
void shadeSettings(Page target); // closes the shade and opens the page; the page already open stays as it is
namespace quickpanel {
constexpr int Height=78;
enum Tile:uint8_t {Wifi,Ble,Sound,Saver,Tiles};
constexpr int TileW=73,TileH=46,TileStep=77,BarY=52,BarW=262,BarH=24;
constexpr uint32_t SaveAfter=900; // a series of presses is one write
constexpr float Half=.45f;        // on, but not working now: searching, paused, automatic saver at rest
constexpr uint16_t saverHue=rgb(0xffd60a); // as the battery in the status bar

int column=0;bool slider=false;
bool visible=false,primed=false,unfinished=false,ringOn=false;
float goal[Tiles],from[Tiles];uint32_t turnedAt[Tiles];
mo::Rect ringFrom,ringTo;uint32_t ringAt=0;
int barFrom=0,barTo=0;uint32_t barAt=0;
uint8_t seenState=0,seenPolicy=0;uint32_t seenStep=0;String seenSsid;
uint8_t autoLevel=20;             // the threshold the saver returns to
bool lightEdited=false,saverEdited=false,lightFollows=false,saverFollows=false;
uint8_t lightWas=0,saverWas=0;uint32_t editedAt=0;

bool animated(){return mo::enabled()&&!energy::active;}
bool full(){return animated()&&mo::mode==mo::Full;}
float eased(uint32_t at,uint32_t now,uint32_t ms){return mo::EaseOut(min(1.f,(now-at)/float(ms)));}
bool searching(){return internet.enabled&&!internet.online()&&internet.state!=Internet::NoNetwork&&internet.state!=Internet::Paused;}
bool networkSaved(){for(unsigned i=0;i<Internet::MaxSaved;i++)if(internet.savedName(i).length())return true;return false;}

float wanted(int i){
 switch(i){
 case Wifi:return !internet.enabled?0:internet.online()?1:Half;
 case Ble:return bleActive();
 case Sound:return config.sound;
 default:return energy::active||energy::policy==1?1:energy::policy?Half:0;
 }
}
float levelOf(int i,uint32_t now){return animated()?from[i]+(goal[i]-from[i])*eased(turnedAt[i],now,180):goal[i];}
int barNow(uint32_t now){return full()?mo::lerp(barFrom,barTo,eased(barAt,now,110)):barTo;}
mo::Rect ringNow(uint32_t now){
 if(!full()||now-ringAt>=190)return ringTo;
 float e=mo::Navigate((now-ringAt)/190.f);mo::Rect r;
 r.x=mo::lerp(ringFrom.x,ringTo.x,e);r.y=mo::lerp(ringFrom.y,ringTo.y,e);
 r.w=mo::lerp(ringFrom.w,ringTo.w,e);r.h=mo::lerp(ringFrom.h,ringTo.h,e);return r;
}
// Takes the values from the device, whoever changed them (a key, the page, the app); true: the block looks different.
String portalUrl;
uint32_t addressAt=0;
bool sync(uint32_t now){
 bool changed=!primed;
 // Avoid a Wi-Fi stack call per frame. Refresh the lease even if the SSID is unchanged.
 if(!primed||seenState!=internet.state||seenSsid!=internet.ssid||now-addressAt>=2000){
  addressAt=now;
  String ip=internet.online()?internet.address():String();
  String url=ip.length()&&ip!="0.0.0.0"?"http://"+ip:String();
  if(portalUrl!=url){portalUrl=url;changed=true;}
 }
 for(int i=0;i<Tiles;i++){
  float v=wanted(i);
  if(!primed){from[i]=goal[i]=v;turnedAt[i]=now-1000;}
  else if(v!=goal[i]){from[i]=levelOf(i,now);goal[i]=v;turnedAt[i]=now;changed=true;}
 }
 if(!primed){barFrom=barTo=config.brightness;barAt=now-1000;}
 else if(barTo!=config.brightness){barFrom=barNow(now);barTo=config.brightness;barAt=now;changed=true;}
 if(seenState!=internet.state||seenPolicy!=energy::policy||seenSsid!=internet.ssid){
  seenState=internet.state;seenPolicy=energy::policy;seenSsid=internet.ssid;changed=true;
 }
 primed=true;return changed;
}

void saveFailed(){notice(t("Settings not saved","Настройки не сохранены"),bad);}
// One key each: Config::save would rewrite every setting. NVS skips a value it already holds.
void flush(){
 if(lightEdited){
  lightEdited=false;Preferences p;bool opened=p.begin("meshmesh",false);
  bool saved=opened&&p.putUChar("light",config.brightness)==1;if(opened)p.end();
  if(!saved){config.brightness=lightWas;if(lightFollows)draft.brightness=lightWas;if(!wakeOnly)energy::wake();saveFailed();}
 }
 if(saverEdited){
  saverEdited=false;Preferences p;bool opened=p.begin("meshmesh-ui",false);
  bool saved=opened&&p.putUChar("saver",energy::policy)==1;if(opened)p.end();
  if(!saved){energy::policy=saverWas;if(saverFollows)energy::draftPolicy=saverWas;energy::sample(millis(),true);saveFailed();}
 }
}
void setLight(int dir){
 int v=config.brightness,next=constrain(v+dir*(v+min(dir,0)<40?5:15),10,255); // finer steps near the dark end
 if(next==v)return;
 if(!lightEdited){lightEdited=true;lightWas=v;lightFollows=draft.brightness==v;}
 config.brightness=next;if(lightFollows)draft.brightness=next;
 editedAt=millis();energy::wake();
}
// Automatic at its threshold, on, off. The threshold itself is set on the saver's page.
void nextSaver(){
 uint8_t was=energy::policy;
 if(!saverEdited){saverEdited=true;saverWas=was;saverFollows=energy::draftPolicy==was;}
 if(was>1)autoLevel=was;
 energy::policy=was>1?1:was==1?0:autoLevel;
 if(saverFollows)energy::draftPolicy=energy::policy;
 editedAt=millis();energy::sample(editedAt,true);
}
void switchSound(){
 bool on=!config.sound,follows=draft.sound==config.sound;
 Preferences p;bool opened=p.begin("meshmesh",false);
 bool saved=opened&&p.putBool("sound",on)==1;if(opened)p.end();
 if(!saved){saveFailed();return;}
 config.sound=on;if(follows)draft.sound=on;
 if(!on)tones::stop();
}
void switchWifi(){
 if(config.role!=RoleNormal){notice(t("Internet over Wi-Fi is off in this mode","Интернет по Wi-Fi выключен в этом режиме"),warn);return;}
 internet.setEnabled(!internet.enabled); // the client keeps modem sleep on for BLE and yields to the access point
 if(!internet.enabled)return;
 if(!networkSaved()){flush();shadeSettings(NetList);return;}
 if(portalActive())notice(t("Paused: access point on","Пауза: включена точка доступа"),warn);
}
void switchBle(){
 bool was=bleActive();bleToggle(); // the controller stays up: off is no advertising and no connections
 if(bleActive()==was)notice(t("Bluetooth did not switch","Bluetooth не переключился"),warn);
}
void settings(){
 flush();
 Page target=slider?Display:column==Wifi?(config.role==RoleNormal&&!internet.online()?NetList:Network):column==Ble?Network:column==Sound?TonesView:EnergyView;
 if(page==target){shadeSettings(target);return;} // its draft, editor or selection stays
 if(target==EnergyView)energy::draftPolicy=energy::policy;
 if(target==TonesView)tonesui::open();
 int row=slider||column==Ble?2:target==Network&&internet.online()?1:0; // Brightness; Bluetooth LE
 shadeSettings(target);
 if(row&&page==target)selected=row;
}

void strike(int x,int y,int length,uint16_t color,uint16_t base){
 if(length<=0)return;
 int l=x-length/2,top=y-length/2;
 for(int i=-3;i<=3;i++)g().drawLine(l+i,top,l+i+length,top+length,base);
 for(int i=-1;i<=1;i++)g().drawLine(l+i,top,l+i+length,top+length,color);
}
void symbol(int i,int x,int y,float level,uint16_t color,uint16_t base,uint32_t now){
 auto& d=g();
 if(i==Wifi){
  // While searching the waves light up one after another.
  bool wave=searching()&&full();int lit=wave?int(seenStep%4):3;
  uint16_t rest=motion::blend(base,color,10);
  for(int k=1;k<=3;k++)for(int w=0;w<2;w++)arc(x,y+7,k*4+1-w,-45,45,k<=lit?color:rest);
  d.fillCircle(x,y+7,1,color);
 }else if(i==Ble)icon(IcBle,x,y,9,color,base);
 else if(i==Sound){
  uint32_t age=now-turnedAt[Sound];
  mo::soundHud::bell(x,y-1,full()&&config.sound&&age<500?.3f*sinf(age*.042f)*expf(-age*.007f):0,0,color,base);
 }else{
  d.drawRoundRect(x-10,y-6,18,12,3,color);d.drawRoundRect(x-9,y-5,16,10,2,color);
  d.fillRect(x+9,y-2,2,4,color);d.fillRect(x-6,y-2,5,4,color);
 }
 // Reduced motion: the stroke is there or not, only the colours fade.
 float off=full()?1-min(1.f,level/Half):goal[i]>0?0:1;
 strike(x,y,lroundf(18*off),color,base);
}
String named(const String& name,const String& state){ // a long name gives way to the state
 String s=name+" · "+state;return measure(s,small)<=TileW-6?s:state;
}
String caption(int i){
 switch(i){
 case Wifi:
  if(!internet.enabled)return named("Wi-Fi",flag(false));
  if(internet.online())return internet.ssid.length()?internet.ssid:named("Wi-Fi",flag(true));
  if(internet.state==Internet::Paused)return t("Paused","Пауза");
  if(internet.state==Internet::NoNetwork)return t("No network","Нет сети");
  return "Wi-Fi ...";
 case Ble:return named("BLE",flag(bleActive()));
 case Sound:return named(t("Sound","Звук"),flag(config.sound));
 default:return energy::policy>1?named(t("Auto","Авто"),String(energy::policy)+"%"):named(t("Saver","Эконом"),flag(energy::policy));
 }
}
void sun(int x,int y,uint16_t c){
 auto& d=g();d.fillCircle(x,y,3,c);
 for(int k:{-1,1}){
  d.fillRect(x+(k<0?-7:6),y,2,1,c);d.fillRect(x,y+(k<0?-7:6),1,2,c);
  d.drawLine(x+k*4,y-4,x+k*5,y-5,c);d.drawLine(x+k*4,y+4,x+k*5,y+5,c);
 }
}

uint16_t tint(float level){return level>.7f?bg:level>.2f?ink:dim;} // the icon on its chip

void draw(int y,bool focused){
 uint32_t now=millis();visible=true;
 if(searching())seenStep=now/160;
 sync(now);unfinished=false;
 const uint16_t hues[Tiles]={ok,info,accent,saverHue};
 for(int i=0;i<Tiles;i++){
  int x=8+i*TileStep,top=y+2;bool focus=focused&&!slider&&column==i;
  float level=levelOf(i,now);uint32_t age=now-turnedAt[i];
  uint16_t under=focus?cardHi:card;panel(x,top,TileW,TileH,under,10);
  uint16_t chip=motion::blend(line,hues[i],motion::alpha(level));
  uint16_t color=motion::blend(tint(from[i]),tint(goal[i]),animated()?motion::alpha(eased(turnedAt[i],now,180)):32);
  int inset=full()&&age<180?lroundf(2*sinf(age*float(M_PI)/180)):0; // the pressed chip gives a little
  panel(x+22+inset,top+4+inset,29-2*inset,27-2*inset,chip,9);
  symbol(i,x+36,top+17,level,color,chip,now);
  textCenter(x+TileW/2,top+41,fit(caption(i),TileW-6,small),focus||goal[i]>=1?ink:dim,small);
  if(animated()&&age<(i==Sound&&full()?500u:180u))unfinished=true;
 }
 int top=y+BarY,value=barNow(now);bool focus=focused&&slider;
 panel(8,top,BarW,BarH,focus?cardHi:card,BarH/2);
 panel(8,top,BarH+(value-10)*(BarW-BarH)/245,BarH,focus?accent:motion::blend(card,accent,16),BarH/2);
 sun(20,top+12,focus?bg:ink);
 textRight(312,top+16,String((config.brightness*100+127)/255)+"%",focus?ink:dim,bold);
 if(full()&&now-barAt<110)unfinished=true;
 // The ring glides between the switches and the bar; it is relative to the block, which may be sliding itself.
 mo::Rect spot;
 if(slider){spot.x=8;spot.y=BarY;spot.w=BarW;spot.h=BarH;}
 else{spot.x=8+column*TileStep;spot.y=2;spot.w=TileW;spot.h=TileH;}
 if(!focused)ringOn=false;
 else{
  if(!ringOn){ringFrom=ringTo=spot;ringAt=now-1000;ringOn=true;}
  else if(spot!=ringTo){ringFrom=ringNow(now);ringTo=spot;ringAt=now;}
  mo::Rect r=ringNow(now);ring(r.x,y+r.y,r.w,r.h,r.h<=30?12:10,accent);
  if(full()&&now-ringAt<190)unfinished=true;
 }
}

// false: the focus leaves the block (down from the brightness, or BACK).
bool key(int k){
 if(k==KeyBack)return false;
 if(k=='s'||k=='S'){settings();return true;}
 if(slider){
  if(k==KeyDown)return false;
  if(k==KeyUp)slider=false;
  else if(k==KeyLeft)setLight(-1);
  else if(k==KeyRight)setLight(1);
 }else if(k==KeyDown)slider=true;
 else if(k==KeyLeft)column=max(0,column-1);
 else if(k==KeyRight)column=min(Tiles-1,column+1);
 else if(k==Enter){
  if(column==Wifi)switchWifi();
  else if(column==Ble)switchBle();
  else if(column==Sound)switchSound();
  else nextSaver();
 }
 dirty=true;return true;
}
void focus(){slider=true;} // up from the buttons under the block
bool tick(uint32_t now){
 if((lightEdited||saverEdited)&&int32_t(now-editedAt)>=int32_t(SaveAfter))flush();
 if(!visible)return false;
 bool changed=sync(now);
 return changed||unfinished||(searching()&&full()&&now/160!=seenStep);
}
void leave(){flush();visible=primed=unfinished=ringOn=slider=false;}
}
