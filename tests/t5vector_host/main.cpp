#include "T5Vector.h"
#include <cassert>
#include <vector>
using namespace t5vector;
int main(){
  String err,url=query(1,2,1.01,2.01,15);
  assert(strstr(url.c_str(),"building") && strstr(url.c_str(),"%5Bout%3Axml%5D"));
  assert(!query(2,2,1,3,14).length());
  assert(!strstr(query(1,2,3,4,15).c_str(),"building"));
  const char xml[]=R"(<?xml version="1.0"?>
<osm version="0.6"><bounds minlat="0" minlon="-1" maxlat="1" maxlon="1"/><note>OSM</note><meta osm_base="date"/>
<node lat="40" lon="0"><tag k="place" v="city"/><tag k="name" v="Яма"/></node>
<way id="1"><bounds minlat="0" /><nd lat="60" lon="-90"/><nd lat="60" lon="90"/>
<nd lat="-60" lon="90"/><nd lat="-60" lon="-90"/><nd lat="60" lon="-90"/>
<tag k="natural" v="water"/></way>
<way><nd lat="0" lon="-180"/><nd lat="0" lon="180"/><tag k="highway" v="primary"/></way>
</osm>)";
  auto load=[&](const char* s,size_t len){
    std::vector<uint8_t> body(s,s+len);
    return parse(body.data(),len,err);
  };
  assert(load(xml,sizeof(xml)-1));
  std::vector<uint16_t> buf(65538,123);
  auto p=buf.data()+1;
  render(0,0,0,p);
  assert(buf.front()==123 && buf.back()==123);
  assert(p[0]==0xf77b && p[120*256+128]==0xa65a);
  assert(p[128*256]==0xfeB2 && p[128*256+255]==0xfeB2);
  assert(std::count(p+90*256,p+105*256,0x4288)>0);
  render(22,1<<21,1<<21,p);
  assert(p[0]==0xfeb2 && p[255]==0xfeb2);
  assert(!load(xml,sizeof(xml)-5));
  render(0,0,0,p);
  assert(std::count(p,p+65536,0xf77b)==65536);
  for(auto s:{"<osm><remark>timeout</remark></osm>","<osm><way><nd lat='nan' lon='1'/></way></osm>","<osm><node lat='1' lon='2'/>","<html/>"})
    assert(!load(s,strlen(s)));
  uint8_t dummy=0;
  assert(!parse(&dummy,1536*1024+1,err));
  const char detail[]=R"(<osm><way><nd lat="0" lon="0"/><nd lat="0" lon="1"/>
<nd lat="-1" lon="1"/><nd lat="-1" lon="0"/><nd lat="0" lon="0"/>
<tag k="building" v="yes"/></way>
<way><nd lat="1" lon="0"/><nd lat="-1" lon="0"/><tag k="waterway" v="river"/></way></osm>)";
  assert(load(detail,sizeof(detail)-1));
  render(14,8192,8192,p);
  assert(p[256]==0x85da && p[257]==0xf77b);
  render(15,16384,16384,p);
  assert(p[256]==0x85da && p[257]==0xde97);
  assert(buf.front()==123 && buf.back()==123);
  clear();clear();
}
