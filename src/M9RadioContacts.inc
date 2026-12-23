// The BLE companion table is a working set. Ordinary direct messages can also
// use the persistent catalogue without changing that table or touching the SD
// bus inside the radio callback. Only public contact data goes to storage.
static void materialize(const nodebook::Node& n,ContactInfo& c){
 c=ContactInfo{};c.id=mesh::Identity(n.key);copyUtf8(c.name,n.name,sizeof(c.name));
 c.type=n.type;c.out_path_len=OUT_PATH_UNKNOWN;
 unsigned bytes=(n.pathLength&63)*((n.pathLength>>6)+1);
 if(n.pathLength!=nodebook::NoPath&&mesh::Packet::isValidPathLen(n.pathLength)&&bytes<=sizeof(n.path)&&bytes<=sizeof(c.out_path)){
  c.out_path_len=n.pathLength;memcpy(c.out_path,n.path,bytes);
 }
 c.last_advert_timestamp=n.advert;c.lastmod=coreRtc.getCurrentTime();c.gps_lat=n.lat;c.gps_lon=n.lon;
}
ContactInfo catalogueTx{},catalogueRx{};
// Retain the library's per-contact cache in RAM only. Repeated deliveries
// from the same neighbourhood need no new key agreement per candidate.
void receiveSecret(const nodebook::Node& n,uint8_t* out){
 constexpr unsigned Size=32;
 static ContactInfo* recent=new(std::nothrow) ContactInfo[Size]{};
 static unsigned next=0;
 ContactInfo* cached=nullptr;
 if(recent){
  for(unsigned j=0;j<Size;j++)if(recent[j].shared_secret_valid&&!memcmp(recent[j].id.pub_key,n.key,32)){
   cached=&recent[j];break;
  }
  if(!cached){cached=&recent[next++%Size];materialize(n,*cached);}
 }
 materialize(n,catalogueRx);
 memcpy(out,(cached?cached:&catalogueRx)->getSharedSecret(self_id),PUB_KEY_SIZE);
}
ContactInfo* messageContact(uint64_t id){
 if(auto* p=owner.contact(id))return lookupContactByPubKey(p->publicKey,32);
 auto* n=nodebook::find(id);
 if(!n||(n->type!=ADV_TYPE_CHAT&&n->type!=ADV_TYPE_ROOM)||!memcmp(n->key,self_id.pub_key,32))return nullptr;
 materialize(*n,catalogueTx);return &catalogueTx;
}
uint16_t* candidates=nullptr;
int catalogueStart=0;
int selectedCandidate=-1;
// Called synchronously by Mesh::onRecvPacket. Peers that are already in the
// stock candidate list need no second attempt. A prefix is never an identity.
int extendCandidates(uint8_t prefix,int first){
 catalogueStart=first;selectedCandidate=-1;
 unsigned n=nodebook::senders(prefix,candidates);
 // The same contact may occur in both tables. Avoid deriving its secret twice.
 unsigned kept=0;
 for(unsigned i=0;i<n;i++){
  const auto* node=nodebook::at(candidates[i]);
  if(!node||!memcmp(node->key,self_id.pub_key,32))continue;
  bool duplicate=false;
  for(int j=0;j<contactMatches;j++)if(!memcmp(matchedContact(j).id.pub_key,node->key,32)){duplicate=true;break;}
  if(!duplicate)candidates[kept++]=candidates[i];
 }
 return first+kept;
}
