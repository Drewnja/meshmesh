// Production catalogue-to-radio adapter with synthetic contacts. No on-air traffic.
namespace mesh {
struct Identity {uint8_t pub_key[32]={};Identity()=default;Identity(const uint8_t* k){memcpy(pub_key,k,32);}};
struct Packet {static bool isValidPathLen(uint8_t n){return (n&63)*((n>>6)+1)<=64;}};
}
constexpr int ADV_TYPE_CHAT=1,ADV_TYPE_ROOM=3,OUT_PATH_UNKNOWN=255;
constexpr unsigned PUB_KEY_SIZE=32;
struct ContactInfo {
 bool shared_secret_valid=false;
 const uint8_t* getSharedSecret(const mesh::Identity&){shared_secret_valid=true;return id.pub_key;}
 mesh::Identity id;char name[32]{};uint8_t type=0,out_path_len=255,out_path[64]{};
 uint32_t last_advert_timestamp=0,lastmod=0;int32_t gps_lat=0,gps_lon=0;
};
static void copyUtf8(char* dst,const char* src,size_t cap){strlcpy(dst,src,cap);}
struct CatalogueRadio {
 inline static struct {uint32_t getCurrentTime(){return 1700000000;}} coreRtc;
 struct Peer {uint8_t publicKey[32];};
 struct {Peer* contact(uint64_t){return nullptr;}} owner;
 ContactInfo* lookupContactByPubKey(const uint8_t*,int){return nullptr;}
 ContactInfo active[100]{};
 mesh::Identity self_id;
 int contactMatches=8;
 const ContactInfo& matchedContact(int i){return active[i];}
 #include "../../src/M9RadioContacts.inc"
};
static void extendedRadio(){
 wipe();
 CatalogueRadio radio;
 for(unsigned i=0;i<1506;i++){
  Key k=key(i);k.b[0]=i<26?42:43;
  uint8_t path[2]={5,7};
  CHECK(note(k.b,"Test",i==24?2:i==25?3:1,17,0,0,2,path,{}));
  if(i<8)radio.active[i].id=mesh::Identity(k.b);
 }
 settle();reboot();
 CHECK(count()==1506);
 CHECK(radio.extendCandidates(42,8)==25); // 24 people and one room, no duplicated active contacts
 for(int i=0;i<17;i++){
  auto* n=at(radio.candidates[i]);CHECK(n&&n->key[0]==42&&n->type!=2);
  for(unsigned j=0;j<8;j++)CHECK(memcmp(n->key,radio.active[j].id.pub_key,32));
 }
 auto* node=at(radio.candidates[16]);uint64_t who=node->id();
 auto* c=radio.messageContact(who);
 CHECK(c&&!memcmp(c->id.pub_key,node->key,32)&&c->out_path_len==2&&c->out_path[1]==7);
 resetPath(node->key);CHECK(radio.messageContact(who)->out_path_len==255);
 CHECK(forget(who)&&!radio.messageContact(who));
 CHECK(radio.extendCandidates(43,8)==1488);
 CHECK(radio.extendCandidates(44,8)==8);
 CHECK(count()==1505);
}
