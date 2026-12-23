#include "BootSplash.h"
#if defined(MM_BOARD_M9)
#pragma GCC optimize("O2")
#include "Hardware.h"
#include "Version.h"
#include <math.h>
namespace splash {
namespace {
constexpr int Width=320,Height=240;
struct Point {float x,y;};
// RGB565 levels, not bytes: flat colours stay exact and only the glow is dithered.
struct Tone {float r,g,b;};
constexpr Tone tone(uint32_t v){return {float((v>>19)&31),float((v>>10)&63),float((v>>3)&31)};}
constexpr Tone Back=tone(0x080c11),Ink=tone(0xe4e9ee),Accent=tone(0x1fc2ae),Asleep=tone(0x215553),Link=tone(0x1a2c35),LinkLit=tone(0x1c6f68);
constexpr uint16_t pack(uint32_t v){return ((v>>8)&0xf800)|((v>>5)&0x07e0)|((v>>3)&0x1f);}

constexpr Point nodes[]={{100,126},{128,66},{160,108},{192,66},{220,126}};
constexpr int Nodes=5,Sides=Nodes-1;
constexpr uint8_t links[][2]={{0,2},{2,4},{1,3}};
constexpr float NodeRadius=7,Stroke=2.6f,Halo=19;

struct Side {Point from,step;float inverse,length,start;}; // step: the whole side
struct Letter {
  Side side[Sides],link[3];float length=0;
  static Side make(Point a,Point b,float start){
    Point d{b.x-a.x,b.y-a.y};float square=d.x*d.x+d.y*d.y;
    return {a,d,1/square,sqrtf(square),start};
  }
  Letter(){
    for(int i=0;i<Sides;i++){side[i]=make(nodes[i],nodes[i+1],length);length+=side[i].length;}
    for(int i=0;i<3;i++)link[i]=make(nodes[links[i][0]],nodes[links[i][1]],0);
  }
  Point at(float way) const{
    int i=0;while(i<Sides-1&&way>side[i].start+side[i].length)i++;
    float t=(way-side[i].start)/side[i].length;
    return {side[i].from.x+side[i].step.x*t,side[i].from.y+side[i].step.y*t};
  }
};
const Letter& letter(){static const Letter value;return value;}

inline float clamp01(float v){return v<0?0:v>1?1:v;}
// Squared distance to the part 0..until of a side.
inline float away(const Side& s,float px,float py,float until){
  float x=px-s.from.x,y=py-s.from.y,t=(x*s.step.x+y*s.step.y)*s.inverse;
  t=t<0?0:t>until?until:t;
  x-=s.step.x*t;y-=s.step.y*t;
  return x*x+y*y;
}
// Coverage of a pixel by a round shape, from the squared distance to its axis.
inline float cover(float square,float radius){
  if(square>=(radius+.5f)*(radius+.5f))return 0;
  if(radius>.5f&&square<=(radius-.5f)*(radius-.5f))return 1;
  return clamp01(radius+.5f-sqrtf(square));
}
inline void mix(Tone& c,const Tone& over,float a){c.r+=(over.r-c.r)*a;c.g+=(over.g-c.g)*a;c.b+=(over.b-c.b)*a;}
inline uint16_t pixel(const Tone& c){return uint16_t(int(c.r+.5f)<<11|int(c.g+.5f)<<5|int(c.b+.5f));}
// 8x8 ordered dither: 16-bit colour would show the glow as rings.
inline float threshold(int x,int y){
  int v=0,e=x^y;
  for(int i=0;i<3;i++)v=v<<2|((e>>i)&1)<<1|((y>>i)&1);
  return (v+.5f)/64;
}
inline Tone glow(int x,int y,float light){
  const float t=threshold(x,y);
  return {float(int(Back.r+Accent.r*light+t)),float(int(Back.g+Accent.g*light+t)),float(int(Back.b+Accent.b*light+t))};
}
}

void paint(uint16_t* frame,int x0,int y0,int w,int h,float at,bool done){
  const Letter& m=letter();
  const float way=clamp01(at)*m.length;
  const Point head=m.at(way);
  const int headX=int(head.x+.5f)-2,headY=int(head.y+.5f)-2;
  float until[Sides],woken[Nodes];
  bool packet=!done; // between nodes only
  for(int i=0;i<Sides;i++)until[i]=clamp01((way-m.side[i].start)/m.side[i].length);
  for(int i=0;i<Nodes;i++){
    float start=i<Sides?m.side[i].start:m.length;
    woken[i]=done?1:clamp01((way-start+NodeRadius)/NodeRadius); // lit when the light reaches its edge
    float dx=head.x-nodes[i].x,dy=head.y-nodes[i].y;
    if(dx*dx+dy*dy<(NodeRadius+4)*(NodeRadius+4))packet=false;
  }
  for(int y=y0;y<y0+h;y++){
    uint16_t* out=frame+y*Width;
    const float py=y+.5f,ay=(py-98)/112,ay2=1-ay*ay;
    for(int x=x0;x<x0+w;x++){
      const float px=x+.5f,ax=(px-160)/168;
      float light=ay2-ax*ax;
      const bool near=px>nodes[0].x-Halo-NodeRadius&&px<nodes[4].x+Halo+NodeRadius&&py>nodes[1].y-Halo-NodeRadius&&py<nodes[0].y+Halo+NodeRadius;
      if(light<=0){out[x]=pack(0x080c11);continue;}
      light*=light*.085f;
      if(!near){out[x]=pixel(glow(x,y,light));continue;}
      float all=1e6f,lit=1e6f,web=1e6f,rim=1e6f;int node=0;
      for(int i=0;i<Sides;i++){
        all=min(all,away(m.side[i],px,py,1));
        if(done||until[i]>0)lit=min(lit,away(m.side[i],px,py,done?1:until[i]));
      }
      for(int i=0;i<3;i++)web=min(web,away(m.link[i],px,py,1));
      for(int i=0;i<Nodes;i++){
        float dx=px-nodes[i].x,dy=py-nodes[i].y,d=dx*dx+dy*dy;
        if(d<rim){rim=d;node=i;}
        if(woken[i]>0&&d<(Halo+NodeRadius)*(Halo+NodeRadius)){float f=1-sqrtf(d)/(Halo+NodeRadius);light+=f*f*.42f*woken[i];}
      }
      if(lit<Halo*Halo){float f=1-sqrtf(lit)/Halo;light+=f*f*.30f;}
      Tone c=glow(x,y,light);
      if(float a=cover(web,.7f))mix(c,done?LinkLit:Link,a);
      if(float a=cover(all,Stroke))mix(c,Asleep,a);
      if(float a=cover(lit,Stroke))mix(c,Accent,a);
      if(float a=cover(rim,NodeRadius)){
        mix(c,Asleep,a);
        if(float inside=cover(rim,NodeRadius-2.4f))mix(c,Back,inside);
        if(float grown=woken[node]>0?cover(rim,NodeRadius*woken[node]):0)mix(c,Ink,grown);
      }
      // The packet on its way is a square of whole pixels.
      if(packet&&x>=headX&&x<headX+5&&y>=headY&&y<headY+5)c=Ink;
      out[x]=pixel(c);
    }
  }
}

namespace {
// The name in single-stroke letters with the pointed M of the mark. Coordinates: 22 px capitals, the line's middle.
struct Pen {
  Side strokes[40];uint8_t count=0;Point last{};
  void move(float x,float y){last={x,y};}
  void to(float x,float y){if(count<40)strokes[count++]=Letter::make(last,{x,y},0);last={x,y};}
  // Degrees clockwise from the right, as the screen's y goes down.
  void arc(float cx,float cy,float rx,float ry,float from,float turn,int parts,bool join){
    for(int i=join?1:0;i<=parts;i++){
      float a=(from+turn*i/parts)*float(M_PI)/180,x=cx+rx*cosf(a),y=cy+ry*sinf(a);
      if(i)to(x,y);else move(x,y);
    }
  }
};
constexpr int WordTop=161,LetterBox[]={-3,21,42,59,77};
constexpr float Pitch=84;
void word(uint16_t* frame){
  constexpr float Left=(Width-(Pitch+74))/2;
  for(int g=0;g<4;g++){
    Pen pen;
    if(g==0){pen.move(0,22);pen.to(0,0);pen.to(9,13);pen.to(18,0);pen.to(18,22);}
    else if(g==1){pen.move(24,14.5f);pen.to(39,14.5f);pen.arc(31.5f,14.5f,7.5f,7.5f,0,-318,18,true);}
    else if(g==2){pen.arc(50.5f,10.75f,4.6f,3.75f,-28,-242,10,false);pen.arc(50.5f,18.25f,5.1f,3.75f,-90,238,10,true);}
    else{pen.move(62,0);pen.to(62,22);pen.arc(68,13,6,6,180,180,10,false);pen.to(74,22);}
    for(int y=-3;y<=25;y++)for(int x=LetterBox[g];x<LetterBox[g+1];x++){
      float d=1e6f;
      for(int i=0;i<pen.count;i++)d=min(d,away(pen.strokes[i],x+.5f,y+.5f,1));
      float a=cover(d,1.55f);if(a<=0)continue;
      for(int half=0;half<2;half++){
        uint16_t& p=frame[(WordTop+y)*Width+int(Left)+int(Pitch)*half+x];
        Tone c{float(p>>11),float((p>>5)&63),float(p&31)};mix(c,half?Accent:Ink,a);p=pixel(c);
      }
    }
  }
}

// Digits of the small font with square dots: its own dot is a cross.
void version(){
  const char* value=MESHMM_VERSION;
  auto step=[](char c){return c=='.'?6:7;};
  int width=-2;for(const char* c=value;*c;c++)width+=step(*c);
  int x=(Width-width)/2;
  constexpr uint16_t color=pack(0x6b7884);
  hardware.font.setFont(u8g2_font_5x8_tf);
  for(const char* c=value;*c;x+=step(*c++)){
    if(*c=='.')hardware.canvas->fillRect(x+1,220,2,2,color);
    else hardware.text(x,222,String(*c),color);
  }
}

constexpr uint32_t FrameGap=14; // ms between frames
bool active=false;
float shown=0,wanted=0;
uint32_t beganAt=0,frameAt=0;
Stats counters;

void count(uint32_t us){counters.frames++;counters.frameUs+=us;counters.maxUs=max(counters.maxUs,us);}
void send(int x,int y,int w,int h){
  const uint16_t* pixels=hardware.canvas->getBuffer();
  hardware.panelBegin(x,y,w,h);
  for(int row=y;row<y+h;row++)hardware.panelRow(pixels+row*Width+x,w);
  hardware.panelEnd();
}
// Repaints what the light passes between two places on the letter.
void advance(float to){
  const uint32_t started=micros();
  const Letter& m=letter();
  const float from=shown*m.length,until=to*m.length;
  Point a=m.at(from),b=m.at(until);
  float left=min(a.x,b.x),right=max(a.x,b.x),top=min(a.y,b.y),bottom=max(a.y,b.y);
  for(int i=0;i<Nodes;i++){
    float start=i<Sides?m.side[i].start:m.length;
    if(start<from-1||start>until+NodeRadius+1)continue;
    left=min(left,nodes[i].x);right=max(right,nodes[i].x);top=min(top,nodes[i].y);bottom=max(bottom,nodes[i].y);
  }
  constexpr int Around=int(Halo+NodeRadius)+1;
  int x=int(left)-Around,y=int(top)-Around,w=int(right)+Around+2-x,h=int(bottom)+Around+2-y;
  paint(hardware.canvas->getBuffer(),x,y,w,h,to,false);send(x,y,w,h);
  shown=to;frameAt=millis();
  count(micros()-started);
}
void tick(){
  const uint32_t now=millis(),passed=now-frameAt;
  if(!active||passed<FrameGap)return;
  // After a long stage the light goes on from where it stood instead of jumping.
  const float next=shown+(wanted-shown)*min(1.f,min(passed,uint32_t(40))/90.f);
  if((next-shown)*letter().length>=.5f)advance(next);
}
}

const Stats& stats(){return counters;}
void begin(){
  const uint32_t started=micros();
  counters=Stats();counters.maxUs=4000;shown=wanted=0;
  uint16_t* frame=hardware.canvas->getBuffer();
  paint(frame,0,0,Width,Height,0,false);
  word(frame);
  version();
  hardware.flush();
  active=true;beganAt=frameAt=millis();
  counters.firstUs=micros()-started;
}
void step(uint8_t percent){
  if(!active)return;
  wanted=max(wanted,min(percent,uint8_t(100))/100.f);
  tick();
}
void wait(uint32_t ms){
  if(!active){delay(ms);return;}
  const uint32_t started=millis();
  for(;;){
    const uint32_t passed=millis()-started;
    if(passed>=ms)return;
    // A frame has to fit into what is left. delay(1) may return early in its tick, so the loop checks the time.
    if(ms-passed>counters.maxUs/1000+2)tick();
    if(millis()-started<ms)delay(1);
  }
}
void end(){
  if(!active)return;
  const uint32_t started=micros();
  constexpr int Around=int(Halo+NodeRadius)+1;
  constexpr int x=int(nodes[0].x)-Around,y=int(nodes[1].y)-Around,w=int(nodes[4].x)+Around+1-x,h=int(nodes[0].y)+Around+1-y;
  paint(hardware.canvas->getBuffer(),x,y,w,h,1,true);send(x,y,w,h);
  active=false;count(micros()-started);
  counters.shownMs=millis()-beganAt;
}
}
#endif
