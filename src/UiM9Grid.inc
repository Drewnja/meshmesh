// The home screen editor (UiM9Home.inc): its tiles travel between two layouts. Included by UiMotion.inc.
// The page says where every tile stands (also those outside the viewport); the motion takes a tile's pixels from the
// new frame, or from the last one when the tile leaves the screen, and draws them on the way. No tile is redrawn.
namespace grid {
constexpr int Items=AppEntriesMax,Radius=8,Right=314; // the scroll bar right of it is the new frame's
struct Tile{Rect at;bool seen=false;};
struct Scene{Tile tile[Items];int8_t lifted=-1;};
Scene live,old;            // of this frame and of the last one
Rect from[Items],gone[Items];bool leaves[Items]; // where a tile starts; its pixels in the last frame when it leaves
int8_t top=-1;             // the tile above the others: the lifted one, also while it lands
void begin(uint32_t look){live=Scene();cur.tiles=true;cur.tileLook=look;}
void put(unsigned id,int x,int y,int w,int h,bool seen,bool lifted=false){
 if(id>=unsigned(Items))return;
 live.tile[id].at={int16_t(x),int16_t(y),int16_t(w),int16_t(h)};live.tile[id].seen=seen;
 if(lifted)live.lifted=id;
}
void settle(){if(cur.tiles)old=live;}
// The place a lifted tile was taken from or goes to, as drawn by the page.
void slot(const Rect& at,int y,uint16_t* out){
 Span s=span(at,Radius,y);if(s.x1<=s.x0)return;
 Rect in={int16_t(at.x+1),int16_t(at.y+1),int16_t(at.w-2),int16_t(at.h-2)};Span i=span(in,Radius-1,y);
 for(int x=max(0,s.x0);x<min(Right,s.x1);x++)out[x]=i.has(x)?bar:line;
}
Rect slotOf(const Rect& lifted){return {int16_t(lifted.x+1),int16_t(lifted.y+5),int16_t(lifted.w-2),int16_t(lifted.h-1)};}
void compose(int y,float e,uint16_t* out){
 // Under a visible toast the canvas keeps the clean rows aside.
 bool toastRow=y>=ToastTop&&y<ToastTop+ToastRows&&!toastBox.empty();
 for(int x=0;x<Right;x++)out[x]=bg;
 memcpy(out+Right,rowB(y)+Right,(W-Right)*2);
 auto clean=[](int row){return !toastBox.empty()&&row>=ToastTop&&row<ToastTop+ToastRows?toastUnder+(row-ToastTop)*W:g().getBuffer()+row*W;};
 auto paint=[&](int i){
  const Tile& t=live.tile[i];if(!t.seen&&!leaves[i])return;
  const Rect& src=t.seen?t.at:gone[i];Rect p=lerpRect(from[i],t.at,e);
  p.w=src.w;p.h=src.h;int row=src.y+y-p.y;
  if(i==top){ // a shadow over the tiles it passes
   Rect under={int16_t(p.x-2),int16_t(p.y+4),int16_t(p.w+4),int16_t(p.h+2)};Span s=span(under,Radius+2,y);
   for(int x=max(0,s.x0);x<min(Right,s.x1);x++)out[x]=darken(out[x],15);
  }
  Span s=span(p,Radius,y);int l=max(0,s.x0),r=min(Right,s.x1);
  if(l<r&&row>=0&&row<H)memcpy(out+l,(t.seen?clean(row):rowA(row))+src.x+l-p.x,(r-l)*2);
 };
 if(live.lifted>=0)slot(slotOf(live.tile[live.lifted].at),y,out);
 for(int i=0;i<Items;i++)if(i!=top)paint(i);
 if(top>=0)paint(top);
 if(toastRow&&!toastHold){Span s=span(toastBox,6,y);const uint16_t* B=g().getBuffer()+y*W;for(int x=max(0,s.x0);x<min(Right,s.x1);x++)out[x]=B[x];}
}
// True: the two frames are layouts of the editor and this decided what moves.
bool decide(uint32_t now,bool input,bool full);
}
