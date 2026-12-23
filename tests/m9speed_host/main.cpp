// The M9 speed test without a board (include/M9Speed.h): the meter, the HTTP head, addresses and the download loop on
// scripted sockets with a simulated clock. "--connect PORT" reads tools/m9_speed.py through real sockets instead.
#include "M9Speed.h"
#include <cassert>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <thread>
#include <vector>
#include <arpa/inet.h>
#include <fcntl.h>
#include <sys/socket.h>
#include <unistd.h>
using namespace speed;
#define CHECK(x) do{if(!(x)){printf("FAIL %s:%d %s\n",__FILE__,__LINE__,#x);exit(1);}}while(0)

uint32_t t=0;unsigned rests=0;
struct FakeClock{static uint32_t now(){return t;}static void rest(){t++;rests++;}};
// "head" arrives after "delay" ms, then "size" body bytes at "rate" bytes per ms; pieces of at most "piece" bytes.
struct FakeLink{
 std::string head="HTTP/1.1 200 OK\r\nContent-Length: 100000000\r\n\r\n";
 uint32_t delay=20,rate=1000;uint64_t size=100000000;size_t piece=16384;bool closes=true,refuses=false;uint32_t cost=0;
 uint32_t began=0;uint64_t given=0;bool open=true;std::string got;
 size_t write(const uint8_t* p,size_t n){if(refuses)return 0;got.assign((const char*)p,n);began=t;return n;}
 int read(uint8_t* out,size_t n){
  t+=cost;if(!open||t-began<delay)return -1;
  uint64_t ready=head.size()+std::min<uint64_t>(size,uint64_t(t-began-delay)*rate);
  n=std::min<uint64_t>({n,piece,ready-given});if(!n)return -1;
  for(size_t i=0;i<n;i++,given++)out[i]=given<head.size()?uint8_t(head[given]):uint8_t('x');
  return int(n);
 }
 bool connected(){return open&&!(closes&&t-began>=delay&&given>=head.size()+size);}
 void stop(){open=false;}
};
std::atomic<uint8_t> stopFlag{0};unsigned published=0;
Fault go(std::vector<FakeLink>& links,Report& r,uint32_t limit=InternetBytes,uint32_t cancelAt=0){
 static uint8_t buffer[16384];FakeLink* p[MaxStreams]={};
 for(size_t i=0;i<links.size();i++)p[i]=&links[i];
 stopFlag=0;published=rests=0;r=Report();r.limit=limit;uint32_t from=t;
 return transfer<FakeClock>(p,unsigned(links.size()),"GET / HTTP/1.1\r\n\r\n",buffer,sizeof buffer,stopFlag,r,[&]{
  published++;if(cancelAt&&t-from>=cancelAt)stopFlag=uint8_t(Fault::Cancelled);});
}
bool near(uint32_t v,uint32_t want,unsigned percent){return v>=want-want*percent/100&&v<=want+want*percent/100;}

void loops(){
 for(uint32_t start:{0u,UINT32_MAX-3000})for(size_t piece:{size_t(1),size_t(7),size_t(1460),size_t(16384)}){
  if(piece<1000&&start)continue;
  t=start;Report r;std::vector<FakeLink> a(1);a[0].piece=piece;a[0].rate=piece<1000?10:1000;
  if(piece==1||piece==7)a[0].size=20000; // slow pieces: ends early with too little data
  Fault f=go(a,r);
  if(piece<1000){CHECK(f==Fault::Short);CHECK(r.meter.total==20000);continue;}
  CHECK(f==Fault::None);CHECK(r.meter.elapsed==DurationMs);CHECK(near(r.meter.average(),8000,1));CHECK(near(r.meter.peak(),8000,2));
  CHECK(r.responseMs>=20&&r.responseMs<=22);CHECK(published>=80&&published<=101);
 }
 Report r;t=0;
 {std::vector<FakeLink> a(3);for(auto& l:a)l.rate=250;CHECK(go(a,r)==Fault::None);CHECK(near(r.meter.average(),6000,1));} // the sum of streams
 {std::vector<FakeLink> a(3);for(auto& l:a)l.rate=5000;CHECK(go(a,r)==Fault::None);CHECK(r.meter.total>=InternetBytes&&r.meter.total<InternetBytes+16384);CHECK(r.meter.elapsed<2000);CHECK(near(r.meter.average(),120000,3));}
 // Data that never pauses must still let the idle task run (task watchdog, 5 s).
 {std::vector<FakeLink> a(2);for(auto& l:a){l.rate=100000;l.cost=3;l.piece=500;}CHECK(go(a,r)==Fault::None);CHECK(rests>=300);}
 // The whole answer: by its length on a connection kept open, and by closing without a length.
 {std::vector<FakeLink> a(1);a[0].head="HTTP/1.1 200 OK\r\ncontent-length:  1000000\r\n\r\n";a[0].size=1000000;a[0].closes=false;
  CHECK(go(a,r)==Fault::None);CHECK(r.meter.total==1000000);CHECK(near(r.meter.elapsed,1000,3));CHECK(!a[0].open);}
 {std::vector<FakeLink> a(1);a[0].head="HTTP/1.0 200 OK\r\n\r\n";a[0].size=1000000;CHECK(go(a,r)==Fault::None);CHECK(r.meter.total==1000000);}
 // Errors.
 {std::vector<FakeLink> a(1);a[0].head="HTTP/1.1 429 Too Many\r\n\r\n";CHECK(go(a,r)==Fault::Http&&r.code==429);CHECK(!r.meter.total);}
 {std::vector<FakeLink> a(1);a[0].head="HTTP/1.1 302 Found\r\nLocation: http://x/\r\n\r\n";CHECK(go(a,r)==Fault::Http&&r.code==302);}
 {std::vector<FakeLink> a(1);a[0].head="SSH-2.0-OpenSSH\r\n";CHECK(go(a,r)==Fault::Http&&r.code==0);}
 {std::vector<FakeLink> a(1);a[0].head=std::string(20000,'h');CHECK(go(a,r)==Fault::Http&&r.code==0);}
 {std::vector<FakeLink> a(1);a[0].head="";a[0].size=0;CHECK(go(a,r)==Fault::Closed);}
 {std::vector<FakeLink> a(2);a[0].refuses=a[1].refuses=true;CHECK(go(a,r)==Fault::Closed);}
 {std::vector<FakeLink> a(1);a[0].size=500000;a[0].closes=false;uint32_t from=t;CHECK(go(a,r)==Fault::Stalled);CHECK(t-from>=4500&&t-from<4700);}
 {std::vector<FakeLink> a(1);a[0].delay=1000000;uint32_t from=t;CHECK(go(a,r)==Fault::Stalled);CHECK(t-from<4100);}
 {std::vector<FakeLink> a(1);a[0].size=1000;CHECK(go(a,r)==Fault::Short);}
 {std::vector<FakeLink> a(3);a[2].head="HTTP/1.1 503 Busy\r\n\r\n";CHECK(go(a,r)==Fault::None);CHECK(near(r.meter.average(),16000,1));} // the others go on
 {std::vector<FakeLink> a(1);uint32_t from=t;CHECK(go(a,r,InternetBytes,3000)==Fault::Cancelled);CHECK(t-from<3200);}
 {std::vector<FakeLink> a(1);a[0].delay=1000000;uint32_t from=t;CHECK(go(a,r,InternetBytes,500)==Fault::Cancelled);CHECK(t-from<700);}
}
void addresses(){
 uint8_t ip[4];uint16_t port;
 CHECK(parseAddress("192.168.1.5",ip,port)&&ip[0]==192&&ip[3]==5&&port==LanPort);
 CHECK(parseAddress("10.0.0.1:80",ip,port)&&port==80);CHECK(parseAddress("172.31.255.254:65535",ip,port)&&port==65535);CHECK(parseAddress("169.254.3.4",ip,port));
 for(const char* bad:{"","1","192.168.1","192.168.1.","192.168.1.256","192.168..5","192.168.1.5.","192.168.1.5:","192.168.1.5:0","192.168.1.5:65536",
   "192.168.1.5:123456"," 192.168.1.5","192.168.1.5/x","0192.168.1.5","8.8.8.8","172.32.0.1","127.0.0.1","0.0.0.0","pc.local"})
  if(parseAddress(bad,ip,port)){printf("FAIL address %s\n",bad);exit(1);}
}
void meter(){
 Meter m;CHECK(!m.average()&&!m.current()&&!m.peak());
 m.add(1000,0);m.add(1100,12500);m.at(1200);CHECK(m.average()==500);CHECK(m.current()==500);
 for(uint32_t at=1250;at<2250;at+=250)m.add(at,250000);
 m.at(2250);CHECK(m.full()==5);CHECK(m.current()==8000);CHECK(m.peak()==8000);
 m.add(1000+DurationMs+50,5);m.at(1000+DurationMs+50);CHECK(m.elapsed==DurationMs);CHECK(m.current()<100);
}
// Real sockets, as the board opens them: plain connections, non-blocking reads.
struct SocketLink{
 int fd=-1;bool open=false;
 bool connect(int port){
  fd=socket(AF_INET,SOCK_STREAM,0);sockaddr_in a={};a.sin_family=AF_INET;a.sin_port=htons(uint16_t(port));a.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
  open=!::connect(fd,(sockaddr*)&a,sizeof a);fcntl(fd,F_SETFL,O_NONBLOCK);return open;
 }
 size_t write(const uint8_t* p,size_t n){return size_t(::send(fd,p,n,0));}
 int read(uint8_t* p,size_t n){if(!open)return -1;auto got=::recv(fd,p,n,0);if(!got)open=false;return int(got);}
 bool connected(){return open;}
 void stop(){if(fd>=0)close(fd);fd=-1;open=false;}
};
struct WallClock{
 static uint32_t now(){return uint32_t(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());}
 static void rest(){std::this_thread::sleep_for(std::chrono::milliseconds(1));}
};
int main(int argc,char** argv){
 if(argc==3&&!strcmp(argv[1],"--connect")){
  SocketLink links[MaxStreams];SocketLink* p[MaxStreams];
  for(unsigned i=0;i<MaxStreams;i++){CHECK(links[i].connect(atoi(argv[2])));p[i]=&links[i];}
  static uint8_t buffer[16384];Report r;r.limit=LanBytes;std::atomic<uint8_t> stop{0};
  Fault f=transfer<WallClock>(p,MaxStreams,"GET /speed?bytes=40000000 HTTP/1.1\r\nHost: x\r\nConnection: close\r\n\r\n",buffer,sizeof buffer,stop,r,[]{});
  for(auto& l:links)l.stop();
  CHECK(r.meter.total>=LanBytes); // loopback may finish before MinMs
  CHECK(f==Fault::None||(f==Fault::Short&&r.meter.elapsed<MinMs));
  printf("PASS M9 speed test against tools/m9_speed.py: %u bytes in %u ms\n",r.meter.total,r.meter.elapsed);return 0;
 }
 addresses();meter();loops();puts("PASS M9 speed test: meter, HTTP head, addresses, download loop");
}
