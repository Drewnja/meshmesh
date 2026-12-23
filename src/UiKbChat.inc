// Included by UiCardKb.inc (Heltec V4 with the plug-in keyboard, MM_CARDKB): what a chat keeps besides its messages.
// Adapted from the M9 messenger (src/UiM9Chat.inc of the m9-messenger branch): reactions of MeshCore One, read marks
// and notification rules of single chats.
uint32_t kbFnv(const void* data,size_t n){auto* p=(const uint8_t*)data;uint32_t h=2166136261u;while(n--)h=(h^*p++)*16777619u;return h;}

// Reactions (UiM9Reactions.inc) are messages that name another one by its hash. Matched once per change of the history:
// a matched one leaves the chat, the list and the unread counts and is drawn under its target; one whose target is gone
// stays as a line. target: the history row, -1: not a matched reaction. count: how many people sent this emoji, kept
// on its first message.
const char* const kbPicks[]={"\U0001F44D","❤️","\U0001F525","\U0001F602","\U0001F62E","\U0001F44E"};
constexpr int KbPicks=6;
struct KbLink {int8_t target;uint8_t count;};
KbLink kbLinks[64];
bool kbIsRoom(uint64_t id){for(unsigned i=0;i<meshRadio.peerCount;i++)if(meshRadio.peers[i].id==id)return meshRadio.peers[i].type==3;return false;}
bool kbReaction(const ChatMessage& m,reactions::Parsed& p){
 if(m.protocol!=2||m.game||!strchr(m.text,'\n'))return false;
 uint64_t chat=kbThreadId(m);return !kbIsRoom(chat)&&reactions::parse(m.text,channels::isChannel(chat),p);
}
// A reaction to a message this board does not have.
String kbReactionText(const reactions::Parsed& p){return String(p.emoji)+" "+t("reaction","реакция");}
// Room posts use another hash; outgoing messages of earlier firmware have no time on air.
bool kbReactable(const ChatMessage& m){
 uint64_t chat=kbThreadId(m);reactions::Parsed p;
 return m.protocol==2&&!m.game&&m.senderTime()&&m.text[0]&&!kbIsRoom(chat)&&(!channels::isChannel(chat)||m.name[0])&&!kbReaction(m,p);
}
void kbResolve(){
 static uint32_t revision=~0u;static unsigned size=~0u;
 if(revision==meshRadio.historyRevision()&&size==meshRadio.historyCount)return;
 revision=meshRadio.historyRevision();size=meshRadio.historyCount;
 static char hashes[64][reactions::HashLen+1];
 for(unsigned i=0;i<size;i++){kbLinks[i]={-1,0};hashes[i][0]=0;}
 for(unsigned i=0;i<size;i++){
  const auto& r=meshRadio.history[i];reactions::Parsed p;if(!kbReaction(r,p))continue;
  uint64_t chat=kbThreadId(r);bool channel=channels::isChannel(chat);
  for(int j=int(size)-1;j>=0;j--){
   const auto& m=meshRadio.history[j];
   if(kbThreadId(m)!=chat||(channel&&strcmp(p.sender,m.name))||!kbReactable(m))continue;
   if(!hashes[j][0])reactions::hash(m.text,m.senderTime(),hashes[j]);
   if(strcmp(p.hash,hashes[j]))continue;
   kbLinks[i]={int8_t(j),1};
   // The same emoji again: added to its first message, once for each sender.
   int first=-1;bool again=false;
   for(unsigned k=0;k<i;k++){
    reactions::Parsed q;if(kbLinks[k].target!=j||!kbReaction(meshRadio.history[k],q)||strcmp(q.emoji,p.emoji))continue;
    if(first<0)first=k;
    const auto& o=meshRadio.history[k];
    if(o.outgoing==r.outgoing&&o.source==r.source&&(!channel||!strcmp(o.name,r.name)))again=true;
   }
   if(first>=0){kbLinks[i].count=0;if(!again)kbLinks[first].count++;}
   break;
  }
 }
}
bool kbAttached(unsigned index){kbResolve();return kbLinks[index].target>=0;}
bool kbHasReactions(unsigned index){kbResolve();for(unsigned i=0;i<meshRadio.historyCount;i++)if(kbLinks[i].target==int(index))return true;return false;}
String kbReactions(unsigned index){
 kbResolve();String out;
 for(unsigned i=0;i<meshRadio.historyCount;i++){
  reactions::Parsed p;if(kbLinks[i].target!=int(index)||!kbLinks[i].count||!kbReaction(meshRadio.history[i],p))continue;
  if(out.length())out+=" ";
  out+=p.emoji;if(kbLinks[i].count>1)out+=String(kbLinks[i].count);
 }
 return out;
}
int kbHistoryIndex(const ChatMessage& m){
 for(int i=int(meshRadio.historyCount)-1;i>=0;i--){const auto& h=meshRadio.history[i];
  if(h.source==m.source&&h.destination==m.destination&&h.id==m.id&&h.session==m.session&&h.outgoing==m.outgoing)return i;}
 return -1;
}

// Read marks: the time of the last message read in each chat, in the storage (ChatMessage::seen lasts until a restart).
// Loaded as the interface starts, before anything is received: the restored history up to the marks becomes seen, and
// all of it without the file (the first start with this firmware). From then on only "seen" counts: a message of the
// same second as the mark is a new one.
struct KbMark {uint64_t id=0;uint32_t at=0;};
struct KbMarks {uint32_t version=1,count=0;KbMark rows[64];uint32_t check=0;};
KbMarks* kbMarks=nullptr;
KbMark& kbMark(uint64_t id){
 auto& f=*kbMarks;for(unsigned i=0;i<f.count;i++)if(f.rows[i].id==id)return f.rows[i];
 unsigned at=f.count;if(at<64)f.count++;else{at=0;for(unsigned i=1;i<64;i++)if(f.rows[i].at<f.rows[at].at)at=i;} // the oldest goes
 f.rows[at].id=id;f.rows[at].at=0;return f.rows[at];
}
// Everything in the chat is read; true: its mark moved.
bool kbMarkRead(uint64_t id){
 uint32_t at=0;for(unsigned i=0;i<meshRadio.historyCount;i++){auto& m=meshRadio.history[i];
  if(!m.game&&!m.outgoing&&kbThreadId(m)==id){m.seen=true;at=max(at,m.timestamp);}}
 if(!kbMarks||!at)return false;
 KbMark& mark=kbMark(id);if(at<=mark.at)return false;
 mark.at=at;return true;
}
void kbSaveMarks(){kbMarks->check=kbFnv(kbMarks,offsetof(KbMarks,check));writeStored("/meshmesh/read.bin","/meshmesh/read.tmp",kbMarks,sizeof *kbMarks);}
void kbLoadMarks(){
 kbMarks=new KbMarks;
 if(readStored("/meshmesh/read.bin","/meshmesh/read.tmp",kbMarks,sizeof *kbMarks)&&kbMarks->version==1&&kbMarks->count<=64&&
    kbMarks->check==kbFnv(kbMarks,offsetof(KbMarks,check))){
  for(unsigned i=0;i<meshRadio.historyCount;i++){auto& m=meshRadio.history[i];uint64_t id=kbThreadId(m);
   if(!m.timestamp)m.seen=true;
   for(unsigned k=0;k<kbMarks->count;k++)if(kbMarks->rows[k].id==id&&m.timestamp<=kbMarks->rows[k].at)m.seen=true;}
  return;}
 *kbMarks=KbMarks();
 for(unsigned i=0;i<meshRadio.historyCount;i++)if(!meshRadio.history[i].outgoing)kbMarkRead(kbThreadId(meshRadio.history[i]));
 kbSaveMarks();
}
bool kbUnreadMessage(const ChatMessage& m){
 return !m.outgoing&&!m.game&&!m.seen;
}

// Notification rules of a chat, over those of the channel and the device (Enter in a chat with nothing typed). A pause
// keeps the rule and ends by the clock. Kept on the device: the phone app has its own.
enum KbAlert:uint8_t {AlertDefault,AlertAll,AlertMentions,AlertMute,AlertChoices=8};
struct KbRule {uint64_t id=0;uint32_t until=0;uint8_t mode=AlertDefault,spare[3]={};};
struct KbRules {uint32_t version=1,spare=0;KbRule rows[64];uint32_t check=0;};
KbRules* kbRules=nullptr;
KbRule* kbRule(uint64_t id){
 if(!kbRules){kbRules=new KbRules;
  if(!readStored("/meshmesh/alerts.bin","/meshmesh/alerts.tmp",kbRules,sizeof *kbRules)||kbRules->version!=1||
     kbRules->check!=kbFnv(kbRules,offsetof(KbRules,check)))*kbRules=KbRules();}
 for(auto& r:kbRules->rows)if(r.id==id)return &r;
 return nullptr;
}
bool kbPaused(const KbRule& r){return r.until&&uint32_t(time(nullptr))<r.until;}
uint8_t kbAlert(uint64_t id){KbRule* r=id?kbRule(id):nullptr;return !r?uint8_t(AlertDefault):kbPaused(*r)?uint8_t(AlertMute):r->mode;}
bool kbQuiet(uint64_t id){uint8_t a=kbAlert(id);if(a!=AlertDefault)return a!=AlertAll;const channels::Channel* c=meshRadio.channel(id);return c&&c->policy.muted;}
const uint8_t kbPauseHours[]={2,6,8,24}; // choices 4..7
bool kbSaveAlert(uint64_t id,unsigned choice){
 uint32_t now=time(nullptr);
 if(choice>AlertMute&&!MeshRadio::clockSet()){notice(t("Clock not set","Время не установлено"));return false;}
 KbRule* r=id?kbRule(id):nullptr;
 if(!r&&id)for(auto& x:kbRules->rows)if(!x.id||(x.mode==AlertDefault&&!kbPaused(x))){r=&x;*r=KbRule();break;}
 if(!r){notice(t("Not saved","Не сохранено"));return false;}
 KbRule before=*r;
 r->id=id;
 if(choice<=AlertMute){r->mode=choice;r->until=0;if(!choice)*r=KbRule();}
 else r->until=now+kbPauseHours[choice-4]*3600;
 kbRules->check=kbFnv(kbRules,offsetof(KbRules,check));
 if(writeStored("/meshmesh/alerts.bin","/meshmesh/alerts.tmp",kbRules,sizeof *kbRules))return true;
 *r=before;notice(t("Not saved","Не сохранено"));return false;
}
String kbAlertName(unsigned i){
 switch(i){
  case AlertDefault:return t("As in settings","Как в настройках");
  case AlertAll:return t("All messages","Все сообщения");
  case AlertMentions:return t("Mentions only","Только упоминания");
  case AlertMute:return t("Mute","Без звука");
 }
 return t("Mute","Без звука")+", "+String(kbPauseHours[i-4])+t(" h"," ч");
}
