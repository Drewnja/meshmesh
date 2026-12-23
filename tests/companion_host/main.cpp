// src/Companion.inc against a model of MeshCore One (MC1): what the app keeps, and what it must never get.
// The model follows its sources: every message frame is stored as incoming, except a room post by our key; a repeat is
// recognised by sender, sender's time and text (channel: index, name, time, text).
#include "world.h"
#include <set>
#define CHECK(x) do{checks++;if(!(x)){printf("FAILED line %d: %s\n",__LINE__,#x);exit(1);}}while(0)
static unsigned checks=0,clockMs=1000;
#define millis() clockMs
#include "Companion.inc"
#undef millis
using namespace companion;
typedef std::string Bytes;
static std::vector<Bytes> drain(Link link=LinkBle){std::vector<Bytes> v;uint8_t b[MaxFrame];while(size_t n=next(b,link))v.push_back(Bytes((char*)b,n));return v;}
static std::vector<Bytes> ask(const Bytes& c,Link link=LinkBle){command((const uint8_t*)c.data(),c.size(),link);return drain(link);}
static Bytes le(uint32_t v){return Bytes((char*)&v,4);}
static void wait(unsigned ms){clockMs+=ms;uint8_t b[MaxFrame];next(b,LinkNone);}
struct Seen {bool channel;int index;Bytes sender,author,text;uint32_t stamp;uint8_t code;};
static Seen parse(const Bytes& f){
 uint8_t c=f[0];CHECK(c==7||c==8||c==16||c==17);size_t i=c>=16?4:1;Seen s{c==8||c==17,-1,"","","",0,c};
 if(s.channel)s.index=uint8_t(f[i++]);else{s.sender=f.substr(i,6);i+=6;}
 i++;uint8_t type=f[i++];memcpy(&s.stamp,f.data()+i,4);i+=4;if(type==2){s.author=f.substr(i,4);i+=4;}s.text=f.substr(i);return s;}
struct Client {
 Bytes name;Link link=LinkBle;std::vector<Seen> got;std::set<Bytes> keys;unsigned repeats=0;
 void connect(){auto a=ask(Bytes("\x01\x03      ",8)+name,link);CHECK(a.size()==1&&a[0][0]==RespSelfInfo);ask(Bytes("\x16\x03",2),link);}
 bool take(){auto a=ask("\x0a",link);CHECK(a.size()==1);if(a[0][0]==RespNoMore)return false;Seen s=parse(a[0]);
  if(keys.insert(s.sender+char(s.index)+s.author+le(s.stamp)+s.text).second)got.push_back(s);else repeats++;return true;}
 unsigned sync(){unsigned n=0;while(take())n++;return n;}
 bool has(const Bytes& text) const{for(auto& s:got)if(s.text==text)return true;return false;}
};
static ContactInfo node(uint8_t seed,uint8_t type,const char* name,uint32_t lastmod){
 ContactInfo c;for(int i=0;i<32;i++)c.id.pub_key[i]=seed+i;c.type=type;strcpy(c.name,name);c.lastmod=lastmod;
 Peer p;p.id=aliasOf(c.id.pub_key);strcpy(p.name,name);memcpy(p.publicKey,c.id.pub_key,32);p.type=type;meshRadio.peers.push_back(p);meshRadio.core->table.push_back(c);return c;}
// A power cut takes the changes of the last 2 s with it; an ordinary restart writes them.
static void restart(bool cut=false){if(!cut)meshRadio.flush();delete appCore;appCore=nullptr;config.bootCounter++;meshRadio.sequence=0;for(auto& p:meshRadio.pending)p={};}
// The transmission of queued messages, with the calls of MeshRadio.cpp.
static void air(){for(auto& p:meshRadio.pending)if(p.active){world::aired++;p.started=true;p.active=false;bool ch=channels::isChannel(p.message.destination);
 meshRadio.status(p.message.id,ch?ChatMessage::Sent:ChatMessage::Delivered);if(ch?!p.message.app:!p.app)appLink::ownMessage(p.message,p.wireTimestamp);}}
static void queueChecks(){
 struct Memory:QueueStore {Bytes file,next;bool app=false;size_t limit=SIZE_MAX;unsigned writes=0;
  size_t load(size_t o,void* p,size_t n)override{if(o>=file.size())return 0;n=std::min(n,file.size()-o);memcpy(p,file.data()+o,n);return n;}
  bool begin(bool a)override{app=a;next.clear();writes++;return true;}
  bool write(const void* p,size_t n)override{if(next.size()+n>limit){next.append((const char*)p,limit-next.size());return false;}next.append((const char*)p,n);return true;}
  bool end(bool ok)override{if(app)file+=next;else if(ok)file=next;return ok;}} m;
 auto* q=new Queue;auto text=[&](unsigned i){return Bytes((char*)q->at(i).data,q->at(i).length);};
 auto put=[&](const Bytes& t,uint8_t f=0){q->push((const uint8_t*)t.data(),t.size(),f,9);};
 q->load(m,1);CHECK(!q->size()&&!q->dirty());
 put("one");put("cli",Queue::Volatile);put("mine",Queue::Mirror);CHECK(q->flush(m)&&!q->dirty());
 put("live");q->remove(3);CHECK(!q->dirty()); // taken before the delayed write: nothing to store
 q->load(m,1);CHECK(q->size()==2&&text(0)=="one"&&text(1)=="mine"&&q->at(0).channel==9&&q->first(false)==0);
 q->offer(0);q->release();q->confirm();CHECK(q->size()==2);q->offer(0);q->confirm();CHECK(q->size()==1&&q->first(false)==-1&&q->first(true)==0);
 CHECK(q->flush(m));Bytes good=m.file;q->load(m,1);CHECK(q->size()==1&&text(0)=="mine");
 // A reset while the log grows: every cut of the tail keeps the whole records before it.
 put("tail");CHECK(q->flush(m));Bytes full=m.file;
 for(size_t cut=good.size();cut<full.size();cut++){m.file=full.substr(0,cut);q->load(m,1);CHECK(q->size()==1&&text(0)=="mine");put("again");CHECK(q->flush(m));q->load(m,1);CHECK(q->size()==2&&text(1)=="again");}
 // A write that fails keeps the change for the next try, and the file usable.
 m.file=full;q->load(m,1);put("later");m.limit=20;CHECK(!q->flush(m)&&q->dirty());q->load(m,1);CHECK(q->size()==2);put("later");m.limit=SIZE_MAX;CHECK(q->flush(m));q->load(m,1);CHECK(q->size()==3&&text(2)=="later");
 q->setBackfilled(true);while(q->size())q->remove(0);CHECK(q->flush(m)&&m.file.size()<40);q->load(m,1);CHECK(!q->size()&&q->backfilled);
 put("x");q->flush(m);q->load(m,2);CHECK(!q->size()&&q->backfilled&&q->dirty()); // no backfill across identities
 CHECK(q->flush(m));q->load(m,1);CHECK(!q->size());q->load(m,2);
 // Overflow: mirrored, then channel, then the oldest.
 for(unsigned i=0;i<Queue::Max;i++)put("n"+std::to_string(i),i==5?Queue::Channel:i==9?Queue::Mirror:0);
 put("a");CHECK(q->size()==Queue::Max&&text(9)=="n10");put("b");CHECK(text(5)=="n6");put("c");CHECK(text(0)=="n1");
 while(q->size())q->remove(0);for(unsigned i=0;i<300;i++)put("m",Queue::Mirror);CHECK(q->size()==Queue::MaxMirror);
 // A long run stays bounded and equal to its file.
 std::vector<Bytes> model;while(q->size())q->remove(0);srand(4);size_t top=0;
 for(unsigned i=0;i<20000;i++){if(rand()%3||model.empty()){if(model.size()<200){Bytes t(1+rand()%170,'a'+i%26);put(t);model.push_back(t);}}else{unsigned k=rand()%model.size();q->remove(k);model.erase(model.begin()+k);}
  if(i%7==0){CHECK(q->flush(m));top=std::max(top,m.file.size());}
  if(i%997==0){q->flush(m);q->load(m,2);CHECK(q->size()==model.size());for(unsigned k=0;k<model.size();k++)CHECK(text(k)==model[k]);}}
 CHECK(top<Queue::LogLimit+64*1024);delete q;
}
int main(){
 {
  hardware.fsOk=true;QueueFile store;
  CHECK(store.begin(false));CHECK(store.write("abc",3));
  previewFs::files()[QueueTemp].pop_back();
  CHECK(!store.end(true));CHECK(!previewFs::files().count(QueuePath));
 }
 queueChecks();
 MeshCoreBackend core;meshRadio.core=&core;for(int i=0;i<32;i++)core.self_id.pub_key[i]=0x90+i;meshRadio.nodeId=aliasOf(core.self_id.pub_key);
 auto& ch=meshRadio.channelList;ch[0].id=meshmesh::Broadcast;strcpy(ch[0].name,"Public");ch[1].id=0xFF00000000000001;strcpy(ch[1].name,"#one");ch[2].id=0xFF00000000000002;strcpy(ch[2].name,"#two");meshRadio.channelCount=3;
 ContactInfo anna=node(0x10,ADV_TYPE_CHAT,"Anna",1700000000),room=node(0x40,ADV_TYPE_ROOM,"Room",1700000500);
 const Bytes selfKey((char*)core.self_id.pub_key,4),annaKey((char*)anna.id.pub_key,6),roomKey((char*)room.id.pub_key,6);
 mesh::Packet heard;
 auto old=[&](uint64_t from,uint64_t to,const char* name,const char* text,uint32_t stamp,bool out=false){ChatMessage m;m.source=from;m.destination=to;m.session=stamp;strcpy(m.name,name);strcpy(m.text,text);m.outgoing=out;m.signal=!out;m.route=ChatMessage::RouteFlood;m.id=stamp;meshRadio.addMessage(m);};
 // History of an earlier firmware: only what can be told exactly goes to MC1, once; own messages may be the app's.
 old(aliasOf(anna.id.pub_key),meshRadio.nodeId,"Anna","before",1700000001);old(5,ch[1].id,"Bob","old channel",1700000002);
 old(6,ch[1].id,"#one","no author",1700000003);old(aliasOf(room.id.pub_key),meshRadio.nodeId,"Carl","old post",1700000004);old(meshRadio.nodeId,ch[1].id,"M9 Test","old own",3,true);
 Client one{"MeshC"},open{Bytes("MeshCoreOpen\0",13)},py{"mccli",LinkUsb};
 open.connect();CHECK(!open.sync());one.connect();CHECK(one.sync()==2&&one.has("before")&&one.has("Bob: old channel"));
 disconnected(LinkBle);one.connect();CHECK(!one.sync());disconnected(LinkBle);
 // Messages received and written while no app is linked, over a restart.
 unsigned before=world::aired;
 appLink::contactMessage(anna,&heard,1800000100,"hi");appLink::channelMessage(2,&heard,1800000101,"Bob: two");appLink::roomPost(room,&heard,1800000102,anna.id.pub_key,"post");
 appLink::cliMessage(room,&heard,1800000103,"password secret");
 meshRadio.sendMessage("from M9",ch[2].id);meshRadio.sendMessage("room from M9",aliasOf(room.id.pub_key));meshRadio.sendMessage("direct from M9",aliasOf(anna.id.pub_key));
 uint32_t stamp=meshRadio.pending[0].wireTimestamp;air();CHECK(world::aired==before+3);
 wait(1);wait(2500);for(auto& f:previewFs::files()){Bytes s(f.second.begin(),f.second.end());CHECK(s.find("secret")==Bytes::npos);}
 restart();meshRadio.removeChannel(ch[1].id); // #two moves from 2 to 1 while its messages wait
 // Another client takes its messages and sees nothing of ours; those stay for MC1.
 open.connect();CHECK(open.sync()==3&&open.has("hi")&&open.has("Bob: two")&&open.has("post"));CHECK(open.got[1].index==1);CHECK(!open.sync());disconnected(LinkBle);
 wait(1);wait(2500);restart();
 one.got.clear();one.connect();CHECK(one.sync()==2);
 CHECK(one.got[0].channel&&one.got[0].index==1&&one.got[0].text=="M9 Test: from M9"&&one.got[0].stamp==stamp&&one.got[0].code==RespChannelMsgOld);
 CHECK(!one.got[1].channel&&one.got[1].sender==roomKey&&one.got[1].author==selfKey&&one.got[1].text=="room from M9");
 // Never: our direct message as one from the contact, or an ACK for it.
 for(auto& s:one.got)CHECK(s.sender!=annaKey);CHECK(world::aired==before+3);
 // A live message announces itself; taken at once, it is not written.
 uint32_t writes=previewFs::files()["/meshmesh/app.queue"].size();
 meshRadio.sendMessage("live",meshmesh::Broadcast);air();auto pushed=drain();CHECK(pushed.size()==1&&uint8_t(pushed[0][0])==PushMsgWaiting);CHECK(one.sync()==1&&one.has("M9 Test: live"));
 // What the app sends keeps the app's time, gets no copy back, and is on air once.
 before=world::aired;auto sent=ask(Bytes("\x03\0\0",3)+le(1800001234)+"from app");CHECK(sent.size()==1&&sent[0][0]==RespOk);CHECK(meshRadio.pending[0].wireTimestamp==1800001234);
 air();CHECK(world::aired==before+1&&drain().empty()&&!one.sync());CHECK(meshRadio.history[meshRadio.historyCount-1].app&&meshRadio.history[meshRadio.historyCount-1].sentStamp==1800001234);
 sent=ask(Bytes("\x02\0\0",3)+le(1800001235)+roomKey+"post from app");CHECK(sent.size()==1&&sent[0][0]==RespSent);air();CHECK(!one.sync());
 {ChatMessage m=meshRadio.history[meshRadio.historyCount-1];CHECK(m.app);appLink::ownMessage(m,m.sentStamp);CHECK(!one.sync());}
 // A unique directory prefix works even outside the companion list.
 nodebook::Node saved{};saved.type=1;memset(saved.key,0x55,32);nodebook::catalogue.push_back(saved);
 Bytes dirRequest=Bytes("\x02\0\0",3)+le(1800001277)+Bytes(6,0x55)+"directory";
 CHECK(!meshRadio.contact(saved.id()));CHECK(ask(dirRequest).at(0)[0]==RespSent);air();
 saved.key[7]++;nodebook::catalogue.push_back(saved);
 CHECK(ask(dirRequest).at(0)[0]==RespErr);nodebook::catalogue.clear();
 // The link goes after a frame was sent: MC1 gets it again and recognises it; nothing is lost.
 appLink::contactMessage(anna,&heard,1800000200,"lost link");appLink::contactMessage(anna,&heard,1800000201,"after");drain();
 CHECK(one.take());disconnected(LinkBle);wait(1);wait(2500);restart();unsigned repeats=one.repeats;one.connect();CHECK(one.sync()==2&&one.repeats==repeats+1&&one.has("after"));
 appLink::contactMessage(anna,&heard,1800000210,"power");drain();CHECK(one.take());wait(1);wait(2500);CHECK(!one.sync());restart(true);repeats=one.repeats;one.connect();CHECK(one.sync()==1&&one.repeats==repeats+1);
 // Other clients do not recognise repeats: at most once, as from stock MeshCore.
 appLink::contactMessage(anna,&heard,1800000300,"once");disconnected(LinkBle);py.connect();CHECK(py.take());disconnected(LinkUsb);py.connect();CHECK(!py.sync());disconnected(LinkUsb);
 CHECK(writes<4096);
 // Contacts: complete once after a restart, then only the changed ones; the mark never goes back.
 restart();one.connect();auto list=[&](uint32_t since){auto v=ask("\x04"+le(since));uint32_t mark;memcpy(&mark,v.back().data()+1,4);CHECK(v[0][0]==RespContactsStart&&v.back()[0]==RespContactsEnd);return std::make_pair(unsigned(v.size()-2),mark);};
 auto l=list(1799999999);CHECK(l.first==2&&l.second==1799999999);l=list(1799999999);CHECK(l.first==0&&l.second==0);
 core.table[0].lastmod=1800005000;l=list(1799999999);CHECK(l.first==1&&l.second==1800005000);l=list(0);CHECK(l.first==2);
 disconnected(LinkBle);open.connect();CHECK(list(1800005000).first==2&&list(1800005000).first==0);
 auto gone=ask("\x0f"+Bytes((char*)anna.id.pub_key,32));CHECK(gone[0][0]==RespOk&&!meshRadio.erased); // stays in the catalogue
 // A burst of pushes never pushes out a reply.
 for(int i=0;i<20;i++)appLink::advert(anna,false);command((const uint8_t*)"\x0a",1,LinkBle);auto v=drain();CHECK(v.size()==6&&v.back()[0]==RespNoMore);
 // Opt-in only. A reconnect replays the terminal result without transmitting again.
 disconnected(LinkBle);restart();
 Peer direct;memset(direct.publicKey,34,32);direct.type=ADV_TYPE_CHAT;direct.id=aliasOf(direct.publicKey);
 meshRadio.peers.push_back(direct);
 ChatMessage dm;dm.outgoing=true;dm.destination=direct.id;dm.source=meshRadio.nodeId;
 dm.sentStamp=1750000000;dm.status=ChatMessage::Delivered;strcpy(dm.text,"Ответ");
 meshRadio.historyCount=0;meshRadio.addMessage(dm);
 dm.sentStamp++;dm.app=true;meshRadio.addMessage(dm);
 dm.sentStamp++;dm.app=false;dm.status=ChatMessage::Queued;meshRadio.addMessage(dm);
 one.connect();CHECK(!one.sync());disconnected(LinkBle);
 Bytes header=Bytes("\x7cM9",3)+le(918)+le(0);
 one.connect();CHECK(ask(header+"chats").at(0)[0]==RespErr);disconnected(LinkBle);
 Client custom{"M9DM1"};custom.connect();
 CHECK(ask(header+"chats").at(0)==header+char(1)+"[]\n");
 CHECK(!pendingFrames());appLink::localDMReady();CHECK(pendingFrames());
 CHECK(drain()==std::vector<Bytes>{Bytes(1,char(PushMsgWaiting))});
 CHECK(!pendingFrames());auto frame=ask("\x0a");
 CHECK(frame==std::vector<Bytes>{Bytes("\x7dM9\x03",4)+Bytes(8,34)+le(1750000000)+"Ответ"});
 if(const char* path=getenv("M9_FRAME_PATH")){
  const auto info=ask(Bytes("\x16\x03",2)).at(0);
  FILE* hello=fopen((Bytes(path)+".info").c_str(),"wb");
  CHECK(hello&&fwrite(info.data(),1,info.size(),hello)==info.size()&&!fclose(hello));
  FILE* f=fopen(path,"wb");CHECK(f&&fwrite(frame[0].data(),1,frame[0].size(),f)==frame[0].size()&&!fclose(f));
 }
 CHECK(!custom.sync());disconnected(LinkBle);custom.connect();CHECK(ask("\x0a")==frame);
 disconnected(LinkBle);one.connect();CHECK(!one.sync());
 printf("companion: %u checks passed\n",checks);
}
