#include "Board.h"
#if defined(MM_BOARD_M9)
#include "M9Vector.h"
#include <esp_heap_caps.h>
#include <algorithm>
#include <cmath>

namespace m9vector {
String query(double s,double w,double n,double e,int z){
  if(!(s>=-90 && s<n && n<=90 && w>=-180 && w<e && e<=180 && z>=0 && z<=22)) return {};
  // Bound server-side resources as well as the response buffer on the device.
  char box[128];
  snprintf(box,sizeof box,"[out:xml][timeout:12][maxsize:67108864][bbox:%.7f,%.7f,%.7f,%.7f];(",s,w,n,e);
  String q=box;
  q+=z<13 ? "way[highway~\"^(motorway|trunk|primary|secondary|tertiary)$\"];"
          : "way[highway];";
  q+="way[waterway];way[natural~\"^(water|wood)$\"];way[landuse~\"^(forest|grass|meadow|recreation_ground)$\"];way[leisure=park];way[railway=rail];node[place][name];";
  if(z>=15 && (n-s)*(e-w)<=0.0004) q+="way[building];";
  q+=");out geom qt;";
  String url="https://maps.vk.com/osm/tools/overpass/api/interpreter?data=";
  const char* hex="0123456789ABCDEF";
  for(const char* p=q.c_str();*p;++p){
    if(isalnum(*p)||*p=='.'||*p=='-') url+=*p;
    else {url+='%';url+=hex[*p>>4];url+=hex[*p&15];}
  }
  return url;
}

namespace {
constexpr size_t limit=1536*1024;
constexpr double world=1073741824.0;
enum Kind : uint8_t {None,Green,Water,House,River,Rail,Road,Major,Place};
struct Point {int x,y;};
struct Feature {
  int start,count;
  Point lo,hi;
  Kind kind;
  char name[49];
};
// Fixed partitions inside one PSRAM allocation. Scratch is shared by all polygons.
struct Map {
  Point points[80000];
  Feature items[8000];
  int cuts[64000];
  int used,size;
};
static_assert(sizeof(Map)<=limit,"vector budget");
Map* map=nullptr;

// Overpass XML attributes are quoted. Split in place, skipping unknown values whole.
struct Attr {
  const char *lat=nullptr,*lon=nullptr,*key=nullptr,*value=nullptr;
  bool read(char* p){
    while(*p){
      while(isspace((unsigned char)*p)) ++p;
      if(!*p || *p=='/') break;
      char* a=p;
      while(*p && *p!='=' && !isspace((unsigned char)*p)) ++p;
      if(*p!='=') return false;
      *p++=0;
      char quote=*p;
      if(quote!='"' && quote!=39) return false;
      char* v=++p;
      p=strchr(p,quote);
      if(!p) return false;
      *p++=0;
      if(!strcmp(a,"lat")) lat=v;
      if(!strcmp(a,"lon")) lon=v;
      if(!strcmp(a,"k")) key=v;
      if(!strcmp(a,"v")) value=v;
    }
    return true;
  }
  bool point(Point& pt) const {
    if(!lat || !lon || !*lat || !*lon) return false;
    char *a,*b;
    double y=strtod(lat,&a),x=strtod(lon,&b);
    if(*a || *b || !(x>=-180 && x<=180 && y>=-90 && y<=90)) return false;
    y=std::max(-85.05112878,std::min(85.05112878,y));
    pt={int(round((x+180)/360*world)),int(round((1-asinh(tan(y*M_PI/180))/M_PI)*world/2))};
    return true;
  }
  void tag(Feature& f) const {
    if(!strcmp(key,"name:ru") || (!strcmp(key,"name") && !f.name[0])){
      snprintf(f.name,sizeof f.name,"%s",value);
      return;
    }
    Kind k=None;
    if(!strcmp(key,"highway"))
      k=(!strcmp(value,"motorway")||!strcmp(value,"trunk")||!strcmp(value,"primary")||!strcmp(value,"secondary"))?Major:Road;
    else if(!strcmp(key,"waterway")) k=River;
    else if(!strcmp(key,"railway")) k=Rail;
    else if(!strcmp(key,"natural")) k=!strcmp(value,"water")?Water:Green;
    else if(!strcmp(key,"landuse")||!strcmp(key,"leisure")) k=Green;
    else if(!strcmp(key,"building")) k=House;
    else if(!strcmp(key,"place") && f.count==1) k=Place;
    if(k>f.kind) f.kind=k;
  }
};

bool decode(char* p,char* end){
  bool root=false;
  int active=0;
  Feature f{};
  while(p<end){
    char* t=(char*)memchr(p,'<',end-p);
    if(!t) break;
    ++t; char* stop=(char*)memchr(t,'>',end-t);
    if(!stop) return false;
    p=stop+1;
    *stop=0;
    bool single=stop>t && stop[-1]=='/';
    char* args=t;
    while(*args && !isspace((unsigned char)*args)) ++args;
    if(*args) *args++=0;
    if(!strcmp(t,"?xml") || !strcmp(t,"note") || !strcmp(t,"/note") || !strcmp(t,"meta")) continue;
    if(!strcmp(t,"osm") && !root){root=true;continue;}
    if(!root) return false;
    if(!strcmp(t,"/osm")){
      while(p<end && isspace((unsigned char)*p)) ++p;
      return !active && p==end;
    }
    Attr a;
    if(!a.read(args)) return false;
    if(active!=1 && single && !strcmp(t,"bounds")) continue;
    bool node=!strcmp(t,"node"),way=!strcmp(t,"way");
    if(node || way){
      if(active || single) return false;
      active=node?1:2;
      f={}; f.start=map->used;
    } else if(!strcmp(t,"tag")){
      if(!active || !a.key || !a.value || !single) return false;
      a.tag(f);
      continue;
    } else if(active && !strcmp(t,active==1?"/node":"/way")){
      if(f.kind && f.count>=active){
        if(map->size>=8000 || (f.kind<=House && f.count>64000)) return false;
        map->items[map->size++]=f;
      } else map->used=f.start;
      active=0;
      continue;
    } else if(active!=2 || strcmp(t,"nd") || !single) return false;
    if(way) continue;
    Point v;
    if(map->used>=80000 || !a.point(v)) return false;
    map->points[map->used++]=v;
    if(!f.count++) f.lo=f.hi=v;
    f.lo.x=std::min(f.lo.x,v.x); f.hi.x=std::max(f.hi.x,v.x);
    f.lo.y=std::min(f.lo.y,v.y); f.hi.y=std::max(f.hi.y,v.y);
  }
  return false;
}

constexpr uint16_t rgb(unsigned c){return ((c>>8)&0xf800)|((c>>5)&0x7e0)|((c>>3)&31);}
constexpr uint16_t paper=rgb(0xf3efdf);
struct Tile {
  uint16_t* buf;
  double scale,ox,oy;
  double x(Point p) const{return p.x*scale-ox;}
  double y(Point p) const{return p.y*scale-oy;}
  void line(Point a,Point b,int width,uint16_t color){
    double u=x(a),v=y(a),dx=x(b)-u,dy=y(b)-v;
    double low=0,high=1;
    auto clip=[&](double pos,double delta){
      if(!delta) return pos>=-3 && pos<=258;
      double l=(-3-pos)/delta,h=(258-pos)/delta;
      if(l>h) std::swap(l,h);
      low=std::max(low,l); high=std::min(high,h);
      return low<=high;
    };
    if(!clip(u,dx)||!clip(v,dy)) return;
    int steps=std::max(1,int(ceil((high-low)*std::max(fabs(dx),fabs(dy)))));
    for(int i=0;i<=steps;i++){
      double t=low+(high-low)*i/steps;
      int left=int(round(u+t*dx))-width/2,top=int(round(v+t*dy))-width/2;
      for(int j=std::max(0,top);j<std::min(256,top+width);j++)
        for(int k=std::max(0,left);k<std::min(256,left+width);k++) buf[j*256+k]=color;
    }
  }
  void polygon(const Feature& f,Point* pts){
    Point last=pts[f.count-1];
    if(f.count<4 || last.x!=pts->x || last.y!=pts->y) return;
    uint16_t color=rgb(f.kind==Green?0xc4d7ad:f.kind==Water?0xa4cbd6:0xd8d0bf);
    for(int row=std::max(0,int(floor(y(f.lo))));row<=std::min(255,int(floor(y(f.hi))));row++){
      double scan=row+0.5;
      int n=0;
      for(int i=1;i<f.count;i++){
        Point a=pts[i-1],b=pts[i];
        if((y(a)>scan)==(y(b)>scan)) continue;
        map->cuts[n++]=int(ceil(x(a)+(scan-y(a))*(x(b)-x(a))/(y(b)-y(a))-0.5));
      }
      std::sort(map->cuts,map->cuts+n);
      for(int i=1;i<n;i+=2){
        int l=std::max(0,map->cuts[i-1]),r=std::min(256,map->cuts[i]);
        if(l<r) std::fill(buf+256*row+l,buf+256*row+r,color);
      }
    }
  }
};
}

namespace {
// Five columns per glyph, low bit at the top. Uppercase Latin, digits and Cyrillic.
const uint8_t font[][5]={
 {126,9,9,9,126},{127,73,73,73,54},{62,65,65,65,34},{127,65,65,34,28},
 {127,73,73,73,65},{127,9,9,9,1},{62,65,73,73,122},{127,8,8,8,127},
 {0,65,127,65,0},{32,64,65,63,1},{127,8,20,34,65},{127,64,64,64,64},
 {127,2,12,2,127},{127,4,8,16,127},{62,65,65,65,62},{127,9,9,9,6},
 {62,65,81,33,94},{127,9,25,41,70},{38,73,73,73,50},{1,1,127,1,1},
 {63,64,64,64,63},{31,32,64,32,31},{127,32,24,32,127},{99,20,8,20,99},
 {3,4,120,4,3},{97,81,73,69,67},
 {62,65,65,65,62},{0,66,127,64,0},{98,81,73,73,70},{34,65,73,73,54},
 {24,20,18,127,16},{39,69,69,69,57},{62,73,73,73,50},{1,113,9,5,3},
 {54,73,73,73,54},{38,73,73,73,62},{0,0,0,0,0},{8,8,8,8,8},
 {127,73,73,73,49},{127,1,1,1,1},{96,62,33,63,96},{119,8,127,8,119},
 {34,65,73,73,54},{127,16,8,4,127},{124,33,18,9,124},{64,62,1,1,127},
 {127,1,1,1,127},{71,40,16,8,7},{28,34,127,34,28},{63,32,32,63,96},
 {15,16,16,16,127},{127,64,127,64,127},{63,32,63,32,127},{1,127,72,72,48},
 {127,72,48,0,127},{127,72,72,72,48},{34,65,73,73,62},{127,8,62,65,62},
 {70,41,25,9,127}
};
int glyph(const char*& p){
  unsigned c=(unsigned char)*p++;
  if(c>='a' && c<='z') c-=32;
  if(c>='A' && c<='Z') return c-'A';
  if(c>='0' && c<='9') return c-'0'+26;
  if(c==' ' || c=='-') return c==' '?36:37;
  if((c==208 || c==209) && (*p&192)==128){
    c=((c&31)<<6)|(*p++&63);
    if(c==1025 || c==1105) return 4;
    static const int ru[]={0,38,1,39,40,4,41,42,43,44,10,45,12,7,14,46,
                           15,2,19,47,48,23,49,50,51,52,53,54,55,56,57,58};
    if(c>=1040 && c<1104) return ru[(c-1040)%32];
  }
  return -1;
}
struct Label {int x,y,w;};
}

void clear(){
  free(map);
  map=nullptr;
}

bool parse(uint8_t* body,size_t length,String& error){
  clear();
  error="";
  if(!body || !length || length>limit || memchr(body,0,length)){
    error="Invalid OSM response size";return false;
  }
  map=(Map*)heap_caps_malloc(sizeof(Map),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
  if(!map){error="OSM: insufficient PSRAM";return false;}
  map->used=map->size=0;
  if(!decode((char*)body,(char*)body+length)){
    clear();error="Incomplete or oversized Overpass XML";return false;
  }
  return true;
}

void render(int z,int x,int y,uint16_t* pixels){
  if(!pixels) return;
  std::fill(pixels,pixels+65536,paper);
  if(!map || z<0 || z>22 || x<0 || y<0 || x>=(1<<z) || y>=(1<<z)) return;
  Tile tile{pixels,(256.0*(1<<z))/world,x*256.0,y*256.0};
  Label labels[32];
  int placed=0;
  for(int layer=Green;layer<=Place+1;layer++) for(int i=0;i<map->size;i++){
    const Feature& f=map->items[i];
    bool streetLabel=layer==Place+1 && z>=14 && (f.kind==Major || f.kind==Road);
    if(layer!=f.kind && !streetLabel) continue;
    if(tile.x(f.lo)>258 || tile.y(f.lo)>258 || tile.x(f.hi)<-3 || tile.y(f.hi)<-3) continue;
    Point* pts=map->points+f.start;
    if(layer>=Place){
      if(placed>=32 || !f.name[0]) continue;
      int codes[24],n=0;
      const char* p=f.name;
      while(*p && n<24){
        int g=glyph(p);
        if(g<0){n=0;break;}
        codes[n++]=g;
      }
      if(!n) continue;
      Point mid=pts[f.count/2];
      int w=n*6+3,l=int(tile.x(mid))-w/2,t=int(tile.y(mid))-5;
      if(l<0 || l+w>256 || t<0 || t+11>256) continue;
      bool busy=false;
      for(int j=0;j<placed;j++){
        Label b=labels[j];
        if(l<b.x+b.w && b.x<l+w && abs(t-b.y)<11) busy=true;
      }
      if(busy) continue;
      labels[placed++]={l,t,w};
      for(int r=0;r<11;r++) std::fill_n(pixels+(t+r)*256+l,w,paper);
      for(int j=0;j<n;j++) for(int c=0;c<5;c++) for(int r=0;r<7;r++)
        if(font[codes[j]][c]&(1<<r)) pixels[(t+r+2)*256+l+2+6*j+c]=rgb(0x405047);
    } else if(layer<=House){
      if(layer!=House || z>=15) tile.polygon(f,pts);
    } else {
      int width=layer==Major?(z>=14?4:3):layer==Road?(z>=14?2:1):layer==River?2:1;
      uint16_t color=rgb(layer==River?0x86bbd0:layer==Rail?0xa79b8b:layer==Major?0xffd591:0xffffff);
      for(int edge=layer>=Road;edge>=0;edge--)
        for(int j=1;j<f.count;j++) tile.line(pts[j-1],pts[j],width+2*edge,edge?rgb(0xc3baaa):color);
    }
  }
}
}
#endif
