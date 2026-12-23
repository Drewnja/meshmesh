// The home screen editor (UiM9Home.inc): its tiles travel between two layouts and sway while they are arranged.
// Included by UiMotion.inc. The page says where every tile stands (also those outside the viewport); the compositor
// takes a tile's pixels from the drawn frame, or from the last one when the tile leaves, and puts them down moved and
// slightly turned. No tile is redrawn for it.
namespace grid {
constexpr int Items=AppEntriesMax,Radius=8,Right=314; // the scroll bar right of it is the new frame's
constexpr uint32_t SwayGap=40,SwayRest=60000;         // a frame of the sway; without keys it rests
constexpr float SwayTurn=.034f;                       // radians: 1.6 px at a tile's side
enum Look:uint8_t{Focused=1,Dimmed=2};
enum Blend:uint8_t{Solid,Mix,In,Out};
struct Tile{Rect at;bool seen=false;uint8_t look=0;};
struct Scene{Tile tile[Items];int8_t lifted=-1;};
Scene live,old;            // of this frame and of the last one
Rect from[Items],gone[Items];bool leaves[Items]; // where a tile starts; its pixels in the last frame when it leaves
uint8_t mixed[Items];      // Blend: a tile that only changes its look, comes or goes
int8_t top=-1;             // the tile above the others: the lifted one, also while it lands
bool swayOn=false;uint32_t swayAt=0;float angle[Items];
void begin(bool sway){live=Scene();cur.tiles=true;cur.sway=sway;}
void put(unsigned id,int x,int y,int w,int h,bool seen,uint8_t look,bool lifted=false){
 if(id>=unsigned(Items))return;
 live.tile[id].at={int16_t(x),int16_t(y),int16_t(w),int16_t(h)};live.tile[id].seen=seen;live.tile[id].look=look;
 if(lifted)live.lifted=id;
}
void settle(){if(cur.tiles)old=live;}
bool swayIn(const Frame& f,uint32_t now){
 return f.tiles&&f.sway&&!f.locked&&f.dialog.empty()&&mode==Full&&!final&&enabled()&&now-lastInput<SwayRest;
}
// The turn of every tile at this moment: each has its own phase and a slightly different pace. True: tiles sway.
bool prepare(uint32_t now){
 bool on=(a.kind==Idle||a.kind==Grid)&&swayIn(last,now);
 if(on&&!swayOn)swayAt=now;
 swayOn=on;if(!on){for(auto& v:angle)v=0;return false;}
 uint32_t t=now-swayAt;float amount=SwayTurn*min(1.f,t/250.f);
 for(int i=0;i<Items;i++)angle[i]=amount*sinf(t%60000*.001f*2*float(M_PI)*(2.9f+.23f*(i%4))+i*2.4f);
 return true;
}
// The place a lifted tile was taken from or goes to, as drawn by the page.
void slot(const Rect& at,int y,uint16_t* out){
 Span s=span(at,Radius,y);if(s.x1<=s.x0)return;
 Rect in={int16_t(at.x+1),int16_t(at.y+1),int16_t(at.w-2),int16_t(at.h-2)};Span i=span(in,Radius-1,y);
 for(int x=max(0,s.x0);x<min(Right,s.x1);x++)out[x]=i.has(x)?bar:line;
}
Rect slotOf(const Rect& lifted){return {int16_t(lifted.x+1),int16_t(lifted.y+5),int16_t(lifted.w-2),int16_t(lifted.h-1)};}
// Row y of the tiles: moving (e of the way) or at rest, turned by their angles; show and rise are the toast's.
void compose(int y,float e,float show,int rise,uint16_t* out){
 const bool moving=a.kind==Grid,toastRow=y>=ToastTop&&y<ToastTop+ToastRows&&!toastBox.empty();
 // Under a visible toast the canvas keeps the clean rows aside.
 auto clean=[](int row){return !toastBox.empty()&&row>=ToastTop&&row<ToastTop+ToastRows?toastUnder+(row-ToastTop)*W:g().getBuffer()+row*W;};
 for(int x=0;x<Right;x++)out[x]=bg;
 memcpy(out+Right,clean(y)+Right,(W-Right)*2);
 const uint32_t k=alpha(e);const int over=moving?top:live.lifted;
 auto paint=[&](int i){
  const Tile& t=live.tile[i];if(!t.seen&&!(moving&&leaves[i]))return;
  const uint8_t mix=moving?mixed[i]:uint8_t(Solid);
  const Rect& src=t.seen?t.at:gone[i];Rect p=!moving?t.at:mix==Out?from[i]:lerpRect(from[i],t.at,e);
  p.w=src.w;p.h=src.h;if(y<p.y-4||y>=p.bottom()+6)return;
  if(i==over){ // a shadow over the tiles under it
   Rect under={int16_t(p.x-2),int16_t(p.y+4),int16_t(p.w+4),int16_t(p.h+2)};Span s=span(under,Radius+2,y);
   for(int x=max(0,s.x0);x<min(Right,s.x1);x++)out[x]=darken(out[x],15);
  }
  // A small turn by shears of whole pixels: this row runs over a few rows of the tile, each a straight copy.
  const float turn=angle[i],mid=p.x+p.w*.5f-.5f,v=y+.5f-p.y,side=fabsf(turn)*(p.w*.5f+2);
  const bool flat=fabsf(turn)<.002f;
  for(int r=max(0,int(floorf(v-side)));r<=min(p.h-1,int(floorf(v+side)));r++){
   int x0=0,x1=Right;
   if(flat){if(r!=int(floorf(v)))continue;}
   else if(turn>0){x0=int(floorf(mid+(v-r-1)/turn))+1;x1=int(floorf(mid+(v-r)/turn))+1;}
   else{x0=int(ceilf(mid+(v-r)/turn));x1=int(ceilf(mid+(v-r-1)/turn));}
   const int in=inset(r,p.h,Radius),left=p.x-int(lroundf(turn*(r<37?-14:18))); // sideways the icon and the name move whole: the letters stay readable
   x0=max(max(0,x0),left+in);x1=min(min(Right,x1),left+p.w-in);
   const int row=src.y+r;if(x0>=x1||row<0||row>=H)continue;
   const int offset=x0-left,n=x1-x0;
   const uint16_t* px=(t.seen?clean(row):rowA(row))+src.x+offset;
   if(mix==Solid)memcpy(out+x0,px,n*2);
   else if(mix==Mix){
    const uint16_t* was=rowA(gone[i].y+r)+gone[i].x+offset;
    for(int x=0;x<n;x++)out[x0+x]=was[x]==px[x]?px[x]:blend(was[x],px[x],k);
   }else{
    const uint32_t part=mix==In?k:32-k;
    for(int x=0;x<n;x++)out[x0+x]=blend(out[x0+x],px[x],part);
   }
  }
 };
 if(live.lifted>=0)slot(slotOf(live.tile[live.lifted].at),y,out);
 for(int i=0;i<Items;i++)if(i!=over)paint(i);
 if(over>=0)paint(over);
 const int sy=y+rise;
 if(toastRow&&!toastHold&&sy<ToastTop+ToastRows){
  Span s=span(toastBox,6,sy);const uint16_t *B=g().getBuffer()+sy*W,*U=toastUnder+(sy-ToastTop)*W;const uint32_t part=alpha(show);
  for(int x=0;x<W;x++)if(s.has(x)||B[x]!=U[x])out[x]=blend(out[x],B[x],part);
 }
}
// True: the two frames are layouts of the editor and this decided what moves.
bool decide(uint32_t now,bool input,bool full);
}
