#include "PacketLog.h"
#include "M9Storage.h"
#include "ChannelPolicy.h"
#include "App.h"
#include "Hardware.h"
#if defined(MM_M9_PANEL_LAB) && !defined(MM_UI_PREVIEW)
#include <esp_system.h>
#endif
#include "UiIcons.h"
#include "MeshRadio.h"
#if defined(MM_BOARD_M9)
#include <SHA256.h>
#include "UiM9Reactions.inc"
#include "HistoryStorage.h"
#include "NodeBook.h"
#include "M9Tones.h"
#include "M9Coverage.h"
#include "WardriveTrips.h"
#include "M9Discovery.h"
#include <memory>
#include <new>
#endif
#include "GroupMap.h"
#include "Remote.h"
#include "Maps.h"
#include "M9Share.h"
#if defined(MM_BOARD_T5) || defined(MM_BOARD_M9)
#include "RadioAtlas.h"
#endif
#include "Navigation.h"
#include "Radar.h"
#include "Internet.h"
#include "Solitaire.h"
#include "ChessNet.h"
#include "Duel.h"
#include "ChessRating.h"
#include "ChessTour.h"
#include "ChessSync.h"
#include "MeshServer.h"
#include "Pet.h"
#include "Dice.h"
#include "Power.h"
#include "Regions.h"
#include "NetFind.h"
#include "Notifications.h"
#include "QuickSend.h"
#include "People.h"
#include "Wardrive.h"
#include "Spectrum.h"
#include <Preferences.h>
#include <Mm1Packet.h>
#include <time.h>
#include <math.h>
#include <initializer_list>
#include "Emoji.h"
#include "Motion.h"
#if defined(MM_BOARD_T5) || defined(MM_BOARD_M9)
#if !defined(MM_UI_PREVIEW)
#include <LittleFS.h>
#endif
#endif
#if defined(MM_BOARD_T5)
#include "T5Screen.h"
#include "Paper.h" // paper::idle: no composing while the panel is busy
#endif
#include <algorithm>
// Interface motion (UiMotion.inc): the colour 320x240 screens (M9, T-Deck); the T5 e-paper shows final frames only.
#if !defined(MM_BOARD_T5)
#define MM_MOTION 1
#else
#define MM_MOTION 0
#endif
// Defined in U8g2_for_Adafruit_GFX.cpp; used to fall back to Latin-1 and placeholders for missing glyphs.
uint8_t u8g2_IsGlyph(u8g2_font_t* u8g2,uint16_t encoding);
int8_t u8g2_GetGlyphWidth(u8g2_font_t* u8g2,uint16_t encoding);
// The home tiles, in drawHome() order; the chosen order and the hidden ones: config.apps (App.h).
// The default: messages, places, tools, games, then the device itself.
const char* const uiApps[]={"chats","quick","nodes","nav","map","radar","spectrum","packets","wardrive","people","chess","checkers","sea","pet","dice","solitaire","connect","health","settings"
#if defined(MM_BOARD_T5) || defined(MM_BOARD_M9)
 ,"gazette"
#endif
#if defined(MM_BOARD_M9)
 ,"files","trace","profile"
#endif
 };
const uint8_t uiAppCount=sizeof uiApps/sizeof *uiApps;
namespace {
enum Page {Home,Threads,Chat,Map,Nodes,Sensors,Settings,Radio,Display,Network,Diagnostics,Help,Library,Node,Scope,Homing,Motion,Game,NetList,ChessList,ChessPick,ChessBoard,RolePick,ServerHome,ChannelAdd,ChannelInfo,ChessTour,ChessTourNew,PetView,DiceView,Remote,QuickView,PeopleView,WardriveView,Folder,CheckersList,SeaList,DuelPick,CheckersBoard,SeaBoard,SpectrumView,PacketsView
#if defined(MM_BOARD_T5) || defined(MM_BOARD_M9)
 ,Gazette
#endif
#if defined(MM_BOARD_M9)
 ,FilesView,TraceView,EnergyView,TonesView,AdvancedView,ProfileView,ContactQr
#endif
 };
const char* pageNames[]={"home","threads","chat","map","nodes","sensors","settings","radio","display","network","diagnostics","help","library","node","radar","homing","motion","solitaire","internet","chess","chess_pick","chess_board","role","server","channel_add","channel","chess_tour","chess_tour_new","pet","dice","remote","quick","people","wardrive","folder","checkers","sea","duel_pick","checkers_board","sea_board","spectrum","packets"
#if defined(MM_BOARD_T5) || defined(MM_BOARD_M9)
 ,"gazette"
#endif
#if defined(MM_BOARD_M9)
 ,"files","trace","energy","tones","advanced","profile","contact_qr"
#endif
 };
enum Key {Enter=13,Erase=8,KeyMsg=0x81,KeyHome=0x82,KeyAt=0x83,KeyAdv=0x84,KeyMap=0x85,KeyBack=0x86,KeyGps=0x87,KeyMic=0x88,KeySet=0x90,KeyHold=0xa3,KeyLeft=0xb4,KeyUp=0xb5,KeyDown=0xb6,KeyRight=0xb7};
Page page=Home,chatReturn=Threads,subReturn=Settings,pickReturn=Home; // subReturn: where BACK leaves a page opened from several places; pickReturn: a game's contact choice
// App folders (Apps.cpp): the folder on the Folder page, and the folder the open app came from (BACK returns there, -1: Home).
int folderOpen=-1,appFolder=-1;
Duel::Kind duelKind=Duel::Checkers; // the checkers or sea battle list and contact choice (UiDuel.inc)
bool playMenu=false;int playSel=0; // the node card's "Play": chess, checkers, sea battle
bool quickTargets=false,tallyNew=false;uint64_t quickReplyTo=0; // tallyNew: the quick counter shows its "new card"
bool scopeManual=false,csiBeaconRole=false; // radar: selection moved by the user; CSI page role
 // radar list: the user moved the selection off the strongest signal
uint32_t lastDraw=0,lastInput=0,toastAt=0;String toast,eventSeen;uint16_t toastColor=0;
int selected=0,chatOffset=0,action=0;
uint64_t recipient=meshmesh::Broadcast,focusNode=0,focusChannel=0;
#if defined(MM_BOARD_M9)
struct VisibleNodeAction {
 Page page=Home;
 uint64_t id=0;
 int index=-1,value=-1;
 bool matches(Page screen,uint64_t peer,int row,int act)const{return page==screen&&id==peer&&index==row&&value==act;}
} visibleNodeAction;
#endif
String composer,edit;bool editing=false,dirty=true,locked=false,wakeOnly=false,keyboardRussian=true,deleteArmed=false,layoutHelp=false;uint32_t lastSpace=0;
#if defined(MM_BOARD_T5)
const char* const LockKey="LOCK"; // the T5 strip key that locks the screen (MIC of the M9 keyboard)
#else
const char* const LockKey="MIC";
#endif
#if defined(MM_BOARD_T5)
// T5 e-paper (T5Screen.h): the composer's top row; the keyboard hidden by its key, until another text field opens.
int t5Composer=216,kbField=-1;bool kbHidden=false,alternative=false,uiPortrait=false,kbPortrait=true;
int caret=-1;
String touchHints[6];int touchCodes[6],touchCount=0;
#endif
Config draft;
struct ComposerDraft{uint64_t recipient=0;String text;uint32_t touched=0;} drafts[16];
struct ReadMark{uint64_t id;uint32_t at;} marks[65];unsigned markCount=0;
DynamicJsonDocument library(8192);
uint64_t conversations[65];unsigned conversationCount=1;
unsigned nodeTotal=0;
#if !defined(MM_BOARD_M9)
unsigned nodeOrder[MAX_CONTACTS];
#endif
#if defined(MM_BOARD_M9)
bool contactsOnly=false;
#endif

// Palette: neutral dark surfaces, colour reserved for focus and state.
constexpr uint16_t rgb(uint32_t v){return ((v>>8)&0xf800)|((v>>5)&0x07e0)|((v>>3)&0x1f);}
// B/W e-paper (T5: T5Screen maps every colour to black or white): a state shown only by its colour would be lost, so
// such places add a shape when monoUi is set (a cut through an icon, a hollow dot, an underline, a bold frame) and
// emoji are drawn as one-colour silhouettes. Chat delivery marks (statusMark), toggles, unread pills and the
// settings' changed-dot are shapes already. Colour screens are unchanged (the branches are compiled out).
#if defined(MM_BOARD_T5)
constexpr bool monoUi=true;
#else
constexpr bool monoUi=false;
#endif
const uint16_t bg=rgb(0x080c11),bar=rgb(0x000000),card=rgb(0x131a22),cardHi=rgb(0x1c2835),line=rgb(0x2a3542),ink=rgb(0xe4e9ee),dim=rgb(0x8d99a6),faint=rgb(0x56626e);
const uint16_t accent=rgb(0x1fc2ae),ok=rgb(0x4cc26b),warn=rgb(0xe9b13b),bad=rgb(0xe5564d),info=rgb(0x4f9df7),violet=rgb(0xa78bfa),outBubble=rgb(0x103a35),inBubble=rgb(0x1a232d);
const uint16_t avatarHues[]={rgb(0x2f7d6f),rgb(0x3f6fb5),rgb(0x8a5cc2),rgb(0xb5693f),rgb(0x4f8a3a),rgb(0xa8466a),rgb(0x3a8aa0),rgb(0x8f7a2e)};

// Text: the Cyrillic fonts lack Latin-1 and punctuation such as "·", "°", "№"; other languages' letters
// come from the fallback fonts of I18n.h, and Arabic is drawn in visual order.
struct Face{const uint8_t* main;const uint8_t* latin;};
const Face body{u8g2_font_6x13_t_cyrillic,u8g2_font_6x13_tf},bold{u8g2_font_6x13B_t_cyrillic,u8g2_font_6x13B_tf},small{u8g2_font_5x8_t_cyrillic,u8g2_font_5x8_tf};
const Face big{u8g2_font_10x20_t_cyrillic,u8g2_font_10x20_tf},digits{u8g2_font_logisoso42_tn,nullptr};
const uint8_t* activeFont=nullptr;
void useFont(const uint8_t* f){if(f!=activeFont){hardware.font.setFont(f);hardware.font.setFontMode(1);activeFont=f;}} // SetFont resets transparency
uint32_t nextCp(const String& s,unsigned& i){uint8_t c=s[i];unsigned n=c<0x80?1:(c&0xe0)==0xc0?2:(c&0xf0)==0xe0?3:4;uint32_t cp=n==1?c:n==2?c&0x1f:n==3?c&0x0f:c&0x07;for(unsigned k=1;k<n&&i+k<s.length();k++)cp=cp<<6|(uint8_t(s[i+k])&0x3f);i+=n;return cp;}
const char* substitute(uint32_t cp){switch(cp){case 0x2026:return "...";case 0x2013:case 0x2014:case 0x2212:return "-";case 0x2116:return "No";case 0x2018:case 0x2019:return "'";case 0x201c:case 0x201d:case 0x201e:return "\"";case 0x2192:return "->";case 0x2190:return "<-";case 0x2022:return "\xc2\xb7";}return nullptr;}
// Emoji (Emoji.h): the picture in its colours, 12 px (8 px in the small face) from 1 px under the baseline,
// 2 px apart (the pictures fill their squares).
int glyph(int x,int y,uint32_t cp,const Face& f,uint16_t color,bool paint){
 auto& u=hardware.font;const uint8_t* use=nullptr;
 if(char l=emoji::flagLetter(cp))cp=uint8_t(l);
 if(cp>=0x203c){
  if(emoji::modifier(cp))return 0;
  int e=emoji::find(cp);
  if(e>=0){int s=f.main==small.main?8:emoji::Size;uint8_t px[emoji::Size*emoji::Size];
   if(paint&&emoji::decode(e,px)){
    if(monoUi){emoji::mono(px);emoji::draw(px,x,y-s+1+s/12,s,[color](int a,int b,uint8_t){hardware.font.u8g2.gfx->drawPixel(a,b,color);});} // silhouette in the text colour
    else emoji::draw(px,x,y-s+1+s/12,s,[](int a,int b,uint8_t v){hardware.canvas->drawPixel(a,b,rgb(emoji::palette[v-1]));});}
   return s+2;}
 }
 if(cp<=0xffff){useFont(f.main);if(u8g2_IsGlyph(&u.u8g2,cp))use=f.main;else if(f.latin){useFont(f.latin);if(u8g2_IsGlyph(&u.u8g2,cp))use=f.latin;}}
 if(!use&&cp<=0xffff)for(const uint8_t* const* x=fallbackFonts(f.main);*x;x++)if(fontHasGlyph(*x,cp)){use=*x;break;} // other languages' letters
 if(!use){
  if(const char* sub=substitute(cp)){String s(sub);int w=0;for(unsigned i=0;i<s.length();)w+=glyph(x+w,y,nextCp(s,i),f,color,paint);return w;}
  useFont(f.main);int w=u8g2_GetGlyphWidth(&u.u8g2,'0'),a=u.getFontAscent();if(paint)hardware.canvas->drawRect(x+1,y-a,max(2,w-2),a,color);return w; // visible placeholder, e.g. emoji
 }
 useFont(use);if(!paint)return u8g2_GetGlyphWidth(&u.u8g2,cp);u.setForegroundColor(color);return u.drawGlyph(x,y,cp);
}
int measure(const String& text,const Face& f=body){String s=visualText(text);int w=0;for(unsigned i=0;i<s.length();)w+=glyph(0,0,nextCp(s,i),f,0,false);return w;}
int text(int x,int y,const String& logical,uint16_t color=ink,const Face& f=body){String s=visualText(logical);for(unsigned i=0;i<s.length();)x+=glyph(x,y,nextCp(s,i),f,color,true);return x;}
void textRight(int x,int y,const String& s,uint16_t color=ink,const Face& f=body){text(x-measure(s,f),y,s,color,f);}
void textCenter(int x,int y,const String& s,uint16_t color=ink,const Face& f=body){text(x-measure(s,f)/2,y,s,color,f);}
String fit(const String& s,int px,const Face& f=body){
 if(measure(s,f)<=px)return s;int dots=measure("...",f),w=0;unsigned i=0,end=0;
 while(i<s.length()){int g=glyph(0,0,nextCp(s,i),f,0,false);if(w+g+dots>px)break;w+=g;end=i;}return s.substring(0,end)+"...";
}
// Word wrap by pixel width; long words break anywhere.
unsigned wrap(const String& s,String* rows,unsigned maxRows,int px,const Face& f=body){
 unsigned count=0,i=0;String row;int rowW=0;auto push=[&]{if(count<maxRows)rows[count++]=row;row="";rowW=0;};
 while(i<s.length()&&count<maxRows){
  if(s[i]=='\n'){push();i++;continue;}
  unsigned start=i;int w=0;while(i<s.length()&&s[i]!='\n'){uint32_t cp=nextCp(s,i);w+=glyph(0,0,cp,f,0,false);if(cp==' ')break;}
  String word=s.substring(start,i);
  if(rowW+w<=px){row+=word;rowW+=w;continue;}
  if(rowW){push();if(count>=maxRows)break;}
  if(w<=px){row=word;rowW=w;continue;}
  for(unsigned j=0;j<word.length();){unsigned at=j;int g=glyph(0,0,nextCp(word,j),f,0,false);if(rowW+g>px){push();if(count>=maxRows)break;}row+=word.substring(at,j);rowW+=g;}
 }
 if(row.length()&&count<maxRows)rows[count++]=row;return count;
}
#define t(en,ru) String(tr(en,ru)) // a macro: tr() keys its translation at compile time (I18n.h)
#if defined(MM_BOARD_M9)
String contactsLabel(){return t("Contacts","Контакты");}
#endif
String flag(bool v){return v?t("On","Вкл"):t("Off","Выкл");}
String count(unsigned n,const char* one,const char* many,const char* ru1,const char* ru2,const char* ru5){return plural(n,one,many,ru1,ru2,ru5);}
void notice(const String& value,uint16_t color=accent){toast=value;toastAt=millis();toastColor=color;dirty=true;}

// Drawing primitives and icons (drawn, not font glyphs, so they scale and take state colours).
GFXcanvas16& g(){return *hardware.canvas;}
void panel(int x,int y,int w,int h,uint16_t fill,int r=6){g().fillRoundRect(x,y,w,h,r,fill);}
// monoUi: a 2 px gap in the bar colour cut through an icon (one diagonal; cross: both) - "off" without colour.
void monoCut(int cx,int cy,int r,bool cross){
 for(int k=0;k<2;k++){g().drawLine(cx-r+k,cy+r,cx+r+k,cy-r,bar);if(cross)g().drawLine(cx-r+k,cy-r,cx+r+k,cy+r,bar);}
}
void ring(int x,int y,int w,int h,int r=6,uint16_t color=accent){g().drawRoundRect(x,y,w,h,r,color);g().drawRoundRect(x+1,y+1,w-2,h-2,max(r-1,1),color);}
void tri(int x,int y,int dir,int s,uint16_t c){if(dir==0)g().fillTriangle(x-s,y+s/2,x+s,y+s/2,x,y-s/2-1,c);else if(dir==2)g().fillTriangle(x-s,y-s/2,x+s,y-s/2,x,y+s/2+1,c);else if(dir==1)g().fillTriangle(x-s/2,y-s,x-s/2,y+s,x+s/2+1,y,c);else g().fillTriangle(x+s/2,y-s,x+s/2,y+s,x-s/2-1,y,c);}
void arc(int cx,int cy,int r,int a0,int a1,uint16_t c){for(int a=a0;a<=a1;a+=3){float rad=a*M_PI/180;g().drawPixel(cx+roundf(r*sinf(rad)),cy-roundf(r*cosf(rad)),c);}}
void thickLine(int x0,int y0,int x1,int y1,uint16_t c){g().drawLine(x0,y0,x1,y1,c);g().drawLine(x0+1,y0,x1+1,y1,c);}
void icon(Icon id,int cx,int cy,int s,uint16_t c,uint16_t hole=bg){drawIcon(g(),id,cx,cy,s,c,hole,faint);if(id==IcHelp)textCenter(cx,cy+5,"?",c,bold);}
void bars(int x,int y,unsigned level,uint16_t color){for(unsigned k=0;k<4;k++){int h=3+k*2;g().fillRect(x+k*4,y-h,3,h,k<level?color:line);}}
unsigned snrLevel(float snr){return snr>=5?4:snr>=0?3:snr>=-5?2:snr>=-10?1:0;}
// Avatars: initial of the name, colour from the ID.
String initial(const String& name){if(!name.length())return "?";unsigned i=0;uint32_t cp=nextCp(name,i);if(cp>=0x430&&cp<=0x44f)cp-=0x20;else if(cp==0x451)cp=0x401;else if(cp<128)cp=toupper(cp);else if(cp>=0x800)return "?";char b[4]={};if(cp<0x80)b[0]=cp;else{b[0]=0xc0|cp>>6;b[1]=0x80|(cp&0x3f);}return b;}
void avatar(int cx,int cy,int r,uint64_t id,const String& name,int type=-1){
 uint16_t hue=avatarHues[(id^id>>17^id>>41)%8];
 if(!id){g().fillCircle(cx,cy,r,card);g().fillRect(cx-r/2,cy-1,r,3,accent);g().fillRect(cx-1,cy-r/2,3,r,accent);return;} // "add a channel"
 if(channels::isChannel(id)){const channels::Channel* c=meshRadio.channel(id);bool priv=c&&!channels::isPublic(c->secret)&&!channels::isHashtag(*c);
  g().fillCircle(cx,cy,r,priv?rgb(0x2e2450):rgb(0x14524b));icon(priv?IcLock:IcHash,cx,cy,r/2,priv?violet:accent);return;}
 if(type>1){uint16_t tc=type==2?violet:type==3?warn:info;g().fillCircle(cx,cy,r,card);g().drawCircle(cx,cy,r,tc);icon(type==2?IcTower:type==3?IcRoom:IcSensor,cx,cy,r/2+1,tc,card);return;}
 g().fillCircle(cx,cy,r,hue);textCenter(cx,cy+(r>12?5:4),initial(name),ink,r>12?bold:small);
}
#if MM_MOTION
#if defined(MM_BOARD_M9)
namespace energy {extern bool active;}
#endif
#include "UiMotion.inc"
uint8_t motionDraft=mo::Full; // the Animations row of the screen settings, saved with them (NVS meshmesh-ui "motion")
String motionName(uint8_t m){return m==mo::Off?t("Off","Выкл"):m==mo::Reduced?t("Reduced","Меньше движения"):t("On","Вкл");}
#endif
// Loading: eight spokes fading behind the brightest one, one step each 125 ms (uiTick redraws while one is shown).
// Not on the T5 e-paper, which redraws only on changes.
bool spinnerShown=false;
void spinner(int cx,int cy,int r,uint16_t color,uint16_t under){
#if !MM_MOTION
 return;
#endif
 spinnerShown=true;int head=(millis()/125)%8;
 for(int i=0;i<8;i++){int age=(head-i+8)%8;uint16_t c=motion::blend(under,color,age==0?32:max(5,28-age*4));
  float a=i*float(M_PI)/4,sx=sinf(a),cy2=-cosf(a);
  for(int k=0;k<2;k++){float o=k?.6f:-.6f;g().drawLine(cx+lroundf(sx*r*.45f+cy2*o),cy+lroundf(cy2*r*.45f-sx*o),cx+lroundf(sx*r+cy2*o),cy+lroundf(cy2*r-sx*o),c);}}
}
// Touch targets of the frame on screen (uiTouch): the items a tap selects (index as in "selected")
// and the footer hints, which act as their keys. draw() clears them.
struct Target{int16_t x,y,w,h,index;};Target targets[16];unsigned targetCount=0;
struct HintSpot{int16_t x0,x1;int key;};HintSpot hintSpots[6];unsigned hintCount=0;
// index >= 0 selects that item; a negative index is a key (-KeyRight).
void target(int x,int y,int w,int h,int index){if(targetCount<16)targets[targetCount++]={int16_t(x),int16_t(y),int16_t(w),int16_t(h),int16_t(index)};}
int hintKey(const char* k){
 static const struct{const char* name;int key;} keys[]={{"OK",Enter},{"BACK",KeyBack},{"DEL",Erase},{"MSG",KeyMsg},{"MAP",KeyMap},{"HOME",KeyHome},{"ADV",KeyAdv},{"MIC",KeyMic},{"LOCK",KeyMic},{"CTRL",KeySet},{"SPC",' '},{"<>",KeyRight},{"<",KeyLeft},{"^v",KeyDown},{"+/-",'+'},{"@",KeyAt}};
 for(auto& v:keys)if(!strcmp(k,v.name))return v.key;
 return k[0]>='A'&&k[0]<='Z'&&!k[1]?k[0]+32:0; // letter keys (chess, solitaire, map)
}
#if !defined(MM_TOUCH_UI)
#include "UiM9Keys.inc"
#endif
// Softkey footer: [KEY] action pairs; "<>" and "^v" draw arrow pairs.
#if defined(MM_BOARD_M9)
struct AppTile;
namespace homeedit {bool arranging=false;extern AppMenu plan;void draw(const AppTile* tiles);}
#endif
struct Hint{const char* key;String action;};
void footer(std::initializer_list<Hint> hints){
#if defined(MM_BOARD_T5)
 touchCount=0;
 for(auto& h:hints)if(touchCount<6&&hintKey(h.key)&&hintKey(h.key)!=KeyBack){
  touchHints[touchCount]=h.action;touchCodes[touchCount++]=hintKey(h.key);}
#endif
 const Face* labelFont=&body;
#if defined(MM_BOARD_M9)
 if(homeedit::arranging){
  int needed=0;
  for(const auto& h:hints){
   int width=m9Legend(h.key,0,0,false)?19:!strcmp(h.key,"<>")?17:measure(h.key,small)+8;
   needed+=width+4+measure(h.action,body)+10;
  }
  if(needed>320)labelFont=&small;
 }
#endif
 auto& d=g();d.fillRect(0,221,320,19,bar);d.drawFastHLine(0,220,320,line);int x=6;
 for(auto& h:hints){
  bool arrows=!strcmp(h.key,"<>")||!strcmp(h.key,"^v")||!strcmp(h.key,"<");int kw=arrows?17:measure(h.key,small)+8,aw=measure(h.action,*labelFont);
#if !defined(MM_TOUCH_UI)
  bool legend=m9Legend(h.key,0,0,false);
  if(legend)kw=19;
#endif
  if(x+kw+4+aw>316)break;
  if(int key=hintKey(h.key))if(hintCount<6)hintSpots[hintCount++]={int16_t(x-3),int16_t(x+kw+4+aw+5),key};
#if !defined(MM_TOUCH_UI)
  d.fillRoundRect(x,223,kw,15,4,line);
  if(legend)m9Legend(h.key,x+kw/2,230,true);
  else
#else
  d.fillRoundRect(x,224,kw,13,3,line);
#endif
  if(!strcmp(h.key,"<>")){tri(x+5,230,3,3,ink);tri(x+12,230,1,3,ink);}else if(!strcmp(h.key,"<"))tri(x+8,230,3,3,ink);else if(!strcmp(h.key,"^v")){tri(x+5,231,0,3,ink);tri(x+12,229,2,3,ink);}else text(x+4,234,h.key,ink,small);
  text(x+kw+4,labelFont==&small?234:235,h.action,dim,*labelFont);x+=kw+4+aw+10;
 }
}
// Only the visible conversation may use the paged SD window. Keep unread,
// notification and recent-chat scans on the live radio history.
unsigned chatRows(){
#if defined(MM_BOARD_M9)
 if(archive::view.chat()==recipient&&archive::view.active()&&archive::view.size())return archive::view.size();
#endif
 return meshRadio.historyCount;
}
const ChatMessage& chatRow(unsigned i){
#if defined(MM_BOARD_M9)
 if(archive::view.chat()==recipient&&archive::view.active()&&archive::view.size())return archive::view.at(i);
#endif
 return meshRadio.history[i];
}
// Conversations, read marks and drafts.
#if defined(MM_BOARD_M9)
namespace inbox {bool attached(const ChatMessage& m);}
#endif
bool belongs(const ChatMessage& m,uint64_t id){
#if defined(MM_BOARD_M9)
 if(strchr(m.text,'\n')&&inbox::attached(m))return false;
#endif
 return channels::isChannel(id)?m.destination==id:(m.outgoing?m.destination==id:m.source==id&&(m.destination==meshRadio.nodeId||m.protocol==1));}
#if defined(MM_BOARD_M9)
// Keep the timestamp, snippet and position tied to the same visible message.
// Only indices into the recent log are needed. Never fetch SD pages while drawing.
uint8_t threadLast[65];
void threads(){
 uint8_t order[64];
 auto& radio=meshRadio;
 // The status bar also calls threads() on animation frames.
 static uint32_t revision=0;
 static unsigned count=~0u,joined=0;
 static uint64_t ids[channels::Max];
 bool same=count==radio.historyCount&&revision==radio.historyRevision()&&joined==radio.channelCount;
 for(unsigned i=0;same&&i<joined;i++)same=ids[i]==radio.channelList[i].id;
 if(same&&!radio.dirty)return;
 revision=radio.historyRevision();count=radio.historyCount;joined=radio.channelCount;
 for(unsigned i=0;i<joined;i++)ids[i]=radio.channelList[i].id;
 for(unsigned i=0;i<radio.historyCount;i++)order[i]=i;
 // An unset clock must not bury fresh messages received before time sync.
 bool timed=true;
 for(unsigned i=0;i<radio.historyCount;i++)if(!radio.history[i].timestamp)timed=false;
 if(timed)std::sort(order,order+radio.historyCount,[&](uint8_t a,uint8_t b){
  auto x=radio.history[a].timestamp,y=radio.history[b].timestamp;
  return x!=y?x<y:a<b;
 });
 conversationCount=0;
 auto append=[](uint64_t id,uint8_t last){
  for(unsigned j=0;j<conversationCount;j++)if(conversations[j]==id)return;
  conversations[conversationCount]=id;threadLast[conversationCount++]=last;
 };
 unsigned remaining=radio.channelCount;
 for(unsigned i=radio.historyCount;i;i--){
  auto index=order[i-1];const auto& m=radio.history[index];
  bool group=channels::isChannel(m.destination);
  uint64_t id=group||m.outgoing?m.destination:m.source;
  if(!id||(group&&!radio.channel(id))||!belongs(m,id))continue;
  // Reserve room for every joined channel and the add action.
  if(!group&&conversationCount+remaining>=64)continue;
  unsigned before=conversationCount;append(id,index);
  if(group&&conversationCount!=before)--remaining;
 }
 for(unsigned i=0;i<radio.channelCount;i++)append(radio.channelList[i].id,255);
 append(0,255);
}
#else
// Chats: the joined channels (Public first), "add a channel" (ID 0), then direct conversations, newest first.
// A left channel's messages stay in the history but out of the list.
unsigned channelRows=1;
void threads(){conversationCount=0;for(unsigned i=0;i<meshRadio.channelCount;i++)conversations[conversationCount++]=meshRadio.channelList[i].id;conversations[conversationCount++]=0;channelRows=conversationCount;
 for(int i=int(meshRadio.historyCount)-1;i>=0;i--){auto& m=meshRadio.history[i];if(channels::isChannel(m.destination))continue;uint64_t id=m.outgoing?m.destination:m.source;bool found=false;for(unsigned j=channelRows;j<conversationCount;j++)if(conversations[j]==id)found=true;if(!found&&conversationCount<65)conversations[conversationCount++]=id;}}
#endif
Peer* peerOf(uint64_t id){for(unsigned i=0;i<meshRadio.peerCount;i++)if(meshRadio.peers[i].id==id)return &meshRadio.peers[i];return nullptr;}
String nameOf(uint64_t id){if(channels::isChannel(id)){const channels::Channel* c=meshRadio.channel(id);return c?String(c->name):t("Channel","Канал");}if(Peer* p=peerOf(id))return p->name;
#if defined(MM_BOARD_M9)
 if(auto* n=nodebook::find(id))return n->name;
#endif
 for(int i=meshRadio.historyCount-1;i>=0;i--)if(meshRadio.history[i].source==id)return meshRadio.history[i].name;return meshRadio.idText(id);}
String readKey(uint64_t id){if(id==meshmesh::Broadcast)return "all";char b[15]={};unsigned n=0;do{b[n++]="0123456789abcdefghijklmnopqrstuvwxyz"[id%36];id/=36;}while(id);String key="r";while(n)key+=b[--n];return key;}
// Read marks: one file in MeshMesh storage (NVS is small); a mark an older firmware left in NVS is read
// once and removed when that chat is read again. Without the storage they stay in NVS.
struct ReadFile{uint32_t version=1,count=0;ReadMark marks[65]={};uint32_t check=0;};
uint32_t fnv(const uint8_t* p,size_t n){uint32_t h=2166136261u;while(n--)h=(h^*p++)*16777619u;return h;}
bool marksLoaded=false;
void loadMarks(){
 marksLoaded=true;ReadFile* f=new ReadFile;
 if(readStored("/meshmesh/read.bin","/meshmesh/read.tmp",f,sizeof(*f))){
  if(f->version==1&&f->count<=65&&f->check==fnv((const uint8_t*)f,offsetof(ReadFile,check)))for(unsigned i=0;i<f->count&&markCount<65;i++)marks[markCount++]=f->marks[i];}
 delete f;
}
bool saveMarks(){ReadFile* f=new ReadFile;f->count=markCount;for(unsigned i=0;i<markCount;i++)f->marks[i]=marks[i];f->check=fnv((const uint8_t*)f,offsetof(ReadFile,check));bool saved=writeStored("/meshmesh/read.bin","/meshmesh/read.tmp",f,sizeof(*f));delete f;return saved;}
uint32_t readAt(uint64_t id){
 if(!marksLoaded)loadMarks();
 for(unsigned i=0;i<markCount;i++)if(marks[i].id==id)return marks[i].at;
 uint32_t v=0;Preferences p;if(p.begin("meshmesh-ui",true)){v=p.getUInt(readKey(id).c_str(),0);p.end();}
 if(markCount<65)marks[markCount++]={id,v};return v; // cached: status bar needs unread totals every frame
}
#if !defined(MM_TOUCH_UI)
namespace inbox {bool counts(uint64_t id,const ChatMessage* m);}
#endif
bool unreadMessage(const ChatMessage& m,uint64_t id,uint32_t at,bool aggregate){
 if(m.outgoing||m.seen||!(m.timestamp>at||(!m.timestamp&&m.uptime))||!belongs(m,id))return false;
#if !defined(MM_TOUCH_UI)
 if(aggregate&&!inbox::counts(id,&m))return false;
#endif
 return true;
}
unsigned unread(uint64_t id,bool aggregate=false){
 uint32_t at=readAt(id);unsigned n=0;
 for(unsigned i=0;i<meshRadio.historyCount;i++){
  const auto& m=meshRadio.history[i];
  if(unreadMessage(m,id,at,aggregate))++n;
 }
 return n;
}
unsigned unreadTotal(){
 threads();unsigned n=0;
 for(unsigned i=0;i<conversationCount;i++)if(auto id=conversations[i]){
#if defined(MM_TOUCH_UI)
  auto* c=meshRadio.channel(id);if(c&&c->policy.muted)continue;
#endif
  n+=unread(id,true);
 }
 return n;
}
#if defined(MM_BOARD_M9)
namespace shade {void forget(uint64_t chat);}
#endif
bool markReadFor(uint64_t id,bool persist=true){
#if defined(MM_BOARD_M9)
 shade::forget(id);
#endif
 uint32_t at=0;for(unsigned i=0;i<meshRadio.historyCount;i++){auto& m=meshRadio.history[i];if(belongs(m,id)&&!m.outgoing){at=max(at,m.timestamp);m.seen=true;}}
 if(at<=readAt(id))return false;
 for(unsigned i=0;i<markCount;i++)if(marks[i].id==id)marks[i].at=at;
 if(!persist)return true;
 Preferences p;String key=readKey(id);
 if(saveMarks()){if(p.begin("meshmesh-ui",false)){if(p.isKey(key.c_str()))p.remove(key.c_str());p.end();}}
 else if(p.begin("meshmesh-ui",false)){p.putUInt(key.c_str(),at);p.end();}return true;
}
void markRead(){markReadFor(recipient);}
void markAllRead(){threads();bool changed=false;for(unsigned i=0;i<conversationCount;i++)if(conversations[i]&&markReadFor(conversations[i],false))changed=true;
 if(changed&&!saveMarks()){Preferences p;if(p.begin("meshmesh-ui",false)){for(unsigned i=0;i<markCount;i++)p.putUInt(readKey(marks[i].id).c_str(),marks[i].at);p.end();}}
 notice(t("All messages read","Все сообщения прочитаны"),ok);dirty=true;}
bool channelReply(int offset){
 for(int i=int(chatRows())-1;i>=0;i--){
  const auto& m=chatRow(i);
  if(!belongs(m,recipient)||offset-->0)continue;
  if(m.outgoing||!m.name[0])return false;
  String tag="@["+String(m.name)+"] ";
  if(!composer.startsWith(tag)){
   if(composer.length()+tag.length()>meshRadio.messageLimit(recipient)){
    notice(t("UTF-8 byte limit: ","Лимит байт UTF-8: ")+String(meshRadio.messageLimit(recipient)),warn);
    return false;
   }
   composer=tag+composer;
  }
  chatOffset=0;return true;
 }
 return false;
}
void rememberComposer(){int chosen=-1;for(int i=0;i<16;i++)if(drafts[i].recipient==recipient){chosen=i;break;}if(chosen<0)for(int i=0;i<16;i++)if(!drafts[i].recipient){chosen=i;break;}if(chosen<0){chosen=0;for(int i=1;i<16;i++)if(drafts[i].touched<drafts[chosen].touched)chosen=i;}drafts[chosen].recipient=recipient;drafts[chosen].text=composer;drafts[chosen].touched=millis();}
String restoredComposer(){for(auto& d:drafts)if(d.recipient==recipient)return d.text;return "";}
// Nodes: most recently heard first; focus follows the node, not its row.
#if defined(MM_BOARD_M9)
#include "UiM9Directory.inc"
#else
void sortNodes(){
 nodeTotal=0;
 for(unsigned i=0;i<meshRadio.peerCount;i++){
  nodeOrder[nodeTotal++]=i;
 }
 uint32_t now=millis();
 auto before=[&](const Peer& a,const Peer& b){if(a.heard!=b.heard)return a.heard;return a.heard&&now-a.seen<now-b.seen;};
 for(unsigned i=1;i<nodeTotal;i++)for(unsigned j=i;j>0&&before(meshRadio.peers[nodeOrder[j]],meshRadio.peers[nodeOrder[j-1]]);j--)std::swap(nodeOrder[j],nodeOrder[j-1]);
 if(!nodeTotal){selected=0;return;}
 for(unsigned i=0;i<nodeTotal;i++)if(meshRadio.peers[nodeOrder[i]].id==focusNode){selected=i;return;}
 selected=constrain(selected,0,int(nodeTotal)-1);focusNode=meshRadio.peers[nodeOrder[selected]].id;
}
uint64_t nodeIdAt(unsigned i){return meshRadio.peers[nodeOrder[i]].id;}
#endif
Peer* focusedPeer(){return peerOf(focusNode);}
#if defined(MM_BOARD_M9)
bool restoreNode(uint64_t id);
String savedAge(const nodebook::Node& n);
const Peer* anyPeer(uint64_t id); // UiM9Saved.inc
namespace field::traceui {void open(uint64_t id);String title();}
namespace advanced {enum Layer:uint8_t;extern Layer layer;extern int row;void show(Layer);void leave();}
namespace field {extern bool snap;extern uint64_t picked;bool mapPosition(const Peer*);void centerOnPeer(const Peer&);}
#endif
String netError();String petTileDetail();String diceTileDetail();String tallyTileDetail();uint16_t tallyHue(unsigned i);bool tallyAdding();String diceEditTitle();unsigned diceEditLimit();String diceEditHint();String diceEditOk();bool diceEditRaw();void packetClose();void spectrumEnter();void gameOpen();void gameLeave();String gameTitle();String gameTileDetail();String chessTileDetail();String chessTitle();String tourTitle();String duelTileDetail(int kind);String duelTitle();
bool sharedPage(Page p){return p==Radio||p==Display||p==Sensors||p==Network||p==Diagnostics||p==Help||p==Library;}
// Leaving the radar pages keeps the radar running while the web page or the wardrive nets log holds it.
// A page opened from the menu, the settings, the map or a hotkey goes back there (NetList is Network's own).
// BACK returns to the menu tile or the settings row that was opened.
int homeSelected=0,settingsSelected=0,folderSelected=0;
// An app opened from a folder goes back to the folder (with its tile selected) where it would go Home.
// Ui.cpp is excluded from all MM_NRF52 and compact builds in platformio.ini.
bool mapPathShown=false;
int mapChatOffset=0;
#if !defined(MM_TOUCH_UI)
namespace inbox {void reset();extern bool returnSearch,browsing;extern int window;}
namespace chatScroll {void reset();}
#endif
Page homePage();
#if defined(MM_BOARD_M9)
// Keep actual return destinations separate from the motion compositor trail.
// Contextual detours can nest (nodes -> node -> map -> diagnostics).
namespace returns {
 struct Entry {Page from,to;int row,button,offset,window;bool browsing;uint64_t focus;};
 Entry stack[10];
 unsigned count=0;
 void push(Page to){
  if(count==10){memmove(stack,stack+1,9*sizeof(Entry));--count;}
  stack[count++]={page,to,selected,page==AdvancedView?int(advanced::layer):action,chatOffset,inbox::window,inbox::browsing,focusNode};
 }
}
#endif
#if defined(MM_BOARD_M9)
bool liveChatRows(){
 for(unsigned i=0;i<meshRadio.historyCount;i++)if(belongs(meshRadio.history[i],recipient))return true;
 return false;
}
#endif
#if defined(MM_BOARD_M9)
void closeAlerts();
namespace alertLink {extern bool pending;}
#endif
void change(Page next,bool back=false){
#if defined(MM_BOARD_M9)
 closeAlerts();alertLink::pending=false;
#endif
#if defined(MM_BOARD_M9)
 homeedit::arranging=false; // navigation suspends the draft until the next hold
#endif
#if defined(MM_BOARD_M9)
 // Preserve the SD window across route details, including a return via Back.
 if(next!=Map&&next!=Diagnostics&&!(back&&next==Chat))archive::view.close();
 if(next==Nodes&&!back){directory::searching=false;directory::query="";contactsOnly=page==Threads;directory::kind=contactsOnly?1:0;focusNode=0;}
 if(next==Nodes)directory::refresh=true;
 if(next!=page)visibleNodeAction={};
 if(next==Home||next==Folder||next==Settings||next==Threads)returns::count=0;
 if(!back&&next!=page){
  if(returns::count&&page==Diagnostics&&returns::stack[returns::count-1].from==next) --returns::count;
  else if((next==Nodes&&page==Threads)||(next==Map&&(page==Node||page==Nodes||page==Chat||page==WardriveView))||
     (next==Node&&page==Map)||(next==TraceView&&page==Node)||(next==Diagnostics&&page!=Home&&page!=Folder)||
     (next==Network&&page==FilesView)||((next==Network||next==NetList)&&page==AdvancedView))returns::push(next);
 }
 if(page==AdvancedView&&next!=AdvancedView)advanced::leave();
 bool resumeDraft=back&&page==Diagnostics&&(next==Radio||next==Display);
#else
 constexpr bool resumeDraft=false;
#endif
#if defined(MM_BOARD_T5) || defined(MM_BOARD_M9)
 // A detour through the library or network settings must preserve the route
 // and its chat offset. Choosing a different area explicitly ends the route.
 static bool resumeRoute=false;
 if(page==Map)resumeRoute=mapPathShown&&(next==Library||next==Network);
 mapPathShown=resumeRoute&&back&&next==Map;
 if(next!=Library&&next!=Network&&next!=NetList)resumeRoute=false;
#else
 mapPathShown=false;
#endif
#if MM_MOTION
 // The direction of the page motion: back to the menu or to a page it came through (a trail of the pages under this
 // one, so saving a setting that returns to its list slides back too) slides back; the radar's two views (left/right)
 // and the role choice fade. Used only when a key or a tap led here (UiMotion.inc).
 {static uint8_t trail[8];static uint8_t trailLen=0;
  bool radarSwap=(page==Scope&&next==Motion)||(page==Motion&&next==Scope);
  int found=-1;for(int i=trailLen-1;i>=0;i--)if(trail[i]==next){found=i;break;}
  int8_t dir=radarSwap||next==RolePick?2:back||next==Home||next==homePage()||found>=0?-1:1;
  if(next==Home||next==homePage())trailLen=0;
  else if(dir<0)trailLen=found>=0?found:trailLen?trailLen-1:0;
  else if(dir>0&&next!=page){if(trailLen==sizeof trail){memmove(trail,trail+1,sizeof trail-1);trailLen--;}trail[trailLen++]=uint8_t(page);}
  mo::intent=dir;}
#endif
 if(next==Home&&appFolder>=0&&page!=Home&&page!=Folder){uint8_t o[AppEntriesMax];if(appsShown(o,appFolder)){folderOpen=appFolder;next=Folder;back=true;}}if(next==Home)appFolder=-1;playMenu=false;if(page==Folder)folderSelected=selected;if(next==PeopleView)tallyNew=false;if(sharedPage(next)&&!sharedPage(page)&&page!=NetList)subReturn=page;if(page==Home)homeSelected=selected;if(page==Settings)settingsSelected=selected;if(page==Game&&next!=Game)gameLeave();if(next==Game&&page!=Game)gameOpen();if(next==SpectrumView&&page!=SpectrumView)spectrumEnter();if(page==SpectrumView&&next!=SpectrumView)spectrum::close();if(page==PacketsView&&next!=PacketsView)packetClose();if(page==Chat&&next!=Chat)rememberComposer();bool radarPage=next==Scope||next==Homing||next==Motion;if(radarPage&&page!=Scope&&page!=Homing&&page!=Motion)scopeManual=false;if(radarPage)radar.open();else if(!webRadarActive()&&!wardrive::holdsRadar())radar.close();if(radarPage||!webRadarActive())radar.setCsi(next!=Motion?Radar::CsiOff:csiBeaconRole?Radar::CsiBeacon:Radar::CsiSensor);if(next==Scope)radar.untrack();page=next;selected=back&&next==Home?homeSelected:back&&next==Folder?folderSelected:back&&next==Settings?settingsSelected:0;chatOffset=0;action=0;editing=false;deleteArmed=false;dirty=true;if(!resumeDraft&&(next==Radio||next==Display))draft=config;
#if MM_MOTION
 if(!resumeDraft)motionDraft=mo::mode;
#endif
#if !defined(MM_TOUCH_UI)
 if(next==Home||next==Folder||next==Settings||(!back&&(next==Threads||next==Chat)))inbox::returnSearch=false;
 inbox::reset();chatScroll::reset();
#if defined(MM_BOARD_M9)
 // An inactive conversation may have fallen out of the global 64-message log.
 if(next==Chat&&!archive::view.active()&&archive::ready()&&!liveChatRows())archive::view.open(recipient);
#endif
#endif
 if(next==Threads)threads();if(next==Chat){composer=restoredComposer();}if(next==Library)deserializeJson(library,maps.areas());if(next==Nodes)sortNodes();if(next==NetList)internet.rescan();}

// Time, distances and short labels.
bool localTime(time_t at,tm& out){if(at<1700000000)return false;at+=config.utcOffset*60;out=*gmtime(&at);return true;}
String clockText(){tm v;if(!localTime(time(nullptr),v))return "--:--";char b[6];snprintf(b,sizeof b,"%02d:%02d",v.tm_hour,v.tm_min);return b;}
String timeText(uint32_t at){tm v,today;if(!localTime(at,v))return "";char b[8];if(localTime(time(nullptr),today)&&(v.tm_yday!=today.tm_yday||v.tm_year!=today.tm_year))snprintf(b,sizeof b,"%02d.%02d",v.tm_mday,v.tm_mon+1);else snprintf(b,sizeof b,"%02d:%02d",v.tm_hour,v.tm_min);return b;}
String dateText(){tm v;if(!localTime(time(nullptr),v))return t("Clock not set","Время не установлено");
 const char* days[]={tr("Sunday","воскресенье"),tr("Monday","понедельник"),tr("Tuesday","вторник"),tr("Wednesday","среда"),tr("Thursday","четверг"),tr("Friday","пятница"),tr("Saturday","суббота")};
 // Month names as the date below uses them (Russian: genitive).
 const char* months[]={tr("January","января"),tr("February","февраля"),tr("March","марта"),tr("April","апреля"),tr("May","мая"),tr("June","июня"),tr("July","июля"),tr("August","августа"),tr("September","сентября"),tr("October","октября"),tr("November","ноября"),tr("December","декабря")};
 String s=t("{weekday}, {month} {day}","{weekday}, {day} {month}");s.replace("{weekday}",days[v.tm_wday]);s.replace("{month}",months[v.tm_mon]);s.replace("{day}",String(v.tm_mday));return s;
}
String ago(uint32_t ms){uint32_t s=ms/1000;if(s<60)return t("now","сейчас");if(s<3600)return String(s/60)+t(" min"," мин");if(s<86400)return String(s/3600)+t(" h"," ч");return String(s/86400)+t(" d"," д");}
// Wardrive signal: a path hash, SNR in quarter dB and its colour (Wardrive.h).
String hashText(const uint8_t* h,uint8_t size){String s;char b[3];for(uint8_t i=0;i<size&&i<3;i++){snprintf(b,3,"%02X",h[i]);s+=b;}return s;}
String snrText(int8_t q){return String(q/4.0f,1)+t(" dB"," дБ");}
uint16_t snrColor(int8_t q){return q==-128?bad:q>=20?ok:q>=-20?warn:rgb(0xf08a4b);} // quarter dB: 5 dB and over, -5 dB and over, weaker; -128 nobody
String pathText(const Peer& p){if(p.pathLength==255)return t("path unknown","путь неизвестен");if(!(p.pathLength&63))return t("direct","напрямую");return count(p.pathLength&63,"hop","hops","хоп","хопа","хопов");}
String typeText(uint8_t type){switch(type){case 1:return t("Chat node","Чат-узел");case 2:return t("Repeater","Ретранслятор");case 3:return t("Room server","Сервер комнаты");case 4:return t("Sensor","Датчик");}return t("Node","Узел");}
uint16_t typeColor(uint8_t type){return type==2?violet:type==3?warn:type==4?info:accent;}
bool distanceTo(const Peer& p,float& metres,float& bearing){
 if(!p.position||!hardware.gpsFix())return false;double la1=hardware.gps.location.lat()*M_PI/180,la2=p.latitude*M_PI/180,dl=(p.longitude-hardware.gps.location.lng())*M_PI/180;
 double a=sin((la2-la1)/2)*sin((la2-la1)/2)+cos(la1)*cos(la2)*sin(dl/2)*sin(dl/2);metres=12742000*atan2(sqrt(a),sqrt(1-a));
 bearing=fmod(atan2(sin(dl)*cos(la2),cos(la1)*sin(la2)-sin(la1)*cos(la2)*cos(dl))*180/M_PI+360,360);return true;
}
String distanceText(float m,float bearing){const char* dirs[]={tr("N","С"),tr("NE","СВ"),tr("E","В"),tr("SE","ЮВ"),tr("S","Ю"),tr("SW","ЮЗ"),tr("W","З"),tr("NW","СЗ")};int k=int((bearing+22.5f)/45)%8;return (m<1000?String(int(m/10)*10)+t(" m"," м"):String(m/1000,m<10000?1:0)+t(" km"," км"))+" "+dirs[k];}

#if defined(MM_BOARD_M9)
namespace tonesui {String title();}
namespace advanced {String title();}
namespace wdui {String title();String editTitle();unsigned editLimit();void editSave();void open();}
#endif
String shownFolderName(int id){
#if defined(MM_BOARD_M9)
 if(homeedit::arranging)return id>=0&&id<homeedit::plan.folders?appsFolderTitle(homeedit::plan.folder[id].name):String();
#endif
 return appsFolderName(id);
}
unsigned folderContents(uint8_t* out,int id){
#if defined(MM_BOARD_M9)
 if(homeedit::arranging){
  const auto& menu=homeedit::plan;if(id<0||id>=menu.folders)return 0;
  const auto& folder=menu.folder[id];unsigned n=0;
  for(unsigned j=0;j<folder.count;j++)if(!menu.hidden[folder.apps[j]])out[n++]=folder.apps[j];
  return n;
 }
#endif
 return appsShown(out,id);
}
// Status bar (HUD): title on the left; radio, GPS, links, clock and battery on the right.
String title(){
 if(locked)return config.name;
#if defined(MM_BOARD_M9)
 if(page==WardriveView)return wdui::title();
#endif
 switch(page){
#if defined(MM_BOARD_T5) || defined(MM_BOARD_M9)
 case Gazette:return "MeshGazette";
#if defined(MM_BOARD_M9)
 case TonesView:return tonesui::title();
 case AdvancedView:return advanced::title();
 case EnergyView:return t("Battery saver","Энергосбережение");
 case FilesView:return t("Files","Файлы");
 case TraceView:return field::traceui::title();
 case ProfileView:return t("My profile","Мой профиль");
 case ContactQr:return t("Share contact","Поделиться контактом");
 case Remote:{auto* p=focusedPeer();return p&&(p->type==2||p->type==3)?t("Node access","Управление узлом"):t("Saved route","Сохранённый путь");}
#endif
#endif
 case Home:return "MeshMesh";case Threads:return t("Chats","Чаты");case Chat:return nameOf(recipient);case Map:return t("Map","Карта");case Nodes:
#if defined(MM_BOARD_M9)
 if(contactsOnly)return contactsLabel();
 if(directory::kind)return directory::filterName();
#endif
 return t("Nodes","Узлы");
 case Node:
#if !defined(MM_BOARD_M9)
  if(Peer* p=focusedPeer())return p->name;
#endif
  return t("Node","Узел");
#if !defined(MM_BOARD_M9)
 case Remote:return t("Server and route","Сервер и маршрут");
#endif
 case Sensors:return t("Navigation","Навигация");case Settings:return t("Settings","Настройки");case Radio:return t("Radio","Радио");case Display:return t("Screen & device","Экран и устройство");case Network:return t("Connections","Подключения");case PacketsView:return t("Packets","Пакеты");case SpectrumView:return t("Spectrum","Спектр");case Diagnostics:return t("Module health","Состояние модулей");case Help:return t("Keys","Клавиши");case Library:return t("Saved maps","Сохранённые карты");case Scope:return t("Radar: signals","Радар: сигналы");case Homing:return t("Homing","Пеленг");case Game:return gameTitle();case Motion:return t("Radar: motion (CSI)","Радар: движение (CSI)");case NetList:return t("Internet over Wi-Fi","Интернет по Wi-Fi");case ChessList:return t("Chess","Шахматы")+" · ELO "+String(rating::book.myElo());case ChessPick:return t("New chess game","Новая партия");case ChessBoard:return chessTitle();case ChessTour:return tourTitle();case ChessTourNew:return t("New tournament","Новый турнир");case PetView:return t("Pet","Питомец");case DiceView:return t("Dice","Кости");case PeopleView:return t("Quick counter","Быстрый счётчик");case WardriveView:return t("Wardrive","Вардрайв");case QuickView:return t("Quick send","Быстрая отправка");case RolePick:return t("Device mode","Режим работы");case ChannelAdd:return t("Add a channel","Добавить канал");case ChannelInfo:return nameOf(focusChannel);case Folder:return shownFolderName(folderOpen);case CheckersList:case SeaList:case DuelPick:case CheckersBoard:case SeaBoard:return duelTitle();case ServerHome:return config.role==RoleRoom?t("Room server","Комната"):t("Repeater","Репитер");}return "";
}
void statusBar(){
 auto& d=g();d.fillRect(0,0,320,20,bar);d.drawFastHLine(0,20,320,line);int x=313;
 uint16_t mv=hardware.batteryMv;bool external=mv>4250;unsigned pct=batteryPercent(mv);uint16_t level=!mv?faint:external?accent:pct<=15?bad:pct<=30?warn:ok;
 uint16_t shell=dim;
#if defined(MM_BOARD_M9)
 if(energy::active)shell=level=rgb(0xffd60a);
#endif
 d.drawRoundRect(x-19,5,19,10,2,shell);d.fillRect(x,8,2,4,shell);
 if(external){d.fillTriangle(x-8,6,x-13,11,x-9,11,level);d.fillTriangle(x-10,9,x-6,9,x-11,14,level);}else if(mv)d.fillRect(x-17,7,max(1u,15*pct/100),6,level);
 x-=23;if(mv&&(config.batteryVolts||!external)){String p=config.batteryVolts?String(mv/1000.f,2)+"V":String(pct)+"%";textRight(x,14,p,dim,small);x-=measure(p,small)+6;}
 String clock=clockText();textRight(x,15,clock,ink,bold);x-=measure(clock,bold)+8;
 bool fresh=meshRadio.lastRxAt&&millis()-meshRadio.lastRxAt<600000;bars(x-15,15,meshRadio.ready&&fresh?max(1u,snrLevel(meshRadio.lastSnr)):0,ok);
 if(!meshRadio.ready){d.drawLine(x-15,5,x-4,15,bad);d.drawLine(x-4,5,x-15,15,bad);}
 x-=21;if(meshRadio.busy()){tri(x+2,10,0,3,accent);x-=9;}
 if(config.gps){icon(IcPin,x-5,10,6,hardware.gpsFix()?ok:hardware.clockConflict?bad:warn,bar);if(monoUi&&!hardware.gpsFix())monoCut(x-5,10,7,hardware.clockConflict);x-=15;} // mono: no fix = cut, a date conflict = crossed
 if(portalActive()){icon(IcWifi,x-6,10,7,accent,bar);x-=17;}
 else if(internet.state!=Internet::Off&&internet.state!=Internet::Paused){icon(IcWifi,x-6,10,7,internet.online()?ok:faint,bar);if(monoUi&&!internet.online())monoCut(x-6,10,7,false);x-=17;}
 if(bleActive()){icon(IcBle,x-3,10,6,info,bar);x-=12;}
#if defined(MM_BOARD_M9)
 if(!config.sound){mo::soundHud::smallBell(x-7);x-=17;}
#endif
 unsigned n=page==Threads||page==Chat?0:unreadTotal();
 if(n){String c=String(n);textRight(x,14,c,warn,small);x-=measure(c,small)+2;icon(IcMail,x-7,10,7,warn,bar);x-=19;}
 String name=title();if(page==Chat||page==Node){tri(10,10,3,4,dim);text(17,15,fit(name,x-22,bold),ink,bold);}else text(8,15,fit(name,x-14,bold),page==Home?accent:ink,bold);
}
void drawToast(){
#if MM_MOTION
 if(!toast.length()||millis()-toastAt>=3500){motionNoToast();return;}String s=fit(toast,280);int w=measure(s)+26,x=160-w/2;motionToast(x,w);
#else
 if(!toast.length()||millis()-toastAt>=3500)return;String s=fit(toast,280);int w=measure(s)+26,x=160-w/2;
#endif
 panel(x,193,w,23,cardHi,6);g().drawRoundRect(x,193,w,23,6,line);g().fillRoundRect(x+5,198,3,13,1,toastColor);text(x+15,209,s,ink);
 if(monoUi&&(toastColor==bad||toastColor==warn))ring(x,193,w,23,6,toastColor); // mono: an error or a warning has a bold frame
}
void scrollbar(int first,int visible,int total,int y,int h){if(total<=visible)return;int th=max(12,h*visible/total),ty=y+(h-th)*first/max(1,total-visible);g().fillRoundRect(315,y,3,h,1,card);g().fillRoundRect(315,ty,3,th,1,faint);}
void listRow(int y,int h,bool focus){panel(8,y,304,h,focus?cardHi:bg,7);if(focus)g().fillRoundRect(8,y+6,3,h-12,1,accent);
#if MM_MOTION
 mo::rowAt(8,y,304,h);if(focus)mo::focusAt(8,y,304,h,mo::RowFocus,7);
#endif
}
// A focused card (fill cardHi, accent ring): the focus glides between cards (UiMotion.inc).
void focusCard(int x,int y,int w,int h,int r){
#if MM_MOTION
 mo::focusAt(x,y,w,h,mo::CardFocus,r);
#endif
}

// Module health: the same eight modules as the diagnostics page.
unsigned moduleStates(bool* state){bool s[]={meshRadio.ready,hardware.keyboardOk,hardware.sdOk,hardware.fsOk,hardware.rtcValid,hardware.gps.passedChecksum()>0,hardware.compassSample,hardware.imuSample};unsigned faults=0;for(int i=0;i<8;i++){if(state)state[i]=s[i];faults+=!s[i];}return faults;}
// Home: identity strip and a 3-column grid of destinations; two rows are visible, the rest scroll.
// The tiles follow config.apps: its order and folders, without the hidden ones (Apps.cpp).
const int tileColumns=3;
struct AppTile{Icon ic;uint16_t hue;String name,detail;unsigned badge;};
// The tile of every app ID, in uiApps order.
// Defer dynamic strings and peer scans until a tile is actually needed.
void appTiles(AppTile* out,uint32_t mask=UINT32_MAX){
 static_assert(uiAppCount<=32,"tile mask");
#if defined(MM_BOARD_T5)
 constexpr Icon spectrumIcon=IcSpectrum,packetsIcon=IcPackets;
#else
 constexpr Icon spectrumIcon=IcRadar,packetsIcon=IcRadar;
#endif
 static AppTile (*const make[])()={
  []()->AppTile{unsigned unreadCount=unreadTotal();return {IcChat,accent,t("Chats","Чаты"),unreadCount?count(unreadCount,"new","new","новое","новых","новых"):count(meshRadio.historyCount,"message","messages","сообщение","сообщения","сообщений"),unreadCount};},
  []()->AppTile{return {IcSend,info,t("Quick send","Быстрая отправка"),quickSend::targetName(),0};},
  []()->AppTile{unsigned near=0,total=meshRadio.peerCount;for(unsigned i=0;i<total;i++)if(meshRadio.peers[i].heard&&millis()-meshRadio.peers[i].seen<1800000)near++;return {IcMesh,violet,t("Nodes","Узлы"),String(near)+t(" of "," из ")+String(total)+t(" nearby"," рядом"),0};},
  []()->AppTile{return {IcCompass,warn,t("Navigation","Навигация"),hardware.gpsFix()?"GPS: "+count(hardware.gps.satellites.value(),"sat","sats","спутник","спутника","спутников"):config.gps?t("GPS: searching","GPS: поиск"):t("GPS off","GPS выключен"),0};},
  []()->AppTile{return {IcPin,ok,t("Map","Карта"),maps.title.length()&&maps.available?maps.title:internet.online()?t("Online map","Онлайн-карта"):!maps.available?t("No SD card","Нет SD-карты"):t("No maps yet","Карт пока нет"),0};},
  []()->AppTile{return {IcRadar,accent,t("Radar","Радар"),"Wi-Fi, BLE, LoRa",0};},
  []()->AppTile{return {spectrumIcon,accent,t("Spectrum","Спектр"),"LoRa RSSI",0};},
  []()->AppTile{return {packetsIcon,accent,t("Packets","Пакеты"),"RX / TX",0};},
  []()->AppTile{return {IcTower,wardrive::running()?ok:dim,t("Wardrive","Вардрайв"),wardrive::running()?count(wardrive::points(),"point","points","точка","точки","точек"):t("Off","Выключен"),0};},
  []()->AppTile{return {IcTally,tallyHue(people::tally.current),t("Quick counter","Быстрый счётчик"),tallyTileDetail(),0};},
  []()->AppTile{return {IcChess,ink,t("Chess","Шахматы"),chessTileDetail(),chessNet.waiting()};},
  []()->AppTile{return {IcCheckers,rgb(0xf0d9b5),t("Checkers","Шашки"),duelTileDetail(Duel::Checkers),duels.waiting(Duel::Checkers)};},
  []()->AppTile{return {IcShip,info,t("Sea battle","Морской бой"),duelTileDetail(Duel::Sea),duels.waiting(Duel::Sea)};},
  []()->AppTile{return {IcPaw,creature.needsCare()?warn:creature.has()?rgb(0xf472b6):dim,t("Pet","Питомец"),petTileDetail(),0};},
  []()->AppTile{return {IcDice,dicer.last()?warn:dim,t("Dice","Кости"),diceTileDetail(),0};},
  []()->AppTile{return {IcCards,warn,t("Solitaire","Косынка"),gameTileDetail(),0};},
  []()->AppTile{String links=portalActive()?"Wi-Fi":internet.online()?t("Internet","Интернет"):"";if(bleActive())links+=links.length()?" + BLE":"Bluetooth";if(!links.length())links=t("All off","Всё выключено");return {IcWifi,info,t("Connect","Связь"),links,0};},
  []()->AppTile{unsigned faults=moduleStates(nullptr);return {IcPulse,faults?bad:ok,t("Module health","Модули"),faults?count(faults,"fault","faults","ошибка","ошибки","ошибок"):t("All OK","Всё в норме"),0};},
  []()->AppTile{return {IcGear,dim,t("Settings","Настройки"),t("Radio, screen","Радио, экран"),0};},
#if defined(MM_BOARD_T5) || defined(MM_BOARD_M9)
  []()->AppTile{return {IcMail,ink,"MeshGazette",t("Daily paper","Газета дня"),0};},
#endif
#if defined(MM_BOARD_M9)
  []()->AppTile{return {IcFolder,warn,t("Files","Файлы"),"SD · LAN",0};},
  []()->AppTile{return {IcMesh,violet,t("Trace Path","Трассировка"),t("Repeater route","Маршрут через репитеры"),0};},
  []()->AppTile{return {IcPerson,accent,t("My profile","Мой профиль"),config.name,0};},
#endif
 };
 static_assert(sizeof make/sizeof *make==uiAppCount,"a tile for every app ID");
 for(unsigned i=0;i<uiAppCount;i++)if(mask&(1u<<i))out[i]=make[i]();
}
// A folder's tile: the names of its shown apps and the sum of their badges (games waiting, new messages).
AppTile folderTile(uint8_t f,const AppTile* tiles){
 uint8_t in[AppEntriesMax];unsigned n=folderContents(in,f);AppTile t{IcFolder,warn,shownFolderName(f),String(),0};
#if defined(MM_BOARD_M9)
 if(t.name==tr("Games","Игры")){t.ic=IcGamepad;t.hue=violet;}
#endif
 for(unsigned i=0;i<n;i++){t.badge+=tiles[in[i]].badge;if(i<4)t.detail+=String(i?", ":"")+tiles[in[i]].name;}return t;
}
// Keep the badges, details and layout identical while arranging the same tiles.
void drawTileFace(const AppTile& tile,bool folder,int x,int y,bool focus){
 auto& d=g();
  if(folder)d.fillRoundRect(x+6,y-3,40,10,4,focus?accent:line);
  panel(x,y,96,68,focus?cardHi:card,8);if(focus){ring(x,y,96,68,8);focusCard(x,y,96,68,8);}
#if MM_MOTION
  mo::rowAt(8,y,96,68);
#endif
  d.fillRoundRect(x+9,y+8,26,26,6,bg);icon(tile.ic,x+22,y+21,8,tile.hue,bg);
  if(tile.badge){String b=tile.badge>99?"99+":String(tile.badge);int w=max(16,measure(b,small)+8);d.fillRoundRect(x+88-w,y+8,w,13,6,bad);textCenter(x+88-w/2,y+18,b,ink,small);}
  String rows[2];if(measure(tile.name,bold)>80&&wrap(tile.name,rows,2,80,bold)==2){text(x+9,y+45,rows[0],ink,bold);text(x+9,y+57,fit(rows[1],80,bold),ink,bold);text(x+9,y+65,fit(tile.detail,80,small),dim,small);} // a long name takes two rows
  else{text(x+9,y+49,fit(tile.name,80,bold),ink,bold);text(x+9,y+61,fit(tile.detail,80,small),dim,small);}
}
// Two rows of three from y 71 (home and a folder); a folder's tile has a tab, as a folder.
void drawTiles(const uint8_t* order,int shown,const AppTile* tiles){
 selected=max(0,min(selected,shown-1));int firstRow=max(0,selected/tileColumns-1);
 for(int i=firstRow*tileColumns;i<shown&&i<(firstRow+2)*tileColumns;i++){
  bool folder=order[i]&AppFolder;AppTile tile=folder?folderTile(order[i]&~AppFolder,tiles):tiles[order[i]];
  int x=8+(i%tileColumns)*104,y=71+(i/tileColumns-firstRow)*74;bool focus=selected==i;
  drawTileFace(tile,folder,x,y,focus);target(x,y,96,min(68,219-y),i);
 }
 scrollbar(firstRow,2,(shown+tileColumns-1)/tileColumns,71,142);
}
void drawHome(){
 panel(8,26,304,38,card,8);icon(IcRadio,26,44,9,meshRadio.ready?accent:bad,card);
 text(44,41,fit(String(config.name),150,bold),ink,bold);
 text(44,56,fit(meshRadio.ready?String(config.frequency,3)+t(" MHz · SF"," МГц · SF")+String(config.sf)+" · BW "+String(config.bandwidth,1)+" · CR 4/"+String(config.cr):t("Radio error ","Ошибка радио ")+String(meshRadio.radioError),200,small),meshRadio.ready?dim:bad,small);
 textRight(302,41,String(meshRadio.txCount),ink,small);tri(302-measure(String(meshRadio.txCount),small)-7,38,0,3,accent);
 textRight(302,56,String(meshRadio.rxCount),ink,small);tri(302-measure(String(meshRadio.rxCount),small)-7,53,2,3,ok);
 AppTile tiles[sizeof uiApps/sizeof *uiApps];appTiles(tiles);
#if defined(MM_BOARD_M9)
 if(homeedit::arranging){homeedit::draw(tiles);return;}
#endif
 uint8_t order[AppEntriesMax];drawTiles(order,appsShown(order),tiles);
 footer({{"OK",t("Open","Открыть")},{"MSG",t("Chats","Чаты")},
#if defined(MM_BOARD_M9)
 {"N",t("Notifications","Уведомления")},
#else
 {"MAP",t("Map","Карта")},
#endif
 {LockKey,t("Lock","Блок")}
 });
}
// A folder: its apps in the same grid; folders are arranged on the web page or in the app.
void drawFolder(){
 AppTile tiles[sizeof uiApps/sizeof *uiApps];appTiles(tiles);uint8_t order[AppEntriesMax];int shown=folderContents(order,folderOpen);unsigned badge=0;for(int i=0;i<shown;i++)badge+=tiles[order[i]].badge;
 panel(8,26,304,38,card,8);auto folder=folderTile(folderOpen,tiles);icon(folder.ic,26,44,9,folder.hue,card);
 text(44,41,fit(count(shown,"app","apps","приложение","приложения","приложений")+(badge?" · "+String(badge)+t(" waiting"," ждут"):String()),258,bold),ink,bold);
#if defined(MM_BOARD_M9)
 text(44,56,fit(t("Hold OK: arrange. Folders: web page or app","Удерж. OK: порядок. Папки: веб или приложение"),258,small),dim,small);
#else
 text(44,56,fit(t("Folders and order: web page or app","Папки и порядок: веб-страница или приложение"),258,small),dim,small);
#endif
#if defined(MM_BOARD_M9)
 if(homeedit::arranging){homeedit::draw(tiles);return;}
#endif
 if(!shown){textCenter(160,130,t("No apps in this folder","В папке нет приложений"),dim);footer({{"BACK",t("Menu","Меню")}});return;}
 drawTiles(order,shown,tiles);
 footer({{"OK",t("Open","Открыть")},{"<>",t("Select","Выбор")},{"BACK",t("Menu","Меню")}});
}
// Opens an app of the menu (an index into uiApps) from Home or from a folder.
#if defined(MM_BOARD_M9)
namespace filesui {void open();bool key(int);void tick();}
#endif
void openApp(uint8_t app,int folder){
 Page pages[]={Threads,QuickView,Nodes,Sensors,Map,Scope,SpectrumView,PacketsView,WardriveView,PeopleView,ChessList,CheckersList,SeaList,PetView,DiceView,Game,Network,Diagnostics,Settings
#if defined(MM_BOARD_T5) || defined(MM_BOARD_M9)
 ,Gazette
#endif
#if defined(MM_BOARD_M9)
 ,FilesView,TraceView,ProfileView
#endif
 }; // as uiApps
 static_assert(sizeof pages/sizeof *pages==sizeof uiApps/sizeof *uiApps,"a page for every app ID");
 if(app>=uiAppCount)return;
#if defined(MM_BOARD_M9)
 if(pages[app]==FilesView)filesui::open();
 if(pages[app]==WardriveView)wdui::open();
 if(pages[app]==TraceView)field::traceui::open(0);
#endif
 if(pages[app]==QuickView){quickReplyTo=0;quickTargets=false;}if(pages[app]==CheckersList||pages[app]==SeaList)duelKind=pages[app]==SeaList?Duel::Sea:Duel::Checkers;change(pages[app]);appFolder=folder;
}
bool isRoom(uint64_t id){Peer* p=id&&!channels::isChannel(id)?peerOf(id):nullptr;return p&&p->type==3;} // a MeshCore room server
String bubbleText(const ChatMessage& m);String chatLeftAction();
#if !defined(MM_TOUCH_UI)
#include "UiM9Chat.inc"
#endif
void drawThreads(){
#if defined(MM_BOARD_M9)
 if(inbox::searching){threads();inbox::drawSearch();return;}
#endif
 threads();if(selected>=int(conversationCount))selected=conversationCount-1;int first=max(0,selected-3);
 for(int i=first;i<int(conversationCount)&&i<first+4;i++){
  uint64_t id=conversations[i];int y=24+(i-first)*48;bool focus=selected==i;listRow(y,45,focus);target(8,y,304,45,i);
  Peer* p=id?peerOf(id):nullptr;avatar(32,y+22,15,id,nameOf(id),p?p->type:-1);
  if(!id){text(56,y+18,t("Add a channel","Добавить канал"),accent,bold);text(56,y+36,fit(t("Hashtag, name and key, new, heard on air","Хештег, ключ, новый, услышанный в эфире"),244),dim);continue;}
  const channels::Channel* c=meshRadio.channel(id);
#if defined(MM_BOARD_M9)
  const ChatMessage* last=threadLast[i]==255?nullptr:&meshRadio.history[threadLast[i]];
#else
  const ChatMessage* last=nullptr;for(int j=meshRadio.historyCount-1;j>=0;j--)if(belongs(meshRadio.history[j],id)){last=&meshRadio.history[j];break;}
#endif
  String when=last?timeText(last->timestamp):"";if(when.length())textRight(306,19+y,when,dim,small);
  text(56,y+18,fit(nameOf(id),240-measure(when,small),bold),ink,bold);
  String preview=last?(last->outgoing?t("You: ","Вы: "):c||isRoom(id)?String(last->name)+": ":String())+bubbleText(*last):!c?t("No messages yet","Сообщений ещё нет"):channels::isPublic(c->secret)?t("Open MeshCore channel","Открытый канал MeshCore"):channels::isHashtag(*c)?t("Open channel · no messages yet","Открытый канал · сообщений нет"):t("Private channel · no messages yet","Закрытый канал · сообщений нет");
  preview.replace("\n"," ");unsigned n=unread(id);int pillW=0;
  uint16_t pillColor=accent;
#if !defined(MM_TOUCH_UI)
  if(!inbox::counts(id,nullptr))pillColor=dim;
#endif
  if(n){String b=String(n);pillW=max(18,measure(b,small)+10);g().fillRoundRect(306-pillW,y+26,pillW,14,7,pillColor);textCenter(306-pillW/2,y+36,b,bg,small);}
  text(56,y+36,fit(preview,244-pillW),n?ink:dim);
 }
 scrollbar(first,4,conversationCount,24,190);
#if defined(MM_BOARD_M9)
 footer({{"OK",t("Open","Открыть")},{"/",t("Search","Искать")},{"C",contactsLabel()},{"ADV",t("Read all","Прочитать всё")}});
#else
 if(channels::isChannel(conversations[selected]))footer({{"OK",t("Open","Открыть")},{"<>",t("Channel","Канал")},{"ADV",t("Read all","Прочитать всё")},{"HOME",t("Menu","Меню")}});
 else footer({{"OK",t("Open","Открыть")},{"^v",t("Select","Выбор")},{"ADV",t("Read all","Прочитать всё")},{"HOME",t("Menu","Меню")}});
#endif
}
void statusMark(int x,int y,const ChatMessage& m){
 auto& d=g();switch(m.status){
 case ChatMessage::Queued:d.drawCircle(x+3,y-3,3,dim);d.drawFastVLine(x+3,y-5,3,dim);d.drawFastHLine(x+3,y-3,2,dim);break;
 case ChatMessage::Sent:d.drawLine(x,y-3,x+2,y-1,dim);d.drawLine(x+2,y-1,x+6,y-6,dim);break;
 case ChatMessage::Delivered:for(int k:{0,4}){d.drawLine(x+k,y-3,x+k+2,y-1,accent);d.drawLine(x+k+2,y-1,x+k+6,y-6,accent);}break;
 case ChatMessage::Failed:d.fillCircle(x+3,y-3,4,bad);d.drawFastVLine(x+3,y-5,3,ink);d.drawPixel(x+3,y-1,ink);break;
 default:break;
 }
}
#include "UiMapPath.inc"
#if !defined(MM_TOUCH_UI)
#include "UiM9Scroll.inc"
#endif
void drawChat(){
 auto& d=g();Peer* p=peerOf(recipient);
 const channels::Channel* ch=meshRadio.channel(recipient);
#if defined(MM_BOARD_M9)
 String roomLogin=t("log in: node card > Node access","войдите: карточка узла > Управление");
#else
 String roomLogin=t("log in: node card > Server","войдите: карточка узла > Сервер");
#endif
 String sub=channels::isChannel(recipient)?(ch&&!channels::isPublic(ch->secret)&&!channels::isHashtag(*ch)?t("Private channel · senders unverified · no ACK","Закрытый канал · без подтверждений"):t("Open channel · senders unverified · no ACK","Открытый канал · без подтверждений")):p&&p->type==3?typeText(p->type)+" · "+(remote::find(p->id)&&remote::find(p->id)->login==remote::Done?t("logged in","вход выполнен"):roomLogin):p?typeText(p->type)+" · "+pathText(*p)+(p->heard?" · "+ago(millis()-p->seen):String()):t("Not in contacts","Нет в контактах");
#if !defined(MM_TOUCH_UI)
 String rows[12];unsigned inputRows=chatScroll::composerRows(rows);
#else
 String rows[6];unsigned inputRows=max(1u,wrap(composer,rows,6,276));
#endif
 unsigned shown=min(inputRows,3u);int boxH=shown*13+11,boxY=216-boxH;
#if defined(MM_BOARD_T5)
 t5Composer=boxY;
#endif

#if !defined(MM_TOUCH_UI)
 chatScroll::draw(boxY);int total=chatScroll::count;
 auto health=archive::stats();
 if(health.spoolFull||health.setAside||health.dropped||health.importFailed||archive::view.failed())
  sub="SD · "+(archive::view.failed()?t("Read error","Ошибка чтения"):t("Save failed","Ошибка сохранения"))+(health.dropped?" · "+String(health.dropped):String(""));
 else if(archive::view.loading())sub="SD · "+t("Loading","Загрузка");
 else if(archive::view.active()&&archive::view.size()&&total){
  unsigned i=chatScroll::items[chatOffset].index;
  sub="SD · "+String(archive::view.indexAt(i)+1)+" / "+String(archive::view.total());
 }
#else
 int indices[64],total=0;for(unsigned i=0;i<meshRadio.historyCount;i++)if(belongs(meshRadio.history[i],recipient))indices[total++]=i;
 chatOffset=min(chatOffset,max(0,total-1));
 int end=max(0,total-chatOffset),bottom=boxY-5;const int top=41;
 for(int j=end-1;j>=0&&bottom>top+20;j--){
  auto& m=meshRadio.history[indices[j]];String lines[7];unsigned n=wrap(bubbleText(m),lines,7,214);bool named=!m.outgoing&&(channels::isChannel(recipient)||isRoom(recipient)); // a room post names its author
  String when=timeText(m.timestamp),state=m.status==ChatMessage::Failed?t("not confirmed","не подтверждено"):meshRadio.routeText(m);if(m.protocol==1)state="MM/1 "+state;
  int metaW=measure(when,small)+(state.length()?measure(state,small)+4:0)+(m.outgoing?12:0),w=metaW;
  for(unsigned k=0;k<n;k++)w=max(w,measure(lines[k]));if(named)w=max(w,measure(m.name,small));w=constrain(w+16,44,296);
  int h=7+(named?11:0)+n*13+10;if(bottom-h<top){if(j!=end-1)break;n=max(1,(bottom-top-7-(named?11:0)-10)/13);h=7+(named?11:0)+n*13+10;}
  int x=m.outgoing?312-w:8,y=bottom-h,ty=y+14;panel(x,y,w,h,m.outgoing?outBubble:inBubble,8);
  target(x,y,w,h,total-1-j);
  if(j==end-1&&mapPathBuild(m,recipient)){
   int pinX=m.outgoing?x-10:x+w+10;
   if(pinX>=6&&pinX<314){icon(IcPin,pinX,y+h/2,5,accent);target(pinX-8,y,16,h,total-1-j);}
  }
  if(named){text(x+8,y+10,fit(m.name,w-16,small),avatarHues[(m.source^m.source>>17^m.source>>41)%8]|0x4208,small);ty+=11;}
  for(unsigned k=0;k<n;k++)text(x+8,ty+k*13,lines[k]);
  int mx=x+w-7-(m.outgoing?11:0),my=y+h-4;textRight(mx,my,when,dim,small);if(state.length())textRight(mx-measure(when,small)-4,my,state,m.status==ChatMessage::Failed?bad:faint,small);if(m.outgoing)statusMark(x+w-15,my,m);
  bottom=y-5;
 }
#endif
 text(8,33,fit(sub,270,small),dim,small);String lang=keyboardRussian?"RU":"EN";d.fillRoundRect(292,24,22,13,3,keyboardRussian?rgb(0x14524b):line);textCenter(303,34,lang,ink,small);
 if(!total){icon(ch&&!channels::isPublic(ch->secret)&&!channels::isHashtag(*ch)?IcLock:channels::isChannel(recipient)?IcHash:IcChat,160,86,14,faint);textCenter(160,124,t("No messages yet","Сообщений пока нет"),dim);textCenter(160,142,t("Type and press OK to send","Наберите текст и нажмите OK"),faint,small);}
#if !defined(MM_TOUCH_UI)
 if(!chatOffset&&!inbox::browsing&&chatScroll::position(millis())<=0)inbox::pending=0;
 if(inbox::pending){String c="+"+String(inbox::pending);
#else
 if(chatOffset){String c=String(chatOffset);
#endif
 int w=measure(c,small)+18;d.fillRoundRect(304-w,boxY-19,w,14,7,accent);tri(304-w+7,boxY-12,2,3,bg);text(304-w+12,boxY-8,c,bg,small);}
 panel(8,boxY,304,boxH,card,7);d.drawRoundRect(8,boxY,304,boxH,7,composer.length()?accent:line);
#if !defined(MM_TOUCH_UI)
 if(composer.length()){
  unsigned pos=composer.length()-min(inbox::tail,unsigned(composer.length())),row=0;
  while(row+1<inputRows&&pos>rows[row].length()){pos-=rows[row].length();row++;}
  unsigned first=min(row,inputRows-shown);
  for(unsigned i=0;i<shown;i++)text(14,boxY+14+i*13,rows[first+i],ink);
  d.fillRect(15+measure(rows[row].substring(0,pos)),boxY+4+(row-first)*13,2,12,accent);
 }
#else
 if(composer.length()){unsigned firstRow=inputRows>3?inputRows-3:0;int cx=14;for(unsigned i=firstRow;i<inputRows;i++)cx=text(14,boxY+14+(i-firstRow)*13,rows[i],ink);d.fillRect(cx+1,boxY+4+(shown-1)*13,2,12,accent);}
#endif
 else{d.fillRect(14,boxY+5,2,12,accent);text(20,boxY+15,t("Message...","Сообщение..."),faint);
#if defined(MM_BOARD_T5)
 }  // no hint: the on-screen keyboard has its own language key
#else
 textRight(306,boxY+15,t("2x space: RU/EN","2×пробел: RU/EN"),faint,small);}
#endif
 unsigned used=composer.length(),limit=meshRadio.messageLimit(recipient);String counter=String(used)+"/"+String(limit);
#if !defined(MM_TOUCH_UI)
 if(used)
#endif
 textRight(306,boxY+boxH-6,counter,used*10>=limit*9?(used>=limit?bad:warn):faint,small);
#if !defined(MM_TOUCH_UI)
 if(inbox::browsing&&!channels::isChannel(recipient))footer({{"OK",t("Details","Карточка")},{"MAP",t("Route","Маршрут")},{"BACK",t("Back","Назад")}});
 else if(inbox::browsing)footer({{"OK",t("Details","Карточка")},{"MAP",t("Route","Маршрут")},{">",t("Reply","Ответить")},{"BACK",t("Back","Назад")}});
 else footer({{"OK",composer.length()?t("Send","Отпр."):t("Details","Карточка")},{"^v",t("Select","Выбор")},{"BACK",t("Back","Назад")}});
 inbox::draw();
#else
 String left=chatLeftAction();
 // T5: language is the RU/EN key of the on-screen keyboard; no phonetic layout, so no layout help either.
#if defined(MM_BOARD_T5)
 if(channels::isChannel(recipient))footer({{"OK",t("Send","Отпр.")},{"<",left},{"ADV",t("Reply","Ответить")},{"BACK",t("Back","Назад")}});
 else if(left.length())footer({{"OK",t("Send","Отпр.")},{"<",left},{"BACK",t("Back","Назад")}});
 else footer({{"OK",t("Send","Отпр.")},{"BACK",t("Back","Назад")}});
#else
 if(channels::isChannel(recipient))footer({{"OK",t("Send","Отпр.")},{"<",left},{"ADV",t("Reply","Ответить")},{"BACK",t("Back","Назад")}});
 else if(left.length())footer({{"OK",t("Send","Отпр.")},{"<",left},{t("hold OK","удерж. OK").c_str(),t("Layout","Раскладка")},{"BACK",t("Back","Назад")}});
 else footer({{"OK",t("Send","Отпр.")},{tr("2x space","2×пробел"),"RU/EN"},{t("hold OK","удерж. OK").c_str(),t("Layout","Раскладка")},{"BACK",t("Back","Назад")}});
#endif
#endif
}
#if !defined(MM_BOARD_M9)
// Map: north-up tiles with HUD chips, own position, node markers and a scale bar.
void drawMap(){
 auto& d=g();maps.draw(0,21,320,199);
#if defined(MM_BOARD_T5)
 if(maps.visibleTiles)t5screen::view.natX=0,t5screen::view.natY=21,t5screen::view.natW=320,t5screen::view.natH=199; // tiles keep their colours on the paper
#endif

 bool online=internet.online();
 if(!maps.haveCenter||(!mapPathShown&&!maps.available&&!online)){
  panel(30,70,260,86,card,10);icon(IcPin,160,96,12,faint,card);
  textCenter(160,128,online?t("Finding location by IP...","Определяю положение по IP..."):!maps.available?t("Needs Wi-Fi internet or an SD card","Нужен интернет по Wi-Fi или SD-карта"):t("Connect Wi-Fi or load a map","Подключите Wi-Fi или загрузите карту"),ink);
  textCenter(160,144,online?t("GPS will take over after a fix","После GPS-фиксации карта перейдёт к ней"):t("Connections > Internet over Wi-Fi","Связь > Интернет по Wi-Fi"),dim,small);
 }else{
  double scale=256.0*(1UL<<maps.zoom);
  auto yy=[&](double l){double r=l*M_PI/180;return (1-log(tan(r)+1/cos(r))/M_PI)/2*scale;};
  auto point=[&](double lat,double lon,int& x,int& y){if(!isfinite(lat)||!isfinite(lon)||fabs(lat)>85.05112878)return false;x=160+int((lon-maps.longitude)/360*scale);y=120+int(yy(lat)-yy(maps.latitude));return x>=6&&x<314&&y>=26&&y<216;};
  if(mapPathShown)drawMapPathLines();
  if(!mapPathShown&&groupmap::data)for(unsigned i=0;i<groupmap::data->size;i++){
   auto& o=groupmap::data->items[i];int x,y;
   if(o.count&&point(o.p[0].lat/1e5,o.p[0].lon/1e5,x,y)){
    icon(IcPin,x,y,8,accent,card);if(o.label[0])text(x+9,y+4,fit(o.label,72,small),ink,small);
   }
  }
  if(!mapPathShown){const wardrive::Recent* pts;unsigned n=wardrive::recent(pts);for(unsigned i=0;i<n;i++){int x,y;if(!point(pts[i].lat/1e6,pts[i].lon/1e6,x,y))continue; // the wardrive log: pings larger
    if(pts[i].kind==wardrive::Ping){d.fillCircle(x,y,5,bar);d.fillCircle(x,y,3,snrColor(pts[i].snr));}else d.fillCircle(x,y,2,snrColor(pts[i].snr));}}
  for(unsigned i=0;i<meshRadio.peerCount;i++){auto& p=meshRadio.peers[i];int x,y;if(!p.position||!point(p.latitude,p.longitude,x,y))continue;
   d.fillCircle(x,y,6,bar);d.fillCircle(x,y,4,typeColor(p.type));String name=fit(p.name,80,small);int w=measure(name,small)+6,lx=constrain(x+8,2,316-w);d.fillRoundRect(lx,y-6,w,11,3,bar);text(lx+3,y+2,name,ink,small);}
  if(mapPathShown)drawMapPathStops();
  else if(hardware.gpsFix()){int x,y;if(point(hardware.gps.location.lat(),hardware.gps.location.lng(),x,y)){
   if(navigation.headingValid){float a=navigation.heading*M_PI/180;d.fillTriangle(x+roundf(18*sinf(a)),y-roundf(18*cosf(a)),x+roundf(8*sinf(a-0.6f)),y-roundf(8*cosf(a-0.6f)),x+roundf(8*sinf(a+0.6f)),y-roundf(8*cosf(a+0.6f)),info);}
   d.fillCircle(x,y,7,ink);d.fillCircle(x,y,5,info);}}
  if(!mapPathShown&&!maps.follow){d.fillRect(151,119,19,3,bar);d.fillRect(159,111,3,19,bar);d.drawFastHLine(152,120,17,ink);d.drawFastVLine(160,112,17,ink);d.drawCircle(160,120,5,bar);}
  if(!mapPathShown&&!maps.visibleTiles){panel(30,96,260,44,card,8);textCenter(160,114,maps.fetching?t("Downloading map...","Загрузка карты из интернета..."):maps.waiting?t("Reading map from SD...","Чтение карты с SD..."):online?t("Tiles unavailable","Тайлы недоступны"):t("This zoom is not downloaded","Этот масштаб не загружен"),ink);
   if(!maps.waiting)textCenter(160,130,online?fit(netError(),240,small):t("+/- zoom · Wi-Fi internet loads maps","+/- масштаб · интернет по Wi-Fi"),dim,small);}
  double metresPerPx=cos(maps.latitude*M_PI/180)*40075016.686/scale;int nice[]={5,10,20,50,100,200,500,1000,2000,5000,10000,20000,50000,100000,200000,500000,1000000,2000000},dist=nice[0];for(int v:nice)if(v/metresPerPx<=90)dist=v;int px=max(8,int(dist/metresPerPx));
  String scaleText=dist>=1000?String(dist/1000)+t(" km"," км"):String(dist)+t(" m"," м");int sw=max(px,measure(scaleText,small))+12;
  d.fillRoundRect(312-sw,196,sw,19,4,bar);d.fillRect(306-px,209,px,2,ink);d.drawFastVLine(306-px,206,5,ink);d.drawFastVLine(305,206,5,ink);textRight(306,204,scaleText,ink,small);
  d.fillRoundRect(4,203,82,12,3,bar);text(8,212,"© OpenStreetMap",dim,small);
 }
 String area=fit(maps.available&&maps.inArea()?maps.title:online?"OpenStreetMap":t("Offline map","Офлайн-карта"),120,small)+"  z"+String(maps.zoom)+(maps.fetching?t(" · loading"," · загрузка"):"");int aw=measure(area,small)+22;
 d.fillRoundRect(6,26,aw,16,4,bar);icon(IcPin,14,34,5,ok,bar);text(22,37,area,ink,small);
 bool fix=hardware.gpsFix();String gps=!config.gps?t("GPS off","GPS выкл"):fix?"GPS "+String(hardware.gps.satellites.value()):hardware.clockConflict?t("GPS: old date","GPS: старая дата"):t("GPS: searching","GPS: поиск");
 if(mapPathShown)gps=t("Route","Маршрут")+(mapPath.hops?" "+String(mapPath.hopsLocated)+"/"+String(mapPath.hops):String());
 int gw=measure(gps,small)+10;d.fillRoundRect(6,45,gw,15,4,bar);text(11,56,gps,!config.gps?dim:fix?ok:warn,small);
 if(navigation.headingValid){int cx=298,cy=42;d.fillCircle(cx,cy,15,bar);d.drawCircle(cx,cy,15,line);float a=navigation.heading*M_PI/180;
  d.fillTriangle(cx+roundf(11*sinf(a)),cy-roundf(11*cosf(a)),cx+roundf(4*cosf(a)),cy+roundf(4*sinf(a)),cx-roundf(4*cosf(a)),cy-roundf(4*sinf(a)),bad);
  d.fillTriangle(cx-roundf(11*sinf(a)),cy+roundf(11*cosf(a)),cx+roundf(4*cosf(a)),cy+roundf(4*sinf(a)),cx-roundf(4*cosf(a)),cy-roundf(4*sinf(a)),dim);
  String deg=String(int(navigation.heading+.5f)%360)+"°";d.fillRoundRect(cx-15,60,30,12,3,bar);textCenter(cx,69,deg,ink,small);}
 footer({{"<>",t("Pan","Сдвиг")},{"+/-",t("Zoom","Масштаб")},{"OK",maps.follow?t("Following","Следую"):t("To GPS","К GPS")},{"L",t("Maps","Карты")}});
}
#endif
void drawLibrary(){
 unsigned total=library.size();if(!total){icon(IcPin,160,90,14,faint);textCenter(160,128,t("No saved maps","Сохранённых карт нет"),ink);textCenter(160,146,t("Upload a map via Wi-Fi or USB","Загрузите карту по Wi-Fi или USB"),dim,small);}
 int first=max(0,selected-3);for(unsigned i=first;i<total&&i<unsigned(first+4);i++){int y=24+(i-first)*48;bool focus=selected==int(i);listRow(y,45,focus);target(8,y,304,45,i);
  g().fillRoundRect(18,y+8,30,30,7,card);icon(IcPin,33,y+22,9,ok,card);String name=library[i]["name"].as<String>();
  text(58,y+19,fit(name,200,bold),ink,bold);text(58,y+36,count(library[i]["tiles"].as<unsigned>(),"tile on SD","tiles on SD","тайл на SD","тайла на SD","тайлов на SD"),dim,small);
  if(name==maps.title){g().drawLine(284,y+22,288,y+26,accent);g().drawLine(288,y+26,296,y+17,accent);g().drawLine(284,y+23,288,y+27,accent);g().drawLine(288,y+27,296,y+18,accent);}}
 scrollbar(first,4,total,24,190);footer({{"OK",t("Open","Открыть")},{"^v",t("Select","Выбор")},{"BACK",t("Map","Карта")}});
}
void drawNodes(){
 sortNodes();
 int top=24,visible=4;
#if defined(MM_BOARD_M9)
 if(directory::searching){
  top=62;visible=3;
  panel(8,25,304,29,card,7);
  text(16,44,fit(directory::query.length()?directory::query:t("Search","Искать"),224),ink);
  textRight(304,44,String(nodeTotal),accent,small);
 }else if(!nodeTotal&&directory::kind==directory::Favorites){
  directory::star(160,94);textCenter(160,129,t("Press F on a node","Нажмите F на узле"),dim);
 }else
#endif
 if(!nodeTotal){icon(IcMesh,160,86,16,faint);textCenter(160,126,t("No nodes discovered yet","Узлы пока не обнаружены"),ink);textCenter(160,144,t("ADV sends your announcement","ADV отправит ваше объявление"),dim,small);}
 int first=max(0,selected-visible+1);uint32_t now=millis();
 for(unsigned i=first;i<nodeTotal&&i<unsigned(first+visible);i++){
#if defined(MM_BOARD_M9)
  auto* peer=anyPeer(nodeIdAt(i));if(!peer)continue;
  const auto& p=*peer;
#else
  auto& p=meshRadio.peers[nodeOrder[i]];
#endif
  int y=top+(i-first)*48;bool focus=selected==int(i);listRow(y,45,focus);target(8,y,304,45,i);avatar(32,y+22,15,p.id,p.name,p.type);
  String age=p.heard?ago(now-p.seen):t("saved","сохранён");
#if defined(MM_BOARD_M9)
  if(directory::starred(p.id))directory::star(44,y+33);
  if(!p.heard)if(auto* n=nodebook::find(p.id)){auto a=savedAge(*n);if(a.length())age=a;}
#endif
  textRight(306,y+18,age,p.heard&&now-p.seen<1800000?ok:dim,small);
  if(monoUi&&p.heard&&now-p.seen<1800000)g().drawFastHLine(306-measure(age,small),y+21,measure(age,small),ok); // heard in 30 min: underlined
  if(p.heard)bars(286-measure(age,small),y+18,snrLevel(p.snr),ok);
  text(56,y+18,fit(p.name,200-measure(age,small),bold),ink,bold);
  float metres,bearing;String detail=typeText(p.type)+" · "+pathText(p);
  if(p.heard)detail+=" · "+String(int(p.rssi))+" dBm";if(distanceTo(p,metres,bearing))detail+=" · "+distanceText(metres,bearing);else if(p.position)detail+=" · GPS";
  text(56,y+36,fit(detail,250,small),typeColor(p.type)==accent?dim:typeColor(p.type),small);
 }
 scrollbar(first,visible,nodeTotal,top,visible*48-2);
#if defined(MM_BOARD_M9)
 if(directory::searching){
  footer({{"OK",contactsOnly?t("Message","Написать"):t("Details","Карточка")},{"DEL",t("Erase","Стереть")},{"BACK",t("Back","Назад")}});
  return;
 }
 if(contactsOnly){
  footer({{"OK",t("Message","Написать")},{">",t("Details","Карточка")},{"/",t("Search","Искать")}});
  return;
 }
#endif
#if defined(MM_BOARD_M9)
 footer({{"OK",t("Details","Карточка")},{"<>",t("Filter","Фильтр")},{"/",t("Search","Искать")},{"F",directory::favoriteLabel()}});
#else
 footer({{"OK",t("Details","Карточка")},{"P",t("On map","На карте")},{"ADV",t("Announce","Объявить")},{"BACK",t("Back","Назад")}});
#endif
}
enum NodeAction {ActWrite,ActMap,ActResetPath,ActForget,ActServer,ActTrace,ActPlay,ActDiscover
#if defined(MM_BOARD_M9)
 ,ActRestore
#endif
};
constexpr unsigned NodeActionsMax=8;
const Peer* cardPeer(){
#if defined(MM_BOARD_M9)
 return anyPeer(focusNode);
#else
 return focusedPeer();
#endif
}
// A room's posts open as its chat; a repeater or room has its server page, a chat node behind repeaters a trace.
// A chat node can be invited to a game ("Play": chess, checkers, sea battle).
unsigned nodeActions(const Peer& p,NodeAction* out){
 unsigned n=0;
 if(p.type==1||p.type==3)out[n++]=ActWrite;
 if(p.type==1)out[n++]=ActPlay;
 if(p.type==2||p.type==3)out[n++]=ActServer;else if(remote::traceable(p.id))out[n++]=ActTrace;
#if defined(MM_BOARD_M9)
 if(field::mapPosition(&p))out[n++]=ActMap;
#else
 if(p.position)out[n++]=ActMap;
#endif
 if(p.pathLength!=255)out[n++]=ActResetPath;
 out[n++]=ActForget;
#if defined(MM_BOARD_M9)
 out[n++]=ActDiscover;
 if(!peerOf(p.id))out[n++]=ActRestore;
#endif
 return n;
}
// "Play" on a chat node's card: the games; OK opens the game's contact choice with this contact selected.
const int playGames=3;
void drawPlayMenu(const Peer& p){
 targetCount=hintCount=0;uint16_t* px=g().getBuffer();for(int i=0;i<320*240;i++)px[i]=(px[i]>>1)&0x7bef; // dim the card under the menu
#if MM_MOTION
 mo::dialogAt(40,46,240,142,10);
#endif
 panel(40,46,240,142,cardHi,10);g().drawRoundRect(40,46,240,142,10,line);text(54,66,fit(t("Play with ","Играть с ")+p.name,212,bold),ink,bold);
 const Icon icons[]={IcChess,IcCheckers,IcShip};const String names[]={t("Chess","Шахматы"),t("Checkers","Шашки"),t("Sea battle","Морской бой")};
 const String about[]={t("Rated or friendly","На рейтинг или товарищеская"),t("Russian draughts","Русские шашки"),t("Ten ships each","По десять кораблей")};
 for(int i=0;i<playGames;i++){int y=76+i*36;bool focus=playSel==i;target(48,y,224,32,i);panel(48,y,224,32,focus?card:cardHi,7);if(focus)ring(48,y,224,32,7);
  g().fillRoundRect(54,y+5,22,22,5,bg);icon(icons[i],65,y+16,6,focus?accent:dim,bg);text(84,y+14,names[i],ink,bold);text(84,y+26,fit(about[i],180,small),dim,small);}
 footer({{"OK",t("Choose","Выбрать")},{"^v",t("Select","Выбор")},{"BACK",t("Close","Закрыть")}});
}
#if defined(MM_BOARD_M9)
#include "UiM9Node.inc"
#else
void drawNode(){
 Peer* p=focusedPeer();if(!p){textCenter(160,110,t("Node was removed","Узел удалён"),dim);footer({{"BACK",t("Nodes","Узлы")}});return;}
 auto& d=g();avatar(36,50,20,p->id,p->name,p->type);text(66,48,fit(p->name,240,big),ink,big);text(66,64,typeText(p->type),typeColor(p->type),small);
 float metres,bearing;String rows[][2]={
  {t("Last heard","Последний приём"),p->heard?(millis()-p->seen<60000?ago(0):ago(millis()-p->seen)+t(" ago"," назад")):t("not since boot","после запуска не слышен")},
  {t("Signal","Сигнал"),p->heard?String(int(p->rssi))+" dBm · SNR "+String(p->snr,1):String("-")},
  {t("Route","Маршрут"),pathText(*p)+(p->pathLength==255?t(" · flood"," · flood"):String())},
  {t("Position","Позиция"),distanceTo(*p,metres,bearing)?distanceText(metres,bearing):p->position?String(p->latitude,5)+", "+String(p->longitude,5):t("not shared","не передана")},
  {"ID",meshRadio.idText(p->id)}};
 NodeAction acts[NodeActionsMax];unsigned n=nodeActions(*p,acts);action=constrain(action,0,int(n)-1);bool two=n>4; // five or six actions: two rows of buttons
 for(int i=0;i<5;i++){int y=two?86+i*16:90+i*18;text(14,y,rows[i][0],dim);textRight(306,y,fit(rows[i][1],180),ink);if(i<4)d.drawFastHLine(14,y+(two?4:5),292,card);}
 const String names[]={p->type==3?t("Room","Комната"):t("Message","Написать"),t("On map","На карте"),t("Reset path","Сброс пути"),deleteArmed?t("Sure?","Удалить?"):t("Forget","Удалить"),t("Server","Сервер"),t("Trace","Трасса"),t("Play","Играть")};
 unsigned per=two?(n+1)/2:n;
 for(unsigned i=0;i<n;i++){unsigned row=i/per,k=i%per,inRow=min(per,n-row*per);int w=(304-(inRow-1)*6)/inRow,x=8+k*(w+6),h=two?25:28,y=two?160+row*29:184;
  bool focus=action==int(i),danger=acts[i]==ActForget;target(x,y,w,h,i);panel(x,y,w,h,focus?(danger&&deleteArmed?bad:cardHi):card,7);if(focus)ring(x,y,w,h,7,danger?bad:accent);if(focus&&!danger)focusCard(x,y,w,h,7);
  if(acts[i]==ActPlay){int tw=measure(names[ActPlay])+16;icon(IcChess,x+w/2-tw/2+5,y+h/2,5,focus?accent:dim,focus?cardHi:card);text(x+w/2-tw/2+16,y+h/2+5,names[ActPlay],ink);continue;}
  textCenter(x+w/2,y+h/2+5,fit(names[acts[i]],w-8),danger?(focus?ink:bad):ink);}
 footer({{"<>",t("Action","Действие")},{"OK",t("Run","Выполнить")},{"BACK",t("Nodes","Узлы")}});
 if(playMenu)drawPlayMenu(*p);
}
#endif
void compassRose(int cx,int cy,int r){
 auto& d=g();d.fillCircle(cx,cy,r,card);d.drawCircle(cx,cy,r,line);d.drawCircle(cx,cy,r-1,line);
 for(int a=0;a<360;a+=30){float rad=a*M_PI/180;int l=a%90?4:7;d.drawLine(cx+roundf((r-2)*sinf(rad)),cy-roundf((r-2)*cosf(rad)),cx+roundf((r-2-l)*sinf(rad)),cy-roundf((r-2-l)*cosf(rad)),a%90?faint:dim);}
 const char* dirs[]={tr("N","С"),tr("E","В"),tr("S","Ю"),tr("W","З")};for(int k=0;k<4;k++){float rad=k*M_PI/2;textCenter(cx+roundf((r-16)*sinf(rad)),cy-roundf((r-16)*cosf(rad))+4,dirs[k],k?dim:bad,bold);}
 if(navigation.headingValid){float a=navigation.heading*M_PI/180;int tx=cx+roundf((r-8)*sinf(a)),ty=cy-roundf((r-8)*cosf(a));d.fillTriangle(tx,ty,cx+roundf(5*cosf(a)),cy+roundf(5*sinf(a)),cx-roundf(5*cosf(a)),cy-roundf(5*sinf(a)),accent);d.fillCircle(cx,cy,3,ink);}
 else textCenter(cx,cy+4,"--",faint,bold);
}
#if defined(MM_BOARD_M9)
#include "UiM9Compass.inc"
#endif
void drawSensors(){
#if defined(MM_BOARD_M9)
 compassUi::draw();
#else
 compassRose(62,84,54);String heading=navigation.headingValid?String(int(navigation.heading+.5f)%360)+"°":navigation.calibrated?t("hold flat","держите ровно"):t("not calibrated","не откалиброван");
 textCenter(62,153,heading,navigation.headingValid?ink:warn,navigation.headingValid?bold:small);
#endif
 bool fix=hardware.gpsFix();int y=38;
 auto row=[&](const String& name,const String& value,uint16_t color){text(130,y,name,dim,small);textRight(306,y,fit(value,120),color);y+=19;};
 // The GPS switch is the first item: the receiver is turned on and off where its position is used.
 {bool focus=selected==0;target(122,24,192,22,0);panel(122,24,192,22,focus?cardHi:card,6);if(focus){ring(122,24,192,22,6);focusCard(122,24,192,22,6);}text(130,y,"GPS",dim,small);
  g().fillRoundRect(280,28,26,14,7,config.gps?ok:line);g().fillCircle(config.gps?298:287,35,5,ink);
  textRight(274,y,fit(!config.gps?t("off","выключен"):fix?t("fix","позиция есть"):hardware.clockConflict?t("old date","старая дата"):t("searching","поиск"),136),!config.gps?dim:fix?ok:warn);y+=19;}
 unsigned view=config.gps?hardware.gpsInView():0;
 row(t("Satellites","Спутники"),String(hardware.gps.satellites.value())+(view?t(" of "," из ")+String(view)+t(" in view"," видно"):String()),ink);
 row(t("Latitude","Широта"),fix?String(hardware.gps.location.lat(),5):String("-"),ink);
 row(t("Longitude","Долгота"),fix?String(hardware.gps.location.lng(),5):String("-"),ink);
 row(t("Clock","Часы"),(hardware.clockSource=="unset"?t("not set","не задано"):hardware.clockSource=="manual"?t("manual","вручную"):hardware.clockSource)+(hardware.clockTrusted?t(" · trusted"," · доверено"):String()),ink);
#if defined(MM_BOARD_M9)
 row(t("Compass","Компас"),!compassUi::available()?t("Unavailable","Недоступен"):navigation.calibrating?String(navigation.progress())+"%":navigation.calibrated?t("calibrated","откалиброван"):t("needs calibration","нужна калибровка"),navigation.calibrating?warn:ink);
 String actions[]={t("Share position","Передать позицию"),navigation.ready()?t("Save calibration","Сохранить"):navigation.calibrating?t("Calibration","Калибровка"):t("Calibrate compass","Калибровать")};
 String hints[]={fix?t("Advert with GPS","Объявление с GPS"):t("Needs a fresh GPS fix","Нужна свежая позиция GPS"),navigation.calibrating?compassUi::calibrationHint():t("Keep flat as you turn","Поворот горизонтально")};
#else
 row(t("Compass","Компас"),navigation.calibrating?count(navigation.samples,"sample","samples","отсчёт","отсчёта","отсчётов"):navigation.calibrated?t("calibrated","откалиброван"):t("needs calibration","нужна калибровка"),navigation.calibrating?warn:ink);
 String actions[]={t("Share position","Передать позицию"),navigation.calibrating?t("Finish calibration","Завершить калибровку"):t("Calibrate compass","Калибровать компас")};
 String hints[]={fix?t("Advert with GPS","Объявление с GPS"):t("Needs a fresh GPS fix","Нужна свежая позиция GPS"),navigation.calibrating?t("Rotate in all directions","Вращайте во все стороны"):t("Rotate for 20+ seconds","Вращение 20+ секунд")};
#endif
 for(int i=0;i<2;i++){int x=8+i*154;bool focus=selected==i+1;target(x,168,150,46,i+1);panel(x,168,150,46,focus?cardHi:card,7);if(focus){ring(x,168,150,46,7);focusCard(x,168,150,46,7);}text(x+10,186,fit(actions[i],132,bold),ink,bold);text(x+10,203,fit(hints[i],132,small),dim,small);}
 footer({{"<>",t("Select","Выбор")},{"OK",selected?t("Run","Выполнить"):config.gps?t("GPS off","Выкл. GPS"):t("GPS on","Вкл. GPS")},{"BACK",t("Back","Назад")}});
}
// Signal radar: Wi-Fi access points, Bluetooth devices and directly heard LoRa nodes. Nearer the centre means a
// stronger signal; the angle only keeps targets apart, because RSSI carries no bearing.
uint64_t scopeId=0;RadarTarget::Kind scopeKind=RadarTarget::Wifi;bool radarSound=true;uint32_t pingAt=0,pingedSamples=0;
void scopeSelect(int i){if(i<0||i>=int(radar.count))return;scopeId=radar.targets[i].id;scopeKind=radar.targets[i].kind;}
// Until the user moves it, the selection stays on the strongest signal; then it follows its target
// through re-sorting, and a vanished target passes it back to the strongest.
int scopeSelected(){if(!scopeManual&&radar.count){scopeSelect(0);return 0;}for(unsigned i=0;i<radar.count;i++)if(radar.targets[i].id==scopeId&&radar.targets[i].kind==scopeKind)return i;if(!radar.count)return -1;scopeSelect(0);return 0;}
float signalLevel(int rssi){return constrain((rssi+100)/65.f,0.f,1.f);} // -100 .. -35 dBm
uint16_t mix(uint32_t a,uint32_t b,float f){auto ch=[&](int s){return int(((a>>s)&255)*(1-f)+((b>>s)&255)*f);};return rgb(ch(16)<<16|ch(8)<<8|ch(0));}
uint32_t targetHue(const RadarTarget& r){return r.kind==RadarTarget::Lora?0xa78bfa:r.kind==RadarTarget::Ble?(r.device?0xf472b6:0x8d99a6):r.open?0xe9b13b:0x4f9df7;}
String deviceText(const RadarTarget& r){switch(r.device){case RadarTarget::Phone:return t("Phone","Телефон");case RadarTarget::Watch:return t("Watch","Часы");case RadarTarget::Audio:return t("Headphones","Наушники");case RadarTarget::Personal:return t("Phone/watch","Телефон/часы");default:return t("BLE device","BLE-устройство");}}
String vendorText(uint16_t v){switch(v){case 0x004c:return "Apple";case 0x0075:return "Samsung";case 0x00e0:return "Google";case 0x027d:return "Huawei";case 0x038f:return "Xiaomi";case 0x0087:return "Garmin";case 0x0006:return "Microsoft";}return "";}
String targetName(const RadarTarget& r){if(r.name[0])return r.name;if(r.kind==RadarTarget::Ble){String v=vendorText(r.vendor);return deviceText(r)+(v.length()?" "+v:String());}return r.kind==RadarTarget::Wifi?t("Hidden network","Скрытая сеть"):meshRadio.idText(r.id);}
String macText(uint64_t id){char b[18];snprintf(b,sizeof b,"%02X:%02X:%02X:%02X:%02X:%02X",unsigned(id>>40&255),unsigned(id>>32&255),unsigned(id>>24&255),unsigned(id>>16&255),unsigned(id>>8&255),unsigned(id&255));return b;}
bool radarFresh(){return radar.fresh();}
String bleState(){switch(radar.ble){case Radar::BleBusy:return t("Bluetooth busy: probe","Bluetooth занят проверкой");case Radar::BleFailed:return t("Bluetooth error","Ошибка Bluetooth");default:return "";}}
String wifiState(){switch(radar.wifi){case Radar::WifiPortal:return t("Wi-Fi busy: access point","Wi-Fi занят точкой доступа");case Radar::WifiBusy:return t("Wi-Fi busy: probe","Wi-Fi занят проверкой");case Radar::WifiFailed:return t("Wi-Fi error","Ошибка Wi-Fi");default:return radar.sweeps?"":t("Scanning Wi-Fi...","Сканирую Wi-Fi...");}}
void drawScope(){
 auto& d=g();const int cx=96,cy=116,R=86;const uint32_t cardRgb=0x131a22,gridRgb=0x223040;uint32_t now=millis();
 d.fillCircle(cx,cy,R,card);for(int k=1;k<=4;k++)d.drawCircle(cx,cy,R*k/4,k==4?line:rgb(gridRgb));
 d.drawFastHLine(cx-R,cy,2*R+1,rgb(gridRgb));d.drawFastVLine(cx,cy-R,2*R+1,rgb(gridRgb));
 float sweep=(now%3000)*2*M_PI/3000; // one turn per 3 s, fading trail behind the beam
 for(int k=24;k>=0;k--){float a=sweep-k*.03f;d.drawLine(cx,cy,cx+roundf(R*sinf(a)),cy-roundf(R*cosf(a)),mix(0x1fc2ae,cardRgb,.25f+k*.03f));}
 int sel=scopeSelected();
 for(int i=radar.count-1;i>=0;i--){const RadarTarget& r=radar.targets[i];
  uint32_t h=uint32_t(r.id^(r.id>>29))*2654435761u;float a=(h>>8)%360*M_PI/180;float dist=R*(.1f+.84f*(1-signalLevel(r.rssi)));
  int x=cx+roundf(dist*sinf(a)),y=cy-roundf(dist*cosf(a));float since=fmodf(sweep-a+4*M_PI,2*M_PI)/(2*M_PI); // blips glow as the beam passes
  float faded=r.kind==RadarTarget::Wifi?0:constrain((now-r.seen)/30000.f,0.f,.5f); // quiet targets fade
  d.fillCircle(x,y,i==sel?4:3,mix(targetHue(r),cardRgb,min(.85f,.15f+.6f*since+faded)));if(i==sel){d.drawCircle(x,y,7,ink);d.drawCircle(x,y,8,accent);}}
 d.fillCircle(cx,cy,3,ink);
 textCenter(cx,216,t("closer to centre = stronger","ближе к центру - сильнее"),faint,small);
 text(194,34,fit("Wi-Fi "+String(radar.counted(RadarTarget::Wifi))+"·BLE "+String(radar.counted(RadarTarget::Ble))+"·LoRa "+String(radar.counted(RadarTarget::Lora)),120,small),dim,small);
 int first=max(0,sel-6);
 for(int i=first;i<int(radar.count)&&i<first+7;i++){const RadarTarget& r=radar.targets[i];int y=40+(i-first)*22;bool focus=i==sel;
  panel(190,y,124,20,focus?cardHi:bg,5);if(focus)d.fillRoundRect(190,y+4,3,12,1,accent);d.fillCircle(199,y+10,3,rgb(targetHue(r)));
  text(206,y+14,fit(targetName(r),76),focus?ink:dim);textRight(310,y+14,String(int(r.rssi)),focus?ink:dim,bold);}
 String state=wifiState();if(!state.length())state=bleState();
 unsigned people=radar.personal(30000);if(!state.length()&&people)state=count(people,"phone/watch nearby","phones/watches nearby","телефон/часы рядом","телефона/часов рядом","телефонов/часов рядом");
 if(!radar.count)textCenter(252,110,state.length()?state:t("No signals yet","Сигналов пока нет"),radar.wifi==Radar::WifiReady?dim:warn,small);
 else if(state.length())text(194,212,fit(state,120,small),radar.wifi==Radar::WifiReady&&radar.ble!=Radar::BleFailed&&radar.ble!=Radar::BleBusy?dim:warn,small);
 footer({{"OK",t("Home in","Пеленг")},{"<>",t("Motion","Движение")},{"^v",t("Select","Выбор")},{"BACK",t("Menu","Меню")}});
}
void drawHoming(){
 auto& d=g();const RadarTarget& f=radar.focus;uint16_t hue=rgb(targetHue(f));bool fresh=radarFresh(),lora=f.kind==RadarTarget::Lora,bt=f.kind==RadarTarget::Ble;
 panel(8,26,304,34,card,8);d.fillRoundRect(14,31,24,24,6,bg);icon(lora?IcTower:bt?(f.device?IcPerson:IcBle):IcWifi,26,43,7,hue,bg);
 text(46,40,fit(targetName(f),258,bold),ink,bold);
 String vendor=vendorText(f.vendor);
 text(46,54,fit(lora?"LoRa · "+meshRadio.idText(f.id)+t(" · direct packets only"," · только прямые пакеты"):bt?"Bluetooth · "+deviceText(f)+(vendor.length()?" · "+vendor:String())+t(" · address changes over time"," · адрес со временем меняется"):"Wi-Fi · "+t("channel ","канал ")+String(f.channel)+" · "+macText(f.id),258,small),dim,small);
 int x=text(14,112,radar.samples?String(int(lroundf(radar.fast))):String("--"),fresh?ink:faint,digits);text(x+4,112,"dBm",dim,small);
 // Homing indicator: the fast average against the slow one, as in the RSSI tracker.
 int trend=radar.trend();panel(186,66,126,46,card,8);
 if(f.kind==RadarTarget::Wifi&&radar.wifi!=Radar::WifiReady)text(196,93,fit(wifiState(),108,small),warn,small);
 else if(bt&&radar.ble!=Radar::BleReady)text(196,93,fit(bleState(),108,small),warn,small);
 else if(!fresh)text(196,93,radar.samples>1?t("Lost","Потерян"):t("No signal","Нет сигнала"),warn,bold);
 else{uint16_t c=trend>0?ok:trend<0?bad:dim;if(trend)tri(206,89,trend>0?0:2,10,c);else{d.fillRect(197,83,18,3,c);d.fillRect(197,91,18,3,c);}
  text(224,86,trend>0?t("Stronger","Теплее"):trend<0?t("Weaker","Холоднее"):t("Steady","Ровно"),c,bold);text(224,101,t("keep moving","двигайтесь"),faint,small);}
 // Strength meter with the peak marker.
 float level=signalLevel(lroundf(radar.fast));d.fillRoundRect(14,120,292,8,3,line);if(radar.samples)d.fillRoundRect(14,120,max(3,int(292*level)),8,3,!fresh?faint:level<.3f?bad:level<.6f?warn:ok);
 if(radar.samples){int px=14+int(291*signalLevel(radar.peak));d.fillRect(px-1,116,3,16,ink);}
 text(14,142,"-100",faint,small);textRight(306,142,"-35 dBm",faint,small);textCenter(160,142,t("peak ","пик ")+(radar.samples?String(int(lroundf(radar.peak)))+" dBm ("+String(radar.fast-radar.peak,0)+")":String("-")),dim,small);
 // History: the last 120 samples, oldest on the left.
 panel(8,148,304,58,card,6);for(int dbm:{-90,-70,-50}){int y=202-int(50*signalLevel(dbm));d.drawFastHLine(12,y,296,rgb(0x223040));}
 unsigned n=radar.historyCount();int px=0,py=0;
 for(unsigned i=0;i<n;i++){int x=12+int(i*296/(Radar::HistorySize-1)),y=202-int(50*signalLevel(radar.sample(i)));if(i)d.drawLine(px,py,x,y,accent);else d.drawPixel(x,y,accent);px=x;py=y;}
 if(!n)textCenter(160,181,t("Waiting for samples","Ожидание отсчётов"),faint,small);
 uint32_t age=radar.samples?millis()-radar.lastSample:0;
 String stats=lora?count(radar.samples,"packet","packets","пакет","пакета","пакетов"):String(radar.rate)+(bt?t(" adverts/s"," объявл./с"):t(" beacons/s"," маяков/с"));
 int sx=text(12,216,stats,dim,small);
 // Sample age: green up to 0.5 s, yellow up to 1.5 s, then red (LoRa counts in minutes).
 if(radar.samples)text(sx,216," · "+(age<60000?String(age/1000.f,1)+t(" s ago"," с назад"):ago(age)),lora?dim:age<500?ok:age<1500?warn:bad,small);
 footer({{"OK",radarSound?t("Mute","Без звука"):t("Sound","Звук")},{"<>",t("Reset peak","Сброс пика")},{"BACK",t("List","Список")}});
}
// CSI motion: one board is the beacon, this one the sensor (or the other way round).
uint32_t motionBeepAt=0;bool wasMoving=false;
void drawMotion(){
 auto& d=g();bool beacon=radar.csi==Radar::CsiBeacon,heard=radar.beaconHeard();uint32_t now=millis();
 panel(8,26,304,34,card,8);d.fillRoundRect(14,31,24,24,6,bg);icon(beacon?IcRadio:IcPulse,26,43,7,beacon?accent:heard?ok:warn,bg);
 String blocked=radar.wifi==Radar::WifiBusy?t("Wi-Fi busy: probe","Wi-Fi занят проверкой"):radar.wifi==Radar::WifiFailed?t("Wi-Fi error","Ошибка Wi-Fi"):(!beacon&&radar.wifi==Radar::WifiPortal)?t("Turn the access point off","Выключите точку доступа"):"";
 text(46,40,beacon?t("Beacon for another board","Маяк для другой платы"):t("Sensor","Приёмник"),ink,bold);
 text(46,54,fit(blocked.length()?blocked:beacon?String(radar.csiRate)+t(" frames/s on channel 1"," кадров/с на канале 1"):heard?t("beacon ","маяк ")+String(radar.csiRate)+t(" frames/s · "," кадров/с · ")+String(int(radar.csiRssi))+" dBm":t("waiting: set the other board to CSI beacon","ждём маяк: включите «Маяк CSI» на другой плате"),258,small),blocked.length()?warn:dim,small);
 String state;uint16_t color;
 if(blocked.length()){state=t("NO WI-FI","НЕТ WI-FI");color=warn;}
 else if(beacon){state=t("BEACON ON","МАЯК РАБОТАЕТ");color=accent;}
 else if(!heard){state=t("NO BEACON","НЕТ МАЯКА");color=warn;}
 else if(radar.csiStale){state=t("CSI FROZEN","CSI НЕ МЕНЯЕТСЯ");color=warn;}
 else if(radar.calibrateUntil){state=t("CALIBRATING ","КАЛИБРОВКА ")+String((radar.calibrateUntil-now+999)/1000)+t(" s"," с");color=info;}
 else if(radar.moving){state=t("MOTION","ДВИЖЕНИЕ");color=bad;}
 else{state=t("STILL","ТИХО");color=ok;}
 textCenter(160,92,state,color,big);
 if(!beacon){
  float threshold=radar.motionThreshold(),scale=max(threshold*2.5f,radar.activity*1.1f);
  d.fillRoundRect(14,104,292,8,3,line);if(heard)d.fillRoundRect(14,104,max(3,int(292*min(1.f,radar.activity/scale))),8,3,radar.moving?bad:ok);
  int tx=14+int(291*threshold/scale);d.fillRect(tx-1,100,3,16,ink);
  text(14,128,t("activity ","активность ")+String(radar.activity*1000,1),dim,small);
  textRight(306,128,t("threshold ","порог ")+String(threshold*1000,1)+(radar.baseline>0?String():t(" (default)"," (по умолч.)")),radar.baseline>0?dim:warn,small);
  // History: one point per 0.5 s, threshold dotted.
  panel(8,136,304,70,card,6);unsigned n=radar.motionCount();float top=threshold*2.5f;for(unsigned i=0;i<n;i++)top=max(top,radar.motion(i));
  int ty=202-int(62*threshold/top);for(int x=12;x<308;x+=6)d.drawFastHLine(x,ty,3,faint);
  int px=0,py=0;for(unsigned i=0;i<n;i++){int x=12+int(i*296/(Radar::MotionHistory-1)),y=202-int(62*radar.motion(i)/top);if(i)d.drawLine(px,py,x,y,radar.motion(i)>threshold?bad:accent);px=x;py=y;}
  if(!n)textCenter(160,175,t("Walk between the boards to see the trace","Пройдите между платами — появится след"),faint,small);
  text(12,216,fit(t("Calibrate with the area empty and still (10 s)","Калибровка: 10 с, в зоне никого и ничего не движется"),296,small),faint,small);
 }else text(12,130,fit(t("Place the boards 2-5 m apart; motion between them is sensed","Расставьте платы в 2-5 м; движение между ними будет видно"),296,small),dim,small);
 if(beacon)footer({{"<>",t("Signals","Сигналы")},{"B",t("Sensor","Приёмник")},{"BACK",t("Menu","Меню")}});
 else footer({{"OK",t("Calibrate","Калибровка")},{"<>",t("Signals","Сигналы")},{"B",t("Beacon","Маяк")},{"BACK",t("Menu","Меню")}});
}
#if defined(MM_BOARD_T5)
const int settingsCount=12;
String orientationName(bool vertical){return vertical?t("Portrait","Портретная"):t("Landscape","Альбомная");}
String alternativeName(){return t("Alternative UI","Альтернативный интерфейс");}
#elif defined(MM_BOARD_M9)
#include "UiM9Energy.inc"
#include "UiM9Tones.inc"
const int settingsCount=12;
namespace advanced {String menuTitle();void sliders(int cx,int cy,uint16_t c,uint16_t hole);void enter();}
#else
const int settingsCount=9;
#endif
// Power off (Power.cpp): the M9 has no button on a GPIO, the T-Deck wakes on a held trackball click.
String powerOnHint(){return powerOnWay()>=0?t("To turn on, hold the trackball pressed","Включение: удерживать нажатый трекбол"):t("To turn on: RESET or the power switch","Включение: RESET или выключатель питания");}
bool farewell=false; // the board is about to turn off: the last frame
void drawOff(){panel(30,62,260,116,card,10);icon(IcPower,160,96,14,farewell?dim:warn,card);textCenter(160,138,farewell?t("Device is off","Устройство выключено"):t("Turning off...","Выключение..."),ink,bold);textCenter(160,160,powerOnHint(),dim,small);}
uint32_t powerArmed=0; // the first OK on "Turn off" arms it for 5 s
struct SettingsMenu {

 Icon icons[settingsCount]={IcRadio,IcScreen,IcCompass,IcWifi,IcPulse,IcHelp,IcPin,IcTower,
#if defined(MM_BOARD_T5)
 IcLayout,IcOrientation,IcKeyboard,
#elif defined(MM_BOARD_M9)
 IcSensor,IcNote,IcGear, // the last one is drawn as sliders
#endif
 IcPower};
 String names[settingsCount]={t("Radio","Радио"),t("Screen & device","Экран и устройство"),t("GPS & compass","GPS и компас"),t("Connections","Подключения"),t("Module health","Состояние модулей"),t("Keys & help","Клавиши и подсказки"),t("Saved maps","Сохранённые карты"),t("Device mode","Режим работы"),
#if defined(MM_BOARD_T5)
 alternativeName(),t("UI orientation","Ориентация интерфейса"),t("Keyboard orientation","Ориентация клавиатуры"),
#elif defined(MM_BOARD_M9)
 energy::title(),t("Melodies","Мелодии"),advanced::menuTitle(),
#endif
 t("Turn off","Выключить")};
 String details[settingsCount]={String(config.frequency,3)+t(" MHz · SF"," МГц · SF")+String(config.sf)+" · "+String(config.power)+" dBm",
  t("Brightness ","Яркость ")+String(config.brightness)+" · "+langNames[config.lang<LangCount?config.lang:0],
  "GPS "+flag(config.gps)+" · "+(navigation.calibrated?t("compass calibrated","компас откалиброван"):t("compass not calibrated","компас не откалиброван")),
  "Wi-Fi "+flag(portalActive())+" · BLE "+flag(bleActive()),"RX "+String(meshRadio.rxCount)+" · TX "+String(meshRadio.txCount)+" · "+String(meshRadio.relayed)+t(" relayed"," переслано"),
  t("What every key does","Что делает каждая клавиша"),maps.title.length()?maps.title+" · "+count(maps.tileCount,"tile","tiles","тайл","тайла","тайлов"):t("No maps","Карт нет"),config.role==RoleRepeater?t("MeshCore repeater","Репитер MeshCore"):config.role==RoleRoom?t("MeshCore room server","Комната MeshCore"):t("Normal: chats, maps, radar","Обычный: чаты, карты, радар"),
#if defined(MM_BOARD_T5)
 flag(alternative),orientationName(uiPortrait),orientationName(kbPortrait),
#elif defined(MM_BOARD_M9)
 energy::label(energy::policy)+" · "+flag(energy::active),tonesui::nameOfTone(tones::selected()),t("Display, SD card, Wi-Fi, memory","Экран, SD-карта, Wi-Fi, память"),
#endif
 powerOnHint()};
};
void drawSettings(){
 SettingsMenu menu;
 uint16_t hues[]={accent,info,warn,info,ok,dim,ok,violet,
#if defined(MM_BOARD_T5)
 info,info,info,
#elif defined(MM_BOARD_M9)
 ok,violet,accent,
#endif
 bad};
 int first=max(0,selected-5);for(int i=first;i<settingsCount&&i<first+6;i++){int y=24+(i-first)*32;bool focus=selected==i;listRow(y,30,focus);target(8,y,304,30,i);
  g().fillRoundRect(16,y+4,22,22,5,card);
#if defined(MM_BOARD_M9)
  if(i==10)advanced::sliders(27,y+14,hues[i],card);else
#endif
  icon(menu.icons[i],27,y+15,7,hues[i],card);
  text(46,y+14,fit(menu.names[i],244,bold),ink,bold);text(46,y+26,fit(menu.details[i],250,small),dim,small);tri(302,y+15,1,4,focus?accent:faint);}
 scrollbar(first,6,settingsCount,24,190);footer({{"OK",t("Open","Открыть")},{"^v",t("Select","Выбор")},{"BACK",t("Menu","Меню")}});
}
#if defined(MM_BOARD_T5)
int settingRows(){return page==Radio?13:14;} // T5 Display: one more value, the screen rotation
#elif MM_MOTION
int settingRows(){return page==Radio?13:14;} // Display: one more value, the animations
#else
int settingRows(){return page==Radio?13:13;}
#endif
 // Radio: 8 values, the region, its search, the previous profile and the network search; Display: 10 values; then Save
// Radio rows 8 and 9: the default region of our floods (OK types one, <> the regions found) and the region search;
// row 10: the profile before the last change of frequency, BW, SF or CR (OK returns to it), or during a test of a
// network profile (radio try from the page or app) the test (OK keeps it; a restart returns the saved one).
// Row 11: the network search (NetFind.h): OK starts it near the position (or stops it), and once a network is found
// tests it (radio try); <> searches every profile of the catalogue.
const int RowRegion=8,RowFind=9,RowPrev=10,RowNet=11;
String profileText(const RadioProfile& r){return String(r.frequency,3)+" SF"+String(r.sf)+" BW"+String(r.bandwidth,1)+" CR"+String(r.cr);}
String regionSearchText(){
 auto& s=regions::search;if(regions::searching())return t("Searching: ","Поиск: ")+count(s.repeaters,"repeater","repeaters","репитер","репитера","репитеров");
 return s.state==regions::Search::Done?count(s.count,"region","regions","регион","региона","регионов"):t("OK: start","OK: начать");
}
String netValue(){
 auto& s=netfind::state;if(netfind::running())return t("Listening ","Слушаю ")+String(s.step+1)+"/"+String(s.count);
 if(s.phase==netfind::State::Done&&s.best!=255){auto& r=s.results[s.best];return "SF"+String(r.radio.sf)+" · "+count(r.repeaters,"repeater","repeaters","репитер","репитера","репитеров");}
 return s.phase==netfind::State::Done?t("Nothing new","Новых нет"):t("OK: start","OK: начать");
}
String netHint(){
 auto& s=netfind::state;
 if(netfind::running()){auto& r=s.results[s.step];return netfind::profileText(r.radio)+(r.place!=255?" · "+netfind::placeName(r.place):String());}
 if(s.phase==netfind::State::Done&&s.best!=255){auto& r=s.results[s.best];return t("OK: test ","OK: тест ")+netfind::profileText(r.radio)+(r.place!=255?" · "+netfind::placeName(r.place):String());}
 if(s.phase==netfind::State::Done){unsigned n=0;for(unsigned i=0;i<s.count;i++)if(s.results[i].current)n=s.results[i].repeaters;return t("Current profile: ","Текущий профиль: ")+count(n,"repeater","repeaters","репитер","репитера","репитеров")+t("; <>: all profiles","; <>: все профили");}
 return t("Profiles of the city catalogue; <>: all of them","Профили справочника городов; <>: все");
}
String regionsFound(){String n;for(unsigned i=0;i<regions::search.count;i++)n+=String(i?", ":"")+regions::search.found[i].name;return n;}
String settingName(int i){
 if(page==Radio){const char* names[]={tr("Frequency","Частота"),tr("Bandwidth","Полоса"),tr("Spreading factor","Фактор SF"),tr("Coding rate","Кодирование CR"),tr("TX power","Мощность"),tr("Relay hop limit","Предел ретрансляции"),tr("Relay packets","Ретрансляция"),tr("Path hash size","Размер хэша пути"),tr("Region","Регион"),tr("Find regions","Найти регионы")};if(i==RowNet)return t("Find network","Найти сеть");if(i==RowPrev)return config.trial.set()?t("Radio test","Тест радио"):t("Previous radio","Прежнее радио");return i<10?names[i]:"";}
 const char* names[]={tr("Name","Имя"),tr("Language","Язык"),tr("Brightness","Яркость"),tr("Sounds","Звуки"),tr("Auto lock","Автоблокировка"),tr("Dim screen","Гасить экран"),tr("GPS receiver","Приёмник GPS"),tr("UTC offset","Смещение UTC"),tr("Battery shows","Батарея в строке"),tr("Lock screen","Экран блокировки"),tr("Wake on message","Будить сообщением"),tr("Message popup","Окно сообщения")};
#if defined(MM_BOARD_T5)
 if(i==12)return t("Rotate screen 180°","Повернуть экран на 180°");
#elif MM_MOTION
 if(i==12)return t("Animations","Анимации");
#endif
 return i<12?names[i]:"";
}
String settingValue(const Config& c,int i){
 if(page==Radio){switch(i){case 0:return String(c.frequency,3)+t(" MHz"," МГц");case 1:return String(c.bandwidth,1)+t(" kHz"," кГц");case 2:return "SF"+String(c.sf);case 3:return "4/"+String(c.cr);case 4:return String(c.power)+" dBm";case 5:return String(c.hops);case 6:return flag(c.relay);case 7:return count(c.pathHash,"byte","bytes","байт","байта","байт");case RowRegion:return c.region[0]?String(c.region):String(t("None","Нет"));case RowFind:return regionSearchText();case RowNet:return netValue();case RowPrev:return config.trial.set()?t("OK: keep","OK: оставить"):config.previous.set()?profileText(config.previous):t("None","Нет");}return "";}
 switch(i){case 0:return c.name;case 1:return langNames[c.lang<LangCount?c.lang:0];case 2:return String(c.brightness);case 3:return flag(c.sound);case 4:return c.autoLock?String(c.autoLock)+t(" s"," с"):t("Off","Выкл");case 5:return c.dimAfter?String(c.dimAfter)+t(" s"," с"):t("Off","Выкл");case 6:return flag(c.gps);case 7:{int m=abs(c.utcOffset);char b[12];snprintf(b,sizeof b,"%c%02d:%02d",c.utcOffset<0?'-':'+',m/60,m%60);return b;}case 8:return c.batteryVolts?t("Volts","Вольты"):t("Percent","Проценты");case 9:return c.lockDetails?t("Details","Подробно"):t("Hidden","Скрыто");case 10:case 11:{unsigned mode=i==10?c.notifyWake:c.notifyPopup;return mode==0?t("Off","Выкл"):mode==1?t("All","Все"):t("Mentions","Упоминания");}
#if defined(MM_BOARD_T5)
 case 12:return flag(c.rotate180);
#elif MM_MOTION
 case 12:return motionName(&c==&draft?motionDraft:mo::mode);
#endif
 }return "";
}
String settingHint(int i){
 if(page==Radio){switch(i){case 0:return t("1 kHz steps; must match every node","Шаг 1 кГц; должна совпадать у всех узлов");case 1:return t("62.5 / 125 / 250 / 500 kHz","62.5 / 125 / 250 / 500 кГц");case 2:return t("Higher SF: longer range, slower","Больше SF - дальше, но медленнее");case 3:return t("Error correction 4/5 to 4/8","Избыточность кода 4/5 ... 4/8");case 4:return t("Radio chip setting, 0-22 dBm","Настройка чипа, 0-22 dBm");case 5:return t("Relay packets with fewer hops than this","Пересылать пакеты, у которых пересылок меньше");case 6:return t("Forward other nodes' MeshCore packets","Пересылать чужие пакеты MeshCore");case 7:return t("Per hop in our floods; older MeshCore drops 2-3","На пересылку; старые MeshCore не пересылают 2-3");
  case RowRegion:return t("Repeaters pass on our floods by it; OK: type","По нему репитеры пересылают наши пакеты; OK: ввести");
  case RowNet:return netHint();
  case RowFind:return regions::search.count?t("Found: ","Найдены: ")+regionsFound():t("Asks repeaters that hear this device","Спросит репитеры, которые слышат устройство");
  case RowPrev:return config.trial.set()?t("A restart returns ","Перезапуск вернёт ")+profileText(config.trial):config.previous.set()?t("OK: return to it","OK: вернуться к нему"):t("Kept on a change of frequency, BW, SF or CR","Запоминается при смене частоты, BW, SF или CR");}return t("Applied to the radio when saved","Применяется к радио при сохранении");}
 switch(i){case 0:return t("OK: edit, 1-24 UTF-8 bytes","OK: изменить, 1-24 байта UTF-8");case 1:return t("Menu language; typing layout is the @ key","Язык меню; раскладка ввода - клавиша @");case 2:return "10-255";case 3:return t("Tone for messages and ACKs","Сигнал о сообщениях и подтверждениях");case 4:return t("0 = off, 30-600 s","0 = выкл, 30-600 с");case 5:return t("0 = off, 10-600 s","0 = выкл, 10-600 с");case 6:return t("Receiver power","Питание приёмника");case 7:return t("Local time, 15 minute steps","Местное время, шаг 15 минут");case 8:return t("Status bar: charge estimate or measured voltage","Строка состояния: оценка заряда или измеренное напряжение");case 9:return t("Chess moves and message senders while locked","Ходы шахмат и отправители при блокировке");
#if defined(MM_BOARD_T5)
 case 12:return t("For USB on the other side; touch follows","USB с другой стороны; касания поворачиваются вместе");
#elif MM_MOTION
 case 12:return t("Page slides and focus glides; reduced: fades only","Сдвиги страниц и фокуса; меньше движения: только затухания");
#endif
 }return t("Stored in device memory","Сохраняется в памяти устройства");
}
bool draftChanged(){for(int i=0;i<settingRows()-1;i++)if(settingValue(draft,i)!=settingValue(config,i))return true;return false;}
#if !defined(MM_BOARD_M9)
// Wardrive (Wardrive.h): what it logs, the position it uses, the last ping and the repeaters heard.
String wardriveMode(){if(!wardrive::running())return t("Off","Выключен");String s;if(wardrive::settings.passive)s=t("Listening","Приём");if(wardrive::settings.ping)s+=String(s.length()?" + ":"")+t("pings","пинги");if(wardrive::settings.nets)s+=String(s.length()?" + ":"")+"Wi-Fi/BLE";return s;}
void drawWardrive(){
 int32_t lat,lon;bool phone,fix=wardrive::position(lat,lon,phone),on=wardrive::running();
 panel(8,26,304,44,card,8);icon(IcTower,26,48,9,on?ok:faint,card);
 text(44,44,fit(wardriveMode(),256,bold),on?ink:dim,bold);
 text(44,61,fit(fix?(phone?t("Phone: ","Телефон: "):"GPS: ")+String(lat/1e6,5)+", "+String(lon/1e6,5):t("No position: GPS fix or phone app","Нет позиции: GPS или телефон"),256,small),fix?dim:warn,small);
 panel(8,74,304,42,card,8);
 String counts=count(wardrive::points(),"point","points","точка","точки","точек");if(wardrive::settings.nets||wardrive::nets())counts+=" · Wi-Fi/BLE "+String(wardrive::nets());
 text(18,90,fit(counts,288,small),ink,small);
 const auto& r=wardrive::last();String last=wardrive::pinging()?t("Ping sent, listening for repeaters...","Пинг отправлен, слушаю ретрансляторы..."):!r.done?t("No pings yet: P sends one","Пингов пока нет: P отправит пинг"):
  r.count?t("Last ping: ","Пинг: ")+count(r.count,"repeater","repeaters","ретранслятор","ретранслятора","ретрансляторов")+", "+hashText(r.hash,r.size)+" "+snrText(r.snr)+" · "+ago(millis()-r.at):t("Last ping: no repeater heard it","Пинг: ни один ретранслятор не ответил")+String(" · ")+ago(millis()-r.at);
 text(18,107,fit(last,MM_MOTION?272:288,small),wardrive::pinging()?accent:r.done&&!r.count?bad:dim,small);if(wardrive::pinging())spinner(298,103,5,accent,card);
 const wardrive::Repeater* list;unsigned n=wardrive::repeaters(list),order[24];for(unsigned i=0;i<n;i++)order[i]=i;
 std::sort(order,order+n,[&](unsigned a,unsigned b){unsigned x=list[a].echoes*4+list[a].rx,y=list[b].echoes*4+list[b].rx;return x!=y?x>y:list[a].snr>list[b].snr;});
 if(!n)textCenter(160,150,on?t("No repeaters heard yet","Ретрансляторов пока не слышно"):t("OK starts listening and pings","OK: начать приём и пинги"),faint,small);
 for(unsigned i=0;i<n&&i<5;i++){auto& e=list[order[i]];int y=132+i*17;
  text(18,y,hashText(e.hash,e.size),ink,bold);text(80,y,snrText(e.snr),snrColor(e.snr),small);
  text(150,y,t("rx ","приём ")+String(e.rx)+t(" · echo "," · эхо ")+String(e.echoes),dim,small);textRight(306,y,ago(millis()-e.at),faint,small);}
 footer({{"OK",on?t("Stop","Стоп"):t("Start","Старт")},{"P",t("Ping","Пинг")},{"N","Wi-Fi/BLE"},{"BACK",t("Back","Назад")}});
}
// OK starts (listening and pings) or stops; P pings now; N switches the Wi-Fi/BLE log.
bool wardriveKey(int key){
 StaticJsonDocument<128>d;d["action"]="settings";
 if(key==Enter){if(wardrive::running()){d["action"]="stop";}else{d["passive"]=true;d["ping"]=true;}String r=wardrive::command(d.as<JsonObjectConst>());if(r.startsWith("ERR"))notice(r,bad);else notice(wardrive::running()?t("Wardrive on","Вардрайв включён"):t("Wardrive off","Вардрайв выключен"),wardrive::running()?ok:dim);return true;}
 if(key=='p'||key=='P'){int32_t lat,lon;bool phone;notice(wardrive::ping()?t("Ping queued","Пинг в очереди"):!wardrive::position(lat,lon,phone)?t("No position yet","Позиции пока нет"):t("Wait: a ping is under way","Подождите: пинг уже идёт"),wardrive::pinging()?accent:warn);return true;}
 if(key=='n'||key=='N'){d["nets"]=!wardrive::settings.nets;String r=wardrive::command(d.as<JsonObjectConst>());notice(r.startsWith("ERR")?r:"Wi-Fi/BLE: "+flag(wardrive::settings.nets),r.startsWith("ERR")?bad:ok);return true;}
 return false;
}
#endif
String quickName(uint64_t id){if(auto* c=meshRadio.channel(id))return c->name;if(const Peer* p=meshRadio.findContact(id))return p->name;return t("Choose recipient","Выберите получателя");}
void drawQuick(){unsigned n=quickTargets?quickSend::targetCount():quickSend::Count+1;selected=constrain(selected,0,max(0,int(n)-1));
 if(quickTargets){
  text(12,44,fit(t("Choose recipient","Выберите получателя"),296,bold),accent,bold);int first=max(0,selected-5);
  for(unsigned i=first;i<n&&i<unsigned(first+6);i++){int y=52+(i-first)*26;listRow(y,24,int(i)==selected);target(8,y,304,24,i);text(18,y+17,fit(quickName(quickSend::target(i)),284),int(i)==selected?ink:dim);}
  scrollbar(first,6,n,52,156);
 }else{
  bool focus=selected==0;target(8,28,304,40,0);panel(8,28,304,40,focus?cardHi:card,7);if(focus){ring(8,28,304,40,7);focusCard(8,28,304,40,7);}
  text(18,42,fit(t("Choose recipient","Выберите получателя"),260,small),dim,small);
  text(18,59,fit(quickName(quickReplyTo?quickReplyTo:quickSend::state.to),260,bold),accent,bold);tri(299,49,1,4,accent);
  int first=max(1,selected-4);
  for(unsigned i=first;i<n&&i<unsigned(first+5);i++){int y=75+(i-first)*26;listRow(y,24,int(i)==selected);target(8,y,304,24,i);text(18,y+17,fit(String(quickSend::state.text[i-1]),284),int(i)==selected?ink:dim);}
  scrollbar(first-1,5,quickSend::Count,75,130);
 }
 footer({{"^v",t("choose","выбор")},{"OK",quickTargets||selected==0?t("select","выбрать"):t("send","слать")},{"BACK",t("exit","выход")}});
}
bool quickKey(int key){unsigned n=quickTargets?quickSend::targetCount():quickSend::Count+1;if(key==KeyBack){if(quickTargets){quickTargets=false;selected=0;}else{quickReplyTo=0;change(Home,true);}return true;}if(key==KeyUp||key==KeyDown){if(n)selected=(selected+(key==KeyUp?int(n)-1:1))%n;return true;}if(key==Enter){if(quickTargets){if(!n)return true;StaticJsonDocument<128>d;d["action"]="target";d["to"]=meshRadio.idText(quickSend::target(selected%n));String r=quickSend::command(d.as<JsonObjectConst>());notice(r,r.startsWith("OK")?ok:bad);if(r.startsWith("OK")){quickTargets=false;quickReplyTo=0;selected=1;}}else if(selected==0){quickTargets=true;selected=0;}else{String r=quickSend::send(selected-1,quickReplyTo);notice(r,r.startsWith("OK")?ok:bad);}return true;}return true;}
void drawEditor(){
 int rows=settingRows(),first=max(0,selected-6);bool changed=draftChanged();
 for(int i=first;i<rows&&i<first+7;i++){
  int y=25+(i-first)*23;bool focus=selected==i;target(8,y,304,21,i);
  if(i==rows-1){panel(8,y,304,21,changed?(focus?accent:rgb(0x14524b)):card,6);if(focus&&!changed)ring(8,y,304,21,6,line);textCenter(160,y+15,changed?t("Save changes","Сохранить изменения"):t("No changes","Нет изменений"),changed?(focus?bg:ink):dim,bold);continue;}
  listRow(y,21,focus);String value=settingValue(draft,i);bool diff=value!=settingValue(config,i);
  if(diff)g().fillCircle(17,y+10,2,accent);text(24,y+15,settingName(i),focus?ink:dim);
  if(focus&&!(page==Display&&i==0)&&!(page==Radio&&(i==RowFind||i==RowPrev||i==RowNet))){int w=measure(value,bold);tri(300,y+10,1,4,accent);text(292-w,y+15,value,accent,bold);tri(284-w,y+10,3,4,accent);}
  else textRight((page==Display&&i==0)||(page==Radio&&(i==RowFind||i==RowPrev||i==RowNet))?306:300,y+15,fit(value,150),diff?accent:ink,focus?bold:body);
  if(page==Radio&&((i==RowFind&&regions::searching())||(i==RowNet&&netfind::running())))spinner(306-measure(fit(value,150),focus?bold:body)-11,y+10,5,accent,focus?cardHi:bg); // still listening
 }
 scrollbar(first,7,rows,25,160);text(10,207,fit(settingHint(selected),300,small),faint,small);
 if(page==Display&&selected==0)footer({{"OK",t("Edit name","Изменить имя")},{"^v",t("Select","Выбор")},{"BACK",t("Cancel","Отмена")}});
 else if(page==Radio&&selected==RowPrev)footer({{"OK",config.trial.set()?t("Keep","Оставить"):t("Return","Вернуть")},{"^v",t("Select","Выбор")},{"BACK",t("Cancel","Отмена")}});
 else if(page==Radio&&selected==RowNet){auto& s=netfind::state;footer({{"OK",netfind::running()?t("Stop","Стоп"):s.phase==netfind::State::Done&&s.best!=255?t("Test","Тест"):t("Search","Искать")},{"<>",t("All","Все")},{"BACK",t("Cancel","Отмена")}});}
 else if(page==Radio&&selected==RowFind)footer({{"OK",t("Search","Искать")},{"^v",t("Select","Выбор")},{"BACK",t("Cancel","Отмена")}});
 else if(page==Radio&&selected==RowRegion)footer({{"<>",t("Found","Найденные")},{"OK",t("Type","Ввести")},{"BACK",t("Cancel","Отмена")}});
 else footer({{"<>",t("Change","Изменить")},{"OK",selected==rows-1?t("Save","Сохранить"):t("Next value","Дальше")},{"BACK",t("Cancel","Отмена")}});
}
void toggle(int x,int y,bool on){panel(x,y,30,16,on?accent:line,8);g().fillCircle(on?x+22:x+8,y+8,6,on?bg:dim);}
void drawNetwork(){
 auto& d=g();bool wifi=portalActive(),ble=bleActive(),web=internet.enabled;int y=25;
 auto cardAt=[&](int i,int h,Icon ic,const String& name,const String& state,bool on){bool focus=selected==i;target(8,y,304,h,i);panel(8,y,304,h,focus?cardHi:card,8);if(focus){ring(8,y,304,h,8);focusCard(8,y,304,h,8);}d.fillRoundRect(16,y+7,24,24,6,bg);icon(ic,28,y+19,7,on?info:faint,bg);text(48,y+17,name,ink,bold);text(48,y+30,fit(state,MM_MOTION?204:220,small),dim,small);};
 int wh=wifi?56:38;cardAt(0,wh,IcWifi,t("Wi-Fi access point","Точка доступа Wi-Fi"),wifi?"192.168.4.1 · "+String(t("Web chat and map upload","Веб-чат и загрузка карт")):t("Off","Выключена"),wifi);toggle(274,y+11,wifi);
 // The network and its password, whole, as on the home network card below (the address is in the line above).
 if(wifi){text(48,y+48,"MM-"+meshRadio.idText(meshRadio.nodeId).substring(6),accent,bold);int pw=measure(portalPassword(),bold);textRight(302,y+48,portalPassword(),ink,bold);icon(IcKey,291-pw,y+44,6,dim,selected==0?cardHi:card);}
 // On the home network the device page answers at the client's address, with the same password.
 y+=wh+6;int ih=internet.online()?56:38;cardAt(1,ih,IcWifi,t("Internet over Wi-Fi","Интернет по Wi-Fi"),internet.stateText(),internet.online());toggle(274,y+11,web);
 if(internet.state==Internet::Connecting||internet.state==Internet::Scanning)spinner(258,y+19,5,info,selected==1?cardHi:card);
 if(internet.online()){text(48,y+48,"http://"+internet.address(),accent,bold);int pw=measure(portalPassword(),bold);textRight(302,y+48,portalPassword(),ink,bold);icon(IcKey,291-pw,y+44,6,dim,selected==1?cardHi:card);} // the password, whole
 y+=ih+6;cardAt(2,38,IcBle,"Bluetooth LE",ble?bleName():t("Off","Выключен"),ble);toggle(274,y+11,ble);
 if(ble)textRight(266,y+17,"PIN "+String(blePin()),accent,bold);
 y+=44;if(y+38<=216)cardAt(3,38,IcKey,t("MeshCore identity","Ключ MeshCore"),meshRadio.publicKeyText().substring(0,24)+"...",true);
 footer({{"OK",selected==1?t("Networks","Сети"):t("Toggle","Переключить")},{"^v",t("Select","Выбор")},{"BACK",t("Back","Назад")}});
}
// Internet over Wi-Fi: the client switch, networks in range, then saved networks out of range.
String pendingSsid;
struct NetRow{String ssid;int rssi;bool open,saved,visible;};
unsigned netRows(NetRow* rows,unsigned max){
 unsigned n=0;for(unsigned i=0;i<internet.seenCount&&n<max;i++){auto& v=internet.seen[i];rows[n++]={v.ssid,v.rssi,v.open,v.saved,true};}
 for(unsigned i=0;i<Internet::MaxSaved&&n<max;i++){String name=internet.savedName(i);if(!name.length())continue;bool seen=false;for(unsigned k=0;k<internet.seenCount;k++)if(name==internet.seen[k].ssid)seen=true;if(!seen)rows[n++]={name,-127,false,true,false};}
 return n;
}
// Internet errors come in English from Internet.cpp (also shown over USB).
String netError(){String e=internet.error;if(config.lang==LangEn)return e;
 const char* map[][2]={{"Wrong password or refused: ","Неверный пароль или отказ: "},{"No answer from ","Нет ответа от "},{"No saved network in range","Сохранённых сетей рядом нет"},{"Connection lost","Связь с сетью потеряна"},
  {"Wi-Fi scan failed","Сбой поиска сетей"},{"Wi-Fi scan timed out","Поиск сетей не завершился"},{"Clock not set","Часы не установлены"},{"SSID 1-32 bytes, password empty or 8-63","Имя 1-32 байта, пароль пустой или 8-63"},
  {"Tile is not 256 or 512 px","Тайл не 256/512 пикселей"},{"Not a PNG image","Сервер вернул не PNG"},{"No location","Положение по IP не найдено"},{"SD full: web tiles not cached","SD заполнена: тайлы не сохраняются"}};
 for(auto& m:map)if(e.startsWith(m[0]))return String(trPair(m[0],m[1]))+e.substring(strlen(m[0]));return e;}
unsigned netCount(){NetRow rows[Internet::MaxSeen+Internet::MaxSaved];return netRows(rows,Internet::MaxSeen+Internet::MaxSaved);}
uint32_t netScanAt=0;
void netListEnter(){
 if(selected==0){internet.setEnabled(!internet.enabled);notice(internet.enabled?t("Wi-Fi client on","Wi-Fi-клиент включён"):t("Wi-Fi client off","Wi-Fi-клиент выключен"),internet.enabled?ok:dim);return;}
 NetRow rows[Internet::MaxSeen+Internet::MaxSaved];unsigned total=netRows(rows,Internet::MaxSeen+Internet::MaxSaved);if(unsigned(selected-1)>=total)return;auto& r=rows[selected-1];
 if(r.saved||r.open){if(!r.saved&&!internet.save(r.ssid,"")){notice(netError(),bad);return;}internet.connectTo(r.ssid);notice(t("Connecting to ","Подключение к ")+r.ssid);return;}
 pendingSsid=r.ssid;edit="";editing=true;
}
void netListErase(){
 NetRow rows[Internet::MaxSeen+Internet::MaxSaved];unsigned total=netRows(rows,Internet::MaxSeen+Internet::MaxSaved);
 if(selected>0&&unsigned(selected-1)<total&&rows[selected-1].saved){String name=rows[selected-1].ssid;if(internet.forget(name))notice(t("Forgotten: ","Забыта: ")+name,dim);selected=min(selected,int(netCount()));return;}
 internet.rescan();notice(t("Searching...","Поиск сетей..."),dim);
}
void drawNetList(){
 auto& d=g();bool focus=selected==0;target(8,25,304,40,0);panel(8,25,304,40,focus?cardHi:card,8);if(focus){ring(8,25,304,40,8);focusCard(8,25,304,40,8);}
 d.fillRoundRect(16,33,24,24,6,bg);icon(IcWifi,28,45,7,internet.online()?ok:internet.enabled?info:faint,bg);
 // The last failure (wrong password, no answer) stays visible until the next attempt starts.
 bool failed=internet.enabled&&!internet.online()&&internet.error.length()&&internet.state!=Internet::Connecting&&internet.state!=Internet::Scanning;
 text(48,42,t("Wi-Fi client","Wi-Fi-клиент"),ink,bold);text(48,56,fit(failed?netError():internet.stateText(),MM_MOTION?200:220,small),internet.online()?ok:failed?warn:dim,small);toggle(274,37,internet.enabled);
 if(internet.state==Internet::Connecting||internet.state==Internet::Scanning)spinner(258,45,5,info,focus?cardHi:card);
 NetRow rows[Internet::MaxSeen+Internet::MaxSaved];unsigned total=netRows(rows,Internet::MaxSeen+Internet::MaxSaved);
 if(!internet.enabled)textCenter(160,120,t("Turn the client on to find networks","Включите клиент, чтобы найти сети"),dim);
 else if(!total)textCenter(160,120,internet.state==Internet::Paused?internet.stateText():t("Searching for networks...","Поиск сетей..."),dim);
 int first=max(0,selected-1-5);
 for(unsigned i=first;i<total&&i<unsigned(first+6);i++){int y=70+(i-first)*24;auto& r=rows[i];bool f=selected==int(i)+1;listRow(y,22,f);target(8,y,304,22,i+1);
  bool current=internet.online()&&internet.ssid==r.ssid;
  if(r.visible)bars(18,y+16,r.rssi>=-55?4:r.rssi>=-67?3:r.rssi>=-78?2:1,current?ok:f?ink:dim);else text(18,y+15,"--",faint,small);
  text(40,y+15,fit(r.ssid,150),current?ok:ink,f?bold:body);
  String tag=current?t("connected","подключено"):r.saved?(r.visible?t("saved","сохранена"):t("saved, away","сохр., не рядом")):r.open?t("open","открытая"):"";
  if(!r.open&&!current)icon(IcLock,297,y+11,6,dim);
  if(tag.length())textRight(286,y+15,tag,current?ok:r.saved?accent:dim,small);}
 scrollbar(first,6,total,70,144);
 bool saved=selected>0&&unsigned(selected-1)<total&&rows[selected-1].saved;
 footer({{"OK",selected==0?t("On/off","Вкл/выкл"):t("Connect","Подключить")},{"DEL",saved?t("Forget","Забыть"):t("Rescan","Обновить")},{"BACK",t("Back","Назад")}});
}
String keyName(uint32_t k){
#if defined(MM_BOARD_M9)
 if(k==KeyAt)return t("Notifications","Уведомления");
#endif
 switch(k){case 0:return "-";case KeyMsg:return "MSG";case KeyHome:return "HOME";case KeyAt:return t("@ (input language)","@ (язык ввода)");case KeyAdv:return "ADV";case 0x87:return t("hold ADV (GPS)","удерж. ADV (GPS)");case KeyMap:return "MAP";case KeyBack:return "BACK";case KeyMic:return hardware.keyboardAt==0x6d?t("Lock","Блок"):"MIC";case KeySet:return "CTRL";case KeyHold:return t("hold OK","удерж. OK");case KeyLeft:return t("Left","Влево");case KeyUp:return t("Up","Вверх");case KeyDown:return t("Down","Вниз");case KeyRight:return t("Right","Вправо");case Enter:return "OK";case Erase:return "DEL";case ' ':return t("space","пробел");}
 char b[16];if(k>32&&k<127)snprintf(b,sizeof b,"'%c'",char(k));else snprintf(b,sizeof b,"0x%02X",unsigned(k));return b;
}
#if defined(MM_M9_PANEL_LAB)
#include "UiM9Lab.inc"
#endif
#if defined(MM_BOARD_M9)
#include "UiM9SdLab.inc"
#include "UiM9Speed.inc"
#include "UiM9Advanced.inc"
#include "UiM9Home.inc"
#endif
void drawDiagnostics(){
 const char* names[]={"LoRa",nullptr,"SD","LittleFS","RTC","GPS / NMEA",nullptr,"IMU"};String label[8];for(int i=0;i<8;i++)label[i]=names[i]?String(names[i]):i==1?t("Keyboard","Клавиатура"):t("Compass","Компас");
 bool state[8];moduleStates(state);
 for(int i=0;i<8;i++){int x=8+(i%2)*154,y=25+(i/2)*22;panel(x,y,150,19,card,5);if(state[i]||!monoUi)g().fillCircle(x+11,y+9,4,state[i]?ok:bad);else{g().drawCircle(x+11,y+9,4,bad);g().drawCircle(x+11,y+9,3,bad);}/* mono: a failed module is a hollow dot */text(x+21,y+14,label[i],ink);textRight(x+144,y+14,state[i]?"OK":t("n/a","нет"),state[i]?ok:bad,small);}
 panel(8,116,304,74,card,8);uint32_t up=millis()/1000;char uptime[16];snprintf(uptime,sizeof uptime,"%lu:%02lu:%02lu",(unsigned long)(up/3600),(unsigned long)(up/60%60),(unsigned long)(up%60));
 String cells[][2]={{"RX",String(meshRadio.rxCount)},{"TX",String(meshRadio.txCount)},{t("Relayed","Переслано"),String(meshRadio.relayed)},{t("Rejected","Отклонено"),String(meshRadio.rejected)},
  {"RSSI",String(int(meshRadio.lastRssi))+" dBm"},{"SNR",String(meshRadio.lastSnr,1)+" dB"},{"RAM",String(ESP.getFreeHeap()/1024)+" K"},{t("Uptime","Работа"),uptime}};
 for(int i=0;i<8;i++){int x=16+(i%4)*75,y=134+(i/4)*32;text(x,y,cells[i][0],dim,small);text(x,y+15,cells[i][1],ink,bold);}
 text(10,207,t("Boot ","Загрузка ")+String(config.bootCounter)+t(" · last key: "," · последняя клавиша: ")+keyName(hardware.lastKey),faint,small);
 footer({
 {"OK",hardware.fsOk?t("Crypto test + sound","Тест шифрования и звука"):t("Create storage...","Создать хранилище...")},{"BACK",t("Back","Назад")}});
}
void drawHelp(){
#if defined(MM_BOARD_TDECK)
 Hint keys[]={{tr("Ball, swipe","Шар, свайп"),t("Move: menu, lists, map","Перемещение: меню, списки, карта")},{tr("Click","Нажатие"),t("Open / send","Открыть / отправить")},{tr("Hold ball","Удерж. шар"),t("Unlock; in chat: Russian layout","Вход; в чате: русская раскладка")},
  {tr("Tap","Касание"),t("Open; hints below are keys; title: back","Открыть; кнопки внизу; заголовок - назад")},{"DEL",t("Delete; with no text: back","Удалить; без текста: назад")},{tr("2x space","2×пробел"),t("in text: switch RU/EN","в тексте: RU/EN")},
  {"L",t("Map: saved maps","Карта: список карт")},{"+ -",t("Map zoom","Масштаб карты")},{"P",t("Nodes: show on map","Узлы: показать на карте")},{"HOME",t("Menu: DEL until the tiles","Меню: DEL до плиток")}};
#elif defined(MM_BOARD_T5)
 Hint keys[]={{tr("Swipe","Свайп"),t("Move: menu, lists, map","Перемещение: меню, списки, карта")},{tr("Tap","Касание"),t("Open; hints below are keys; title: back","Открыть; кнопки внизу; заголовок - назад")},
  {tr("Hold","Удержание"),t("Unlock the screen","Вход с экрана блокировки")},{"DEL",t("Delete; with no text: back","Удалить; без текста: назад")},{"RU/EN",t("Keyboard key: input language","Клавиша клавиатуры: язык ввода")},
  {"LOCK",t("Lock the screen","Заблокировать экран")}};
#else
 Hint keys[]={{"MSG",t("Chats","Чаты")},{"MAP",t("Map · P snaps to nodes · M for tools","Карта · P выбор узлов · M инструменты")},{"HOME",t("Menu","Главное меню")},{"BACK",t("Previous screen","Предыдущий экран")},{"CTRL",t("Settings","Настройки")},
  {"ADV",t("Announce this node; hold: GPS on/off","Объявить узел; удерж.: GPS вкл/выкл")},{"@",t("function key, not Sym+@: RU/EN in chat","функц. клавиша (не Sym+@): RU/EN в чате")},{"MIC",t("Lock screen (there is no microphone)","Блокировка (микрофона нет)")},
  {"OK",t("Open / send; twice or hold: unlock","Открыть / отправить; дважды или удерж.: вход")},{tr("2x space","2×пробел"),t("in text: switch RU/EN; Right: capital","в тексте: RU/EN; -> : заглавная")}};
#endif
#if !defined(MM_TOUCH_UI)
#if defined(MM_BOARD_M9)
 keys[6].action=t("Notifications","Уведомления");
#else
 keys[6].action=t("Module health","Состояние модулей")+" / RU/EN";
#endif
 if(hardware.keyboardAt==0x6d)keys[7].action=t("Lock the screen","Заблокировать экран");
#endif
 for(int i=0;i<int(sizeof keys/sizeof *keys);i++){int y=24+i*19;int kw=max(30,measure(keys[i].key,small)+10);g().fillRoundRect(10,y,kw,15,3,line);
#if !defined(MM_TOUCH_UI)
  if(!m9Legend(keys[i].key,10+kw/2,y+7,true))
#endif
   textCenter(10+kw/2,y+11,keys[i].key,ink,small);
  int left=max(50,kw+16);text(left,y+12,fit(keys[i].action,316-left),i%2?dim:ink);}
#if defined(MM_BOARD_T5)
 footer({{"BACK",t("Settings","Настройки")}});
#else
 footer({{"OK",t("Russian layout","Русская раскладка")},{"BACK",t("Settings","Настройки")}});
#endif
}
void drawLayoutHelp();
const ChessMatch* lockChess();void drawLockChess(int y);void drawLockPet(int y);const Duel* lockDuel();void drawLockDuel(int y);void duelEnter(Duel* m);
// The game card of the locked screen: 1 chess, 2 checkers or sea battle (the latest change of the two), 0 none.
int lockGame(){const ChessMatch* c=lockChess();const Duel* d=lockDuel();if(c&&d)return int32_t(d->changedAt-c->changedAt)>0?2:1;return c?1:d?2:0;}
void drawLocked(){
 unsigned n=unreadTotal();int game=lockGame();bool chess=game!=0;int top=chess?(n?-30:-20):0; // a game card moves the clock up
 textCenter(160,106+top,clockText(),ink,digits);textCenter(160,130+top,dateText(),dim);
 int y=144+top;if(chess){if(game==1)drawLockChess(y);else drawLockDuel(y);y+=46;}
 if(n){const ChatMessage* last=nullptr;for(int i=meshRadio.historyCount-1;i>=0;i--)if(!meshRadio.history[i].outgoing){last=&meshRadio.history[i];break;}
  panel(40,y,240,40,card,8);icon(IcMail,62,y+20,9,warn,card);text(80,y+16,count(n,"new message","new messages","новое сообщение","новых сообщения","новых сообщений"),ink,bold);
  if(!config.lockDetails)text(80,y+32,t("Unlock to read","Разблокируйте, чтобы прочитать"),dim,small);else if(last)text(80,y+32,fit(t("Last from ","Последнее от ")+String(last->name),190,small),dim,small);}
 else if(!chess&&creature.alive()&&creature.s.stage!=pet::Egg)drawLockPet(140);
 else if(!chess)textCenter(160,166,meshRadio.ready?(config.role==RoleRepeater?t("The repeater keeps relaying","Репитер продолжает пересылку"):config.role==RoleRoom?t("The room keeps serving members","Комната продолжает работать"):t("Radio and GPS keep working","Радио и GPS продолжают работать")):t("Radio error","Ошибка радио"),meshRadio.ready?faint:bad,small);
 icon(IcLock,160,chess&&n?210:200,chess&&n?6:7,dim);
#if !defined(MM_TOUCH_UI)
 footer({{"OK",chess?t("Twice or hold: the game","Дважды или удерж.: партия"):t("Twice or hold: unlock","Дважды или удерж.: вход")}});
#else
 footer({{"OK",chess?t("Twice or hold: the game","Дважды или удерж.: партия"):t("Twice or hold: unlock","Дважды или удерж.: вход")},{LockKey,t("Lock","Блок")}});
#endif
}
#include "UiServer.inc"
#include "UiChannels.inc"
#include "UiRemote.inc"
String editingTitle(){if(page==Map)return t("Name","Название");
#if defined(MM_BOARD_M9)
 if(page==WardriveView)return wdui::editTitle();
#endif
 bool key=page==Network,pass=page==NetList||page==ServerHome;return key?t("Network key · 64 hex","Ключ сети · 64 hex"):page==ChannelAdd?channelEditTitle():page==ChessTourNew?String(t("Tournament name","Название турнира")):page==PetView?String(t("Pet name","Имя питомца")):page==PeopleView?String(t("Counter name","Имя счётчика")):page==DiceView?diceEditTitle():page==ServerHome?serverEditTitle():page==Remote?remoteEditTitle():page==Radio?String(t("Region","Регион")):page==ChannelInfo?String(t("Region of the channel","Регион канала")):pass?fit(t("Wi-Fi password: ","Пароль Wi-Fi: ")+pendingSsid,268,bold):t("Device name","Имя устройства");}
void drawEditing(){
 targetCount=hintCount=0; // the page under the dialog does not take taps
 uint16_t* px=g().getBuffer();for(int i=0;i<320*240;i++)px[i]=(px[i]>>1)&0x7bef; // dim the page under the dialog
#if MM_MOTION
 mo::dialogAt(12,60,296,122,10);
#endif
 bool key=page==Network,pass=page==NetList||page==ServerHome;panel(12,60,296,122,cardHi,10);g().drawRoundRect(12,60,296,122,10,line);
 text(26,82,editingTitle(),ink,bold);
 panel(24,92,272,52,bg,6);g().drawRoundRect(24,92,272,52,6,accent);String rows[10];unsigned n=wrap(edit,rows,10,258),first=n>3?n-3:0;int cx=32;for(unsigned i=first;i<n;i++)cx=text(32,108+(i-first)*15,rows[i],ink);g().fillRect(cx+1,98+max(0,int(n-first)-1)*15,2,12,accent); // a long text shows its end, where the cursor is
 textRight(294,160,String(edit.length())+"/"+String(key?64:page==Radio||page==ChannelInfo?int(regions::NameBytes):page==ChannelAdd?channelEditLimit():page==ServerHome?serverEditLimit():page==Remote?remoteEditLimit():pass?63:page==ChessTourNew?32:page==PetView?15:page==DiceView?diceEditLimit():page==PeopleView?int(people::NameBytes):
#if defined(MM_BOARD_M9)
  page==WardriveView?int(wdui::editLimit()):
#endif
  24)+t(" bytes"," байт"),faint,small);if(page==DiceView){text(26,160,diceEditHint(),faint,small);if(!diceEditRaw())textRight(294,175,keyboardRussian?"RU":"EN",accent,small);}else if(page==ChannelAdd){text(26,160,fit(channelEditHint(),230,small),faint,small);if(!channelEditRaw())textRight(294,175,keyboardRussian?"RU":"EN",accent,small);}else if(page==Remote){text(26,160,remoteEdit==EditPassword?t("Saved after a successful login","Сохраняется после удачного входа"):t("As in the MeshCore app: ver, get name, neighbors...","Как в приложении MeshCore: ver, get name, neighbors..."),faint,small);}else if(page==ServerHome){text(26,160,serverEditHint(),faint,small);if(serverPostEdit())textRight(294,175,keyboardRussian?"RU":"EN",accent,small);}else if(page==Radio||page==ChannelInfo){text(26,160,page==Radio?t("As on repeaters: msk, sao...; empty: none","Как на репитерах: msk, sao...; пусто - нет"):t("As on repeaters: msk, sao...; empty: default","Как на репитерах: msk, sao...; пусто - по умолчанию"),faint,small);}
 else if(pass)text(26,160,t("8-63 characters; -> after a letter: capital","8-63 символа; -> после буквы: заглавная"),faint,small);else if(!key)text(26,160,keyboardRussian?"RU":"EN",accent,small);
 text(26,175,page==DiceView?diceEditOk():page==ChannelAdd?channelEditOk():page==Remote?(remoteEdit==EditPassword?t("OK: log in   BACK: cancel","OK: войти   BACK: отменить"):t("OK: send   BACK: cancel","OK: отправить   BACK: отменить")):serverPostEdit()?t("OK: post   BACK: cancel","OK: отправить   BACK: отменить"):t("OK: save   BACK: cancel","OK: сохранить   BACK: отменить"),dim,small);
}
#include "UiSolitaire.inc"
#include "UiChess.inc"
#include "UiDuel.inc"
#include "UiTour.inc"
#include "UiPet.inc"
#include "UiDice.inc"
#include "UiTally.inc"
String tourTitle(){return tourOpen&&tourOpen->state!=tour::Free?String(tourOpen->name):t("Tournament","Турнир");}
String chessTitle(){return chessOpen&&chessOpen->state!=ChessMatch::Free?t("Chess · ","Шахматы · ")+chessOpen->name:t("Chess","Шахматы");}
// T5: what the compositor shows around the canvas. A text field (an edited value or the chat composer) brings the
// keyboard and a window over the field; the keyboard's language is keyboardRussian (NVS "kb_ru").
// The edited field takes ASCII as typed (keys, passwords, regions, server commands): no phonetic Russian, and on the T5
// the touch keyboard is held on EN for it (t5View) and non-ASCII text is refused (uiInsertText).
static bool rawField(){return page==Network||page==NetList||page==Remote||page==Radio||page==ChannelInfo||(page==DiceView&&diceEditRaw())||(page==ServerHome&&!serverPostEdit())||(page==ChannelAdd&&channelEditRaw());}
// A Latin-only field (rawField: keys, Wi-Fi password, regions, commands) holds the keyboard on EN while it is open;
// keyboardRussian (the user's choice, NVS) is left alone, so the next text field gets it back.
#if defined(MM_BOARD_T5)
static bool t5LatinOnly(){return editing&&rawField();}
#endif
void t5View(){
#if defined(MM_BOARD_T5)
 auto& v=t5screen::view;auto& kb=t5screen::keyboard();bool text=!locked&&!layoutHelp&&!powerOffPending()&&(editing||page==Chat);int field=text?int(page)*2+editing:-1;
 if(field!=kbField){kbField=field;kbHidden=!alternative&&!editing;kb.reset();caret=-1;}
 bool latin=text&&t5LatinOnly(),ru=latin?false:keyboardRussian;
 if(kb.russian()!=ru)kb.setRussian(ru);
 v.rotate=config.rotate180;v.textPage=text;v.keyboard=text&&!kbHidden;v.portrait=v.keyboard?kbPortrait:uiPortrait;v.focusBottom=editing?182:218;v.russian=ru;v.langLocked=latin;
#endif
}
#include "UiSpectrum.inc"
// The byte limit of the edited field (UTF-8 bytes, as the receiver of each value checks).
static unsigned editLimit(){
#if defined(MM_BOARD_M9)
 if(page==WardriveView)return wdui::editLimit();
#endif
 return page==Map?16u: page==Network?64u:page==Radio||page==ChannelInfo?regions::NameBytes:page==NetList?63u:page==ServerHome?serverEditLimit():page==Remote?remoteEditLimit():page==ChannelAdd?channelEditLimit():page==ChessTourNew?32u:page==PetView?15u:page==DiceView?diceEditLimit():page==PeopleView?people::NameBytes:24u;}
#include "UiPackets.inc"
#if defined(MM_BOARD_T5)
#include "UiT5.inc"
#elif defined(MM_BOARD_M9)
#include "UiM9Field.inc"
#include "UiM9WardriveShare.inc"
#include "UiM9Wardrive.inc"
#include "UiM9Notifications.inc"
#endif
#if defined(MM_BOARD_M9)
String keyboard(int key);bool toggleLastCase(String&);void toggleLanguage();bool spaceSwitch(String&,int);
#include "UiM9Files.inc"
#include "UiM9Profile.inc"
#if defined(MM_M9_PANEL_LAB)
#include "UiM9Idle.inc"
#endif
#endif
void draw(){
#if defined(MM_BOARD_M9)
 if(shade::slideFrame()||shade::quickFrame())return;
#endif
 auto& c=g();
#if defined(MM_BOARD_M9)
 if(!locked&&!wakeOnly&&!farewell&&!powerOffPending()&&shade::cached()){
  targetCount=hintCount=0;spinnerShown=false;mo::frameBegin();
  if(shade::reuseStatus())memcpy(c.getBuffer(),shade::under,shade::Top*shade::W*2);else statusBar();
  mo::final=true;shade::draw();if(shade::slideFrame())return;drawToast();motionPresent();return;
 }
#endif
 c.fillScreen(bg);targetCount=hintCount=0;spinnerShown=false;
#if MM_MOTION
 mo::frameBegin();mo::final=farewell||powerOffPending();
#endif
#if defined(MM_BOARD_T5)
 touchCount=0;
 auto& v=t5screen::view;v.natW=0;v.grayFrame=false;
 v.native=(alternative&&page!=Gazette)||powerOffPending()?nullptr:paperui::render;
 v.shared=!paperui::direct();
 if(v.native&&!v.shared){t5View();hardware.flush();if(page==Chat&&!locked&&!wakeOnly&&!chatOffset)markRead();return;}
#endif
 if(powerOffPending()){drawOff();t5View();
#if MM_MOTION
 motionPresent();
#else
 hardware.flush();
#endif
 return;}
 if(locked)drawLocked();
 else switch(page){
#if defined(MM_BOARD_T5)
 case Gazette:break; // rendered natively above, including from the alternative launcher
#elif defined(MM_BOARD_M9)
 case Gazette:field::paperDraw();break;
 case TonesView:tonesui::draw();break;
 case EnergyView:energy::draw();break;
 case AdvancedView:advanced::draw();break;
 case FilesView:filesui::draw();break;
 case ProfileView:case ContactQr:myProfile::draw();break;
 case TraceView:field::traceui::draw();break;
#endif
 case Home:drawHome();break;case Threads:drawThreads();break;case Chat:drawChat();break;case Map:
#if defined(MM_BOARD_M9)
 field::mapDraw();
#else
 drawMap();
#endif
 break;case Library:drawLibrary();break;
 case Nodes:drawNodes();break;case Node:drawNode();break;case Sensors:drawSensors();break;case Settings:drawSettings();break;
 case Radio:case Display:drawEditor();break;case Network:drawNetwork();break;case NetList:drawNetList();break;case Diagnostics:drawDiagnostics();break;case Help:drawHelp();break;
 case PacketsView:drawPackets();break;case SpectrumView:drawSpectrum();break;case Scope:drawScope();break;case Homing:drawHoming();break;case Game:drawGame();break;case Motion:drawMotion();break;
 case ChessList:drawChessList();break;case ChessPick:drawChessPick();break;case ChessBoard:drawChessBoard();break;case ChessTour:drawTourCard();break;case ChessTourNew:drawTourNew();break;
 case RolePick:drawRolePick();break;case ServerHome:drawServer();break;case PetView:drawPet();break;case DiceView:drawDice();break;case QuickView:drawQuick();break;case PeopleView:drawTally();break;
#if defined(MM_BOARD_M9)
 case WardriveView:wdui::draw();break;
#else
 case WardriveView:drawWardrive();break;
#endif

 case ChannelAdd:drawChannelAdd();break;case ChannelInfo:drawChannelInfo();break;case Remote:drawRemote();break;
 case Folder:drawFolder();break;case CheckersList:case SeaList:drawDuelList();break;case DuelPick:drawDuelPick();break;case CheckersBoard:case SeaBoard:drawDuelGame();break;
 }
 if(page==Chat&&!locked&&!wakeOnly&&!layoutHelp&&!chatOffset
#if defined(MM_BOARD_M9)
    &&!shade::visible()
#endif
#if !defined(MM_TOUCH_UI)
    &&!inbox::browsing&&inbox::sheet==inbox::Closed&&chatScroll::position(millis())<=0
#endif
 )markRead();
 statusBar();if(editing&&!locked)drawEditing();if(layoutHelp&&!locked)drawLayoutHelp();
#if defined(MM_BOARD_M9)
 if(!locked&&!wakeOnly){
  if(shade::visible()){mo::final=true;shade::draw();if(shade::slideFrame())return;}
  else if(banner::shown){mo::final=true;banner::draw();}
 }
#endif
 drawToast();t5View();
#if MM_MOTION
 motionPresent();
#else
 hardware.flush();
#endif
}
// Russian input for Latin keycaps: phonetic, as in WadaMesh (privet -> привет). The seven letters
// without a Latin sound-alike are on 1-7 (ч щ ъ ь э ю ё). M9 Sym symbols such as @ # $ are separate
// keys, not shifted digits, so they always stay symbols; Right after a letter changes its case.
const char* const ruLower[]={"а","б","ц","д","е","ф","г","х","и","й","к","л","м","н","о","п","я","р","с","т","у","в","ш","ж","ы","з"};
const char* const ruUpper[]={"А","Б","Ц","Д","Е","Ф","Г","Х","И","Й","К","Л","М","Н","О","П","Я","Р","С","Т","У","В","Ш","Ж","Ы","З"};
const char* const ruExtra[]={"ч","щ","ъ","ь","э","ю","ё"};
String keyboard(int key){
 if(!keyboardRussian||key<=0)return String(char(key));
 if(key>='a'&&key<='z')return ruLower[key-'a'];if(key>='A'&&key<='Z')return ruUpper[key-'A'];if(key>='1'&&key<='7')return ruExtra[key-'1'];
 return String(char(key));
}
// Right after a letter toggles its case: capitals for letters typed on digit keys.
bool toggleLastCase(String& text){
 if(!text.length())return false;unsigned at=meshmesh::previousCharacter(text.c_str(),text.length()),i=at;uint32_t cp=nextCp(text,i),to=cp;
 if(cp>='a'&&cp<='z')to=cp-32;else if(cp>='A'&&cp<='Z')to=cp+32;else if(cp>=0x430&&cp<=0x44f)to=cp-0x20;else if(cp>=0x410&&cp<=0x42f)to=cp+0x20;else if(cp==0x451)to=0x401;else if(cp==0x401)to=0x451;
 if(to==cp)return false;char b[3]={};if(to<0x80)b[0]=to;else{b[0]=0xc0|to>>6;b[1]=0x80|(to&0x3f);}text.remove(at);text+=b;return true;
}
void toggleLanguage(){keyboardRussian=!keyboardRussian;Preferences p;if(p.begin("meshmesh-ui",false)){p.putBool("kb_ru",keyboardRussian);p.end();}notice(keyboardRussian?t("Input: Russian (phonetic)","Ввод: русский (фонетический)"):t("Input: English","Ввод: английский"));}
// Two spaces within 300 ms switch the input language, as on WadaMesh; the first space is removed.
bool spaceSwitch(String& text,int key){
 if(key!=' '){lastSpace=0;return false;}
 if(lastSpace&&millis()-lastSpace<300&&text.endsWith(" ")){text.remove(text.length()-1);lastSpace=0;toggleLanguage();return true;}
 lastSpace=millis();return false;
}
void drawLayoutHelp(){
 uint16_t* px=g().getBuffer();for(int i=0;i<320*240;i++)px[i]=(px[i]>>1)&0x7bef;
#if MM_MOTION
 mo::dialogAt(6,24,308,192,10);
#endif
 panel(6,24,308,192,cardHi,10);g().drawRoundRect(6,24,308,192,10,line);text(16,42,t("Russian input: phonetic","Русский ввод: фонетический"),ink,bold);
 const char* rows[]={"qwertyuiop","asdfghjkl","zxcvbnm","1234567"};
 for(int r=0;r<4;r++){int n=strlen(rows[r]),x0=160-n*29/2,y=50+r*36;for(int i=0;i<n;i++){char k=rows[r][i];int x=x0+i*29;panel(x,y,27,33,r==3?rgb(0x14524b):card,4);textCenter(x+13,y+11,String(k),dim,small);textCenter(x+13,y+28,k>='a'?ruLower[k-'a']:ruExtra[k-'1'],ink,bold);}}
 text(16,208,t("2x space: RU/EN   Shift or Right after a letter: capital","2×пробел: RU/EN   Shift или -> после буквы: заглавная"),dim,small);
}

// The network search row: stop a search, test the network found, or search (all: every profile).
void netAction(bool all){
 auto& s=netfind::state;if(config.role!=RoleNormal){notice(t("Not in this mode","Недоступно в этом режиме"),warn);return;}
 if(netfind::running()){netfind::stop();return;}
 if(!all&&s.phase==netfind::State::Done&&s.best!=255&&!config.sameRadio(s.results[s.best].radio)){String r=netfind::use(s.best);bool done=r.startsWith("OK");if(done)draft=config;
  notice(done?t("Radio test: a restart returns the saved one","Тест радио: перезапуск вернёт сохранённое"):r.startsWith("ERR radio busy")?t("Radio busy, retry","Радио занято, повторите"):r.substring(4),done?ok:bad);return;}
 if(!netfind::start(all))notice(meshRadio.busy()||regions::searching()?t("Radio busy, retry","Радио занято, повторите"):t("Radio offline","Радио недоступно"),bad);
}
void alter(int dir){if(page==Radio){switch(selected){case 0:draft.frequency=constrain(roundf((draft.frequency+dir*.001f)*1000)/1000,863.f,870.f);break;case 1:{float bw[]={62.5,125,250,500};int i=0;while(i<3&&draft.bandwidth!=bw[i])i++;draft.bandwidth=bw[(i+dir+4)%4];break;}case 2:draft.sf=constrain(int(draft.sf)+dir,7,12);break;case 3:draft.cr=constrain(int(draft.cr)+dir,5,8);break;case 4:draft.power=constrain(int(draft.power)+dir,0,MM_MAX_POWER);break;case 5:draft.hops=constrain(int(draft.hops)+dir,0,7);break;case 6:draft.relay=!draft.relay;break;case 7:draft.pathHash=constrain(int(draft.pathHash)+dir,1,3);break;case RowRegion:strlcpy(draft.region,regions::cycle(draft.region,dir,false).c_str(),sizeof draft.region);break;case RowNet:netAction(true);break;}}else switch(selected){case 1:draft.lang=langStep(draft.lang,dir);break;case 2:draft.brightness=constrain(int(draft.brightness)+dir*15,10,255);break;case 3:draft.sound=!draft.sound;break;case 4:draft.autoLock=constrain(int(draft.autoLock)+dir*30,0,600);break;case 5:draft.dimAfter=constrain(int(draft.dimAfter)+dir*10,0,600);break;case 6:draft.gps=!draft.gps;break;case 7:draft.utcOffset=constrain(int(draft.utcOffset)+dir*15,-720,840);break;case 8:draft.batteryVolts=!draft.batteryVolts;break;case 9:draft.lockDetails=!draft.lockDetails;break;case 10:draft.notifyWake=(draft.notifyWake+dir+3)%3;break;case 11:draft.notifyPopup=(draft.notifyPopup+dir+3)%3;break;
#if defined(MM_BOARD_T5)
 case 12:draft.rotate180=!draft.rotate180;break;
#elif MM_MOTION
 case 12:motionDraft=(motionDraft+dir+3)%3;break;
#endif
 }dirty=true;}
// Keep the settings JSON off uiKey's stack: the saved-map library also needs SD/JSON stack space.
void saveDraft(){DynamicJsonDocument d(4096);auto error=deserializeJson(d,configJson());if(error){notice(error.c_str(),bad);return;}if(page==Radio){d["frequency"]=draft.frequency;d["bandwidth"]=draft.bandwidth;d["sf"]=int(draft.sf);d["cr"]=int(draft.cr);d["power"]=int(draft.power);d["hops"]=int(draft.hops);d["relay"]=draft.relay;d["path_hash"]=int(draft.pathHash);d["region"]=draft.region;}else{d["name"]=draft.name;d["lang"]=langCodes[draft.lang];d.remove("russian");d["brightness"]=int(draft.brightness);d["sound"]=draft.sound;d["gps"]=draft.gps;d["auto_lock"]=int(draft.autoLock);d["dim_after"]=int(draft.dimAfter);d["utc_offset"]=int(draft.utcOffset);d["battery_volts"]=draft.batteryVolts;d["lock_details"]=draft.lockDetails;d["notify_wake"]=draft.notifyWake;d["notify_popup"]=draft.notifyPopup;
#if defined(MM_BOARD_T5)
 d["rotate180"]=draft.rotate180;
#endif
 }String reply=applySettings(d.as<JsonObjectConst>());bool saved=reply.startsWith("OK");
#if MM_MOTION
 if(saved&&page==Display&&motionDraft!=mo::mode){Preferences p;if(p.begin("meshmesh-ui",false)){p.putUChar("motion",motionDraft);p.end();}mo::mode=motionDraft;}
#endif
notice(saved?t("Settings saved","Настройки сохранены"):reply,saved?ok:bad);if(saved)change(Settings);}
// Navigation, hold ADV and the screen settings turn the GPS on and off; an open settings draft follows.
void gpsToggle(){config.gps=!config.gps;config.save();hardware.setGps(config.gps);draft.gps=config.gps;notice("GPS: "+flag(config.gps),config.gps?ok:dim);}
void playChoose(){Peer* p=focusedPeer();playMenu=false;if(!p)return;if(playSel==0){openPick(ChessPick,p->id);return;}duelKind=playSel==2?Duel::Sea:Duel::Checkers;openPick(DuelPick,p->id);}
void runNodeAction(){
 const Peer* p=cardPeer();if(!p)return;NodeAction acts[NodeActionsMax];unsigned n=nodeActions(*p,acts);NodeAction a=acts[constrain(action,0,int(n)-1)];
#if defined(MM_BOARD_M9)
 if(!visibleNodeAction.matches(Node,p->id,action,a)){
  deleteArmed=false;notice(t("Action changed · check and press OK","Действие изменилось · проверьте и нажмите OK"),warn);return;
 }
 if(a==ActRestore){deleteArmed=false;if(restoreNode(p->id))action=0;return;}
 if(a!=ActWrite&&a!=ActMap&&a!=ActForget&&a!=ActResetPath&&a!=ActDiscover&&!peerOf(p->id)){
  if(!restoreNode(p->id))return;
  p=focusedPeer();if(!p)return;
 }
#endif
 if(a!=ActForget)deleteArmed=false;
 switch(a){
#if defined(MM_BOARD_M9)
 case ActRestore:break;
#endif
 case ActWrite:recipient=p->id;chatReturn=Node;composer="";change(Chat);break;
 case ActServer:remoteAction=0;change(Remote);break;
 case ActPlay:playMenu=true;playSel=0;break;
 case ActTrace:remoteAction=0;change(Remote);
#if !defined(MM_BOARD_M9)
  if(!remote::traceTo(p->id))notice(t("Not sent: radio or route","Не отправлено: радио или маршрут"),bad);
#endif
  break;
 case ActMap:
#if defined(MM_BOARD_M9)
  field::picked=p->id;field::snap=true;field::centerOnPeer(*p);
#else
  maps.follow=false;maps.center(p->latitude,p->longitude);
#endif
  change(Map);break;
 case ActDiscover:
#if defined(MM_BOARD_M9)
  field::traceui::open(p->id);change(TraceView);
#endif
  break;
 case ActResetPath:{if(meshRadio.busy()){notice(t("Radio busy, try again","Радио занято, повторите"),warn);break;}bool reset=meshRadio.resetPath(p->id);notice(reset?t("Path reset: next message floods","Путь сброшен: следующее сообщение пойдёт flood"):t("Path reset failed","Не удалось сбросить путь"),reset?ok:bad);break;}
 case ActForget:
  if(!deleteArmed){
   deleteArmed=true;
#if !defined(MM_BOARD_M9)
   notice(t("OK again removes the contact","Нажмите OK ещё раз для удаления"),warn);
#endif
   break;
  }
  deleteArmed=false;if(meshRadio.removeContact(p->id)){notice(t("Contact removed; its next advert adds it again","Контакт удалён; новое объявление вернёт его"),ok);change(Nodes,true);}else notice(t("Cannot remove while sending","Нельзя удалить во время отправки"),bad);break;
 }
}
}
static bool realErase=false; // DEL tapped in the footer: a real delete, also on the T-Deck
bool uiRadarPage(){return page==Scope||page==Homing||page==Motion;}
#if defined(MM_BOARD_M9)
bool m9share::usbReady(){return page==FilesView&&!locked&&!powerOffPending();}
#endif
bool uiSpectrumShown(){return page==SpectrumView&&!locked&&!wakeOnly;}
bool uiScreenOff(){return wakeOnly;}
#if MM_MOTION
bool uiMotionBusy(){
#if defined(MM_BOARD_M9)
 if(shade::moving)return true;
#endif
#if !defined(MM_TOUCH_UI)
 if(chatScroll::moving())return true;
#endif
 return motionBusy(millis());
}
#endif
static void wakeDisplay(){
#if defined(MM_BOARD_M9)
 energy::wake();
#else
 hardware.brightness(config.brightness);
#endif
}
void uiFarewell(){farewell=true;wakeOnly=locked=false;wakeDisplay();draw();}
void uiBegin(){
#if defined(MM_M9_PANEL_LAB)
 // A failed DMA transfer can force a restart while SPI2 is still busy.
 // Use the conservative profile for that boot, without writing NVS.
 #if defined(MM_UI_PREVIEW)
 lab::preset(true);
 #else
 const auto reason=esp_reset_reason();
 lab::preset(reason!=ESP_RST_PANIC&&reason!=ESP_RST_INT_WDT&&
             reason!=ESP_RST_TASK_WDT&&reason!=ESP_RST_WDT);
 #endif
#endif
 Preferences p;keyboardRussian=config.lang==LangRu||config.lang==LangUk;if(p.begin("meshmesh-ui",true)){keyboardRussian=p.getBool("kb_ru",keyboardRussian);
#if MM_MOTION
 mo::mode=min<uint8_t>(p.getUChar("motion",mo::Full),mo::Full);
#if defined(MM_BOARD_M9)
 energy::load(p);
#endif
#endif
#if defined(MM_BOARD_T5)
 alternative=p.getBool("alt_ui",false);
 uiPortrait=p.getBool("ui_portrait",false);
 kbPortrait=p.getBool("kb_portrait",true);
#endif
 p.end();}
#if defined(MM_BOARD_M9)
 alertLink::restoreUnread();
#endif
 lastInput=millis();page=homePage();openRolePick(true);draw();} // the role choice after every boot
String uiStatus(){
#if defined(MM_BOARD_M9)
 StaticJsonDocument<1408>d;
#else
 StaticJsonDocument<1024>d;
#endif
 d["page"]=pageNames[page];mapStatus(d);d["unread"]=unreadTotal();if(page==PacketsView){d["packets_paused"]=packetFrozen!=nullptr;d["packet_details"]=packetInfo;}d["role"]=roleName(config.role);if(page==RolePick)d["boot_pick"]=bootPick;d["locked"]=locked;d["selected"]=selected;if(page==PeopleView){d["tally_current"]=people::tally.current;d["tally_new"]=tallyAdding();d["tally_value"]=people::value();}if(page==QuickView){d["quick_targets"]=quickTargets;d["quick_to"]=meshRadio.idText(quickReplyTo?quickReplyTo:quickSend::state.to);if(!quickTargets&&selected>0)d["quick_index"]=selected-1;}d["recipient"]=recipient==meshmesh::Broadcast?"ALL":meshRadio.idText(recipient);d["composer"]=composer;d["composer_bytes"]=composer.length();d["keyboard_language"]=keyboardRussian?"RU":"EN";d["editing"]=editing;d["chat_offset"]=chatOffset;d["idle_seconds"]=(millis()-lastInput)/1000;d["layout_help"]=layoutHelp;
#if MM_MOTION
 d["motion"]=mo::mode;
#if !defined(MM_TOUCH_UI)
 if(page==Map){d["map_overlay"]=int(field::overlay);d["map_live"]=field::live;d["atlas_steps"]=field::scan.count;d["atlas_ready"]=field::scan.mode==field::LinkModel::Ready;d["group_mode"]=int(field::gm::mode);d["map_snap"]=field::snap;if(field::picked)d["map_node"]=meshRadio.idText(field::picked);}
 if(page==TraceView){
  if(field::traceui::destination){d["discover_node"]=meshRadio.idText(field::traceui::destination);d["discover_state"]=int(remote::discovery.id==field::traceui::destination?remote::discovery.state:remote::Idle);}
  else{d["trace_chain"]=field::traceui::count;d["trace_state"]=int(field::traceui::sentTrace?remote::manualTrace.state:remote::Idle);}
 }
 if(page==Threads&&!inbox::searching){
  d["thread_count"]=conversationCount-1;
  auto times=d.createNestedArray("thread_times");
  unsigned first=max(0,selected-3);
  for(unsigned i=first;i<conversationCount&&i<first+4;i++)
   times.add(threadLast[i]==255?0u:meshRadio.history[threadLast[i]].timestamp);
 }
 if(page==Threads){d["searching"]=inbox::searching;if(inbox::searching){d["matches"]=inbox::lookup::base+inbox::lookup::used;d["scanning"]=inbox::lookup::running;}}
 if(page==Nodes){d["saved_nodes"]=true;d["node_filter"]=directory::kind;d["catalog_count"]=nodebook::count();d["contacts_only"]=contactsOnly;d["visible_nodes"]=nodeTotal;}
 if(page==Home&&!homeedit::arranging){uint8_t order[AppEntriesMax];int n=appsShown(order);if(selected>=0&&selected<n&&order[selected]<uiAppCount)d["app_id"]=uiApps[order[selected]];}
 if(page==TonesView)tonesui::status(d);
 if(page==WardriveView)wdui::status(d);
 if(page==Map)d["coverage"]=field::heat::on;
 if(page==AdvancedView)d["advanced"]=advanced::layerName();
 if(homeedit::arranging)homeedit::status(d);
#if defined(MM_M9_PANEL_LAB)
 d["ui_draws"]=idleDisplay::drawn;d["ui_skipped"]=idleDisplay::skipped;
#endif
 shade::status(d);d["banner"]=banner::visible();d["notifications"]=shade::count();
 d["sound_hud"]=mo::soundHud::visible;d["sound"]=config.sound;d["saver"]=energy::active;d["saver_policy"]=energy::policy;d["backlight"]=energy::level;
 if(page==FilesView){d["files_layer"]=int(filesui::layer);d["files_count"]=filesui::rows.count;d["files_depth"]=filesui::depth;d["file_share"]=m9share::session().enabled();}
 if(page==Chat){d["archive"]=archive::view.active();d["archive_loading"]=archive::view.loading();d["sheet"]=int(inbox::sheet);d["browsing"]=inbox::browsing;d["new_messages"]=inbox::pending;d["alerts"]=int(inbox::mode(recipient));}
#endif
#endif

#if defined(MM_BOARD_T5)
#if defined(MM_UI_PREVIEW)
 if(paperui::scan.mode==paperui::LinkScan::Ready){
  auto& link=paperui::scan;
  d["atlas_m"]=lround(atlas::Path(link.a,link.b).length);
  d["atlas_steps"]=link.count;
  d["atlas_overlay"]=link.overlay;
 }else if(paperui::scan.mode==paperui::LinkScan::Missing)d["atlas_missing"]=true;
#endif
 d["t5_alternative"]=alternative;d["t5_portrait"]=t5screen::view.portrait;d["t5_keyboard"]=t5screen::keyboardShown();d["toast"]=toast;d["t5_latin_only"]=t5screen::view.langLocked;d["edit_bytes"]=edit.length();d["t5_window"]=t5screen::windowTop();
#endif
if(page==Game)gameStatus(d);chessStatus(d);duelStatus(d);tourStatus(d);if(page==Folder){d["folder"]=folderOpen;d["folder_name"]=shownFolderName(folderOpen);}if(appFolder>=0)d["from_folder"]=appFolder;if(page==Node)d["play_menu"]=playMenu;if((page==Nodes||page==Node)&&focusNode)d["selected_node"]=meshRadio.idText(focusNode);if(page==Node){d["action"]=action;if(playMenu)d["play_selected"]=playSel;}if(page==ChannelInfo)d["channel"]=meshRadio.idText(focusChannel);if(page==ChannelAdd)d["add_step"]=int(addStep);d["channels"]=meshRadio.channelCount;if(page==Scope||page==Homing||page==Motion){d["csi_role"]=radar.csi;d["radar_targets"]=radar.count;d["radar_selected"]=scopeSelected();d["radar_sound"]=radarSound;}if(page==DiceView){const char* sheets[]={"main","saved","characters","templates","send","offer","block"};d["dice_sheet"]=sheets[diceSheet];d["dice_selected"]=diceSel;d["sheet_block"]=sheetSel;d["sheet_note"]=sheetNote;d["block_field"]=blockField;}String s;serializeJson(d,s);return s;}
#if defined(MM_M9_PANEL_LAB)
uint8_t uiPanelRenderer(){return mo::renderer;}
// Short IRQ-interruptible waits are safe only for settled, passive pages.
bool uiPanelIdle(){
 if(shade::moving||banner::moving(millis())||wakeOnly||energy::rising||dirty||meshRadio.dirty||internet.dirty||maps.dirty||mo::inputFrame||uiMotionBusy()||spinnerShown||lab::active||
    maps.sdReading||maps.fetching||navigation.foreground||navigation.calibrating||archive::view.loading()||
    m9share::session().enabled()||millis()-lastInput<1200)return false;
 return locked||page==Home||page==Folder||page==Settings||page==Threads||
        page==Nodes||page==Chat||page==EnergyView;
}
bool uiPanelAnimating(){return mo::renderer&&!wakeOnly&&(shade::reuseStatus()||mo::a.kind!=mo::Idle||(page==Chat&&!locked&&chatScroll::moving()));}
String uiPanelCommand(const String& command) {
 if(lab::steps&&command!="panel")return "ERR panel busy";
 if(command=="panel render 0"||command=="panel render 1"||command=="panel render 2"){
  mo::renderer=command[13]-'0';
 }else if(command=="panel dma on" || command=="panel dma off"){
  if(!hardware.panelDma(command=="panel dma on"))return "ERR panel DMA setup "+String(hardware.panelDmaError());
  mo::panelOk=false;dirty=true;
 }else if(command=="panel spi 40" || command=="panel spi 80"){
  if(!hardware.panelClock(command=="panel spi 80"?80000000:40000000))
   return "ERR panel SPI setup "+String(hardware.panelDmaError());
  mo::panelOk=false;dirty=true;
 }else if(command=="panel scan rows"||command=="panel scan left"||command=="panel scan right"){
  mo::stripeDirection=command.endsWith("rows")?0:command.endsWith("left")?-1:1;
 }else if(command=="panel te 0"||command=="panel te 1"||command=="panel te 2"){
  lab::pace(0);hardware.panelTe(command[9]-'0');
 }else if(command=="panel pace 0"||command=="panel pace 30"||command=="panel pace 40"||command=="panel pace 50"||command=="panel pace 60"){
  unsigned fps=command.substring(11).toInt();
  lab::pace(fps);
 }else if(command.startsWith("panel hz ")){
  String arg=command.substring(9);
  if(String(arg.toInt())!=arg||!lab::refresh(arg.toInt()))return "ERR panel hz 40|50|60|72|75|82|90";
 }else if(command=="panel reset"){
  mo::panelStats={};
  mo::panelStats.firstDmaChunk=hardware.panelDmaChunks();
 }else if(command!="panel")return "ERR panel [render 0|1|2 | dma on|off | spi 40|80 | hz 40|50|60|72|75|82|90 | scan rows|left|right | te 0|1|2 | pace 0|30|40|50|60 | reset]";

 if(command!="panel"&&command!="panel reset"){
  lab::clearMetrics();lab::redraw=true;
 }
 const auto& stats=mo::panelStats;
 StaticJsonDocument<JSON_OBJECT_SIZE(44)+4*JSON_ARRAY_SIZE(3)>d;
 d["render"]=mo::renderer;
 d["simd_ready"]=hardware.panelVectorReady();
 d["compare"]=lab::comparing;
 d["demo_renderer"]=lab::results?2:mo::renderer;
 d["demo_p95_ms"]=lab::percentile();
 d["demo_pixels"]=lab::pixels;
 if(lab::results){
  for(const auto& r:lab::runs){
   d["sent"].add(r.sent);d["fps"].add(r.fps10/10.f);d["p95"].add(r.p95);d["max_ms"].add(r.max10/10.f);
  }
 }
 d["pixels"]=stats.pixels;
 d["lcd_hz"]=lab::hz;
 d["lab"]=lab::active;
 d["demo"]=lab::demo;
 d["steps"]=lab::steps;
 d["demo_fps"]=lab::elapsed?lab::samples*1000000.f/lab::elapsed:0;
 d["demo_gap_us"]=lab::gap;
 d["scan"]=mo::stripeDirection;
 d["te"]=hardware.panelTeMode();
 d["edges"]=hardware.panelTeEdges();
 d["te_us"]=hardware.panelTePeriod();
 d["te_live"]=hardware.panelTeReady();
 d["period_us"]=mo::intervalUs;
 d["max_gap_us"]=stats.maxGap;
 d["gaps_over_25ms"]=stats.late;
 d["spi_hz"]=hardware.panelHz();
 d["dma"]=hardware.panelDmaOn();
 d["dma_error"]=hardware.panelDmaError();
 d["dma_chunks"]=hardware.panelDmaChunks()-stats.firstDmaChunk;
 d["frames"]=stats.frames;
 d["rows"]=stats.rows;
 d["last_rows"]=stats.lastRows;
 d["last_frame_us"]=stats.lastUs;
 d["max_frame_us"]=stats.maxUs;
 d["frame_us"]=stats.frameUs;
 d["panel_us"]=stats.panelUs;
 d["compose_us"]=stats.frameUs-stats.panelUs;
 d["frame_span_us"]=stats.lastAt-stats.firstAt;
 if(d.overflowed())return "ERR panel metrics overflow";
 String reply;serializeJson(d,reply);return reply;
}
#endif
void uiKey(int key){if(powerOffPending())return;bool asleep=wakeOnly;
#if MM_MOTION
 if(!asleep)mo::inputFrame=true; // the next frame answers a key: it may move
#endif
lastInput=millis();wakeDisplay();wakeOnly=false;dirty=true;if(locked){ // a hold (timed by the M9 keyboard controller, not by us) or two OK presses within a second unlock
  static uint32_t firstOk=0;bool twice=key==Enter&&firstOk&&millis()-firstOk<1000;firstOk=key==Enter&&!twice?millis():0;
  if(key==KeyHold||twice){locked=false;
#if defined(MM_BOARD_M9)
  if(twice)return; // Double OK resumes the interrupted page. Hold opens the featured game.
#endif
  int game=lockGame();if(game==1)chessEnter(const_cast<ChessMatch*>(lockChess()));else if(game==2)duelEnter(const_cast<Duel*>(lockDuel()));}return;}
#if defined(MM_BOARD_M9)
 if(key==KeyAt){
#if defined(MM_M9_PANEL_LAB)
  if(lab::active)lab::stop();
#endif
  lastSpace=0;mo::soundHud::visible=false;banner::reset();toast="";shade::toggle();return;
 }
#endif
 if(asleep)return;
#if defined(MM_TOUCH_UI) && !defined(MM_BOARD_T5) // the T5 strip has BACK: its DEL is the M9 DEL
 // The touch board (T-Deck) has no BACK key: DEL goes back when there is no text here to delete (DEL tapped in the footer stays DEL).
 bool erase=realErase;realErase=false;
 if(key==Erase&&!erase&&!editing&&!(page==Chat&&composer.length()))key=KeyBack;
#endif
 if(key==KeyMic){
#if defined(MM_BOARD_M9)
  closeAlerts();
#endif
  locked=true;return;
 }
#if defined(MM_BOARD_M9)
 if(shade::visible()){
  if(shade::key(key))return;
  if(key!=KeyHome&&key!=KeyMap&&key!=KeyMsg&&key!=KeySet)return;
 }

#endif
 if(layoutHelp){layoutHelp=false;return;}
#if defined(MM_BOARD_M9)
 if(page==Home&&!homeedit::arranging&&(key=='n'||key=='N')){
  mo::soundHud::visible=false;banner::reset();toast="";shade::toggle();return;
 }
 if(page==Home&&!homeedit::arranging&&(key=='m'||key=='M')){mo::soundHud::toggle();return;}
 mo::soundHud::visible=false;
#endif
#if !defined(MM_TOUCH_UI)
#if defined(MM_BOARD_M9)
 if(page==TonesView&&tonesui::key(key))return;
 if(page==AdvancedView&&advanced::key(key))return;
 if(homeedit::arranging&&homeedit::key(key))return;
 if((page==Home||page==Folder)&&key==KeyHold){homeedit::open(page);return;} // a phone's long press: the icons shake, the held one is taken
 if(page==EnergyView){
  if(key==KeyLeft||key==KeyUp){energy::adjust(-1);return;}
  if(key==KeyRight||key==KeyDown){energy::adjust(1);return;}
  if(key==KeyBack||key==Enter){energy::finish(key==Enter);return;}
 }
#endif
 if(page==FilesView&&filesui::key(key))return;
 if(page==Nodes&&directory::searchKey(key)){sortNodes();return;}
 if(page==Threads&&inbox::searchKey(key))return;
 if(page==Threads&&(key=='c'||key=='C')){focusNode=0;change(Nodes);return;}
 if((page==Nodes||(page==Node&&!playMenu))&&(key=='f'||key=='F')){
  deleteArmed=false;
  if(!focusNode)return;
  if(!nodebook::toggleFavorite(focusNode)){
   notice(nodebook::status().loading?t("Loading","Загрузка"):t("Not saved: storage error","Не сохранено: ошибка хранилища"),warn);
  }else{
   bool added=directory::starred(focusNode);
   notice(String(added?"+ ":"– ")+directory::favoriteLabel(),added?ok:dim);
   if(page==Nodes)sortNodes();
  }
  return;
 }
 if(page==Nodes&&!contactsOnly&&(key==KeyLeft||key==KeyRight)){
  directory::kind=(directory::kind+(key==KeyLeft?directory::Favorites:1))%(directory::Favorites+1);
  directory::refresh=true;selected=0;focusNode=0;sortNodes();return;
 }
 if(page==Nodes&&contactsOnly&&(key==KeyRight||key==Enter)){
  auto* peer=anyPeer(focusNode);
  if(nodeTotal&&peer&&peer->type==1){
   if(key==KeyRight)change(Node);
   else{recipient=focusNode;chatReturn=Nodes;composer="";change(Chat);}
  }
  return;
 }
 if(page==Chat){
  if(alertLink::pending){
   if(key==KeyBack){alertLink::pending=false;chatScroll::newest();}
   return;
  }
  if(inbox::lookup::target!=UINT32_MAX){
   if(key==KeyBack){change(Threads,true);inbox::restoreSearch();}
   return;
  }
  if(inbox::handle(key))return;
  if(!inbox::browsing&&(key==9||key==KeyAdv)&&inbox::completeMention())return;
  if(!inbox::browsing&&!inbox::tail&&key==':'){inbox::shortcode();return;}
  if(inbox::browsing&&key==KeyRight&&channels::isChannel(recipient))key=KeyAdv;
  if(inbox::browsing&&key==KeyAdv&&!channels::isChannel(recipient)){chatScroll::newest();return;}
  if(!inbox::browsing&&composer.length()){
   unsigned pos=composer.length()-min(unsigned(composer.length()),inbox::tail);
   if(key==KeyLeft){if(pos)inbox::tail=composer.length()-meshmesh::previousCharacter(composer.c_str(),pos);return;}
   if(inbox::tail){
    if(key==KeyRight){nextCp(composer,pos);inbox::tail=composer.length()-pos;return;}
    if(key==Erase){if(pos){unsigned start=meshmesh::previousCharacter(composer.c_str(),pos);composer.remove(start,pos-start);}return;}
    if(key>=32&&key<127){
     String prefix=composer.substring(0,pos),ch=keyboard(key);
     if(!spaceSwitch(prefix,key)){
      if(composer.length()+ch.length()>meshRadio.messageLimit(recipient)){notice(t("UTF-8 byte limit: ","Лимит байт UTF-8: ")+String(meshRadio.messageLimit(recipient)),warn);return;}
      prefix+=ch;
     }
     composer=prefix+composer.substring(pos);return;
    }
   }
  }
  if(inbox::browsing){
   if(key==Enter){chatScroll::arrangeForInput();inbox::details();return;}
   if(key==KeyBack){chatScroll::newest();return;}
   if(key==KeyMap||key==KeyAdv)chatScroll::arrangeForInput();
   if(key!=KeyUp&&key!=KeyDown&&key!=KeyMap)inbox::browsing=false;
  }
  if(key==KeyUp||key==KeyDown){chatScroll::keyScroll(key==KeyUp);return;}
  if(key==Enter&&!composer.length()){inbox::profile();return;}
 }
#endif
#if !defined(MM_BOARD_M9)
 if(key==KeyAt&&(page==Chat||((page==Display||page==ChessTourNew||page==PetView||page==PeopleView||page==WardriveView||(page==DiceView&&!diceEditRaw())||serverPostEdit()||(page==ChannelAdd&&!channelEditRaw()))&&editing))){toggleLanguage();return;}
#endif
 if(editing){if(key==KeyBack){editing=false;return;}if(key==Erase){edit.remove(meshmesh::previousCharacter(edit.c_str(),edit.length()));return;}if(key==KeyRight&&page!=Network){toggleLastCase(edit);return;}if(key==Enter){
#if defined(MM_BOARD_T5)
 if(page==Map){strlcpy(paperui::gm::draft.label,edit.c_str(),sizeof paperui::gm::draft.label);editing=false;return;}
#elif defined(MM_BOARD_M9)
 if(page==Map){strlcpy(field::gm::draft.label,edit.c_str(),sizeof field::gm::draft.label);editing=false;return;}
#endif
#if defined(MM_BOARD_M9)
 if(page==WardriveView){wdui::editSave();return;}
#endif
 if(page==ChannelAdd){channelEditSave();return;}if(page==ChessTourNew){tourNameSave();return;}if(page==DiceView){diceEditSave();return;}if(page==PeopleView){tallySaveName();return;}if(page==PetView){if(creature.rename(edit)){editing=false;notice(t("Name saved","Имя сохранено"),ok);}else notice(t("Name: 1-15 UTF-8 bytes","Имя: 1-15 байт UTF-8"),bad);return;}if(page==ServerHome){serverSaveEdit();return;}if(page==Remote){remoteSaveEdit();return;}if(page==ChannelInfo){channelRegionSave();return;}if(page==Radio){String r=regions::normalize(edit);if(edit.length()&&!r.length()){notice(t("Region: letters, digits, '-'","Регион: буквы, цифры, '-'"),bad);return;}strlcpy(draft.region,r.c_str(),sizeof draft.region);editing=false;return;}if(page==NetList){if(edit.length()<8){notice(t("Password: 8-63 characters","Пароль: 8-63 символа"),bad);return;}if(internet.save(pendingSsid,edit)){editing=false;edit="";internet.connectTo(pendingSsid);notice(t("Connecting to ","Подключение к ")+pendingSsid);}else notice(netError(),bad);return;}if(page==Network){StaticJsonDocument<128>d;d["key"]=edit;String r=applySettings(d.as<JsonObjectConst>());if(r.startsWith("OK"))editing=false;notice(r);}else if(edit.length()&&edit.length()<=24&&meshmesh::validUtf8((const uint8_t*)edit.c_str(),edit.length())){strlcpy(draft.name,edit.c_str(),sizeof draft.name);editing=false;}else notice(t("Name: 1-24 UTF-8 bytes","Имя: 1-24 байта UTF-8"),bad);return;}if(key>=32&&key<127){bool raw=rawField();if(!raw&&spaceSwitch(edit,key))return;String ch=raw?String(char(key)):keyboard(key);if(edit.length()+ch.length()<=editLimit())edit+=ch;}return;}
 if(page==Node&&playMenu){ // the games of "Play"; other keys (HOME, MSG...) leave the card as usual
  if(key==KeyUp||key==KeyDown||key==KeyLeft||key==KeyRight){playSel=(playSel+(key==KeyUp||key==KeyLeft?playGames-1:1))%playGames;return;}
  if(key==Enter||key==KeyHold){playChoose();return;}if(key==KeyBack||key==Erase){playMenu=false;return;}}
 if(page==Node&&key!=Enter&&key!=KeyHold)deleteArmed=false;
 if(page==RolePick&&rolePickKey(key))return;
#if defined(MM_BOARD_M9)
 if(key==KeyMsg&&banner::visible()&&!banner::fresh&&millis()-banner::liveAt>=240){
  if(shadeOpenChat(banner::message()))shade::forget(recipient);
  return;
 }
#endif
 if(key==KeyHome||key==KeyMsg||key==KeyMap||key==KeySet)appFolder=-1; // straight there, not back to a folder
 if(page==PacketsView&&key!=KeyHome&&key!=KeyMsg&&key!=KeyMap&&key!=KeySet&&packetsKey(key))return;
 if(page==ChannelInfo&&(key=='m'||key=='M')){StaticJsonDocument<96> j;j["action"]="policy";j["channel"]=meshRadio.idText(focusChannel);const auto* c=meshRadio.channel(focusChannel);j["muted"]=c&&!c->policy.muted?1:0;String r=channelPolicy::set(focusChannel,j.as<JsonObjectConst>());notice(r,r.startsWith("OK")?ok:bad);return;}
#if defined(MM_BOARD_T5)
 if(page==Gazette&&paperui::gazette::key(key))return;
#elif defined(MM_BOARD_M9)
 if(page==Gazette&&field::paperKey(key))return;
 if(page==WardriveView&&wdui::key(key))return; // before the stack of returns: BACK leaves its layers first
 if(page==Map&&field::mapKey(key))return;
 if(page==ProfileView&&(key==Enter||key==KeyRight)){
  if(meshRadio.publicKeyText().length()==64)change(ContactQr);else notice(t("Unavailable","Недоступен"),warn);
  return;
 }
 if(page==ContactQr&&(key==KeyBack||key==KeyLeft||key==Enter)){change(ProfileView,true);return;}
 if(page==TraceView&&field::traceui::key(key))return;
#endif
 if(key==KeyHome){change(homePage());return;}if(config.role!=RoleNormal&&(key==KeyMsg||key==KeyMap)){notice(t("Not in this mode: Settings > Device mode","Недоступно в этом режиме: Настройки > Режим работы"),warn);return;}if(key==KeyMsg){change(Threads);return;}if(key==KeyMap){if(page!=Chat||!openMessagePath(chatOffset))change(Map);return;}if(key==KeySet){change(Settings);return;}if(key==KeyAdv){if(page==Threads){markAllRead();return;}if(page==Chat&&channels::isChannel(recipient)){channelReply(chatOffset);return;}bool sent=meshRadio.sendHello();notice(sent?t("Node announced","Узел объявлен"):t("Announcement failed","Не удалось объявить узел"),sent?ok:bad);return;}
 if(key==KeyGps){gpsToggle();return;}
 if(page==Game&&gameKey(key))return; // the game handles BACK, arrows, OK and letters itself
 if(chessPage()&&chessKey(key))return;
 if(duelPage()&&duelKey(key))return;
 if(page==Folder&&key==KeyBack){change(Home,true);return;} // the folder's tile stays selected
 if(page==PetView&&petKey(key))return;
 if(page==DiceView&&diceKey(key))return;
 if(page==QuickView&&quickKey(key))return;
 if(page==PeopleView&&tallyKey(key))return;
 if(page==ServerHome&&(key=='p'||key=='P')){change(PetView);return;} // the pet of a repeater or room
 if(page==ServerHome&&serverKey(key))return;
 if(page==Remote&&remoteKey(key))return;
#if defined(MM_BOARD_M9)
 if(key==KeyBack&&page==Motion){change(Scope,true);return;}
#if defined(MM_BOARD_M9)
 if(key==KeyBack&&page==Sensors&&compassUi::back())return;
#endif
 if(key==KeyBack&&returns::count&&returns::stack[returns::count-1].to==page){
  auto entry=returns::stack[--returns::count];
  if(!mapPathShown){
   change(entry.from,true);
   if(page!=Nodes)selected=entry.row;
   if(page==Node||page==Nodes)focusNode=entry.focus;
   if(page==Map&&field::snap)if(auto* p=anyPeer(field::picked);field::mapPosition(p))field::centerOnPeer(*p);
   action=entry.button;
   if(page==Chat){chatOffset=entry.offset;inbox::window=entry.window;inbox::browsing=entry.browsing;}
   if(page==AdvancedView&&entry.button){selected=advanced::row;advanced::show(advanced::Layer(entry.button));}
   return;
  }
 }
 if(key==KeyBack&&page==Chat&&chatReturn==Threads&&inbox::returnSearch){
  change(Threads,true);inbox::restoreSearch();return;
 }
#endif
 if(key==KeyBack&&mapPathShown){
  change(Chat,true);chatOffset=mapChatOffset;
#if defined(MM_BOARD_M9)
  // Incoming messages can move the selected row while the route is open.
  int offset=0;
  for(int j=int(chatRows())-1;j>=0;--j){
   const auto& m=chatRow(j);
   if(!belongs(m,recipient))continue;
   if(m.source==mapPath.source&&m.id==mapPath.id&&m.session==mapPath.session&&m.outgoing==mapPath.outgoing){
    chatOffset=offset;inbox::browsing=mapPath.wasBrowsing||offset>0;break;
   }
   ++offset;
  }
#endif
  return;
 }
 if(key==KeyBack){change(page==ChannelAdd?Threads:page==ChannelInfo?infoReturn:page==NetList?Network:page==Homing?Scope:page==Chat?chatReturn:page==Node?Nodes:sharedPage(page)?subReturn:homePage(),true);return;}
#if defined(MM_BOARD_M9)
 if(key=='@'&&(page==Home||page==Settings||page==Display||page==Radio||page==Network||page==AdvancedView||page==NetList)){change(Diagnostics);return;}
#else
 if(key==KeyAt){change(Diagnostics);return;}
#endif
 if(page==ChannelInfo){channelInfoKey(key);return;}
 if(page==Threads&&(key==KeyLeft||key==KeyRight)){threads();if(selected<int(conversationCount)&&channels::isChannel(conversations[selected]))openChannelInfo(conversations[selected],Threads);return;}
 if(page==Chat){if(key==Enter){if(meshRadio.sendMessage(composer,recipient)){composer="";chatOffset=0;
#if !defined(MM_TOUCH_UI)
 inbox::tail=0;mo::chatStep=2;toast="";
#else
 notice(t("Message queued","Сообщение в очереди"));
#endif
 }else notice(t("Cannot send: empty, full queue or radio","Не отправлено: текст, очередь или радио"),bad);return;}if(key==Erase){composer.remove(meshmesh::previousCharacter(composer.c_str(),composer.length()));return;}if(key==KeyUp){unsigned total=0;for(unsigned i=0;i<meshRadio.historyCount;i++)if(belongs(meshRadio.history[i],recipient))total++;chatOffset=min(chatOffset+1,max(0,int(total)-1));return;}if(key==KeyDown){chatOffset=max(0,chatOffset-1);return;}
#if !defined(MM_BOARD_T5) // the T5 has no phonetic layout to explain
 if(key==KeyHold){layoutHelp=true;return;}
#endif
 if(key==KeyRight){if(!composer.length()){quickReplyTo=recipient;quickTargets=false;change(QuickView);}else toggleLastCase(composer);return;}if(key==KeyLeft){chatLeft();return;}if(key>=32&&key<127){if(spaceSwitch(composer,key))return;String ch=keyboard(key);if(composer.length()+ch.length()<=meshRadio.messageLimit(recipient))composer+=ch;else notice(t("UTF-8 byte limit: ","Лимит байт UTF-8: ")+String(meshRadio.messageLimit(recipient)),warn);}return;}
 if(page==NetList&&key==Erase){netListErase();return;}
 if(page==Map){if(key=='l'||key=='L'){change(Library);return;}if(key==KeyLeft)maps.pan(-70,0);if(key==KeyRight)maps.pan(70,0);if(key==KeyUp)maps.pan(0,-70);if(key==KeyDown)maps.pan(0,70);if(key=='+'||key=='=')maps.changeZoom(1);if(key=='-'||key=='_')maps.changeZoom(-1);if(key==Enter){mapPathShown=false;maps.follow=true;if(hardware.gpsFix())maps.center(hardware.gps.location.lat(),hardware.gps.location.lng());else notice(t("Waiting for GPS fix","Ожидание GPS-позиции"),warn);}return;}
 if((page==Nodes||page==Node)&&(key=='p'||key=='P')){
#if defined(MM_BOARD_M9)
  if(const Peer* p=anyPeer(focusNode)){
#else
  if(Peer* p=focusedPeer()){
#endif
#if defined(MM_BOARD_M9)
   if(field::mapPosition(p)){field::picked=p->id;field::snap=true;field::centerOnPeer(*p);change(Map);}
#else
   if(p->position){maps.follow=false;maps.center(p->latitude,p->longitude);change(Map);}
#endif
   else notice(t("This node has not shared GPS","Узел пока не передал GPS"),warn);
  }
  return;
 }
 if((page==Home||page==Folder)&&(key==KeyLeft||key==KeyRight||key==KeyUp||key==KeyDown)){uint8_t order[AppEntriesMax];int tileCount=page==Folder?appsShown(order,folderOpen):appsShown(order),tileRows=(tileCount+tileColumns-1)/tileColumns;if(!tileCount)return;selected=constrain(selected,0,tileCount-1);int col=selected%tileColumns,row=selected/tileColumns,n=min(tileColumns,tileCount-row*tileColumns);if(key==KeyLeft)col=(col+n-1)%n;if(key==KeyRight)col=(col+1)%n;if(key==KeyUp)row=(row+tileRows-1)%tileRows;if(key==KeyDown)row=(row+1)%tileRows;selected=min(row*tileColumns+col,tileCount-1);return;}
 if(page==Node&&(key==KeyLeft||key==KeyRight||key==KeyUp||key==KeyDown)){const Peer* p=cardPeer();if(!p)return;NodeAction acts[NodeActionsMax];int n=nodeActions(*p,acts);
#if defined(MM_BOARD_M9)
  moveNodeAction(key,n);
#else
  action=(action+(key==KeyLeft||key==KeyUp?-1:1)+n)%n;
#endif
  return;
 }
 if(page==SpectrumView&&spectrumKey(key))return;
 if(page==Sensors&&(key==KeyLeft||key==KeyRight)){selected=(selected+(key==KeyLeft?2:1))%3;return;}
#if !defined(MM_BOARD_M9)
 if(page==WardriveView&&wardriveKey(key))return;
#endif
 if(page==Scope&&(key==KeyUp||key==KeyDown)){int i=scopeSelected();scopeManual=true;if(radar.count)scopeSelect((i+(key==KeyUp?-1:1)+radar.count)%radar.count);return;}
 if(page==Scope&&(key==KeyLeft||key==KeyRight)){change(Motion);return;}
 if(page==Motion&&(key==KeyLeft||key==KeyRight)){change(Scope);return;}
 if(page==Motion&&(key=='b'||key=='B')){csiBeaconRole=!csiBeaconRole;radar.setCsi(csiBeaconRole?Radar::CsiBeacon:Radar::CsiSensor);notice(csiBeaconRole?t("This board is now the beacon","Эта плата — маяк"):t("This board is now the sensor","Эта плата — приёмник"));return;}
 if(page==Homing&&(key==KeyLeft||key==KeyRight)){radar.resetPeak();notice(t("Peak reset","Пик сброшен"),dim);return;}
 if(page==SpectrumView&&spectrumKey(key))return;
 if(key==KeyUp||key==KeyDown){if(page==Threads)threads();if(page==Nodes)sortNodes();int total=page==Threads?conversationCount:page==ChannelAdd?addRows():page==Nodes?nodeTotal:page==Settings?settingsCount:page==Radio||page==Display?settingRows():page==Network?4:page==NetList?1+int(netCount()):page==Sensors?3:page==Library?int(library.size()):1;selected=total?(selected+(key==KeyUp?-1:1)+total)%total:0;if(page==Nodes&&nodeTotal)focusNode=nodeIdAt(selected);return;}
 if((page==Radio||page==Display)&&(key==KeyLeft||key==KeyRight)){alter(key==KeyLeft?-1:1);return;}
 if(key!=Enter&&key!=KeyHold)return;
 if(page==Home||page==Folder){uint8_t order[AppEntriesMax];int n=page==Folder?appsShown(order,folderOpen):appsShown(order);if(selected<0||selected>=n)return;uint8_t e=order[selected];
  if(e&AppFolder){folderOpen=e&~AppFolder;change(Folder);}else openApp(e,page==Folder?folderOpen:-1);}
 else if(page==Library&&library.size()){if(maps.selectArea(library[selected]["id"].as<String>()))change(Map);else notice(t("Map unavailable","Карта недоступна"),bad);}
 else if(page==Threads){threads();if(!conversations[selected]){change(ChannelAdd);return;}recipient=conversations[selected];chatReturn=Threads;composer="";change(Chat);}
 else if(page==ChannelAdd)channelAddEnter();
 else if(page==Nodes){
#if defined(MM_BOARD_M9)
  if(anyPeer(focusNode))change(Node);
  else if(focusNode)notice(t("Node was removed","Узел удалён"),warn);
#else
  if(nodeTotal){focusNode=nodeIdAt(selected);change(Node);}
#endif
 }
 else if(page==Node)runNodeAction();
#if defined(MM_BOARD_T5)
 else if(page==Settings&&selected>=8&&selected<=10){
  bool& value=selected==8?alternative:selected==9?uiPortrait:kbPortrait;
  const char* pref=selected==8?"alt_ui":selected==9?"ui_portrait":"kb_portrait";
  Preferences prefs;
  if(prefs.begin("meshmesh-ui",false)){
   if(prefs.putBool(pref,!value))value=!value;
   else notice(t("Settings not saved","Настройки не сохранены"),bad);
   prefs.end();
  }else notice(t("Settings not saved","Настройки не сохранены"),bad);
 }
#endif
#if defined(MM_BOARD_M9)
 else if(page==Settings&&selected==9){tonesui::open();change(TonesView);}
 else if(page==Settings&&selected==10)advanced::enter();
 else if(page==Settings&&selected==8){energy::draftPolicy=energy::policy;change(EnergyView);}
#endif
 else if(page==Settings&&selected==settingsCount-1){if(!powerArmed||millis()-powerArmed>5000){powerArmed=millis();notice(t("OK again: turn off","Ещё раз OK: выключить"),warn);return;}powerArmed=0;powerOff();}
 else if(page==Settings){Page pages[]={Radio,Display,Sensors,Network,Diagnostics,Help,Library,RolePick};if(pages[selected]==RolePick)openRolePick(false);else change(pages[selected]);}
 else if(page==Radio||page==Display){if(selected==settingRows()-1){if(draftChanged())saveDraft();else notice(t("Nothing to save","Изменений нет"),dim);}else if(page==Display&&selected==0){editing=true;edit=draft.name;}
  else if(page==Radio&&selected==RowRegion){editing=true;edit=draft.region;}
  else if(page==Radio&&selected==RowPrev){if(!config.trial.set()&&!config.previous.set()){notice(t("No previous settings","Прежних настроек нет"),dim);return;}
   String r=executeCommand(config.trial.set()?"radio keep":"radio previous");bool done=r.startsWith("OK");if(done)draft=config;
   notice(done?t("Radio settings changed","Настройки радио изменены"):r.startsWith("ERR radio busy")?t("Radio busy, retry","Радио занято, повторите"):r.substring(4),done?ok:bad);}
  else if(page==Radio&&selected==RowNet)netAction(false);
  else if(page==Radio&&selected==RowFind){if(config.role!=RoleNormal)notice(t("Not in this mode","Недоступно в этом режиме"),warn);else if(!regions::find())notice(t("Radio offline","Радио недоступно"),bad);}
  else alter(1);}
 else if(page==Network){if(selected==0)portalToggle();if(selected==1){if(config.role!=RoleNormal)notice(t("Internet over Wi-Fi is off in this mode","Интернет по Wi-Fi выключен в этом режиме"),warn);else change(NetList);}if(selected==2)bleToggle();if(selected==3)notice(t("Public key: ","Открытый ключ: ")+meshRadio.publicKeyText().substring(0,16));}
 else if(page==Sensors){if(selected==0)gpsToggle();else if(selected==1){bool sent=meshRadio.sendPosition();notice(sent?t("Position shared","Позиция передана"):t("Waiting for GPS fix","Ожидание GPS-позиции"),sent?ok:warn);}
#if defined(MM_BOARD_M9)
 else compassUi::action();}
#else
 else if(navigation.calibrating){bool saved=navigation.finish();notice(saved?t("Calibration saved","Калибровка сохранена"):t("Rotate wider, at least 20 seconds","Вращайте шире, не менее 20 секунд"),saved?ok:warn);}else{navigation.start();notice(t("Rotate in all directions","Вращайте устройство во все стороны"));}}
#endif
 else if(page==NetList)netListEnter();
 else if(page==Help){
#if !defined(MM_BOARD_T5)
  layoutHelp=true;
#endif
 }
 else if(page==Scope){int i=scopeSelected();if(i>=0&&radar.track(i)){scopeManual=true;pingedSamples=radar.samples;change(Homing);}else notice(t("No signal selected","Сигнал не выбран"),warn);}
 else if(page==Motion){if(radar.csi==Radar::CsiSensor&&radar.beaconHeard()){radar.calibrate();notice(t("Calibrating: keep the area still for 10 s","Калибровка: 10 с без движения в зоне"),info);}else notice(t("Needs a heard beacon","Нужен услышанный маяк"),warn);}
 else if(page==Homing){radarSound=!radarSound;notice(radarSound?(config.sound?t("Ping on","Звук пеленга включён"):t("Device sound is off in settings","Звук устройства выключен в настройках")):t("Ping off","Звук пеленга выключен"),radarSound&&!config.sound?warn:dim);}
 else if(page==Diagnostics&&!hardware.fsOk){ // storage left by another firmware: create ours after a second OK
  static uint32_t armed=0;if(!armed||millis()-armed>5000){armed=millis();notice(t("OK again: erase old data","Ещё раз OK: стереть"),warn);return;}
  armed=0;String r=executeCommand("fsformat");bool done=r.startsWith("OK");if(done)executeCommand("restart");notice(done?t("Storage created, restart","Создано, перезапуск"):r,done?ok:bad);}
 else if(page==Diagnostics){hardware.beep();bool passed=meshRadio.selfTest();notice(passed?t("Encryption test passed","Проверка шифрования пройдена"):t("Encryption test failed","Ошибка шифрования"),passed?ok:bad);}}
// Touch: the title bar goes back, footer hints are their keys, a tap on a list item or tile opens it
// (settings rows, the mode choice and challenge contacts: the first tap selects), the chess board
// takes a tap as the cursor and OK; swipes are the arrows and a hold is "hold OK", as on the ball.
#if defined(MM_BOARD_T5)
static void touchCanvas(char gesture,int x,int y);
bool uiInsertText(const String& s){
 if(!s.length()||powerOffPending()||locked||wakeOnly)return false;lastInput=millis();dirty=true;
 if(editing){
  if(rawField())for(unsigned i=0;i<s.length();i++)if(uint8_t(s[i])<32||uint8_t(s[i])>126){notice(t("Latin letters, digits and symbols only","Только латиница, цифры и символы"),warn);return false;}
  if(edit.length()+s.length()>editLimit()){notice(t("UTF-8 byte limit: ","Лимит байт UTF-8: ")+String(editLimit()),warn);return false;}
  paperui::insert(edit,s);return true;}
 if(page!=Chat)return false;
 if(composer.length()+s.length()>meshRadio.messageLimit(recipient)){notice(t("UTF-8 byte limit: ","Лимит байт UTF-8: ")+String(meshRadio.messageLimit(recipient)),warn);return false;}
 paperui::insert(composer,s);return true;
}
void uiErase(){
 if(powerOffPending()||locked||wakeOnly)return;lastInput=millis();dirty=true;
 String& s=editing?edit:composer;if(editing||page==Chat)paperui::erase(s);
}
// Panel coordinates (T5Screen.h): swipes are arrows wherever they start; a tap or hold goes to the keyboard, a strip
// key (hold on OK: hold OK) or the interface, divided by two as on the T-Deck. A tap on the text field brings the
// hidden keyboard back.
void uiTouch(char gesture,int px,int py){
 if(t5screen::rotated()){if(gesture=='u')gesture='d';else if(gesture=='d')gesture='u';else if(gesture=='l')gesture='r';else if(gesture=='r')gesture='l';} // the panel is turned: swipes are too
 if(t5screen::portrait()){
  if(gesture=='u')gesture='l';else if(gesture=='d')gesture='r';else if(gesture=='l')gesture='d';else if(gesture=='r')gesture='u';
 }
 // A second tap can arrive before e-paper has refreshed the lock screen.
 if(locked&&(gesture=='t'||gesture=='h')&&!alternative){uiKey(gesture=='h'?KeyHold:Enter);return;}
 if((!alternative||page==Gazette)&&gesture!='t'&&gesture!='h'&&paperui::swipe(gesture))return;
 if(gesture!='t'&&gesture!='h'){touchCanvas(gesture,px/2,py/2);return;}
 int a=0,b=0;
 switch(t5screen::hit(px,py,a,b)){
 case t5screen::Area::Native:
  if(locked||wakeOnly){uiKey(gesture=='h'?KeyHold:0);return;}
  if(!dirty&&(!alternative||page==Gazette)&&!paperui::tap(gesture,a,b)){
   if(t5screen::portrait())touchCanvas(gesture,a*320/540,b*240/405);
   else touchCanvas(gesture,a/2,(b-t5screen::UiTop)/2);
  }
  return;
 case t5screen::Area::Ui:
  if(gesture=='t'&&kbHidden&&!locked&&!wakeOnly&&!editing&&page==Chat&&b>=t5Composer&&b<220){kbHidden=false;lastInput=millis();dirty=true;return;}
  touchCanvas(gesture,a,b);return;
 case t5screen::Area::Key:
  if(a==t5screen::KeyKeyboard){if(!locked&&!wakeOnly&&kbHidden){kbHidden=false;dirty=true;}lastInput=millis();return;}
  // RU/EN: the input language only (the M9 @ opens the module health). It switches the keyboard directly on every text
  // field (the M9 KeyAt path knows only some pages); a Latin-only field keeps EN and says why.
  if(a==KeyAt){if(!t5screen::view.textPage||locked||wakeOnly)return;lastInput=millis();dirty=true;
   if(t5LatinOnly())notice(t("Latin letters, digits and symbols only","Только латиница, цифры и символы"),warn);else toggleLanguage();return;}
  if(gesture=='h'&&a==Enter)a=KeyHold;
  uiKey(a);return;
 case t5screen::Area::Keyboard:{
  if(locked||wakeOnly){uiKey(0);return;}
  if((!editing&&page!=Chat)||(!alternative&&kbHidden))return;
  // The key of the keyboard on the panel (t5screen::press: that frame's page, Shift and language).
  auto& kb=t5screen::keyboard();touchkb::Event e=t5screen::press(a);lastInput=millis();dirty=true;
  if(t5LatinOnly()){if(kb.russian()){kb.setRussian(false);notice(t("Latin letters, digits and symbols only","Только латиница, цифры и символы"),warn);}} // the field stays EN, the choice is kept
  else if(kb.russian()!=keyboardRussian){keyboardRussian=kb.russian();Preferences p;if(p.begin("meshmesh-ui",false)){p.putBool("kb_ru",keyboardRussian);p.end();}}
  switch(e.kind){
  case touchkb::Kind::Text:uiInsertText(e.text);break;
  case touchkb::Kind::Erase:uiErase();break;
  case touchkb::Kind::Enter:uiKey(Enter);if(!alternative&&!editing&&!composer.length())kbHidden=true;break;
  case touchkb::Kind::Hide:kbHidden=true;caret=-1;break;
  default:break;
  }
  return;}
 default:return;
 }
}
static void touchCanvas(char gesture,int x,int y){
#else
void uiTouch(char gesture,int x,int y){
#endif
#if MM_MOTION
 if(!wakeOnly)mo::inputFrame=true;
#endif
 if(locked||wakeOnly){uiKey(gesture=='h'?KeyHold:0);return;} // a tap only wakes; a hold unlocks
 if(gesture=='h'){uiKey(KeyHold);return;}
 if(page==PeopleView&&!editing&&(gesture=='l'||gesture=='r')){uiKey(gesture=='l'?KeyRight:KeyLeft);return;} // cards follow the finger
 if(gesture!='t'){uiKey(gesture=='u'?KeyUp:gesture=='d'?KeyDown:gesture=='l'?KeyLeft:KeyRight);return;}
 if(dirty)return; // the screen has not caught up with the last action: the tap was aimed at the old one
 if(layoutHelp){uiKey(Enter);return;}
 if(y<21){uiKey(KeyBack);return;}
 if(y>=221){for(unsigned i=0;i<hintCount;i++)if(x>=hintSpots[i].x0&&x<hintSpots[i].x1){realErase=hintSpots[i].key==Erase;uiKey(hintSpots[i].key);return;}return;}
 if(page==DiceView&&!editing&&diceTap(x,y))return;
 if((page==CheckersBoard||page==SeaBoard)&&duelTap(x,y))return;
 if(page==ChessBoard&&chessOpen&&chessOpen->state==ChessMatch::Playing&&chessPromo<0&&x>=BoardX&&x<BoardX+Cell*8&&y>=BoardY&&y<BoardY+Cell*8){
  int f=(x-BoardX)/Cell,r=7-(y-BoardY)/Cell;if(flipped()){f=7-f;r=7-r;}chessCursor=r*8+f;uiKey(Enter);return;}
 for(unsigned i=0;i<targetCount;i++){auto& v=targets[i];if(x<v.x||x>=v.x+v.w||y<v.y||y>=v.y+v.h)continue;
  if(v.index<0){uiKey(-v.index);return;}
  if(page==Chat){lastInput=millis();dirty=true;if(!openMessagePath(v.index))notice(t("This node has not shared GPS","Узел пока не передал GPS"),warn);return;}
  if(page==Node){if(playMenu)playSel=v.index;else action=v.index;uiKey(Enter);return;}
  bool confirm=page==Radio||page==Display||page==ServerHome||page==RolePick||page==ChessPick||page==DuelPick;
  if(confirm&&selected!=v.index){selected=v.index;dirty=true;lastInput=millis();return;}
  selected=v.index;if(page==Nodes&&nodeTotal)focusNode=nodeIdAt(selected);uiKey(Enter);return;}
}
String eventLabel(const String& value){if(value.startsWith("New message from "))return tr("New message from ","Сообщение от ")+value.substring(17);if(value.startsWith("Delivered to "))return tr("Delivered to ","Доставлено: ")+value.substring(13);if(value=="Queued: waiting for delivery")return tr("Queued: waiting for delivery","Ожидание подтверждения");if(value=="Queued: broadcast")return tr("Queued: broadcast","Сообщение в общем чате отправляется");if(value=="No delivery ACK")return tr("No delivery ACK","Получатель не подтвердил доставку");if(config.lang!=LangEn&&(value.startsWith("Radio TX error")||value.startsWith("TX failed")))return tr("Radio TX error","Ошибка передачи по радио");return value;}
void uiTick(){uint32_t now=millis();
#if defined(MM_BOARD_T5)
 if(page==Map)paperui::scan.tick();
 else if(paperui::scan.mode!=paperui::LinkScan::Off)paperui::scan.close();
 paperui::gazette::tick(now);
#elif defined(MM_BOARD_M9)
 advanced::tick(now);
 tonesui::tick(page==TonesView&&!locked&&!wakeOnly&&!powerOffPending());
 field::tick(now);
 wdui::tick(now,page==WardriveView&&!locked&&!wakeOnly&&!powerOffPending());
 if(page==Threads&&inbox::searching){
  if(!locked&&!wakeOnly)inbox::lookup::tick();else if(inbox::lookup::running)inbox::lookup::pauseScan();
 }else if(!inbox::returnSearch&&inbox::lookup::data)inbox::lookup::clear();
 if(page==Chat&&!locked&&!wakeOnly){
  auto& v=archive::view;
  if(!v.active())alertLink::pending=false;
  if(!inbox::browsing&&inbox::sheet==inbox::Closed&&v.active()&&liveChatRows()){
   v.close();chatScroll::reset();chatOffset=0;dirty=true;
  }
  if(v.loading()){
   v.tick();
   if(!v.loading()){
    dirty=true;
    if(alertLink::pending)alertLink::finish();
    else if(inbox::lookup::target!=UINT32_MAX){
     inbox::locateResult();
    }else if(v.failed()||!v.size()){
     if(v.failed())notice(t("Read error","Ошибка чтения"),warn);
     v.close();chatScroll::reset();chatOffset=0;inbox::browsing=false;
    }
   }
  }
 }
 if(page==FilesView&&!locked&&!wakeOnly)filesui::tick();
 else filesui::service();
#endif
 notifications::Event notification;
 while(notifications::take(notification)){if(notification.kind==notifications::Incoming){
#if !defined(MM_TOUCH_UI)
  const auto& msg=notification.message;
  if(inbox::attached(msg)){dirty=true;continue;}
  uint64_t id=channels::isChannel(msg.destination)?msg.destination:msg.source;
  if(page==Chat&&id==recipient
#if defined(MM_BOARD_M9)
     &&!shade::visible()
#endif
  ){
   if(inbox::browsing||chatOffset||inbox::sheet!=inbox::Closed){
    ++inbox::pending; // The viewport resolves the selected message against the updated history.
    if(!locked&&!wakeOnly&&!layoutHelp){dirty=true;continue;}
   }else if(!locked&&!wakeOnly&&!layoutHelp){mo::chatStep=2;dirty=true;continue;}
  }
  auto rule=inbox::mode(id);
  if(rule==inbox::Silent||(rule==inbox::Tagged&&!notification.mention)){dirty=true;continue;}
  bool force=rule!=inbox::Default;
#else
  bool force=false;
#endif
  if(force||!notifications::muted(notification.message)){
#if defined(MM_BOARD_M9)
   tones::notify();
#else
   hardware.beep();
#endif
  }
  if(force||notifications::enabled(notifications::mode(notification.message,config.notifyWake,1),notification.mention)){wakeOnly=false;wakeDisplay();lastInput=now;}
#if defined(MM_BOARD_M9)
  if(force||!notifications::muted(msg))shade::incoming(msg,notification.mention);
  if(!locked&&!wakeOnly&&!editing&&!layoutHelp&&!shade::visible()&&!homeedit::arranging&&
#if defined(MM_M9_PANEL_LAB)
     !lab::active&&
#endif
     (force||notifications::enabled(notifications::mode(msg,config.notifyPopup,2),notification.mention)))
   banner::incoming(msg,notification.mention);
#else
  if((force||notifications::enabled(notifications::mode(notification.message,config.notifyPopup,2),notification.mention))&&page!=DiceView&&page!=PeopleView)notice(t("New message from ","Сообщение от ")+notification.message.name,accent);
#endif
  dirty=true;}else if(config.notifyFailed&&(notification.kind==notifications::TxError||notification.kind==notifications::Unconfirmed)&&page!=DiceView&&page!=PeopleView){notice(notification.kind==notifications::TxError?t("Radio TX error","Ошибка передачи по радио"):channels::isChannel(notification.message.destination)?t("No repeat heard","Повтор не услышан"):t("No delivery ACK","Нет подтверждения доставки"),warn);}}

 if(powerOffPending()){static bool shown=false;if(!shown){shown=true;wakeOnly=locked=false;wakeDisplay();draw();}return;} // drawn once: the board turns off
 if(bootPick&&page==RolePick&&now-bootPickAt>=bootPickMs){bootPick=false;change(homePage());}
 if(page==Game)gameTick(now);
 // Rolls from the web page or the app tumble on the screen too.
 if(dicer.rolls!=diceRolls){diceRolls=dicer.rolls;if(page==DiceView)diceRollAt=sheetRollAt=now;}
 if(page==DiceView&&dicer.events!=diceSeen){diceSeen=dicer.events;dirty=true;}
 if(dicer.notes!=diceNotes){diceNotes=dicer.notes;notice(dicer.note,dicer.out.failed?warn:accent);} // a sheet sent or received
 // A network found by the automatic search (NetFind.h): told once, the screen wakes.
 {static uint16_t netSeen=0;auto& s=netfind::state;if(s.found!=netSeen){netSeen=s.found;if(s.best!=255){auto& r=s.results[s.best];
  notice(t("Network nearby: ","Рядом сеть: ")+(r.place!=255?netfind::placeName(r.place)+" ":String())+"SF"+String(r.radio.sf)+t(" · Settings > Radio"," · Настройки › Радио"),info);
  hardware.beep();wakeOnly=false;wakeDisplay();lastInput=now;}}}
 chessTick();duelTick();tourTick();
 // Homing is used while walking without pressing keys: the screen stays on and unlocked.
 if((page==Homing||page==Motion)&&!locked)lastInput=now;
 // Motion start beeps once (at most every 5 s).
 if(page==Motion&&radar.moving&&!wasMoving&&now-motionBeepAt>5000){motionBeepAt=now;hardware.ping(1800,120);}
 wasMoving=page==Motion&&radar.moving;
 now=millis();
 if(config.autoLock&&now-lastInput>=config.autoLock*1000UL&&!locked){locked=true;dirty=true;}
#if defined(MM_BOARD_M9)
 mo::soundHud::tick(now);
 if(!wakeOnly&&meshRadio.dirty&&(shade::count()||banner::shown))alertLink::prune();
 if(locked||wakeOnly)closeAlerts();
 if(!energy::tick(now))return;
 // A saver transition can interrupt a compositor pass. Settle the actual page
 // once, including a partially slid toast, without changing the saved mode.
 static bool saving=false;
 if(saving!=energy::active){
  saving=energy::active;dirty=true;
  if(saving){mo::a.kind=mo::Idle;motionNoToast();}
 }
#if defined(MM_M9_PANEL_LAB)
 // The LCD scans independently of SPI. Apply the lowest supported scan rate
 // only while awake and preserve the user's engineering preset.
 if(!wakeOnly&&lab::hz!=(saving?lab::rates[0]:lab::preferredHz))lab::refresh(lab::preferredHz);
#endif
 bool bannerDue=banner::tick(now);
 bool shadeDue=shade::tick(now);

#else
 if(config.dimAfter&&now-lastInput>=config.dimAfter*1000UL){hardware.brightness(0);wakeOnly=true;}
#endif
#if defined(MM_BOARD_M9)
 compassUi::tick();
#endif
 // Ping: faster and higher as the signal strengthens (-85..-30 dBm, steeper when close); LoRa pings
 // once per new packet. A lost target gets a quiet low tick every 2 s instead of a stale ping.
 if(page==Homing&&!locked&&radarSound&&radar.tracking){float x=constrain((radar.fast+85)/55.f,0.f,1.f);
  if(!radarFresh()){if(radar.samples&&now-pingAt>=2000){pingAt=now;hardware.ping(300,30);}}
  else if(radar.focus.kind==RadarTarget::Lora){if(radar.samples!=pingedSamples){pingedSamples=radar.samples;hardware.ping(600+1000*x,60);}}
  else if(now-pingAt>=uint32_t(1200-1140*x*x)){pingAt=now;hardware.ping(600+1000*x,40);}}
 if(meshRadio.event!=eventSeen){eventSeen=meshRadio.event;bool incoming=eventSeen.startsWith("New message from ");if(page==Chat&&!incoming
#if !defined(MM_TOUCH_UI)
 &&(eventSeen.startsWith("No delivery")||eventSeen.startsWith("Radio TX")||eventSeen.startsWith("TX failed"))
#endif
 ){notice(eventLabel(eventSeen),eventSeen.startsWith("Delivered")?ok:eventSeen.startsWith("No delivery")||eventSeen.startsWith("Radio TX")?bad:accent);}}
 if(toast.length()&&now-toastAt>=3500){toast="";dirty=true;}
#if defined(MM_M9_PANEL_LAB)
 if(lab::active&&!shade::visible()){
  if(page==AdvancedView&&!locked&&!wakeOnly&&!farewell&&!powerOffPending()){
   if(!energy::active||now-mo::lastFrame>=100)lab::tick(now);
   return;
  }
  advanced::leave();
 }
#endif
 // The HUD clock, signal and battery change on every page.
 bool animate=!locked&&((page==Game&&gameAnimating())||page==Scope||page==Homing||page==Motion||page==PetView||(page==DiceView&&now-diceRollAt<DiceSpin+150)); // the sweep beam moves every frame
 // The network list refreshes itself while open; a scan briefly pauses traffic.
 if(page==NetList&&!locked&&internet.enabled&&(!internet.scannedAt||now-internet.scannedAt>20000)&&now-netScanAt>20000){netScanAt=now;internet.rescan();}
 // A dark screen is not drawn: a key lights it and redraws (and light sleep stays short).
 // E-paper (T5): no redraw every second - the clock shows minutes, so a new minute and the changes above redraw it,
 // and a 30 s refresh catches the slow values (battery, signal age). The animated pages above still redraw each frame.
#if defined(MM_BOARD_T5)
 {static long minute=-1;long m=long(time(nullptr)/60);if(m!=minute){minute=m;dirty=true;}static bool turned=false;if(turned!=config.rotate180){turned=config.rotate180;dirty=true;}}
 bool update=dirty||meshRadio.dirty||maps.dirty||internet.dirty||animate||now-lastDraw>=30000||(page==SpectrumView&&spectrum::fresh())||(page==PacketsView&&!packetFrozen&&!packetInfo&&packetDrawn!=packetlog::total());
#else
 uint32_t hudPeriod=1000;
#if defined(MM_BOARD_M9)
 // Lock screen shows minutes. Keep notifications and the minute roll-over immediate.
 if(locked&&energy::active){
  static time_t minute=-1;
  time_t current=time(nullptr)/60;
  if(current!=minute){dirty=true;minute=current;}
  hudPeriod=5000;
 }
#endif
 bool hudDue=now-lastDraw>=hudPeriod;
#if defined(MM_BOARD_M9) && defined(MM_M9_PANEL_LAB)
 if(idleDisplay::valid&&now-idleDisplay::checked<hudPeriod)hudDue=false;
#endif
 bool update=dirty||meshRadio.dirty||maps.dirty||internet.dirty||animate||hudDue||(page==SpectrumView&&spectrum::fresh())||(page==PacketsView&&!packetFrozen&&!packetInfo&&packetDrawn!=packetlog::total());
#endif
#if defined(MM_BOARD_T5)
 // E-paper: compose only when the panel can take the frame (a refresh is running or one is queued: the newest frame
 // would replace it anyway, and touch is hit-tested against the frame shown). Pages that only animate (radar sweep,
 // pet, dice) redraw at most once a second; a real change (dirty) keeps the 150 ms gap.
 bool changed=dirty||meshRadio.dirty||maps.dirty||internet.dirty;
 if(update&&(!paper::idle()||now-lastDraw<(changed?150u:1000u)))update=false;
#endif
#if MM_MOTION
 // A key is answered at once (the row diff sends only what changed); background changes wait for a motion to end,
 // so its frames keep their pace. A loading spinner steps eight times a second.
 uint32_t gap=dirty&&mo::inputFrame?40:150,spin=125;
#if defined(MM_BOARD_M9)
 // The panel takes a frame in about 16 ms: answer a key, or show a tile that has just arrived, at that pace.
 const bool mapPage=page==Map||page==TraceView;
 if((dirty&&mo::inputFrame)||(mapPage&&maps.dirty))gap=16;
 // A spinner step redraws the whole map. Step slower while the card is read, and let a camera move finish first.
 // At least one redraw a second keeps the tile requests alive (Maps::netTick drops them after 3 s).
 if(mapPage)spin=motionBusy(now)?1000:maps.sdPending()?250:125;
#endif
 if(!dirty&&motionBusy(now))update=false;
 if(!update&&spinnerShown&&!locked&&now-lastDraw>=spin)update=true,gap=spin;
#if !defined(MM_TOUCH_UI)
 if(chatScroll::moving()||(dirty&&page==Chat&&mo::chatStep)){update=true;gap=16;}
#endif
#else
 uint32_t gap=150;
#endif
#if defined(MM_BOARD_M9)
 if(page==TonesView&&tones::previewing())gap=50;
 if(advanced::animating(now)){update=true;gap=33;}
 if(wdui::animating()&&!motionBusy(now)){update=true;gap=dirty?gap:125;}
 if(field::flying()&&!motionBusy(now)){update=true;gap=45;}
 if(navigation.foreground&&(dirty||!motionBusy(now))&&compassUi::frame()!=compassUi::drawn){update=true;gap=compassUi::frameGap;}
#endif
#if defined(MM_BOARD_M9)
 if(shadeDue){update=true;gap=16;}
 // Throttle only presentation. Keep keys, incoming packets, fades and storage
 // serviced every loop, and retain dirty flags until the next eligible frame.
 if(energy::active){
  if(!energy::refresh&&(now-lastDraw<100||now-mo::lastFrame<100))return;
  if(bannerDue)update=true;
  if(dirty||shadeDue||bannerDue)gap=100;
 }
 if(energy::refresh){update=true;gap=0;}
#if defined(MM_M9_PANEL_LAB)
 if(update&&!wakeOnly&&now-lastDraw>=gap){
  bool timerOnly=!shadeDue&&!bannerDue&&!dirty&&!meshRadio.dirty&&!maps.dirty&&!internet.dirty&&!animate&&
                 !energy::refresh&&!spinnerShown&&!uiMotionBusy()&&hudDue&&
                 (locked||page==Home||page==Folder);
  if(!timerOnly)idleDisplay::valid=false;
  else if(idleDisplay::unchanged(now))update=false;
  if(update)idleDisplay::drawn++;
 }
#endif
#endif
if(update&&!wakeOnly&&now-lastDraw>=gap){draw();
#if defined(MM_BOARD_M9)
 energy::painted();
#endif
 lastDraw=now;dirty=false;meshRadio.dirty=false;maps.dirty=false;radar.dirty=false;internet.dirty=false;}
#if MM_MOTION
#if defined(MM_BOARD_M9)
 else if(energy::active)return; // no independent animation frames between draws
 else if(!wakeOnly&&bannerDue&&!locked)banner::present(now);
#endif
 else if(!wakeOnly)motionTick(now); // the next frame of a motion under way: one frame per tick, the radio is served between them
#endif
}

#if defined(MM_BOARD_M9) && defined(MM_UI_PREVIEW)
uint64_t previewThread(unsigned i){return i<conversationCount?conversations[i]:UINT64_MAX;}
String previewReactions(unsigned i){return inbox::reactionSummary(meshRadio.history[i]);}
void previewMotion(uint8_t mode){mo::mode=mode;}
bool previewSway(){return mo::grid::swayOn;}
uint32_t previewFrameCount(){return mo::frames;}
uint8_t previewSaver(uint8_t policy){uint8_t was=energy::policy;energy::policy=policy;energy::sample(millis(),true);dirty=true;return was;}
#endif
#if defined(MM_BOARD_T5) && defined(MM_UI_PREVIEW)
void previewEdition(time_t stamp,bool portrait,bool activity){
 using namespace paperui::gazette;
 demoClock=stamp;uiPortrait=portrait;dirty=true;
 if(activity){
  today.repeaters=4;today.fresh=9;
  for(unsigned i=0;i<20;i++)today.hours[i]=(i*i*13+3)%23+i/2;
 }
}
#endif
