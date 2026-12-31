// M9 diagnostics. Included in namespace remote after the common request helpers.
ManualTrace manualTrace;
Discovery discovery;
namespace {
struct DiscoveryRequest {uint64_t id=0;uint32_t tag=0,expires=0;};
DiscoveryRequest recentDiscoveries[8];
uint8_t nextDiscovery=0;

// A retry is a new packet. Keep the tags of every attempt of this request so
// that a delayed reply can still win, but never complete the next request.
bool sendTraceTry(ManualTrace& t){
 if(!ready()||netfind::running()||t.tries>=Attempts)return false;
 uint32_t tag;
 coreRandom.random(reinterpret_cast<uint8_t*>(&tag),sizeof tag);
 while(!tag||t.match(tag)>=0)++tag;
 auto* packet=core()->createTrace(tag,0,t.size==4?2:t.size-1);
 if(!packet)return false;
 uint8_t bytes=t.hops*t.size;
 // TRACE accumulates one byte of SNR per repeater, so the last frame is the largest.
 uint32_t air=coreRadio.getEstAirtimeFor(2+packet->payload_len+bytes+t.hops);
 int before=corePool.getOutboundTotal();
 core()->sendDirect(packet,t.hashes,bytes);
 if(!arm(t.tx,t.due,before,attemptMs(t.hops,false,air)*(t.tries+1==Attempts?2:1)))return false;
 t.tags[t.tries++]=tag;
 t.state=Waiting;
 meshRadio.dirty=true;
 return true;
}

bool acceptTrace(ManualTrace& t,const mesh::Packet* packet,uint32_t tag,uint8_t flags,
                 const uint8_t* snrs,const uint8_t* hashes,uint8_t bytes){
 if(t.state!=Waiting||flags>2||(1u<<flags)!=t.size||bytes!=t.hops*t.size||packet->path_len!=t.hops)return false;
 int attempt=t.match(tag);
 uint32_t now=millis();
 if(attempt<0||(t.tx.queued&&attempt==t.tries-1)||int32_t(now-t.due)>=0||memcmp(hashes,t.hashes,bytes))return false;
 cancelQueued(t.tx);
 memcpy(t.snr,snrs,t.hops);
 t.snr[t.hops]=int8_t(packet->getSNR()*4);
 t.elapsed=now-t.started[attempt];
 t.state=Done;
 meshRadio.dirty=true;
 return true;
}

// The return trip skips the turning point. Preserve every byte of the saved
// route. A three-byte normal path cannot be expressed as a MeshCore TRACE.
bool tracePath(const ContactInfo& c,ManualTrace& t){
 bool known=c.out_path_len!=OUT_PATH_UNKNOWN;
 if(known&&!mesh::Packet::isValidPathLen(c.out_path_len))return false;
 unsigned count=known?c.out_path_len&63:0;
 unsigned size=known?(c.out_path_len>>6)+1:1;
 if(!count&&size==3)size=4; // only the target: its full key is known
 bool repeater=c.type==ADV_TYPE_REPEATER;
 unsigned leg=count+repeater;
 if(!leg||leg>TraceChainMax||size==3)return false;
 t.size=size;t.hops=2*leg-1;
 if(count)memcpy(t.hashes,c.out_path,count*size);
 if(repeater)memcpy(t.hashes+count*size,c.id.pub_key,size);
 for(unsigned i=leg;i<t.hops;i++)memcpy(t.hashes+i*size,t.hashes+(t.hops-1-i)*size,size);
 return true;
}

bool sendDiscoveryTry(Discovery& d){
 auto* contact=contactOf(d.id);
 if(!contact||!ready()||netfind::running()||d.tries>=Attempts)return false;
 uint32_t tag=0,timeout=0;
 int before=corePool.getOutboundTotal();
 if(sendPathDiscovery(core(),*contact,tag,timeout)==MSG_SEND_FAILED)return false;
 if(!arm(d.tx,d.due,before,attemptMs(0,true,coreRadio.getEstAirtimeFor(64))*(d.tries+1==Attempts?2:1)))return false;
 d.tags[d.tries++]=tag;
 d.state=Waiting;
 // Consume duplicate and late PATH replies before they replace the saved route.
 recentDiscoveries[nextDiscovery]={d.id,tag,d.due+60000};
 nextDiscovery=(nextDiscovery+1)%8;
 meshRadio.dirty=true;
 return true;
}

template<class T> void retryProbe(T& probe,uint32_t now,bool (*send)(T&)){
 if(probe.state!=Waiting||int32_t(now-probe.due)<0)return;
 if(probe.tx.queued)cancelQueued(probe.tx);
 else if(probe.tries<Attempts&&send(probe))return;
 probe.state=Silent;meshRadio.dirty=true;
}
}

bool traceRoute(const uint8_t* hashes,uint8_t hops,uint8_t size){
 if(!hashes||!hops||hops>2*TraceChainMax-1||(size!=1&&size!=2&&size!=4)||manualTrace.state==Waiting)return false;
 ManualTrace next;
 next.hops=hops;next.size=size;
 memcpy(next.hashes,hashes,hops*size);
 if(!sendTraceTry(next))return false;
 manualTrace=next;
 return true;
}

bool traceable(uint64_t id){
 auto* c=contactOf(id);
 ManualTrace next;
 return c&&tracePath(*c,next);
}
bool traceTo(uint64_t id){
 auto* c=contactOf(id);
 Trace next;
 if(!c||trace.state==Waiting||!tracePath(*c,next)||!sendTraceTry(next))return false;
 next.id=id;trace=next;
 return true;
}

bool discoverPath(uint64_t id){
 auto* session=find(id);
 if(discovery.state==Waiting||(session&&pending(*session)))return false;
 Discovery next;
 next.id=id;
 if(!sendDiscoveryTry(next))return false;
 discovery=next;
 return true;
}

bool onDiscovery(const ContactInfo& contact,const uint8_t* inPath,uint8_t inLen,const uint8_t* outPath,uint8_t outLen,
                 uint8_t extraType,const uint8_t* extra,uint8_t extraLen){
 if(extraType!=PAYLOAD_TYPE_RESPONSE||extraLen<=4)return false;
 uint32_t tag;
 memcpy(&tag,extra,sizeof tag);
 uint64_t id=aliasOf(contact.id.pub_key);
 uint32_t now=millis();
 for(const auto& request:recentDiscoveries){
  if(request.id!=id||request.tag!=tag||int32_t(now-request.expires)>=0)continue;
  int attempt=discovery.match(tag);
  if(discovery.state==Waiting&&discovery.id==id&&attempt>=0&&!(discovery.tx.queued&&attempt==discovery.tries-1)&&
     int32_t(now-discovery.due)<0&&
     mesh::Packet::isValidPathLen(inLen)&&mesh::Packet::isValidPathLen(outLen)){
   cancelQueued(discovery.tx);
   discovery.outbound.length=mesh::Packet::copyPath(discovery.outbound.hashes,outPath,outLen);
   discovery.inbound.length=mesh::Packet::copyPath(discovery.inbound.hashes,inPath,inLen);
   discovery.state=Done;
   meshRadio.dirty=true;
  }
  return true;
 }
 return false;
}

static void traceTick(uint32_t now){
 retryProbe<ManualTrace>(trace,now,sendTraceTry);
 retryProbe(manualTrace,now,sendTraceTry);
 retryProbe(discovery,now,sendDiscoveryTry);
}
