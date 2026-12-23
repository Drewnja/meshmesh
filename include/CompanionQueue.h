#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>
// Messages waiting for a companion app (src/Companion.inc), kept over a restart. Stock MeshCore holds the same
// queue in RAM only. Plain C++ without Arduino: tests/companion_host checks it on the computer.
//
// The file is a log of records: a header, a record per waiting frame and a mark per frame taken since. A message
// taken by a linked app within a moment never reaches the file (the owner calls flush() with a delay).
namespace companion {
// Where the log lives. begin(false) starts a new file which replaces the old one only in end(true).
struct QueueStore {
 virtual ~QueueStore(){}
 virtual size_t load(size_t offset,void* out,size_t size)=0; // bytes read
 virtual bool begin(bool append)=0;
 virtual bool write(const void* data,size_t size)=0;
 virtual bool end(bool commit)=0;
};
class Queue {
 public:
 static constexpr unsigned Max=256,MaxMirror=128,FrameBytes=176;
 static constexpr size_t LogLimit=96*1024;
 // Mirror: only for an app that recognises repeats: this node's own messages, copies of the history.
 // Volatile: never stored.
 enum Flag:uint8_t {Mirror=1,Volatile=2,Channel=4};
 struct Entry {
  uint64_t channel;            // the channel ID: its index may change while the frame waits
  uint32_t seq;
  uint8_t flags,length;
  bool saved,offered;          // offered: sent, but the app has not asked for the next one yet
  uint8_t data[FrameBytes];
 };
 private:
 enum Kind:uint8_t {Header='H',Frame='F',Taken='T'};
 struct Record {uint8_t kind,flags,length,version;uint32_t seq;uint64_t id;}; // then the frame, then the sum
 static_assert(sizeof(Record)==16,"queue record");
 static constexpr uint8_t Version=1;
 Entry entries[Max];
 uint8_t order[Max];           // entries from the oldest one; the rest are free
 unsigned used=0,unsaved=0; // avoid walking the entire PSRAM queue on each idle loop
 uint32_t taken[Max];unsigned takenCount=0; // stored frames gone since the last flush
 uint32_t nextSeq=1;uint64_t owner=0;
 size_t logBytes=0;bool rewrite=true,headerDirty=false;
 static uint32_t sum(uint32_t h,const void* data,size_t n){auto* p=(const uint8_t*)data;while(n--){h^=*p++;h*=16777619u;}return h;}
 bool put(QueueStore& s,uint8_t kind,uint8_t flags,uint32_t seq,uint64_t id,const uint8_t* data=nullptr,uint8_t length=0){
  Record r{kind,flags,length,Version,seq,id};uint32_t h=sum(sum(2166136261u,&r,sizeof(r)),data,length);
  if(!s.write(&r,sizeof(r))||(length&&!s.write(data,length))||!s.write(&h,sizeof(h)))return false;
  logBytes+=sizeof(r)+length+sizeof(h);return true;
 }
 int find(uint32_t seq) const{for(unsigned i=0;i<used;i++)if(at(i).seq==seq)return i;return -1;}
 void erase(unsigned i){
  uint8_t free=order[i];memmove(order+i,order+i+1,used-i-1);order[--used]=free;
 }
 Entry& slot(unsigned i){return entries[order[i]];}
 public:
 bool backfilled=false;        // the one-time copy of the history was made (Companion.inc)
 Queue(){for(unsigned i=0;i<Max;i++)order[i]=i;}
 unsigned size() const{return used;}
 const Entry& at(unsigned i) const{return entries[order[i]];}
 void remove(unsigned i){
  if(i>=used)return;Entry& e=slot(i);
  if(e.saved){if(takenCount<Max)taken[takenCount++]=e.seq;else rewrite=true;}
  else if(!(e.flags&Volatile))--unsaved;
  erase(i);
 }
 // A full queue drops a mirrored message, else the oldest channel message, else the oldest.
 void push(const uint8_t* data,size_t length,uint8_t flags,uint64_t channel=0){
  if(!length||length>FrameBytes)return;
  int mirror=-1,firstChannel=-1;unsigned mirrors=0;
  for(unsigned i=0;i<used;i++){uint8_t f=at(i).flags;if(f&Mirror){mirrors++;if(mirror<0)mirror=i;}else if((f&Channel)&&firstChannel<0)firstChannel=i;}
  if((flags&Mirror)&&mirrors>=MaxMirror)remove(mirror);
  else if(used==Max)remove(mirror>=0?mirror:firstChannel>=0?firstChannel:0);
  if(!(flags&Volatile))++unsaved;
  Entry& e=entries[order[used++]];e.channel=channel;e.seq=nextSeq++;e.flags=flags;e.length=uint8_t(length);e.saved=e.offered=false;memcpy(e.data,data,length);
 }
 // The oldest frame for this app; -1: none.
 int first(bool mirrors) const{for(unsigned i=0;i<used;i++)if(mirrors||!(at(i).flags&Mirror))return i;return -1;}
 void offer(unsigned i){if(i<used)slot(i).offered=true;}
 void confirm(){for(unsigned i=0;i<used;)if(at(i).offered)remove(i);else i++;}  // the app has them
 void release(){for(unsigned i=0;i<used;i++)slot(i).offered=false;}             // the link went before that
 void setBackfilled(bool on){if(backfilled!=on){backfilled=on;headerDirty=true;}}

 // Reads the log of this node. A damaged tail (a reset while writing) ends it; the next flush writes it anew.
 void load(QueueStore& s,uint64_t node){
  owner=node;used=unsaved=takenCount=0;logBytes=0;rewrite=true;headerDirty=false;backfilled=false;nextSeq=1;
  for(unsigned i=0;i<Max;i++)order[i]=i;
  size_t offset=0;bool valid=false,clean=true;
  for(;;){
   Record r;uint8_t data[FrameBytes];uint32_t h=0;size_t n=s.load(offset,&r,sizeof(r));
   if(!n)break;
   if(n!=sizeof(r)||r.version!=Version||r.length>FrameBytes||(r.length&&s.load(offset+sizeof(r),data,r.length)!=r.length)||
      s.load(offset+sizeof(r)+r.length,&h,sizeof(h))!=sizeof(h)||h!=sum(sum(2166136261u,&r,sizeof(r)),data,r.length)){clean=false;break;}
   offset+=sizeof(r)+r.length+sizeof(h);
   if(r.kind==Header){if(r.id!=node){headerDirty=backfilled=true;clean=false;break;}valid=true;backfilled=r.flags&1;continue;} // another node key: not ours
   if(!valid){clean=false;break;}
   if(r.seq>=nextSeq)nextSeq=r.seq+1;
   if(r.kind==Taken){int i=find(r.seq);if(i>=0){erase(i);}}
   else if(r.kind==Frame&&r.length){
    if(used==Max){erase(0);clean=false;}
    Entry& e=entries[order[used++]];e.channel=r.id;e.seq=r.seq;e.flags=r.flags;e.length=r.length;e.saved=true;e.offered=false;memcpy(e.data,data,r.length);
   }
  }
  logBytes=offset;rewrite=!valid||!clean;
 }
 bool dirty() const{return takenCount||headerDirty||unsaved;}
 // Stores the changes; false: not stored, they stay for the next try.
 bool flush(QueueStore& s){
  if(!dirty())return true;
  bool any=false;for(unsigned i=0;i<used;i++)if(!(at(i).flags&Volatile))any=true;
  // Without waiting frames only the header remains; a long log is written anew as well.
  bool whole=rewrite||headerDirty||!any||logBytes>LogLimit;size_t before=logBytes;
  if(!s.begin(!whole))return false;
  bool ok=true;
  if(whole){logBytes=0;ok=put(s,Header,backfilled?1:0,0,owner);}
  else for(unsigned i=0;ok&&i<takenCount;i++)ok=put(s,Taken,0,taken[i],0);
  for(unsigned i=0;ok&&i<used;i++){const Entry& e=at(i);if((e.flags&Volatile)||(e.saved&&!whole))continue;ok=put(s,Frame,e.flags,e.seq,e.channel,e.data,e.length);}
  if(!s.end(ok))ok=false;
  if(!ok){if(!whole)rewrite=true;logBytes=before;return false;} // the tail may be torn
  for(unsigned i=0;i<used;i++)if(!(at(i).flags&Volatile))slot(i).saved=true;
  unsaved=takenCount=0;rewrite=headerDirty=false;return true;
 }
};
}
