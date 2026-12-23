#pragma once
// Measurements of a wardrive log gathered by place and repeater (M9: the coverage map and the antenna comparison,
// docs/wardrive.md). No Arduino, no storage: tests/wardrive_host runs the same code. A place is a square of the
// Mercator world, 2^20 to a side (21 m at 56 degrees); a full table joins four squares into one and goes on, so nothing
// is left out. Two sides are kept apart: side 0 is the map or antenna A, side 1 is antenna B.
#include "Wardrive.h"
#include <algorithm>
#include <math.h>
#include <string.h>
namespace wdgrid {
constexpr int Level=20;
constexpr unsigned MaxCells=8192,MaxLinks=16384,MaxSources=240,IndexSize=16384;
constexpr uint16_t None=0xffff;
constexpr int NoValue=INT16_MIN;
static_assert(IndexSize>=2*MaxCells&&!(IndexSize&(IndexSize-1)),"hash index");
struct Square {uint32_t x=0,y=0;};
inline bool valid(int32_t lat,int32_t lon){return (lat||lon)&&lat>=-85051128&&lat<=85051128&&lon>=-180000000&&lon<=180000000;}
inline double worldX(int32_t lon){return (lon/1e6+180)/360;}
inline double worldY(int32_t lat){return (1-asinh(tan(lat/1e6*M_PI/180))/M_PI)/2;}
inline Square square(int32_t lat,int32_t lon,int level=Level){
 const double side=double(1u<<level);const uint32_t last=(1u<<level)-1;
 return {std::min(uint32_t(worldX(lon)*side),last),std::min(uint32_t(std::max(0.,worldY(lat)*side)),last)};
}
// Metres to a side of a square on row y.
inline double metres(uint32_t y,int level){double v=M_PI*(1-2*(y+.5)/double(1u<<level));return 40075016.686/cosh(v)/double(1u<<level);}
inline uint32_t mixed(uint32_t x,uint32_t y){return ((x*73856093u)^(y*19349663u))*2654435761u;}

// A repeater as the packets name it: the first 1-3 bytes of its key. The size follows the sender's setting, so one
// repeater appears as 3A and as 3AC714; group joins them when only one longer name fits (else they stay apart).
struct Source {uint8_t hash[3]={},size=0;bool hop=false,joined=false;uint8_t group=0;uint32_t count=0;int32_t sum=0;}; // hop: seen repeating or answering a discovery
struct Cell {uint32_t x,y;uint16_t head,pings[2],heard[2];};
struct Link {uint16_t next;uint8_t source,side;uint16_t count,answers;int32_t sum;}; // sum: SNR in quarter dB

// One square on the map: what is painted. count 0: only pings were sent there.
struct Shown {uint32_t x,y;int32_t sum;uint16_t count,samples,pings,heard;int value() const{return count?int(sum/int(count)):NoValue;}};
struct View {
 Shown items[MaxCells];unsigned count;int level;
 uint16_t index[IndexSize];
 void clear(int l){count=0;level=l;memset(index,0xff,sizeof index);}
 Shown& at(uint32_t x,uint32_t y){
  uint32_t i=mixed(x,y)>>18;while(index[i]!=None){auto& s=items[index[i]];if(s.x==x&&s.y==y)return s;i=(i+1)&(IndexSize-1);}
  index[i]=count;auto& s=items[count++];s={x,y,0,0,0,0,0};return s;
 }
 const Shown* find(uint32_t x,uint32_t y) const{
  if(!count)return nullptr;
  uint32_t i=mixed(x,y)>>18;while(index[i]!=None){auto& s=items[index[i]];if(s.x==x&&s.y==y)return &s;i=(i+1)&(IndexSize-1);}return nullptr;
 }
};
static_assert(IndexSize==1u<<14,"18-bit shifts give 14 bits");

// Antennas A and B at the places both have measured, through the same repeaters.
struct Comparison {
 unsigned cells=0;               // common places; every number below is about them only
 float mean=0,spread=0;          // SNR of A minus SNR of B, dB: the mean of the places and its standard error
 float a=0,b=0;                  // mean SNR of each
 unsigned better=0,worse=0,same=0; // places where A is better or worse by 1 dB and more
 unsigned pings[2]={},heard[2]={}; // at places where both sent pings
 unsigned bins[9]={};            // places by difference: under -7, -5, -3, -1, 1, 3, 5, 7 dB and over
 int level=0;
 enum Verdict:uint8_t {TooFew,Equal,BetterA,BetterB};
 // Fewer than 8 places say nothing; a difference must exceed 1 dB and twice its standard error.
 Verdict verdict() const{return cells<8?TooFew:fabsf(mean)<std::max(1.f,2*spread)?Equal:mean>0?BetterA:BetterB;}
};

struct Grid {
 Cell cells[MaxCells];Link links[MaxLinks];uint16_t index[IndexSize];Source sources[MaxSources];
 struct Work {int32_t sum[2]={};uint32_t n[2]={};} work[MaxSources];uint8_t touched[MaxSources];uint16_t chain[MaxCells]; // of compare()
 unsigned cellCount,linkCount,sourceCount;uint16_t freeLink;int level;uint32_t revision,dropped;bool grouped;
 void clear(){cellCount=linkCount=sourceCount=0;freeLink=None;level=Level;dropped=0;grouped=true;revision++;memset(index,0xff,sizeof index);}

 uint16_t* seat(uint32_t x,uint32_t y){
  uint32_t i=mixed(x,y)>>18;while(index[i]!=None&&(cells[index[i]].x!=x||cells[index[i]].y!=y))i=(i+1)&(IndexSize-1);return &index[i];
 }
 uint16_t link(){
  if(freeLink!=None){uint16_t l=freeLink;freeLink=links[l].next;return l;}
  return linkCount<MaxLinks?linkCount++:None;
 }
 // The link of a source in a cell; None: no room.
 uint16_t linkOf(Cell& c,uint8_t source,uint8_t side){
  for(uint16_t l=c.head;l!=None;l=links[l].next)if(links[l].source==source&&links[l].side==side)return l;
  uint16_t l=link();if(l==None)return l;
  links[l]={c.head,source,side,0,0,0};c.head=l;return l;
 }
 static void put(Link& l,int32_t sum,uint32_t count,uint32_t answers){
  if(l.count+count>60000){l.sum/=2;l.count/=2;l.answers/=2;}
  l.sum+=sum;l.count+=count;l.answers=std::min<uint32_t>(65535,l.answers+answers);
 }
 // Four squares become one, in place: a joined cell never lies after the cells still to be read.
 void coarser(){
  level--;memset(index,0xff,sizeof index);unsigned kept=0;
  for(unsigned i=0;i<cellCount;i++){
   Cell c=cells[i];c.x>>=1;c.y>>=1;uint16_t* s=seat(c.x,c.y);
   if(*s==None){*s=kept;cells[kept++]=c;continue;}
   Cell& to=cells[*s];
   for(int k=0;k<2;k++){to.pings[k]=std::min(65535,to.pings[k]+c.pings[k]);to.heard[k]=std::min(65535,to.heard[k]+c.heard[k]);}
   for(uint16_t l=c.head;l!=None;){
    Link old=links[l];links[l].next=freeLink;freeLink=l;
    put(links[linkOf(to,old.source,old.side)],old.sum,old.count,old.answers); // takes the freed link at worst
    l=old.next;
   }
  }
  cellCount=kept;revision++;
 }
 Cell& cell(Square at){
  for(;;){
   uint32_t x=at.x>>(Level-level),y=at.y>>(Level-level);uint16_t* s=seat(x,y);
   if(*s!=None)return cells[*s];
   if(cellCount<MaxCells){*s=cellCount;cells[cellCount]={x,y,None,{},{}};return cells[cellCount++];}
   coarser();
  }
 }
 int source(const uint8_t* hash,uint8_t size,bool hop){
  size=std::min<uint8_t>(size,3);
  for(unsigned i=0;i<sourceCount;i++)if(sources[i].size==size&&!memcmp(sources[i].hash,hash,size)){if(hop&&!sources[i].hop)sources[i].hop=true;return i;}
  if(sourceCount==MaxSources)return -1;
  auto& s=sources[sourceCount]=Source();memcpy(s.hash,hash,size);s.size=size;s.hop=hop;grouped=false;return sourceCount++;
 }
 void add(const wardrive::Point& p,uint8_t side=0){
  if(!valid(p.lat,p.lon))return;
  Square at=square(p.lat,p.lon);
  if(p.kind==wardrive::Ping){Cell& c=cell(at);if(c.pings[side]<65535){c.pings[side]++;c.heard[side]+=p.count>0;}revision++;return;}
  if((p.kind!=wardrive::Rx&&p.kind!=wardrive::Echo)||!p.size)return; // heard directly from an unknown node
  bool key=p.flags&wardrive::SenderKey&&!(p.flags&wardrive::Reply);
  int s=source(p.hash,p.size,!key);if(s<0){dropped++;return;}
  for(;;){
   Cell& c=cell(at);uint16_t l=linkOf(c,s,side);
   if(l==None){if(level<=8){dropped++;return;}coarser();continue;}
   put(links[l],p.snr,1,p.kind==wardrive::Echo||p.flags&wardrive::Reply);break;
  }
  sources[s].count++;sources[s].sum+=p.snr;revision++;
 }
 void group(){
  if(grouped)return;
  grouped=true;
  for(int size=3;size>0;size--)for(unsigned i=0;i<sourceCount;i++){
   auto& s=sources[i];if(s.size!=size)continue;
   int found=-1;bool several=false;
   for(unsigned j=0;j<sourceCount&&!several;j++){auto& o=sources[j];if(o.size<=size||memcmp(o.hash,s.hash,size))continue;
    if(found<0)found=o.group;else several=found!=o.group;}
   s.joined=found>=0&&!several;s.group=s.joined?found:i;
  }
 }
 // allowed: per group, 1 for repeaters. group -1: the best allowed repeater of the cell, by its mean.
 int value(const Cell& c,uint8_t side,int group,const uint8_t* allowed,uint32_t& samples,uint32_t& answers) const{
  int best=NoValue;samples=answers=0;
  for(uint16_t i=c.head;i!=None;i=links[i].next){
   if(links[i].side!=side)continue;
   uint8_t g=sources[links[i].source].group;
   if(group>=0?g!=group:!allowed[g])continue;
   bool first=true;for(uint16_t j=c.head;j!=i;j=links[j].next)first&=links[j].side!=side||sources[links[j].source].group!=g;
   if(!first)continue;
   int32_t sum=0;uint32_t n=0;
   for(uint16_t j=i;j!=None;j=links[j].next)if(links[j].side==side&&sources[links[j].source].group==g){sum+=links[j].sum;n+=links[j].count;answers+=links[j].answers;}
   if(n){int v=int(lroundf(float(sum)/n));if(v>best){best=v;samples=n;}}
  }
  return best;
 }
 // Squares of the wanted level (or the grid's, when that is coarser): the mean over the places measured in each.
 void view(View& out,int wanted,int group,const uint8_t* allowed){
  this->group();out.clear(std::min(wanted,level));const int shift=level-out.level;
  for(unsigned i=0;i<cellCount;i++){
   auto& c=cells[i];uint32_t samples,answers;int v=value(c,0,group,allowed,samples,answers);
   if(v==NoValue&&!c.pings[0])continue;
   auto& s=out.at(c.x>>shift,c.y>>shift);
   if(v!=NoValue){s.sum+=v;s.count++;s.samples=std::min<uint32_t>(65535,s.samples+samples);}
   s.pings=std::min(65535,s.pings+c.pings[0]);s.heard=std::min<uint32_t>(65535,s.heard+(group<0?uint32_t(c.heard[0]):answers));
  }
 }
 // Side 0 against side 1; out: the common places, value() is the difference in quarter dB.
 Comparison compare(View& out,int group,const uint8_t* allowed){
  this->group();Comparison r;
  int l=level;if(cellCount)while(l>10&&metres(cells[0].y>>(level-l),l)<70)l--; // about 70-140 m
  r.level=l;out.clear(l);const int shift=level-l;
  // The squares of one place are chained: Shown::count is the first of them until the place is judged.
  for(unsigned i=0;i<cellCount;i++){
   const unsigned before=out.count;auto& s=out.at(cells[i].x>>shift,cells[i].y>>shift);
   chain[i]=out.count>before?uint16_t(None):s.count;s.count=i;
  }
  memset(work,0,sizeof work);
  double total=0,squares=0,sideTotal[2]={};unsigned kept=0;
  for(unsigned place=0;place<out.count;place++){
   const uint32_t x=out.items[place].x,y=out.items[place].y;unsigned used=0;uint32_t pings[2]={},heard[2]={};
   for(uint16_t i=out.items[place].count;i!=None;i=chain[i]){
    auto& c=cells[i];for(int k=0;k<2;k++){pings[k]+=c.pings[k];if(group<0)heard[k]+=c.heard[k];}
    for(uint16_t j=c.head;j!=None;j=links[j].next){
     auto& v=links[j];uint8_t g=sources[v.source].group;if(group>=0?g!=group:!allowed[g])continue;
     auto& w=work[g];if(!w.n[0]&&!w.n[1])touched[used++]=g;
     w.sum[v.side]+=v.sum;w.n[v.side]+=v.count;if(group>=0)heard[v.side]+=v.answers;
    }
   }
   if(pings[0]&&pings[1])for(int k=0;k<2;k++){r.pings[k]+=pings[k];r.heard[k]+=std::min(heard[k],pings[k]);}
   float diff=0,mean[2]={};unsigned common=0;
   for(unsigned j=0;j<used;j++){auto& w=work[touched[j]];
    if(w.n[0]&&w.n[1]){float a=float(w.sum[0])/w.n[0],b=float(w.sum[1])/w.n[1];diff+=a-b;mean[0]+=a;mean[1]+=b;common++;}
    w=Work();}
   if(!common)continue;
   diff/=common*4;for(int k=0;k<2;k++)sideTotal[k]+=mean[k]/(common*4);
   total+=diff;squares+=diff*diff;r.cells++;
   if(diff>=1)r.better++;else if(diff<=-1)r.worse++;else r.same++;
   r.bins[std::max(0,std::min(8,int(floorf((diff+9)/2))))]++;
   out.items[kept++]={x,y,int32_t(lroundf(diff*4)),1,uint16_t(common),0,0};
  }
  // Only the common places stay in the view.
  memset(out.index,0xff,sizeof out.index);out.count=kept;
  for(unsigned i=0;i<kept;i++){uint32_t k=mixed(out.items[i].x,out.items[i].y)>>18;while(out.index[k]!=None)k=(k+1)&(IndexSize-1);out.index[k]=i;}
  if(r.cells){
   r.mean=total/r.cells;r.a=sideTotal[0]/r.cells;r.b=sideTotal[1]/r.cells;
   if(r.cells>1)r.spread=sqrt(std::max(0.,squares/r.cells-double(r.mean)*r.mean)*r.cells/(r.cells-1)/r.cells);
  }
  return r;
 }
};
}
