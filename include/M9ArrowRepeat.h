#pragma once
#include <stdint.h>

// Accept a held arrow only with an uninterrupted signal for that exact key.
// A latched event, a single pulse or just silence on I2C must not start a glide.
struct M9ArrowRepeat {
 uint32_t started=0,edge=0,next=0,repeats=0;
 uint8_t arrow=0;
 void cancel(){arrow=0;}
 void press(uint8_t key,uint32_t now,uint32_t generation,bool active){
  cancel();
  if(!active||key<0xb4||key>0xb7)return;
  started=now;edge=generation;next=now+400;arrow=key;
 }
 uint8_t poll(uint32_t now,uint32_t generation,bool active){
  if(!arrow)return 0;
  if(!active||generation!=edge||now-started>=15000){cancel();return 0;}
  if(int32_t(now-next)<0)return 0;
  // No catch-up bursts after a slow SD operation.
  next=now+(now-started<1250?145:now-started<2500?95:65);
  ++repeats;return arrow;
 }
};
