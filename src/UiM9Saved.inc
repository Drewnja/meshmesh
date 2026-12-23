// Fallback card when MeshCore cannot materialise a catalogue entry.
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
