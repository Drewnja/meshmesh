// Device-local notification overrides. A temporary mute preserves the previous mode.
namespace inbox {
enum Alert:uint8_t {Default,Every,Tagged,Silent};
struct Rule {uint64_t id=0;uint32_t until=0;Alert mode=Default;};
struct Rules {uint32_t version=1;Rule entries[MAX_CONTACTS+channels::Max];uint32_t crc=0;};
Rules rules;
Rule* find(uint64_t id){
 static bool loaded=false;
 if(!loaded){
  loaded=true;
  if(!readStored("/meshmesh/alerts.bin","/meshmesh/alerts.tmp",&rules,sizeof rules)||
     rules.version!=1||rules.crc!=fnv((const uint8_t*)&rules,offsetof(Rules,crc)))rules={};
 }
 for(auto& row:rules.entries)if(row.id==id)return &row;
 return nullptr;
}
bool active(const Rule& row){return row.until&&time(nullptr)<row.until;}
Alert mode(uint64_t id){
 auto* row=find(id);
 return !row?Default:active(*row)?Silent:row->mode;
}
bool save(uint64_t id,int choice){
 static const int hours[]={2,6,8,24};
 time_t now=time(nullptr);
 if(choice>=4&&now<1700000000){notice(t("Clock not set","Время не установлено"),warn);return false;}
 Rule* row=find(id);
 if(!row)for(auto& r:rules.entries)if(!r.id||(r.mode==Default&&!active(r))){row=&r;break;}
 if(!row){notice(t("Save failed","Ошибка сохранения"),bad);return false;}
 Rule before=*row;
 if(choice<4)*row={choice?id:0,0,Alert(choice)};
 else *row={id,uint32_t(now+hours[choice-4]*3600),before.id==id?before.mode:Default};
 rules.crc=fnv((const uint8_t*)&rules,offsetof(Rules,crc));
 if(writeStored("/meshmesh/alerts.bin","/meshmesh/alerts.tmp",&rules,sizeof rules))return true;
 *row=before;notice(t("Save failed","Ошибка сохранения"),bad);return false;
}
String option(int i){
 switch(i){
 case Default:return t("Settings","Настройки");
 case Every:return t("All","Все");
 case Tagged:return t("Mentions","Упоминания");
 case Silent:return t("Mute","Без звука");
 default:return t("Mute","Без звука")+" · "+String(i==4?2:i==5?6:i==6?8:24)+t(" h"," ч");
 }
}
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


// Results reference the live history for one draw only. Resolve the match again
// before opening it, since arrivals can rotate the history between two keys.
bool searching=false;
String query;
int hit=0;
bool returnSearch=false;
String savedQuery;
int savedHit=0;
void restoreSearch(){searching=true;query=savedQuery;hit=savedHit;returnSearch=false;}
struct Hit {uint64_t id;int index;};
Hit results[65];
int search(){
 int n=0;
 if(!query.length())return 0;
 for(int i=int(meshRadio.historyCount)-1;i>=0&&n<65;--i){
  auto& m=meshRadio.history[i];
  if(attached(m))continue;
  uint64_t id=channels::isChannel(m.destination)||m.outgoing?m.destination:m.source;
  if(channels::isChannel(id)&&!meshRadio.channel(id))continue;
  if(kbMatch(bubbleText(m),query)||kbMatch(m.name,query))results[n++]={id,i};
 }
 for(unsigned i=0;i<conversationCount&&n<65;i++){
  auto id=conversations[i];
  if(id&&kbMatch(nameOf(id),query))results[n++]={id,-1};
 }
 return n;
}
void drawSearch(){
 int n=search();hit=constrain(hit,0,max(0,n-1));
 panel(8,25,304,29,card,7);
 text(16,44,fit(query.length()?query:t("Search","Искать"),235),query.length()?ink:dim);
 textRight(304,44,String(n),accent,small);
 int first=max(0,hit-2);
 for(int i=first;i<n&&i<first+3;i++){
  int y=59+(i-first)*52;auto r=results[i];listRow(y,49,i==hit);
  text(18,y+18,fit(nameOf(r.id),214,bold),ink,bold);
  if(r.index>=0){
   auto& m=meshRadio.history[r.index];String body=bubbleText(m);body.replace("\n"," ");
   textRight(301,y+18,timeText(m.timestamp),dim,small);
   text(18,y+38,fit(body,283),dim);
  }else text(18,y+38,meshRadio.idText(r.id),dim,small);
 }
 footer({{"OK",t("Open","Открыть")},{"^v",t("Select","Выбор")},{"BACK",t("Back","Назад")}});
}
enum Sheet {Closed,Profile,MessageInfo};
Sheet sheet=Closed;
int choice=0,detailLine=0;
ChatMessage snapshot;
bool browsing=false;
int pending=0,window=0,reaction=0;
// Bytes after the insertion point. Appending and restoring a draft start at the end.
unsigned tail=0;
const char* const picks[]={"👍","❤️","🔥","😂","😮","👎"};
bool counts(uint64_t id,const ChatMessage* m){
 switch(mode(id)){
 case Silent:return false;
 case Tagged:return m&&notifications::mentioned(m->text,config.name,config.notifyWords);
 case Every:return true;
 default:{auto* ch=meshRadio.channel(id);return !ch||!ch->policy.muted;}
 }
}
// MeshCore One reactions (UiM9Reactions.inc). A reaction names its target by the hash of the text and the sender
// timestamp. Room posts use another hash. Legacy outgoing rows lack a wire time.
uint64_t chatOf(const ChatMessage& m){return channels::isChannel(m.destination)||m.outgoing?m.destination:m.source;}
bool reactable(const ChatMessage& m){
 uint64_t chat=chatOf(m);
 return m.protocol==2&&(!m.outgoing||m.sentStamp)&&m.text[0]&&!isRoom(chat)&&(!channels::isChannel(chat)||m.name[0]);
}
bool reactionOf(const ChatMessage& m,reactions::Parsed& p){
 uint64_t chat=chatOf(m);
 return m.protocol==2&&strchr(m.text,'\n')&&!isRoom(chat)&&reactions::parse(m.text,channels::isChannel(chat),p);
}
bool isReaction(const ChatMessage& m){reactions::Parsed p;return reactionOf(m,p);}
bool hits(const ChatMessage& target,const char* hash,const reactions::Parsed& p){
 if(!reactable(target)||strcmp(p.hash,hash))return false;
 return !channels::isChannel(chatOf(target))||!strcmp(p.sender,target.name);
}
// Resolve at most once per history change, never SHA per animation frame.
// Indexes only live until the next insert, trim or erase. Preserve orphan
// reactions as a readable line when their target has fallen out of history.
struct Link {int8_t target=-1;uint8_t count=0;};
Link links[64];
uint32_t reactionRevision=0;
void resolve(){
 static uint32_t revision=~0u,window=~0u;
 static unsigned size=0;
 if(revision==meshRadio.historyRevision()&&window==archive::view.revision()&&size==chatRows())return;
 static bool hadLinks=false;
 if(hadLinks)++reactionRevision;
 hadLinks=false;
 revision=meshRadio.historyRevision();window=archive::view.revision();size=chatRows();
 static char hashes[64][reactions::HashLen+1];
 for(unsigned i=0;i<size;i++){links[i]={};hashes[i][0]=0;}
 for(unsigned i=0;i<size;i++){
  const auto& reaction=chatRow(i);reactions::Parsed p;
  if(!reactionOf(reaction,p))continue;
  for(int j=int(size)-1;j>=0;j--){
   const auto& m=chatRow(j);
   if(chatOf(m)!=chatOf(reaction)||!reactable(m)||isReaction(m))continue;
   if(!hashes[j][0])reactions::hash(m.text,m.senderTime(),hashes[j]);
   if(!hits(m,hashes[j],p))continue;
   if(!hadLinks){hadLinks=true;++reactionRevision;}
   links[i].target=j;links[i].count=1;
   for(unsigned k=0;k<i;k++)if(links[k].target==j&&links[k].count){
    const auto& other=chatRow(k);reactions::Parsed q;
    if(!reactionOf(other,q)||strcmp(p.emoji,q.emoji))continue;
    links[i].count=0;
    bool duplicate=false;
    for(unsigned r=k;r<i;r++)if(links[r].target==j&&chatRow(r).source==reaction.source){
     reactions::Parsed prev;
     if(reactionOf(chatRow(r),prev)&&!strcmp(prev.emoji,p.emoji)){duplicate=true;break;}
    }
    if(!duplicate)links[k].count++;
    break;
   }
   break;
  }
 }
}
bool attached(const ChatMessage& m){
 if(!isReaction(m))return false;
 // Notifications and read marks use the live log even when an older SD window is visible.
 if(archive::view.active()&&archive::view.size()){
  bool archived=false;
  for(unsigned i=0;i<archive::view.size();i++)if(&archive::view.at(i)==&m){archived=true;break;}
  if(!archived){
   reactions::Parsed p;if(!reactionOf(m,p))return false;
   for(unsigned i=0;i<meshRadio.historyCount;i++){
    const auto& original=meshRadio.history[i];
    if(chatOf(original)!=chatOf(m)||!reactable(original)||isReaction(original))continue;
    char hash[reactions::HashLen+1];reactions::hash(original.text,original.senderTime(),hash);
    if(hits(original,hash,p))return true;
   }
   return false;
  }
 }
 resolve();
 for(unsigned i=0;i<chatRows();i++){
  const auto& row=chatRow(i);
  if(links[i].target>=0&&row.source==m.source&&row.destination==m.destination&&row.session==m.session&&row.id==m.id)return true;
 }
 return false;
}
String reactionSummary(const ChatMessage& target){
 resolve();String out;int drawn=0;
 for(unsigned i=0;i<chatRows();i++){
  auto link=links[i];if(link.target<0||!link.count)continue;
  const auto& row=chatRow(link.target);
  if(row.source!=target.source||row.destination!=target.destination||row.session!=target.session||row.id!=target.id)continue;
  reactions::Parsed p;if(!reactionOf(chatRow(i),p))continue;
  if(drawn++==6){out+=" …";break;}
  if(out.length())out+="  ";
  out+=p.emoji;if(link.count>1)out+=" "+String(link.count);
 }
 return out;
}
String reactionText(const ChatMessage& m){
 reactions::Parsed p;if(!reactionOf(m,p))return "";
 return String(p.emoji)+" · "+t("reaction to an unknown message","реакция на неизвестное сообщение");
}
bool react(){
 if(!reactable(snapshot)||isReaction(snapshot)||snapshot.outgoing){
  notice(t("Reaction unavailable","Реакция недоступна"),warn);return false;
 }
 char h[reactions::HashLen+1],wire[96];reactions::hash(snapshot.text,snapshot.senderTime(),h);
 bool channel=channels::isChannel(recipient);
 if(!reactions::build(picks[reaction],channel?snapshot.name:nullptr,h,wire,sizeof wire)||strlen(wire)>meshRadio.messageLimit(recipient)){
  notice(t("UTF-8 byte limit: ","Лимит байт UTF-8: ")+String(meshRadio.messageLimit(recipient)),warn);
  return false;
 }
 if(!meshRadio.sendMessage(wire,recipient)){notice(t("Not sent","Не отправлено"),warn);return false;}
 sheet=Closed;notice(t("Queued","В очереди"));
 return true;
}
void quote(){
 String excerpt=bubbleText(snapshot);excerpt.replace("\n"," ");
 unsigned end=0;
 for(int n=0;n<24&&end<excerpt.length();n++)nextCp(excerpt,end);
 String reply=String(picks[reaction])+" «"+excerpt.substring(0,end)+(end<excerpt.length()?"…»":"»");
 if(composer.length())reply+=" "+composer;
 if(reply.length()>meshRadio.messageLimit(recipient)){
  notice(t("UTF-8 byte limit: ","Лимит байт UTF-8: ")+String(meshRadio.messageLimit(recipient)),warn);
  return;
 }
 composer=reply;sheet=Closed;browsing=false;tail=0;chatOffset=0;
}
bool searchKey(int k){
 if(!searching){
  if(k!='/')return false;
  searching=true;hit=0;query="";return true;
 }
 if(k==KeyBack){searching=false;return true;}
 if(k==KeyHome||k==KeyMap||k==KeyMsg||k==KeySet)return false;
 if(k==KeyUp||k==KeyDown)hit=max(0,hit+(k==KeyDown?1:-1));
 else if(k==Enter){
  int n=search();if(hit>=n)return true;
  Hit r=results[hit];savedQuery=query;savedHit=hit;
  recipient=r.id;chatReturn=Threads;change(Chat);returnSearch=true;
  if(r.index>=0){
   for(int i=int(meshRadio.historyCount)-1;i>r.index;--i)if(belongs(meshRadio.history[i],recipient))++chatOffset;
   browsing=true;window=chatOffset;
  }
 }else{
  if(k==Erase&&query.length())query.remove(meshmesh::previousCharacter(query.c_str(),query.length()));
  if(k>=32&&k<127&&query.length()<32)query+=char(k);
  hit=0;
 }
 return true;
}
bool completeMention(){
 int at=-1;
 for(unsigned i=0;i<composer.length();i++)if(composer[i]=='@')at=i;
 if(at<0||tail)return false;
 String q=composer.substring(at+1);
 if(q.startsWith("["))return false;
 String name;int best=0;
 for(unsigned i=0;i<meshRadio.peerCount;i++){
  auto& peer=meshRadio.peers[i];if(!peer.name[0]||peer.type!=1)continue;
  int score=kbMatch(peer.name,q);
  if(score>best){name=peer.name;best=score;}
 }
 if(best){
  String next=composer.substring(0,at)+"@["+name+"] ";
  if(next.length()<=meshRadio.messageLimit(recipient))composer=next;
  else notice(t("UTF-8 byte limit: ","Лимит байт UTF-8: ")+String(meshRadio.messageLimit(recipient)),warn);
 }
 return true;
}
void shortcode(){
 int at=-1;
 for(unsigned i=0;i<composer.length();i++)if(composer[i]==':')at=i;
 if(at>=0)if(auto emoji=kbEmojiFor(composer.substring(at+1))){
  String next=composer.substring(0,at)+emoji;
  if(next.length()<=meshRadio.messageLimit(recipient)){composer=next;return;}
 }
 if(composer.length()<meshRadio.messageLimit(recipient))composer+=':';
}
void reset(){searching=false;query="";sheet=Closed;browsing=false;window=pending=0;tail=0;mo::chatStep=0;}
void profile(){
 sheet=Profile;choice=mode(recipient);
 toast="";
}
void details(){
 int offset=chatOffset;
 for(int i=int(chatRows())-1;i>=0;--i){
  const auto& m=chatRow(i);
  if(belongs(m,recipient)&&!offset--){snapshot=m;sheet=MessageInfo;detailLine=reaction=0;toast="";return;}
 }
}
bool handle(int key){
 if(sheet==Closed)return false;
 if(key==KeyBack||key==Erase){sheet=Closed;return true;}
 if(key==KeyHome||key==KeyMsg||key==KeyMap||key==KeySet){sheet=Closed;return false;}
 if(sheet==MessageInfo){
  if(key==KeyUp||key==KeyDown)detailLine=max(0,detailLine+(key==KeyUp?-1:1));
  if(key==KeyLeft||key==KeyRight)reaction=(reaction+(key==KeyRight?1:5))%6;
  if(key==Enter)react();
  if(key=='r'||key=='R')quote();
  if(key==KeyAdv&&channels::isChannel(recipient)){sheet=Closed;return false;}
  return true;
 }
 if(key==KeyRight||key==KeyLeft)choice^=4;
 if(key==KeyDown)choice=(choice+1)%8;
 if(key==KeyUp)choice=(choice+7)%8;
 if(key==Enter&&save(recipient,choice))sheet=Closed;
 return true;
}
void draw(){
 if(sheet==Closed)return;
 auto& d=g();
 uint16_t* pixels=d.getBuffer();
 for(int i=21*320;i<220*320;i++)pixels[i]=(pixels[i]>>1)&0x7bef;
 mo::dialogAt(10,25,300,190,12);
 panel(10,25,300,190,card,12);
 if(sheet==Profile){
  const auto* channel=meshRadio.channel(recipient);
  auto* peer=peerOf(recipient);
  avatar(41,54,19,recipient,nameOf(recipient),peer?peer->type:-1);
  text(70,50,fit(nameOf(recipient),224,bold),ink,bold);
  String sub=channel?t("Channel","Канал"):peer?pathText(*peer):meshRadio.idText(recipient);
  auto* rule=find(recipient);
  if(rule&&active(*rule))sub+=" · "+t("Mute","Без звука")+" → "+timeText(rule->until);
  else if(mode(recipient)==Default&&channel&&channel->policy.muted)sub+=" · "+t("Mute","Без звука");
  text(70,67,fit(sub,224,small),dim,small);
  text(24,92,t("Notifications","Уведомления"),accent,bold);
  for(int i=0;i<8;i++){
   int x=20+(i/4)*141,y=100+(i%4)*27;
   if(choice==i){panel(x,y,139,25,cardHi,7);d.drawRoundRect(x,y,139,25,7,accent);}
   if(i==mode(recipient))d.fillCircle(x+9,y+12,3,accent);
   text(x+17,y+17,fit(option(i),118),choice==i?ink:dim);
  }
  footer({{"OK",t("Save","Сохранить")},{"^v",t("Select","Выбор")},{"BACK",t("Back","Назад")}});
  return;
 }
 for(unsigned i=0;i<meshRadio.historyCount;i++){
  const auto& item=meshRadio.history[i];
  if(item.id==snapshot.id&&item.session==snapshot.session&&item.source==snapshot.source&&
     item.destination==snapshot.destination&&item.timestamp==snapshot.timestamp){snapshot=item;break;}
 }
 const auto& m=snapshot;
 avatar(38,51,16,m.source,m.name);
 text(62,48,fit(m.name,161,bold),ink,bold);
 textRight(296,48,timeText(m.timestamp),dim,small);
 String state=m.status==ChatMessage::Delivered?"ACK":m.status==ChatMessage::Failed?t("not confirmed","не подтверждено"):
              m.status==ChatMessage::Queued?t("Queued","В очереди"):m.outgoing?"TX":"RX";
 text(62,65,fit(state+"  ·  "+meshRadio.routeText(m),233,small),accent,small);
 String lines[24];int n=wrap(bubbleText(m),lines,24,266);
 detailLine=min(detailLine,max(0,n-5));
 for(int i=detailLine;i<min(n,detailLine+5);i++)text(24,86+14*(i-detailLine),lines[i]);
 d.drawFastHLine(24,151,272,line);
 String signal=m.signal?"RSSI "+String(m.rssi)+" dBm   SNR "+String(m.snr*.25f,1)+" dB":
                       "TX ×"+String(m.tries)+"   RX ×"+String(m.heard);
 text(24,170,signal,dim,small);
 String path;
 unsigned size=1+(m.pathLen>>6),count=m.pathLen&63;
 if(m.pathLen!=255&&size<=3&&size*count<=sizeof m.path){
  for(unsigned j=0;j<size*count;j++){
   if(j&&j%size==0)path+=" › ";
   char hex[3];snprintf(hex,sizeof hex,"%02X",m.path[j]);path+=hex;
  }
 }
 text(24,188,fit(t("Route","Маршрут")+"  "+(m.hops==255?String("—"):String(m.hops))+"  "+path,271,small),ink,small);
 for(int i=0;i<6;i++){
  int x=28+45*i;
  if(reaction==i){panel(x,191,36,21,cardHi,7);d.drawRoundRect(x,191,36,21,7,accent);}
  textCenter(x+18,207,picks[i],ink);
 }
 footer({{"<>",t("Select","Выбор")},{"OK",t("React","Реакция")},{"MAP",t("Route","Маршрут")},{"R",t("Quote","Цитата")}});
}
}
