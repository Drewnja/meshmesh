#ifndef MM_NRF52
#include "MeshRadio.h"
#include "GroupMap.h"
#ifndef MM_UI_PREVIEW
#include "Hardware.h"
#include <LittleFS.h>
#include <esp_rom_crc.h>
#endif
namespace groupmap {
Store* data;
static uint32_t nextTx,saveAt,scanAt,replyAt,cooldown;
static uint64_t participating,replyChannel;
static unsigned cursor;
static const char query[]="📍 Map sync [mm1?]";
static bool due(uint32_t at){return !at||int32_t(millis()-at)>=0;}
static void changed(){if(!saveAt)saveAt=millis()+2000;meshRadio.dirty=true;}
#ifndef MM_UI_PREVIEW
static const char path[]="/meshmesh/group1.bin",tmp[]="/meshmesh/group1.tmp";
static bool save(){
 if(!hardware.fsOk)return false;
 if(!LittleFS.exists("/meshmesh")&&!LittleFS.mkdir("/meshmesh"))return false;
 auto f=LittleFS.open(tmp,"w");if(!f)return false;
 auto bytes=(uint8_t*)data->items;unsigned n=data->size*sizeof(Object);
 uint32_t crc=esp_rom_crc32_le(0,bytes,n);
 bool ok=f.write((uint8_t*)&crc,4)==4&&(!n||f.write(bytes,n)==n);
 f.close();if(!ok){LittleFS.remove(tmp);return false;}
 return LittleFS.rename(tmp,path);
}
void begin(){
 data=(Store*)ps_calloc(1,sizeof(Store));
 if(!data)data=(Store*)calloc(1,sizeof(Store));
 if(!data||!hardware.fsOk||!LittleFS.exists(path))return;
 auto f=LittleFS.open(path,"r");if(!f||f.size()<4)return;
 uint32_t crc;unsigned n=f.size()-4;
 auto bytes=(uint8_t*)data->items;
 if(n>sizeof data->items||n%sizeof(Object)||f.read((uint8_t*)&crc,4)!=4||f.read(bytes,n)!=n||crc!=esp_rom_crc32_le(0,bytes,n))return;
 for(unsigned i=0;i<n/sizeof(Object);i++)if(valid(data->items[i]))data->items[data->size++]=data->items[i];
}
void receive(uint64_t channel,const char* text){
 if(!data||strncmp(text,"📍 ",5)||time(nullptr)<1700000000)return;
 if(!strcmp(text,query)){
  if(participating==channel&&!replyChannel&&due(cooldown)){
   cursor=0;replyChannel=channel;replyAt=millis()+5000+esp_random()%15000;cooldown=millis()+900000;
  }
  return;
 }
 Object o;
 if(decode(channel,text,o)&&data->merge(o,time(nullptr)))changed();
}
void tick(){
 if(!data)return;
 if(due(scanAt)){
  if(participating&&!meshRadio.channel(participating))participating=0;
  scanAt=millis()+5000;
  if(data->clean(time(nullptr)))changed();
  for(unsigned i=0;i<data->size;)if(!meshRadio.channel(data->items[i].channel)){
   data->items[i]=data->items[--data->size];changed();
  }else i++;
 }
 if(saveAt&&due(saveAt))saveAt=save()?0:millis()+30000;
 if(!replyChannel||!due(replyAt)||!due(nextTx)||meshRadio.busy())return;
 if(replyChannel!=participating||!meshRadio.channel(replyChannel)){replyChannel=0;return;}
 while(cursor<data->size){
  const auto& o=data->items[cursor++];char text[152];
  if(o.channel!=replyChannel||o.expired(time(nullptr))||!encode(o,text))continue;
  if(!meshRadio.sendMessage(text,o.channel))--cursor;
  nextTx=millis()+30000;return;
 }
 replyChannel=0;
}
#endif
static bool transmit(uint64_t channel,const char* text){
#ifndef MM_UI_PREVIEW
 if(time(nullptr)<1700000000||!due(nextTx)||!meshRadio.channel(channel)||!meshRadio.sendMessage(text,channel))return false;
 nextTx=millis()+12000;
#endif
 participating=channel;return true;
}
unsigned waitSeconds(){return due(nextTx)?0:(nextTx-millis()+999)/1000;}
bool request(uint64_t channel){return transmit(channel,query);}
bool publish(Object& o){
 if(!data)return false;
 Object draft=o;
 draft.stamp=time(nullptr);draft.writer=meshRadio.nodeId>>32;
#ifndef MM_UI_PREVIEW
 if(draft.stamp<1700000000)return false;
#endif
 if(draft.id){
  auto old=data->find(o.channel,o.id);
  if(!old||old->kind==Removed||old->version!=o.version||old->writer!=o.writer||old->expired(draft.stamp))return false;
 }else{
  if(data->clean(draft.stamp))changed();
  if(data->size==Capacity)return false;
#ifdef MM_UI_PREVIEW
  uint32_t nonce=data->size+1;
#else
  uint32_t nonce=esp_random();
#endif
  draft.id=(uint64_t(draft.writer)<<32)|nonce;
  if(data->find(o.channel,draft.id))return false;
 }
 draft.version++;
 if(draft.kind==Removed){draft.count=0;memset(draft.p,0,sizeof draft.p);memset(draft.label,0,sizeof draft.label);}
 char text[152];
 if(!encode(draft,text)||!transmit(o.channel,text)||!data->merge(draft,draft.stamp))return false;
 o=draft;changed();return true;
}
#ifndef MM_UI_PREVIEW
String command(String args){
 if(!data)return "ERR map memory";
 if(args.startsWith("{")){
  StaticJsonDocument<512> d;
  if(deserializeJson(d,args)||!d["channel"].is<unsigned>())return "ERR groupmap JSON";
  unsigned index=d["channel"];if(index>=meshRadio.channelCount)return "ERR channel";
  Object o={};o.channel=meshRadio.channelList[index].id;
  if(d["sync"]==true)return request(o.channel)?"OK":"ERR busy";
  if(d.containsKey("id")){
   auto old=data->find(o.channel,strtoull(d["id"]|"",nullptr,16));
   if(!old)return "ERR id";
   o=*old;
  }else{
   if(!d["lat"].is<int>()||!d["lon"].is<int>()||!d["kind"].is<unsigned>()||d["kind"].as<unsigned>()>=Route)return "ERR pin";
   o.kind=d["kind"];o.count=1;o.p[0]={d["lat"],d["lon"]};
  }
  if(d["delete"]==true){if(!o.id)return "ERR id";o.kind=Removed;}
  if(d.containsKey("label")&&strlcpy(o.label,d["label"]|"",sizeof o.label)>LabelBytes)return "ERR label";
  return publish(o)?"OK":"ERR busy, invalid or full";
 }
 unsigned i=args.toInt(),count=0;String result="{\"items\":[";
 for(;i<data->size&&count<4;i++){
  const auto& o=data->items[i];auto c=meshRadio.channel(o.channel);
  if(!c||o.kind==Removed||o.expired(time(nullptr)))continue;
  StaticJsonDocument<1536> d;
  d["id"]=meshRadio.idText(o.id);d["channel"]=c->name;d["author"]=o.writer;d["version"]=o.version;
  d["time"]=o.stamp;d["expires"]=o.stamp+Day;d["kind"]=o.kind;d["label"]=o.label;
  auto pts=d.createNestedArray("points");
  for(int j=0;j<o.count;j++){auto p=pts.createNestedArray();p.add(o.p[j].lat);p.add(o.p[j].lon);}
  if(count++)result+=',';
  serializeJson(d,result);
 }
 return result+"],\"next\":"+String(i<data->size?i:0)+"}";
}
#endif
}
#endif
