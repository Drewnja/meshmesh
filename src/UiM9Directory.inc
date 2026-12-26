// One navigation index over the catalogue and any live contacts not yet in it.
// Rows hold slots, never pointers into storage. The stable selection is an ID.
namespace inbox {String kbLatin(const String& name);}
namespace directory {
bool refresh=true;
String query;
bool searching=false;
bool matches(const char* name,uint64_t id){
 if(!query.length()||inbox::kbLatin(name).indexOf(query)>=0)return true;
 return inbox::kbLatin(meshRadio.idText(id)).indexOf(query)>=0;
}
bool searchKey(int key){
 if(!searching){
  if(key<32||key>=127||key=='p'||key=='P'||key=='f'||key=='F')return false;
  searching=true;query="";
  if(key=='/'||key==' ')return true;
 }
 if(key==KeyBack){searching=false;query="";}
 else if(key==Erase){if(query.length())query.remove(query.length()-1);}
 else if(key>=32&&key<127){if(query.length()<24)query+=char(key>='A'&&key<='Z'?key+32:key);}
 else return false;
 refresh=true;selected=0;focusNode=0;return true;
}
uint8_t kind=0;
constexpr unsigned Favorites=4;
String favoriteLabel(){return t("Favorites","Избранное");}
bool starred(uint64_t id){
 auto* n=nodebook::find(id);return n&&(n->flags&nodebook::FlagFavorite);
}
void star(int x,int y){
 // Five arms around a filled centre, readable even with the small bitmap font.
 const int8_t dx[]={0,2,8,3,5,0,-5,-3,-8,-2},dy[]={-8,-2,-2,2,7,4,7,2,-2,-2};
 for(int i=0;i<10;i++){
  int j=(i+1)%10;
  g().fillTriangle(x,y,x+dx[i],y+dy[i],x+dx[j],y+dy[j],warn);
 }
}
String filterName(){return kind==Favorites?favoriteLabel():kind==1?t("People","Люди"):kind==2?t("Repeaters","Репитеры"):kind==3?t("Rooms","Комнаты"):t("All","Все");}
struct Row{uint32_t seen;uint16_t slot;};
constexpr unsigned Live=nodebook::Max;
Row* rows=nullptr;
Row fallback[MAX_CONTACTS];
}
uint64_t nodeIdAt(unsigned i){
 using namespace directory;
 if(i>=nodeTotal)return 0;
 unsigned slot=rows[i].slot;
 if(slot>=Live)return slot-Live<meshRadio.peerCount?meshRadio.peers[slot-Live].id:0;
 auto* n=nodebook::at(slot);return n?n->id():0;
}
void sortNodes(){
 using namespace directory;
 static uint32_t rev=0;
 static unsigned active=0;
 if(refresh||rev!=nodebook::revision()||active!=meshRadio.peerCount||meshRadio.dirty){
  rev=nodebook::revision();active=meshRadio.peerCount;refresh=false;
  if(!rows||rows==fallback)rows=new(std::nothrow) Row[Live+MAX_CONTACTS];
  nodeTotal=0;
  if(rows){
   for(unsigned i=0;i<nodebook::slots();i++){
    auto* n=nodebook::at(i);
    if(n&&(kind==Favorites?(n->flags&nodebook::FlagFavorite):!kind||n->type==kind)&&matches(n->name,n->id()))rows[nodeTotal++]={n->seen,uint16_t(i)};
   }
  }else rows=fallback;
  unsigned catalogRows=nodeTotal;
  uint32_t now=millis(),epoch=uint32_t(time(nullptr));
  for(unsigned i=0;i<active;i++){
   auto& p=meshRadio.peers[i];
   if(kind==Favorites?!starred(p.id):kind&&p.type!=kind)continue;
   if(!matches(p.name,p.id))continue;
   uint32_t age=(now-p.seen)/1000;
   int slot=rows==fallback?-1:nodebook::liveSlot(p.id);
   if(slot>=0){
    // Catalogue rows are still in slot order here.
    auto* row=std::lower_bound(rows,rows+catalogRows,slot,[](Row r,int i){return r.slot<i;});
    if(p.heard&&row!=rows+catalogRows&&row->slot==slot)row->seen=max(epoch,age+1)-age;
    continue;
   }
   rows[nodeTotal++]={p.heard?max(epoch,age+1)-age:0u,uint16_t(Live+i)};
  }
  std::sort(rows,rows+nodeTotal,[](Row a,Row b){return a.seen!=b.seen?a.seen>b.seen:a.slot<b.slot;});
 }
 if(!nodeTotal){selected=0;focusNode=0;return;}
 if(focusNode){
  if(selected>=0&&nodeIdAt(selected)==focusNode)return;
  for(unsigned i=0;i<nodeTotal;i++)if(nodeIdAt(i)==focusNode){selected=i;return;}
 }
 selected=constrain(selected,0,int(nodeTotal)-1);focusNode=nodeIdAt(selected);
}
