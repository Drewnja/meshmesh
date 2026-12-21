#if defined(MM_NRF52)
#pragma GCC optimize("Os") // 1 MB flash: not speed-critical (AGENTS.md, "Языки")
#endif
#include "Navigation.h"
#include "Hardware.h"
#include <ArduinoJson.h>
#if defined(MM_BOARD_M9)
#include <Preferences.h>
#include <algorithm>
#include <math.h>
#endif

Navigation navigation;

#if defined(MM_BOARD_M9)
namespace {
constexpr char calibrationKey[]="circle";
constexpr uint32_t calibrationVersion=1;
constexpr uint32_t calibrationTimeout=120000;
constexpr float minRadius=.05f, maxRadius=1.5f, degreesPerRadian=180.0f/M_PI;

float square(float x){return x*x;}
bool validField(float v){return isfinite(v)&&fabsf(v)<30.0f;}
float median(float a,float b,float c){return fmaxf(fminf(a,b),fminf(fmaxf(a,b),c));}
}

void Navigation::begin(){
  Preferences p;
  if(!p.begin("meshmesh-nav",true))return;
  auto valid=[&](float limit) {
    return validField(active.center.x)&&validField(active.center.y)
        &&active.radius.x>=minRadius&&active.radius.x<=limit
        &&active.radius.y>=minRadius&&active.radius.y<=limit;
  };
  if(p.isKey(calibrationKey)){
    calibrated=p.getBytesLength(calibrationKey)==sizeof(active)
        &&p.getBytes(calibrationKey,&active,sizeof(active))==sizeof(active)
        &&active.version==calibrationVersion&&valid(maxRadius);
  }else if(p.getBool("cal",false)){
    // Read the previous firmware's two XY ranges. Z was stored but never used for heading.
    float lo[3],hi[3];
    if(p.getBytesLength("min")==sizeof(lo)&&p.getBytesLength("max")==sizeof(hi)
        &&p.getBytes("min",lo,sizeof(lo))==sizeof(lo)&&p.getBytes("max",hi,sizeof(hi))==sizeof(hi)
        &&validField(lo[0])&&validField(lo[1])&&validField(hi[0])&&validField(hi[1])){
      active={0,{(lo[0]+hi[0])*.5f,(lo[1]+hi[1])*.5f},{(hi[0]-lo[0])*.5f,(hi[1]-lo[1])*.5f}};
      calibrated=valid(30.0f);
    }
  }
  p.end();
}

void Navigation::start(){
  if(!hardware.compassOk||!hardware.imuOk)return;
  calibrating=true;
  samples=coverage=pointCount=0;
  spacing=.012f;
  collectionChanged=false;
  startedAt=assessedAt=millis();
  invalidate(Waiting);
}

bool Navigation::finish(){
  if(!calibrating||millis()-startedAt>=calibrationTimeout)return false;
  if(collectionChanged)assess();
  if(!ready())return false;
  Preferences p;
  if(!p.begin("meshmesh-nav",false))return false;
  // One NVS blob keeps center and scale from the same calibration across interrupted writes.
  bool saved=p.putBytes(calibrationKey,&candidate,sizeof(candidate))==sizeof(candidate);
  p.end();
  if(saved){
    active=candidate;
    calibrated=true;
    cancel();
    invalidate(Waiting);
  }
  return saved;
}

void Navigation::invalidate(Quality reason){
  quality=reason;
  headingValid=false;
  recentCount=recentNext=0;
}

void Navigation::tick(){
  const uint32_t now=millis();
  if(uint32_t(now-sampledAt)>=freshFor)invalidate(Waiting);
  if(!calibrating)return;
  if(now-startedAt>=calibrationTimeout){cancel();return;}
  if(collectionChanged&&now-assessedAt>=120){
    assess();
    assessedAt=now;
  }
}

void Navigation::sample(uint32_t now,const float* mag,const float* accel,bool fast){
  if(uint32_t(now-sampledAt)>=freshFor)invalidate(Waiting);
  sampledAt=now;
  freshFor=fast?180:1300;
  if(!mag||!validField(mag[0])||!validField(mag[1])||!validField(mag[2])){
    invalidate(Disturbed);
    return;
  }
  if(!accel){invalidate(Waiting);return;}
  float horizontal=square(accel[0])+square(accel[1]);
  float gravity=horizontal+square(accel[2]);
  if(!isfinite(gravity)||gravity<square(.85f)||gravity>square(1.15f)
      ||horizontal>square(calibrating?.20f:.35f)){
    invalidate(Tilted);
    return;
  }
  quality=Good;
  Point point{mag[0],mag[1]};
  if(fast){
    // Median-of-three rejects a single bad conversion before it can shift the calibration or the needle.
    recent[recentNext]=point;
    recentNext=(recentNext+1)%3;
    if(recentCount<3)++recentCount;
    if(recentCount<3)return;
    point={median(recent[0].x,recent[1].x,recent[2].x),median(recent[0].y,recent[1].y,recent[2].y)};
  }else{
    recentCount=recentNext=0;
  }
  if(calibrating){collect(point);return;}
  if(!calibrated)return;
  point={(point.x-active.center.x)/active.radius.x,(point.y-active.center.y)/active.radius.y};
  float radius2=square(point.x)+square(point.y);
  if(radius2<square(active.version?.55f:.10f)||radius2>square(1.65f)){
    invalidate(Disturbed);
    return;
  }
  if(!headingValid)filtered=point;
  else{
    // Filter the vector, so crossing north follows the short arc across 359°/0°.
    float elapsed=now-filteredAt;
    float alpha=elapsed/(55.0f+elapsed);
    filtered.x+=alpha*(point.x-filtered.x);
    filtered.y+=alpha*(point.y-filtered.y);
    // A long gap or a sudden reversal can bring the filtered vector near zero.
    if(square(filtered.x)+square(filtered.y)<square(.25f))filtered=point;
  }
  filteredAt=now;
  heading=atan2f(filtered.y,filtered.x)*degreesPerRadian;
  if(heading<0)heading+=360;
  headingValid=true;
}

void Navigation::collect(Point point){
  // Spatial spacing gives a slow turn and a fast turn similar weight. Pausing in one place adds no progress.
  for(unsigned i=0;i<pointCount;++i)
    if(square(points[i].x-point.x)+square(points[i].y-point.y)<square(spacing))return;
  if(pointCount==capacity){
    for(unsigned i=0;i<capacity/2;++i)points[i]=points[2*i];
    pointCount=capacity/2;
    spacing*=1.35f;
  }
  points[pointCount++]=point;
  ++samples;
  collectionChanged=true;
}

void Navigation::assess(){
  collectionChanged=false;
  coverage=0;
  if(pointCount<8)return;

  float x[capacity],y[capacity];
  for(unsigned i=0;i<pointCount;++i){x[i]=points[i].x;y[i]=points[i].y;}
  // Second-lowest/highest bounds keep a lone extreme from defining the center.
  std::sort(x,x+pointCount);
  std::sort(y,y+pointCount);
  float x0=x[1],x1=x[pointCount-2],y0=y[1],y1=y[pointCount-2];
  candidate={calibrationVersion,{(x1+x0)*.5f,(y1+y0)*.5f},{(x1-x0)*.5f,(y1-y0)*.5f}};
  const auto& r=candidate.radius;
  if(r.x>=minRadius&&r.y>=minRadius&&r.x<=maxRadius&&r.y<=maxRadius&&r.x<=3*r.y&&r.y<=3*r.x){
    unsigned outliers;
    coverage=coveredSectors(candidate,outliers);
    if(ready()&&outliers*10<=pointCount)return;
    if(ready())coverage=0;
  }
  // Extrema give a useful center only near the end of the turn. Estimate it from the
  // curvature of the partial arc while the save criteria are still unmet.
  unsigned measured=progress();
  uint16_t estimated=estimateArc();
  unsigned estimatedCount=0;
  for(uint16_t bits=estimated;bits;bits>>=1)estimatedCount+=bits&1;
  if(estimatedCount*100/sectors>measured)coverage=estimated;
}

uint16_t Navigation::coveredSectors(const Calibration& geometry,unsigned& outliers) const{
  unsigned hits[sectors]{};
  outliers=0;
  for(unsigned i=0;i<pointCount;++i){
    float px=(points[i].x-geometry.center.x)/geometry.radius.x;
    float py=(points[i].y-geometry.center.y)/geometry.radius.y;
    float radius2=square(px)+square(py);
    if(radius2<square(.78f)||radius2>square(1.24f)){++outliers;continue;}
    float angle=atan2f(py,px)*degreesPerRadian+180;
    ++hits[unsigned(angle/(360/sectors))%sectors];
  }
  uint16_t mask=0;
  for(unsigned i=0;i<sectors;++i)if(hits[i]>=2)mask|=1u<<i;
  return mask;
}

uint16_t Navigation::estimateArc() const{
  const Point a=points[0];
  Point b{},c{};
  float length=0,area=0;
  for(unsigned i=1;i<pointCount;++i){
    Point p{points[i].x-a.x,points[i].y-a.y};
    float distance=square(p.x)+square(p.y);
    if(distance>length){length=distance;b=p;}
  }
  for(unsigned i=1;i<pointCount;++i){
    Point p{points[i].x-a.x,points[i].y-a.y};
    float cross=b.x*p.y-b.y*p.x;
    if(fabsf(cross)>fabsf(area)){area=cross;c=p;}
  }
  if(length<square(minRadius)||fabsf(area)<length*.10f)return 0;
  float cLength=square(c.x)+square(c.y);
  Point center{(length*c.y-cLength*b.y)/(2*area),(cLength*b.x-length*c.x)/(2*area)};
  float radius=sqrtf(square(center.x)+square(center.y));
  if(radius<minRadius||radius>maxRadius)return 0;
  unsigned outliers;
  uint16_t mask=coveredSectors({calibrationVersion,{center.x+a.x,center.y+a.y},{radius,radius}},outliers);
  if(outliers*4>pointCount)return 0;
  if(mask==(1u<<sectors)-1)mask &= ~(1u<<(sectors-1));
  return mask;
}
#else
void Navigation::begin(){}
void Navigation::tick(){}
void Navigation::start(){}
bool Navigation::finish(){return false;}
#endif

String Navigation::info(){
  StaticJsonDocument<512>d;
  d["available"]=hardware.compassOk;
  d["calibrated"]=calibrated;
  d["calibrating"]=calibrating;
  d["samples"]=samples;
  d["heading_valid"]=headingValid;
  if(headingValid)d["magnetic_heading"]=heading;
#if defined(MM_BOARD_M9)
  d["calibration_progress"]=progress();
  d["calibration_ready"]=ready();
#endif
  d["note"]="Magnetic heading; hold device flat.";
  String s;
  serializeJson(d,s);
  return s;
}
