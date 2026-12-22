#include <cassert>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <algorithm>
#include <string>
using namespace std;
uint32_t t=0;
uint32_t millis(){return t;}
void delay(unsigned n){t+=n;}
const int HTTPC_TE_IDENTITY=0,HTTPC_TE_CHUNKED=1,HTTPC_ERROR_STREAM_WRITE=-10,HTTPC_ERROR_CONNECTION_LOST=-5,HTTPC_ERROR_NOT_CONNECTED=-4,HTTPC_ERROR_READ_TIMEOUT=-11,HTTPC_ERROR_ENCODING=-9;
struct Client {
 bool stall=false;size_t count=0;int tick=0,limit=1;string src;
 int read(uint8_t* out,size_t len){
  t+=tick;
  if(count>=src.size())return -1;
  int n=min<int>(min<size_t>(len,limit),src.size()-count);
  memcpy(out,src.data()+count,n);count+=n;return n;
 }
 bool connected(){return stall||count<src.size();}
 void stop(){stall=false;}
};
struct Sink{
 uint8_t* buffer;size_t capacity;size_t size=0;
};
class HTTPClient{
 public:
 Client* _client;int _size=0,_transferEncoding=0,_tcpTimeout=12000;string _base64Authorization;uint16_t _port=80;
};
#include "../../src/M9TileClient.inc"
int main(){
 uint8_t data[65537];
 int n=0;
 for(int limit:{1,8,8192})for(uint32_t start:{0u,UINT32_MAX-10}){
 auto test=[&](string src,int len,int chunked,int expected,bool stall=false,int tick=0,string body=""){
   t=start;memset(data,0,sizeof data);
   Client c;c.src=src;c.stall=stall;c.tick=tick;c.limit=limit;
   TileClient h;h._client=&c;h._size=len;h._transferEncoding=chunked;
   Sink s{data,65536};
   int rc=h.receive(s);
   if(rc!=expected)printf("case %d got %d exp %d\n",n,rc,expected);
   assert(rc==expected);assert(data[65536]==0);
   if(expected>=0){assert(size_t(expected)==s.size);assert(string((char*)data,s.size)==body);}
   if(rc==-11)assert(t-start>=4000&&t-start<14000);
   n++;
 };
 test("abc",3,0,3,true,0,"abc");
 test("abc",4,0,-5);
 test("abc",4,0,-11,true);
 test("abc",-1,0,3,false,0,"abc");
 test("abc",-1,0,-11,true);
 test("3;foo=ok\r\nabc\r\n2\r\nde\r\n0\r\nTrailer: ok\r\n\r\n",-1,1,5,true,0,"abcde");
 test("3\r\nabc\r\n0\r\n\r\n",-1,1,-11,true,1500);
 test("3\r\nabc\r\n0\r\n",-1,1,-11,true);
 test("3\r\na",-1,1,-11,true);
 test("3\r\na",-1,1,-5);
 test("g\r\n",-1,1,-9);
 test("FFFFF0001234\r\n",-1,1,-10);
 test("0\r\n\r\n",3,1,-9);
 test("0\r\n\r\n",-1,1,0,true);
 test(string(65536,'x'),-1,0,65536,false,0,string(65536,'x'));
 test(string(65537,'x'),-1,0,-10);
 test(string(65536,'x'),65536,0,65536,true,0,string(65536,'x'));
 test(string(100000,'x'),-1,0,-11,true,1500);
 test(string(65536,'x'),65536,0,-11,true,1500);
 }
 printf("PASS M9 HTTP body framing and deadlines: %d cases\n",n);
}
