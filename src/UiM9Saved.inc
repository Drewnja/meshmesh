// M9: nodes of the catalogue on the SD card (NodeBook.h) that are not active contacts now: their card, their list
// on the Nodes page and the way back to the contacts. Ui.cpp includes NodeBook.h before its namespace.
const nodebook::Node* savedNode(uint64_t id){return peerOf(id)?nullptr:nodebook::find(id);}
// An active contact, else a view of the saved node. Views are reused in turn: keep the ID, not the pointer.
const Peer* anyPeer(uint64_t id){
 if(const Peer* p=peerOf(id))return p;
 const nodebook::Node* n=nodebook::find(id);if(!n)return nullptr;
 static Peer* views=nullptr;static unsigned next=0;constexpr unsigned Views=32;
 if(!views)views=new(std::nothrow) Peer[Views];
 if(!views)return nullptr;
 Peer* p=nullptr;
 for(unsigned i=0;i<Views;i++)if(views[i].id==id)p=&views[i];
 if(!p)p=&views[next++%Views];
 *p=Peer();p->id=id;
 // Peer names are shorter: cut at a whole character.
 size_t length=strlen(n->name);if(length>=sizeof p->name){length=sizeof p->name-1;while(length&&(n->name[length]&0xc0)==0x80)--length;}
 memcpy(p->name,n->name,length);p->name[length]=0;
 memcpy(p->publicKey,n->key,32);
 p->type=n->type;p->hops=n->hops;p->pathLength=n->pathLength;
 p->position=n->positioned();p->latitude=n->lat/1e6f;p->longitude=n->lon/1e6f;
 if(n->flags&nodebook::FlagSignal){p->rssi=n->rssi;p->snr=n->snr/4.f;}
 return p; // heard stays false: not a contact of this session
}
// "" when the time is not known.
String savedAge(const nodebook::Node& n){
 uint32_t now=uint32_t(time(nullptr));
 if(!n.seen||now<n.seen)return "";
 uint32_t s=now-n.seen;
 return s<30*86400?ago(s*1000):String(s/86400)+t(" d"," д");
}
bool restoreNode(uint64_t id){
 auto result=meshRadio.activateContact(id);dirty=true;
 if(result==MeshRadio::ContactFull)notice(t("All places hold chats: forget a contact first","Все места заняты чатами: удалите контакт"),warn);
 else if(result!=MeshRadio::ContactReady)notice(t("Node was not restored","Узел не восстановлен"),bad);
 return result==MeshRadio::ContactReady;
}

namespace savedui {
enum Action {Restore,Write,OnMap,Forget};
unsigned actions(const nodebook::Node& n,Action* out){
 unsigned k=0;
 out[k++]=Restore;
 if(n.type==1||n.type==3)out[k++]=Write;
 if(n.positioned())out[k++]=OnMap;
 out[k++]=Forget;
 return k;
}
bool shown(){return savedNode(focusNode);}
unsigned actionCount(){Action acts[4];auto* n=savedNode(focusNode);return n?actions(*n,acts):0;}
void run(){
 auto* n=savedNode(focusNode);if(!n)return;
 Action acts[4];unsigned total=actions(*n,acts);Action a=acts[constrain(action,0,int(total)-1)];
 uint64_t id=focusNode;
 if(!visibleNodeAction.matches(Node,id,action,100+a)){
  deleteArmed=false;notice(t("Action changed · check and press OK","Действие изменилось · проверьте и нажмите OK"),warn);return;
 }
 if(a!=Forget)deleteArmed=false;
 if(a==Restore){
  if(restoreNode(id)){action=0;notice(t("Node is in the contacts again","Узел снова в контактах"),ok);}
 }else if(a==Write){
  if(restoreNode(id)){recipient=id;chatReturn=Node;composer="";change(Chat);}
 }else if(a==OnMap){
  field::picked=id;field::snap=true;field::centerOnPeer(*anyPeer(id));change(Map);
 }else if(!deleteArmed)deleteArmed=true;
 else{
  deleteArmed=false;
  if(meshRadio.removeContact(id)){notice(t("Contact removed; its next advert adds it again","Контакт удалён; новое объявление вернёт его"),ok);change(Nodes,true);}
 }
}

// The list: saved nodes that are not active, the last heard first.
bool listed=false;
uint8_t kind=0;                      // 0 - all, else the node type
uint64_t current=0;
uint16_t* order=nullptr;
unsigned total=0,row=0;
void sort(bool now){
 static unsigned nodes=0,active=0;
 if(!now&&nodes==nodebook::count()&&active==meshRadio.peerCount)return;
 nodes=nodebook::count();active=meshRadio.peerCount;
 if(!order)order=new(std::nothrow) uint16_t[nodebook::Max];
 total=0;if(!order)return;
 for(unsigned i=0;i<nodebook::slots();i++){
  auto* n=nodebook::at(i);
  if(n&&(!kind||n->type==kind)&&!peerOf(n->id()))order[total++]=i;
 }
 std::sort(order,order+total,[](uint16_t a,uint16_t b){auto x=nodebook::at(a)->seen,y=nodebook::at(b)->seen;return x!=y?x>y:a<b;});
 row=min(row,total?total-1:0);
 for(unsigned i=0;i<total;i++)if(nodebook::at(order[i])->id()==current)row=i;
}
// A node deleted or restored since the list was made: the list is made again.
const nodebook::Node* entry(unsigned i){return i<total?nodebook::at(order[i]):nullptr;}
void open(){listed=true;current=0;row=0;sort(true);}
String kindName(){return kind==1?t("People","Люди"):kind==2?t("Repeaters","Репитеры"):kind==3?t("Rooms","Комнаты"):t("All","Все");}
void draw(){
 sort(false);
 for(unsigned i=0;i<total;i++)if(!entry(i)){sort(true);break;}
 auto state=nodebook::status();
 text(12,37,fit(t("Saved nodes","Сохранённые узлы")+" · "+kindName(),226,small),accent,small);
 textRight(308,37,String(total),dim,small);
 if(!total){
  icon(IcMesh,160,90,16,faint);
  textCenter(160,130,state.loading?t("Reading the SD card","Чтение SD-карты"):t("No other nodes yet","Других узлов пока нет"),ink);
 }
 constexpr unsigned Rows=4;
 unsigned first=row<Rows?0:row-Rows+1;
 for(unsigned i=first;i<total&&i<first+Rows;i++){
  auto& n=*entry(i);int y=42+int(i-first)*43;uint64_t id=n.id();
  if(i==row)current=id;
  listRow(y,41,i==row);target(8,y,304,41,i);
  avatar(32,y+20,14,id,n.name,n.type);
  String age=savedAge(n);if(!age.length())age="–";
  textRight(306,y+17,age,dim,small);
  text(56,y+17,fit(n.name,232-measure(age,small),bold),ink,bold);
  String detail=typeText(n.type);float metres,bearing;const Peer* p=anyPeer(id);
  if(p&&distanceTo(*p,metres,bearing))detail+=" · "+distanceText(metres,bearing);
  else if(n.positioned())detail+=" · GPS";
  if(p)detail+=" · "+pathText(*p);
  text(56,y+33,fit(detail,248,small),dim,small);
 }
 scrollbar(first,Rows,total,42,172);
 footer({{"OK",t("Details","Карточка")},{"<>",t("Filter","Фильтр")},{"P",t("On map","На карте")},{"BACK",t("Back","Назад")}});
}
// Keys of the Nodes page: S opens the list, the rest belongs to it while it is open.
bool key(int k){
 if(k>='A'&&k<='Z')k+=32;
 if(!listed){if(k!='s'||contactsOnly)return false;open();dirty=true;return true;}
 if(k==KeyBack||k=='s'){listed=false;sortNodes();dirty=true;return true;}
 if(k==KeyUp||k==KeyDown){
  if(total){row=(row+total+(k==KeyUp?-1:1))%total;if(auto* n=entry(row))current=n->id();}
  return true;
 }
 if(k==KeyLeft||k==KeyRight){kind=(kind+(k==KeyLeft?3:1))%4;row=0;current=0;sort(true);return true;}
 if(k==Enter||k=='p'){
  auto* n=entry(row);if(!n)return true;
  uint64_t id=n->id();focusNode=id;
  if(k==Enter){action=0;change(Node);}
  else if(auto* p=anyPeer(id);field::mapPosition(p)){field::picked=id;field::snap=true;field::centerOnPeer(*p);change(Map);}
  else notice(t("This node has not shared GPS","Узел пока не передал GPS"),warn);
  return true;
 }
 return false;
}
}
