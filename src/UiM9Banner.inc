// A large banner of an incoming message, under the status bar of the M9.
//
// The card is painted once per message into a sprite. A frame of its motion puts back the page kept from the last
// draw() and lays the sprite, its shadow and the timer over it, so the page is not redrawn while the card moves:
//  - draw(): inside the UI's draw(), after the page and its overlays, before motionPresent();
//  - tick(now): once per uiTick; true when a frame of the banner is due;
//  - present(now): that frame, when draw() does not run in this tick, in place of motionTick() (a page motion under
//    way advances with it). Without present() a redraw by draw() shows the same picture.
// Nothing here waits. The keys, the lock screen and the rules of what to announce belong to the caller.
namespace banner {
constexpr int X=8,Rest=25,Width=304,MaxHeight=89,Radius=13,Shade=6;
constexpr int TextX=58,TextWidth=Width-TextX-13,Pitch=14,MaxLines=3;
constexpr int UnderRows=MaxHeight+Shade+14;                                 // rows of the page kept, from the status bar down
constexpr uint16_t In=520,Out=230,FadeIn=170,FadeOut=150,Swap=190;          // ms
constexpr uint32_t Life=6000,MentionLife=9000;
const uint16_t face=rgb(0x202c3a),edge=rgb(0x3a4958),track=rgb(0x33414f);

#if MM_M9_EXTERNAL_OBJECTS
ChatMessage& current=m9Storage<ChatMessage>();
#else
ChatMessage current;
#endif
uint16_t *sprite=nullptr,*before=nullptr,*under=nullptr; // the card, the card it replaces, the page under it
bool shown=false,leaving=false,fresh=false,kept=false,named=false; // fresh: not drawn yet; kept: under holds the page
int height=0,oldHeight=0;
float from=0;                                             // where the current slide or fade began: 0 hidden, 1 at rest
uint32_t movedAt=0,liveAt=0,swapAt=0,painted=0;           // swapAt 0: no replacement under way

const ChatMessage& message(){return current;}
bool visible(){return shown&&!leaving;}
// Several clocks are read in one uiTick: a moment slightly ahead of now counts as now.
uint32_t since(uint32_t at,uint32_t now){int32_t d=int32_t(now-at);return d>0?d:0;}
bool animated(){return mo::enabled()&&!energy::active&&under;}
bool sliding(){return animated()&&mo::mode==mo::Full;}
uint32_t life(){return named?MentionLife:Life;}
void reset(){
 if(shown)dirty=true;
 shown=leaving=fresh=kept=false;swapAt=0;
}
bool allocate(){
 static bool tried=false;if(tried)return under;tried=true;
 sprite=mo::buffer(Width*MaxHeight*2);before=mo::buffer(Width*MaxHeight*2);under=mo::buffer(mo::W*UnderRows*2);
 if(!sprite||!before||!under){free(sprite);free(before);free(under);sprite=before=under=nullptr;}
 return under;
}

// How far out the card is; the spring passes 1 by a few pixels before it settles.
float place(uint32_t now){
 if(!animated())return leaving?0:1;
 uint32_t age=since(movedAt,now);bool slide=sliding();
 if(leaving){uint16_t ms=slide?Out:FadeOut;return age>=ms?0:from*(1-motion::EaseIn(float(age)/ms));}
 uint16_t ms=slide?In:FadeIn;if(age>=ms)return 1;
 return from+(1-from)*(slide?motion::spring(age*.001f,.74f,.34f):motion::EaseOut(float(age)/ms));
}
bool moving(uint32_t now){
 if(!shown||fresh||!animated())return false;
 return since(movedAt,now)<(leaving?sliding()?Out:FadeOut:sliding()?In:FadeIn)||(swapAt&&since(swapAt,now)<Swap);
}

// --- The card ------------------------------------------------------------------------------------------------
// Control characters as spaces, runs of them as one; lines only where asked, never empty ones. A damaged UTF-8
// sequence (a name cut at its 24 bytes) is dropped, and "@[name]" reads "@name".
String tidy(const String& raw,bool lines){
 String out;out.reserve(raw.length());bool space=false,row=false;int skip=-1,name=-1;
 for(unsigned i=0;i<raw.length();i++){
  char c=raw[i];uint8_t b=c;
  if(b<=' '||b==127){space=true;row|=lines&&c=='\n';continue;}
  unsigned more=b<0x80?0:b>=0xc2&&b<0xe0?1:(b&0xf0)==0xe0?2:b>=0xf0&&b<0xf5?3:4,k=1;
  while(more<4&&k<=more&&i+k<raw.length()&&(uint8_t(raw[i+k])&0xc0)==0x80)k++;
  if(k<=more)continue; // also a stray continuation byte
  if(lines&&c=='@'&&i+1<raw.length()&&raw[i+1]=='['){int end=raw.indexOf(']',i);if(end>0){name=end;skip=i+1;}}
  if(int(i)==skip||int(i)==name)continue;
  if(space&&out.length())out+=row?'\n':' ';
  space=row=false;out+=raw.substring(i,i+more+1);i+=more;
 }
 return out;
}
String sender(const ChatMessage& m){String name=tidy(m.name,false);return name.length()?name:tidy(nameOf(m.source),false);}
// The first letter or emoji of the name; variation selectors and other marks before it are skipped.
void portrait(int cx,int cy,const ChatMessage& m){
 uint64_t id=m.source;uint16_t hue=avatarHues[(id^id>>17^id>>41)%8];
 g().fillCircle(cx,cy,18,hue);
 String name=sender(m);unsigned i=0,at=0;uint32_t cp=0;
 while(i<name.length()){at=i;cp=nextCp(name,i);if(cp>' '&&cp!='@'&&cp!='#'&&!emoji::modifier(cp))break;cp=0;}
 int e=cp>=0x203c?emoji::find(cp):-1;uint8_t px[emoji::Size*emoji::Size];
 if(e>=0&&emoji::decode(e,px)){
  emoji::draw(px,cx-emoji::Size,cy-emoji::Size,emoji::Size*2,[](int x,int y,uint8_t v){g().drawPixel(x,y,rgb(emoji::palette[v-1]));});
  return;
 }
 bool letter=cp&&cp<0x800;
 textCenter(cx+(letter?0:1),cy+(letter?7:5),!cp?String("?"):letter?initial(name.substring(at)):name.substring(at,i),ink,letter?big:bold);
}
unsigned layout(String* rows){
 unsigned n=wrap(tidy(bubbleText(current),true),rows,MaxLines+1,TextWidth);
 if(n>MaxLines){
  String& last=rows[MaxLines-1];last.trim();
  last=measure(last+"...")<=TextWidth?last+"...":fit(last+"....",TextWidth);n=MaxLines;
 }
 return n;
}
int heightFor(unsigned rows){return 61+(int(max(1u,rows))-1)*Pitch;}
// Paints the content at its place at rest.
void paint(const String* rows,unsigned n){
 const ChatMessage& m=current;
 auto& d=g();const int x=X,y=Rest,left=x+TextX,right=x+Width-13;
 portrait(x+31,y+28,m);
 if(named){d.fillCircle(x+46,y+42,9,face);d.fillCircle(x+46,y+42,7,warn);textCenter(x+47,y+46,"@",bg);}
 // Where from, and when.
 bool channel=channels::isChannel(m.destination),room=!channel&&isRoom(m.source);
 const channels::Channel* c=channel?meshRadio.channel(m.destination):nullptr;
 bool closed=c&&!channels::isPublic(c->secret)&&!channels::isHashtag(*c);
 uint16_t tint=channel?closed?violet:accent:room?warn:info;
 String where=channel?nameOf(m.destination):room?nameOf(m.source):String(t("Direct message","Личное сообщение"));
 if(where.startsWith("#"))where=where.substring(1);
 String when=timeText(m.timestamp);if(!when.length())when=t("now","сейчас");
 icon(channel?closed?IcLock:IcHash:room?IcRoom:IcPerson,left+5,y+12,6,tint,face);
 textRight(right,y+16,when,dim,small);
 text(left+15,y+16,fit(where,right-measure(when,small)-10-left-15),tint);
 // Who, and the key that opens this message.
 String open=t("Open","Открыть");int key=right-measure(open,small)-23;
 d.fillRoundRect(key,y+20,19,15,4,line);m9Legend("MSG",key+9,y+27,true);
 text(key+23,y+31,open,dim,small);
 text(left,y+32,fit(sender(m),key-left-8,bold),ink,bold);
 for(unsigned i=0;i<n;i++)text(left,y+48+i*Pitch,rows[i],ink);
}
// The canvas is borrowed for the painting: its pixels wait in the sprite and change places with the card.
// The page motions find a focused row by its exact colours (mo::plain, mo::fill), so the card's differ by a bit.
void render(const String* rows,unsigned n){
 auto* pixels=g().getBuffer()+Rest*mo::W+X;
 for(int y=0;y<MaxHeight;y++)memcpy(sprite+y*Width,pixels+y*mo::W,Width*2);
 g().fillRect(X,Rest,Width,MaxHeight,face);
 paint(rows,n);
 for(int y=0;y<MaxHeight;y++){
  uint16_t *a=pixels+y*mo::W,*b=sprite+y*Width;
  for(int x=0;x<Width;x++){
   uint16_t c=a[x];a[x]=b[x];
   b[x]=c==bg||c==card||c==cardHi||c==accent?uint16_t(c^0x0020):c;
  }
 }
}

// --- Frames --------------------------------------------------------------------------------------------------
void keep(){memcpy(under,g().getBuffer()+mo::Bar*mo::W,mo::W*UnderRows*2);kept=true;}
void compose(uint32_t now){
 using namespace motion;
 float p=place(now);bool slide=sliding();painted=now;
 if(p<=0)return;
 uint32_t opacity=slide?32:alpha(p);
 float s=swapAt&&animated()?min(1.f,float(since(swapAt,now))/Swap):1;s=Ease(s);
 uint32_t swap=alpha(s);int h=lerp(oldHeight,height,s);if(swap>=32){h=height;swapAt=0;}
 int y=slide?mo::Bar-h-Shade-2+lroundf((Rest-mo::Bar+h+Shade+2)*p):Rest;
 auto* pixels=g().getBuffer();
 const mo::Rect box={X,int16_t(y),Width,int16_t(h)},inner={X+1,int16_t(y+1),Width-2,int16_t(h-2)};
 // The time left, along the bottom of the card.
 const int bar0=Radius,barWidth=Width-2*Radius;
 uint32_t age=since(liveAt,now);int filled=leaving||age>=life()?0:lroundf(barWidth*(1-float(age)/life()));
 const uint16_t tint=named?warn:uint16_t(accent^0x0020);
 int bottom=min<int>(y+h+Shade+3,mo::Bar+UnderRows);
 for(int row=max<int>(y-Shade,mo::Bar);row<bottom;row++){
  uint16_t* out=pixels+row*mo::W;
  mo::Span o=mo::span(box,Radius,row);bool on=row>=y&&row<y+h;
  // Six rings, each a little darker towards the card, 3 px lower than it.
  for(int i=Shade;i>0;i--){
   mo::Rect ring={int16_t(X-i),int16_t(y+3-i),int16_t(Width+2*i),int16_t(h+2*i)};mo::Span q=mo::span(ring,Radius+i,row);
   if(q.x1<=q.x0)continue;uint32_t k=max<uint32_t>(1,(4*opacity)>>5);
   int a=on?o.x0+1:q.x1,b=on?o.x1-1:q.x1;
   for(int x=max(0,q.x0);x<min(a,q.x1);x++)out[x]=blend(out[x],0,k);
   for(int x=max(b,q.x0);x<min(mo::W,q.x1);x++)out[x]=blend(out[x],0,k);
  }
  if(!on)continue;
  int line0=row-y;mo::Span in=mo::span(inner,Radius-1,row);
  const uint16_t *a=sprite+line0*Width,*b=before+line0*Width;
  bool timer=line0==h-6||line0==h-5;
  // The outline's end pixel covers its part of the corner.
  int corner=line0<Radius?Radius-1-line0:line0>=h-Radius?line0-(h-Radius):-1;uint32_t cover=32;
  if(corner>=0){float d=Radius-sqrtf(float(Radius*Radius)-(corner+.5f)*(corner+.5f));cover=alpha(max(.25f,1-(d-floorf(d))));}
  auto put=[&](int x,uint16_t c,uint32_t k){out[x]=k>=32?c:blend(out[x],c,k);};
  if(opacity>=32&&swap>=32&&!timer&&in.x1>in.x0)memcpy(out+in.x0,a+in.x0-X,(in.x1-in.x0)*2);
  else for(int x=in.x0;x<in.x1;x++){
   int i=x-X;uint16_t c=a[i];if(swap<32)c=blend(b[i],c,swap);
   if(timer&&i>=bar0&&i<bar0+barWidth)c=i-bar0<filled?tint:track;
   put(x,c,opacity);
  }
  int l=in.x1>in.x0?in.x0:o.x1,r=in.x1>in.x0?in.x1:o.x1;
  for(int x=o.x0;x<l;x++)put(x,edge,x==o.x0?cover*opacity/32:opacity);
  for(int x=r;x<o.x1;x++)put(x,edge,x==o.x1-1?cover*opacity/32:opacity);
 }
}
// Without the buffers (no PSRAM left) the card stands still: every draw() paints it.
void still(){
 String rows[MaxLines+1];unsigned n=layout(rows);
 panel(X,Rest+3,Width,height,bar,Radius);panel(X,Rest,Width,height,face,Radius);
 g().drawRoundRect(X,Rest,Width,height,Radius,edge);paint(rows,n);
}
// One frame of the panel at a time, at the pace of motionTick().
bool due(uint32_t now){
#if defined(MM_M9_PANEL_LAB)
 if(hardware.panelTeReady())return hardware.panelTeEdges()-mo::frameEdge>=hardware.panelTeMode();
 if(mo::intervalUs)return int32_t(mo::usNow()-mo::nextFrameUs)>=0;
#endif
 return int32_t(now-mo::lastFrame)>=15;
}

// --- For Ui.cpp ----------------------------------------------------------------------------------------------
// A message that arrives while a card is out takes its place: the card stays, its content cross-fades.
void incoming(const ChatMessage& m,bool mention){
 uint32_t now=millis();bool again=shown&&!fresh;
 if(again&&leaving){from=place(now);movedAt=now;}
 current=m;named=mention;
 String rows[MaxLines+1];unsigned n=layout(rows);
 if(allocate()){
  if(again){uint16_t* old=before;before=sprite;sprite=old;oldHeight=height;swapAt=now;}
  height=heightFor(n);render(rows,n);
 }else height=heightFor(n);
 shown=true;leaving=false;liveAt=now;
 if(!again){fresh=true;from=0;swapAt=0;}
 if(!again||!under)dirty=true;
}
// Sends the card back up; reset() takes it away at once.
void dismiss(){
 if(!shown||leaving)return;if(fresh){reset();return;}
 uint32_t now=millis();from=place(now);movedAt=now;leaving=true;
}
void draw(){
 if(!shown)return;
 uint32_t now=millis();
 if(fresh){fresh=false;movedAt=now-12;liveAt=now;} // it sets off with the frame that first shows it, already moving
 if(!under){still();return;}
 keep();compose(now);
}
bool tick(uint32_t now){
 if(!shown||fresh)return false;
 if(!leaving&&since(liveAt,now)>=life())dismiss();
 if(leaving&&(place(now)<=0||!under)){reset();return false;} // the page is drawn once more, without it
 if(!under)return false;
 if(moving(now))return due(now);
 return since(painted,now)>=(sliding()?125u:animated()?250u:1000u); // the timer
}
void present(uint32_t now){
 if(!shown||!kept||!mo::panel){dirty=true;return;}
 memcpy(g().getBuffer()+mo::Bar*mo::W,under,mo::W*UnderRows*2);
 compose(now);mo::hold(now);mo::frame(now);
}
}
