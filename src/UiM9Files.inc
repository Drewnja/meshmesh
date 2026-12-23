// Device browser for the SD card. A page is read only after
// navigation or a change, never for a frame of a focus animation.
// Viewers: text (whole file, scrolled from an index; M9TextView.inc) and
// images (decoded from PSRAM on a core-0 task; M9Image.inc).
#include "M9Image.inc"
#include "M9TextView.inc"
namespace filesui {
enum Layer:uint8_t {Browse,Actions,NewFolder,Rename,Confirm,Share,Preview,Space,Image};
Layer layer=Browse;
m9files::Listing rows;
String path="/",name,target;
int pos=0,choice=0;
unsigned offset=0,depth=0,trail[64];
bool loaded=false,lastShare=false;
uint32_t revision=0;
String join(const String& leaf){return (path=="/"?path:path+"/")+leaf;}
String bytes(uint64_t n){
 if(n<1024)return String(unsigned(n))+" B";
 if(n<1048576)return String(float(n)/1024,1)+" KB";
 if(n<1073741824)return String(float(n)/1048576,1)+" MB";
 return String(float(n)/1073741824,2)+" GB";
}
void load(unsigned first,int pick);
void failure(){notice(t("File operation failed","Ошибка операции с файлом"),bad);}

// ---- shared viewer helpers
bool privateName(const String& p){ // keys and vaults stay closed even outside the private folders
 String n=m9text::lower(p.substring(p.lastIndexOf('/')+1)),e=m9text::extension(p);
 for(const char* x:{"pem","key","p12","pfx","kdbx","keystore","jks","gpg","asc","ovpn"})if(e==x)return true;
 return n.startsWith("id_rsa")||n.startsWith("id_ed25519")||n.startsWith("id_ecdsa")||n.indexOf("secret")>=0||n.indexOf("password")>=0;
}
bool imageName(const String& p){
 String e=m9text::extension(p);
 for(const char* x:{"png","jpg","jpeg","jpe","jfif","gif","bmp","dib","qoi","ppm","pgm","pnm","mmt"})if(e==x)return true;
 return false;
}

// ---- image viewer
// The file is read into a PSRAM blob in 4 KiB steps per tick, then a core-0
// task decodes it. Nothing waits for the task: a cancelled job keeps its own
// reference to the blob and is reaped by service() once it has finished.
constexpr int ViewY=21,ViewW=320,ViewH=199;
struct Blob{uint8_t* data=nullptr;uint32_t size=0;uint8_t refs=0;};
void unref(Blob*& b){if(b&&!--b->refs){m9img::release(b->data);delete b;}b=nullptr;}
struct Job{
 Blob* blob=nullptr;m9img::Info info;m9img::Sink sink;int shift=0,nx=0,ny=0,nw=0,nh=0;
 volatile bool cancel=false,done=false,ok=false;
};
Job* zombies[4]={};
struct Picture{
 String path;Blob* blob=nullptr;uint32_t loaded=0,fileSize=0;m9img::Info info;
 uint16_t* pix=nullptr;int pw=0,ph=0,dx=0,dy=0,dw=0,dh=0; // shown buffer and its place
 int zoom=0;float cx=.5f,cy=.5f;
 enum State:uint8_t{Idle,Reading,Decoding,Ready,Failed} state=Idle;
 const char* error=nullptr;Job* job=nullptr;
 int seek=0;unsigned seekPages=0,seekOffset=0;int seekPos=0; // background search of the next image
 uint32_t size()const{return blob?blob->size:0;}
} pic;
#if !MM_UI_PREVIEW
void picTask(void* arg){
 Job* j=(Job*)arg;
 j->ok=m9img::decode(j->blob->data,j->blob->size,j->info,j->sink,j->shift);
 __sync_synchronize();j->done=true;vTaskDelete(nullptr);
}
#endif
void dropJob(Job*& j){j->sink.end();unref(j->blob);delete j;j=nullptr;}
// Frees finished cancelled jobs. Cheap; safe to call every loop.
void reap(){for(auto& z:zombies)if(z&&z->done){__sync_synchronize();dropJob(z);}}
void picCancel(){
 Job*& j=pic.job;if(!j)return;
 if(j->done){dropJob(j);return;}
 j->cancel=true;
 for(auto& z:zombies)if(!z){z=j;j=nullptr;return;}
 j=nullptr; // all slots taken: unreachable in practice (one job per tick, four slots)
}
bool zombieSlot(){reap();for(auto z:zombies)if(!z)return true;return false;}
void picClose(){
 picCancel();unref(pic.blob);m9img::release(pic.pix);pic.pix=nullptr;pic.state=Picture::Idle;pic.seek=0;
}
float picFit(){
 float f=min(float(ViewW)/pic.info.w,float(ViewH)/pic.info.h);return f>8?8:f;
}
int picZoomMax(){float f=picFit();int z=0;while(z<6&&f*(1<<(z+1))<=8)z++;return z;}
String picError();
void picFail(const char* e){pic.state=pic.pix?Picture::Ready:Picture::Failed;pic.error=e;dirty=true;if(pic.pix&&e)notice(picError(),warn);}
void picDecode(){
 picCancel();
 if(!zombieSlot()){picFail("busy");return;}
 auto* j=new(std::nothrow) Job;if(!j){picFail("memory");return;}
 const auto& in=pic.info;int w=in.w,h=in.h;float s=picFit()*(1<<pic.zoom);
 int rw=min(w,int(ceilf(ViewW/s))),rh=min(h,int(ceilf(ViewH/s)));
 int x0=constrain(int(pic.cx*w-rw/2.f),0,w-rw),y0=constrain(int(pic.cy*h-rh/2.f),0,h-rh);
 pic.cx=(x0+rw/2.f)/w;pic.cy=(y0+rh/2.f)/h;
 int ow=s<1?max(1,int(lroundf(rw*s))):rw,oh=s<1?max(1,int(lroundf(rh*s))):rh;
 j->nw=min(ViewW,max(1,int(lroundf(rw*s))));j->nh=min(ViewH,max(1,int(lroundf(rh*s))));
 j->nx=(ViewW-j->nw)/2;j->ny=ViewY+(ViewH-j->nh)/2;
 j->shift=in.format==m9img::Jpeg&&s<=.125f?3:0;j->info=in;
 bool ok;
 if(j->shift){
  int sw=(w+7)>>3,sh=(h+7)>>3,ax=x0>>3,ay=y0>>3,aw=min(sw-ax,(rw+7)>>3),ah=min(sh-ay,(rh+7)>>3);
  ok=j->sink.begin(sw,sh,ax,ay,aw,ah,min(ow,aw),min(oh,ah));
 }else ok=j->sink.begin(w,h,x0,y0,rw,rh,ow,oh);
 if(!ok){delete j;picFail("memory");return;}
 j->blob=pic.blob;pic.blob->refs++;j->sink.cancel=&j->cancel;pic.job=j;pic.state=Picture::Decoding;
#if MM_UI_PREVIEW
 j->ok=m9img::decode(j->blob->data,j->blob->size,j->info,j->sink,j->shift);j->done=true;
#else
 if(xTaskCreatePinnedToCore(picTask,"m9img",8192,j,1,nullptr,0)!=pdPASS){dropJob(pic.job);picFail("memory");return;}
#endif
 dirty=true;
}
bool picOpen(const String& p,uint32_t size){
 picCancel();unref(pic.blob);pic.error=nullptr;pic.info={};pic.zoom=0;pic.cx=pic.cy=.5f;pic.path=p;pic.fileSize=size;
 if(size>m9img::MaxFile){pic.state=Picture::Failed;pic.error="too large";m9img::release(pic.pix);pic.pix=nullptr;dirty=true;return true;}
 auto* b=new(std::nothrow) Blob;
 if(b)b->data=(uint8_t*)m9img::big(max<uint32_t>(size,1));
 if(!b||!b->data){delete b;notice(t("Not enough memory","Недостаточно памяти"),bad);return false;}
 b->size=size;b->refs=1;pic.blob=b;pic.loaded=0;pic.state=Picture::Reading;
 m9img::release(pic.pix);pic.pix=nullptr;dirty=true;return true;
}
// Starts a background search for the neighbouring image (dir -1/+1).
void picStep(int dir){pic.seek=dir;pic.seekPages=0;pic.seekOffset=offset;pic.seekPos=pos;dirty=true;}
void seekTick(){
 int i=pos+pic.seek;
 for(;i>=0&&i<int(rows.count);i+=pic.seek){
  auto& e=rows.items[i];String p=join(e.name);
  if(!e.dir&&imageName(p)&&m9files::localReadable(p)&&!privateName(p)){pos=i;pic.seek=0;target=p;picOpen(p,e.size);return;}
 }
 bool edge=pic.seek<0?!offset:!rows.more;
 if(edge||++pic.seekPages>64||!loaded){ // nothing more: return to the image we came from
  int dir=pic.seek;pic.seek=0;load(pic.seekOffset,pic.seekPos);
  notice(dir<0?t("First image","Первое изображение"):t("Last image","Последнее изображение"),dim);return;
 }
 if(pic.seek<0){load(offset-12,11);pos=int(rows.count);}else{load(offset+12,0);pos=-1;} // one listing page per tick
}
void picTick(){
 reap();
 if(pic.seek){seekTick();return;}
 if(pic.state==Picture::Reading){
  uint32_t size=pic.size();
  if(pic.loaded<size){ // One 4 KiB read per loop on the shared display/LoRa SPI bus.
   size_t n=0;uint32_t total=0;
   if(!m9files::readLocal(pic.path,pic.loaded,pic.blob->data+pic.loaded,size-pic.loaded,n,total)){picFail("read");return;}
   if(total!=size||!n){picFail("changed");return;}
   pic.loaded+=n;
  }
  dirty=true;
  if(pic.loaded<size)return;
  pic.info=m9img::probe(pic.blob->data,size);
  if(pic.info.error){picFail(pic.info.error);return;}
  picDecode();
 }
 Job* j=pic.job;
 if(pic.state==Picture::Decoding&&j&&j->done){
  __sync_synchronize();
  int ow=j->sink.ow,oh=j->sink.oh;uint16_t* out=j->ok?j->sink.finish():nullptr;
  if(out){m9img::release(pic.pix);pic.pix=out;pic.pw=ow;pic.ph=oh;pic.dx=j->nx;pic.dy=j->ny;pic.dw=j->nw;pic.dh=j->nh;pic.state=Picture::Ready;pic.error=nullptr;}
  dropJob(pic.job);
  if(!out)picFail("decode");
  dirty=true;
 }
}
String picError(){
 String e=pic.error?pic.error:"";
 if(e=="memory")return t("Not enough memory","Недостаточно памяти");
 if(e=="read")return t("Read error","Ошибка чтения");
 if(e=="too large")return t("Image too large","Изображение слишком большое");
 if(e=="progressive JPEG")return t("Progressive JPEG is not supported","Прогрессивный JPEG не поддерживается");
 if(e=="unknown image")return t("Unknown image format","Неизвестный формат изображения");
 if(e=="decode")return t("Damaged image","Изображение повреждено");
 if(e=="changed")return t("File changed, reopen it","Файл изменён, откройте снова");
 if(e=="busy")return t("Busy, try again","Занято, повторите");
 return t("Unsupported: ","Не поддерживается: ")+e;
}

// ---- text viewer
constexpr int TextRows=11,TextW=298;
m9text::Doc doc;
uint32_t top=0,hexTop=0;unsigned sub=0,topRows=1;bool viewEnd=false,jumpEnd=false;
String shown[TextRows];uint8_t tones[TextRows];unsigned shownCount=0;
String cells(const String& line){ // CSV/TSV: visible column breaks outside quotes
 char sep=m9text::extension(doc.path)=="tsv"?'\t':line.indexOf(';')>=0&&line.indexOf(',')<0?';':',';
 String r;bool q=false;
 for(unsigned i=0;i<line.length();i++){char c=line[i];if(c=='"')q=!q;
  if(!q&&(c==sep||(sep=='\t'&&c==' '&&i+1<line.length()&&line[i+1]==' ')))r+=" | ";else r+=c;}
 return r;
}
unsigned segRows(uint32_t i,String* out,unsigned max){
 String s=m9text::mask(doc.segment(i));if(doc.kind==m9text::Csv)s=cells(s);
 unsigned n=wrap(s,out,max,TextW);if(!n){out[0]="";n=1;}return n;
}
bool haveSeg(uint32_t i){while(i>=doc.segCount&&!doc.indexed&&!doc.broken())doc.indexStep(16384);return i<doc.segCount;}
// The rows of one segment, held only while the view is laid out: 640 bytes and their texts.
constexpr unsigned WrapMax=40;
std::unique_ptr<String[]> wrapRows(){return std::unique_ptr<String[]>(new(std::nothrow) String[WrapMax]);}
void textRefresh(){
 shownCount=0;viewEnd=false;
 if(doc.kind==m9text::Hex){
  uint8_t buf[TextRows*8];size_t n=0;doc.read(hexTop*8,buf,sizeof buf,n);
  for(size_t r=0;r*8<n&&r<TextRows;r++){shown[r]=m9text::hexRow((hexTop+r)*8,buf+r*8,min<size_t>(8,n-r*8));tones[r]=0;shownCount++;}
  viewEnd=shownCount<TextRows||(hexTop+TextRows)*8>=doc.length();return;
 }
 auto tmp=wrapRows();uint32_t i=top;unsigned skip=sub;
 if(!tmp){topRows=1;viewEnd=true;return;}
 while(shownCount<TextRows&&haveSeg(i)){
  unsigned n=segRows(i,tmp.get(),WrapMax);uint8_t tone=doc.kind==m9text::Csv&&i==0?4:m9text::Doc::tone(tmp[0],doc.kind);
  if(i==top)topRows=n;
  for(unsigned k=skip;k<n&&shownCount<TextRows;k++){shown[shownCount]=tmp[k];tones[shownCount++]=tone;}
  skip=0;i++;
 }
 viewEnd=shownCount<TextRows;
}
bool textDown(){
 if(doc.kind==m9text::Hex){if(viewEnd)return false;hexTop++;return true;}
 if(viewEnd)return false;
 uint32_t oldTop=top;unsigned oldSub=sub;
 if(sub+1<topRows)sub++;else if(haveSeg(top+1)){top++;sub=0;}else return false;
 textRefresh();
 if(shownCount<TextRows){top=oldTop;sub=oldSub;textRefresh();viewEnd=true;return false;}
 return true;
}
bool textUp(){
 if(doc.kind==m9text::Hex){if(!hexTop)return false;hexTop--;return true;}
 if(sub){sub--;return true;}
 if(!top)return false;
 auto tmp=wrapRows();if(!tmp)return false;
 top--;topRows=segRows(top,tmp.get(),WrapMax);sub=topRows-1;return true;
}
void textOpen(const String& p,uint32_t size){
 picClose();
 if(!doc.open(p,size)){doc.close();failure();return;}
 top=hexTop=0;sub=0;topRows=1;textRefresh();layer=Preview;dirty=true;
}
void textEnd(){
 jumpEnd=false;top=doc.segCount?doc.segCount-1:0;sub=0;textRefresh();
 for(int i=0;i<TextRows-1&&textUp();i++){}
 textRefresh();dirty=true;
}
void closeView(){
 doc.close();picClose();jumpEnd=false;shownCount=0;
 for(auto& row:shown){row.~String();new(&row) String();} // assigning an empty string would keep the text's buffer
}
// Reopens the shown file after a change through the network or USB.
void reopenView(){
 String p=layer==Image?pic.path:doc.path;bool hex=layer==Preview&&doc.kind==m9text::Hex&&!doc.binary;
 size_t n=0;uint32_t size=0;
 if(!m9files::readLocal(p,0,nullptr,0,n,size)){closeView();layer=Browse;notice(t("File removed","Файл удалён"),warn);return;}
 if(layer==Image){picOpen(p,size);}
 else{textOpen(p,size);if(hex){doc.kind=m9text::Hex;m9img::release(doc.segs);doc.segs=nullptr;textRefresh();}}
 notice(t("File changed","Файл изменён"),warn);
}
// Call every UI loop on any page: frees finished background decodes and
// closes the viewer once the Files page is left (also via notifications).
void service(){
 reap();
 if((layer==Image||layer==Preview)&&page!=FilesView){closeView();layer=Browse;}
}
String kindName(){
 static const char* const n[]={"TEXT","JSON","CSV","LOG","XML","HEX"};
 return String(n[doc.kind]);
}
void load(unsigned first,int pick){
 rows={};offset=first;
 loaded=m9files::list(path,offset,rows);
 if(loaded&&!rows.count&&offset){offset-=12;loaded=m9files::list(path,offset,rows);pick=11;}
 pos=constrain(pick,0,max(0,int(rows.count)-1));revision=m9share::session().revision;
 dirty=true;
}
void open(){
 closeView();depth=0;path="/";layer=Browse;load(0,0);
 if(loaded&&!m9files::usage().running)m9files::scanStart();
}
void tick(){
#if MM_UI_PREVIEW
 m9files::scanTick();
#endif
 service();
 if(layer==Image)picTick();
 if(layer==Preview){
  if(doc.changed){reopenView();return;}
  if(!doc.indexed&&doc.segs&&!doc.broken()){doc.indexStep(4096);dirty=true;}
  if(jumpEnd&&(doc.indexed||doc.broken()))textEnd();
 }
 static bool scanning=false;
 static uint32_t last=0;
 bool busy=m9files::usage().running;
 if(scanning!=busy||(busy&&millis()-last>=250)){dirty=true;last=millis();scanning=busy;}
 bool active=m9share::session().enabled();
 if(active!=lastShare){dirty=true;lastShare=active;}
 if(revision!=m9share::session().revision){
  String old=pos<int(rows.count)?rows.items[pos].name:String();
  load(offset,pos);
  bool found=false;
  for(unsigned i=0;i<rows.count;i++)if(rows.items[i].name==old){pos=i;found=true;break;}
  if((layer==Image||layer==Preview)&&!pic.seek){reopenView();return;}
  if(layer!=Space&&layer!=Share&&layer!=NewFolder&&layer!=Browse&&(!found||layer==Confirm)){
   if(layer==Image||layer==Preview)closeView();
   layer=Browse;notice(t("Retry","Повторить"),warn);
  }
 }
}
void preview(){
 if(!m9files::localReadable(target)||privateName(target)){notice(t("Private file","Личный файл"),warn);return;}
 size_t n=0;uint32_t size=0;uint8_t head[8]={};
 if(!m9files::readLocal(target,0,head,sizeof head,n,size)){failure();return;}
 bool image=imageName(target)||(n>=4&&(!memcmp(head,"\x89PNG",4)||(head[0]==0xff&&head[1]==0xd8&&head[2]==0xff)||!memcmp(head,"GIF8",4)||!memcmp(head,"qoif",4)||!memcmp(head,"MMT1",4)));
 if(image){if(picOpen(target,size))layer=Image;return;}
 textOpen(target,size);
}
String action(int i){
 switch(i){
 case 0:return t("Open","Открыть");
 case 1:return t("Rename","Переименовать");
 case 2:return t("Remove","Удалить");
 default:return t("New folder","Новая папка");
 }
}
void enter(){
 if(!rows.count&&m9files::protectedPath(path)){notice(t("Read only","Только чтение"),warn);return;}
 if(!rows.count){name="";layer=NewFolder;return;}
 auto& e=rows.items[pos];target=join(e.name);
 if(!e.dir){preview();return;}
 if(depth>=64){failure();return;}
 trail[depth++]=offset+pos;path=target;layer=Browse;load(0,0);
}
bool key(int k){
 if(k==KeyHome||k==KeyMsg||k==KeySet||k==KeyMap){if(layer==Image||layer==Preview){closeView();layer=Browse;}return false;}
 if(layer==Image){
  if(k==KeyBack||k==Enter){closeView();layer=Browse;return true;}
  if(k>='A'&&k<='Z')k+=32;
  if(pic.state!=Picture::Ready&&pic.state!=Picture::Decoding){if(k==KeyLeft||k==KeyRight)picStep(k==KeyLeft?-1:1);return true;}
  int z=pic.zoom;
  if(k=='o'||k=='+'||k=='=')z=min(picZoomMax(),z+1);
  else if(k=='i'||k=='-')z=max(0,z-1);
  else if(k=='0')z=0;
  if(z!=pic.zoom){pic.zoom=z;if(!z)pic.cx=pic.cy=.5f;picDecode();return true;}
  if(k==KeyLeft||k==KeyRight||k==KeyUp||k==KeyDown){
   if(!pic.zoom){if(k==KeyLeft||k==KeyUp)picStep(-1);else picStep(1);return true;}
   float s=picFit()*(1<<pic.zoom),fx=ViewW/s/pic.info.w/3,fy=ViewH/s/pic.info.h/3;
   pic.cx=constrain(pic.cx+(k==KeyLeft?-fx:k==KeyRight?fx:0),0.f,1.f);
   pic.cy=constrain(pic.cy+(k==KeyUp?-fy:k==KeyDown?fy:0),0.f,1.f);
   picDecode();
  }
  return true;
 }
 if(layer==Preview){
  if(k==KeyBack||k==Enter){closeView();layer=Browse;return true;}
  if(k>='A'&&k<='Z')k+=32;
  bool moved=false;jumpEnd=false;
  if(k==KeyDown)moved=textDown();
  else if(k==KeyUp)moved=textUp();
  else if(k==KeyRight||k==' ')for(int i=0;i<TextRows-1&&textDown();i++)moved=true;
  else if(k==KeyLeft)for(int i=0;i<TextRows-1&&textUp();i++)moved=true;
  else if(k=='t'){top=hexTop=0;sub=0;moved=true;}
  else if(k=='e'){
   if(doc.kind==m9text::Hex){uint32_t total=(doc.length()+7)/8;hexTop=total>TextRows?total-TextRows:0;moved=true;}
   else{jumpEnd=true;dirty=true;} // tick() indexes the rest, then jumps
  }else if(k=='h'&&!doc.binary){
   String p=doc.path;uint32_t size=doc.size;bool hex=doc.kind!=m9text::Hex;
   doc.open(p,size);if(hex){doc.kind=m9text::Hex;m9img::release(doc.segs);doc.segs=nullptr;}
   top=hexTop=0;sub=0;moved=true;
  }
  if(moved){textRefresh();dirty=true;}
  return true;
 }
 if(k==KeyBack){
  if(layer!=Browse){
   if(layer==Confirm||layer==Rename){choice=layer==Confirm?2:1;layer=Actions;}
   else layer=Browse;
   return true;
  }
  if(!depth)return false;
  int i=path.lastIndexOf('/');path=i>0?path.substring(0,i):String("/");
  unsigned index=trail[--depth];load(index/12*12,index%12);return true;
 }
 if(layer==Rename||layer==NewFolder){
  if(k==Enter){
   if(!name.length()||name.indexOf('/')>=0||name.indexOf('\\')>=0){failure();return true;}
   bool ok=layer==Rename?m9files::rename(target,join(name)):m9files::mkdir(join(name));
   if(!ok){failure();return true;}
   ++m9share::session().revision;layer=Browse;load(offset,pos);
  }else if(k==KeyAt)toggleLanguage();
  else if(k==Erase){if(name.length())name.remove(meshmesh::previousCharacter(name.c_str(),name.length()));}
  else if(k==KeyRight)toggleLastCase(name);
  else if(k>=32&&k<127&&!spaceSwitch(name,k)){
   String c=keyboard(k);if(name.length()+c.length()<=96)name+=c;
  }
  return true;
 }
 if(k>='A'&&k<='Z')k+=32;
 if(layer==Space){if(k=='r'){load(offset,pos);if(loaded)m9files::scanStart();}return true;}
 if(layer==Share){
  if(k==Enter){
   auto& service=m9share::session();
   if(service.enabled())service.stop();
   else if(!m9files::available())failure();
   else if(!portalActive()&&!internet.online()){change(Network);return true;}
   else service.start();
  }
  return true;
 }
 if(layer==Confirm){
  if(k==KeyLeft||k==KeyRight)choice=!choice;
  if(k==Enter){
   if(choice){if(!m9files::remove(target))failure();else ++m9share::session().revision;}
   layer=Browse;load(offset,pos);
  }
  return true;
 }
 if(layer==Actions){
  if(k==KeyDown||k==KeyUp)choice=(choice+(k==KeyDown?1:3))%4;
  if(k==Enter){
   if(!choice)enter();
   else if(choice==1){layer=Rename;name=rows.items[pos].name;}
   else if(choice==2){layer=Confirm;choice=0;}
   else{layer=NewFolder;name="";}
  }
  return true;
 }
 if(k=='w'){layer=Share;return true;}
 if(k=='r'){load(offset,pos);return true;}
 if(!loaded)return true;
 if(k=='s'){layer=Space;return true;}
 if(k=='m'&&rows.count&&m9files::protectedPath(join(rows.items[pos].name))){enter();return true;}
 if(k=='n'&&m9files::protectedPath(path)){
  notice(t("Read only","Только чтение"),warn);return true;
 }
 if(k=='n'){layer=NewFolder;name="";}
 else if(k==Enter||k==KeyRight)enter();
 else if(k==KeyLeft&&depth)return key(KeyBack);
 else if(k=='m'&&rows.count){target=join(rows.items[pos].name);layer=Actions;choice=0;}
 else if(k==KeyDown){
  if(pos+1<int(rows.count))pos++;
  else if(rows.more)load(offset+12,0);
 }else if(k==KeyUp){
  if(pos)pos--;else if(offset)load(offset-12,11);
 }
 return true;
}
void drawImage(){
 auto& c=g();mo::cur.fileDepth=depth+1;mo::cur.focusCount=0;
 c.fillRect(0,ViewY,320,ViewH,bar);
 if(pic.pix&&(pic.state==Picture::Ready||pic.state==Picture::Decoding)){
  uint16_t* px=c.getBuffer();
  for(int y=0;y<pic.dh;y++){
   const uint16_t* src=pic.pix+size_t(y*pic.ph/pic.dh)*pic.pw;uint16_t* dst=px+(pic.dy+y)*320+pic.dx;
   for(int x=0;x<pic.dw;x++)dst[x]=src[x*pic.pw/pic.dw];
  }
 }
 String nameText=pic.path.substring(pic.path.lastIndexOf('/')+1);
 // caption strip over the picture
 for(int i=ViewY*320;i<(ViewY+19)*320;i++)c.getBuffer()[i]=motion::half(motion::half(c.getBuffer()[i]));
 String meta=bytes(pic.fileSize);
 if(pic.info.w)meta=String(m9img::formatName(pic.info.format))+" · "+String(pic.info.w)+"x"+String(pic.info.h)+" · "+meta;
 if(pic.info.frames>1)meta+=" · "+String(pic.info.frames)+" fr";
 if(pic.zoom)meta+=" · x"+String(1<<pic.zoom);
 int mw=measure(meta,small);
 text(8,ViewY+13,fit(nameText,300-mw-14,bold),ink,bold);textRight(312,ViewY+13,meta,dim,small);
 if(pic.state==Picture::Reading){
  spinner(160,110,10,accent,bar);
  panel(90,134,140,4,card,2);panel(90,134,max(2,int(140ull*pic.loaded/max<uint32_t>(1,pic.fileSize))),4,accent,2);
  textCenter(160,156,t("Loading","Загрузка")+" · "+bytes(pic.loaded),dim,small);
 }else if(pic.state==Picture::Decoding){
  if(pic.pix)spinner(304,ViewY+ViewH-14,6,accent,bar);
  else{spinner(160,114,10,accent,bar);textCenter(160,146,t("Decoding","Декодирование"),dim,small);}
 }else if(pic.state==Picture::Failed){
  icon(IcHelp,160,98,17,warn,bar);
  textCenter(160,138,fit(picError(),290,bold),ink,bold);
  textCenter(160,158,fit(nameText,290,small),dim,small);
 }
 if(pic.seek)spinner(pic.seek<0?16:304,ViewY+ViewH/2,6,accent,bar);
 if(pic.zoom&&pic.state==Picture::Ready){ // where the view is inside the picture
  int mw2=44,mh2=max(8,int(44.f*pic.info.h/pic.info.w));if(mh2>44){mh2=44;mw2=max(8,int(44.f*pic.info.w/pic.info.h));}
  int bx=310-mw2,by=ViewY+ViewH-8-mh2;float s=picFit()*(1<<pic.zoom);
  float vw=min(1.f,ViewW/s/pic.info.w),vh=min(1.f,ViewH/s/pic.info.h);
  c.drawRect(bx,by,mw2,mh2,faint);
  c.drawRect(bx+int((pic.cx-vw/2)*mw2),by+int((pic.cy-vh/2)*mh2),max(3,int(vw*mw2)),max(3,int(vh*mh2)),accent);
 }
 if(pic.zoom)footer({{"<>",t("Move","Сдвиг")},{"I/O",t("Zoom","Масштаб")},{"BACK",t("Back","Назад")}});
 else footer({{"<>",t("Next","Следующее")},{"O",t("Zoom","Масштаб")},{"BACK",t("Back","Назад")}});
}
void drawText(){
 auto& c=g();mo::cur.fileDepth=depth+1;mo::cur.focusCount=0;
 String nameText=doc.path.substring(doc.path.lastIndexOf('/')+1);
 panel(8,25,304,34,card,9);
 c.drawRoundRect(17,31,13,17,2,doc.kind==m9text::Hex?violet:info);
 for(int j=0;j<3;j++)c.drawFastHLine(20,35+j*4,j==2?4:7,doc.kind==m9text::Hex?violet:info);
 String kind=kindName();int kw=measure(kind,small)+10;
 panel(304-kw,33,kw,15,doc.kind==m9text::Hex?violet:accent,5);text(304-kw+5,44,kind,bg,small);
 text(38,41,fit(nameText,258-kw,bold),ink,bold);
 uint32_t len=doc.length(),at=doc.kind==m9text::Hex?hexTop*8:(top<doc.segCount?doc.segs[top]:0);
 String sub2=bytes(doc.size);
 if(len)sub2+=" · "+String(unsigned(viewEnd?100:uint64_t(at)*100/len))+"%";
 if(doc.pretty)sub2+=" · "+t("formatted","отформатировано");
 if(doc.failed)sub2+=" · "+t("Read error","Ошибка чтения");
 else if(jumpEnd)sub2+=" · "+t("to the end…","к концу…");
 else if(doc.kind!=m9text::Hex&&!doc.indexed)sub2+=" · "+t("indexing","индексация");
 if(doc.capped)sub2+=" · "+t("shown in part","показано частично");
 text(38,53,fit(sub2,258-kw,small),doc.failed?bad:dim,small);
 if(doc.kind!=m9text::Hex&&!doc.indexed&&!doc.broken())spinner(296-kw,47,4,accent,card);
 static const uint16_t* toneColors[]={&ink,&dim,&warn,&bad,&accent};
 for(unsigned i=0;i<shownCount;i++){
  const Face& f=doc.kind==m9text::Hex?small:body;
  if(doc.kind==m9text::Hex){
   String& r=shown[i];text(10,76+i*14,r.substring(0,7),faint,f);text(48,76+i*14,r.substring(7,32),ink,f);text(176,76+i*14,r.substring(32),accent,f);
  }else text(10,75+i*14,shown[i],*toneColors[min<uint8_t>(tones[i],4)],tones[i]==4?bold:f);
 }
 if(!shownCount)textCenter(160,130,t("Empty file","Пустой файл"),dim);
 if(doc.kind==m9text::Hex){uint32_t total=(len+7)/8;scrollbar(min<uint32_t>(hexTop,65535),TextRows,min<uint32_t>(total,65535+TextRows),65,152);}
 else{uint32_t total=doc.indexed?doc.segCount:max<uint32_t>(doc.segCount,uint32_t(uint64_t(doc.segCount)*len/max<uint32_t>(1,doc.scanned)));
  scrollbar(top,min<uint32_t>(TextRows,total),max<uint32_t>(total,1),65,152);}
 if(doc.binary)footer({{"^v",t("Scroll","Прокрутка")},{"<>",t("Page","Страница")},{"T/E",t("Start/end","Начало/конец")},{"BACK",t("Back","Назад")}});
 else footer({{"^v",t("Scroll","Прокрутка")},{"<>",t("Page","Страница")},{"H",doc.kind==m9text::Hex?t("Text","Текст"):String("HEX")},{"BACK",t("Back","Назад")}});
}
void draw(){
 auto& c=g();bool on=m9share::session().enabled();
 if(layer==Image){drawImage();return;}
 if(layer==Preview){drawText();return;}
 if(layer==Space){
  mo::cur.fileDepth=depth+1;
  const auto& u=m9files::usage();
  String labels[]={t("Maps","Карты"),t("Documents","Документы"),t("Media","Медиа"),t("Archives","Архивы"),t("System","Система"),t("Other","Прочее")};
  uint16_t colors[]={accent,info,violet,warn,bad,dim};
  panel(8,25,304,47,card,9);
  text(18,43,t("Files","Файлы")+" · "+String(u.files)+" · "+bytes(u.bytes),ink,bold);
  if(u.running)spinner(296,39,6,accent,card);
  else if(u.skipped)textRight(300,43,"! "+String(u.skipped),warn,small);
  text(18,61,"SD · "+bytes(rows.used)+" / "+bytes(rows.total),dim,small);
  for(unsigned i=0;i<6;i++){
   int y=77+i*23;
   c.fillCircle(18,y+9,4,colors[i]);text(30,y+14,fit(labels[i],118),ink);
   panel(151,y+7,68,5,cardHi,2);
   if(u.category[i])panel(151,y+7,max(2,int(68*u.category[i]/u.bytes)),5,colors[i],2);
   textRight(304,y+13,bytes(u.category[i]),dim,small);
  }
  footer({{"R",t("Refresh","Обновить")},{"BACK",t("Back","Назад")}});return;
 }
 mo::cur.fileDepth=depth;selected=offset+pos; // expose the scrolling row to the compositor
 panel(8,25,304,34,card,9);icon(IcFolder,24,41,9,accent,card);
 String title=depth?path.substring(path.lastIndexOf('/')+1):String("SD /");
 text(41,40,fit(title,189,bold),ink,bold);
 text(41,52,loaded?bytes(rows.used)+" / "+bytes(rows.total):"SD",dim,small);
 if(loaded&&rows.total){
  panel(157,47,67,4,bg,2);
  panel(157,47,constrain(int(rows.used*67/rows.total),3,67),4,accent,2);
 }
 panel(239,31,66,21,on?accent:bg,7);
 icon(IcWifi,251,41,6,on?bg:dim,on?accent:bg);
 text(262,45,fit(on?t("On","Вкл"):t("Off","Выкл"),40,small),on?bg:dim,small);
 int first=constrain(pos-3,0,max(0,int(rows.count)-5));
 for(int i=first;i<min(int(rows.count),first+5);i++){
  auto& e=rows.items[i];int y=63+31*(i-first);bool focus=i==pos;
  listRow(y,29,focus);uint16_t fill=focus?cardHi:bg;
  if(e.dir)icon(IcFolder,27,y+14,9,warn,fill);
  else{
   c.drawRoundRect(21,y+6,13,17,2,imageName(join(e.name))?violet:info);
   for(int j=0;j<3;j++)c.drawFastHLine(24,y+10+j*4,j==2?4:7,info);
  }
  String child=join(e.name);bool locked=!e.dir&&(!m9files::localReadable(child)||privateName(child));
  if(locked)icon(IcLock,48,y+14,5,dim,fill);
  else if(!e.dir&&imageName(child)){c.fillRect(24,y+15,7,5,violet);c.fillCircle(30,y+10,2,warn);}
  text(locked?59:44,y+19,fit(e.name,locked?157:172),focus?ink:dim);
  uint64_t size=e.size;
  textRight(301,y+18,!e.dir||m9files::folderSize(child,size)?bytes(size):String("…"),focus?accent:dim,small);
 }
 if(!rows.count){
  icon(loaded?IcFolder:IcHelp,160,103,19,loaded?accent:warn,bg);
  textCenter(160,146,loaded?t("Empty folder","Папка пуста"):t("SD unavailable","SD недоступна"),ink,bold);
  textCenter(160,169,loaded?(m9files::protectedPath(path)?t("Read only","Только чтение"):"N · "+action(3)):"R · "+t("Retry","Повторить"),dim);
 }else scrollbar(offset+first,5,offset+rows.count+(rows.more?1:0),63,153);
 if(layer==Browse){
  if(!rows.count&&m9files::protectedPath(path)){
   footer({{"BACK",t("Back","Назад")},{"S",t("Storage","Память")},{"W","LAN"}});return;
  }
  if(rows.count&&m9files::protectedPath(join(rows.items[pos].name))){
   footer({{"OK",action(0)},{"R",t("Refresh","Обновить")},{"S",t("Storage","Память")},{"W","LAN"}});return;
  }
  footer({{"OK",rows.count?action(0):action(3)},{"M",t("Menu","Меню")},{"S",t("Storage","Память")},{"W","LAN"}});return;
 }
 mo::cur.focusCount=0; // the dialog owns focus while the list is dimmed
 for(int i=21*320;i<220*320;i++)c.getBuffer()[i]=motion::half(c.getBuffer()[i]);
 bool wide=layer==Share||layer==Actions;
 int y=wide?29:64,h=wide?184:135;
 mo::dialogAt(12,y,296,h,13);panel(12,y,296,h,card,13);
 if(layer==Share){
  bool connected=internet.online()||portalActive();
  icon(IcWifi,38,53,11,on?accent:dim,card);
  text(58,58,t("Network access","Доступ по сети"),ink,bold);
  textRight(292,57,on?t("On","Вкл"):t("Off","Выкл"),on?accent:dim);
  if(on&&connected){
   text(25,89,fit("http://"+(internet.online()?internet.address():String("192.168.4.1"))+"/files",270),accent);
   icon(IcKey,34,112,7,dim,card);text(52,117,portalPassword(),ink,bold);
  }else text(25,96,connected?"SD · HTTP":t("Connect to Wi-Fi","Подключитесь к Wi-Fi"),dim);
  text(25,149,fit(t("Auto-off after 15 min idle","Без активности отключится через 15 мин"),270,small),dim,small);
  panel(24,166,272,34,cardHi,9);
  textCenter(160,188,!connected&&!on?"Wi-Fi":on?t("Disable","Выключить"):t("Enable","Включить"),on?warn:accent,bold);
 }else if(layer==Actions){
  auto& e=rows.items[pos];text(24,52,fit(e.name,266,bold),ink,bold);
  text(24,68,fit(e.dir?String("SD")+path:bytes(e.size),260,small),dim,small);
  for(int i=0;i<4;i++){int top=77+i*32;
   if(i==choice){panel(22,top,276,30,cardHi,7);c.drawRoundRect(22,top,276,30,7,accent);focusCard(22,top,276,30,7);}
   text(35,top+20,action(i),i==2?bad:i==choice?accent:ink);
  }
 }else if(layer==Confirm){
  text(26,90,action(2)+"?",bad,bold);text(26,119,fit(rows.items[pos].name,264),ink);
  for(int i=0;i<2;i++){
   int x=23+i*140;panel(x,149,134,35,i==choice?cardHi:bg,8);
   textCenter(x+67,172,i?action(2):t("Cancel","Отмена"),i?bad:ink,bold);
  }
  footer({{"<>",t("Select","Выбор")},{"OK",choice?action(2):t("Cancel","Отмена")},{"BACK",t("Back","Назад")}});return;
 }else{
  text(25,94,layer==Rename?action(1):action(3),ink,bold);
  panel(23,110,274,40,bg,8);String tail=name;
  while(tail.length()&&measure(tail)>248){unsigned i=0;nextCp(tail,i);tail.remove(0,i);}
  text(33,135,tail,ink);c.drawFastVLine(35+measure(tail),121,17,accent);
  text(26,176,keyboardRussian?"RU":"EN",accent,small);
  footer({{"OK",t("Save","Сохранить")},{"BACK",t("Cancel","Отмена")}});return;
 }
 footer({{"OK",layer==Share?t("Toggle","Переключить"):t("Select","Выбор")},{"BACK",t("Back","Назад")}});
}
}
