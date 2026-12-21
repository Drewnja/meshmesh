#pragma once
#include "Board.h"
#if defined(MM_BOARD_M9)
#include "M9Files.h"
namespace m9share {
bool usbReady();
String usb(String body);
// Session lives only in RAM. The UI is the only place that can open one.
struct Session {
 bool active=false;
 uint32_t last=0,revision=0;
 void stop(){active=false;m9files::cancel();}
 void start(){last=millis();active=true;}
 bool enabled(){
  if(active&&uint32_t(millis()-last)>=900000UL)stop();
  return active;
 }
};
inline Session& session(){static Session instance;return instance;}
}
#endif
