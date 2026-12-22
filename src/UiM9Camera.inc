// The map renderer submits a geographic layer before drawing the fixed HUD.
// One extra viewport in PSRAM, allocated only on first use. While a camera
// move runs, shown holds the previous geographic layer instead of the HUD.
namespace camera {
constexpr int Rows=Foot-Bar;
struct View {
 double u=0,v=0;
 int zoom=0;
 uint8_t tiles=0;
};
View view;
uint16_t* layer=nullptr;
int dx=0,dy=0,dz=0;
int16_t sx[W],tx[W];
float scaleA=1,scaleB=1;
int offsetX=0,offsetY=0;
uint32_t mix=0;
void prepare(float e){
 offsetX=lerp(0,dx,e);offsetY=lerp(0,dy,e);
 if(!dz)return;
 scaleA=exp2f(-dz*e);
 scaleB=exp2f(dz*(1-e));
 mix=alpha(constrain((e-.35f)*2.5f,0.f,1.f));
 for(int x=0;x<W;x++){
  sx[x]=160+lroundf((x-160)*scaleA);
  tx[x]=160+lroundf((x-160)*scaleB);
 }
}
void compose(int y,uint16_t* out){
 const auto* hud=rowB(y);
 const auto* base=layer+(y-Bar)*W;
 if(!dz){
  // Pan by integer pixels. Only the newly revealed strip comes
  // from B, so names and map lines stay sharp through the move.
  int from=y+offsetY,to=from-dy;
  const auto* src=from>=Bar&&from<Foot?rowA(from):nullptr;
  const auto* dst=to>=Bar&&to<Foot?layer+(to-Bar)*W:nullptr;
  for(int x=0;x<W;x++){
   int u=x+offsetX,v=u-dx;
   out[x]=hud[x]!=base[x]?hud[x]:src&&unsigned(u)<W?src[u]:dst&&unsigned(v)<W?dst[v]:base[x];
  }
 }else{
  int from=120+lroundf((y-120)*scaleA),to=120+lroundf((y-120)*scaleB);
  const auto* src=from>=Bar&&from<Foot?rowA(from):nullptr;
  const auto* dst=to>=Bar&&to<Foot?layer+(to-Bar)*W:nullptr;
  for(int x=0;x<W;x++){
   if(hud[x]!=base[x]){out[x]=hud[x];continue;}
   bool oldPixel=src&&unsigned(sx[x])<W,newPixel=dst&&unsigned(tx[x])<W;
   out[x]=oldPixel?(newPixel?blend(src[sx[x]],dst[tx[x]],mix):src[sx[x]]):
          newPixel?dst[tx[x]]:base[x];
  }
 }
}
void capture(double u,double v,int zoom,unsigned tiles){
 if(!enabled())return;
 if(!layer)layer=buffer(W*Rows*sizeof(uint16_t));
 if(!layer)return;
 cur.mapLayer=true;
 View next{u,v,zoom,uint8_t(tiles)};
 if(last.mapLayer&&last.page==page&&last.dialog.empty()&&mode==Full){
  double world=256.0*(1UL<<view.zoom);
  int x=lround(remainder(u-view.u,1.)*world),y=lround((v-view.v)*world);
  int z=zoom-view.zoom;
  if((x||y||z)&&abs(x)<W&&abs(y)<Rows&&abs(z)<=2&&(!z||(!x&&!y))){
   // Repeated arrows continue from the last displayed position.
   if(a.kind==Camera&&!dz&&!z){
    x+=dx-offsetX;y+=dy-offsetY;
    if(abs(x)<W&&abs(y)<Rows){
     for(int row=Bar;row<Foot;row++){
      const auto* old=layer+(row-Bar)*W;
      auto* dst=shown+row*W;
      const auto* seen=panel+row*W;
      const auto* fixed=rowPrev(row);
      for(int col=0;col<W;col++)dst[col]=fixed[col]==old[col]?seen[col]:old[col];
     }
    }else cur.mapFade=true;
   }else memcpy(shown+Bar*W,layer,Rows*W*2);
   dx=x;dy=y;dz=z;cur.mapMove=!cur.mapFade;
  }else if(x||y||z)cur.mapFade=true;
  // A tile arriving at a stationary camera is already aligned. Let the
  // row diff publish it without fading the entire viewport per tile.
 }
 view=next;
 memcpy(layer,g().getBuffer()+Bar*W,Rows*W*2);
}
}
