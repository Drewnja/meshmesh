#if defined(MM_QEMU)
#include "QemuUart.h"
#include <freertos/semphr.h>
#include <driver/uart.h>
namespace qemuuart {
namespace {
SemaphoreHandle_t mutex=nullptr;
uint8_t radio[4096],screen[4096],frame[266];
unsigned rh=0,rt=0,sh=0,st=0,used=0;uint32_t last=0;
uint16_t crc(const uint8_t* b,unsigned n){uint16_t c=0xffff;while(n--){c^=uint16_t(*b++)<<8;for(int i=0;i<8;i++)c=c&0x8000?(c<<1)^0x1021:c<<1;}return c;}
void put(bool r,uint8_t b){auto& h=r?rh:sh;auto& t=r?rt:st;auto* q=r?radio:screen;if(h-t<4096)q[h++%4096]=b;}
void pump(){
 if(used&&millis()-last>1000){for(unsigned i=0;i<used;i++)put(false,frame[i]);used=0;}
 while(Serial1.available()){
  uint8_t b=Serial1.read();last=millis();
  if(!used){if(b=='M')frame[used++]=b;else put(false,b);continue;}
  if(used==1&&b!='R'){put(false,'M');used=0;if(b=='M')frame[used++]=b;else put(false,b);continue;}
  frame[used++]=b;if(used==3&&b!=3){for(unsigned i=0;i<used;i++)put(false,frame[i]);used=0;continue;}if(used<5)continue;
  unsigned n=frame[3]|unsigned(frame[4])<<8;if(n>259){for(unsigned i=0;i<used;i++)put(false,frame[i]);used=0;continue;}
  if(used<n+7)continue;
  if(crc(frame+2,n+3)==(frame[n+5]|uint16_t(frame[n+6])<<8))for(unsigned i=0;i<used;i++)put(true,frame[i]);
  else for(unsigned i=0;i<used;i++)put(false,frame[i]);
  used=0;
 }
}
}
void begin(){if(mutex)return;mutex=xSemaphoreCreateMutex();Serial1.setRxBufferSize(8192);Serial1.begin(4000000,SERIAL_8N1,44,43);}
void lock(){begin();xSemaphoreTake(mutex,portMAX_DELAY);}
void unlock(){xSemaphoreGive(mutex);}
void write(const void* p,size_t n){uart_write_bytes(UART_NUM_1,(const char*)p,n);}
int read(bool r){pump();auto& h=r?rh:sh;auto& t=r?rt:st;return h==t?-1:(r?radio:screen)[t++%4096];}
}
#endif
