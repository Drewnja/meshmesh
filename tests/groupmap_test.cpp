// c++ -std=c++17 -Iinclude -Ilib/MeshProtocol tests/groupmap_test.cpp src/GroupMap.cpp -o /tmp/groupmap && /tmp/groupmap
#include "GroupMap.h"
#include <cassert>
#include <initializer_list>
using namespace groupmap;
int main(){
 Object a={};a.channel=meshmesh::Broadcast;a.id=1;a.writer=2;a.version=1;a.stamp=100000;
 a.count=1;a.kind=Camp;a.p[0]={120,340};strcpy(a.label,"База");
 char text[152];Object b;
 assert(encode(a,text)&&strstr(text,"Camp 0.00120,0.00340 База"));
 assert(decode(a.channel,text,b)&&b.id==a.id&&b.p[0].lon==340&&!strcmp(b.label,a.label));
 text[11]='8';assert(!decode(a.channel,text,b)); // mismatched visible coordinates
 for(int kind:{Route,Zone}){
  Object line=a;line.kind=kind;line.count=12;strcpy(line.label,"1234567890123456");
  for(int i=1;i<12;i++)line.p[i]={120-i*32768,340+i*32767};
  assert(encode(line,text)&&strlen(text)<=134&&decode(a.channel,text,b));
  assert(b.kind==kind&&b.count==12&&b.p[11].lat==line.p[11].lat);
  for(unsigned i=0;text[i];i++){char c=text[i];text[i]=0;assert(!decode(a.channel,text,b));text[i]=c;}
  line.p[11].lon++;assert(!encode(line,text));
  line.count=13;assert(!encode(line,text));
 }
 Object route={};route.kind=Route;
 for(int i=0;i<30;i++)assert(append(route,{i,i*2}));
 assert(route.count==12&&route.p[0].lat==0&&route.p[11].lat==29);
 assert(!append(route,{29,58})&&!append(route,{40000,60}));
 Store s={};assert(s.merge(a,a.stamp));assert(!s.merge(a,a.stamp));
 b=a;b.writer=3;assert(s.merge(b,a.stamp)&&!s.merge(a,a.stamp));
 a.version=2;assert(s.merge(a,a.stamp)&&!s.merge(b,a.stamp));
 b=a;b.version++;b.kind=Removed;b.count=0;b.label[0]=0;
 assert(encode(b,text)&&decode(b.channel,text,b)&&s.merge(b,a.stamp));
 assert(!s.merge(a,a.stamp)&&s.size==1);
 a.channel--;assert(s.merge(a,a.stamp));
 assert(s.clean(a.stamp+Day)&&s.size==1&&!s.merge(a,a.stamp+Day));
 assert(s.clean(a.stamp+Day+600)&&s.size==0);
 assert(!s.merge(a,a.stamp-301));
 for(unsigned i=1;i<=Capacity;i++){a.id=i;assert(s.merge(a,a.stamp));}
 a.id++;assert(!s.merge(a,a.stamp));a.id--;a.version++;assert(s.merge(a,a.stamp));
 a.p[0].lat=9000000;assert(!encode(a,text));a.p[0].lat=0;
 strcpy(a.label,"\xff");assert(!encode(a,text));
 puts("PASS group map codec, bounds, merge, isolation, expiry, tombstones");
}
