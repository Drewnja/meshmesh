#if defined(MM_QEMU) && defined(MM_BOARD_T5)
#include "QemuScreen.h"
#include "QemuUart.h"
#include "App.h"
#include <Arduino.h>
#include <driver/uart.h>
namespace qemuscreen {
namespace {
// UART0: console; UART1: screen, input and virtual radio. No physical GPS.
String line;int pendingKey=0,tx=0,ty=0;char gesture=0;
void send(const void* p,size_t n){qemuuart::write(p,n);}
void poll(){
 if(pendingKey||gesture)return;
 int byte;while((byte=qemuuart::read(false))>=0){
  char c=byte;if(c=='\r')continue;
  if(c!='\n'){if(line.length()<1024)line+=c;else line="";continue;}
  if(line.startsWith("touch ")){char g;int x,y;if(sscanf(line.c_str(),"touch %c %d %d",&g,&x,&y)==3&&strchr("thudlr",g)&&x>=0&&x<960&&y>=0&&y<540){gesture=g;tx=x;ty=y;}}
  else if(line.startsWith("key "))pendingKey=line.substring(4).toInt();
  else if(line.startsWith("text "))uiInsertText(line.substring(5));
  else if(line=="state"){String s=uiStatus();qemuuart::lock();send("MMSJ",4);uint32_t n=s.length();send(&n,4);send(s.c_str(),n);qemuuart::unlock();}
  line="";if(pendingKey||gesture)break; // preserve event order until consumed
 }
}
}
void begin(){qemuuart::begin();line.reserve(1024);}
void frame(const uint8_t* p,uint32_t seq,uint8_t depth){
 // MMSF + little endian seq/u16 width/u16 height/u8 depth/u32 length, followed by (u16 run,u8 value).
 // Two passes avoid a worst-case 1.5 MB temporary buffer.
 uint32_t bytes=0;constexpr size_t N=960*540;
 for(size_t i=0;i<N;){size_t j=i+1;while(j<N&&j-i<65535&&p[j]==p[i])j++;bytes+=3;i=j;}
 qemuuart::lock();
 uint8_t h[17]={'M','M','S','F'};memcpy(h+4,&seq,4);h[8]=192;h[9]=3;h[10]=28;h[11]=2;h[12]=depth;memcpy(h+13,&bytes,4);send(h,sizeof h);
 uint8_t buf[768];size_t used=0;
 for(size_t i=0;i<N;){size_t j=i+1;while(j<N&&j-i<65535&&p[j]==p[i])j++;uint16_t n=j-i;buf[used++]=n;buf[used++]=n>>8;buf[used++]=p[i];i=j;if(used==sizeof buf){send(buf,used);used=0;}}
 if(used)send(buf,used);
 qemuuart::unlock();
}
int key(){poll();int k=pendingKey;pendingKey=0;return k;}
char touch(int& x,int& y){poll();char g=gesture;gesture=0;x=tx;y=ty;return g;}
}
#endif
