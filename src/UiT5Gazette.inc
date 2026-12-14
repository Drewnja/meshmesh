// T5 only. One local calendar day per slot. Never copy a key, a path or a DM.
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
Issue today{},archive{};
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
 static uint64_t known[MAX_CONTACTS];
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
  if(!load(day,today)){today={};today.version=1;today.day=day;}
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
  if(p.type==2){uint32_t key;memcpy(&key,p.publicKey,4);repeater(key);}
  if(std::find(known,known+n,p.id)==known+n&&today.fresh<65535)today.fresh++;
 }
 n=meshRadio.peerCount;
 for(unsigned i=0;i<n;i++)known[i]=meshRadio.peers[i].id;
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
Story shown[3];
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
void section(int x,int y,int w,const String& name){
 int n=min(w,measure(name,bold)*2+22);
 screen().fillRect(x,y,n,32,0);caption(x+6,y+23,n-12,name,1,true);
 if(n<w-8)screen().fillRect(x+n+8,y+15,w-n-8,2,0);
}
void paragraph(int x,int y,int w,String value,int lines,bool lead=false){
 String rows[9];value.replace("\n"," ");value.trim();
 auto& face=lead?bold:body;
 int zoom=lead?3:2;
 int spacing=lead?35:27;
 if(tall()&&w>400){
  int larger=zoom+1;
  int room=lead?(lines==4?3:5):3;
  if(wrap(value,rows,room+1,w/larger,face)<=unsigned(room)){
   zoom=larger;spacing=lead?46:35;lines=room;y+=lead?16:10;
  }
 }
 int n=wrap(value,rows,lines+1,w/zoom,face);
 for(int j=0;j<min(lines,n);j++){
  if(j==lines-1&&n>lines){rows[j].trim();while(rows[j].endsWith("."))rows[j].remove(rows[j].length()-1);rows[j]+="...";}
  label(x,y+j*spacing,w,rows[j],face,0,false,zoom);
 }
}
void story(int i,int x,int y,int w,int h,int lines,bool lead=false){
 auto& a=shown[i];if(!a.channel)return;
 char buf[12];tm date;
 localTime(a.stamp,date);snprintf(buf,sizeof buf,"%02d:%02d",date.tm_hour,date.tm_min);
 String by=nameOf(a.channel);if(a.author[0])by+=" / "+String(a.author);
 label(x,y+21,w-68,by,bold);
 label(x+w-64,y+21,64,buf,body,2);
 paragraph(x,y+(lead?63:53),w,a.text,lines,lead);
 spot(x,y,w,h,PaperStory,i);
}
void network(const Issue& a,int x,int y,int w){
 section(x,y,w,t("Network","Сеть"));
 auto stat=[&](int dy,const String& name,int n){
  caption(x,y+dy,w-60,name);
  caption(x+w-58,y+dy,58,String(n),2);
 };
 unsigned peak=1,total=0;
 for(unsigned n:a.hours){peak=max(peak,n);total+=n;}
 stat(65,t("Repeaters","Репитеры"),a.repeaters);
 stat(96,t("New nodes","Новые узлы"),a.fresh);
 stat(127,t("Packets","Пакеты"),total);
 for(int j=0;j<24;j++){
  int bar=max(2,int(57u*a.hours[j]/peak));
  screen().fillRect(x+j*w/24,y+198-bar,w/24-2,bar,0);
 }
 for(int j=0;j<4;j++)label(x+j*w/4,y+221,w/4,j<2?(j?"06":"00"):(j==2?"12":"18"),small);
 screen().drawFastHLine(x,y+237,w,0);
 symbol(IcPaw,x+16,y+267,14);
 if(a.petName[0]){
  label(x+44,y+275,w-98,a.petName,bold);
  label(x+w-52,y+275,52,String(a.health)+"%",body,2);
 }else caption(x+44,y+275,w-46,t("No pet","Нет питомца"));
}
void draw(){
 auto& d=screen();int w=d.width(),h=d.height();
 const auto& a=age?archive:today;
 if(choosing){
  chevron(36,34,-1);spot(0,0,72,70,KeyBack);
  label(80,48,w-100,t("Channels","Каналы"),big);
  d.fillRect(20,70,w-40,2,0);
  int step=tall()?88:58;
  for(unsigned i=0;i<meshRadio.channelCount;i++){
   auto id=meshRadio.channelList[i].id;int y=72+i*step,cy=y+step/2;
   if(i)d.drawFastHLine(20,y,w-40,0);
   d.drawRect(34,cy-14,28,28,0);d.drawRect(35,cy-13,26,26,0);
   if(enabled(id))d.fillRect(40,cy-8,16,16,0);
   label(84,cy+8,w-104,nameOf(id),bold);
   spot(0,y,w,step,PaperToggle,i);
  }
  if(meshRadio.channelCount)d.drawFastHLine(20,72+meshRadio.channelCount*step,w-40,0);
  return;
 }
 chevron(36,38,-1);spot(0,0,72,74,KeyBack);
 useFont(u8g2_font_timB24_tr);hardware.font.setForegroundColor(0);
 surface.scale=2;surface.ox=w/2-hardware.font.getUTF8Width("MeshGazette");surface.oy=60;
 hardware.font.setCursor(0,0);hardware.font.print("MeshGazette");
 symbol(IcGear,w-36,38,16);spot(w-76,0,76,74,PaperFeeds);
 d.fillRect(20,77,w-40,4,0);d.drawFastHLine(20,84,w-40,0);
 char date[32]="";time_t noon=time_t(a.day)*86400+43200;
 if(a.day){
  auto dt=gmtime(&noon);
  strftime(date,sizeof date,"%d.%m.%Y",dt);
  const char* names[]={tr("Sunday","воскресенье"),tr("Monday","понедельник"),tr("Tuesday","вторник"),tr("Wednesday","среда"),tr("Thursday","четверг"),tr("Friday","пятница"),tr("Saturday","суббота")};
  if(!failed)caption(158,112,w-316,names[dt->tm_wday],1);
 }
 caption(22,112,a.day?w/2-24:w-44,a.day?String(date):t("Clock not set","Время не установлено"));
 if(a.day)caption(w/2,112,w/2-22,failed?t("Save failed","Ошибка сохранения"):String("No. ")+String(a.day%10000),2);
 d.drawFastHLine(20,124,w-40,0);
 memcpy(shown,a.stories,sizeof shown);
 for(auto& v:shown)if(!enabled(v.channel))v={};
 if(!shown[0].channel){shown[0]=shown[1];shown[1]={};}
 int left=tall()?496:386,x=tall()?22:440,y=tall()?554:142,b=tall()?232:230;
 int right=tall()?288:700;
 if(!tall())d.drawFastVLine(424,142,316,0);
 else d.fillRect(20,534,w-40,2,0);
 d.drawFastVLine(right-15,y,316,0);
 section(22,142,left,t("Headlines","Главное"));
 if(shown[0].channel){
  story(0,22,182,left,shown[1].channel?(tall()?186:150):(tall()?345:275),shown[1].channel?(tall()?4:3):(tall()?7:6),true);
  if(shown[1].channel){
   int split=tall()?372:335;
   d.drawFastHLine(22,split,left,0);
   story(1,22,split+9,left,tall()?146:118,tall()?4:3);
  }
 }else{
  symbol(IcMail,22+left/2,tall()?256:235,32);
  label(22,tall()?343:308,left,t("No posts yet","Пока нет публикаций"),bold,1);
  action(42,tall()?376:343,left-40,68,t("Choose channels","Выбрать каналы"),PaperFeeds,true);
 }
 section(x,y,b,t("Calendar","Афиша"));
 if(shown[2].channel)story(2,x,y+40,b,a.champion[0]?150:272,a.champion[0]?4:8);
 else{
  symbol(IcHash,x+20,y+66,15);
  paragraph(x,y+112,b,t("Add #event and a date (DD.MM)","Укажите #встреча и дату (ДД.ММ)"),a.champion[0]?3:4);
 }
 if(a.champion[0]){
  section(x,y+194,b,t("Chess","Шахматы"));
  label(x,y+254,b,a.cup,bold);
  label(x,y+288,b-60,String("1. ")+a.champion);
  label(x+b-58,y+288,58,String(a.half/2)+(a.half%2?".5":""),bold,2);
 }
 network(a,right,y,w-right-22);
 d.drawFastHLine(20,h-71,w-40,0);d.fillRect(20,h-67,w-40,3,0);
 // Cache adjacent dates so redrawing the page never scans storage for each packet.
 static int cachedAge=-1,older=-1,newer=-1;
 static uint32_t cachedDay=0;
 if(cachedDay!=today.day||cachedAge!=age){
  Issue candidate;
  cachedDay=today.day;cachedAge=age;
  older=adjacent(1,candidate);newer=adjacent(-1,candidate);
 }
 auto link=[&](int index,bool back){
  if(index<0)return;
  time_t t=time_t(today.day-index)*86400+43200;
  char date[12];strftime(date,sizeof date,"%d.%m",gmtime(&t));
  chevron(back?35:w-35,h-32,back?-1:1);
  label(back?60:w-130,h-24,70,date,bold,1);
  spot(back?0:w-135,h-63,135,63,back?KeyLeft:KeyRight);
 };
 link(older,true);link(newer,false);
 action(w/2-135,h-63,270,63,t("Channels","Каналы"),PaperFeeds);
}
} // namespace gazette
