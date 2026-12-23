// Interface motion on the 320x240 colour screens (M9, T-Deck): a compositor between the drawn frame and the panel.
// Included by Ui.cpp (namespace of the UI); not built for the T5 e-paper.
//
// The pages draw as before into the canvas (B, the new frame). The compositor keeps a copy of the panel's pixels and,
// when a motion starts, freezes what the panel shows as A (a motion that replaces another starts where it is).
// From the two frames and a few marks the pages leave while drawing (the focused row or card, a list's row geometry,
// an open dialog) it composes the frames between them row by row in internal RAM and sends only the rows that change.
// No page is redrawn during a motion, and every motion runs on millis(): a slow frame skips ahead.
//  - push / pop: the new page slides over the old one, which moves a third as far and darkens (iOS navigation);
//  - the focus glides from row to row (a damped spring), a list scrolls by one row under it;
//  - a dialog rises 14 px while it fades in, a toast slides up from the bottom;
//  - unlock lifts the lock screen; "reduced" motion uses fades only.
// The panel is written one frame per uiTick, so the radio and USB keep being served between frames. A full-screen
// frame is bus bound (320x240 at 40 MHz SPI, about 34 ms); local motions (focus, scroll, toast) send a band and reach
// the 60 fps cap. The same row diff makes ordinary redraws cheaper: unchanged rows are not sent at all.
// A key during a page or dialog motion does not cut it: the motion goes on over the redrawn B.
#include "Motion.h"
#if !defined(MM_UI_PREVIEW)
#include <esp_heap_caps.h>
#endif
namespace mo {
using namespace motion;
constexpr int W=320,H=240,Bar=21,Foot=220; // status bar rows 0..20, footer rows 220..239
enum Mode:uint8_t{Off=0,Reduced=1,Full=2};
uint8_t mode=Full;                 // NVS "meshmesh-ui"/"motion"
uint16_t* panel=nullptr;           // the panel's pixels, exactly as sent
uint16_t* shown=nullptr;           // A: the frame the motion leaves, frozen when it starts
uint16_t* prev=nullptr;            // the last drawn frame on the rows where the panel shows a composed one (held)
bool held[H],panelOk=false;        // panelOk: panel[] is known (the first frame goes out whole)
bool failed=false,inputFrame=false,final=false; // final: the farewell / power-off frame, never animated
int8_t intent=0;                   // change() during a key: +1 forward (push), -1 back (pop), 2 sideways fade
uint32_t lastFrame=0,frames=0,frameMs=0,sentRows=0;
alignas(16) uint16_t rowBuf[W];                // one composed row, on its way to the panel
#if defined(MM_M9_PANEL_LAB)
struct PanelStats {
 uint32_t frames=0, rows=0, lastRows=0, lastUs=0, maxUs=0, firstAt=0, lastAt=0;
 uint64_t frameUs=0, panelUs=0, pixels=0;
 uint32_t firstDmaChunk=0,maxGap=0,late=0;
};
PanelStats panelStats;
int stripeDirection=0;
uint8_t renderer=0;  // 0 original rows, 1 fast composition, 2 adaptive window
uint32_t framePixels=0;
uint16_t gapCounts[81]={};
bool sampling=false;

// Software pacing only. A deadline must never stall the radio loop.
uint32_t intervalUs=0,nextFrameUs=0,frameEdge=0;

#endif

struct Rect{
 int16_t x=0,y=0,w=0,h=0;
 bool empty()const{return w<=0||h<=0;}
 bool operator==(const Rect& o)const{return x==o.x&&y==o.y&&w==o.w&&h==o.h;}
 bool operator!=(const Rect& o)const{return !(*this==o);}
 int bottom()const{return y+h;}
};
enum Style:uint8_t{NoFocus,RowFocus,CardFocus};
// What a frame showed, for the decision between two frames.
struct Frame{
#if defined(MM_BOARD_M9)
 bool mapLayer=false,mapMove=false,mapFade=false;
 uint8_t mapScene=0,fileDepth=0;
 bool tiles=false,sway=false; // the home screen editor (UiM9Grid.inc); its tiles may sway
#endif
 int8_t page=-1;bool locked=false;int selected=0;
 Style style=NoFocus;Rect focus;uint8_t focusCount=0;uint8_t radius=7;
 Rect rows;int16_t pitch=0;uint8_t rowCount=0;bool rowsOk=true; // equal rows: the first one, the step and how many
 int16_t chatBottom=0;
 Rect dialog;uint8_t dialogR=10;
};
Frame cur,last;
int chatStep=0;
enum Kind:uint8_t{Idle,Push,Pop,Fade,LockWave,Unlock,Glide,Scroll,DialogIn,DialogOut,Camera,Grid};
struct Anim{
 Kind kind=Idle;Tween tw;
 Rect from,to,left;Style style=NoFocus;uint8_t radius=7; // glide: where it starts and ends; left: the card it leaves
 int16_t top=0,pitch=0,slots=0;int8_t dir=0;         // scroll: the strip of rows
 Rect dialog;uint8_t dialogR=10;                      // dialogs
 int16_t y0=0,y1=H;                                   // the rows the motion composes
 float v0=0;                                          // glide: the momentum it keeps when retargeted
};
Anim a;
// The toast: the band under it is kept before drawToast paints it (TU rows from ToastTop).
constexpr int ToastTop=181,ToastRows=37,ToastRise=10;
// A toast that appears with a page or focus motion waits for it (toastShownAt ahead of now: toastHold).
uint16_t* toastUnder=nullptr;Rect toastBox;uint32_t toastSeenAt=0,toastShownAt=0,toastEnd=0;bool toastHold=false;
bool toastComposed=false; // the panel shows a composed toast: one more frame brings B (glyphs may leave the box, as in Arabic)

uint16_t* buffer(size_t bytes){
#if defined(MM_UI_PREVIEW)
 return (uint16_t*)malloc(bytes);
#else
 return (uint16_t*)heap_caps_malloc(bytes,MALLOC_CAP_SPIRAM);
#endif
}
// About 480 KB of PSRAM; without it the canvas goes to the panel whole, as before.
bool allocate(){
 if(panel)return true;if(failed)return false;
 panel=buffer(W*H*2);shown=buffer(W*H*2);prev=buffer(W*H*2);toastUnder=buffer(W*ToastRows*2);
 if(!panel||!shown||!prev||!toastUnder){free(panel);free(shown);free(prev);free(toastUnder);panel=shown=prev=toastUnder=nullptr;failed=true;return false;}
 for(auto& h:held)h=false;panelOk=false;
 return true;
}
// Motion needs a lit screen at full clock; a dark screen is not drawn at all (uiTick).
bool enabled(){
#if defined(MM_BOARD_M9)
 if(energy::active)return false;
#endif
#if !defined(MM_UI_PREVIEW)
 if(getCpuFrequencyMhz()<160)return false;
#endif
 return mode!=Off&&panel;
}
#if defined(MM_UI_PREVIEW)
inline uint32_t usNow(){return millis()*1000;}
#else
inline uint32_t usNow(){return micros();}
#endif

// --- Marks left by the pages while drawing -------------------------------------------------------------------
void focusAt(int x,int y,int w,int h,Style s,int r){
 if(++cur.focusCount==1){cur.focus={int16_t(x),int16_t(y),int16_t(w),int16_t(h)};cur.style=s;cur.radius=r;}
}
// A list row or a tile row: equal rows at a constant step (tiles of one row repeat their y).
void rowAt(int x,int y,int w,int h){
 auto& f=cur;if(f.rowCount&&f.rows.y+(f.rowCount-1)*f.pitch==y&&f.rows.h==h)return; // the same tile row again
 if(!f.rowCount){f.rows={int16_t(x),int16_t(y),int16_t(w),int16_t(h)};f.rowCount=1;return;}
 if(f.rowCount==1){f.pitch=y-f.rows.y;if(f.pitch<h){f.rowsOk=false;}}
 else if(y!=f.rows.y+f.rowCount*f.pitch||h!=f.rows.h)f.rowsOk=false;
 if(f.rowCount<255)f.rowCount++;
}
void dialogAt(int x,int y,int w,int h,int r){cur.dialog={int16_t(x),int16_t(y),int16_t(w),int16_t(h)};cur.dialogR=r;}
void frameBegin(){cur=Frame();}

// --- Geometry ------------------------------------------------------------------------------------------------
// Inset of a rounded rectangle's row dy (0..h-1) at radius r: the corner circle, as fillRoundRect draws it closely.
inline int inset(int dy,int h,int r){
 int k=dy<r?r-1-dy:dy>=h-r?dy-(h-r):-1;if(k<0)return 0;
 float d=float(r)-sqrtf(float(r*r)-(k+.5f)*(k+.5f));return int(d+.5f);
}
// The columns [x0,x1) of a rounded rectangle on row y (empty outside it).
struct Span{int x0=0,x1=0;bool has(int x)const{return x>=x0&&x<x1;}};
inline Span span(const Rect& b,int r,int y){
 if(b.empty()||y<b.y||y>=b.bottom())return {};int i=inset(y-b.y,b.h,r);return {b.x+i,b.x+b.w-i};
}
Rect lerpRect(const Rect& p,const Rect& q,float e){return {int16_t(lerp(p.x,q.x,e)),int16_t(lerp(p.y,q.y,e)),int16_t(lerp(p.w,q.w,e)),int16_t(lerp(p.h,q.h,e))};}

// The frame without its focus: the focused row's highlight (cardHi and the accent bar) or the focused card's fill and
// ring (cardHi and accent) taken back to the plain look, by colour inside the focus rectangle.
inline uint16_t plain(uint16_t c,int x,int y,const Rect& f,Style s,int r=8){
 if(s==NoFocus||x<f.x||x>=f.x+f.w||y<f.y||y>=f.bottom())return c;
 if(s==RowFocus){if(c==cardHi)return bg;if(c==accent&&x<f.x+3)return bg;return c;}
 if(c==cardHi)return card;
 if(c==accent){Rect in={int16_t(f.x+3),int16_t(f.y+3),int16_t(f.w-6),int16_t(f.h-6)};if(!span(in,max(1,r-3),y).has(x))return card;} // the 2 px ring, a pixel to spare
 return c;
}
// The focus drawn at f over the plain row: rows light the background, cards light their own fill and wear the ring.
// A card's fill lights up (k of 32) inside its own outline.
void fill(uint16_t* row,int y,const Rect& f,int radius,uint32_t k){
 if(!k)return;Span o=span(f,radius,y);uint16_t c=blend(card,cardHi,k);
 for(int x=max(o.x0,0);x<min(o.x1,W);x++)if(row[x]==card)row[x]=c;
}
void lit(uint16_t* row,int y,const Rect& f,Style s,int radius){
 Span o=span(f,radius,y);if(o.x1<=o.x0)return;o.x0=max(o.x0,0);o.x1=min(o.x1,W);
 if(s==RowFocus){bool bar=y>=f.y+6&&y<f.bottom()-6;
  for(int x=o.x0;x<o.x1;x++){if(bar&&x<f.x+3)row[x]=accent;else if(row[x]==bg)row[x]=cardHi;}return;}
 Rect in={int16_t(f.x+2),int16_t(f.y+2),int16_t(f.w-4),int16_t(f.h-4)};Span i=span(in,max(1,radius-2),y);
 for(int x=o.x0;x<o.x1;x++)if(!i.has(x))row[x]=accent; // a card's focus: its ring (the fills cross-fade, see composeGlide)
}
// A bubble outline follows the actual bubble through the clipped chat viewport.
void bubbleOutline(int x,int y,int w,int h,int top,int bottom,float opacity){
 uint32_t k=alpha(opacity);if(!k)return;
 Rect outer={int16_t(x-2),int16_t(y-2),int16_t(w+4),int16_t(h+4)};
 Rect inner={int16_t(x),int16_t(y),int16_t(w),int16_t(h)};
 for(int row=max(top,y-2);row<min(bottom,y+h+2);row++){
  Span o=span(outer,10,row),i=span(inner,8,row);
  uint16_t* pixels=g().getBuffer()+row*W;
  for(int col=o.x0;col<o.x1;col++)
   if(!i.has(col))pixels[col]=blend(pixels[col],accent,k);
 }
}

// --- Rows ----------------------------------------------------------------------------------------------------
inline const uint16_t* rowA(int y){return shown+y*W;}
inline const uint16_t* rowB(int y){return toastHold&&y>=ToastTop&&y<ToastTop+ToastRows?toastUnder+(y-ToastTop)*W:g().getBuffer()+y*W;}
inline const uint16_t* rowPrev(int y){return held[y]?prev+y*W:panel+y*W;} // the last drawn frame (B of the last present)
#if defined(MM_BOARD_M9)
#include "UiM9Camera.inc"
#endif
inline uint16_t darken(uint16_t c,uint32_t a){return a?blend(c,0,a):c;}
#if defined(MM_BOARD_M9)
#include "UiM9Grid.inc"
#endif

// Shared by every row and every DMA stripe of a page transition. Only the UI task composes pages.
struct PageMix {
 Kind kind=Idle;float progress=-1;
 int edge=0,shift=0;uint32_t dim=0,opacity=0;
 void prepare(Kind next,float e){
  if(next==kind&&e==progress)return;
  kind=next;progress=e;
  if(kind==Fade){opacity=alpha(e);return;}
  opacity=alpha(e<.5f?e*2:e*2-1);
  float m=kind==Push?e:1-e;
  edge=lerp(W,0,m);shift=lerp(0,W*3/10,m);dim=alpha(.22f*m);
 }
};
inline uint16_t pageShade(uint16_t c,uint32_t scale){
 // blend(c,0,32-scale), with one multiply on the separated RGB565 channels.
 uint32_t f=(c|uint32_t(c)<<16)&0x07E0F81F;
 uint32_t r=((f*scale)>>5)&0x07E0F81F;
 return uint16_t(r|(r>>16));
}
void composePage(int y,float e,uint16_t* out,int left=0,int right=W){
 static PageMix mix;
 mix.prepare(a.kind,e);
 const uint16_t *A=rowA(y),*B=rowB(y);
 if(y<Bar||a.kind==Fade){
  if(!memcmp(A+left,B+left,(right-left)*2)){memcpy(out+left,B+left,(right-left)*2);return;}
  uint32_t k=mix.opacity;
  if(a.kind==Fade){
   if(!k||k==32)memcpy(out+left,(k?B:A)+left,(right-left)*2);
#if defined(MM_M9_PANEL_LAB)
   else if(renderer){
    // Two pixels per aligned load. Flat spans reuse the previous pair;
    // a glyph no longer triggers several overlapping PSRAM comparisons.
    uint32_t lastA=0,lastB=0,result=0;
    int x=left;
    if((x&1)&&x<right){out[x]=blend(A[x],B[x],k);++x;}
    for(;x+1<right;x+=2){
     uint32_t aa,bb;
     memcpy(&aa,__builtin_assume_aligned(A+x,4),4);
     memcpy(&bb,__builtin_assume_aligned(B+x,4),4);
     if(aa!=lastA||bb!=lastB){
      lastA=aa;lastB=bb;
      result=aa==bb?aa:uint32_t(blend(aa,bb,k))|(uint32_t(blend(aa>>16,bb>>16,k))<<16);
     }
     memcpy(__builtin_assume_aligned(out+x,4),&result,4);
    }
    if(x<right)out[x]=blend(A[x],B[x],k);
   }
#endif
   else for(int x=left;x<right;x++)out[x]=blend(A[x],B[x],k);
   return;
  }
  // The status bar: the old title fades into the bar, then the new one out of it (no double title); the parts both
  // pages share (clock, battery, signal) stay.
  bool first=e<.5f;
  for(int x=left;x<right;x++)out[x]=A[x]==B[x]?B[x]:first?blend(A[x],bar,k):blend(bar,B[x],k);
  return;
 }
 bool push=a.kind==Push;
 // push: B enters from the right over A, which drifts 30% to the left and darkens; pop: A leaves to the right
 // and uncovers B, which comes back from 30% to the left.
 const uint16_t *top=push?B:A,*under=push?A:B;
 int edge=mix.edge,shift=mix.shift;uint32_t dim=mix.dim;
 int start=max(left,edge);
 if(start<right)memcpy(out+start,top+start-edge,(right-start)*2);
 int soft=constrain(edge-8,left,right);
 if(dim){
  uint32_t scale=32-dim;
  for(int x=left;x<soft;x++)out[x]=pageShade(under[x+shift],scale);
 }else if(soft>left)memcpy(out+left,under+left+shift,(soft-left)*2);
 for(int x=soft;x<min(edge,right);x++)out[x]=darken(under[x+shift],min<uint32_t>(32,dim+(edge<W?uint32_t(9-(edge-x)):0))); // a soft shadow along the edge
}
#if defined(MM_BOARD_M9)
// The lock icon is the centre of a circular wipe. Compute the chord once per
// scanline. Only a narrow annulus needs colour interpolation, even at full size.
void composeLock(int y,float e,uint16_t* out){
 constexpr int cx=W/2,cy=200;
 const int dy=y-cy,dy2=dy*dy;
 const float r=9+266*e;
 const int lift=lerp(11,0,min(1.f,e*1.65f));
 const uint16_t *old=rowA(y),*next=rowB(max(0,y-lift));
 auto chord=[&](float radius){
  return radius>0&&radius*radius>dy2?int(sqrtf(radius*radius-dy2)+.5f):0;
 };
 int half=min(cx,chord(r)),left=cx-half,right=cx+half;
 if(left)memcpy(out,old,left*2);
 if(half)memcpy(out+left,next+left,half*4);
 if(right<W)memcpy(out+right,old+right,(W-right)*2);
 // A fine glint leads the front. Behind it a softer violet echo falls away.
 auto band=[&](float radius,int width,uint16_t color,unsigned opacity){
  if(!opacity||radius<=0)return;
  int outer=min(cx,chord(radius+width)),inner=min(cx,chord(radius-width));
  if(inner>=outer)return;
  float k=1.f/(2*radius*width);
  for(int dx=inner;dx<outer;dx++){
   float dist=fabsf((dx+.5f)*(dx+.5f)+dy2-radius*radius)*k;
   unsigned v=unsigned(opacity*max(0.f,1.f-dist)+.5f);
   int x=cx+dx,l=cx-1-dx;
   out[x]=blend(out[x],color,v);out[l]=blend(out[l],color,v);
  }
 };
 float glow=min(1.f,(1-e)*3.f);
 band(r-10-17*e,9,violet,alpha(.32f*glow));
 band(r,6,accent,alpha(.62f*glow));
 band(r,1,ink,alpha(.94f*glow));
}
#endif
void composeUnlock(int y,float e,uint16_t* out){
 const uint16_t *B=rowB(y);
 if(y<Bar){const uint16_t* A=rowA(y);uint32_t k=alpha(e);for(int x=0;x<W;x++)out[x]=blend(A[x],B[x],k);return;}
 int lift=lerp(0,H,e),sy=y+lift; // the lock screen rises off the top; the page under it brightens (by 70%)
 if(sy<H){const uint16_t* A=rowA(sy);memcpy(out,A,W*2);if(sy>=H-6){uint32_t s=uint32_t(H-sy)*2;for(int x=0;x<W;x++)out[x]=blend(out[x],line,min<uint32_t>(s,12));}return;}
 uint32_t dim=alpha(.4f*max(0.f,1-e/.7f));if(!dim){memcpy(out,B,W*2);return;}for(int x=0;x<W;x++)out[x]=darken(B[x],dim);
}
// Rows: the highlight slides. Cards: the ring slides while the old card's fill dims and the new one's lights up.
void composeGlide(int y,float e,uint16_t* out){
 const uint16_t* B=rowB(y);const Rect& f=a.to;
#if defined(MM_M9_PANEL_LAB)
 if(renderer){
  memcpy(out,B,W*2);
  if(y>=f.y&&y<f.bottom())for(int x=max(0,int(f.x));x<min(W,f.x+f.w);x++)out[x]=plain(B[x],x,y,f,a.style,a.radius);
 }else
#endif
 if(y>=f.y&&y<f.bottom())for(int x=0;x<W;x++)out[x]=plain(B[x],x,y,f,a.style,a.radius);else memcpy(out,B,W*2);
 if(a.style==CardFocus){float k=min(1.f,max(0.f,e));fill(out,y,a.left,a.radius,alpha(1-k));fill(out,y,a.to,a.radius,alpha(k));}
 lit(out,y,lerpRect(a.from,a.to,e),a.style,a.radius);
}
// The list as a strip of its rows: A's row that leaves, then B's rows (or B's rows, then A's row): the window slides
// one row over it while the focus stays where it is.
void composeScroll(int y,float e,uint16_t* out){
 const uint16_t* B=rowB(y);int v=y-a.top+lerp(a.dir>0?0:a.pitch,a.dir>0?a.pitch:0,e);int span=a.slots*a.pitch;
 const uint16_t* src;int sy;bool fromB=true;
 if(a.dir>0){if(v<a.pitch){sy=a.top+v;src=rowA(sy);fromB=false;}else{sy=a.top+v-a.pitch;src=rowB(sy);}}
 else{if(v<span){sy=a.top+v;src=rowB(sy);}else{sy=a.top+v-a.pitch;src=rowA(sy);fromB=false;}}
#if defined(MM_M9_PANEL_LAB)
 if(renderer){
  memcpy(out,src,314*2);
  if(fromB&&sy>=a.to.y&&sy<a.to.bottom())
   for(int x=max(0,int(a.to.x));x<min(314,a.to.x+a.to.w);x++)out[x]=plain(src[x],x,sy,a.to,a.style,a.radius);
 }else
#endif
 for(int x=0;x<314;x++)out[x]=fromB?plain(src[x],x,sy,a.to,a.style,a.radius):src[x];
 memcpy(out+314,B+314,(W-314)*2); // the scroll bar is B's
 if(a.style==CardFocus)fill(out,y,a.to,a.radius,32);
 lit(out,y,a.to,a.style,a.radius);
}
void composeDialog(int y,float e,uint16_t* out){
 const uint16_t *A=rowA(y),*B=rowB(y);bool in=a.kind==DialogIn;
 // in: A is the page, B the dimmed page with the dialog, which rises 14 px (full motion) as it fades in;
 // out: A has the dialog, B is the page again; the dialog just fades where it is (as iOS alerts do).
 float m=in?e:1-e;uint32_t k=alpha(e);
 int rise=in&&mode==Full?lerp(14,0,e):0;float show=in?min(1.f,e*1.6f):1-e;uint32_t ka=alpha(show);
 const uint16_t* page=in?A:B;const uint16_t* box=nullptr;int sy=y-rise;if(sy>=0&&sy<H)box=in?rowB(sy):rowA(sy);
 Span u=span(a.dialog,a.dialogR,y),d=box?span(a.dialog,a.dialogR,sy):Span();uint32_t km=alpha(in?max(m,show):m); // the dim under the box leads its text
 for(int x=0;x<W;x++){
  uint16_t base=u.has(x)?blend(page[x],half(page[x]),km):blend(A[x],B[x],k);
  out[x]=d.has(x)?blend(base,box[x],ka):base;
 }
}
// The toast slides up while it fades in, and fades out where it is.
bool toastMoving(uint32_t now,float& show,int& rise){
 if(!toastShownAt||toastBox.empty())return false;
 if(now-toastShownAt<240){float e=EaseOut((now-toastShownAt)/240.f);show=min(1.f,e*1.4f);rise=mode==Full?lerp(ToastRise,0,e):0;return true;}
 if(int32_t(toastEnd-now)>0&&toastEnd-now<200){show=Ease((toastEnd-now)/200.f);rise=0;return true;}
 return false;
}
void composeToast(int y,float show,int rise,uint16_t* out){
 const uint16_t* U=toastUnder+(y-ToastTop)*W;memcpy(out,U,W*2);int sy=y+rise;if(sy>=H)return;
 const uint16_t* B=rowB(sy);uint32_t k=alpha(show);
 Span s=span(toastBox,6,sy);for(int x=max(0,s.x0);x<min(W,s.x1);x++)out[x]=blend(U[x],B[x],k);
}

// --- Frames --------------------------------------------------------------------------------------------------
float eased(uint32_t now){
 float r=a.tw.raw(now);
 switch(a.kind){
  case Glide:case Scroll:{float s=spring(r*a.tw.ms/1000.f,.82f,a.kind==Scroll?.30f:.26f,a.v0);return r>=1?1:s;}
  case Camera:case Push:case Pop:case Unlock:return Ease(r); // of the curves that settle softly, the smallest step per frame at ~27 fps
  case DialogIn:case Grid:return Navigate(r);
  case DialogOut:return EaseOut(r);
  default:return EaseInOut(r);
 }
}
bool toastWaits(uint32_t now){return toastShownAt&&int32_t(toastShownAt-now)>0;}
// One frame: the motion's rows composed, the toast band composed, every other row is B; a row goes out only when it
// differs from what the panel shows. Rows go out in windows of consecutive rows; a row that needs nothing closes it.
#if defined(MM_BOARD_M9)
#include "UiM9Mute.inc"
// Set only for a synchronous frame. The shade supplies source rows directly
// to the same diff/DMA path as ordinary transitions.
const uint16_t* (*sheetRow)(int,uint16_t*)=nullptr;
#endif
void frame(uint32_t now,bool intermediate=false){
 uint32_t began=usNow();lastFrame=now;
#if defined(MM_BOARD_M9)
 // The settling frame of a page transition still has to restore every row.
 bool wasIdle=a.kind==Idle;
#endif
 if(a.kind!=Idle&&a.tw.done(now))a.kind=Idle; // the end: B as it is, through the row diff below
 toastHold=toastWaits(now);
 float e=a.kind!=Idle?eased(now):1;
#if defined(MM_BOARD_M9)
 if(a.kind==Camera)camera::prepare(e);
 const bool swaying=grid::prepare(now)&&a.kind==Idle; // the editor's tiles at rest
 bool soundOnly=intermediate&&panelOk&&wasIdle&&toastBox.empty()&&soundHud::moving(now);
 bool soundOverlay=soundHud::paint(now);
#endif
 float show=1;int rise=0;bool toastNow=a.kind==Idle&&!toastHold&&toastMoving(now,show,rise);
 toastComposed=toastNow;
 int open=-1,sent=0; // the first row of the open window, or -1
#if defined(MM_M9_PANEL_LAB)
 int x0=0,x1=W,windows=0,narrow=0;
 framePixels=0;
 frameEdge=hardware.panelTeEdges();
 if(intervalUs){
  int32_t slip=int32_t(began-nextFrameUs);
  // Keep the 50 FPS phase across scheduler jitter, but never repay a
  // missed deadline with a burst of frames.
  int32_t tolerance=renderer?int32_t(intervalUs/5):2000;
  nextFrameUs=(slip>=0&&slip<tolerance?nextFrameUs:began)+intervalUs;
 }
 uint32_t panelUs=0;
 auto panelCall=[&](auto write){uint32_t at=usNow();write();panelUs+=usNow()-at;};
#else
 auto panelCall=[](auto write){write();};
#endif
 auto close=[&](){if(open>=0){panelCall([&]{hardware.panelEnd();});open=-1;}};
#if defined(MM_M9_PANEL_LAB)
 // Landscape MADCTL swaps the address axes. Try both gate scan directions.
 // A 32-pixel strip is an exact divisor of both the screen and the DMA chunk.
 if(stripeDirection&&hardware.panelDmaOn()&&a.y0==0&&a.y1==H&&
    (a.kind==Push||a.kind==Pop||a.kind==Fade)){
  constexpr int band=32;
  for(int off=0;off<W;off+=band){
   int x=stripeDirection>0?off:W-off-band;
   panelCall([&]{hardware.panelBegin(x,0,band,H);});
   for(int y=0;y<H;y++){
    composePage(y,e,rowBuf,x,x+band);
    memcpy(panel+y*W+x,rowBuf+x,band*2);
    panelCall([&]{hardware.panelRow(rowBuf+x,band);});
   }
   panelCall([&]{hardware.panelEnd();});
  }
  sent=H;framePixels=W*H;
 }else
#endif
 for(int y=0;y<H;y++){
#if defined(MM_BOARD_M9)
  if(soundOnly&&soundOverlay&&(y<soundHud::Top||y>=soundHud::Bottom))continue;
#endif
  bool composed=(a.kind!=Idle&&y>=a.y0&&y<a.y1)||(toastNow&&y>=ToastTop&&y<ToastTop+ToastRows);
  const uint16_t* px=rowBuf;
#if defined(MM_BOARD_M9)
  if(y>=65&&y<Foot&&(a.kind==Grid||swaying)){composed=true;grid::compose(y,e,show,rise,rowBuf);}else
#endif
#if defined(MM_BOARD_M9)
  if(sheetRow)px=sheetRow(y,rowBuf);
  else
#endif
  if(!composed)px=rowB(y);
  else if(a.kind==Push||a.kind==Pop||a.kind==Fade){
   composePage(y,e,rowBuf);
#if defined(MM_UI_PREVIEW) && defined(MM_BOARD_M9)
   // A strip boundary can cross the moving shadow. Check every rendered row.
   alignas(4) uint16_t striped[W];
   for(int x=W-32;x>=0;x-=32)composePage(y,e,striped,x,x+32);
   if(memcmp(rowBuf,striped,sizeof striped))abort();
#endif
  }
#if defined(MM_BOARD_M9)
  else if(a.kind==LockWave)composeLock(y,e,rowBuf);
  else if(a.kind==Camera)camera::compose(y,rowBuf);
#endif
  else if(a.kind==Unlock)composeUnlock(y,e,rowBuf);
  else if(a.kind==Glide)composeGlide(y,e,rowBuf);
  else if(a.kind==Scroll)composeScroll(y,e,rowBuf);
  else if(a.kind==DialogIn||a.kind==DialogOut)composeDialog(y,e,rowBuf);
  else composeToast(y,show,rise,rowBuf);
  uint16_t* p=panel+y*W;
  if(panelOk&&!memcmp(p,px,W*2)){close();continue;} // already there (unchanged, or a part at rest)
#if defined(MM_M9_PANEL_LAB)
  if(renderer==2&&panelOk){
   // Find unchanged margins in 16-pixel blocks. Keep a window open
   // across rows even when the changed span subsequently shrinks.
   int l=0,r=W;
   while(l+16<r&&!memcmp(p+l,px+l,32))l+=16;
   while(r-16>l&&!memcmp(p+r-16,px+r-16,32))r-=16;
   // Reopen only when several consecutive lines justify a narrower
   // transfer. One isolated glyph must not fragment an entire window.
   narrow=(open>=0&&x1-x0-(r-l)>=96)?narrow+1:0;
   if(open>=0&&(l<x0||r>x1||(windows<24&&narrow>=3)))close();
   if(open<0){
    // Pad moving edges and cap re-addressing on irregular artwork.
    narrow=0;x0=max(0,l-16);x1=min(W,r+16);
    if(++windows>24||x1-x0>=W-48){x0=0;x1=W;}
   }
   memcpy(p+l,px+l,(r-l)*2);
   panelCall([&]{
    if(open<0){open=y;hardware.panelBegin(x0,y,x1-x0,H-y);}
    hardware.panelRow(px+x0,x1-x0);
   });
   framePixels+=x1-x0;sent++;continue;
  }
  framePixels+=W;
#endif
  memcpy(p,px,W*2);
  panelCall([&]{
   if(open<0){open=y;hardware.panelBegin(0,y,W,H-y);} // the window runs to the bottom; the rows stop where it closes
   hardware.panelRow(px,W);
  });
  sent++;
 }
 close();
#if defined(MM_BOARD_M9)
 if(soundOverlay)soundHud::restore();
#endif
 panelOk=true;sentRows+=sent;frames++;
 uint32_t elapsed=usNow()-began;
 frameMs=elapsed/1000;
#if defined(MM_M9_PANEL_LAB)
 if(sent){
  if(!panelStats.frames)panelStats.firstAt=began;
  else{
   uint32_t gap=began-panelStats.lastAt;
   if(sampling)++gapCounts[min<uint32_t>(80,(gap+999)/1000)];
   panelStats.maxGap=max(panelStats.maxGap,gap);
   if(gap>25000)panelStats.late++;
  }
  panelStats.lastAt=began;
  panelStats.pixels+=framePixels;
  panelStats.frames++;
  panelStats.rows+=sent;
  panelStats.lastRows=sent;
  panelStats.lastUs=elapsed;
  panelStats.maxUs=max(panelStats.maxUs,elapsed);
  panelStats.frameUs+=elapsed;
  panelStats.panelUs+=panelUs;
 }
#endif
}
// After a present: the rows where the panel will show composed frames keep the drawn frame (the next decision
// compares with it, and a list that scrolls again scrolls on from it).
void hold(uint32_t now){
 const uint16_t* B=g().getBuffer();float s;int r;
 bool band=!toastBox.empty()&&(toastWaits(now)||toastMoving(now,s,r));
 for(int y=0;y<H;y++){
  bool h=(a.kind!=Idle&&y>=a.y0&&y<a.y1)||(band&&y>=ToastTop&&y<ToastTop+ToastRows);
#if defined(MM_BOARD_M9)
  h|=cur.tiles&&y>=Bar&&y<Foot; // the panel shows them swaying
#endif
  if(h)memcpy(prev+y*W,B+y*W,W*2);held[y]=h;
 }
}

// Rows of B and A in the list strip are the same once both lose their focus: shifted by dir slots.
bool shiftedRows(const Frame& p,const Frame& q,int dir,int top,int slots,int pitch){
 const uint16_t* bufB=g().getBuffer();
 for(int j=0;j<slots-1;j++){int ja=dir>0?j+1:j,jb=dir>0?j:j+1;
  for(int dy=0;dy<pitch;dy++){int ya=top+ja*pitch+dy,yb=top+jb*pitch+dy;if(ya>=Foot||yb>=Foot)return false;
   // A focused list row may change its text too (colour, bold value, arrows): those rows are not compared.
   if((p.style==RowFocus&&ya>=p.focus.y-2&&ya<p.focus.bottom()+2)||(q.style==RowFocus&&yb>=q.focus.y-2&&yb<q.focus.bottom()+2))continue;
   const uint16_t *ra=rowPrev(ya),*rb=bufB+yb*W;
   for(int x=0;x<314;x++){uint16_t u=ra[x],v=rb[x];if(u==v&&u!=cardHi&&u!=accent)continue; // plain() changes only these two
    if(plain(u,x,ya,p.focus,p.style,p.radius)!=plain(v,x,yb,q.focus,q.style,q.radius))return false;}}
 }
 return true;
}
void start(Kind k,uint32_t now,uint16_t ms){a.kind=k;a.tw.begin(now-12,ms);a.y0=0;a.y1=H;a.v0=0;} // -12: the first frame already moves
// Between the last frame and this one: which motion, if any, connects them.
// A motion under way goes on over a redrawn B (new data on the same page) unless the frame no longer fits it.
void keepOrStop(){
 if(a.kind==Idle)return;
 bool same=cur.page==last.page&&cur.locked==last.locked&&cur.dialog.empty()==last.dialog.empty();
 bool fits=a.kind==Glide||a.kind==Scroll?cur.focusCount==1&&cur.focus==a.to&&cur.style==a.style&&(a.kind==Glide||(cur.rows==last.rows&&cur.selected==last.selected)):true;
 if(!same||!fits)a.kind=Idle;
}
#if defined(MM_BOARD_M9)
// The editor's tiles: a new order or a lifted tile moves them; one that is hidden, shown or gets the focus fades where
// it stands. Tiles at rest (no sway: battery saver) leave a pure scroll and the focus to the list motions below.
bool grid::decide(uint32_t now,bool input,bool full){
 if(!cur.tiles||!last.tiles)return false;
 const bool sway=swayIn(cur,now);
 bool moved=false,looks=false,focus=false,shift=live.lifted<0&&old.lifted<0;int dy=0;bool first=true;
 for(int i=0;i<Items;i++){
  const Rect &p=old.tile[i].at,&q=live.tile[i].at;if(p.empty()&&q.empty())continue;
  if(p.empty()!=q.empty()){moved=true;shift=false;continue;}
  uint8_t look=old.tile[i].look^live.tile[i].look;looks|=(look&Dimmed)!=0;focus|=(look&Focused)!=0;
  if(p!=q)moved=true;
  if(first){dy=q.y-p.y;first=false;}
  if(p.x!=q.x||p.w!=q.w||q.y-p.y!=dy)shift=false;
 }
 bool running=a.kind==Grid&&!a.tw.done(now);
 if(!moved&&!looks&&!(sway&&focus))return false;
 if(!input){if(moved&&a.kind==Grid)a.kind=Idle;return moved;}
 if(!full||(!moved&&!sway)){
  if(running&&!moved)return true;
  mo::start(Fade,now,full?170:130);a.y0=Bar;a.y1=Foot;return true;
 }
 if(shift&&!running&&!sway)return false;
 float e=running?eased(now):1;
 for(int i=0;i<Items;i++){
  const Tile &p=old.tile[i],&q=live.tile[i];Rect here=running&&!p.at.empty()?lerpRect(from[i],p.at,e):p.at;
  from[i]=here.empty()?q.at:here;leaves[i]=p.seen&&!q.seen;gone[i]=p.at;
  mixed[i]=q.at.empty()?Out:p.at.empty()?In:p.seen&&q.seen&&p.look!=q.look&&p.at.w==q.at.w&&p.at.h==q.at.h?Mix:Solid;
 }
 top=live.lifted>=0?live.lifted:old.lifted;
 mo::start(Grid,now,live.lifted!=old.lifted||!moved?200:280);a.y0=65;a.y1=Foot;return true;
}
#endif
void decideMotion(uint32_t now);
// A new motion freezes its A: what the panel shows (a page motion that replaces another starts where that one is),
// or for a list scroll the last drawn frame (a list that scrolls again scrolls on from where it was going).
void decide(uint32_t now){
 Kind before=a.kind;uint32_t at=a.tw.start;decideMotion(now);
 if(a.kind==before&&a.tw.start==at){keepOrStop();return;}
 if(a.kind!=Idle&&a.kind!=Glide&&a.kind!=Camera)for(int y=a.y0;y<a.y1;y++)memcpy(shown+y*W,a.kind==Scroll||a.kind==Grid?rowPrev(y):panel+y*W,W*2);
}
void decideMotion(uint32_t now){
 int step=chatStep;chatStep=0;
 bool input=inputFrame;inputFrame=false;int8_t dir=intent;intent=0;
 if(!enabled()||final){a.kind=Idle;return;}
 bool full=mode==Full;
 if(last.page<0)return;
 if(cur.locked!=last.locked){
  if(!input)return;
#if defined(MM_BOARD_M9)
  if(cur.locked&&full)start(LockWave,now,410);
  else
#endif
  if(cur.locked)start(Fade,now,200);else if(full)start(Unlock,now,380);else start(Fade,now,220);
  return;
 }
 if(cur.locked)return;
 if(cur.page!=last.page){
  if(!input)return; // a page the device opened by itself (a timeout, a game invitation) just appears
  if(!full||dir==2||!dir)start(Fade,now,180);else start(dir>0?Push:Pop,now,dir>0?340:300);
  return;
 }
 if(cur.dialog.empty()!=last.dialog.empty()){
  bool in=!cur.dialog.empty();a.dialog=in?cur.dialog:last.dialog;a.dialogR=in?cur.dialogR:last.dialogR;
  start(in?DialogIn:DialogOut,now,in?(full?260:180):150);return;
 }
#if defined(MM_BOARD_M9)
 if((cur.page==FilesView||cur.page==AdvancedView||cur.page==WardriveView)&&input&&cur.fileDepth!=last.fileDepth){
  start(!full?Fade:cur.fileDepth>last.fileDepth?Push:Pop,now,full?230:130);
  a.y0=Bar;a.y1=Foot;return;
 }
 if(cur.tiles!=last.tiles){a.kind=Idle;return;} // begin or finish arranging in place
 if(grid::decide(now,input,full))return;
 if(cur.page==Map||cur.page==TraceView){
  if(cur.mapScene!=last.mapScene||cur.mapFade||cur.mapMove){
   bool moving=full&&cur.mapMove&&cur.mapScene==last.mapScene;
   start(moving?Camera:Fade,now,moving?(camera::dz?280:215):135);
   a.y0=Bar;a.y1=Foot;return;
  }
  if(a.kind==Camera&&!cur.mapLayer)a.kind=Idle;
 }
#endif
 if(step&&!full&&cur.page==Chat&&cur.dialog.empty()&&cur.chatBottom){
  start(Fade,now,110);a.y0=39;a.y1=min(last.chatBottom,cur.chatBottom);
  return;
 }
 if(a.kind!=Idle&&a.kind!=Glide&&a.kind!=Scroll&&!a.tw.done(now))return; // a key during a page or dialog motion: it goes on over the new B
 if(!input||!full||(!cur.dialog.empty()&&cur.page!=Map
#if defined(MM_BOARD_M9)
 &&cur.page!=FilesView
#endif
 ))return;
 if(cur.focusCount!=1||last.focusCount!=1||cur.style!=last.style)return;
 if(cur.focus!=last.focus){
  Rect from=last.focus;float v0=0;
  if(a.kind==Glide&&a.style==cur.style&&!a.tw.done(now)&&now-a.tw.start>=10){
   // Retarget from where it is now, keeping its momentum (a held key glides on instead of stopping at each row).
   float e1=eased(now),e0=eased(now-10);from=lerpRect(a.from,a.to,e1);
   float vx=(a.to.x-a.from.x)*(e1-e0)*100,vy=(a.to.y-a.from.y)*(e1-e0)*100; // px per second
   float dx=cur.focus.x-from.x,dy=cur.focus.y-from.y,d2=dx*dx+dy*dy;
   if(d2>1)v0=max(-4.f,min(12.f,(vx*dx+vy*dy)/d2));
  }
  a.from=from;a.left=last.focus;a.to=cur.focus;a.style=cur.style;a.radius=cur.radius;
  start(Glide,now,cur.style==CardFocus?300:260);a.v0=v0;
  a.y0=max<int>(Bar,min(min(from.y,a.to.y),a.left.y)-2);a.y1=min<int>(Foot,max(max(from.bottom(),a.to.bottom()),a.left.bottom())+2);
  return;
 }
 // Same focus, another item: the list scrolled one row under it.
 if(cur.selected==last.selected||!cur.rowsOk||!last.rowsOk||cur.rowCount<2||cur.rowCount!=last.rowCount||cur.pitch!=last.pitch||!(cur.rows==last.rows))return;
 int pad=min(4,cur.pitch-cur.rows.h),top=cur.rows.y-pad,slots=cur.rowCount,pitch=cur.pitch;
 if(top<Bar||top+slots*pitch>Foot)return;
 for(int dir2:{1,-1})if(shiftedRows(last,cur,dir2,top,slots,pitch)){
  a.top=top;a.pitch=pitch;a.slots=slots;a.dir=dir2;a.to=cur.focus;a.style=cur.style;a.radius=cur.radius;
  start(Scroll,now,300);a.y0=top;a.y1=top+slots*pitch;return;
 }
}
} // namespace mo

// --- Hooks for Ui.cpp ------------------------------------------------------------------------------------------
// After a page and its overlays are drawn: decide and send the first frame (the panel shows the rest from uiTick).
void motionPresent(){
 if(!mo::allocate()){hardware.flush();return;}
 mo::cur.page=int8_t(page);mo::cur.locked=locked;mo::cur.selected=selected;
 uint32_t now=millis();mo::decide(now);mo::last=mo::cur;
#if defined(MM_BOARD_M9)
 mo::grid::settle();
#endif
 // A toast new with a motion (or waiting for one) shows when the motion ends; nothing to wait for: at once.
 if(mo::toastShownAt){int32_t ahead=int32_t(mo::toastShownAt-now);
  if(mo::a.kind!=mo::Idle&&ahead>-20)mo::toastShownAt=mo::a.tw.start+mo::a.tw.ms;
  else if(mo::a.kind==mo::Idle&&ahead>0)mo::toastShownAt=now;}
 mo::hold(now);mo::frame(now);
}
// The toast: the band under it is kept, so it can slide and fade over the page (drawToast).
void motionToast(int x,int w){
 if(!mo::toastUnder)return;
 memcpy(mo::toastUnder,g().getBuffer()+mo::ToastTop*mo::W,mo::W*mo::ToastRows*2);
 mo::toastBox={int16_t(x),193,int16_t(w),23};mo::toastEnd=toastAt+3500;
 if(mo::toastSeenAt!=toastAt){mo::toastSeenAt=toastAt;mo::toastShownAt=mo::enabled()?millis():0;}
}
void motionNoToast(){mo::toastShownAt=0;mo::toastBox=mo::Rect();}
bool motionBusy(uint32_t now){
#if defined(MM_BOARD_M9)
 if(mo::soundHud::moving(now))return true;
#endif
 float s;int r;return mo::a.kind!=mo::Idle||(mo::enabled()&&(mo::toastWaits(now)||mo::toastMoving(now,s,r)||(mo::toastComposed&&int32_t(mo::toastEnd-now)>0)));}
// The next frame of a motion under way, when uiTick drew nothing this time (one frame per tick: the radio and USB
// are served between frames).
void motionTick(uint32_t now){
 if(!motionBusy(now)){
#if defined(MM_BOARD_M9)
  // The editor's tiles sway at a calm pace, composed from the drawn page; one more frame when they stop.
  if((!mo::grid::swayIn(mo::last,now)&&!mo::grid::swayOn)||now-mo::lastFrame<mo::grid::SwayGap)return;
#if defined(MM_M9_PANEL_LAB)
  if(hardware.panelTeReady()&&hardware.panelTeEdges()==mo::frameEdge)return;
#endif
  mo::frame(now,true);
#endif
  return;
 }
#if defined(MM_M9_PANEL_LAB)
 // No spin wait. An absent, noisy or sleeping panel falls back to the timer.
 if(hardware.panelTeReady()){
  if(hardware.panelTeEdges()-mo::frameEdge>=hardware.panelTeMode())mo::frame(now,true);
  return;
 }
 if(mo::intervalUs){
  if(int32_t(mo::usNow()-mo::nextFrameUs)>=0)mo::frame(now,true);
  return;
 }
#endif
 if(now-mo::lastFrame>=15)mo::frame(now,true);
}
