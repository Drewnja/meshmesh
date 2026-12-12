// Instant virtual panel. Physical FastEPD is compiled only in the other branch.
#include "QemuScreen.h"
#include <Arduino.h>
#include <esp_heap_caps.h>
namespace paper {
namespace { bool ok=false;uint32_t tag=0;Stats st{};uint8_t* panel=nullptr; }
bool begin(){panel=(uint8_t*)heap_caps_malloc(Width*Height,MALLOC_CAP_SPIRAM);return ok=panel!=nullptr;}
bool ready(){return ok;}
void show(const uint8_t* gray,int w,int h,Hint hint,uint32_t seq){
 if(!ok||!gray||w!=Width||h!=Height)return;
 uint32_t start=millis();bool g=hint==Hint::Gray||(hint==Hint::Auto&&paperframe::needsGray(gray,w,h));
 qemuscreen::frame(gray,seq,8);
 paperframe::preview(gray,w,h,g?paperframe::Depth::Gray4:paperframe::Depth::Mono,panel);
 qemuscreen::frame(panel,seq,g?4:1);
 tag=seq;st.frames++;if(g)st.fullGray++;else st.fullMono++;st.lastMs=millis()-start;
}
void show(const uint16_t*,int,int){} // the T5 compositor uses the gray overload
void clear(){}
void sleep(){ok=false;}
bool idle(){return true;}
uint32_t shown(){return tag;}
const char* model(){return "QEMU UART1 instant panel";}
Stats stats(){return st;}
}
