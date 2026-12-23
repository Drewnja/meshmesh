#pragma once
#include <Arduino.h>
#include <memory>
#include <new>

// Companion extension on an authenticated M9DM1 connection. A client pulls
// one fragment at a time, leaving the ordinary companion queue independent.
// 7c 'M' '9' transfer[4] sequence[4] [archive arguments on sequence zero]
// Response echoes this header followed by more(0), last(1) or error(2).
namespace companion {
template<class Reply> class ArchiveLink {
 std::unique_ptr<Reply> reader;
 uint8_t transfer[4]={};
 uint32_t expected=0,last=0;
 public:
 void cancel(){reader.reset();}
 void tick(uint32_t now){if(reader&&uint32_t(now-last)>=15000)cancel();}
 size_t fragment(const uint8_t* in,size_t length,uint8_t* out,size_t capacity,uint32_t now){
  if(length<11||capacity<13||memcmp(in,"\x7cM9",3))return 0;
  tick(now);
  memcpy(out,in,11);out[11]=2;
  uint32_t seq=0;memcpy(&seq,in+7,4);
  if(!seq){
   cancel();
   if(length<=11||length>59)return 12;
   char args[49]={};memcpy(args,in+11,length-11);
   if(strlen(args)!=length-11)return 12;
   reader.reset(new(std::nothrow) Reply);
   if(!reader||!reader->begin(String(args))){cancel();return 12;}
   memcpy(transfer,in+3,4);expected=0;
  }else if(length!=11)return 12;
  if(!reader||seq!=expected||memcmp(transfer,in+3,4))return 12;
  size_t available=0;const uint8_t* bytes=reader->peek(available);
  if(!reader->okay()||!available||!bytes){cancel();return 12;}
  size_t n=available<capacity-12?available:capacity-12;
  memcpy(out+12,bytes,n);reader->advance(n);
  last=now;expected++;
  out[11]=reader->finished()?1:0;
  if(out[11])cancel();
  return 12+n;
 }
};
}
