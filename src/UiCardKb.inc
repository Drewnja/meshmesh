// Included by UiCompose.inc on the Heltec V4 (Board.h MM_CARDKB): the chat of the plug-in keyboard (M5Stack CardKB,
// the SlideKB module of MeshSlide; CardKb.h) and the texts of the keyboard. The other boards build without this file,
// and the nRF52 images leave its strings out of their translation tables and fonts (tools/i18n.py CARDKB).
// The chat (drawTyped, below): the messages as bubbles over the field the draft is typed into. Left/Right move the
// cursor, Del erases before it, Up/Down go through the messages; Tab finds another chat by name, the text stays.
// Tab after "@ab" completes a contact's mention "@[Name] " (again: the next one), ":name:" turns into an emoji.
// Enter on an empty field sets the chat's notifications; in a message's details Left/Right pick a reaction, Enter
// sends it, R quotes (UiKbChat.inc). Enter sends and stays in the chat, Esc leaves and keeps the draft for the same chat (another chat starts a new one);
// a pulled-out keyboard leaves it the same way (kbSync).
// Fields: one line typed over the screen (kbField): finding a chat or a node by name, a hashtag channel to join,
// the node name. A Latin search also finds Cyrillic names (kbLatin: "dru" - "Друзья").
String kbMenuHint(){return t("Tab: menu","Tab: меню");}
String kbPlugText(bool in){return in?t("Keyboard connected","Клавиатура подкл."):t("Keyboard unplugged","Клавиатура отключена");}
// The last screen of the battery guard (Power.cpp, the V4 only): 1 below 3.3 V, PRG turns it on; 2 below 3.2 V, charging.
String kbBatteryOff(int level,bool hint){return hint?(level==2?t("charge it","зарядите батарею"):t("charge it or hold PRG","зарядка или удержать PRG")):
 level==2?t("Battery empty","Батарея разряжена"):t("Battery low","Батарея села");}
String kbDraftKept(){return t("Draft kept","Черновик сохранён");}
enum KbField:uint8_t{FieldNone,FieldChat,FieldNode,FieldJoin,FieldName};
KbField kbField=FieldNone;String kbLine;unsigned kbSel=0;
// The menu items that open the fields (Home, Messages, Nodes, Settings with the keyboard).
String kbFieldItem(KbField f){return f==FieldChat?t("Find chat...","Найти чат..."):f==FieldNode?t("Find node...","Найти узел..."):
 f==FieldJoin?t("Join #channel...","Вступить в #канал..."):t("Node name...","Имя узла...");}
// The mention Tab completed last: where its "@" is, what was typed after it, which match, where it ends.
struct {bool on=false;unsigned at=0,end=0,index=0;String typed;} kbMention;

// Lower-case Latin for a name: ASCII lowered, Russian and Ukrainian letters transliterated, the rest kept.
String kbLatin(const String& name){
 static const char* const ru[32]={"a","b","v","g","d","e","zh","z","i","y","k","l","m","n","o","p","r","s","t","u","f","h","ts","ch","sh","sch","","y","","e","yu","ya"};
 String out;for(unsigned i=0;i<name.length();){unsigned from=i;uint32_t c=utf8Next(name,i);
  if(c<128){out+=char(c>='A'&&c<='Z'?c+32:c);continue;}
  if(c>=0x410&&c<=0x42f)c+=0x20;
  if(c>=0x430&&c<=0x44f){out+=ru[c-0x430];continue;}
  if(c==0x401||c==0x451||c==0x404||c==0x454){out+='e';continue;}
  if(c==0x406||c==0x456||c==0x407||c==0x457){out+='i';continue;}
  if(c==0x490||c==0x491){out+='g';continue;}
  out+=name.substring(from,i);}
 return out;
}
// 3: the name starts with the query, 2: a word of it does, 1: it holds it, 0: no match. "#" and case do not count.
int kbMatch(const String& name,const String& query){
 String q=kbLatin(query);while(q.startsWith("#"))q.remove(0,1);if(!q.length())return 1;
 String n=kbLatin(name);while(n.startsWith("#"))n.remove(0,1);
 int at=n.indexOf(q);if(at<0)return 0;if(!at)return 3;
 for(;at>0;at=n.indexOf(q,at+1)){char b=n[at-1];if(b==' '||b=='-'||b=='_'||b=='.'||b=='@')return 2;}
 return 1;
}
String kbChatName(uint64_t id){
 if(const channels::Channel* c=meshRadio.channel(id))return id==meshmesh::Broadcast?t("Public channel","Общий канал"):String(c->name);
 for(unsigned i=0;i<meshRadio.peerCount;i++)if(meshRadio.peers[i].id==id)return meshRadio.peers[i].name;
 for(unsigned i=meshRadio.historyCount;i>0;i--){
  const auto& m=meshRadio.history[i-1];if(!m.outgoing&&!m.game&&m.source==id&&m.name[0])return m.name;
 }
 return meshRadio.idText(id);
}
// Recipients in their order: the channels (Public first), then the chat contacts as on the Nodes screen.
unsigned kbChats(uint64_t* ids){
 unsigned n=0;for(unsigned i=0;i<meshRadio.channelCount;i++)ids[n++]=meshRadio.channelList[i].id;
 unsigned order[MAX_CONTACTS],k=sortedNodes(order);for(unsigned i=0;i<k;i++)if(meshRadio.peers[order[i]].type==1)ids[n++]=meshRadio.peers[order[i]].id;
 return n;
}
// The inbox follows history order and keeps joined channels with no messages at the end.
uint64_t kbInboxSelected=0;
struct KbThread {uint64_t id;int latest;unsigned unread;};
constexpr unsigned KbInboxMax=64+channels::Max;
uint64_t kbThreadId(const ChatMessage& m){
 return channels::isChannel(m.destination)||m.outgoing?m.destination:m.source;
}
#include "UiKbChat.inc"
unsigned kbInbox(KbThread* rows){
 unsigned n=0;
 for(unsigned i=meshRadio.historyCount;i>0;i--){
  const auto& m=meshRadio.history[i-1];uint64_t id=kbThreadId(m);
  if(m.game||!id||id==meshRadio.nodeId||(channels::isChannel(id)&&!meshRadio.channel(id))||kbAttached(i-1))continue;
  unsigned row=0;while(row<n&&rows[row].id!=id)row++;
  if(row==n)rows[n++]={id,int(i-1),0};
  if(kbUnreadMessage(m))rows[row].unread++;
 }
 for(unsigned i=0;i<meshRadio.channelCount;i++){
  uint64_t id=meshRadio.channelList[i].id;unsigned row=0;while(row<n&&rows[row].id!=id)row++;
  if(row==n)rows[n++]={id,-1,0};
 }
 // Favourite contacts not written to yet.
 unsigned order[MAX_CONTACTS],k=sortedNodes(order);
 for(unsigned i=0;i<k&&n<KbInboxMax;i++){
  const Peer& p=meshRadio.peers[order[i]];if(!p.favorite)break;if(p.type!=1)continue;
  unsigned row=0;while(row<n&&rows[row].id!=p.id)row++;
  if(row==n)rows[n++]={p.id,-1,0};
 }
 return n;
}
unsigned kbInboxIndex(const KbThread* rows,unsigned n){
 for(unsigned i=0;i<n;i++)if(rows[i].id==kbInboxSelected)return i;
 return 0;
}
const ChatMessage* kbInboxMessage(){
 KbThread rows[KbInboxMax];unsigned n=kbInbox(rows);if(!n)return nullptr;
 int i=rows[kbInboxIndex(rows,n)].latest;return i<0?nullptr:&meshRadio.history[i];
}
void kbMoveInbox(int step){
 KbThread rows[KbInboxMax];unsigned n=kbInbox(rows);if(!n)return;
 int i=constrain(int(kbInboxIndex(rows,n))+step,0,int(n)-1);kbInboxSelected=rows[i].id;
}
void drawStar(int x,int y,uint16_t ink){
 static const uint8_t star[]={0x10,0x38,0xfe,0x7c,0x38,0x6c,0x44};hardware.canvas->drawBitmap(x,y,star,7,7,ink);
}
// Favourites: the node shown on Nodes (any type), the contact or room of the chat chosen in the inbox.
const Peer* favoriteTarget(){return page==Nodes?shownNode():page==Messages&&kbMode?meshRadio.findContact(kbInboxSelected):nullptr;}
String favoriteItem(){const Peer* p=favoriteTarget();return p&&p->favorite?t("Unfavorite","Убрать из избр."):t("Add to favorites","В избранное");}
void toggleFavorite(){
 const Peer* p=favoriteTarget();if(!p)return;uint64_t id=p->id;bool on=!p->favorite;
 if(!meshRadio.setFavorite(id,on)){notice(t("Not saved","Не сохранено"));return;}
 notice(on?t("Added to favorites","В избранном"):t("Not a favorite now","Убрано из избранного"));
 if(page==Nodes){unsigned order[MAX_CONTACTS],n=sortedNodes(order);for(unsigned i=0;i<n;i++)if(meshRadio.peers[order[i]].id==id)nodeIndex=i;} // it moved in the list
}
void kbReadChat(){if(kbMarkRead(composeTo))kbSaveMarks();}
void kbOpenInboxChat(){
 KbThread rows[KbInboxMax];unsigned n=kbInbox(rows);if(!n)return;
 kbInboxSelected=rows[kbInboxIndex(rows,n)].id;openCompose(kbInboxSelected,kbChatName(kbInboxSelected));
}
void drawKbInbox(){
 KbThread rows[KbInboxMax];unsigned n=kbInbox(rows);unsigned sel=kbInboxIndex(rows,n);
 if(n)kbInboxSelected=rows[sel].id;
 static Glide scroll,lift;
 listRows(scroll,lift,0,11,128,15,3,n,int(sel),[&](unsigned i,int y,uint16_t ink,bool){
  const auto& row=rows[i];String badge=row.unread?String(row.unread):String();
  int space=badge.length()?width(badge,small)+8:0;
  String name=kbChatName(row.id);
  if(channels::isChannel(row.id)&&row.id!=meshmesh::Broadcast&&!name.startsWith("#"))name="#"+name;
  const Peer* p=meshRadio.findContact(row.id);bool star=p&&p->favorite;if(star)drawStar(2,y+1,ink);
  say(star?11:2,y+7,fitted(name,(star?113:122)-space,small),small,ink);
  if(space){
   bool quiet=kbQuiet(row.id); // a muted chat: only the outline
   if(quiet)hardware.canvas->drawRoundRect(126-space,y+1,space,9,3,ink);else hardware.canvas->fillRoundRect(126-space,y+1,space,9,3,ink);
   sayRight(123,y+8,badge,small,quiet?ink:!ink);
  }
  if(row.latest>=0){
   const auto& m=meshRadio.history[row.latest];
   String text=m.outgoing?t("You: ","Вы: ")+messageText(m):messageText(m);
   text.replace("\n"," ");
   say(4,y+14,fitted(text,120,small),small,ink);
  }
 });
}
// What a search field lists, best matches first (in their order within the same score): chats or every node; a chat
// search of two letters and more also finds messages, newest first after the chats. Kept until something changes, for
// 2 s at most: the screen asks for it on every frame.
struct KbHit {uint64_t id;int8_t message;uint8_t from;}; // message: the history row, -1: the chat; from: where to show its text
constexpr unsigned KbHitMax=channels::Max+MAX_CONTACTS+64;
KbHit kbHits[KbHitMax];
unsigned kbFound(){
 static String line;static KbField field=FieldNone;static uint32_t revision=0,at=0;static unsigned count=0,peers=0,chats=0,history=0;
 if(field==kbField&&line==kbLine&&revision==meshRadio.historyRevision()&&history==meshRadio.historyCount&&peers==meshRadio.peerCount&&chats==meshRadio.channelCount&&millis()-at<2000)return count;
 field=kbField;line=kbLine;revision=meshRadio.historyRevision();history=meshRadio.historyCount;peers=meshRadio.peerCount;chats=meshRadio.channelCount;at=millis();
 uint64_t all[channels::Max+MAX_CONTACTS];uint8_t score[channels::Max+MAX_CONTACTS];unsigned n=0;
 if(kbField==FieldChat)n=kbChats(all);
 else{unsigned order[MAX_CONTACTS],k=sortedNodes(order);for(unsigned i=0;i<k;i++)all[n++]=meshRadio.peers[order[i]].id;}
 for(unsigned i=0;i<n;i++)score[i]=kbMatch(kbChatName(all[i]),kbLine);
 count=0;for(int want=3;want>0;want--)for(unsigned i=0;i<n;i++)if(score[i]==want)kbHits[count++]={all[i],-1,0};
 String q=kbLatin(kbLine);
 if(kbField!=FieldChat||q.length()<2)return count;
 for(int i=int(meshRadio.historyCount)-1;i>=0;i--){
  const auto& m=meshRadio.history[i];uint64_t id=kbThreadId(m);reactions::Parsed p;
  if(m.game||!id||id==meshRadio.nodeId||(channels::isChannel(id)&&!meshRadio.channel(id))||kbReaction(m,p))continue;
  String text=m.text;int found=kbLatin(text).indexOf(q);if(found<0)continue;
  // The word the match is in: the row starts with it.
  unsigned word=0,latin=0;for(unsigned k=0;k<text.length()&&int(latin)<found;){unsigned from=k;uint32_t c=utf8Next(text,k);latin+=kbLatin(text.substring(from,k)).length();if(int(latin)<=found&&(c==' '||c=='\n'))word=k;}
  kbHits[count++]={id,int8_t(i),uint8_t(word)};
 }
 return count;
}
void kbShowMessage(int index);
void kbOpenField(KbField f){
 kbField=f;kbSel=0;kbLine=f==FieldJoin?"#":f==FieldName?String(config.name):"";menuOpen=false;dirty=true;
}
// Enter in a field.
void kbFieldDone(){
 if(kbField==FieldChat||kbField==FieldNode){
  unsigned n=kbFound();
  if(!n){notice(t("No matches","Не найдено"));return;}
  uint64_t id=kbHits[kbSel%n].id;int message=kbHits[kbSel%n].message;KbField was=kbField;kbField=FieldNone;
  if(was==FieldNode){unsigned order[MAX_CONTACTS],k=sortedNodes(order);for(unsigned i=0;i<k;i++)if(meshRadio.peers[order[i]].id==id)nodeIndex=i;showPage(Nodes);return;}
  if(composing){composeTo=id;composeName=kbChatName(id);kbChatReset();kbReadChat();}
  else openCompose(id,kbChatName(id));
  if(message>=0)kbShowMessage(message);
  return;}
 String line=kbLine;line.trim();
 if(kbField==FieldJoin){if(line.length()<2){notice(t("Type a channel name","Введите название"));return;}MeshRadio::ChannelResult r=meshRadio.joinHashtag(line);if(r==MeshRadio::ChannelBadName){notice(t("Not a channel name","Не название канала"));return;}kbField=FieldNone;joinedNotice(r,channels::hashtag(line));return;}
 if(kbField==FieldName){if(!line.length())return;StaticJsonDocument<128>d;d["name"]=line;String cmd="set ";serializeJson(d,cmd);String r=executeCommand(cmd);
  kbField=FieldNone;notice(r.startsWith("OK")?t("Name: ","Имя: ")+String(config.name):r);return;}
}
void kbFieldKey(int key){
 bool search=kbField==FieldChat||kbField==FieldNode;
 if(key==0x86||key==0x82){kbField=FieldNone;return;}
 if(key==13){kbFieldDone();return;}
 if(search&&(key==0xb5||key==0xb6)){unsigned n=kbFound();if(n)kbSel=(kbSel+(key==0xb6?1:n-1))%n;return;}
 if(key==8){int i=kbLine.length();if(i){do i--;while(i>0&&(uint8_t(kbLine[i])&0xc0)==0x80);kbLine.remove(i);}kbSel=0;return;}
 unsigned room=kbField==FieldName?24:kbField==FieldJoin?31:20;
 if(key>=32&&key<127&&kbLine.length()<room){kbLine+=char(key);kbSel=0;}
}
void drawField(){
 auto& c=*hardware.canvas;c.fillScreen(0);
 bool search=kbField==FieldChat||kbField==FieldNode,blink=(millis()/500)%2;
 String title=kbField==FieldChat?t("To: ","Кому: "):t("Find: ","Найти: ");
 if(search){
  unsigned n=kbFound();if(n)kbSel%=n;
  String count=String(n);sayRight(128,7,count,small);
  say(0,7,title+kbLine,small);if(blink)c.fillRect(width(title+kbLine,small)+1,8,4,1,1);
  c.drawFastHLine(0,10,128,1);
  static Glide ls,lb;
  listRows(ls,lb,0,12,128,11,4,n,int(kbSel),[&](unsigned i,int y,uint16_t ink,bool){
   const KbHit hit=kbHits[i];String name=kbChatName(hit.id),kind;
   if(hit.message>=0){const ChatMessage& m=meshRadio.history[hit.message];String text=String(m.text).substring(hit.from);text.replace("\n"," ");
    String when=clockText(m.timestamp);int ww=width(when,small)+3;sayRight(126,y+9,when,small,ink);
    say(2,y+9,fitted((m.outgoing?t("You: ","Вы: "):String(m.name)+": ").substring(0,24)+text,124-ww,small),small,ink);return;}
   if(meshRadio.channel(hit.id))kind="#";
   else for(unsigned k=0;k<meshRadio.peerCount;k++)if(meshRadio.peers[k].id==hit.id){uint8_t type=meshRadio.peers[k].type;kind=type==2?"rpt":type==3?"room":type==4?"sensor":"";}
   int kw=kind.length()?width(kind,small)+3:0;say(2,y+9,fitted(name,124-kw,small),small,ink);if(kw)sayRight(126,y+9,kind,small,ink);});
  say(0,63,n?t("Enter: choose  Esc: back","Enter: выбор  Esc: назад"):t("No matches","Не найдено"),small);
 }else{
  say(0,7,kbField==FieldJoin?t("Join a #channel","Вступить в #канал"):t("Node name","Имя узла"),small);c.drawFastHLine(0,10,128,1);
  String shown=kbLine;while(width(shown,body)>120){unsigned i=0;utf8Next(shown,i);shown.remove(0,i);}
  say(1,34,shown,body);if(blink)c.fillRect(2+width(shown,body),36,5,2,1);
  if(kbField==FieldJoin)say(0,50,t("Anyone can read it","Его читают все"),small);
  say(0,63,t("Enter: OK  Esc: back","Enter: OK  Esc: назад"),small);
 }
 toast(22,2500);
 present();
}

// ":name:" shortcodes: common Slack/Discord names for the emoji the screens draw (EmojiData.h).
struct KbEmoji{const char* name;const char* text;};
const KbEmoji kbEmoji[]={
 {"smile","\U0001F642"},{"grin","\U0001F600"},{"joy","\U0001F602"},{"rofl","\U0001F923"},{"wink","\U0001F609"},{"blush","\U0001F60A"},
 {"heart_eyes","\U0001F60D"},{"kiss","\U0001F618"},{"yum","\U0001F60B"},{"tongue","\U0001F61B"},{"thinking","\U0001F914"},
 {"neutral","\U0001F610"},{"smirk","\U0001F60F"},{"unamused","\U0001F612"},{"eyeroll","\U0001F644"},{"sleep","\U0001F634"},
 {"mask","\U0001F637"},{"cool","\U0001F60E"},{"nerd","\U0001F913"},{"sad","\U0001F641"},{"cry","\U0001F622"},{"sob","\U0001F62D"},
 {"scream","\U0001F631"},{"angry","\U0001F620"},{"rage","\U0001F621"},{"skull","\U0001F480"},{"poop","\U0001F4A9"},{"ghost","\U0001F47B"},
 {"alien","\U0001F47D"},{"robot","\U0001F916"},{"heart","❤️"},{"broken_heart","\U0001F494"},{"100","\U0001F4AF"},
 {"boom","\U0001F4A5"},{"zzz","\U0001F4A4"},{"wave","\U0001F44B"},{"ok","\U0001F44C"},{"v","✌️"},{"+1","\U0001F44D"},
 {"-1","\U0001F44E"},{"clap","\U0001F44F"},{"pray","\U0001F64F"},{"muscle","\U0001F4AA"},{"eyes","\U0001F440"},{"shrug","\U0001F937"},
 {"facepalm","\U0001F926"},{"sun","☀️"},{"moon","\U0001F319"},{"star","⭐"},{"zap","⚡"},{"fire","\U0001F525"},
 {"snow","❄️"},{"cloud","☁️"},{"rain","\U0001F327️"},{"rainbow","\U0001F308"},{"ocean","\U0001F30A"},
 {"tree","\U0001F333"},{"mountain","⛰️"},{"dog","\U0001F436"},{"cat","\U0001F431"},{"fox","\U0001F98A"},{"bear","\U0001F43B"},
 {"coffee","☕"},{"beer","\U0001F37A"},{"wine","\U0001F377"},{"pizza","\U0001F355"},{"cake","\U0001F370"},{"tada","\U0001F389"},
 {"gift","\U0001F381"},{"trophy","\U0001F3C6"},{"dice","\U0001F3B2"},{"chess","♟️"},{"game","\U0001F3AE"},{"music","\U0001F3B5"},
 {"camera","\U0001F4F7"},{"phone","\U0001F4F1"},{"antenna","\U0001F4E1"},{"signal","\U0001F4F6"},{"battery","\U0001F50B"},
 {"bulb","\U0001F4A1"},{"pin","\U0001F4CD"},{"map","\U0001F5FA️"},{"compass","\U0001F9ED"},{"clock","⏰"},{"bell","\U0001F514"},
 {"key","\U0001F511"},{"lock","\U0001F512"},{"tools","\U0001F6E0️"},{"car","\U0001F697"},{"bike","\U0001F6B2"},
 {"plane","✈️"},{"rocket","\U0001F680"},{"house","\U0001F3E0"},{"tent","⛺"},{"check","✅"},{"x","❌"},
 {"question","❓"},{"warning","⚠️"},{"sos","\U0001F198"},{"red","\U0001F534"},{"green","\U0001F7E2"},{"flag","\U0001F6A9"},
 {"finish","\U0001F3C1"}};
const char* kbEmojiFor(const String& name){for(const auto& e:kbEmoji)if(name==e.name)return e.text;return nullptr;}

// The editor's text: insert at the cursor and erase before it, whole UTF-8 characters.
bool kbInsert(const String& s){
 if(draft.length()+s.length()>meshRadio.messageLimit(composeTo)){notice(t("Message is full","Сообщение заполнено"));return false;}
 kbCursor=min(kbCursor,unsigned(draft.length()));draft=draft.substring(0,kbCursor)+s+draft.substring(kbCursor);kbCursor+=s.length();return true;
}
unsigned kbPrev(unsigned at){if(!at)return 0;do at--;while(at>0&&(uint8_t(draft[at])&0xc0)==0x80);return at;}
unsigned kbNext(unsigned at){if(at>=draft.length())return draft.length();utf8Next(draft,at);return at;}
void kbErase(){kbCursor=min(kbCursor,unsigned(draft.length()));unsigned from=kbPrev(kbCursor);draft.remove(from,kbCursor-from);kbCursor=from;}
// ":name:" right before the cursor, its closing colon just typed: the emoji instead.
void kbShortcode(){
 if(kbCursor<3||draft[kbCursor-1]!=':')return;
 int open=int(kbCursor)-2;while(open>=0&&draft[open]!=':')open--;if(open<0||kbCursor-1-open>14||kbCursor-1-open<1)return;
 String name=draft.substring(open+1,kbCursor-1);for(unsigned i=0;i<name.length();i++)if(name[i]==' ')return;
 const char* e=kbEmojiFor(name);if(!e)return;
 unsigned keep=kbCursor;String before=draft;draft.remove(open,kbCursor-open);kbCursor=open;
 if(!kbInsert(e)){draft=before;kbCursor=keep;}
}
// Tab after "@ab": the contacts whose names match, the first of them as "@[Name] "; Tab again - the next.
bool kbComplete(){
 if(!(kbMention.on&&kbCursor==kbMention.end)){
  int at=-1;for(int i=int(kbCursor)-1;i>=0&&draft[i]!=' ';i--)if(draft[i]=='@'){at=i;break;}
  if(at<0)return false;
  String typed=draft.substring(at+1,kbCursor);if(typed.startsWith("["))typed.remove(0,1);if(typed.endsWith("]"))typed.remove(typed.length()-1);
  kbMention.on=true;kbMention.at=at;kbMention.end=kbCursor;kbMention.index=0;kbMention.typed=typed;
 }else kbMention.index++;
 unsigned order[MAX_CONTACTS],k=sortedNodes(order),n=0;const char* names[MAX_CONTACTS];
 for(int score=3;score>(kbMention.typed.length()?1:0);score--)for(unsigned i=0;i<k;i++){const Peer& p=meshRadio.peers[order[i]];if(kbMatch(p.name,kbMention.typed)==score)names[n++]=p.name;}
 if(!n){kbMention.on=false;notice(t("No matches","Не найдено"));return true;}
 String mention="@["+String(names[kbMention.index%n])+"] ";
 String before=draft;unsigned keep=kbCursor;draft.remove(kbMention.at,kbMention.end-kbMention.at);kbCursor=kbMention.at;
 if(!kbInsert(mention)){draft=before;kbCursor=keep;kbMention.on=false;return true;}
 kbMention.end=kbCursor;return true;
}
// The chat (drawTyped): the messages of composeTo as bubbles, the received ones on the left in a frame, ours on the
// right filled, with the delivery mark beside them (dots: queued, a tick: sent, two: delivered, "!": no ACK); in a
// channel the sender's name over a run of their messages. The draft is typed into the field under them, which grows
// to three rows. Up/Down pick a message (a ring; its sender or state, route and time in the title; a tall one scrolls
// in steps), Esc goes back to the newest; the view glides there (kbScrollTo, ease-out), new messages slide in.
struct KbItem{uint8_t index,height;bool name,tail;}; // a message: its history row, px with the gap under it
KbItem kbItems[64];unsigned kbCount=0;bool kbLaid=false;uint32_t kbLaidFor=0,kbNewest=0;
bool kbDetails=false;unsigned kbDetailsOffset=0;int kbPick=-1; // kbPick: the reaction chosen in the details
bool kbAlerts=false;unsigned kbAlertSel=0;                  // the notifications of the chat
ChatMessage kbDetailsSnapshot;
int kbFocus=-1;unsigned kbUnseen=0;            // the picked message, newest first (-1: none, the view keeps to the newest), new ones under it
float kbGlideFrom=0,kbGlideTo=0;uint32_t kbGlideAt=0; // the scroll, px up from the newest
constexpr uint32_t KbGlide=240;constexpr int KbBubble=98,KbRow=9;
String kbChatHint(){return t("OK: chat  < >","OK: чат  < >");}
bool kbInChat(const ChatMessage& m){
 if(m.game)return false;
 if(channels::isChannel(composeTo))return m.destination==composeTo;
 return !channels::isChannel(m.destination)&&(m.outgoing?m.destination:m.source)==composeTo;
}
uint64_t kbSender(const ChatMessage& m){return m.outgoing?0:m.source;}
uint32_t kbIdOf(const ChatMessage& m){return (m.id*2654435761u)^m.timestamp^uint32_t(m.source)^uint32_t(m.source>>32)^(m.outgoing?0x80000000u:0)^uint8_t(m.text[0]);}
// Rows at most w px wide, broken after a space when a word does not fit, and at line breaks.
unsigned kbWrap(const String& s,int w,const uint8_t* f,unsigned* start,unsigned most){
 unsigned rows=0,at=0;
 do{start[rows++]=at;int px=0;unsigned i=at,space=0;bool hard=false;
  while(i<s.length()){unsigned next=i;uint32_t cp=utf8Next(s,next);if(cp=='\n'){i=next;hard=true;break;}
   int g=glyph(0,0,cp,f,0,false);if(px+g>w&&i>at)break;px+=g;i=next;if(cp==' ')space=i;}
  if(!hard&&i<s.length()&&space>at)i=space;at=i;}while(at<s.length()&&rows<most);
 return rows;
}
String kbRowText(const String& s,const unsigned* start,unsigned rows,unsigned r){String row=s.substring(start[r],r+1<rows?start[r+1]:s.length());if(row.endsWith("\n"))row.remove(row.length()-1);return row;}
float kbEase(float x){x=1-x;return 1-x*x*x;}
float kbScroll(){uint32_t d=millis()-kbGlideAt;return d>=KbGlide?kbGlideTo:kbGlideFrom+(kbGlideTo-kbGlideFrom)*kbEase(d/float(KbGlide));}
bool kbGliding(){return composing&&!kbField&&millis()-kbGlideAt<KbGlide+60;} // and a frame after it, at the end
void kbScrollTo(float to){kbGlideFrom=kbScroll();kbGlideTo=to;kbGlideAt=millis();}
void kbChatReset(){kbDetails=kbAlerts=false;kbFocus=-1;kbUnseen=0;kbLaid=false;kbNewest=0;kbGlideFrom=kbGlideTo=0;kbGlideAt=millis()-KbGlide-60;}
// The chat's messages newest first with their heights, laid out again when the history or the chat changes. New ones
// slide in from under the field; with a message picked the view stays where it is and counts them.
void kbArrange(){
 unsigned n=meshRadio.historyCount; // a message added, dropped or erased changes the count or the ends of the history
 uint32_t key=n*7+uint32_t(composeTo)+uint32_t(composeTo>>32)*13+(n?kbIdOf(meshRadio.history[n-1])*31+kbIdOf(meshRadio.history[0]):0);
 if(kbLaid&&key==kbLaidFor)return;
 kbLaid=true;kbLaidFor=key;kbCount=0;
 for(int i=int(meshRadio.historyCount)-1;i>=0&&kbCount<64;i--)if(kbInChat(meshRadio.history[i])&&!kbAttached(i))kbItems[kbCount++].index=i;
 bool channel=channels::isChannel(composeTo);unsigned start[12];
 for(unsigned i=0;i<kbCount;i++){KbItem& it=kbItems[i];const ChatMessage& m=meshRadio.history[it.index];
  uint64_t who=kbSender(m);bool olderSame=i+1<kbCount&&kbSender(meshRadio.history[kbItems[i+1].index])==who,newerSame=i&&kbSender(meshRadio.history[kbItems[i-1].index])==who;
  it.name=channel&&!m.outgoing&&!olderSame;it.tail=!newerSame;
  unsigned rows=kbWrap(messageText(m),KbBubble-6,small,start,12);
  it.height=(i&&!newerSame?4:2)+rows*KbRow+2+(it.name?10:0)+(kbHasReactions(it.index)?10:0);}
 uint32_t newest=kbCount?kbIdOf(meshRadio.history[kbItems[0].index]):0;
 if(kbNewest&&newest!=kbNewest){int arrived=-1,px=0;
  for(unsigned i=0;i<kbCount;i++){if(kbIdOf(meshRadio.history[kbItems[i].index])==kbNewest){arrived=i;break;}px+=kbItems[i].height;}
  if(arrived>0){if(kbFocus<0){kbGlideFrom=kbScroll()-px;kbGlideTo=0;kbGlideAt=millis();}
   else{kbFocus+=arrived;kbUnseen+=arrived;kbGlideFrom+=px;kbGlideTo+=px;}}}
 kbNewest=newest;if(kbFocus>=int(kbCount))kbFocus=int(kbCount)-1;
}
// The field's rows for the draft, and the room the messages get over it (2 px kept under the title for the ring).
unsigned kbFieldRows(){unsigned start[24];return min(3u,kbWrap(draft,122,small,start,24));}
int kbFieldTop(){return 64-int(kbFieldRows()*KbRow+2);}
int kbRoom(){return kbFieldTop()-13;}
int kbBottomOf(int i){int b=0;for(int k=0;k<i;k++)b+=kbItems[k].height;return b;}
int kbMost(){return max(0,kbBottomOf(kbCount)-kbRoom());}
// The picked message into view with as little a move as it takes; a taller one shows its top or its bottom first.
void kbReveal(bool top,bool glide=true){
 int room=kbRoom(),b=kbBottomOf(kbFocus),h=kbItems[kbFocus].height;float s=kbGlideTo;
 if(h>room)s=top?b+h-room:b;else if(b<s)s=b;else if(b+h>s+room)s=b+h-room;
 s=constrain(s,0.f,float(kbMost()));if(glide)kbScrollTo(s);else{kbGlideFrom=kbGlideTo=s;kbGlideAt=millis()-KbGlide-60;}
}
void kbOlder(){
 kbArrange();if(!kbCount)return;int room=kbRoom();
 if(kbFocus>=0){int b=kbBottomOf(kbFocus),h=kbItems[kbFocus].height;if(h>room&&b+h>kbGlideTo+room+1){kbScrollTo(min(float(b+h-room),kbGlideTo+28));return;}}
 if(kbFocus+1>=int(kbCount))return;
 kbFocus++;kbReveal(false);
}
void kbNewer(){
 kbArrange();if(kbFocus<0)return;int room=kbRoom();
 int b=kbBottomOf(kbFocus),h=kbItems[kbFocus].height;if(h>room&&b<kbGlideTo-1){kbScrollTo(max(float(b),kbGlideTo-28));return;}
 kbFocus--;if(kbFocus<0){kbUnseen=0;kbScrollTo(0);return;}
 if(unsigned(kbFocus)<kbUnseen)kbUnseen=kbFocus;
 kbReveal(true);
}
// A found message: its chat is open, the message picked.
void kbShowMessage(int index){
 kbArrange();for(unsigned i=0;i<kbCount;i++)if(kbItems[i].index==index){kbFocus=i;kbReveal(true,false);return;}
}
void kbToNewest(){if(kbFocus<0)return;kbFocus=-1;kbUnseen=0;kbScrollTo(0);}
const ChatMessage& kbDetailsMessage(){
 for(unsigned i=meshRadio.historyCount;i>0;i--){
  const auto& m=meshRadio.history[i-1];
  if(m.source==kbDetailsSnapshot.source&&m.destination==kbDetailsSnapshot.destination&&
     m.id==kbDetailsSnapshot.id&&m.session==kbDetailsSnapshot.session&&m.outgoing==kbDetailsSnapshot.outgoing)return m;
 }
 return kbDetailsSnapshot;
}
const char* kbDelivery(const ChatMessage& m){
 switch(m.status){
  case ChatMessage::Queued:return tr("queued","очередь");
  case ChatMessage::Sent:return tr("sent","отправл.");
  case ChatMessage::Delivered:return tr("delivered","доставл.");
  case ChatMessage::Failed:return tr("no ACK","нет ACK");
  default:return tr("Received","Получено");
 }
}
bool kbDetailsAction(const ChatMessage& m){
 return m.outgoing?!draft.length():channels::isChannel(m.destination);
}
// A reaction to the message in the details: it goes out as a message, and the chat shows it under this one.
bool kbCanReact(const ChatMessage& m){return !m.outgoing&&kbReactable(m);}
void kbReact(){
 const auto& m=kbDetailsMessage();char hash[reactions::HashLen+1],wire[96];reactions::hash(m.text,m.senderTime(),hash);
 if(!kbCanReact(m)||!reactions::build(kbPicks[kbPick],channels::isChannel(composeTo)?m.name:nullptr,hash,wire,sizeof wire)||
    strlen(wire)>meshRadio.messageLimit(composeTo)||!meshRadio.sendMessage(wire,composeTo)){notice(t("Not sent: radio busy?","Не отправлено"));return;}
 kbDetails=false;
}
// The start of the message in quotes before the draft; in a channel the author is mentioned.
void kbQuote(const ChatMessage& m){
 String text=messageText(m);text.replace("\n"," ");unsigned end=0;for(int i=0;i<24&&end<text.length();i++)utf8Next(text,end);
 String quote=(channels::isChannel(composeTo)&&!m.outgoing?"@["+String(m.name)+"] ":String())+"«"+text.substring(0,end)+(end<text.length()?"…» ":"» ");
 unsigned keep=kbCursor;kbCursor=0;if(!kbInsert(quote)){kbCursor=keep;return;}
 kbCursor=draft.length();kbDetails=false;kbToNewest();
}
void kbDetailsKey(int key){
 if(key==0x86&&kbPick>=0){kbPick=-1;return;}
 if(key==13&&kbPick>=0){kbReact();return;}
 if(key==0x86||key==0x82||key==13){kbDetails=false;return;}
 if((key==0xb4||key==0xb7)&&kbCanReact(kbDetailsMessage()))kbPick=kbPick<0?(key==0xb7?0:KbPicks-1):(kbPick+(key==0xb7?1:KbPicks-1))%KbPicks;
 if(key=='r'||key=='R'){kbQuote(kbDetailsMessage());return;}
 if(key==0xb5&&kbDetailsOffset)kbDetailsOffset--;
 if(key==0xb6&&kbDetailsOffset<32)kbDetailsOffset++;
 if(key==cardkb::Tab){
  const auto& m=kbDetailsMessage();
  if(!kbDetailsAction(m))return;
  if(m.outgoing){draft=m.text;kbCursor=draft.length();}
  else if(!kbInsert("@["+String(m.name)+"] "))return;
  kbDetails=false;kbToNewest();
 }
}
String kbHop(const uint8_t* hash,uint8_t size){
 char hex[7];for(unsigned i=0;i<size;i++)snprintf(hex+2*i,3,"%02X",unsigned(hash[i]));
 const Peer* match=nullptr;
 for(unsigned i=0;i<meshRadio.peerCount;i++){
  const auto& p=meshRadio.peers[i];if((p.type!=2&&p.type!=3)||memcmp(p.publicKey,hash,size))continue;
  if(match)return hex;
  match=&p;
 }
 return match?String(hex)+" "+match->name:String(hex);
}
void drawKbDetails(){
 auto& c=*hardware.canvas;c.fillScreen(0);
 const auto& m=kbDetailsMessage();
 String rows[36];unsigned n=0;
 rows[n++]=String(kbDelivery(m))+"  "+clockText(m.timestamp);
 rows[n++]=m.outgoing?composeName:String(m.name);
 bool path=m.pathLen<0xc0;
 unsigned count=path?(m.pathLen&63):0,size=(m.pathLen>>6)+1;
 const char* mode=m.route==ChatMessage::RouteFlood?"flood":m.route==ChatMessage::RouteDirect?tr("direct","напрямую"):"--";
 rows[n++]=t("Hops","Хопы")+String(": ")+(m.hops!=255?String(m.hops):path?String(count):String("--"))+"  "+mode;
 if(m.signal)rows[n++]=(m.rssi<0?String(m.rssi)+" dBm  ":String())+"SNR "+String(m.snr/4.f,2);
 if(m.tries)rows[n++]=t("Attempts","Попытки")+String(": ")+String(m.tries);
 if(m.heard)rows[n++]=t("Copies heard","Слышно копий")+String(": ")+String(m.heard);
 {int at=kbHistoryIndex(m);String got=at>=0?kbReactions(at):String();if(got.length())rows[n++]=t("Reactions","Реакции")+": "+got;}
 String label=m.outgoing&&m.route==ChatMessage::RouteFlood&&m.status==ChatMessage::Delivered?t("Path from ACK","Путь из ACK"):t("Path","Путь");
 if(!path)rows[n++]=label+": --";
 else if(!count)rows[n++]=label+": "+t("direct","напрямую");
 else{
  rows[n++]=label;
  unsigned saved=min(count,unsigned(sizeof(m.path)/size));
  for(unsigned i=0;i<saved;i++)rows[n++]=String(i+1)+". "+kbHop(m.path+i*size,size);
  if(saved<count)rows[n++]="+"+String(count-saved)+" ...";
 }
 for(unsigned i=0;i<m.echoes&&i<4;i++){
  const auto& e=m.echo[i];if(!e.size||e.size>3)continue;
  rows[n++]="~ "+kbHop(e.hash,e.size)+" "+String(e.snr/4.f,1);
 }
 constexpr unsigned shown=4;
 kbDetailsOffset=min(kbDetailsOffset,n>shown?n-shown:0u);
 say(0,8,t("Details","Карточка"),small);
 if(n>shown)sayRight(128,8,String(kbDetailsOffset+1)+"/"+String(n),small);
 c.drawFastHLine(0,10,128,1);
 for(unsigned i=0;i<shown&&kbDetailsOffset+i<n;i++)say(1,20+i*10,fitted(rows[kbDetailsOffset+i],126,small),small);
 if(kbPick>=0){ // the reactions over the footer, the chosen one framed
  c.fillRect(0,48,128,16,0);c.drawFastHLine(0,48,128,1);
  for(int i=0;i<KbPicks;i++){int x=2+i*21;say(x+4,61,kbPicks[i],body);if(i==kbPick)c.drawRoundRect(x,50,20,14,4,1);}
  toast(22,2500);present();return;
 }
 String keys=kbCanReact(m)?t("<>: react","<>: реакция")+"  "+t("R: quote","R: цитата"):t("R: quote","R: цитата");
 say(0,63,keys,small);
 if(width(keys,small)<56&&kbDetailsAction(m))sayRight(128,63,m.outgoing?t("Tab: send again","Tab: ещё раз"):t("Tab: @mention","Tab: @упомянуть"),small);
 else if(n>shown)sayRight(128,63,"^v",small);
 toast(22,2500);
 present();
}
// The notifications of the chat: the rule in force has a dot.
void kbAlertsKey(int key){
 if(key==0x86||key==0x82){kbAlerts=false;return;}
 if(key==0xb5||key==0xb6)kbAlertSel=(kbAlertSel+(key==0xb6?1:AlertChoices-1))%AlertChoices;
 if(key==13&&kbSaveAlert(composeTo,kbAlertSel)){kbAlerts=false;notice(kbAlertName(kbAlertSel));}
}
void drawKbAlerts(){
 auto& c=*hardware.canvas;c.fillScreen(0);
 KbRule* rule=kbRule(composeTo);bool paused=rule&&kbPaused(*rule);
 String until=paused?"> "+clockText(rule->until):String();int uw=until.length()?width(until,small)+3:0;
 say(0,7,fitted(composeName,126-uw,small),small);if(uw)sayRight(128,7,until,small);c.drawFastHLine(0,10,128,1);
 unsigned now=rule?rule->mode:AlertDefault;static Glide scroll,lift;
 listRows(scroll,lift,0,12,128,13,4,AlertChoices,int(kbAlertSel),[&](unsigned i,int y,uint16_t ink,bool){
  if(i==now&&!paused)hardware.canvas->fillCircle(4,y+6,2,ink);say(10,y+10,fitted(kbAlertName(i),116,body),body,ink);});
 toast(22,2500);present();
}
void typedKey(int key){
 if(cardkb::fn(key))return;
 if(kbAlerts){kbAlertsKey(key);return;}
 if(kbDetails){kbDetailsKey(key);return;}
 if(kbField){kbFieldKey(key);return;}
 kbCursor=min(kbCursor,unsigned(draft.length()));
 bool tab=key==cardkb::Tab;if(!tab)kbMention.on=false;
 if(key==0xb5){kbOlder();return;}
 if(key==0xb6){kbNewer();return;}
 if(key==13&&kbFocus>=0){kbArrange();if(kbFocus>=0){kbDetailsSnapshot=meshRadio.history[kbItems[kbFocus].index];kbDetails=true;kbDetailsOffset=0;kbPick=-1;return;}}
 if(key==13&&!draft.length()){kbAlerts=true;kbAlertSel=kbAlert(composeTo);return;}
 if(key==0x86&&kbFocus>=0){kbToNewest();return;}
 if(key!=0x86&&key!=0x82)kbToNewest(); // typing goes back to the newest
 if(tab){if(!kbComplete())kbOpenField(FieldChat);return;}
 if(key==0xb4){kbCursor=kbPrev(kbCursor);return;}
 if(key==0xb7){kbCursor=kbNext(kbCursor);return;}
 if(key==13){if(draft.length()>meshRadio.messageLimit(composeTo)){notice(t("Message is full","Сообщение заполнено"));return;}sendDraft();return;}
 if(key==8){kbErase();return;}
 if(key==0x86){composing=false;if(draft.length())notice(kbDraftKept());return;}
 if(key==0x82){composing=false;draft="";kbCursor=0;notice(t("Draft discarded","Черновик удалён"));return;} // Home (USB)
 if(key>=32&&key<127){if(kbInsert(String(char(key)))&&key==':')kbShortcode();return;}
}
// The delivery mark: its right end at x, its bottom at y.
void kbTicks(int x,int y,uint8_t status){
 auto& c=*hardware.canvas;
 auto tick=[&](int r){c.drawLine(r-6,y-2,r-4,y,1);c.drawLine(r-4,y,r,y-4,1);};
 if(status==ChatMessage::Queued)for(int i=0;i<3;i++)c.drawPixel(x-6+i*3,y,1);
 else if(status==ChatMessage::Sent)tick(x);
 else if(status==ChatMessage::Delivered){tick(x-4);tick(x);}
 else if(status==ChatMessage::Failed){c.drawFastVLine(x-1,y-6,5,1);c.drawPixel(x-1,y,1);}
}
// One message, the top of its block (the name, then the bubble) at y.
void kbBubble(const KbItem& it,int y,bool focus){
 auto& c=*hardware.canvas;const ChatMessage& m=meshRadio.history[it.index];
 String text=messageText(m);unsigned start[12],rows=kbWrap(text,KbBubble-6,small,start,12);
 int w=0;for(unsigned r=0;r<rows;r++)w=max(w,width(kbRowText(text,start,rows,r),small));
 w=max(w+6,10);int h=rows*KbRow+2;
 if(it.name){say(3,y+7,fitted(m.name,110,small),small);y+=10;}
 int x=m.outgoing?125-w:2;
 if(m.outgoing){c.fillRoundRect(x,y,w,h,3,1);if(it.tail)c.fillTriangle(x+w-4,y+h-5,x+w+1,y+h-1,x+w-4,y+h-1,1);}
 else{c.drawRoundRect(x,y,w,h,3,1);if(it.tail){c.drawFastHLine(x-2,y+h-1,4,1);c.drawLine(x-2,y+h-1,x,y+h-3,1);}}
 for(unsigned r=0;r<rows;r++)say(x+3,y+8+r*KbRow,kbRowText(text,start,rows,r),small,m.outgoing?0:1);
 if(m.outgoing)kbTicks(x-3,y+h-2,m.status);
 {String got=kbReactions(it.index);if(got.length()){if(m.outgoing)sayRight(125,y+h+9,got,small);else say(x+2,y+h+9,got,small);}}
 if(focus)c.drawRoundRect(x-2,y-2,w+4,h+4,5,1);
}
void drawTyped(){
 if(kbAlerts){drawKbAlerts();return;}
 if(kbDetails){drawKbDetails();return;}
 if(kbField){drawField();return;}
 auto& c=*hardware.canvas;c.fillScreen(0);
 kbCursor=min(kbCursor,unsigned(draft.length()));kbArrange();
 int top=kbFieldTop();float s=min(kbScroll(),float(kbMost()+0));
 // The messages from the newest up; the title and the field are drawn over what slides under them.
 int bottom=top,b=0;
 for(unsigned i=0;i<kbCount;i++){const KbItem& it=kbItems[i];int yb=bottom-b+int(lroundf(s)),yt=yb-it.height;b+=it.height;
  if(yb<=0)break;if(yt<top)kbBubble(it,yt,int(i)==kbFocus);}
 if(!kbCount){String none=t("No messages yet","Сообщений ещё нет");say((128-width(none,small))/2,(11+top)/2+3,none,small);}
 // The title: the chat, or the picked message - who wrote it (ours: its state), the route and the time.
 c.fillRect(0,0,128,11,0);
 if(kbFocus>=0){const ChatMessage& m=meshRadio.history[kbItems[kbFocus].index];
  const char* states[]={"",tr("queued","очередь"),tr("sent","отправл."),tr("delivered","доставл."),tr("no ACK","нет ACK")};
  String route=meshRadio.routeText(m,true),right=(route.length()?route+" ":String())+clockText(m.timestamp);
  sayRight(128,7,right,small);say(0,7,fitted(m.outgoing?String(states[m.status]):String(m.name),124-width(right,small),small),small);}
 else{c.drawLine(3,1,0,4,1);c.drawLine(0,4,3,7,1); // "<": Esc goes back
  int left=int(meshRadio.messageLimit(composeTo))-int(draft.length()); // below 0: too long for this chat
  String bytes=draft.length()?String(left):String();int bw=bytes.length()?width(bytes,small)+3:0;
  if(bw)sayRight(128,7,bytes,small);say(6,7,fitted(composeName,122-bw,small),small);}
 c.drawFastHLine(0,10,128,1);
 // New messages under the picked one.
 if(kbFocus>=0&&kbUnseen){String n=String(kbUnseen);int w=width(n,small)+10;c.fillRoundRect(126-w,top-12,w,10,3,1);
  c.fillTriangle(129-w,top-9,135-w,top-9,132-w,top-6,0);say(134-w,top-4,n,small,0);}
 // The field: the draft wrapped, three rows around the cursor, or what the keys do.
 c.fillRect(0,top-1,128,65-top,0);c.drawRoundRect(0,top,128,64-top,4,1);
 bool blink=(millis()/500)%2;
 if(!draft.length()){
  String tip=t("Tab: chats  OK: alerts","Tab: чаты  OK: звук");
  if(kbFocus>=0)tip="Enter: "+t("Details","Карточка");
  say(5,top+8,fitted(tip,118,small),small);if(blink&&kbFocus<0)c.drawFastVLine(3,top+2,8,1);
 }else{
  unsigned start[24],rows=kbWrap(draft,122,small,start,24);
  unsigned row=0;for(unsigned r=0;r<rows;r++)if(start[r]<=kbCursor)row=r;
  unsigned first=row>=2?row-2:0;if(rows>3&&first+3>rows)first=rows-3;
  for(unsigned r=first;r<rows&&r<first+3;r++)say(3,top+8+(r-first)*KbRow,kbRowText(draft,start,rows,r),small);
  int cx=width(draft.substring(start[row],kbCursor),small);
  if(blink)c.drawFastVLine(min(3+cx,125),top+2+(row-first)*KbRow,8,1);
  if(first)c.fillTriangle(122,top+4,126,top+4,124,top+2,1); // more text above
  if(first+3<rows)c.fillTriangle(122,62,126,62,124,64,1);   // and below
 }
 toast(22,2500);
 present();
}
