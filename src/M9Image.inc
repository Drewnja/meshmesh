// Bounded still-image decoders for the M9 file viewer (own code, no dependencies).
// Input is a whole file in memory (PSRAM on the device). Every decoder writes
// pixels into a Sink that box-filters them into a small RGB565 buffer, so the
// image size never decides the output memory. Supported:
//  PNG  all colour types and depths, Adam7, tRNS (own inflate, zlib stream)
//  JPEG baseline/extended Huffman, 8-bit, grey or YCbCr, sampling up to 2x2,
//       restart markers; at 1/8 scale or less only DC coefficients are used
//  GIF  first frame (87a/89a), interlace, transparency; frames are counted
//  BMP  1/4/8/16/24/32 bit, BI_RGB and BI_BITFIELDS, both row orders
//  QOI, binary PGM/PPM (P5/P6), MeshMesh MMT1 map tiles (RGB565 RLE)
// Not supported: progressive/arithmetic/CMYK JPEG, RLE BMP, WebP, TIFF, HEIC.
#include <stdint.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include <ctype.h>
#include <utility>
#include <new>
#if !MM_UI_PREVIEW
#include <esp_heap_caps.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#endif

namespace m9img {

constexpr size_t MaxFile=4u<<20;          // whole file is held in PSRAM
constexpr uint32_t MaxSide=8192,MaxPixels=24u*1000*1000;

// Large buffers come from PSRAM and must leave Reserve free for the map
// cache, the motion compositor and Wi-Fi/TLS; small ones may use internal RAM.
constexpr size_t Reserve=1536u*1024;
inline void* big(size_t n){
#if MM_UI_PREVIEW
 return malloc(n);
#else
 if(n<=16384)return heap_caps_malloc(n,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT)?:malloc(n);
 if(heap_caps_get_free_size(MALLOC_CAP_SPIRAM)<n+Reserve)return nullptr;
 return heap_caps_malloc(n,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
#endif
}
inline void release(void* p){free(p);}

enum Format:uint8_t{Unknown,Png,Jpeg,Gif,Bmp,Qoi,Pnm,Mmt};
inline const char* formatName(Format f){
 static const char* const n[]={"?","PNG","JPEG","GIF","BMP","QOI","PNM","MMT1"};return n[f];
}
struct Info{Format format=Unknown;uint32_t w=0,h=0;uint16_t frames=1;uint8_t depth=8;bool alpha=false,interlaced=false;const char* error=nullptr;};

inline uint16_t le16(const uint8_t* p){return p[0]|p[1]<<8;}
inline uint32_t le32(const uint8_t* p){return p[0]|p[1]<<8|p[2]<<16|uint32_t(p[3])<<24;}
inline uint16_t be16(const uint8_t* p){return p[0]<<8|p[1];}
inline uint32_t be32(const uint8_t* p){return uint32_t(p[0])<<24|p[1]<<16|p[2]<<8|p[3];}
inline uint16_t rgb565(unsigned r,unsigned g,unsigned b){return (r&0xf8)<<8|(g&0xfc)<<3|b>>3;}

// Box filter into ow x oh cells. A source rectangle (zoom/pan) maps onto the
// cells; pixels outside it are dropped. With a reduction above 16x only every
// k-th row/column is sampled, which keeps the 16-bit sums from overflowing.
struct Sink{
 int sw=0,sh=0,ow=0,oh=0;
 int16_t* cmap=nullptr;int16_t* rmap=nullptr;uint16_t* acc=nullptr; // r,g,b premultiplied, alpha, count
 volatile bool* cancel=nullptr;uint32_t work=0;
 bool begin(int w,int h,int x0,int y0,int rw,int rh,int outW,int outH){
  end();sw=w;sh=h;ow=outW;oh=outH;
  cmap=(int16_t*)big(size_t(w)*2);rmap=(int16_t*)big(size_t(h)*2);acc=(uint16_t*)big(size_t(ow)*oh*10);
  if(!cmap||!rmap||!acc){end();return false;}
  memset(acc,0,size_t(ow)*oh*10);
  int kx=(rw+ow*14-1)/(ow*14),ky=(rh+oh*14-1)/(oh*14); // at most 16x16 samples per cell
  for(int x=0;x<w;x++){int r=x-x0;cmap[x]=r<0||r>=rw||r%kx?-1:int16_t(int64_t(r)*ow/rw);}
  for(int y=0;y<h;y++){int r=y-y0;rmap[y]=r<0||r>=rh||r%ky?-1:int16_t(int64_t(r)*oh/rh);}
  return true;
 }
 void end(){release(cmap);release(rmap);release(acc);cmap=rmap=nullptr;acc=nullptr;}
 inline bool wants(int y)const{return y>=0&&y<sh&&rmap[y]>=0;}
 inline void put(int x,int y,unsigned r,unsigned g,unsigned b,unsigned a=255){
  if(unsigned(x)>=unsigned(sw)||unsigned(y)>=unsigned(sh))return;
  int cx=cmap[x],cy=rmap[y];if((cx|cy)<0)return;
  uint16_t* p=acc+(size_t(cy)*ow+cx)*5;
  if(a==255){p[0]+=r;p[1]+=g;p[2]+=b;}else if(a){p[0]+=r*a/255;p[1]+=g*a/255;p[2]+=b*a/255;}
  p[3]+=a;p[4]++;
 }
 // Cooperative point: lets the radio loop run and honours cancellation.
 bool tick(uint32_t units){
  work+=units;
  if(work>=24000){work=0;
#if !MM_UI_PREVIEW
   vTaskDelay(1);
#endif
  }
  return !(cancel&&*cancel);
 }
 // Composite over a checkerboard (transparent or undecoded cells).
 uint16_t* finish(){
  if(!acc)return nullptr;
  auto* out=(uint16_t*)big(size_t(ow)*oh*2);
  if(out)for(int y=0;y<oh;y++)for(int x=0;x<ow;x++){
   const uint16_t* p=acc+(size_t(y)*ow+x)*5;unsigned n=p[4];
   unsigned back=((x>>3)^(y>>3))&1?0x3a:0x2a;
   if(!n){out[size_t(y)*ow+x]=rgb565(back,back,back+6);continue;}
   unsigned a=p[3]/n,ia=255-a,r=p[0]/n+back*ia/255,g=p[1]/n+back*ia/255,b=p[2]/n+(back+6)*ia/255;
   out[size_t(y)*ow+x]=rgb565(min(r,255u),min(g,255u),min(b,255u));
  }
  end();return out;
 }
};

inline bool sizeOk(Info& i){
 if(!i.w||!i.h){i.error="bad size";return false;}
 if(i.w>MaxSide||i.h>MaxSide||uint64_t(i.w)*i.h>MaxPixels){i.error="too large";return false;}
 return true;
}

// ---------------------------------------------------------------- inflate
// Streams a zlib/deflate body through a 32 KiB window into a consumer.
struct Inflate{
 struct Huff{uint16_t fast[512];uint16_t count[16];uint16_t sym[320];};
 // Input: PNG IDAT chunks, walked in place.
 const uint8_t* data=nullptr;size_t size=0,at=0,left=0;bool overrun=false;
 uint32_t bits=0;int nbits=0;
 uint8_t win[32768];uint32_t pos=0,flushed=0;
 Huff lit,dist;
 bool (*sink)(void*,const uint8_t*,size_t)=nullptr;void* user=nullptr;bool stop=false;
 int nextByte(){
  while(!left){
   if(at+12>size)return -1;
   uint32_t len=be32(data+at);const uint8_t* kind=data+at+4;
   if(len>size-at-12){left=size-at-8;at+=8;if(!memcmp(kind,"IDAT",4))break;return -1;} // truncated last chunk
   if(!memcmp(kind,"IDAT",4)){left=len;at+=8;if(!len){at+=4;continue;}break;}
   if(!memcmp(kind,"IEND",4))return -1;
   at+=12+len;
  }
  if(!left)return -1;
  int b=data[at++];if(!--left)at+=4;return b;
 }
 inline void need(int n){while(nbits<n){int b=nextByte();if(b<0){b=0;overrun=true;}bits|=uint32_t(b)<<nbits;nbits+=8;}}
 inline uint32_t get(int n){if(!n)return 0;need(n);uint32_t v=bits&((1u<<n)-1);bits>>=n;nbits-=n;return v;}
 bool build(Huff& h,const uint8_t* len,int n){
  memset(h.count,0,sizeof h.count);memset(h.fast,0,sizeof h.fast);
  for(int i=0;i<n;i++)h.count[len[i]]++;
  h.count[0]=0;uint16_t offs[16];offs[1]=0;
  for(int i=1;i<15;i++)offs[i+1]=offs[i]+h.count[i];
  for(int i=0;i<n;i++)if(len[i])h.sym[offs[len[i]]++]=i;
  int code=0,k=0;
  for(int l=1;l<=15;l++){
   for(int c=0;c<h.count[l];c++,k++,code++){
    if(l>9)continue;
    int rev=0;for(int b=0;b<l;b++)rev|=((code>>b)&1)<<(l-1-b);
    for(int f=rev;f<512;f+=1<<l)h.fast[f]=uint16_t(l<<12|(h.sym[k]+1));
   }
   code<<=1;
  }
  return true;
 }
 int decode(const Huff& h){
  need(16);
  uint16_t e=h.fast[bits&511];
  if(e){int l=e>>12;bits>>=l;nbits-=l;return (e&0xfff)-1;}
  int code=0,first=0,index=0;
  for(int l=1;l<=15;l++){
   code|=get(1);int c=h.count[l];
   if(code-c<first)return h.sym[index+(code-first)];
   index+=c;first+=c;first<<=1;code<<=1;
  }
  return -1;
 }
 bool flush(){
  if(pos==flushed)return true;
  if(!sink(user,win+(flushed&32767),pos-flushed)){stop=true;return false;}
  flushed=pos;return true;
 }
 inline bool out(uint8_t b){win[pos&32767]=b;pos++;return pos-flushed<32768||flush();}
 bool codes(){
  static const uint16_t lbase[]={3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258};
  static const uint8_t lext[]={0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0};
  static const uint16_t dbase[]={1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577};
  static const uint8_t dext[]={0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13};
  for(;;){
   if(overrun)return false;
   int s=decode(lit);
   if(s<0)return false;
   if(s<256){if(!out(s))return false;continue;}
   if(s==256)return true;
   s-=257;if(s>=29)return false;
   int len=lbase[s]+get(lext[s]);
   int d=decode(dist);if(d<0||d>=30)return false;
   uint32_t back=dbase[d]+get(dext[d]);
   if(back>pos||back>32768)return false;
   while(len--)if(!out(win[(pos-back)&32767]))return false;
  }
 }
 // Returns true when the stream ended or the consumer had enough.
 bool run(){
  int cmf=nextByte(),flg=nextByte();
  if(cmf<0||flg<0||(cmf&15)!=8||((cmf<<8)|flg)%31||(flg&32))return false;
  for(;;){
   int last=get(1),type=get(2);
   if(type==0){
    bits=0;nbits=0;int a=nextByte(),b=nextByte(),c=nextByte(),d=nextByte();
    if(d<0||(a|b<<8)!=(0xffff&~(c|d<<8)))return false;
    for(int n=a|b<<8;n--;){int v=nextByte();if(v<0||!out(v))return stop;}
   }else if(type==1){
    uint8_t l[320];int i=0;
    for(;i<144;i++)l[i]=8;for(;i<256;i++)l[i]=9;for(;i<280;i++)l[i]=7;for(;i<288;i++)l[i]=8;
    build(lit,l,288);for(i=0;i<30;i++)l[i]=5;build(dist,l,30);
    if(!codes())return stop;
   }else if(type==2){
    int hlit=get(5)+257,hdist=get(5)+1,hclen=get(4)+4;
    static const uint8_t order[19]={16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15};
    uint8_t l[320]={};for(int i=0;i<hclen;i++)l[order[i]]=get(3);
    build(lit,l,19);uint8_t lens[320]={};
    for(int i=0;i<hlit+hdist;){
     int s=decode(lit);if(s<0||overrun)return false;
     if(s<16){lens[i++]=s;continue;}
     int rep=0,v=0;
     if(s==16){if(!i)return false;v=lens[i-1];rep=3+get(2);}
     else if(s==17)rep=3+get(3);else rep=11+get(7);
     if(i+rep>hlit+hdist)return false;
     while(rep--)lens[i++]=v;
    }
    build(lit,lens,hlit);build(dist,lens+hlit,hdist);
    if(!codes())return stop;
   }else return false;
   if(last)break;
  }
  flush();return true;
 }
};

// -------------------------------------------------------------------- PNG
struct PngState{
 Info info;Sink* s;uint8_t type,depth,palette[256][4];bool keyed=false;uint16_t key[3]={};
 unsigned channels,bpp,pass=0,row=0,pw=0,ph=0,stride=0,filled=0;
 uint8_t *cur=nullptr,*prev=nullptr;bool done=false;
 void startPass(){
  static const uint8_t xs[]={0,4,0,2,0,1,0},ys[]={0,0,4,0,2,0,1},dx[]={8,8,4,4,2,2,1},dy[]={8,8,8,4,4,2,2};
  for(;;){
   if(!info.interlaced){if(pass){done=true;return;}pw=info.w;ph=info.h;}
   else{if(pass>=7){done=true;return;}
    pw=info.w>xs[pass]?(info.w-xs[pass]+dx[pass]-1)/dx[pass]:0;ph=info.h>ys[pass]?(info.h-ys[pass]+dy[pass]-1)/dy[pass]:0;}
   if(pw&&ph)break;pass++;
  }
  stride=(pw*channels*depth+7)/8;row=0;filled=0;memset(prev,0,stride+1);
 }
 unsigned sample(const uint8_t* r,unsigned x,unsigned c){
  if(depth==8)return r[x*channels+c];
  if(depth==16)return be16(r+(x*channels+c)*2);
  unsigned bit=(x*channels+c)*depth;return (r[bit>>3]>>(8-depth-(bit&7)))&((1<<depth)-1);
 }
 void emit(){
  static const uint8_t xs[]={0,4,0,2,0,1,0},ys[]={0,0,4,0,2,0,1},dx[]={8,8,4,4,2,2,1},dy[]={8,8,8,4,4,2,2};
  unsigned y=info.interlaced?ys[pass]+row*dy[pass]:row;
  if(!s->wants(y))return;
  const uint8_t* r=cur+1;unsigned max=(1<<depth)-1;
  for(unsigned i=0;i<pw;i++){
   unsigned x=info.interlaced?xs[pass]+i*dx[pass]:i,R,G,B,A=255;
   if(type==3){const uint8_t* p=palette[sample(r,i,0)];R=p[0];G=p[1];B=p[2];A=p[3];}
   else if(type==0||type==4){unsigned v=sample(r,i,0);if(keyed&&v==key[0])A=0;R=G=B=depth==16?v>>8:v*255/max;if(type==4)A=depth==16?sample(r,i,1)>>8:sample(r,i,1);}
   else{unsigned a=sample(r,i,0),b=sample(r,i,1),c=sample(r,i,2);
    if(keyed&&a==key[0]&&b==key[1]&&c==key[2])A=0;
    R=depth==16?a>>8:a;G=depth==16?b>>8:b;B=depth==16?c>>8:c;if(type==6)A=depth==16?sample(r,i,3)>>8:sample(r,i,3);}
   s->put(x,y,R,G,B,A);
  }
 }
 bool unfilter(){
  uint8_t* r=cur+1;const uint8_t* p=prev+1;unsigned f=cur[0];
  for(unsigned i=0;i<stride;i++){
   int a=i>=bpp?r[i-bpp]:0,b=p[i],c=i>=bpp?p[i-bpp]:0;
   switch(f){case 0:break;case 1:r[i]+=a;break;case 2:r[i]+=b;break;case 3:r[i]+=(a+b)>>1;break;
    case 4:{int q=a+b-c,pa=abs(q-a),pb=abs(q-b),pc=abs(q-c);r[i]+=pa<=pb&&pa<=pc?a:pb<=pc?b:c;break;}
    default:return false;}
  }
  return true;
 }
 static bool feed(void* u,const uint8_t* d,size_t n){
  auto& st=*(PngState*)u;
  while(n&&!st.done){
   size_t take=min(n,size_t(st.stride+1-st.filled));
   memcpy(st.cur+st.filled,d,take);st.filled+=take;d+=take;n-=take;
   if(st.filled==st.stride+1){
    if(!st.unfilter())return false;
    st.emit();std::swap(st.cur,st.prev);st.filled=0;
    if(!st.s->tick(st.pw))return false;
    if(++st.row==st.ph){st.pass++;st.startPass();}
   }
  }
  return !st.done;
 }
};
inline bool pngProbe(const uint8_t* d,size_t n,Info& i){
 static const uint8_t sig[8]={137,80,78,71,13,10,26,10};
 if(n<33||memcmp(d,sig,8)||memcmp(d+12,"IHDR",4))return false;
 i.format=Png;i.w=be32(d+16);i.h=be32(d+20);i.depth=d[24];uint8_t t=d[25];i.interlaced=d[28]==1;
 i.alpha=t==4||t==6;
 bool ok=(t==0&&(i.depth==1||i.depth==2||i.depth==4||i.depth==8||i.depth==16))||(t==3&&i.depth<=8&&!(i.depth&(i.depth-1)))||
  ((t==2||t==4||t==6)&&(i.depth==8||i.depth==16));
 if(!ok||d[26]||d[27]||d[28]>1){i.error="unsupported PNG";return true;}
 for(size_t at=8;at+12<=n;){uint32_t l=be32(d+at);if(l>n-at-12)break;
  if(!memcmp(d+at+4,"tRNS",4))i.alpha=true;if(!memcmp(d+at+4,"acTL",4)&&l>=4)i.frames=be32(d+at+8);
  if(!memcmp(d+at+4,"IDAT",4))break;at+=12+l;}
 sizeOk(i);return true;
}
inline bool pngDecode(const uint8_t* d,size_t n,Sink& s,const Info& info){
 auto* st=(PngState*)big(sizeof(PngState));auto* z=(Inflate*)big(sizeof(Inflate));
 bool ok=false;
 if(st&&z){
  memset(st,0,sizeof *st);memset(z,0,sizeof *z);
  st->info=info;st->s=&s;st->type=d[25];st->depth=d[24];
  st->channels=st->type==0||st->type==3?1:st->type==2?3:st->type==4?2:4;
  st->bpp=max(1u,st->channels*st->depth/8);
  for(int k=0;k<256;k++){st->palette[k][0]=st->palette[k][1]=st->palette[k][2]=0;st->palette[k][3]=255;}
  for(size_t at=8;at+12<=n;){
   uint32_t l=be32(d+at);if(l>n-at-12)break;const uint8_t* b=d+at+8;
   if(!memcmp(d+at+4,"PLTE",4))for(unsigned k=0;k<l/3&&k<256;k++)memcpy(st->palette[k],b+k*3,3);
   else if(!memcmp(d+at+4,"tRNS",4)){
    if(st->type==3)for(unsigned k=0;k<l&&k<256;k++)st->palette[k][3]=b[k];
    else if(st->type==0&&l>=2){st->keyed=true;st->key[0]=be16(b);}
    else if(st->type==2&&l>=6){st->keyed=true;for(int c=0;c<3;c++)st->key[c]=be16(b+c*2);}
   }else if(!memcmp(d+at+4,"IDAT",4)){z->at=at;break;}
   at+=12+l;
  }
  size_t row=(size_t(info.w)*st->channels*st->depth+7)/8+1;
  st->cur=(uint8_t*)big(row);st->prev=(uint8_t*)big(row);
  if(z->at&&st->cur&&st->prev){
   st->startPass();
   z->data=d;z->size=n;z->sink=PngState::feed;z->user=st;
   z->run();ok=st->done||st->pass||st->row; // a truncated file still shows its top
  }
  release(st->cur);release(st->prev);
 }
 release(st);release(z);return ok;
}

// ------------------------------------------------------------------- JPEG
struct JpegDec{
 struct Huff{uint16_t fast[512];uint16_t code[256];uint8_t val[256],len[256];int maxcode[18],valptr[17],mincode[17];bool ok;};
 struct Comp{uint8_t id,h,v,tq,td,ta;int dc;};
 const uint8_t* d;size_t n,at;Sink* s;int shift;
 uint16_t q[4][64];Huff hd[4],ha[4];Comp c[3];int nc=0,hmax=1,vmax=1,w=0,h=0,restart=0;
 uint32_t bits=0;int nbits=0;bool marker=false;
 uint8_t plane[3][256];float idct[8][8];
 void init(){for(int x=0;x<8;x++)for(int u=0;u<8;u++)idct[x][u]=(u?1.f:0.70710678f)*cosf((2*x+1)*u*3.14159265f/16)/2;}
 bool buildHuff(Huff& t,const uint8_t* counts,const uint8_t* vals){
  int k=0,code=0;memset(t.fast,0xff,sizeof t.fast);
  for(int l=1;l<=16;l++){
   t.valptr[l]=k;t.mincode[l]=code;
   for(int i=0;i<counts[l-1];i++){if(k>=256)return false;t.val[k]=vals[k];t.len[k]=l;t.code[k]=code;
    if(l<=9)for(int f=0;f<1<<(9-l);f++){t.fast[(code<<(9-l))|f]=k;}
    k++;code++;}
   t.maxcode[l]=counts[l-1]?code-1:-1;code<<=1;
  }
  t.maxcode[17]=0x7fffffff;t.ok=true;return true;
 }
 void fill(){
  while(nbits<=24){
   int b=0;
   if(!marker&&at<n){b=d[at];
    if(b==0xff){int m=at+1<n?d[at+1]:0;if(!m)at+=2;else{marker=true;b=0;}}else at++;}
   bits|=uint32_t(b)<<(24-nbits);nbits+=8;
  }
 }
 inline int getBits(int k){if(!k)return 0;fill();int v=bits>>(32-k);bits<<=k;nbits-=k;return v;}
 inline int extend(int v,int k){return v<(1<<(k-1))?v-(1<<k)+1:v;}
 int decode(const Huff& t){
  fill();int k=t.fast[bits>>23];
  if(k!=0xffff){int l=t.len[k];bits<<=l;nbits-=l;return t.val[k];}
  for(int l=10;l<=16;l++){int code=bits>>(32-l);if(code<=t.maxcode[l]){bits<<=l;nbits-=l;return t.val[t.valptr[l]+code-t.mincode[l]];}}
  return -1;
 }
 bool block(Comp& k,uint8_t* outp,int ostride){
  static const uint8_t zz[64]={0,1,8,16,9,2,3,10,17,24,32,25,18,11,4,5,12,19,26,33,40,48,41,34,27,20,13,6,7,14,21,28,35,42,49,56,57,50,43,36,29,22,15,23,30,37,44,51,58,59,52,45,38,31,39,46,53,60,61,54,47,55,62,63};
  float co[64];memset(co,0,sizeof co);
  int t=decode(hd[k.td]);if(t<0||t>11)return false;
  k.dc+=t?extend(getBits(t),t):0;const uint16_t* qt=q[k.tq];co[0]=float(k.dc*qt[0]);
  bool ac=false;
  for(int i=1;i<64;){
   int rs=decode(ha[k.ta]);if(rs<0)return false;
   int r=rs>>4,sz=rs&15;
   if(!sz){if(r!=15)break;i+=16;continue;}
   i+=r;if(i>63)return false;
   if(!shift){co[zz[i]]=float(extend(getBits(sz),sz)*qt[i]);ac=true;}else getBits(sz);
   i++;
  }
  if(shift){int v=int(lroundf(co[0]/8))+128;outp[0]=v<0?0:v>255?255:v;return true;}
  if(!ac){int v=int(lroundf(co[0]/8))+128;v=v<0?0:v>255?255:v;for(int y=0;y<8;y++)memset(outp+y*ostride,v,8);return true;}
  float tmp[64];
  for(int y=0;y<8;y++)for(int x=0;x<8;x++){float a=0;for(int u=0;u<8;u++)a+=idct[x][u]*co[y*8+u];tmp[y*8+x]=a;}
  for(int x=0;x<8;x++)for(int y=0;y<8;y++){float a=0;for(int v=0;v<8;v++)a+=idct[y][v]*tmp[v*8+x];
   int p=int(lroundf(a))+128;outp[y*ostride+x]=p<0?0:p>255?255:p;}
  return true;
 }
 bool resync(){
  bits=0;nbits=0;
  if(!marker){while(at+1<n&&!(d[at]==0xff&&d[at+1]>=0xd0&&d[at+1]<=0xd7))at++;}
  if(at+1>=n)return false;
  at+=2;marker=false;for(int i=0;i<nc;i++)c[i].dc=0;return true;
 }
 bool scan(){
  int bs=shift?1:8;int mw=hmax*bs,mh=vmax*bs,mx=(w+hmax*8-1)/(hmax*8),my=(h+vmax*8-1)/(vmax*8);
  int fw=(w+(1<<shift)-1)>>shift,fh=(h+(1<<shift)-1)>>shift;int todo=restart;
  for(int by=0;by<my;by++){
   for(int bx=0;bx<mx;bx++){
    if(restart&&!todo){if(!resync())return by>0;todo=restart;}
    for(int i=0;i<nc;i++){
     Comp& k=c[i];int hh=nc==1?1:k.h,vv=nc==1?1:k.v;
     for(int v=0;v<vv;v++)for(int u=0;u<hh;u++)
      if(!block(k,plane[i]+v*bs*16+u*bs,16))return by>0;
    }
    if(restart)todo--;
    int ox=bx*mw,oy=by*mh;
    for(int y=0;y<mh&&oy+y<fh;y++){
     if(!s->wants(oy+y))continue;
     for(int x=0;x<mw&&ox+x<fw;x++){
      if(nc==1){int g=plane[0][y*16+x];s->put(ox+x,oy+y,g,g,g);continue;}
      int Y=plane[0][(y*c[0].v/vmax)*16+x*c[0].h/hmax];
      int cb=plane[1][(y*c[1].v/vmax)*16+x*c[1].h/hmax]-128,cr=plane[2][(y*c[2].v/vmax)*16+x*c[2].h/hmax]-128;
      int R=Y+((91881*cr)>>16),G=Y-((22554*cb+46802*cr)>>16),B=Y+((116130*cb)>>16);
      s->put(ox+x,oy+y,R<0?0:R>255?255:R,G<0?0:G>255?255:G,B<0?0:B>255?255:B);
     }
    }
   }
   if(!s->tick(mx*nc*hmax*vmax*(shift?8:64)))return false;
  }
  return true;
 }
 bool run(){
  init();at=2;bool frame=false;
  while(at+4<=n){
   if(d[at]!=0xff){at++;continue;}
   int m=d[at+1];if(m==0xff){at++;continue;}
   if(m==0xd8||(m>=0xd0&&m<=0xd7)){at+=2;continue;}
   if(m==0xd9)break;
   int len=be16(d+at+2);if(len<2||at+2+len>n)return false;const uint8_t* p=d+at+4;int L=len-2;
   if(m==0xdb){for(int i=0;i<L;){int pq=p[i]>>4,tq=p[i]&3;i++;for(int k=0;k<64;k++){q[tq][k]=pq?be16(p+i+k*2):p[i+k];}i+=pq?128:64;}}
   else if(m==0xc4){for(int i=0;i<L;){int tc=p[i]>>4,th=p[i]&3;int sum=0;for(int k=0;k<16;k++)sum+=p[i+1+k];
     if(i+17+sum>L)return false;if(!buildHuff(tc?ha[th]:hd[th],p+i+1,p+i+17))return false;i+=17+sum;}}
   else if(m==0xdd)restart=be16(p);
   else if(m==0xc0||m==0xc1){
    if(p[0]!=8)return false;h=be16(p+1);w=be16(p+3);nc=p[5];if(nc!=1&&nc!=3)return false;
    for(int i=0;i<nc;i++){c[i].id=p[6+i*3];c[i].h=p[7+i*3]>>4;c[i].v=p[7+i*3]&15;c[i].tq=p[8+i*3]&3;
     if(c[i].h<1||c[i].h>2||c[i].v<1||c[i].v>2)return false;hmax=max(hmax,int(c[i].h));vmax=max(vmax,int(c[i].v));}
    if(nc==1)hmax=vmax=1;frame=true;
   }else if(m==0xda){
    if(!frame||p[0]!=nc)return false;
    for(int i=0;i<nc;i++){int id=p[1+i*2];for(int k=0;k<nc;k++)if(c[k].id==id){c[k].td=p[2+i*2]>>4&3;c[k].ta=p[2+i*2]&3;c[k].dc=0;}}
    at+=2+len;return scan();
   }
   at+=2+len;
  }
  return false;
 }
};
inline bool jpegProbe(const uint8_t* d,size_t n,Info& i){
 if(n<4||d[0]!=0xff||d[1]!=0xd8)return false;
 i.format=Jpeg;
 for(size_t at=2;at+9<n;){
  if(d[at]!=0xff){at++;continue;}
  int m=d[at+1];if(m==0xff||m==0xd8||m==0x01||(m>=0xd0&&m<=0xd7)){at+=m==0xff?1:2;continue;}
  int len=be16(d+at+2);
  if(m>=0xc0&&m<=0xcf&&m!=0xc4&&m!=0xc8&&m!=0xcc){
   i.h=be16(d+at+5);i.w=be16(d+at+7);int nc=d[at+9];
   if(m==0xc2||m==0xc6||m==0xca)i.error="progressive JPEG";
   else if(m!=0xc0&&m!=0xc1)i.error="unsupported JPEG";
   else if(d[at+4]!=8)i.error="12-bit JPEG";
   else if(nc!=1&&nc!=3)i.error=nc==4?"CMYK JPEG":"unsupported JPEG";
   i.interlaced=m==0xc2;
   if(!i.error)sizeOk(i);return true;
  }
  if(m==0xda||m==0xd9)break;at+=2+len;
 }
 i.error="no JPEG frame";return true;
}
inline bool jpegDecode(const uint8_t* d,size_t n,Sink& s,int shift){
 auto* j=(JpegDec*)big(sizeof(JpegDec));if(!j)return false;
 memset(j,0,sizeof *j);j->d=d;j->n=n;j->s=&s;j->shift=shift;j->hmax=j->vmax=1;
 bool ok=j->run();release(j);return ok;
}

// -------------------------------------------------------------------- GIF
struct GifLzw{uint16_t prefix[4096];uint8_t suffix[4096],stack[4097];};
inline bool gifProbe(const uint8_t* d,size_t n,Info& i){
 if(n<13||memcmp(d,"GIF8",4))return false;
 i.format=Gif;i.w=le16(d+6);i.h=le16(d+8);i.frames=0;
 size_t at=13;if(d[10]&0x80)at+=3u<<((d[10]&7)+1);
 while(at<n&&i.frames<9999){
  if(d[at]==0x3b)break;
  if(d[at]==0x21){if(at+2<n&&d[at+1]==0xf9&&at+3<n&&(d[at+3]&1))i.alpha=true;at+=2;}
  else if(d[at]==0x2c){if(at+10>n)break;i.frames++;if(d[at+9]&0x80)at+=3u<<((d[at+9]&7)+1);at+=11;}
  else break;
  while(at<n&&d[at]){at+=d[at]+1;}at++;
 }
 if(!i.frames){i.error="no GIF frame";return true;}
 sizeOk(i);return true;
}
inline bool gifDecode(const uint8_t* d,size_t n,Sink& s){
 const uint8_t* gct=d[10]&0x80?d+13:nullptr;int gsize=2<<(d[10]&7);
 size_t at=13+(gct?3*gsize:0);int trans=-1;
 while(at<n&&d[at]!=0x2c){
  if(d[at]!=0x21)return false;
  if(at+6<n&&d[at+1]==0xf9&&(d[at+3]&1))trans=d[at+6];
  at+=2;while(at<n&&d[at])at+=d[at]+1;at++;
 }
 if(at+10>n)return false;
 int fx=le16(d+at+1),fy=le16(d+at+3),fw=le16(d+at+5),fh=le16(d+at+7),fl=d[at+9];at+=10;
 const uint8_t* pal=gct;int psize=gsize;
 if(fl&0x80){pal=d+at;psize=2<<(fl&7);at+=3*psize;}
 if(!pal||at>=n)return false;
 bool inter=fl&0x40;int minCode=d[at++];if(minCode<2||minCode>8)return false;
 auto* z=(GifLzw*)big(sizeof(GifLzw));if(!z)return false;
 // sub-block byte reader
 size_t blockLeft=0;auto next=[&]()->int{
  if(!blockLeft){if(at>=n||!d[at])return -1;blockLeft=d[at++];}
  if(at>=n)return -1;blockLeft--;return d[at++];};
 int clear=1<<minCode,eoi=clear+1,size=minCode+1,avail=clear+2,old=-1,first=0;
 uint32_t bits=0;int nbits=0;int x=0,y=0,pass=0,row=0;
 static const uint8_t istart[]={0,4,2,1},istep[]={8,8,4,2};
 auto plot=[&](int idx)->bool{
  if(row>=fh)return false;
  int py=fy+(inter?y:row),px=fx+x;
  if(idx<psize&&idx!=trans){const uint8_t* p=pal+idx*3;s.put(px,py,p[0],p[1],p[2]);}
  if(++x==fw){x=0;
   if(inter){y+=istep[pass];while(y>=fh&&pass<3){pass++;y=istart[pass];}if(y>=fh)row=fh;else row++;}
   else row++;
   if(!s.tick(fw))return false;
  }
  return row<fh;
 };
 for(int k=0;k<clear;k++){z->prefix[k]=0xffff;z->suffix[k]=k;}
 bool ok=true;
 for(;;){
  while(nbits<size){int b=next();if(b<0){ok=row>0;goto done;}bits|=uint32_t(b)<<nbits;nbits+=8;}
  int code=bits&((1<<size)-1);bits>>=size;nbits-=size;
  if(code==clear){size=minCode+1;avail=clear+2;old=-1;continue;}
  if(code==eoi)break;
  if(old<0){if(code>=clear)break;first=code;if(!plot(code))break;old=code;continue;}
  int in=code,sp=0;
  if(code>avail){ok=row>0;break;}
  if(code==avail){z->stack[sp++]=first;code=old;}
  while(code>=clear){if(sp>=4096){ok=false;goto done;}z->stack[sp++]=z->suffix[code];code=z->prefix[code];}
  first=z->suffix[code];z->stack[sp++]=first;
  if(avail<4096){z->prefix[avail]=old;z->suffix[avail]=first;avail++;if(avail==(1<<size)&&size<12)size++;}
  old=in;
  bool more=true;while(sp&&more)more=plot(z->stack[--sp]);
  if(!more)break;
 }
done:
 release(z);return ok;
}

// -------------------------------------------------------------------- BMP
inline bool bmpProbe(const uint8_t* d,size_t n,Info& i){
 if(n<26||d[0]!='B'||d[1]!='M')return false;
 i.format=Bmp;uint32_t hs=le32(d+14);
 if(hs==12){i.w=le16(d+18);i.h=le16(d+20);i.depth=le16(d+24);}
 else if(hs>=40&&n>=54){i.w=le32(d+18);int32_t hh=int32_t(le32(d+22));i.h=hh<0?-hh:hh;i.depth=le16(d+28);
  uint32_t comp=le32(d+30);if(comp==1||comp==2)i.error="RLE BMP";else if(comp!=0&&comp!=3&&comp!=6)i.error="unsupported BMP";
  i.alpha=i.depth==32&&(comp==3||comp==6)&&hs>=56&&le32(d+66);}
 else{i.error="unsupported BMP";return true;}
 if(i.depth!=1&&i.depth!=4&&i.depth!=8&&i.depth!=16&&i.depth!=24&&i.depth!=32)i.error="unsupported BMP";
 if(!i.error)sizeOk(i);return true;
}
inline bool bmpDecode(const uint8_t* d,size_t n,Sink& s,const Info& info){
 uint32_t hs=le32(d+14),off=le32(d+10);bool core=hs==12;
 bool top=!core&&int32_t(le32(d+22))<0;uint32_t comp=core?0:le32(d+30);
 uint32_t mask[4]={0x7c00,0x3e0,0x1f,0};if(info.depth==32){mask[0]=0xff0000;mask[1]=0xff00;mask[2]=0xff;}
 if(comp==3||comp==6){for(int k=0;k<3;k++)mask[k]=le32(d+54+k*4);if(hs>=56||comp==6)mask[3]=le32(d+66);}
 int sh[4],bw[4];
 for(int k=0;k<4;k++){uint32_t m=mask[k];sh[k]=0;bw[k]=0;if(m){while(!(m&1)){m>>=1;sh[k]++;}while(m&1){m>>=1;bw[k]++;}}}
 auto chan=[&](uint32_t v,int k)->unsigned{if(!bw[k])return 255;uint32_t x=(v>>sh[k])&((1u<<bw[k])-1);return bw[k]>=8?x>>(bw[k]-8):x*255/((1u<<bw[k])-1);};
 const uint8_t* pal=d+14+hs;int pe=core?3:4;
 uint32_t colors=core?0:le32(d+46);if(!colors||colors>256)colors=1u<<min(8,int(info.depth));
 if(info.depth<=8&&size_t(pal-d)+colors*pe>n)return false;
 size_t stride=(size_t(info.w)*info.depth+31)/32*4;
 for(uint32_t r=0;r<info.h;r++){
  uint32_t y=top?r:info.h-1-r;
  size_t at=off+size_t(r)*stride;if(at+stride>n)return r>0;
  if(!s.wants(y))continue;
  const uint8_t* p=d+at;
  for(uint32_t x=0;x<info.w;x++){
   unsigned R,G,B,A=255;
   if(info.depth<=8){unsigned bit=x*info.depth,idx=(p[bit>>3]>>(8-info.depth-(bit&7)))&((1<<info.depth)-1);
    if(idx>=colors)idx=0;const uint8_t* c=pal+idx*pe;B=c[0];G=c[1];R=c[2];}
   else if(info.depth==24){B=p[x*3];G=p[x*3+1];R=p[x*3+2];}
   else{uint32_t v=info.depth==16?le16(p+x*2):le32(p+x*4);R=chan(v,0);G=chan(v,1);B=chan(v,2);if(info.alpha)A=chan(v,3);}
   s.put(x,y,R,G,B,A);
  }
  if(!s.tick(info.w))return false;
 }
 return true;
}

// ------------------------------------------------------------- QOI / PNM / MMT
inline bool qoiProbe(const uint8_t* d,size_t n,Info& i){
 if(n<14||memcmp(d,"qoif",4))return false;
 i.format=Qoi;i.w=be32(d+4);i.h=be32(d+8);i.alpha=d[12]==4;sizeOk(i);return true;
}
inline bool qoiDecode(const uint8_t* d,size_t n,Sink& s,const Info& info){
 uint8_t idx[64][4]={};uint8_t px[4]={0,0,0,255};size_t at=14;int run=0;
 for(uint32_t y=0;y<info.h;y++){
  for(uint32_t x=0;x<info.w;x++){
   if(run)run--;
   else{
    if(at>=n)return y>0;
    int b=d[at++];
    if(b==0xfe){if(at+3>n)return y>0;memcpy(px,d+at,3);at+=3;}
    else if(b==0xff){if(at+4>n)return y>0;memcpy(px,d+at,4);at+=4;}
    else if((b&0xc0)==0)memcpy(px,idx[b],4);
    else if((b&0xc0)==0x40){px[0]+=((b>>4)&3)-2;px[1]+=((b>>2)&3)-2;px[2]+=(b&3)-2;}
    else if((b&0xc0)==0x80){if(at>=n)return y>0;int b2=d[at++],dg=(b&0x3f)-32;px[0]+=dg-8+(b2>>4);px[1]+=dg;px[2]+=dg-8+(b2&15);}
    else run=b&0x3f;
    memcpy(idx[(px[0]*3+px[1]*5+px[2]*7+px[3]*11)&63],px,4);
   }
   s.put(x,y,px[0],px[1],px[2],px[3]);
  }
  if(!s.tick(info.w))return false;
 }
 return true;
}
inline bool pnmProbe(const uint8_t* d,size_t n,Info& i,size_t& data,unsigned& maxval){
 if(n<8||d[0]!='P'||(d[1]!='5'&&d[1]!='6'))return false;
 i.format=Pnm;size_t at=2;uint32_t v[3];
 for(int k=0;k<3;k++){
  while(at<n&&(isspace(d[at])||d[at]=='#')){if(d[at]=='#')while(at<n&&d[at]!='\n')at++;else at++;}
  if(at>=n||!isdigit(d[at])){i.error="bad PNM";return true;}
  v[k]=0;while(at<n&&isdigit(d[at])&&v[k]<1000000)v[k]=v[k]*10+(d[at++]-'0');
 }
 at++;i.w=v[0];i.h=v[1];maxval=v[2];data=at;i.depth=maxval>255?16:8;
 if(!maxval||maxval>65535)i.error="bad PNM";else sizeOk(i);return true;
}
inline bool pnmDecode(const uint8_t* d,size_t n,Sink& s,const Info& info){
 size_t at;unsigned maxval;Info tmp;pnmProbe(d,n,tmp,at,maxval);
 int ch=d[1]=='6'?3:1,bpS=maxval>255?2:1;
 for(uint32_t y=0;y<info.h;y++){
  if(at+size_t(info.w)*ch*bpS>n)return y>0;
  for(uint32_t x=0;x<info.w;x++){
   unsigned c[3];for(int k=0;k<ch;k++){unsigned v=bpS==2?be16(d+at):d[at];at+=bpS;c[k]=v*255/maxval;}
   if(ch==1)c[1]=c[2]=c[0];
   s.put(x,y,c[0],c[1],c[2]);
  }
  if(!s.tick(info.w))return false;
 }
 return true;
}
inline bool mmtProbe(const uint8_t* d,size_t n,Info& i){
 if(n<24||memcmp(d,"MMT1",4))return false;
 i.format=Mmt;i.w=i.h=256;i.depth=16;
 if(le32(d+16)>n-24)i.error="truncated tile";return true;
}
inline bool mmtDecode(const uint8_t* d,size_t n,Sink& s){
 size_t at=24,end=min(n,size_t(24)+le32(d+16));uint32_t p=0;
 while(at+4<=end&&p<65536){
  unsigned run=le16(d+at),c=le16(d+at+2);at+=4;if(!run)return false;
  unsigned r=(c>>11)<<3,g=((c>>5)&63)<<2,b=(c&31)<<3;r|=r>>5;g|=g>>6;b|=b>>5;
  for(;run--&&p<65536;p++)s.put(p&255,p>>8,r,g,b);
  if(!s.tick(64))return false;
 }
 return p==65536;
}

inline Info probe(const uint8_t* d,size_t n){
 Info i;size_t a;unsigned m;
 if(pngProbe(d,n,i)||jpegProbe(d,n,i)||gifProbe(d,n,i)||bmpProbe(d,n,i)||qoiProbe(d,n,i)||pnmProbe(d,n,i,a,m)||mmtProbe(d,n,i))return i;
 i.error="unknown image";return i;
}
// The sink must be sized for the image (or for w>>3,h>>3 with shift 3 on JPEG).
inline bool decode(const uint8_t* d,size_t n,const Info& i,Sink& s,int shift){
 switch(i.format){
 case Png:return pngDecode(d,n,s,i);
 case Jpeg:return jpegDecode(d,n,s,shift);
 case Gif:return gifDecode(d,n,s);
 case Bmp:return bmpDecode(d,n,s,i);
 case Qoi:return qoiDecode(d,n,s,i);
 case Pnm:return pnmDecode(d,n,s,i);
 case Mmt:return mmtDecode(d,n,s);
 default:return false;
 }
}
}
