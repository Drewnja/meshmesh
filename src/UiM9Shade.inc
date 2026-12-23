// The notification shade of the M9: a sheet pulled down over any page. Quick settings on top (quickpanel, 78 px),
// under them recent messages and restored unread history, stacked by author and chat. Included by Ui.cpp inside its namespace,
// after UiM9QuickPanel.inc.
//
// The messages are copies: the history may trim or lose them, and dismissing one never touches the history.
// The caller routes the keys and the frames:
//  - tick(now): on every uiTick; true when a frame is due. Everything moves on springs over the real time, nothing waits;
//  - cached(): inside draw(), before the page is painted; true: skip the page, the sheet lies over a kept picture of it;
//  - draw(): after the page and statusBar(), before the toast and motionPresent(). The status bar stays as drawn.
// The compositor (mo) only sends the rows that differ: the page's marks are settled, so it starts no motion of its own.
bool shadeOpenChat(const ChatMessage& m);            // opens its chat at the message; false: not possible (it says why)
bool shadeMute(const ChatMessage& m,unsigned hours); // mutes its chat; 0: forever; false: not saved (it says why)
namespace shade {
constexpr unsigned Max=64,Slots=Max+8;                    // live ones and those still flying away
constexpr int W=mo::W,Top=mo::Bar,Foot=mo::Foot,View=Foot-Top; // the sheet's window: 199 rows
constexpr int Quick=78,ListY=Quick+20,CardX=8,CardW=304,Round=10,Corner=14;
constexpr int TextX=42,TextW=CardW-TextX-12,Pitch=14,MaxLines=6,Gap=6;
constexpr int ButtonW=78,TrayW=2*(ButtonW+Gap);
constexpr uint32_t FlyMs=250,FadeMs=140;

// A critically damped spring, exact for any step of time: a late frame lands where it should.
struct Spring {
 float v=0,to=0,speed=0;
 void jump(float x){v=to=x;speed=0;}
 bool step(float s,float w,float e,float still){ // e: exp(-w*s)
  if(v==to&&!speed)return false;
  float d=v-to,c=speed+w*d;v=to+(d+c*s)*e;speed=(speed-w*c*s)*e;
  if(fabsf(v-to)<still&&fabsf(speed)<still*30){v=to;speed=0;}
  return true;
 }
};
struct Item {
 ChatMessage m;uint32_t serial=0,arrived=0,leftAt=0; // serial 0: a free slot
 bool mention=false,quiet=false,leaving=false,placed=false,direct=true;
 uint8_t depth=0,of=1,lines=0;uint16_t at[MaxLines]={};char rows[320]={};
 Spring y,h,x,inset,show,lit,fade; // show: the text of a card (0: a card under its stack), fade: its presence
};
Item (&items)[Slots]=
#if MM_M9_EXTERNAL_OBJECTS
 m9Table<Item,Slots>();
#else
 *new Item[1][Slots];
#endif
uint8_t order[Max],seq[Max],stops[Max];                  // newest first; as laid out; those a key can reach
unsigned total=0,stopCount=0,stackCount=0;
uint32_t serials=0,focused=0,expanded=0;                 // serials: the focused message, any message of the open stack
bool shown=false,closing=false,buttons=false,tray=false,stale=false,moving=false;
int choice=0;                                            // of the tray: 8 hours, forever
float phase=0;
Spring open,scroll,tall,ringY,ringH,ringOn,blank;
uint32_t stepped=0,keptAt=0;
uint16_t* under=nullptr;                                 // the page under the sheet; rows 0..20: the live status bar
bool kept=false,skip=false;Page keptPage=Home;mo::Frame keptMarks;

uint8_t level(){return mo::enabled()&&!energy::active?mo::mode:uint8_t(mo::Off);}
unsigned count(){return total;}
bool visible(){return shown;}
Item* find(uint32_t serial){if(serial)for(auto& it:items)if(it.serial==serial&&!it.leaving)return &it;return nullptr;}
uint64_t chatOf(const Item& it){return inbox::chatOf(it.m);}
// One author in one chat. A contact may rename itself; in a channel or a room the name is the author.
bool together(const Item& p,const Item& q){return chatOf(p)==chatOf(q)&&(p.direct?q.direct:!strcmp(p.m.name,q.m.name));}
bool isOpen(const Item& it){Item* e=find(expanded);return e&&it.of>1&&together(*e,it);}
int cardHeight(int lines){return 24+Pitch*max(1,lines);}

void shape(Item& it,const String& value){
 String text=value,rows[MaxLines+1];text.replace("\n"," ");
 unsigned n=wrap(text,rows,MaxLines+1,TextW),used=0;
 if(n>unsigned(MaxLines)){n=MaxLines;rows[n-1]=fit(rows[n-1]+"...",TextW);}
 it.lines=0;
 for(unsigned i=0;i<n&&used+rows[i].length()<sizeof it.rows;i++){
  it.at[it.lines++]=used;memcpy(it.rows+used,rows[i].c_str(),rows[i].length()+1);used+=rows[i].length()+1;
 }
}
void hush(){for(unsigned i=0;i<total;i++){auto& it=items[order[i]];uint64_t id=chatOf(it);const auto* c=meshRadio.channel(id);
 it.quiet=inbox::mode(id)==inbox::Silent||(c&&c->policy.muted&&inbox::mode(id)==inbox::Default);}}

// Where everything belongs now. The springs take it there; a card new on the sheet starts just above its place.
bool sliding=false;
bool controlsValid=false,footValid=false;
bool reuseStatus(){return moving||quickpanel::unfinished;}

void layout(){
 sliding=false;footValid=false;
 stopCount=stackCount=0;unsigned n=0;int y=ListY;bool taken[Max]={};
 for(unsigned i=0;i<total;i++)if(!taken[i]){
  unsigned from=n;
  for(unsigned j=i;j<total;j++)if(!taken[j]&&together(items[order[i]],items[order[j]])){taken[j]=true;seq[n++]=order[j];}
  Item& head=items[seq[from]];const unsigned size=n-from;++stackCount;
  for(unsigned j=from;j<n;j++)items[seq[j]].of=size;
  const bool wide=isOpen(head);
  if(!wide)for(unsigned j=from+1;j<n;j++)if(items[seq[j]].serial==focused)focused=head.serial;
  int tallest=0,headY=y;
  for(unsigned j=from;j<n;j++){
   Item& it=items[seq[j]];const unsigned k=j-from;const bool layer=k&&!wide,focus=!buttons&&it.serial==focused;
   it.depth=k;
   int h=layer?tallest:cardHeight(focus?it.lines:min<int>(2,it.lines)),at=layer?headY+4*min(k,2u):y;
   if(!k)tallest=h;
   if(!it.placed){it.placed=true;it.y.jump(at-(layer?0:26));it.h.jump(h);it.x.jump(0);it.inset.jump(layer?7*min(k,2u):0);it.show.jump(!layer);it.lit.jump(0);it.fade.jump(0);}
   it.y.to=at;it.h.to=h;it.inset.to=layer?7*min(k,2u):0;it.show.to=!layer;it.lit.to=focus;it.fade.to=1;it.x.to=focus&&tray?-TrayW:0;
   if(!layer){stops[stopCount++]=seq[j];y+=h+Gap;}
  }
  if(!wide)y+=4*min(size-1,2u);
 }
 Item* f=buttons?nullptr:find(focused);
 blank.to=!total;
 const int content=total?y+2:Quick+62;
 // The first card keeps the buttons in view. Past it they leave whole and the list takes the screen.
 float s=scroll.to;
 if(!f||f->serial==items[stops[0]].serial)s=0;
 if(f){
  int top=f->y.to-6,bottom=f->y.to+f->h.to+8+(f->of>1&&!isOpen(*f)?4*min(f->of-1,2):0);
  if(bottom-s>View)s=max(bottom-View,f->depth||stops[0]!=f-items?Quick:0);
  if(top<s)s=top;
 }
 scroll.to=max(0.f,min(s,float(max(0,content-View))));
 tall.to=content+10>=View?View+Corner+2:content+10;
 if(f){
  if(ringOn.v<.05f){ringY.jump(f->y.v);ringH.jump(f->h.v);}
  ringY.to=f->y.to;ringH.to=f->h.to;
 }
 ringOn.to=f&&!tray;stale=moving=true;
}
// All springs one step on; true: something moved.
bool advance(uint32_t ms){
 const bool full=level()==mo::Full,off=level()==mo::Off;const float s=ms*.001f;
 bool any=false;
 auto run=[&](Spring& p,float w,float e,float still){if(full)any|=p.step(s,w,e,still);else if(p.v!=p.to||p.speed){p.jump(p.to);any=true;}};
 const float slow=17,quick=24,eSlow=expf(-slow*s),eQuick=expf(-quick*s);
 // One reversible timeline. A spring used to spend its last 100 ms
 // moving less than a pixel, then repaint the entire page to settle.
 if(open.v!=open.to){
  phase=off?open.to:constrain(phase+(closing?-1.f:1.f)*ms/(full?310.f:160.f),0.f,1.f);
  open.v=phase*phase*(3-2*phase);any=true;
 }
 for(Spring* p:{&scroll,&tall})run(*p,slow,eSlow,.3f);
 for(Spring* p:{&ringY,&ringH})run(*p,slow,eSlow,.3f); // at the pace of the cards
 run(ringOn,quick,eQuick,.02f);run(blank,slow,eSlow,.02f);
 const uint32_t now=millis(),fly=full?FlyMs:off?0:FadeMs;
 for(auto& it:items)if(it.serial){
  if(it.leaving){any=true;if(int32_t(now-it.leftAt)>=int32_t(fly)){it.leaving=false;it.serial=0;}continue;}
  for(Spring* p:{&it.y,&it.h})run(*p,slow,eSlow,.3f);
  run(it.x,quick,eQuick,.3f);run(it.inset,slow,eSlow,.2f);
  for(Spring* p:{&it.show,&it.lit,&it.fade})run(*p,quick,eQuick,.02f);
 }
 return any;
}

void finish(){
 sliding=false;
 for(auto& it:items)if(it.leaving){it.leaving=false;it.serial=0;}
 shown=closing=tray=buttons=stale=moving=kept=skip=false;expanded=0;open.jump(0);phase=0;dirty=true;
}
void reset(){if(shown){quickpanel::leave();finish();}}
void close(){
 sliding=false;
 quickpanel::leave();
 if(level()==mo::Off){finish();return;}
 closing=stale=moving=true;open.to=0;stepped=millis();advance(12);
 if(tray){tray=false;layout();}
}
void toggle(){
 if(shown&&!closing){close();return;}
 if(!shown){
  if(!under)under=mo::buffer(W*mo::H*2);
  shown=true;kept=skip=tray=false;expanded=0;choice=0;mo::soundHud::visible=false;
  focused=total?items[order[0]].serial:0;buttons=!total; // the newest stack, or the buttons
  hush();scroll.jump(0);layout();
  for(unsigned i=0;i<total;i++){auto& it=items[order[i]];for(Spring* p:{&it.y,&it.h,&it.x,&it.inset,&it.show,&it.lit,&it.fade})p->jump(p->to);}
  for(Spring* p:{&scroll,&tall,&ringY,&ringH,&ringOn,&blank})p->jump(p->to);
  open.jump(0);phase=0;
 }
 closing=false;open.to=1;stale=moving=true;stepped=millis();advance(12); // the first frame already moves
 if(!under){open.jump(1);phase=1;}
}
// Takes a message off the list: at once from the count, with a flight from the screen.
void drop(unsigned place,bool fly,uint32_t delay=0){
 Item& it=items[order[place]];
 memmove(order+place,order+place+1,(total-place-1)*sizeof *order);--total;
 if(!fly||!shown||closing||level()==mo::Off){it.serial=0;return;}
 it.leaving=true;it.leftAt=millis()+delay;it.y.jump(it.y.v-scroll.v); // it no longer scrolls with the list
}
void incoming(const ChatMessage& m,bool mention,bool restoring=false){
 if(m.outgoing||m.game)return;
 for(unsigned i=0;i<total;i++){const auto& o=items[order[i]].m;
  if(o.source==m.source&&o.destination==m.destination&&o.session==m.session&&o.id==m.id&&!strcmp(o.text,m.text))return;}
 if(total==Max)drop(Max-1,false);
 Item* it=nullptr;
 for(auto& s:items)if(!s.serial){it=&s;break;}
 if(!it)for(auto& s:items)if(s.leaving&&(!it||int32_t(s.leftAt-it->leftAt)<0))it=&s; // the longest flight ends early
 if(!it)return;
 it->m=m;it->serial=++serials?serials:++serials;it->arrived=millis();it->mention=mention;
 it->leaving=it->placed=false;it->of=1;it->depth=0;
 it->direct=!channels::isChannel(m.destination)&&!isRoom(m.source);shape(*it,bubbleText(m));
 memmove(order+1,order,total*sizeof *order);order[0]=it-items;++total;if(!restoring)hush();
 if(shown){
  if(!buttons&&!find(focused)){tray=false;focused=it->serial;}
  layout();if(level()!=mo::Full)advance(16);
 }
}
// A chat read elsewhere: its messages leave the list.
void forget(uint64_t chat){
 for(unsigned i=total;i--;)if(chatOf(items[order[i]])==chat)drop(i,false);
 if(!shown)return;
 if(!find(focused)){focused=total?items[order[0]].serial:0;tray=false;if(!total)buttons=true;}
 layout();
}

int stopOf(uint32_t serial){for(unsigned i=0;i<stopCount;i++)if(items[stops[i]].serial==serial)return i;return -1;}
void dismiss(Item& it){
 const bool whole=!isOpen(it);const int at=stopOf(it.serial);
 // The next card takes the focus, or the one above the last.
 focused=at+1<int(stopCount)?items[stops[at+1]].serial:at>0?items[stops[at-1]].serial:0;
 uint32_t rest=0;for(unsigned i=0;i<total;i++){auto& o=items[order[i]];if(o.serial!=it.serial&&together(o,it)){rest=o.serial;break;}}
 if(!whole&&it.serial==expanded)expanded=rest;
 if(!whole)for(unsigned i=0;i<total;i++)if(items[order[i]].serial==it.serial){drop(i,true);break;}
 if(whole){
  const uint64_t chat=chatOf(it);char name[sizeof it.m.name];strcpy(name,it.m.name);const bool direct=it.direct;
  for(unsigned i=total;i--;){auto& o=items[order[i]];
   if(chatOf(o)==chat&&(direct?o.direct:!strcmp(o.m.name,name)))drop(i,o.depth<3,min<uint32_t>(o.depth,2)*45);} // the cards under it follow
 }
 if(!total){buttons=true;focused=0;}
 if(Item* f=find(focused)){ringY.jump(f->y.v);ringH.jump(f->h.v);} // the ring comes up with the next card
 layout();
}
void openChat(Item& it){
 const uint64_t chat=chatOf(it);
 if(!shadeOpenChat(it.m))return;
 reset();forget(chat); // the page motion starts from the sheet as it is on the panel
}
// true: the key is spent. HOME, MSG, MAP and the settings key close the sheet and go on to the page.
bool key(int k){
 if(!shown)return false;
 if(closing){reset();return false;}
 sliding=false;footValid=false;stale=true;
 if(k==KeyHome||k==KeyMsg||k==KeyMap||k==KeySet){
  if(page==(k==KeyHome?homePage():k==KeyMsg?Threads:k==KeyMap?Map:Settings)){close();return true;}
  reset();return false;
 }
 if(k==KeyMic)return false;
 if(buttons){
  if(quickpanel::key(k==Erase?int(KeyBack):k)||!shown)return true;
  if(k!=KeyDown){close();return true;}
  if(total){buttons=false;focused=items[order[0]].serial;layout();}
  return true;
 }
 Item* f=find(focused);if(!f){buttons=true;layout();return true;}
 const int at=stopOf(focused);
 if(tray){
  if(k==KeyLeft||k==KeyUp)choice=0;
  else if(k==KeyRight||k==KeyDown)choice=1;
  else if(k==Enter){if(!shadeMute(f->m,choice?0:8))return true;tray=false;hush();}
  else if(k==KeyBack||k==Erase)tray=false;
  else return true;
  layout();return true;
 }
 switch(k){
 case KeyUp:
  if(at>0)focused=items[stops[at-1]].serial;
  else{buttons=true;quickpanel::focus();}
  break;
 case KeyDown:if(at+1<int(stopCount))focused=items[stops[at+1]].serial;break;
 case KeyLeft:tray=true;choice=0;break;
 case KeyRight:dismiss(*f);return true;
 case KeyHold:openChat(*f);return true;
 case Enter:
  if(f->of<2||isOpen(*f)){openChat(*f);return true;}
  expanded=focused;break;
 case KeyBack:case Erase:
  if(!isOpen(*f)){close();return true;}
  expanded=0;break;
 default:return true;
 }
 layout();return true;
}

// --- Drawing -------------------------------------------------------------------------------------------------------
// Two initials, or the emoji the name begins with.
String letters(const String& name){
 unsigned i=0;if(!name.length())return "?";
 uint32_t cp=nextCp(name,i);if(cp>=0x203c&&emoji::find(cp)>=0)return name.substring(0,i);
 String out=initial(cp=='#'?name.substring(i):name);
 for(;i<name.length();){char c=name[i];nextCp(name,i);
  if(strchr(" _-./",c)&&i<name.length()){String next=initial(name.substring(i));if(next!="?"&&(uint8_t(next[0])>=128||isalnum(next[0])))return out+next;}}
 return out;
}
void smallBell(int x,int y,uint16_t c,uint16_t base){
 auto& d=g();d.fillRoundRect(x-3,y-4,7,7,3,c);d.drawFastHLine(x-4,y+2,9,c);d.drawFastHLine(x-1,y+4,3,c);
 d.drawLine(x-5,y-4,x+3,y+4,base);d.drawLine(x-4,y-4,x+4,y+4,c);
}
// Horizontal runs keep consecutive writes in the same PSRAM cache line.
// GFX fillRect/fillRoundRect walk the 320-wide canvas a column at a time.
void surface(int x,int y,int w,int h,uint16_t color){
 auto* px=g().getBuffer();
 for(int j=max(0,-y);j<min(h,mo::H-y);++j){
  int pad=mo::inset(j,h,Round),left=max(0,x+pad),right=min(W,x+w-pad);
  if(left<right)std::fill(px+(j+y)*W+left,px+(j+y)*W+right,color);
 }
}
constexpr int LabelRows=28;
int trayLook=-1;
void trayButton(int x,int y,int h,const String& name,uint16_t hue,bool focus,const uint16_t* label=nullptr){
 if(x>=W)return;
 uint16_t fill=focus?hue:motion::blend(bg,hue,9);surface(x,y,ButtonW,h,fill);
 int mid=y+h/2;
 if(label){
  for(int row=0;row<LabelRows;row++){
   int dy=mid-LabelRows/2+row;
   if(dy>=Top&&dy<Foot)memcpy(g().getBuffer()+dy*W+x,label+row*ButtonW,min(ButtonW,W-x)*2);
  }
  if(focus)ring(x,y,ButtonW,h,Round,ink);
  return;
 }
 textCenter(x+ButtonW/2,mid-3,fit(t("Mute","Без звука"),ButtonW-6,small),focus?bg:dim,small);
 textCenter(x+ButtonW/2,mid+11,fit(name,ButtonW-6,bold),focus?bg:hue,bold);
 if(focus)ring(x,y,ButtonW,h,Round,ink);
}
// While the shade owns the display the page-transition buffers are idle.
// shown holds four short cards and the footer. prev holds the quick settings
// and one long card. A cache miss or interrupted move can always draw live.
constexpr int Short=24+Pitch*2,Long=24+Pitch*MaxLines;
static_assert(4*Short+mo::H-Foot<=mo::H && ListY+Long<=mo::H,"shade cache bounds");
struct FaceCache{
 uint32_t serial=0,stamp=0;
 int height=0,badge=0;
 bool quiet=false,lit=false;
 uint16_t* pixels=nullptr;
};
FaceCache faces[5];
uint32_t paintId=0;
bool useCache=false;
int badge(const Item& it){return it.of>1&&!it.depth&&!isOpen(it)?it.of:0;}
uint16_t* trayLabel(int i){
 static_assert((ListY+Long)*W+2*ButtonW*LabelRows<=mo::H*W,"tray labels");
 return mo::prev+(ListY+Long)*W+i*ButtonW*LabelRows;
}
void card(Item& it,int y,int slide,float presence,bool baking=false){
 auto& d=g();const int h=lroundf(it.h.v),in=lroundf(it.inset.v),x=CardX+in+lroundf(it.x.v)+slide,w=CardW-2*in;
 if(y>=Foot||y+h<=Top||x>=W||presence<=.02f)return;
 const float show=min(1.f,max(0.f,it.show.v));
 const float lit=useCache&&!in&&show>=.99f&&presence>=.99f?it.lit.to:min(1.f,max(0.f,it.lit.v));
 const uint32_t seen=mo::alpha(presence);
 uint16_t fill=motion::blend(motion::blend(bg,::card,26+lroundf(6*show)),cardHi,mo::alpha(lit));
 fill=motion::blend(bg,fill,seen);
 surface(x,y,w,h,fill);d.drawRoundRect(x,y,w,h,Round,motion::blend(fill,line,seen*(show<.5f?28:16)/32)); // the edge parts the cards of a stack
 if(it.x.v<-1&&!it.leaving){
  int left=CardX+CardW+lroundf(it.x.v)+Gap;
  trayButton(left,y,h,"8"+t(" h"," ч"),warn,tray&&!choice,useCache&&trayLook>=0?trayLabel(0):nullptr);
  trayButton(left+ButtonW+Gap,y,h,t("Forever","Навсегда"),bad,tray&&choice,useCache&&trayLook>=0?trayLabel(1):nullptr);
 }
 if(show<.05f)return;
 if(useCache&&!baking&&!in&&show>=.99f&&presence>=.99f){
  for(const auto& f:faces)if(f.serial==it.serial&&f.stamp==paintId){
   const int left=max(8,-x),right=min(CardW-8,W-x);
   if(right>left)for(int row=max(2,Top-y);row<min(min(h,f.height)-2,Foot-y);row++)
    memcpy(d.getBuffer()+(y+row)*W+x+left,f.pixels+row*W+CardX+left,(right-left)*2);
   return;
  }
 }
 const uint32_t k=mo::alpha(show*presence);auto on=[&](uint16_t c){return motion::blend(fill,c,k);};
 const uint64_t id=chatOf(it),who=it.m.source;const String name=it.m.name[0]?String(it.m.name):nameOf(id);
 d.fillCircle(x+22,y+19,13,on(avatarHues[(who^who>>17^who>>41)%8]));textCenter(x+22,y+23,letters(name),on(ink),bold);
 // Right to left: the count of a closed stack, the time, a crossed bell, a mention.
 int right=x+w-10;
 if(it.of>1&&!it.depth&&!isOpen(it)){String n=String(it.of);int pill=max(16,measure(n,small)+9);d.fillRoundRect(right-pill,y+5,pill,13,6,on(accent));textCenter(right-pill/2,y+15,n,on(bg),small);right-=pill+5;}
 String when=timeText(it.m.timestamp);if(!when.length())when=ago(millis()-it.arrived);
 textRight(right,y+15,when,on(dim),small);right-=measure(when,small)+6;
 if(it.quiet){smallBell(right-5,y+11,on(dim),fill);right-=15;}
 if(it.mention){d.fillRoundRect(right-12,y+5,13,13,6,on(warn));textCenter(right-5,y+14,"@",on(bg),small);right-=18;}
 // The chat: a tinted chip after the name.
 const channels::Channel* c=channels::isChannel(id)?meshRadio.channel(id):nullptr;
 const bool closed=c&&!channels::isPublic(c->secret)&&!channels::isHashtag(*c);
 const uint16_t hue=it.direct?info:!channels::isChannel(id)?warn:closed?violet:accent;
 const int space=right-(x+TextX);String chip=fit(it.direct?t("DM","ЛС"):nameOf(id),min(90,space/2),small);
 const int chipW=measure(chip,small)+10;String shownName=fit(name,space-chipW-6,bold);
 text(x+TextX,y+16,shownName,on(ink),bold);int cx=x+TextX+measure(shownName,bold)+6;
 d.fillRoundRect(cx,y+6,chipW,12,5,on(motion::blend(fill,hue,8)));text(cx+5,y+15,chip,on(hue),small);
 // A line comes in as the card grows to hold it.
 const bool brief=it.h.to<cardHeight(it.lines);const uint16_t words=motion::blend(dim,ink,16+lroundf(16*lit));
 for(int i=0;i<it.lines;i++){
  float room=(h-10-Pitch*(i+1))/float(Pitch);if(room<=0)break;
  String row(it.rows+it.at[i]);if(brief&&i==1&&it.lines>2)row=fit(row+"...",TextW);
  text(x+TextX,y+31+Pitch*i,row,motion::blend(fill,words,mo::alpha(min(1.f,room)*show*presence)));
 }
}
void prepareFaces(int from){
 ++paintId;
 const int state=tray?choice:2;
 if(trayLook!=state&&(tray||trayLook>=0||(find(focused)&&find(focused)->x.v<-1))){
  trayLook=state;
  for(int i=0;i<2;i++){
   trayButton(0,Top,52,i?t("Forever","Навсегда"):"8"+t(" h"," ч"),i?bad:warn,state==i);
   for(int row=0;row<LabelRows;row++)
    memcpy(trayLabel(i)+row*ButtonW,g().getBuffer()+(Top+26-LabelRows/2+row)*W,ButtonW*2);
  }
 }
 for(unsigned j=0;j<total;j++){
  Item& it=items[seq[j]];
  const int y=from+lroundf(it.y.v),height=lroundf(it.h.to);
  if(y>=Foot||y+lroundf(it.h.v)<=Top||it.show.v<.99f||it.fade.v<.99f||it.inset.v>.49f)continue;
  const bool big=height>Short;
  if(height>Long||height<1)continue;
  int slot=-1;
  for(int i=big?4:0;i<(big?5:4);i++){
   auto& f=faces[i];
   if(f.serial==it.serial){slot=i;break;}
   if(f.stamp!=paintId&&(slot<0||f.stamp<faces[slot].stamp))slot=i;
  }
  if(slot<0)continue;
  auto& f=faces[slot];f.stamp=paintId;
  if(f.serial==it.serial&&f.height==height&&f.badge==badge(it)&&f.quiet==it.quiet&&f.lit==bool(it.lit.to))continue;
  f.serial=it.serial;f.height=height;f.badge=badge(it);f.quiet=it.quiet;f.lit=it.lit.to;
  f.pixels=big?mo::prev+W*ListY:mo::shown+slot*W*Short;
  // Rasterize once at a safe position, before the viewport is cleared.
  float oldX=it.x.v,oldH=it.h.v;
  it.x.v=0;it.h.v=height;
  card(it,Top,0,1,true);
  it.x.v=oldX;it.h.v=oldH;
  memcpy(f.pixels,g().getBuffer()+Top*W,W*height*2);
 }
}
// The footer in the style of footer(), with an arrow to the right; the small face when the words are long.
void hints(std::initializer_list<Hint> list){
 auto& d=g();d.fillRect(0,221,W,19,bar);d.drawFastHLine(0,Foot,W,line);
 auto arrows=[](const char* k){return !strcmp(k,"<>")||!strcmp(k,"^v")||!strcmp(k,"<")||!strcmp(k,">");};
 auto cap=[&](const char* k){return arrows(k)?17:m9Legend(k,0,0,false)?19:measure(k,small)+8;};
 int need=0;for(auto& h:list)need+=cap(h.key)+14+measure(h.action);
 const Face& f=need>320?small:body;int x=6;
 for(auto& h:list){
  const char* k=h.key;int w=cap(k);if(x+w+4+measure(h.action,f)>317)break;
  d.fillRoundRect(x,223,w,15,4,line);
  if(!strcmp(k,"<>")){tri(x+5,230,3,3,ink);tri(x+12,230,1,3,ink);}else if(!strcmp(k,"^v")){tri(x+5,231,0,3,ink);tri(x+12,229,2,3,ink);}
  else if(!strcmp(k,"<"))tri(x+8,230,3,3,ink);else if(!strcmp(k,">"))tri(x+8,230,1,3,ink);
  else if(!m9Legend(k,x+w/2,230,true))text(x+4,234,k,ink,small);
  x=text(x+w+4,&f==&small?234:235,h.action,dim,f)+10;
 }
}
void foot(){
 Item* f=buttons?nullptr:find(focused);
 if(!f&&quickpanel::slider)hints({{"<>",t("Brightness","Яркость")},{t("hold OK","удерж. OK").c_str(),t("Settings","Настройки")},{"BACK",t("Close","Закрыть")}});
 else if(!f)hints({{"OK",t("Switch","Переключить")},{t("hold OK","удерж. OK").c_str(),t("Settings","Настройки")},{"BACK",t("Close","Закрыть")}});
 else if(tray)hints({{"OK",choice?t("Forever","Навсегда"):"8"+t(" h"," ч")},{"<>",t("Select","Выбор")},{"BACK",t("Cancel","Отмена")}});
 else{
  const bool wide=isOpen(*f);
  hints({{"OK",f->of>1&&!wide?t("Expand","Раскрыть"):t("Open","Открыть")},{"<",t("Mute","Без звука")},{">",t("Hide","Скрыть")},{"BACK",wide?t("Collapse","Свернуть"):t("Close","Закрыть")}});
 }
}
// The canvas holds the fully unfolded sheet. Keep it intact while the panel
// reads a different slice on each frame. No second sheet or full-frame copy.
int lift,lip;
uint32_t dimLevel,footAlpha;
const uint16_t* slideRow(int y,uint16_t* out){
 const auto* src=g().getBuffer();
 const auto* back=under+y*W;
 if(y<Top)return back;
 if(y>=Foot){
  if(y==Foot)return src+y*W;
  const auto* label=src+y*W;
  if(open.v<.5f)for(int x=0;x<W;x++)out[x]=motion::blend(back[x],bar,footAlpha);
  else for(int x=0;x<W;x++)out[x]=motion::blend(bar,label[x],footAlpha);
  return out;
 }
 const int dist=lip-y;
 if(dist>Corner)return src+(y+lift)*W;
 if(dist>0){
  if(y+lift<Foot)memcpy(out,src+(y+lift)*W,W*2);
  else std::fill_n(out,W,bg);
  if(dist>=5&&dist<=7)std::fill_n(out+142,36,faint);
 }
 int pad=dist<=0?W/2:mo::inset(2*Corner-dist,2*Corner,Corner);
 uint32_t shadow=dist<=0&&dist>-8&&open.v>.05f?8+dist:0;
 uint32_t scale=32-min<uint32_t>(32,dimLevel+shadow);
 if(dist<=0){
  if(scale==32)return back;
  for(int x=0;x<W;x++)out[x]=mo::pageShade(back[x],scale);
 }else{
  for(int x=0;x<pad;x++){out[x]=mo::pageShade(back[x],scale);out[W-1-x]=mo::pageShade(back[W-1-x],scale);}
  if(dist==1)std::fill(out+pad,out+W-pad,line);
  else if(pad)out[pad]=out[W-1-pad]=line;
 }
 return out;
}
bool resumePage=false;
bool quickFrame(){
 // Only the focus outline is moving. The cached controls have no outline,
 // so copying their rows erases the previous position without touching cards.
 if(!shown||!buttons||closing||moving||!quickpanel::unfinished||quickpanel::refresh||
    !controlsValid||dirty||meshRadio.dirty||locked||wakeOnly||farewell||powerOffPending()||
    toast.length()||level()!=mo::Full||scroll.v!=0||open.v!=1||keptPage!=page)return false;
 memcpy(g().getBuffer()+Top*W,mo::prev,Quick*W*2);
 quickpanel::unfinished=false;
 quickpanel::drawRing(Top,true);
 mo::frame(millis());stale=false;
 return true;
}
bool slideFrame(){
 if(!sliding)return false;
 if(!shown||locked||wakeOnly||powerOffPending()||keptPage!=page||level()!=mo::Full||toast.length()){
  sliding=false;return false;
 }
 if(open.v==1||open.v==0){
  // Both endpoints already exist. Present them immediately and update
  // any changing content on the next loop, outside the transition.
  sliding=false;
  if(closing){
   memcpy(g().getBuffer(),under,mo::W*mo::H*2);
   mo::last=mo::cur=keptMarks;quickpanel::leave();finish();resumePage=true;
  }
  mo::frame(millis());stale=false;mo::inputFrame=false;
  return true;
 }
 int height=min(View+Corner,int(lroundf(tall.v)));
 lift=lroundf((1-open.v)*height);lip=Top+height-lift;
 dimLevel=mo::alpha(.6f*open.v);footAlpha=mo::alpha(open.v<.5f?open.v*2:open.v*2-1);
 mo::sheetRow=slideRow;
 mo::frame(millis());
 mo::sheetRow=nullptr;stale=false;mo::inputFrame=false;
 return true;
}
// The page under the sheet needs no painting: it was kept less than a second ago, or a motion is under way.
bool cached(){return skip=shown&&under&&kept&&keptPage==page&&(reuseStatus()||millis()-keptAt<900);}
void draw(){
 if(!shown)return;
 auto& d=g();uint16_t* px=d.getBuffer();const bool full=level()==mo::Full;
 useCache=full&&under&&mo::panelOk&&toast.length()==0;
 if(!skip||!useCache){
  controlsValid=footValid=false;trayLook=-1;
  for(auto& f:faces)f=FaceCache{};
 }
 if(skip)mo::cur=keptMarks;
 else{keptMarks=mo::cur;kept=true;keptPage=page;keptAt=millis();if(under)memcpy(under+Top*W,px+Top*W,(mo::H-Top)*W*2);}
 skip=false;
 if(under)memcpy(under,px,Top*W*2);
 sliding=full&&under&&open.v<1&&toast.length()==0&&mo::panelOk;
 const float part=(!under||sliding)?1:min(1.f,max(0.f,open.v));
 const int length=under?lroundf(tall.v):View+Corner+2,base=Top+(full?lroundf((part-1)*length):0),edge=base+length;
 const int from=base-lroundf(scroll.v);
 if(useCache)prepareFaces(from);
 if(edge>Top)std::fill(px+Top*W,px+min(edge,Foot)*W,bg);
 const bool controls=buttons&&!closing;
 const int style=controls?(quickpanel::slider?5:1+quickpanel::column):0;
 static int previousStyle=-1,previousTotal=-1;
 if(from+ListY>Top||quickpanel::unfinished){
  const bool restore=useCache&&controlsValid&&style==previousStyle&&previousTotal==int(total)&&!quickpanel::refresh;
  quickpanel::unfinished=false;
  if(restore){
   int offset=Top-from;
   if(offset>=0&&offset<ListY)memcpy(px+Top*W,mo::prev+offset*W,(ListY-offset)*W*2);
  }else{
   quickpanel::draw(from,controls);
   text(12,from+Quick+14,t("Notifications","Уведомления"),dim);
   if(total)textRight(308,from+Quick+14,String(total),dim,bold);
   controlsValid=useCache&&from==Top&&!quickpanel::unfinished;
   if(controlsValid){
    memcpy(mo::prev,px+Top*W,W*ListY*2);previousStyle=style;previousTotal=total;
    quickpanel::refresh=false;
   }
  }
  quickpanel::drawRing(from,controls);
 }
 if(blank.v>.05f){uint32_t k=mo::alpha(blank.v);int y=from+Quick+42;
  String none=t("All caught up","Новых нет");int w=measure(none)+22,x=(W-w)/2;
  smallBell(x+6,y-4,motion::blend(bg,faint,k),bg);text(x+22,y,none,motion::blend(bg,dim,k));}
 for(unsigned i=total;i--;){auto& it=items[seq[i]];
  if(it.depth>2&&it.show.v<.03f)continue; // exactly under the third card of its stack
  card(it,from+lroundf(it.y.v),0,it.fade.v);}
 if(ringOn.v>.05f&&!closing){
  Item* f=find(focused);int y=from+lroundf(ringY.v),h=lroundf(ringH.v);
  if(y<Foot&&y+h>Top)ring(CardX+(f?lroundf(f->x.v):0),y,CardW,h,Round,motion::blend(bg,accent,mo::alpha(ringOn.v)));
 }
 const uint32_t now=millis();
 for(int k=2;k>=0;k--)for(auto& it:items)if(it.leaving&&min<int>(it.depth,2)==k){ // the top card is the last painted
  float p=max(0.f,min(1.f,int32_t(now-it.leftAt)/float(full?FlyMs:FadeMs)));
  card(it,base+lroundf(it.y.v),full?mo::lerp(0,W+12,motion::EaseIn(p)):0,full?1-.7f*p*p:1-p);
 }
 if(stopCount&&scroll.v>1)scrollbar(lroundf(scroll.v),View,lroundf(scroll.v)+View+max(0,int(tall.to>View?lroundf(items[stops[stopCount-1]].y.to+items[stops[stopCount-1]].h.to+10-scroll.v-View):0)),Top+4,View-8);
 if(under){
  // Below the sheet: the page, darker, with the shadow of the sheet's edge; its lower corners are round.
  if(edge-7>Top)panel(142,edge-7,36,3,faint,1);
  const uint32_t dimmed=mo::alpha(.6f*(full?part:1));
  for(int y=max(Top,edge-Corner);y<Foot;y++){
   const uint16_t* page=under+y*W;uint16_t* out=px+y*W;
   uint32_t shadow=y>=edge&&y<edge+8&&part>.05f?8-(y-edge):0,scale=32-min<uint32_t>(32,dimmed+shadow);
   int in=y>=edge?W/2:mo::inset(y-edge+2*Corner,2*Corner,Corner);
   for(int x=0;x<in;x++){out[x]=mo::pageShade(page[x],scale);out[W-1-x]=mo::pageShade(page[W-1-x],scale);}
   if(y<edge-1&&in)out[in]=out[W-1-in]=line;
   else if(y==edge-1)for(int x=in;x<W-in;x++)out[x]=line;
  }
 }
 if(useCache&&footValid)memcpy(px+Foot*W,mo::shown+Foot*W,W*(mo::H-Foot)*2);
 else{
  foot();
  if(useCache){memcpy(mo::shown+Foot*W,px+Foot*W,W*(mo::H-Foot)*2);footValid=true;}
 }
 if(under){
  // The footer: the page's words fade out, then these fade in. Reduced motion: the whole sheet fades.
  const uint32_t k=mo::alpha(part),half=mo::alpha(part<.5f?part*2:part*2-1);
  if(part<1){
   if(!full)for(int i=Top*W;i<Foot*W;i++)px[i]=motion::blend(under[i],px[i],k);
   for(int i=(Foot+1)*W;i<mo::H*W;i++)px[i]=part<.5f?motion::blend(under[i],bar,half):motion::blend(bar,px[i],half);
  }
  memcpy(px,under,Top*W*2); // what slid under the status bar
 }
 targetCount=hintCount=0;stale=false;
 if(sliding){stepped=millis();motionNoToast();memset(mo::held,0,sizeof mo::held);}
 // Settle the compositor: this frame replaces the last one as it is, now and when the sheet is gone.
 auto& f=mo::cur;f.tiles=f.mapMove=f.mapFade=false;f.page=int8_t(page);f.locked=locked;f.selected=selected;
 mo::last=f;mo::a.kind=mo::Idle;mo::inputFrame=false;mo::chatStep=0;
}
bool tick(uint32_t now){
 if(resumePage){resumePage=false;dirty=true;}
 if(!shown)return false;
 if(locked){reset();return false;}
 if(quickpanel::tick(now)&&scroll.v<Quick)stale=true;
 uint32_t ms=now-stepped; // a slow frame stretches the motion a little; after a real pause it is simply over
 if(ms>=(sliding?16u:8u)){stepped=now;if(moving){moving=advance(ms>250?ms:min<uint32_t>(ms,50));stale|=moving;}}
 if(closing&&open.v==0&&!sliding){quickpanel::leave();finish();return true;} // the page comes back live
 return stale;
}
// For uiStatus(): no names and no texts.
template<class D> void status(D& d){
 d["shade"]=shown&&!closing;
 if(!shown)return;
 d["shade_stacks"]=stackCount;d["shade_focus"]=buttons?-1:stopOf(focused);d["shade_expanded"]=find(expanded)!=nullptr;
 d["shade_mute"]=tray?choice+1:0;d["shade_scroll"]=int(scroll.to);d["shade_moving"]=moving;
}
}
