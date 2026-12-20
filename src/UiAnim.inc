// Motion on the 128x64 monochrome panels (MM_ANIM: Heltec V4 and the ESP32 boards with an SSD1306/SH1106 OLED; not
// the nRF52 boards, whose 1 MB flash has no room, nor e-ink or colour TFTs). Included in UiHeltec.cpp's namespace.
// - Transitions (animStart, animCompose): the frame shown last is kept packed (1 KB) and the new one slides over it
//   (pages sideways, items of a page up/down, popups down from the top) or dissolves into it (a menu or popup closing).
//   Between two screens with the header line the header and footer stay put: the content and the title slide.
// - Glides (glide): a value that eases to its target, for the lit bar of a list, its scroll and the page dots.
// - Clipped text (clipText): fonts drawn through ClipGfx, so rows of a scrolling list end at its edges.
// Frames come as fast as the panel takes them while anything moves (animBusyUntil, uiTick); time is millis(), so a
// frame drawn late shows the motion further on. The preview settles each motion (uiSettle) before a screenshot.
// Everything here is short (at most ~0.3 s): a frame costs ~25 ms on the 400 kHz bus and holds the loop meanwhile.
#if MM_ANIM
uint32_t animBusyUntil=0;bool animSettle=false;
int8_t pageDir=1; // the last page change (showPage): 1 forward, -1 back
void animKeep(uint32_t until){if(int32_t(until-animBusyUntil)>0)animBusyUntil=until;}
float easeOut(float p){p=constrain(p,0.f,1.f);float q=1-p;return 1-q*q*q;} // cubic: fast start, soft stop
float easeBack(float p){p=constrain(p,0.f,1.f);float q=p-1;return 1+q*q*(2.4f*q+1.4f);} // a slight overshoot
float easeIn(float p){p=constrain(p,0.f,1.f);return p*p;}
// 0..1 through a motion of ms started at `at` (0: none); keeps fast frames until it ends.
float animPhase(uint32_t at,uint16_t ms){if(animSettle||!at)return 1;uint32_t e=millis()-at;if(e>=ms)return 1;animKeep(at+ms);return float(e)/ms;}
// A value easing to its target. Its first target, and every target after animSnap() (a new screen), is taken at once.
uint8_t glideEpoch=1;
struct Glide{float from=0,to=0;uint32_t at=0;uint8_t epoch=0;};
void animSnap(){if(!++glideEpoch)glideEpoch=1;}
float glide(Glide& g,float target,uint16_t ms=170){
 if(g.epoch!=glideEpoch||animSettle){g.epoch=glideEpoch;g.from=g.to=target;g.at=0;return target;}
 float now=g.from+(g.to-g.from)*easeOut(animPhase(g.at,ms));
 if(target!=g.to){g.from=now;g.to=target;g.at=millis();if(!g.at)g.at=1;animKeep(g.at+ms);}
 return now;
}
// Text clipped to a rectangle: the font draws through this instead of the canvas while clipText is on.
struct ClipGfx:Adafruit_GFX{
 int16_t x0=0,y0=0,x1=128,y1=64;
 ClipGfx():Adafruit_GFX(128,64){}
 void drawPixel(int16_t x,int16_t y,uint16_t c) override{if(x>=x0&&x<x1&&y>=y0&&y<y1)hardware.canvas->drawPixel(x,y,c);}
 void drawFastHLine(int16_t x,int16_t y,int16_t w,uint16_t c) override{if(y<y0||y>=y1)return;int16_t a=max(x,x0),b=min<int16_t>(x+w,x1);if(b>a)hardware.canvas->drawFastHLine(a,y,b-a,c);}
 void drawFastVLine(int16_t x,int16_t y,int16_t h,uint16_t c) override{if(x<x0||x>=x1)return;int16_t a=max(y,y0),b=min<int16_t>(y+h,y1);if(b>a)hardware.canvas->drawFastVLine(x,a,b-a,c);}
} clipGfx;
bool clipping=false;
Adafruit_GFX& ink(){return clipping?static_cast<Adafruit_GFX&>(clipGfx):*hardware.canvas;}
void clipText(int x0,int y0,int x1,int y1){clipGfx.x0=x0;clipGfx.y0=y0;clipGfx.x1=x1;clipGfx.y1=y1;hardware.font.begin(clipGfx);clipping=true;}
void unclip(){if(clipping)hardware.font.begin(*hardware.canvas);clipping=false;}
// Lit pixels go dark and dark ones lit inside the rectangle (rows y0..y1 only); its corners stay, so it looks rounded.
void invertRect(int x,int y,int w,int h,int y0=0,int y1=64){
 uint16_t* b=hardware.canvas->getBuffer();
 for(int j=max({y,y0,0});j<min({y+h,y1,64});j++)for(int i=max(x,0);i<min(x+w,128);i++){
  if((j==y||j==y+h-1)&&(i==x||i==x+w-1))continue;uint16_t& p=b[j*128+i];p=p?0:1;}
}
// Transitions. Left: the new frame comes in from the right (forward); Right: from the left (back); Up: from below;
// Down: from the top; Fade: a dither dissolve.
enum Move:uint8_t{MoveNone,MoveLeft,MoveRight,MoveUp,MoveDown,MoveFade};
uint8_t animPrev[128*64/8];uint8_t moveKind=MoveNone;uint16_t moveMs=0;uint32_t moveAt=0;bool moveWhole=false;
int titleRoom=0,prevTitleRoom=0; // the header's title width (header()): it slides apart from the icons
bool prevPixel(int x,int y){return animPrev[y*16+(x>>3)]>>(7-(x&7))&1;}
bool headerLine(bool prev){const uint16_t* b=hardware.canvas->getBuffer();for(int x=0;x<128;x++)if(!(prev?prevPixel(x,10):b[10*128+x]!=0))return false;return true;}
// whole: the full screen moves even between two screens with the header (a popup, the chat opening).
void animStart(uint8_t kind,uint16_t ms,bool whole=false){
 if(animSettle||!hardware.canvas)return;
 const uint16_t* b=hardware.canvas->getBuffer();memset(animPrev,0,sizeof animPrev);
 for(int i=0;i<128*64;i++)if(b[i])animPrev[i>>3]|=0x80>>(i&7);
 moveKind=kind;moveMs=ms;moveAt=millis();if(!moveAt)moveAt=1;moveWhole=whole;prevTitleRoom=titleRoom;animKeep(moveAt+ms);
}
// The two frames joined in a rectangle: the canvas holds the new one, animPrev the old one.
void slideRect(int x0,int y0,int x1,int y1,uint8_t kind,float e){
 uint16_t* b=hardware.canvas->getBuffer();int w=x1-x0,h=y1-y0;uint16_t row[128];
 if(kind==MoveLeft||kind==MoveRight){int s=lroundf((1-e)*w);
  for(int y=y0;y<y1;y++){uint16_t* r=b+y*128;memcpy(row,r+x0,w*2);
   for(int i=0;i<w;i++){
    if(kind==MoveLeft)r[x0+i]=i<s?prevPixel(x0+i+w-s,y):row[i-s];
    else r[x0+i]=i<w-s?row[i+s]:prevPixel(x0+i-(w-s),y);}}
  return;}
 if(kind==MoveUp||kind==MoveDown){int s=lroundf((1-e)*h);
  if(kind==MoveUp){for(int j=h-1;j>=0;j--){uint16_t* r=b+(y0+j)*128;if(j>=s)memcpy(r+x0,b+(y0+j-s)*128+x0,w*2);else for(int i=0;i<w;i++)r[x0+i]=prevPixel(x0+i,y0+j+h-s);}}
  else for(int j=0;j<h;j++){uint16_t* r=b+(y0+j)*128;if(j<h-s)memcpy(r+x0,b+(y0+j+s)*128+x0,w*2);else for(int i=0;i<w;i++)r[x0+i]=prevPixel(x0+i,y0+j-(h-s));}
  return;}
 static const uint8_t bayer[16]={0,8,2,10,12,4,14,6,3,11,1,9,15,7,13,5};int level=int(e*16);
 for(int y=y0;y<y1;y++)for(int x=x0;x<x1;x++)if(bayer[(y&3)*4+(x&3)]>=level)b[y*128+x]=prevPixel(x,y);
}
void animCompose(){
 if(!moveKind)return;float p=animPhase(moveAt,moveMs);if(p>=1){moveKind=MoveNone;return;}
 float e=moveKind==MoveFade?p:easeOut(p);
 bool chrome=!moveWhole&&moveKind!=MoveFade&&headerLine(true)&&headerLine(false);
 if(!chrome){slideRect(0,0,128,64,moveKind,e);return;}
 slideRect(0,11,128,57,moveKind,e);
 int room=min(titleRoom,prevTitleRoom);if((moveKind==MoveLeft||moveKind==MoveRight)&&room>8)slideRect(0,0,room,10,moveKind,e);
}
// The OLED's light: up from dark when the screen wakes, down before it goes off.
uint32_t fadeAt=0;uint8_t fadeFrom=0,fadeTo=0,fadeLevel=0;bool fadeOff=false;
void fadeTick(){
 if(!fadeAt)return;uint32_t e=millis()-fadeAt;uint16_t ms=fadeOff?450:260;
 static uint32_t sent=0;if(e<ms&&millis()-sent<15)return;sent=millis();
 float p=e>=ms?1:float(e)/ms,k=fadeOff?easeIn(p):easeOut(p);
 int level=fadeFrom+lroundf((int(fadeTo)-int(fadeFrom))*k);
 if(e>=ms){fadeAt=0;if(fadeOff){fadeLevel=0;hardware.brightness(0);return;}}
 fadeLevel=max(1,level);hardware.brightness(fadeLevel);
}
#endif
// The screen wakes (a key, a message): the panel lights up again, fading in on the OLED boards.
void wakeScreen(){
 if(!screenOff)return;screenOff=false;
#if MM_ANIM
 fadeFrom=fadeAt||fadeLevel?fadeLevel:0;fadeTo=config.brightness;fadeOff=false;fadeAt=millis();if(!fadeAt)fadeAt=1;fadeTick();
#else
 hardware.brightness(config.brightness);
#endif
}
// The screen goes dark after config.dimAfter: fading out on the OLED boards; keys wake it meanwhile.
void dimScreen(){
 screenOff=true;
#if MM_ANIM
 fadeFrom=fadeAt?fadeLevel:config.brightness;fadeTo=0;fadeOff=true;fadeAt=millis();if(!fadeAt)fadeAt=1;fadeLevel=fadeFrom;
#else
 hardware.brightness(0);
#endif
}
// A notice (notice()) in a box with its top at y, shown for ms. MM_ANIM: it rises in from the bottom edge and drops
// away at the end, and it is laid over the frame after the transition (present), so it stays put while the screen moves.
uint32_t toastEnd=0;
#if MM_ANIM
int toastY=-1;uint32_t toastMs=0;
void toast(int y,uint32_t ms){toastY=y;toastMs=ms;}
void drawToast(){
 int y=toastY;uint32_t ms=toastMs,e=millis()-actionAt;toastY=-1;if(y<0||!action.length()||e>=ms)return;
 auto& c=*hardware.canvas;int off=0;toastEnd=actionAt+ms;
 if(!animSettle){if(e<220)off=lroundf((1-easeBack(animPhase(actionAt,220)))*(64-y));else if(e+160>ms)off=lroundf(easeIn(float(e+160-ms)/160)*(64-y));}
 if(e+160>ms)animKeep(actionAt+ms);
 c.fillRoundRect(0,y+off,128,20,4,0);c.drawRoundRect(0,y+off,128,20,4,1);say(3,y+off+14,clipped(action,20));
}
#else
void toast(int y,uint32_t ms){
 if(!action.length()||millis()-actionAt>=ms)return;
 auto& c=*hardware.canvas;c.fillRect(0,y,128,20,0);c.drawRect(0,y,128,20,1);say(3,y+14,clipped(action,20));
}
#endif
// Draw what was made on the canvas: the transition in progress laid over it first, then the notice.
void present(){
#if MM_ANIM
 animCompose();drawToast();
#endif
 hardware.flush();
}
// Rows i of n in a window of `rows` rows of h px at (x, top, w), the window kept around sel (lead rows above it);
// row(i, y, colour, focused) draws row i with its top at y; lit false: no row lit (the window still follows sel);
// bar: the lit bar's height (0: the row's). MM_ANIM: the window scrolls and the lit bar slides
// (rows drawn lit, the bar inverts them, text clipped to the window); otherwise the bar is drawn and the row dark on it.
#if MM_ANIM
template<class Row> void listRows(Glide& scroll,Glide& lift,int x,int top,int w,int h,unsigned rows,unsigned n,int sel,Row row,int lead=1,bool lit=true,int bar=0){
 int first=max(0,min(sel-lead,int(n)-int(rows))),bottom=top+int(rows)*h;lit=lit&&sel>=0&&sel<int(n);
 int so=lroundf(glide(scroll,first*h)),bo=lroundf(glide(lift,max(sel,0)*h));
 clipText(x,top,x+w,bottom);
 for(int i=max(0,so/h);i<int(n)&&top+i*h-so<bottom;i++)row(unsigned(i),top+i*h-so,uint16_t(1),lit&&i==sel);
 unclip();
 if(lit)invertRect(x,top+bo-so,w,bar?bar:h,top,bottom);
}
#else
struct Glide{};
template<class Row> void listRows(Glide&,Glide&,int x,int top,int w,int h,unsigned rows,unsigned n,int sel,Row row,int lead=1,bool lit=true,int bar=0){
 int first=max(0,min(sel-lead,int(n)-int(rows)));
 for(unsigned i=first;i<n&&i<unsigned(first)+rows;i++){int y=top+int(i-first)*h;bool focus=lit&&int(i)==sel;if(focus)hardware.canvas->fillRect(x,y,w,bar?bar:h,1);row(i,y,uint16_t(focus?0:1),focus);}
}
#endif
// A number whose changed characters roll: the old one out upward and the new one in from below (the other way when
// the number went down). ASCII, monospaced digits; baseline y, h the glyphs' height (each clipped to y-h..y+2).
#if MM_ANIM
struct Roll{String was,shown;uint32_t at=0;bool down=false;};
void rollSay(Roll& r,int x,int y,const String& v,const uint8_t* f,int h){
 if(v!=r.shown){r.was=r.shown;r.shown=v;r.down=v<r.was;r.at=r.was.length()==v.length()&&!animSettle?millis():0;if(r.at==0&&r.was.length()==v.length()&&!animSettle)r.at=1;}
 float p=animPhase(r.at,320);if(p>=1){say(x,y,v,f);return;}
 int off=lroundf(easeOut(p)*h),dir=r.down?-1:1;
 for(unsigned i=0;i<v.length();i++){String a=v.substring(i,i+1),b=r.was.substring(i,i+1);int w=width(a,f);
  if(a==b)say(x,y,a,f);else{clipText(x,y-h,x+w,y+3);say(x,y-dir*off,b,f);say(x,y+dir*(h-off),a,f);unclip();}
  x+=w;}
}
#else
struct Roll{};
void rollSay(Roll&,int x,int y,const String& v,const uint8_t* f,int){say(x,y,v,f);}
#endif
