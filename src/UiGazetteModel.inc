// One local calendar day per slot. Never copy a key, a path or a DM.
namespace gazette {
struct Story {
 uint64_t channel;
 uint32_t stamp,id;
 char author[25],text[161];
};
struct Issue {
 uint32_t version,day;
 Story stories[3]; // two leads and a dated announcement
 uint16_t hours[24],repeaters,fresh;
 uint32_t heard[MAX_CONTACTS]; // deduplicate repeater adverts across restarts
 char champion[25],cup[33],petName[16];
 uint8_t half,health;
 uint32_t crc;
};
static_assert(sizeof(Issue)<2048,"bounded daily edition");
#if MM_M9_EXTERNAL_OBJECTS
struct Issues {Issue today,archive;Story shown[3];uint64_t known[MAX_CONTACTS];uint32_t noted[MAX_CONTACTS];};
Issues& issues=m9Storage<Issues>();
Issue &today=issues.today,&archive=issues.archive;
#else
Issue today{},archive{};
#endif
uint64_t feeds[channels::Max]={meshmesh::Broadcast};
int age=0;
bool choosing=false,failed=false;
uint32_t lastPacket=0,lastSave=0;
#if defined(MM_UI_PREVIEW)
Issue disk[7]{};
time_t demoClock=0;
#endif
time_t clockNow(){
#if defined(MM_UI_PREVIEW)
 if(demoClock)return demoClock;
#endif
 return time(nullptr);
}
uint32_t dayOf(time_t stamp){return stamp<1700000000?0:(int64_t(stamp)+config.utcOffset*60)/86400;}
uint32_t checksum(const Issue& a){
 auto p=reinterpret_cast<const uint8_t*>(&a);
 uint32_t hash=2166136261u;
 for(size_t i=0;i<offsetof(Issue,crc);i++)hash=(hash^p[i])*16777619u;
 return hash;
}
String path(uint32_t day){return String("/meshmesh/paper.")+String(day%7);}
bool load(uint32_t day,Issue& a){
#if defined(MM_UI_PREVIEW)
 a=disk[day%7];
#else
 if(!hardware.fsOk||!LittleFS.exists(path(day)))return false;
 File f=LittleFS.open(path(day),"r");
 if(!f||f.size()!=sizeof a||f.read((uint8_t*)&a,sizeof a)!=sizeof a)return false;
#endif
 return a.version==1&&a.day==day&&a.repeaters<=MAX_CONTACTS&&checksum(a)==a.crc;
}
bool save(){
 lastSave=millis();
 uint32_t hash=checksum(today);
 if(!today.day||today.crc==hash)return true;
#if !defined(MM_UI_PREVIEW)
 auto old=today.crc;
#endif
 today.crc=hash;
#if defined(MM_UI_PREVIEW)
 disk[today.day%7]=today;
#else
 const char* temp="/meshmesh/paper.tmp";
 if(hardware.fsOk){
  if(!LittleFS.exists("/meshmesh"))LittleFS.mkdir("/meshmesh");
  File f=LittleFS.open(temp,"w");
  bool ok=f&&f.write((uint8_t*)&today,sizeof today)==sizeof today;
  if(f)f.close();
  if(ok&&LittleFS.rename(temp,path(today.day)))return true;
  if(!ok)LittleFS.remove(temp);
 }
 today.crc=old;
 return false;
#endif
 return true;
}
bool enabled(uint64_t id){
 if(!channels::isChannel(id)||!meshRadio.channel(id))return false;
 for(auto f:feeds)if(f==id)return true;
 return false;
}
bool dated(const char* s){
 bool tagged=false;
 for(const char* p=s;*p&&!tagged;p++){
  if(*p!='#'||(p>s&&!isspace((unsigned char)p[-1])))continue;
  size_t len=0;
  if(!strncasecmp(p,"#event",6))len=6;
  else for(const char* tag:{"#встреча","#Встреча","#ВСТРЕЧА"})if(!strncmp(p,tag,strlen(tag))){len=strlen(tag);break;}
  if(len){
   char c=p[len];
   if(!c||isspace((unsigned char)c)||c==':'||c==','||c=='!')tagged=true;
  }
 }
 if(!tagged)return false;
 for(const char* p=s;*p;p++){
  if(!isdigit((unsigned char)*p)||(p>s&&isdigit((unsigned char)p[-1])))continue;
  char* end;
  long d=strtol(p,&end,10);
  if(end-p<=2&&(*end=='.'||*end=='/')&&isdigit((unsigned char)end[1])){
   char* stop;
   long m=strtol(end+1,&stop,10);
   static const int days[]={0,31,29,31,30,31,30,31,31,30,31,30,31};
   if(m>0&&m<=12&&stop-end<=3&&d>0&&d<=days[m])return true;
  }
  p=end-1;
 }
 return false;
}
void collect(){
 // Keep the morning event even after it rolls out of the 64-message chat buffer.
 auto& s=today.stories;
 for(auto& a:s)if(a.channel&&!enabled(a.channel))a={};
 if(!s[0].channel){s[0]=s[1];s[1]={};}
 auto newer=[](uint32_t ts,uint32_t id,const Story& b){return ts>b.stamp||(ts==b.stamp&&id>b.id);};
 for(unsigned i=0;i<meshRadio.historyCount;i++){
  const auto& m=meshRadio.history[i];
  if(m.game||!today.day||dayOf(m.timestamp)!=today.day||!enabled(m.destination)||!m.text[0]||
     m.status==ChatMessage::Failed||m.status==ChatMessage::Queued)continue;
#if defined(MM_BOARD_M9)
  if(inbox::isReaction(m))continue; // reads the text: only for today's messages of the chosen channels
#endif
  bool seen=false;
  for(auto& a:s)if(a.channel==m.destination&&a.stamp==m.timestamp&&a.id==m.id&&!strcmp(a.text,m.text))seen=true;
  if(seen)continue;
  int k=dated(m.text)?2:newer(m.timestamp,m.id,s[0])?0:1;
  if(!newer(m.timestamp,m.id,s[k]))continue;
  if(!k)s[1]=s[0];
  auto& a=s[k];a={};a.channel=m.destination;a.stamp=m.timestamp;a.id=m.id;
  strlcpy(a.author,m.name,sizeof a.author);strlcpy(a.text,m.text,sizeof a.text);
 }
 today.petName[0]=0;
 if(creature.has()){
  strlcpy(today.petName,creature.s.name,sizeof today.petName);
  today.health=creature.s.health/10;
 }
 uint32_t latest=0;
 for(auto& cup:tour::net.tours)if(cup.state==tour::Over&&cup.changedAt>=latest){
  tour::Row rows[tour::MaxPlayers];
  if((!cup.organising()&&!cup.standCount)||!tour::net.standings(cup,rows))continue;
  latest=cup.changedAt;
  strlcpy(today.cup,cup.name,sizeof today.cup);
  strlcpy(today.champion,rows[0].name,sizeof today.champion);
  today.half=rows[0].half;
 }
}
void repeater(uint32_t key){
 for(unsigned i=0;i<today.repeaters;i++)if(today.heard[i]==key)return;
 if(today.repeaters<MAX_CONTACTS)today.heard[today.repeaters++]=key;
}
void tick(uint32_t now){
 static uint32_t last=0;
 static bool started=false;
#if MM_M9_EXTERNAL_OBJECTS
 auto& known=issues.known;auto& noted=issues.noted;
#else
 static uint64_t known[MAX_CONTACTS];
 static uint32_t noted[MAX_CONTACTS]={}; // the day a repeater at this place was added to the issue
#endif
 static unsigned n=0;
 if(started&&now-last<1000)return;
 last=now;
 if(!started){
  Preferences prefs;
  if(prefs.begin("meshmesh-ui",true)){
   if(prefs.getBytesLength("paper")==sizeof feeds)prefs.getBytes("paper",feeds,sizeof feeds);
   prefs.end();
  }
  started=true;
  for(unsigned i=0;i<meshRadio.peerCount;i++)known[n++]=meshRadio.peers[i].id;
 }
 time_t stamp=clockNow();
 uint32_t day=dayOf(stamp);
 if(!day||config.role!=RoleNormal)return;
 bool rollover=day!=today.day;
 if(rollover){
  if(today.day)failed=!save();
  if(!load(day,today)){new(&today) Issue{};today.version=1;today.day=day;} // in place: the issue does not fit the stack twice
  memset(noted,0,sizeof noted);
  age=0;
  if(page==Gazette)dirty=true;
 }
 uint32_t total=packetlog::total();
 for(unsigned i=0;i<min(total-lastPacket,packetlog::count());i++){
  const auto& e=packetlog::at(i);
  if(e.tx||dayOf(e.epoch)!=day)continue;
  tm tm;
  if(localTime(e.epoch,tm)&&today.hours[tm.tm_hour]<65535)today.hours[tm.tm_hour]++;
  if(e.type==packetlog::Advert&&e.d.advert.kind==2){
   uint32_t key;memcpy(&key,e.d.advert.key,4);repeater(key);
  }
 }
 lastPacket=total;
 for(unsigned i=0;i<meshRadio.peerCount;i++){
  auto& p=meshRadio.peers[i];
  if(!p.heard||dayOf(stamp-(now-p.seen)/1000)!=day)continue;
  bool same=i<n&&known[i]==p.id; // contacts keep their places, so the lists are searched only after a change
  if(p.type==2&&!(same&&noted[i]==day)){uint32_t key;memcpy(&key,p.publicKey,4);repeater(key);if(same)noted[i]=day;}
  if(!same&&std::find(known,known+n,p.id)==known+n&&today.fresh<65535)today.fresh++;
 }
 for(unsigned i=0;i<meshRadio.peerCount;i++)if(i>=n||known[i]!=meshRadio.peers[i].id){known[i]=meshRadio.peers[i].id;noted[i]=0;}
 n=meshRadio.peerCount;
 collect();
 if(rollover||now-lastSave>=900000)failed=!save();
}
void resetView(){age=0;choosing=false;collect();failed=!save();}
int adjacent(int dir,Issue& candidate){
 if(!today.day)return -1;
 for(int i=age+dir;i>=0&&i<7;i+=dir){
  if(!i||load(today.day-i,candidate))return i;
 }
 return -1;
}
bool move(int dir){
 Issue candidate;
 int index=adjacent(dir,candidate);
 if(index<0)return false;
 age=index;if(age)archive=candidate;
 return true;
}
bool key(int code){
 if(code==KeyBack&&choosing){choosing=false;return true;}
 if(code!=KeyLeft&&code!=KeyRight)return false;
 if(!choosing&&!move(code==KeyLeft?1:-1))notice(t("No more issues","Больше выпусков нет"));
 return true;
}
#if MM_M9_EXTERNAL_OBJECTS
auto& shown=issues.shown;
#else
Story shown[3];
#endif
void tap(int cmd,int i){
 if(cmd==PaperFeeds){choosing=true;return;}
 if(cmd==PaperToggle){
  if(i>=int(meshRadio.channelCount))return;
  auto id=meshRadio.channelList[i].id;
  uint64_t next[channels::Max]={};unsigned n=0;
  for(auto f:feeds)if(enabled(f)&&f!=id)next[n++]=f;
  if(!enabled(id)&&n<channels::Max)next[n]=id;
  Preferences p;
  bool ok=p.begin("meshmesh-ui",false)&&p.putBytes("paper",next,sizeof next)==sizeof next;
  p.end();
  if(!ok){notice(t("Save failed","Ошибка сохранения"),bad);return;}
  memcpy(feeds,next,sizeof feeds);collect();failed=!save();return;
 }
 auto& a=shown[i];int offset=0;
 if(enabled(a.channel))for(int j=meshRadio.historyCount-1;j>=0;j--){
  auto& m=meshRadio.history[j];
  if(!belongs(m,a.channel))continue;
  if(m.timestamp==a.stamp&&m.id==a.id&&!strcmp(m.text,a.text)){
   recipient=a.channel;chatReturn=Gazette;change(Chat);chatOffset=offset;return;
  }
  offset++;
 }
 notice(t("Message no longer in history","Сообщения уже нет в истории"));
}
} // namespace gazette
