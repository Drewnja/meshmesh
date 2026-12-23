#ifndef M9_COVERAGE_TEST
#include "M9Coverage.h"
#endif
#if defined(MM_BOARD_M9) && !defined(MM_UI_PREVIEW)
#ifndef M9_COVERAGE_TEST
#include "Hardware.h"
#include "Internet.h"
#include "M9Discovery.h"
#include "Version.h"
#define COVERAGE_DIR "/sd/meshmesh"
#endif
#include <atomic>
#include <stdio.h>
#include <stddef.h>
#include <errno.h>
#include <unistd.h>
#include <sys/stat.h>
#include <math.h>
#include <time.h>
#include <string.h>
namespace coverage {
namespace {
#include "M9CoverageLog.inc"
using namespace logdata;
Report status;
uint32_t active=0,nonce=0;
Sample* queue=nullptr;
uint8_t used=0;
bool lost=false,cancelling=false;
uint32_t pending=0,damaged=0,lastCrc=0,waitStarted=0;
char* payload=nullptr;
std::atomic<int> result{0};
void path(char* out,uint32_t trip,bool cursor=false){
 snprintf(out,128,COVERAGE_DIR "/mct-%08lx.%s",(unsigned long)trip,cursor?"ack":"dat");
}
void release(){free(payload);payload=nullptr;pending=0;}
void finish(State state){status.state=state;release();}
void drain(){
 if(!used)return;
 char name[128];path(name,active);
 // Overwrite a short trailing record left by power loss or a full card.
 FILE* f=fopen(name,"r+b");
 if(!f)lost=true;
 else{
  long end=fseek(f,0,SEEK_END)?-1:ftell(f);
  bool written=end>=0&&!fseek(f,end-end%sizeof(Sample),SEEK_SET)&&fwrite(queue,sizeof(Sample),used,f)==used;
  if(!commit(f)||!written)lost=true;
 }
 used=0;
}
bool prepare(){
 char name[128];path(name,status.trip);
 FILE* f=fopen(name,"rb");if(!f)return false;
 Sample p{};pending=damaged=0;strcpy(payload,"{\"samples\":[");
 size_t n=strlen(payload);bool ok=true;
 while(status.sent+pending<status.total&&pending<Batch){
  p=Sample{};
  if(!readAt(f,status.sent+pending,status.trip,p)){
   if(ferror(f)||feof(f)||p.trip!=status.trip||p.magic!=Magic){ok=false;break;}
   if(pending>damaged)break; // publish the valid prefix first
   pending++;damaged++;continue;
  }
  if(pending>damaged)payload[n++]=',';
  if(!format(p,payload+n,512)){ok=false;break;}
  n+=strlen(payload+n);lastCrc=p.crc;pending++;
 }
 fclose(f);strcpy(payload+n,"]}");return ok&&pending>damaged;
}
}
const Report& report(){return status;}
bool recording(){return active!=0;}
bool failed(){return lost;}
bool forget(uint32_t trip){
 if(!trip||active||status.busy()||!hardware.sdOk)return false;
 char file[128];
 for(int i=0;i<2;i++){
  path(file,trip,i==0);
  if(unlink(file)&&errno!=ENOENT)return false;
 }
 if(status.trip==trip)status=Report{};
 return true;
}
bool begin(uint32_t trip){
 if(!trip||active||status.busy()||!hardware.sdOk)return false;
 char file[128];path(file,trip);
 if(mkdir(COVERAGE_DIR,0755)&&errno!=EEXIST)return false;
 struct stat st{};
 if(!stat(file,&st)){
  if(st.st_size<0)return false;
  if(st.st_size>=off_t(sizeof(Sample))){
   FILE* old=fopen(file,"rb");if(!old)return false;
   Sample tail{};
   bool ok=readAt(old,0,trip,tail);
   fclose(old);if(!ok)return false;
  }
 }else if(errno!=ENOENT)return false;
 queue=(Sample*)ps_malloc(32*sizeof(Sample));if(!queue)return false;
 FILE* f=fopen(file,"ab");
 if(!f||!commit(f)){free(queue);queue=nullptr;return false;}
 active=trip;nonce=esp_random();used=0;lost=false;status=Report{};
 m9discovery::start();return true;
}
void sample(uint32_t utc,int32_t lat,int32_t lon,const uint8_t* key,int8_t snr,int8_t rssi){
 if(!active)return;
 if(used==32){lost=true;return;}
 Sample p{};p.magic=Magic;p.trip=active;p.nonce=nonce++;p.utc=utc;p.lat=lat;p.lon=lon;
 if(key){p.success=1;memcpy(p.key,key,32);p.rssi=rssi;p.snr=snr;}
 p.crc=checksum(&p,offsetof(Sample,crc));
 if(!valid(p,active)){lost=true;return;}
 queue[used++]=p;
}
void flush(){drain();}
void stop(){
 if(!active)return;
 m9discovery::stop();drain();active=0;free(queue);queue=nullptr;
}
void inspect(uint32_t trip){
 if(status.busy())return;
 status=Report{};status.trip=trip;
 if(active){status.state=State::Recording;return;}
 if(!hardware.sdOk){status.state=State::Storage;return;}
 char name[128];path(name,trip);
 FILE* f=fopen(name,"rb");
 if(!f){status.state=errno==ENOENT?State::Empty:State::Storage;return;}
 status.state=State::Storage;
 if(!fseek(f,0,SEEK_END)){
  long bytes=ftell(f);
  if(bytes>=0){
   status.total=bytes/sizeof(Sample);
   path(name,trip,true);FILE* mark=fopen(name,"rb");
   if(mark||errno==ENOENT){
    status.sent=resume(f,mark,trip,status.total,status.skipped);
    if(mark)fclose(mark);
    status.state=!status.total?State::Empty:status.sent==status.total?State::Sent:State::Ready;
    if(bytes%sizeof(Sample)&&status.state!=State::Ready)status.state=State::Storage;
   }
  }
 }
 fclose(f);
}
void publish(){
 if(status.state!=State::Ready||!status.total||active)return;
 if(!internet.online()){status.state=State::Offline;return;}
 if(time(nullptr)<1735689600){status.state=State::Clock;return;}
 payload=(char*)ps_malloc(Batch*513+20);
 if(!payload){status.state=State::Storage;return;}
 status.state=State::Waiting;waitStarted=millis();cancelling=false;
}
void cancel(){
 if(status.state==State::Waiting)finish(State::Cancelled);
 else if(status.state==State::Sending)cancelling=true; // an in-flight POST cannot be recalled
}
void completed(int code,bool accepted){
 result.store(accepted?200:code==200?-1000:code?code:-1);
}
void tick(){
 if(active){
  m9discovery::tick();
  // Group replies from a single round into one sync. stop() drains even a partial round.
  if(!m9discovery::pending()||used==32)drain();
 }
 if(status.state==State::Sending){
  int code=result.exchange(0);if(!code)return;
  status.http=code==-1000?200:code;
  if(code!=200){finish(code==-1000||code>0?State::Rejected:State::Network);return;}
  char name[128];path(name,status.trip,true);
  status.sent+=pending;status.skipped+=damaged;pending=0;
  if(!checkpoint(name,status.trip,status.sent,lastCrc,status.skipped)){finish(State::Storage);return;}
  if(status.sent==status.total){finish(State::Sent);inspect(status.trip);return;}
  if(cancelling){finish(State::Cancelled);return;}
  status.state=State::Waiting;waitStarted=millis();return;
 }
 if(status.state!=State::Waiting)return;
 if(!internet.online()){finish(State::Offline);return;}
 if(millis()-waitStarted>30000){finish(State::Network);return;}
 if(!pending&&!prepare()){finish(State::Storage);return;}
 if(internet.sendCoverage(payload))status.state=State::Sending;
}
}
#endif
