// Included by UiCompose.inc on the Heltec V4 (Board.h MM_CARDKB): the message editor of the plug-in keyboard (M5Stack
// CardKB, the SlideKB module of MeshSlide; CardKb.h) and the texts of the keyboard. The other boards build without
// this file, and the nRF52 images leave its strings out of their translation tables and fonts (tools/i18n.py CARDKB).
// The editor: the chat, the input language and the UTF-8 bytes left on top; the text wrapped to the screen, three rows
// around the cursor. Left/Right move the cursor, Del erases before it. Up/Down change the recipient: the channels
// (Public first), then the chat contacts in the order of the Nodes screen; Tab finds one by name; the text stays.
// Tab after "@ab" completes a contact's mention "@[Name] " (again: the next one), ":name:" turns into an emoji.
// Enter sends, Esc leaves and keeps the draft for the same chat (another chat starts a new one); a pulled-out keyboard
// leaves it the same way (kbSync).
// Fields: one line typed over the screen (kbField): finding a chat or a node by name, a hashtag channel to join,
// the node name. A Latin search also finds Cyrillic names (kbLatin: "dru" - "Друзья").
String kbMenuHint(){return t("Tab: menu","Tab: меню");}
String kbPlugText(bool in){return in?t("Keyboard connected","Клавиатура подкл."):t("Keyboard unplugged","Клавиатура отключена");}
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
 return meshRadio.idText(id);
}
// Recipients in their order: the channels (Public first), then the chat contacts as on the Nodes screen.
unsigned kbChats(uint64_t* ids){
 unsigned n=0;for(unsigned i=0;i<meshRadio.channelCount;i++)ids[n++]=meshRadio.channelList[i].id;
 unsigned order[MAX_CONTACTS],k=sortedNodes(order);for(unsigned i=0;i<k;i++)if(meshRadio.peers[order[i]].type==1)ids[n++]=meshRadio.peers[order[i]].id;
 return n;
}
// What a search field lists, best matches first (in their order within the same score): chats or every node.
unsigned kbFound(uint64_t* ids){
 uint64_t all[channels::Max+MAX_CONTACTS];unsigned n=0;
 if(kbField==FieldChat)n=kbChats(all);
 else{unsigned order[MAX_CONTACTS],k=sortedNodes(order);for(unsigned i=0;i<k;i++)all[n++]=meshRadio.peers[order[i]].id;}
 unsigned found=0;for(int score=3;score>0;score--)for(unsigned i=0;i<n;i++)if(kbMatch(kbChatName(all[i]),kbLine)==score)ids[found++]=all[i];
 return found;
}
// Up/Down: the next or the previous recipient (Public stands for an unknown one).
void kbPick(int step){
 uint64_t ids[channels::Max+MAX_CONTACTS];unsigned n=kbChats(ids);
 int at=0;for(unsigned i=0;i<n;i++)if(ids[i]==composeTo)at=i+step;
 composeTo=ids[(at%int(n)+n)%n];composeName=kbChatName(composeTo);
}
void kbOpenField(KbField f){
 kbField=f;kbSel=0;kbLine=f==FieldJoin?"#":f==FieldName?String(config.name):"";menuOpen=false;dirty=true;
}
// Enter in a field.
void kbFieldDone(){
 if(kbField==FieldChat||kbField==FieldNode){
  uint64_t ids[channels::Max+MAX_CONTACTS];unsigned n=kbFound(ids);
  if(!n){notice(t("No matches","Не найдено"));return;}
  uint64_t id=ids[kbSel%n];KbField was=kbField;kbField=FieldNone;
  if(was==FieldNode){unsigned order[MAX_CONTACTS],k=sortedNodes(order);for(unsigned i=0;i<k;i++)if(meshRadio.peers[order[i]].id==id)nodeIndex=i;showPage(Nodes);return;}
  if(composing){composeTo=id;composeName=kbChatName(id);}else openCompose(id,kbChatName(id));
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
 if(search&&(key==0xb5||key==0xb6)){uint64_t ids[channels::Max+MAX_CONTACTS];unsigned n=kbFound(ids);if(n)kbSel=(kbSel+(key==0xb6?1:n-1))%n;return;}
 if(key==8){int i=kbLine.length();if(i){do i--;while(i>0&&(uint8_t(kbLine[i])&0xc0)==0x80);kbLine.remove(i);}kbSel=0;return;}
 unsigned room=kbField==FieldName?24:kbField==FieldJoin?31:20;
 if(key>=32&&key<127&&kbLine.length()<room){kbLine+=char(key);kbSel=0;}
}
void drawField(){
 auto& c=*hardware.canvas;c.fillScreen(0);
 bool search=kbField==FieldChat||kbField==FieldNode,blink=(millis()/500)%2;
 String title=kbField==FieldChat?t("To: ","Кому: "):t("Find: ","Найти: ");
 if(search){
  uint64_t ids[channels::Max+MAX_CONTACTS];unsigned n=kbFound(ids);if(n)kbSel%=n;
  String count=String(n);sayRight(128,7,count,small);
  say(0,7,title+kbLine,small);if(blink)c.fillRect(width(title+kbLine,small)+1,8,4,1,1);
  c.drawFastHLine(0,10,128,1);
  int first=max(0,min(int(kbSel)-1,int(n)-4));
  for(unsigned i=first;i<n&&i<unsigned(first+4);i++){int y=12+(i-first)*11;bool focus=i==kbSel;if(focus)c.fillRect(0,y,128,11,1);
   String name=kbChatName(ids[i]),kind;
   if(meshRadio.channel(ids[i]))kind="#";
   else for(unsigned k=0;k<meshRadio.peerCount;k++)if(meshRadio.peers[k].id==ids[i]){uint8_t type=meshRadio.peers[k].type;kind=type==2?"rpt":type==3?"room":type==4?"sensor":"";}
   int kw=kind.length()?width(kind,small)+3:0;say(2,y+9,fitted(name,124-kw,small),small,focus?0:1);if(kw)sayRight(126,y+9,kind,small,focus?0:1);}
  say(0,63,n?t("Enter: choose  Esc: back","Enter: выбор  Esc: назад"):t("No matches","Не найдено"),small);
 }else{
  say(0,7,kbField==FieldJoin?t("Join a #channel","Вступить в #канал"):t("Node name","Имя узла"),small);c.drawFastHLine(0,10,128,1);
  String shown=kbLine;while(width(shown,body)>120){unsigned i=0;utf8Next(shown,i);shown.remove(0,i);}
  say(1,34,shown,body);if(blink)c.fillRect(2+width(shown,body),36,5,2,1);
  if(kbField==FieldJoin)say(0,50,t("Anyone can read it","Его читают все"),small);
  say(0,63,t("Enter: OK  Esc: back","Enter: OK  Esc: назад"),small);
 }
 if(action.length()&&millis()-actionAt<2500){c.fillRect(0,22,128,20,0);c.drawRect(0,22,128,20,1);say(3,36,clipped(action,20));}
 hardware.flush();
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
void typedKey(int key){
 if(kbField){kbFieldKey(key);return;}
 kbCursor=min(kbCursor,unsigned(draft.length()));
 bool tab=key==cardkb::Tab;if(!tab)kbMention.on=false;
 if(tab){if(!kbComplete())kbOpenField(FieldChat);return;}
 if(key==0xb5||key==0xb6){kbPick(key==0xb6?1:-1);return;}
 if(key==0xb4){kbCursor=kbPrev(kbCursor);return;}
 if(key==0xb7){kbCursor=kbNext(kbCursor);return;}
 if(key==13){if(draft.length()>meshRadio.messageLimit(composeTo)){notice(t("Message is full","Сообщение заполнено"));return;}sendDraft();if(!composing)kbCursor=0;return;}
 if(key==8){kbErase();return;}
 if(key==0x86){composing=false;if(draft.length())notice(kbDraftKept());return;}
 if(key==0x82){composing=false;draft="";kbCursor=0;notice(t("Draft discarded","Черновик удалён"));return;} // Home (USB)
 if(key>=32&&key<127){if(kbInsert(String(char(key)))&&key==':')kbShortcode();return;}
 // Fn keys: nothing yet (the Russian layout, docs/slidekb.md).
}
void drawTyped(){
 if(kbField){drawField();return;}
 auto& c=*hardware.canvas;c.fillScreen(0);
 kbCursor=min(kbCursor,unsigned(draft.length()));
 int left=int(meshRadio.messageLimit(composeTo))-int(draft.length()); // below 0: too long for this chat
 String bytes=String(left);int x=128-width(bytes,small);say(x,7,bytes,small);
 String lang="EN";int lw=width(lang,small)+4;x-=lw+3;c.fillRect(x,0,lw,9,1);say(x+2,7,lang,small,0);
 say(0,7,clipped(t("To ","Кому: ")+composeName,max(4,(x-3)/5)),small);
 c.drawFastHLine(0,10,128,1);
 // Rows at most W px wide, broken after a space when a word does not fit.
 constexpr int W=126;constexpr unsigned Max=24;unsigned start[Max],rows=0,at=0;
 do{start[rows++]=at;int px=0;unsigned i=at,space=0;
  while(i<draft.length()){unsigned next=i;uint32_t cp=utf8Next(draft,next);int w=glyph(0,0,cp,body,0,false);if(px+w>W&&i>at)break;px+=w;i=next;if(cp==' ')space=i;}
  if(i<draft.length()&&space>at)i=space;at=i;}while(at<draft.length()&&rows<Max);
 // The cursor's row: the last that starts at or before it; at the very end of a full row it takes the next one.
 unsigned row=0;for(unsigned r=0;r<rows;r++)if(start[r]<=kbCursor)row=r;
 int cx=width(draft.substring(start[row],kbCursor),body);
 if(kbCursor==draft.length()&&row==rows-1&&cx>W-5&&rows<Max){start[rows++]=draft.length();row=rows-1;cx=0;}
 unsigned first=row>=2?row-2:0;if(rows>3&&first+3>rows)first=rows-3;
 for(unsigned r=first;r<rows&&r<first+3;r++){unsigned end=r+1<rows?start[r+1]:draft.length();say(1,23+(r-first)*12,draft.substring(start[r],end),body);}
 if((millis()/500)%2){if(kbCursor<draft.length())c.drawFastVLine(cx,14+(row-first)*12,11,1);else c.fillRect(1+cx,24+(row-first)*12,5,2,1);}
 if(first)c.fillTriangle(122,16,127,16,124,13,1); // more text above
 if(first+3<rows)c.fillTriangle(122,50,127,50,124,53,1); // and below
 // An empty draft tells how to pick the recipient, a typed one how to send it.
 say(0,63,draft.length()?t("Enter: send  Esc: back","Enter: отпр.  Esc: назад"):t("Tab: find  ^v: next","Tab: поиск  ^v: далее"),small);
 if(action.length()&&millis()-actionAt<2500){c.fillRect(0,22,128,20,0);c.drawRect(0,22,128,20,1);say(3,36,clipped(action,20));}
 hardware.flush();
}
