// M9 diagnostics. Included in namespace remote after the common request helpers.
ManualTrace manualTrace;
Discovery discovery;
namespace {
struct DiscoveryRequest {uint64_t id=0;uint32_t tag=0,expires=0;};
DiscoveryRequest recentDiscoveries[8];
uint8_t nextDiscovery=0;
}

bool traceRoute(const uint8_t* hashes,uint8_t hops,uint8_t size){
 if(!hashes||!hops||hops>2*TraceChainMax-1||(size!=1&&size!=2&&size!=4)||
    !ready()||netfind::running()||meshRadio.busy()||manualTrace.state==Waiting)return false;
 uint32_t tag;
 coreRandom.random(reinterpret_cast<uint8_t*>(&tag),sizeof tag);
 uint8_t flags=size==4?2:size-1;
 auto* packet=core()->createTrace(tag,0,flags);
 if(!packet)return false;
 uint8_t bytes=hops*size;
 // TRACE accumulates one byte of SNR per repeater, so the final frame is the largest.
 uint32_t air=coreRadio.getEstAirtimeFor(2+packet->payload_len+bytes+hops);
 core()->sendDirect(packet,hashes,bytes);
 manualTrace=ManualTrace();
 manualTrace.state=Waiting;
 manualTrace.tag=tag;
 manualTrace.hops=hops;
 manualTrace.size=size;
 manualTrace.started=millis();
 manualTrace.due=manualTrace.started+RemoteAccess::directTimeout(air,hops)+3000;
 memcpy(manualTrace.hashes,hashes,bytes);
 meshRadio.dirty=true;
 return true;
}

static bool onManualTrace(const mesh::Packet* packet,uint32_t tag,uint8_t flags,const uint8_t* snrs,const uint8_t* hashes,uint8_t bytes){
 auto& trace=manualTrace;
 if(trace.state!=Waiting||tag!=trace.tag)return false;
 if(int32_t(millis()-trace.due)>=0||flags>2||(1u<<flags)!=trace.size||
    bytes!=trace.hops*trace.size||packet->path_len!=trace.hops||memcmp(hashes,trace.hashes,bytes))return false;
 memcpy(trace.snr,snrs,trace.hops);
 trace.snr[trace.hops]=int8_t(packet->getSNR()*4);
 trace.elapsed=millis()-trace.started;
 trace.state=Done;
 meshRadio.dirty=true;
 return true;
}

bool discoverPath(uint64_t id){
 auto* contact=contactOf(id);
 if(!contact||!ready()||netfind::running()||meshRadio.busy()||discovery.state==Waiting)return false;
 uint32_t tag=0,timeout=0;
 if(sendPathDiscovery(core(),*contact,tag,timeout)==MSG_SEND_FAILED)return false;
 discovery=Discovery();
 discovery.id=id;
 discovery.tag=tag;
 discovery.state=Waiting;
 discovery.due=millis()+timeout+3000;
 // Consume duplicate and late PATH responses before BaseChatMesh can replace the saved route.
 recentDiscoveries[nextDiscovery]={id,tag,discovery.due+60000};
 nextDiscovery=(nextDiscovery+1)%8;
 meshRadio.dirty=true;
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
  if(discovery.state==Waiting&&discovery.id==id&&discovery.tag==tag&&int32_t(now-discovery.due)<0&&
     mesh::Packet::isValidPathLen(inLen)&&mesh::Packet::isValidPathLen(outLen)){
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
 if(manualTrace.state==Waiting&&int32_t(now-manualTrace.due)>=0){manualTrace.state=Silent;meshRadio.dirty=true;}
 if(discovery.state==Waiting&&int32_t(now-discovery.due)>=0){discovery.state=Silent;meshRadio.dirty=true;}
}
