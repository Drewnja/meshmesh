#pragma once
#include "NodeBook.h"
#include <memory>
#include <new>

// A consistent snapshot of at most 32 public adverts, never the raw Node
// struct (it may contain a previous path or bytes past the end of a name).
// Page fingerprint avoids re-sending unchanged blocks after a reconnect.
namespace nodebook {
class CatalogPage {
 static constexpr unsigned Width=32,Bytes=106,Header=12;
 std::unique_ptr<uint8_t[]> buffer;
 size_t used=0,offset=0;
 public:
 bool begin(const char* args){
  unsigned first=0;unsigned long long known=0;char extra=0;
  if(sscanf(args,"nodes %u %16llx %c",&first,&known,&extra)!=2||
     first>=Max||first%Width||status().loading)return false;
  buffer.reset(new(std::nothrow) uint8_t[Header+Width*Bytes]());
  if(!buffer)return false;
  unsigned last=slots();offset=0;used=Header;
  uint64_t hash=14695981039346656037ULL;
  for(unsigned i=first;i<first+Width&&i<last;i++){
   const Node* n=at(i);if(!n)continue;
   uint8_t* b=buffer.get()+used;
   memcpy(b,n->key,32);memcpy(b+32,n->name,strnlen(n->name,31));
   memcpy(b+64,&n->lat,4);memcpy(b+68,&n->lon,4);
   memcpy(b+72,&n->seen,4);memcpy(b+76,&n->advert,4);b[80]=n->type;
   unsigned bytes=(n->pathLength&63)*(1+(n->pathLength>>6));
   b[81]=NoPath;
   if(bytes<=sizeof n->path&&(n->pathLength>>6)<3){
    b[81]=n->pathLength;memcpy(b+82,n->path,bytes);
   }
   for(unsigned j=0;j<Bytes;j++){hash^=b[j];hash*=1099511628211ULL;}
   used+=Bytes;
  }
  buffer[0]='N';buffer[1]='9';buffer[2]=first+Width<last;
  buffer[3]=known!=0&&hash==known;memcpy(buffer.get()+4,&hash,8);
  if(buffer[3])used=Header;
  return true;
 }
 const uint8_t* peek(size_t& size)const{size=used-offset;return buffer.get()+offset;}
 void advance(size_t n){offset+=n;}
 bool finished()const{return used==offset;}
};
}
