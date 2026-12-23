// Home sound switch. Called inside mo, with the destination canvas already drawn.
namespace soundHud {
constexpr int Top=21,Bottom=79;
constexpr uint32_t Hold=1300,End=1510;
constexpr uint16_t coral=rgb(0xff655f);
bool visible=false;
uint32_t started=0;
String label;
int width=0;

void toggle(){
 bool on=!config.sound;
 Preferences p;
 bool opened=p.begin("meshmesh",false);
 bool saved=opened&&p.putBool("sound",on)==1;
 if(opened)p.end();
 if(!saved){visible=false;notice(t("Settings not saved","Настройки не сохранены"),bad);return;}
 config.sound=on;
 if(!on)tones::stop();
 label=on?String(t("Sound","Звук"))+" · "+flag(true):String(t("Mute","Без звука"));
 label=fit(label,218,bold);
 width=max(144,measure(label,bold)+68);
 started=millis();visible=true;
 if(!panel){visible=false;notice(label,on?accent:coral);}
}
void tick(uint32_t now){
 if(visible&&(page!=Home||locked||wakeOnly||final||layoutHelp||now-started>=End)){
  visible=false;dirty=true;
 }
}
bool moving(uint32_t now){
 if(!visible||!enabled()||energy::active)return false;
 uint32_t age=now-started;
 return age<500||age>=Hold;
}
void smallBell(int x){
 auto& d=g();
 d.fillRoundRect(x-4,5,9,9,4,coral);d.drawFastHLine(x-5,13,11,coral);
 d.drawFastHLine(x-1,15,3,coral);d.drawLine(x-5,5,x+5,15,bar);
 d.drawLine(x-5,4,x+5,14,coral);
}
// Sweep a diagonal cut over a filled bell. On unmute the bell swings about its crown.
void bell(int x,int y,float swing,int slash,uint16_t color,uint16_t base){
 auto& d=g();
 for(int i=-9;i<=11;i++){
  int w=i<-7?1:i<-3?int(sqrtf(36.f-(i+2)*(i+2))):i<=3?6:i<=6?i+3:i==7?9:i==8?0:i==11?1:2;
  if(w)d.drawFastHLine(x-w+lroundf(swing*(i+9)),y+i,2*w+1,color);
 }
 if(slash>0){
  int l=x-10,t=y-10;
  for(int i=-3;i<=3;i++)d.drawLine(l+i,t,l+i+slash,t+slash,base);
  for(int i=-1;i<=1;i++)d.drawLine(l+i,t,l+i+slash,t+slash,color);
 }
}
// Borrow the outgoing frame only while idle. Restore the canvas before sampling
// a new transition. No extra sprite or per-frame redraw of the launcher.
bool paint(uint32_t now){
 if(!visible||a.kind!=Idle||page!=Home||locked||final)return false;
 auto& d=g();auto* pixels=d.getBuffer();
 memcpy(shown+Top*W,pixels+Top*W,(Bottom-Top)*W*2);
 uint32_t age=now-started;
 bool animate=enabled()&&!energy::active,full=animate&&mode==Full;
 float opacity=!animate?1.f:age<Hold?EaseOut(min(1.f,age/160.f)):1-EaseIn(min(1.f,(age-Hold)/210.f));
 float progress=full&&age<Hold?spring(age*.001f,.72f,.30f):opacity;
 int w=width,x=(W-w)/2,y=30+(full?lerp(-8,0,progress):0);
 uint16_t color=config.sound?accent:coral,base=rgb(0x0b1017);
 d.fillRoundRect(x,y+3,w,40,20,bar);
 d.fillRoundRect(x,y,w,40,20,base);
 d.drawRoundRect(x,y,w,40,20,blend(line,color,11));
 int cx=x+23,cy=y+19;
 uint16_t tint=blend(base,color,5);
 d.fillCircle(cx,cy+1,15,tint);
 float p=full?EaseInOut(constrain((int(age)-95)/220.f,0.f,1.f)):1.f;
 float swing=full&&config.sound&&age<500?.38f*sinf(age*.042f)*expf(-.007f*float(age)):0.f;
 bell(cx,cy,swing,lerp(0,20,config.sound?1-p:p),color,tint);
 textCenter(x+(w+32)/2,y+25,label,ink,bold);
 if(opacity<1){
  uint32_t k=alpha(opacity);
  for(int r=y;r<y+43;r++)for(int i=r*W+x;i<r*W+x+w;i++)pixels[i]=blend(shown[i],pixels[i],k);
 }
 return true;
}
void restore(){memcpy(g().getBuffer()+Top*W,shown+Top*W,(Bottom-Top)*W*2);}
}
