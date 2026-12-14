#pragma once
#include <stdint.h>
#include <math.h>

// Physical tiles in a north-up Web Mercator viewport. A fragment never crosses
// a tile boundary. Keep screen positions unwrapped at the antimeridian.
namespace papermap {
struct Fragment { int x,y,dx,dy,sx,sy,w,h; };
template<class Paint>
void visit(double centerX,double centerY,int zoom,int width,int height,Paint paint){
  const int count=1<<zoom;
  const int left=int(floor(centerX))-width/2,top=int(floor(centerY))-height/2;
  for(int dy=0;dy<height;){
    const int y=top+dy,ty=int(floor(y/256.0)),sy=y-ty*256;
    int h=256-sy;if(h>height-dy)h=height-dy;
    if(ty>=0&&ty<count)for(int dx=0;dx<width;){
      const int x=left+dx,tx=int(floor(x/256.0)),sx=x-tx*256;
      int w=256-sx;if(w>width-dx)w=width-dx;
      paint(Fragment{(tx%count+count)%count,ty,dx,dy,sx,sy,w,h});
      dx+=w;
    }
    dy+=h;
  }
}
} // namespace papermap
