bool isReaction(const ChatMessage& m);
// One snapshot of the recent messages and one bounded page of results.
// Directory order across chats, newest first within each archive file.
bool searching=false,returnSearch=false;
String query;
int hit=0;
namespace lookup {
constexpr int Limit=128;
struct Hit {uint64_t id;uint32_t index;ChatMessage message;bool title;};
struct Data {
 Hit rows[Limit];
 ChatMessage recent[64],block[archive::ReadMax];
 uint64_t titles[65];
 unsigned recentCount=0,titleCount=0;
 bool good[archive::ReadMax];
};
Data* data=nullptr;
archive::ChatCursor cursor;
uint64_t chat=0;
uint32_t remaining=0,skip=0,base=0,changed=0,target=UINT32_MAX;
int used=0;
bool running=false,more=false,failed=false,pendingTitle=false;
String needle;
// Do not tie up a FatFs descriptor while reading a result or while locked.
// On resume, walk directory entries only, never the messages already scanned.
uint32_t visited=0,resume=0;
void pauseScan(){cursor.close();resume=visited;}
void stop(){pauseScan();running=false;}
void clear(){
 stop();if(data){data->~Data();free(data);data=nullptr;}
 used=0;base=0;more=failed=false;target=UINT32_MAX;
}
bool match(const ChatMessage& m){
 return kbLatin(m.text).indexOf(needle)>=0||kbLatin(m.name).indexOf(needle)>=0;
}
void append(uint64_t id,uint32_t index,const ChatMessage* m){
 if(skip){--skip;return;}
 if(used==Limit){more=true;stop();return;}
 auto& r=data->rows[used++];r.id=id;r.index=index;r.title=!m;if(m)r.message=*m;
}
void nextPage(){
 base+=Limit;used=0;more=false;running=true;
 if(pendingTitle){pendingTitle=false;append(chat,UINT32_MAX,nullptr);}
}
void begin(uint32_t offset=0,bool snapshot=true){
 visited=0;pendingTitle=false;
 stop();base=skip=offset;remaining=0;used=0;more=failed=false;changed=millis();
 if(!query.length()){clear();return;}
 if(!data){
  void* p=mo::buffer(sizeof(Data));
  if(!p){failed=true;return;}
  data=new(p) Data;
 }
 needle=kbLatin(query);while(needle.startsWith("#"))needle.remove(0,1);
 if(snapshot){
  threads();data->titleCount=0;
  data->recentCount=meshRadio.historyCount;
  for(unsigned i=0;i<data->recentCount;i++)data->recent[i]=meshRadio.history[i];
  for(unsigned i=0;i<conversationCount;i++){
   auto id=conversations[i];
   if(id&&kbMatch(nameOf(id),query))data->titles[data->titleCount++]=id;
  }
 }
 for(int i=int(data->recentCount)-1;i>=0;i--){
  auto& m=data->recent[i];uint64_t id=archive::chatOf(m);
  if(channels::isChannel(id)&&!meshRadio.channel(id))continue;
  if(!isReaction(m)&&match(m))append(id,UINT32_MAX,&m);
 }
 for(unsigned i=0;i<data->titleCount;i++)append(data->titles[i],UINT32_MAX,nullptr);
 running=!more&&(archive::ready()||archive::importing());
 failed=archive::enabled()&&!running&&!more&&!archive::ready();
}
void tick(){
 if(!running||millis()-changed<180||meshRadio.busy()||archive::importing())return;
 if(!remaining){
  auto state=cursor.next(chat,remaining);
  if(state==archive::ChatCursor::Unreadable){failed=true;state=archive::ChatCursor::Skip;}
  if(state==archive::ChatCursor::File||state==archive::ChatCursor::Skip){
   if(resume){--resume;remaining=0;return;}
   visited++;
  }
  if(state==archive::ChatCursor::File){
   if(channels::isChannel(chat)&&!meshRadio.channel(chat))remaining=0;
   if(remaining&&kbMatch(nameOf(chat),query)){
    bool listed=false;
    for(unsigned i=0;i<data->titleCount;i++)if(data->titles[i]==chat)listed=true;
    if(!listed){append(chat,UINT32_MAX,nullptr);pendingTitle=more;dirty=true;}
   }
  }else if(state!=archive::ChatCursor::Skip){
   failed|=state==archive::ChatCursor::Error;stop();dirty=true;
  }
  return;
 }
 unsigned n=min(remaining,uint32_t(archive::ReadMax)),got=0;
 remaining-=n;
 if(!archive::read(chat,remaining,n,data->block,data->good,got)||got!=n){
  failed=true;remaining=0;dirty=true;return;
 }
 int before=used;
 for(int i=int(n)-1;i>=0&&running;i--){
  if(!data->good[i]){failed=true;continue;}
  auto& m=data->block[i];if(!match(m)||isReaction(m)||!belongs(m,chat))continue;
  bool duplicate=false;
  for(unsigned j=0;j<data->recentCount;j++)if(archive::same(data->recent[j],m)){duplicate=true;break;}
  if(!duplicate){
   append(chat,remaining+i,&m);
   if(more)remaining+=i+1; // resume at this unconsumed match
  }
 }
 if(used!=before||more)dirty=true;
}
}
void restoreSearch(){searching=true;returnSearch=false;}
void drawSearch(){
 using namespace lookup;
 int n=used;
 panel(8,25,304,29,card,7);
 text(16,44,fit(query.length()?query:t("Search","Искать"),194),query.length()?ink:dim);
 String total=String(base+n)+(running?"…":more?"+":"");
 textRight(304,44,failed?"SD ! "+total:total,failed?warn:accent,small);
 int first=max(0,min(hit,n-1)-2);
 for(int i=first;i<n&&i<first+3;i++){
  int y=59+(i-first)*52;auto& r=data->rows[i];listRow(y,49,i==hit);
  text(18,y+18,fit(nameOf(r.id),214,bold),ink,bold);
  if(!r.title){
   auto& m=r.message;String body=r.index==UINT32_MAX?bubbleText(m):String(m.text);body.replace("\n"," ");
   textRight(301,y+18,timeText(m.timestamp),dim,small);
   text(18,y+38,fit(body,283),dim);
  }else text(18,y+38,meshRadio.idText(r.id),dim,small);
 }
 footer({{"OK",t("Open","Открыть")},{"^v",t("Select","Выбор")},{"BACK",t("Back","Назад")}});
}
