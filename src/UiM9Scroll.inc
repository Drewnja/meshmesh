// The chat viewport, measured upward from the bottom of the newest bubble.
namespace chatScroll {
constexpr int Top=39, BottomPad=3, Ring=2, Gap=5, Row=13, Step=3*Row;
constexpr int BodyWidth=214;
constexpr uint16_t ScrollMs=240, OutlineMs=160;
struct Key {
 uint64_t source=0, destination=0;
 uint32_t session=0, id=0;
 bool outgoing=false;
 bool operator==(const Key& k)const {
  return source==k.source&&destination==k.destination&&session==k.session&&id==k.id&&outgoing==k.outgoing;
 }
};
Key key(const ChatMessage& m){return {m.source,m.destination,m.session,m.id,m.outgoing};}
struct Item {
 Key key;
 int depth=0, height=0, width=0;
 uint8_t index=0;
 bool named=false;
#if defined(MM_BOARD_M9)
 // The wrapped rows, each ended by a zero. They depend on the same things as the height. 0 lines: too long to keep.
 uint8_t lines=0;
 char body[288];
#endif
};
// At most one wrapped row per byte, including explicit line breaks.
constexpr unsigned RowsMax=sizeof(ChatMessage::text);
#if MM_M9_EXTERNAL_OBJECTS
struct Layout {Item items[2][64];String rows[RowsMax];};
Layout& layout=m9Storage<Layout>();
auto& layouts=layout.items;
auto& rows=layout.rows;
#else
Item layouts[2][64];
String rows[RowsMax];
#endif
Item* items=layouts[0];
int count=0, room=0;
bool ready=false, namedChat=false;
uint8_t lang=0;
uint64_t channelSet=0;
// An invitation reads differently once its channel is joined.
uint64_t channelsNow(){
#if defined(MM_BOARD_M9)
 uint64_t h=meshRadio.channelCount;
 for(unsigned i=0;i<meshRadio.channelCount;i++)h=(h^meshRadio.channelList[i].id)*1099511628211ULL;
 return h;
#else
 return meshRadio.channelCount;
#endif
}
// Assigning an empty string would keep the buffer of the longest text.
void dropRows(unsigned n){
#if defined(MM_BOARD_M9)
 for(unsigned i=0;i<n;i++){rows[i].~String();new(&rows[i]) String();}
#else
 (void)n;
#endif
}
#if defined(MM_BOARD_M9)
void keepRows(Item& item,unsigned n){
 size_t at=0;item.lines=0;
 for(unsigned r=0;r<n;r++){
  size_t len=rows[r].length()+1;
  if(at+len>sizeof item.body)return;
  memcpy(item.body+at,rows[r].c_str(),len);at+=len;
 }
 item.lines=n;
}
#endif
struct Outline {
 Key key;
 bool visible=false;
 bool operator==(const Outline& o)const {return visible==o.visible&&(!visible||key==o.key);}
};
Outline outline, previousOutline;
motion::Tween slide, outlineFade;
int from=0, to=0;

void reset(){
 count=0;ready=false;from=to=0;slide={};outlineFade={};outline={};previousOutline={};
}
bool animated(){return mo::mode==mo::Full&&mo::enabled();}
int position(uint32_t now){
 float left=1-slide.raw(now);
 return motion::lerp(from,to,1-left*left*left);
}
int limit(){return count?max(0,items[count-1].depth+items[count-1].height-room):0;}
void scrollTo(int offset,bool glide){
 offset=constrain(offset,0,limit());
 if(offset==to&&glide)return;
 from=glide?position(millis()):offset;to=offset;
 slide.begin(millis(),from!=to?ScrollMs:0);
}
int find(const Key& id){
 for(int i=0;i<count;i++)if(items[i].key==id)return i;
 return -1;
}
int reveal(int i,int offset,bool fromOlder){
 const auto& item=items[i];int oldest=item.depth+item.height-room;
 if(item.height>room)return fromOlder?oldest:item.depth;
 return max(oldest,min(offset,item.depth));
}
void arrange(int boxY){
 int previousRoom=room;
 room=boxY-BottomPad-Top-2*Ring;
 bool named=channels::isChannel(recipient)||isRoom(recipient);
 int indices[64],n=0;
 for(int j=int(chatRows())-1;j>=0;j--)if(belongs(chatRow(j),recipient))indices[n++]=j;
 static uint32_t layoutRevision=0;
 inbox::resolve();
 uint64_t channelState=channelsNow();
 bool reuse=layoutRevision==inbox::reactionRevision&&ready&&named==namedChat&&lang==config.lang&&channelSet==channelState;
 layoutRevision=inbox::reactionRevision;
 bool same=reuse&&n==count;
 for(int i=0;i<n&&same;i++)same=items[i].key==key(chatRow(indices[i]));
 if(same){
  for(int i=0;i<n;i++)items[i].index=indices[i];
  if(room!=previousRoom)scrollTo(inbox::browsing&&n?reveal(chatOffset,to,false):to,false);
  return;
 }
 bool anchored=ready&&count&&(inbox::browsing||chatOffset||inbox::sheet!=inbox::Closed);
 int oldIndex=constrain(chatOffset,0,max(0,count-1));
 Key anchor=items[oldIndex].key, newest=items[0].key;
 int oldDepth=items[oldIndex].depth;
 bool hadMessages=count>0;
 Item* updated=items==layouts[0]?layouts[1]:layouts[0];
 int depth=0;
 for(int i=0;i<n;i++){
  const auto& m=chatRow(indices[i]);
  auto& item=updated[i];Key id=key(m);
  int old=reuse?find(id):-1;
  if(old>=0)item=items[old];
  else{
   item.key=id;item.named=named&&!m.outgoing;
   unsigned lines=wrap(bubbleText(m),rows,RowsMax,BodyWidth);
   item.height=17+(item.named?11:0)+lines*Row;
   item.width=item.named?measure(m.name,small):0;
   for(unsigned r=0;r<lines;r++)item.width=max(item.width,measure(rows[r]));
#if defined(MM_BOARD_M9)
   keepRows(item,lines);
#endif
   dropRows(lines);
  }
  item.index=indices[i];item.depth=depth;
  depth+=item.height+Gap;
 }
 items=updated;count=n;namedChat=named;lang=config.lang;channelSet=channelState;
 chatOffset=constrain(chatOffset,0,max(0,count-1));
 if(!count){
  if(!archive::view.loading())inbox::browsing=false;
  chatOffset=0;scrollTo(0,false);
 }else if(anchored){
  int found=find(anchor);
  if(found>=0){
   chatOffset=found;
   int shift=items[found].depth-oldDepth;
   from+=shift;to+=shift; // Retarget in the same coordinates, including during a glide.
   if(to<0||to>limit())scrollTo(to,false);
  }else scrollTo(reveal(chatOffset,to,false),false);
 }else if(!ready||chatOffset){
  scrollTo(chatOffset?reveal(chatOffset,items[chatOffset].depth,false):0,false);
 }else if(mo::chatStep==2&&animated()){
  int found=hadMessages?find(newest):-1;
  int shift=found>=0?items[found].depth:items[0].height+Gap;
  from=max(-room,position(millis())-shift);to=0;
  slide.begin(millis()-12,from!=to?ScrollMs:0);
 }
 ready=true;
 if(inbox::browsing&&count&&!anchored)scrollTo(reveal(chatOffset,to,false),false);
}

int boxTop(unsigned rows){return 216-(min(rows,3u)*Row+11);}
unsigned composerRows(String (&lines)[12]){return max(1u,wrap(composer,lines,12,240));}
void newest(){
 if(archive::view.active()||archive::view.loading()){archive::view.close();reset();if(!liveChatRows()&&archive::ready())archive::view.open(recipient);}
 inbox::browsing=false;chatOffset=0;mo::chatStep=1;scrollTo(0,animated());
}
void arrangeForInput(){
 String draftRows[12];
 arrange(boxTop(composerRows(draftRows)));
}
void keyScroll(bool older){
 auto& v=archive::view;
 if(v.loading())return;
 arrangeForInput();
 if(!count){
  if(older&&archive::ready()&&v.open(recipient,nullptr))inbox::browsing=true;
  return;
 }
 bool glide=animated();
 if(!inbox::browsing){
  if(!older){if(chatOffset)newest();return;}
  inbox::browsing=true;mo::chatStep=-1;
  scrollTo(reveal(chatOffset,to,false),glide);
  return;
 }
 const Item& item=items[chatOffset];
 if(item.height>room){
  int edge=older?item.depth+item.height-room:item.depth;
  if(older?to<edge:to>edge){
   mo::chatStep=older?-1:1;
   scrollTo(older?min(edge,to+Step):max(edge,to-Step),glide);return;
  }
 }
 if(!older&&!chatOffset){
  if(v.active()&&v.hasNewer()){v.newer();return;}
  newest();return;
 }
 int next=chatOffset+(older?1:-1);
 if(next>=count){
  if(v.active()){if(v.hasOlder())v.older();}
  else if(archive::ready())v.open(recipient,&chatRow(item.index));
  return;
 }
 chatOffset=next;mo::chatStep=older?-1:1;
 scrollTo(reveal(chatOffset,to,!older),glide);
}
bool moving(){
 return page==Chat&&!locked&&!wakeOnly&&!layoutHelp&&inbox::sheet==inbox::Closed&&
        animated()&&(slide.ms||outlineFade.ms);
}
void draw(int boxY){
 arrange(boxY);
 auto& d=g();
 uint32_t now=millis();
 bool glide=animated()&&!layoutHelp&&inbox::sheet==inbox::Closed;
 if(!inbox::browsing&&!chatOffset&&to)scrollTo(0,glide&&mo::chatStep!=2);
 if(!glide||slide.done(now))scrollTo(to,false);
 Outline next;
 if(inbox::browsing&&count)next={items[chatOffset].key,true};
 if(!(next==outline)){
  previousOutline=outline;outline=next;
  outlineFade.begin(now-12,glide?OutlineMs:0);
 }
 if(!glide||outlineFade.done(now)){outlineFade={};previousOutline={};}
 float fade=outlineFade.raw(now);
 int clipEnd=boxY-BottomPad,viewBottom=clipEnd-Ring+position(now);
 for(int i=0;i<count;i++){
  const auto& item=items[i];const auto& m=chatRow(item.index);
  int bottom=viewBottom-item.depth,y=bottom-item.height;
  if(bottom+Ring<=Top)break;
  if(y-Ring>=clipEnd)continue;
  String when=timeText(m.timestamp);
  String state=m.status==ChatMessage::Failed?t("not confirmed","не подтверждено"):meshRadio.routeText(m);
  if(m.protocol==1)state="MM/1 "+state;
  int timeW=measure(when,small);
  int metaW=timeW+(state.length()?measure(state,small)+4:0)+(m.outgoing?12:0);
  int w=constrain(max(metaW,item.width)+16,44,296),x=m.outgoing?312-w:8,ty=y+14;
  panel(x,y,w,item.height,m.outgoing?outBubble:inBubble,8);
  int visibleTop=max(y,Top),visibleBottom=min(bottom,clipEnd);
  if(visibleBottom>visibleTop)target(x,visibleTop,w,visibleBottom-visibleTop,i);
  if(item.named){
   if(y+10>=Top&&y<clipEnd)
    text(x+8,y+10,fit(m.name,w-16,small),avatarHues[(m.source^m.source>>17^m.source>>41)%8]|0x4208,small);
   ty+=11;
  }
  if(ty+max(0,item.height-17-(item.named?11:0)-Row)+3>=Top&&ty-13<clipEnd){
#if defined(MM_BOARD_M9)
   // Wrapping measures every glyph: do it once per message, not for every frame of a glide.
   if(item.lines){
    const char* row=item.body;
    for(int r=0;r<item.lines&&ty+r*Row-13<clipEnd;r++,row+=strlen(row)+1)
     if(ty+r*Row+3>=Top)text(x+8,ty+r*Row,row);
   }else
#endif
   {
   int lines=wrap(bubbleText(m),rows,RowsMax,BodyWidth);
   for(int r=max(0,(Top-ty)/Row);r<lines&&ty+r*Row-13<clipEnd;r++)
    if(ty+r*Row+3>=Top)text(x+8,ty+r*Row,rows[r]);
   dropRows(lines);
   }
  }
  if(bottom>Top&&bottom-14<clipEnd){
   int mx=x+w-7-(m.outgoing?11:0),my=bottom-4;
   textRight(mx,my,when,dim,small);
   if(state.length())textRight(mx-timeW-4,my,state,m.status==ChatMessage::Failed?bad:faint,small);
   if(m.outgoing)statusMark(x+w-15,my,m);
  }
  if(outline.visible&&item.key==outline.key)mo::bubbleOutline(x,y,w,item.height,Top,clipEnd,fade);
  else if(previousOutline.visible&&item.key==previousOutline.key)
   mo::bubbleOutline(x,y,w,item.height,Top,clipEnd,1-fade);
 }
 // drawChat paints the subtitle, composer and footer over these bands.
 d.fillRect(0,0,320,Top,bg);d.fillRect(0,clipEnd,320,240-clipEnd,bg);
 mo::cur.chatBottom=clipEnd;
}
} // namespace chatScroll
