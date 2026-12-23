#pragma once
// Wi-Fi speed test of the M9: HTTPS download from a public server or HTTP from tools/m9_speed.py on a local PC.
// The measurement runs in the "internet" worker task (Internet.cpp, core 0); the loop only reads report().
// Everything in this header is plain C++: tests/m9speed_host/run.sh drives it with scripted sockets and a clock.
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <atomic>
namespace speed {
constexpr unsigned MaxStreams=4,BucketMs=250,Buckets=40;
constexpr uint32_t DurationMs=BucketMs*Buckets;        // 10 s of data at most
constexpr uint32_t InternetBytes=25000000,LanBytes=40000000; // and this much traffic
constexpr uint32_t SilenceMs=4000;                     // no byte on any connection
constexpr uint32_t MinBytes=64*1024,MinMs=300;         // less than this says nothing about the speed
constexpr uint16_t LanPort=8765;                       // tools/m9_speed.py
enum class State:uint8_t{Idle,Waiting,Connecting,Downloading,Done,Failed,Cancelled};
enum class Fault:uint8_t{None,Offline,Busy,Clock,Memory,Dns,Connect,Certificate,Tls,Http,Stalled,Closed,Short,Cancelled};

// Payload bytes by quarters of a second, counted from the first payload byte.
struct Meter{
 bool running=false;uint32_t started=0,total=0,elapsed=0;uint32_t bucket[Buckets]={};
 void add(uint32_t now,uint32_t bytes){
  if(!running){running=true;started=now;}
  total+=bytes;unsigned i=(now-started)/BucketMs;bucket[i<Buckets?i:Buckets-1]+=bytes;
 }
 void at(uint32_t now){if(running){uint32_t ms=now-started;elapsed=ms<DurationMs?ms:DurationMs;}}
 unsigned full()const{return elapsed/BucketMs;}          // completed quarters
 // One bit per millisecond is one kbit/s.
 uint32_t average()const{return elapsed?uint32_t(uint64_t(total)*8/elapsed):0;}
 // Mean of up to four completed quarters that end before "end".
 uint32_t window(unsigned end)const{
  unsigned from=end>4?end-4:0;uint64_t sum=0;for(unsigned i=from;i<end;i++)sum+=bucket[i];
  return end>from?uint32_t(sum*8/((end-from)*BucketMs)):0;
 }
 uint32_t current()const{return full()?window(full()):average();}
 uint32_t peak()const{uint32_t best=0;for(unsigned i=4;i<=full();i++){uint32_t v=window(i);if(v>best)best=v;}return best>average()?best:average();}
};
// Status line and headers of one answer. Redirects are not followed: only 200 is measured.
struct Reply{
 bool done=false,bad=false,sized=false;int code=0;uint32_t left=0;unsigned seen=0,length=0;char line[40];
 // Returns how many bytes belong to the head; the rest of the buffer is the body.
 size_t feed(const uint8_t* data,size_t n){
  for(size_t i=0;i<n;i++){
   if(++seen>8192){bad=true;return i;}
   char c=char(data[i]);
   if(c!='\n'){if(length<sizeof line-1)line[length++]=c;continue;}
   if(length&&line[length-1]=='\r')length--;
   line[length]=0;
   if(!code){
    if(length<12||strncmp(line,"HTTP/1.",7)||line[8]!=' '){bad=true;return i+1;}
    for(int k=9;k<12;k++){if(line[k]<'0'||line[k]>'9'){bad=true;return i+1;}code=code*10+line[k]-'0';}
    if(code<100){bad=true;return i+1;}
   }else if(!length){done=true;return i+1;}
   else header();
   length=0;
  }
  return n;
 }
 private:
 void header(){
  static const char name[]="content-length:";unsigned i=0;
  for(;name[i];i++)if((line[i]>='A'&&line[i]<='Z'?line[i]+32:line[i])!=name[i])return;
  while(line[i]==' ')i++;
  uint64_t v=0;if(!line[i])return;
  for(;line[i];i++){if(line[i]<'0'||line[i]>'9')return;v=v*10+(line[i]-'0');if(v>UINT32_MAX)v=UINT32_MAX;}
  sized=true;left=uint32_t(v);
 }
};
struct Report{
 State state=State::Idle;Fault fault=Fault::None;
 bool lan=false,stopping=false;uint8_t server=0,streams=0; // connections used
 int code=0;          // HTTP status or the TLS library's error
 uint32_t responseMs=0,limit=0,revision=0;int8_t rssi=0;
 Meter meter;
 bool active()const{return state==State::Waiting||state==State::Connecting||state==State::Downloading;}
};
// Private IPv4 with an optional port: the LAN test never leaves the local network.
inline bool parseAddress(const char* s,uint8_t ip[4],uint16_t& port){
 port=LanPort;unsigned part=0;
 for(;;){
  unsigned v=0,digits=0;while(*s>='0'&&*s<='9'){v=v*10+(*s++-'0');if(++digits>3)return false;}
  if(!digits||v>255)return false;
  ip[part++]=uint8_t(v);
  if(part==4)break;
  if(*s++!='.')return false;
 }
 if(*s==':'){
  s++;uint32_t v=0;unsigned digits=0;while(*s>='0'&&*s<='9'){v=v*10+(*s++-'0');if(++digits>5)return false;}
  if(!digits||!v||v>65535)return false;
  port=uint16_t(v);
 }
 if(*s)return false;
 return ip[0]==10||(ip[0]==172&&ip[1]>=16&&ip[1]<32)||(ip[0]==192&&ip[1]==168)||(ip[0]==169&&ip[1]==254);
}
// Reads all connections in turn until the time, the traffic or the data ends. Link: write, read, connected, stop.
// Clock: now() and rest(). publish(now) hands the report to the screen. "stop" carries the reason to break off.
template<class Clock,class Link,class Publish>
Fault transfer(Link* const* links,unsigned count,const char* request,uint8_t* buffer,size_t size,
               const std::atomic<uint8_t>& stop,Report& r,Publish publish){
 struct Stream{Reply reply;uint32_t sent=0;bool open=false;} s[MaxStreams];
 if(count>MaxStreams)count=MaxStreams;
 const size_t length=strlen(request);unsigned open=0;
 for(unsigned i=0;i<count;i++){s[i].sent=Clock::now();s[i].open=links[i]->write((const uint8_t*)request,length)==length;if(s[i].open)open++;}
 if(!open)return Fault::Closed;
 uint32_t last=Clock::now(),rested=last,shown=last;bool answered=false;int refused=0;
 while(open){
  if(uint8_t why=stop.load())return Fault(why);
  bool moved=false;
  for(unsigned i=0;i<count;i++){
   if(!s[i].open)continue;
   auto& reply=s[i].reply;int n=links[i]->read(buffer,size);uint32_t now=Clock::now();
   if(n<=0){if(!links[i]->connected()){s[i].open=false;open--;}continue;}
   moved=true;last=now;size_t body=size_t(n);
   if(!reply.done){
    body-=reply.feed(buffer,size_t(n));
    if(reply.bad||(reply.done&&reply.code!=200)){
     links[i]->stop();s[i].open=false;open--;
     if(!reply.bad)refused=reply.code;else if(!refused)refused=-1; // -1: not an HTTP answer
     continue;
    }
    if(!reply.done)continue;
    uint32_t wait=now-s[i].sent;if(!answered||wait<r.responseMs)r.responseMs=wait;
    answered=true;
   }
   if(reply.sized&&body>=reply.left){body=reply.left;reply.left=0;links[i]->stop();s[i].open=false;open--;}
   else if(reply.sized)reply.left-=uint32_t(body);
   if(body)r.meter.add(now,uint32_t(body));
   if(r.meter.total>=r.limit)break;
  }
  uint32_t now=Clock::now();r.meter.at(now);
  if(r.meter.total>=r.limit||(r.meter.running&&now-r.meter.started>=DurationMs))break;
  if(!open){r.meter.at(last);break;}
  if(now-last>=SilenceMs)return Fault::Stalled;
  // The idle task of core 0 feeds the task watchdog: let it run even when data never stops coming.
  if(!moved||now-rested>=20){Clock::rest();rested=Clock::now();}
  if(now-shown>=100){publish();shown=now;}
 }
 if(!answered){r.code=refused>0?refused:0;return refused?Fault::Http:Fault::Closed;}
 return r.meter.total<MinBytes||r.meter.elapsed<MinMs?Fault::Short:Fault::None;
}

struct Server{const char *name,*host,*path;};
constexpr Server servers[]={
 {"Cloudflare","speed.cloudflare.com","/__down?bytes=25000000"},
 {"Selectel","speedtest.selectel.ru","/100MB"},
 {"Hetzner","nbg1-speed.hetzner.com","/100MB.bin"},
};
constexpr unsigned ServerCount=sizeof servers/sizeof *servers;

// Loop side. startLan: "192.168.1.5" or "192.168.1.5:8765", false for anything but a private IPv4.
bool start(unsigned server);bool startLan(const char* address);
void cancel();void tick(uint32_t now);
Report report();
int8_t signal(); // dBm of the access point, 0 while offline
int json(char* out,size_t size); // the last report for the USB command "internet speed"
// Worker side: called once per request by the internet task with its own buffer.
void run(uint8_t* buffer,size_t size);
#if defined(MM_UI_PREVIEW)
// The preview has no network: a scripted test, 1 s of connecting and 10 s of data. "outcome" ends it with an error.
inline Report shown;inline uint32_t previewAt=0;inline Fault outcome=Fault::None;inline uint32_t previewNow=0;
inline bool begin(bool lan,unsigned server){
 if(shown.active())return false;
 shown=Report();shown.state=State::Connecting;shown.lan=lan;shown.server=uint8_t(server);shown.limit=lan?LanBytes:InternetBytes;previewAt=previewNow;return true;
}
inline bool start(unsigned server){return server<ServerCount&&begin(false,server);}
inline bool startLan(const char* a){uint8_t ip[4];uint16_t port;return parseAddress(a,ip,port)&&begin(true,0);}
inline void cancel(){if(shown.active()){shown.state=State::Cancelled;shown.fault=Fault::Cancelled;shown.revision++;}}
inline void tick(uint32_t now){
 previewNow=now;if(!shown.active())return;
 uint32_t age=now-previewAt;shown.rssi=signal();shown.revision=age/100;
 if(age<1000){shown.streams=uint8_t(1+age/400);return;}
 if(outcome!=Fault::None){shown.state=State::Failed;shown.fault=outcome;if(outcome==Fault::Http)shown.code=429;return;}
 shown.state=State::Downloading;shown.streams=shown.lan?4:3;shown.responseMs=shown.lan?6:38;age-=1000;
 Meter& m=shown.meter;m=Meter();m.running=true;m.started=0;m.elapsed=age<DurationMs?age:DurationMs;
 for(unsigned i=0;i<=m.full()&&i<Buckets;i++){
  uint32_t kbps=(shown.lan?11800:7400)*(i<5?i+2:7)/7+(i*7919%13)*90,ms=m.elapsed-i*BucketMs;
  m.bucket[i]=kbps*(ms<BucketMs?ms:BucketMs)/8;m.total+=m.bucket[i];
 }
 if(age>=DurationMs)shown.state=State::Done;
}
inline Report report(){return shown;}
inline int8_t signal(){return -58;}
#endif
}
