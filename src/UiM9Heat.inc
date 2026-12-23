// Coverage on the map (docs/wardrive.md): what the wardrive log measured, as a smooth layer from red through yellow to
// green by SNR. Colour appears only within about one square (21 m and more) of a measurement; the rest of the map stays
// as it is. A ping nobody answered is a hollow mark: it does not prove that there is no coverage.
// Two pictures: one selection of trips, or the difference of two (the antenna comparison).
// Included by UiM9Field.inc in namespace field.
namespace heat {
using wdtrips::Pick;
constexpr int W=160,H=100;             // half of the map's 320x199
struct Buffers {float weight[W*H],value[W*H];uint16_t color[W*H];uint8_t alpha[W*H];uint8_t allowed[wdgrid::MaxSources];uint8_t order[wdgrid::MaxSources];};
Buffers* buf=nullptr;
bool on=false,loadedOn=false;          // NVS "meshmesh-ui"/"wd_heat"
bool versus=false;Pick pickA,pickB;    // versus: the picture is A minus B
uint8_t filter[3]={},filterSize=0;     // the chosen repeater; size 0: all of them
bool fade=false,fit=false;             // fit: show the whole selection once it is loaded
wdgrid::Comparison result;
uint32_t viewRevision=0,viewStamp=0,viewAt=0,allowedFor=0;int viewLevel=-1,viewGroup=-2;bool viewVersus=false;
double drawnLat=0,drawnLon=0;int drawnZoom=-1;uint32_t drawnStamp=0;

uint16_t mix(uint32_t a,uint32_t b,float k){
 auto part=[&](int s){return uint32_t((a>>s&255)+(int(b>>s&255)-int(a>>s&255))*k);};
 return rgb(part(16)<<16|part(8)<<8|part(0));
}
constexpr uint32_t Red=0xe5423f,Yellow=0xf4cc3a,Green=0x2fc466,Orange=0xf58a32,Neutral=0xa3adb8,Teal=0x19c7d6;
// q: quarter dB. The scale of the map: -10 dB and less, 0, +10 dB and more.
uint16_t scaleColor(float q){float k=constrain(q/40,-1.f,1.f);return k<0?mix(Yellow,Red,-k):mix(Yellow,Green,k);}
uint16_t deltaColor(float q){float k=constrain(q/24,-1.f,1.f);return k<0?mix(Neutral,Orange,-k):mix(Neutral,Teal,k);}
uint16_t colorOf(float q){return versus?deltaColor(q):scaleColor(q);}
String signedDb(float q){return String(q>0?"+":"")+String(q/4,1)+t(" dB"," дБ");}

bool memory(){
 if(buf)return true;
#if defined(MM_UI_PREVIEW)
 buf=(Buffers*)calloc(1,sizeof(Buffers));
#else
 buf=(Buffers*)heap_caps_calloc(1,sizeof(Buffers),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
#endif
 return buf;
}
// ---- Names
String sourceName(const uint8_t* hash,uint8_t size){
 const nodebook::Node* n=nullptr;return size&&nodebook::match(hash,min<uint8_t>(size,3),&n)==1&&n->name[0]?String(n->name):hashText(hash,size);}
String tripName(const wdtrips::Trip& trip){return trip.name[0]?String(trip.name):t("Trip ","Поездка ")+String(trip.number);}
String antennaName(uint8_t id){auto* a=wdtrips::antennaById(id);return a?String(a->name):t("No antenna","Без антенны");}
String pickName(const Pick& p){
 if(p.scope==Pick::All)return t("All trips","Все поездки");
 if(p.scope==Pick::OneAntenna)return antennaName(p.antenna);
 if(p.trip==wdtrips::Loose)return t("Outside trips","Вне поездок");
 auto* trip=wdtrips::find(p.trip);return trip?tripName(*trip):t("Trip deleted","Поездка удалена");
}
String filterName(){return filterSize?sourceName(filter,filterSize):t("All repeaters","Все ретрансляторы");}

// ---- What counts as a repeater: seen passing a packet on or answering a discovery, or known as one.
void allow(wdgrid::Grid& grid){
 grid.group();if(allowedFor==grid.sourceCount&&!wdtrips::loading()&&grid.sourceCount&&viewLevel>=0)return;
 memset(buf->allowed,0,sizeof buf->allowed);
 for(unsigned i=0;i<grid.sourceCount;i++){auto& s=grid.sources[i];if(s.hop||nodebook::match(s.hash,s.size))buf->allowed[s.group]=1;}
 allowedFor=grid.sourceCount;
}
// The group of the chosen repeater; MaxSources: it was not measured here.
int groupOf(const wdgrid::Grid& grid){
 if(!filterSize)return -1;
 for(unsigned i=0;i<grid.sourceCount;i++)if(grid.sources[i].size==filterSize&&!memcmp(grid.sources[i].hash,filter,filterSize))return grid.sources[i].group;
 for(unsigned i=0;i<grid.sourceCount;i++){auto& s=grid.sources[i];if(!s.joined&&!memcmp(s.hash,filter,min(s.size,filterSize)))return i;}
 return wdgrid::MaxSources;
}
struct Entry {uint32_t count;float mean;};
Entry entry(const wdgrid::Grid& grid,unsigned group){
 Entry e{0,0};int64_t sum=0;for(unsigned i=0;i<grid.sourceCount;i++)if(grid.sources[i].group==group){e.count+=grid.sources[i].count;sum+=grid.sources[i].sum;}
 e.mean=e.count?float(sum)/e.count:0;return e;}
// Repeaters to choose from, the most measured first.
unsigned choices(){
 auto* grid=wdtrips::grid();if(!grid||!memory())return 0;
 allow(*grid);unsigned n=0;uint32_t counts[64];
 for(unsigned i=0;i<grid->sourceCount;i++){
  if(grid->sources[i].group!=i||!buf->allowed[i])continue;
  uint32_t c=entry(*grid,i).count;if(n==64&&c<=counts[63])continue;
  unsigned k=n<64?n++:63;while(k&&counts[k-1]<c){counts[k]=counts[k-1];buf->order[k]=buf->order[k-1];k--;}
  counts[k]=c;buf->order[k]=i;}
 return n;
}

// ---- Selection
void touch(){viewLevel=-1;fade=true;dirty=true;}
bool ask(){
 bool good=memory()&&(versus?wdtrips::compare(pickA,pickB):wdtrips::show(pickA));
 if(!good)notice(t("Not enough memory","Недостаточно памяти"),bad);
 return good;
}
void store(){Preferences p;if(p.begin("meshmesh-ui",false)){if(p.getBool("wd_heat",false)!=on)p.putBool("wd_heat",on);p.end();}}
void set(bool want,bool tell=true){
 if(want&&!ask())return;
 bool turned=on!=want;on=want;if(turned)store();
 if(!on)wdtrips::release();
 touch();if(tell)notice(on?t("Coverage on","Покрытие включено"):t("Coverage off","Покрытие выключено"),on?accent:dim);
}
void choose(const Pick& p){versus=false;pickA=p;if(on)ask();touch();}
void toggle(){if(on&&versus){choose(Pick());return;}set(!on);}
// The map with a selection; whole: moved to where it was measured.
void open(const Pick& a,const Pick* b,bool whole){versus=b;pickA=a;if(b)pickB=*b;set(true,false);fit=whole&&on;}

// ---- The picture
bool refresh(uint32_t now){
 auto* grid=wdtrips::grid();auto* view=wdtrips::view();if(!grid||!view||!memory())return false;
 int level=versus?0:min(wdgrid::Level,int(maps.zoom)+5);
 allow(*grid);int group=groupOf(*grid);
 bool other=level!=viewLevel||group!=viewGroup||versus!=viewVersus;
 if(!other&&(grid->revision==viewRevision||now-viewAt<(wdtrips::loading()?700u:250u)))return true;
 if(versus)result=grid->compare(*view,group,buf->allowed);
 else grid->view(*view,level,group,buf->allowed);
 viewLevel=level;viewGroup=group;viewVersus=versus;viewRevision=grid->revision;viewAt=now;viewStamp++;return true;
}
void render(){
 auto& view=*wdtrips::view();
 memset(buf->weight,0,sizeof buf->weight);memset(buf->value,0,sizeof buf->value);
 const double world=256.0*(1UL<<maps.zoom),side=world/double(1UL<<view.level);
 const double left=(maps.longitude+180)/360*world-160,top=mercatorY(maps.latitude)*world-99; // the map is centred on row 120, 99 rows under its top
 const float radius=max(3.5f,float(side*.95/2)),r2=radius*radius;
 for(unsigned i=0;i<view.count;i++){
  auto& s=view.items[i];if(!s.count)continue;
  double x=(s.x+.5)*side-left;if(x<-world/2)x+=world;if(x>world/2)x-=world;
  float cx=x/2,cy=((s.y+.5)*side-top)/2;
  if(cx<-radius||cy<-radius||cx>W+radius||cy>H+radius)continue;
  float v=s.value();
  for(int y=max(0,int(ceilf(cy-radius)));y<=min(H-1,int(cy+radius));y++)for(int px=max(0,int(ceilf(cx-radius)));px<=min(W-1,int(cx+radius));px++){
   float d=((px-cx)*(px-cx)+(y-cy)*(y-cy))/r2;if(d>=1)continue;
   float k=(1-d)*(1-d);buf->weight[y*W+px]+=k;buf->value[y*W+px]+=k*v;}
 }
 for(int i=0;i<W*H;i++){
  float k=buf->weight[i];if(k<=.02f){buf->alpha[i]=0;continue;}
  float a=min(1.f,k/.45f);buf->alpha[i]=uint8_t(a*a*(3-2*a)*21+.5f);buf->value[i]/=k;buf->color[i]=colorOf(buf->value[i]);}
 drawnLat=maps.latitude;drawnLon=maps.longitude;drawnZoom=maps.zoom;drawnStamp=viewStamp;
}
void fitView(){
 auto* grid=wdtrips::grid();fit=false;if(!grid||!grid->cellCount)return;
 uint32_t x0=UINT32_MAX,y0=UINT32_MAX,x1=0,y1=0;
 for(unsigned i=0;i<grid->cellCount;i++){auto& c=grid->cells[i];x0=min(x0,c.x);x1=max(x1,c.x);y0=min(y0,c.y);y1=max(y1,c.y);}
 double all=double(1UL<<grid->level),w=(x1+1-x0)/all,h=(y1+1-y0)/all,y=(double(y0)+y1+1)/2/all;
 int z=17;while(z>Maps::MinZoom&&(w*256*(1UL<<z)>270||h*256*(1UL<<z)>130))z--;
 maps.follow=false;maps.center(atan(sinh(M_PI*(1-2*y)))*180/M_PI,(double(x0)+x1+1)/2/all*360-180);maps.changeZoom(z-int(maps.zoom));fade=true;
}
void draw(){
 if(!loadedOn){loadedOn=true;Preferences p;if(p.begin("meshmesh-ui",true)){on=p.getBool("wd_heat",false);p.end();}if(on&&!wdtrips::grid())ask();}
 if(!on)return;
 if(!wdtrips::grid()){if(!ask()){on=false;return;}}
 if(fit&&!wdtrips::loading())fitView();
 if(fade){mo::cur.mapFade=true;fade=false;}
 if(!maps.haveCenter||!refresh(millis()))return;
 if(drawnStamp!=viewStamp||drawnZoom!=int(maps.zoom)||drawnLat!=maps.latitude||drawnLon!=maps.longitude)render();
 auto* px=g().getBuffer();
 for(int y=0;y<199;y++){const uint8_t* a=buf->alpha+(y/2)*W;const uint16_t* c=buf->color+(y/2)*W;uint16_t* to=px+(21+y)*320;
  for(int x=0;x<320;x++)if(a[x/2])to[x]=motion::blend(to[x],c[x/2],a[x/2]);}
 if(versus)return;
 auto& view=*wdtrips::view();const double all=double(1UL<<view.level);
 for(unsigned i=0;i<view.count;i++){
  auto& s=view.items[i];if(!s.pings||s.heard)continue;
  double lat=atan(sinh(M_PI*(1-2*(s.y+.5)/all)))*180/M_PI;auto p=project({lat,(s.x+.5)/all*360-180});
  if(p.x<5||p.x>314||p.y<27||p.y>213)continue;
  int x=lround(p.x),y=lround(p.y);g().drawCircle(x,y,3,bar);g().drawCircle(x,y,2,ink);}
}
// The value under the cross in the middle of the map; false: nothing was measured there.
bool center(float& value){
 int i=49*W+80;if(!buf||drawnZoom<0||buf->alpha[i]<4)return false;value=buf->value[i];return true;}
int legendBottom(){return on?98:55;}
void scaleBar(int x,int y,int w,int h){for(int i=0;i<w;i++)g().drawFastVLine(x+i,y,h,versus?deltaColor((float(i)/(w-1)*2-1)*24):scaleColor((float(i)/(w-1)*2-1)*40));}
void legend(){
 if(!on)return;
 auto& d=g();panel(7,54,150,40,card,9);
 bool loading=wdtrips::loading();auto* view=wdtrips::view();
 String name=versus?::fit(pickName(pickA),58,small)+" / "+::fit(pickName(pickB),58,small):filterSize||pickA.scope==Pick::All?filterName():pickName(pickA);
 text(15,66,::fit(name,loading?104:134,small),ink,small);
 if(loading){textRight(150,66,String(int(wdtrips::progress()*100))+"%",accent,small);dirty=dirty||millis()-lastDraw>500;}
 scaleBar(15,71,78,6);d.drawFastVLine(54,70,8,card);
 if(versus){text(15,88,"B",dim,small);textRight(94,88,"A",dim,small);textCenter(54,88,"0",dim,small);}
 else{text(15,88,"-10",dim,small);textCenter(54,88,"0",dim,small);textRight(94,88,"+10",dim,small);}
 float v;bool have=center(v);
 if(have)textRight(150,84,signedDb(v),colorOf(v),bold);
 else textRight(150,82,!loading&&view&&!view->count?t("empty","пусто"):t("no data","нет данных"),faint,small);
}
// Loading goes on in the background: the picture follows it.
void tick(uint32_t now){
 static uint32_t seen=0,at=0;static bool was=false;auto* grid=wdtrips::grid();if(!on||!grid||page!=Map)return;
 bool loading=wdtrips::loading();if(was&&!loading){dirty=true;seen=grid->revision;if(wdtrips::loadFailed())notice(t("The SD card was not read whole","SD-карта прочитана не полностью"),warn);}
 was=loading;if(seen!=grid->revision&&now-at>=700){seen=grid->revision;at=now;dirty=true;}
}

// ---- The choice on the map: repeaters on one page, trips and antennas on the other (left and right).
int tab=0,row=0;
unsigned pickRows(){return 1+wdtrips::antennas()+(wdtrips::looseCount()?1:0)+wdtrips::count();}
Pick pickAt(unsigned i){
 Pick p;if(!i)return p;
 i--;if(i<wdtrips::antennas()){p.scope=Pick::OneAntenna;p.antenna=wdtrips::antenna(i)->id;return p;}
 i-=wdtrips::antennas();p.scope=Pick::OneTrip;if(i<wdtrips::count()){p.trip=wdtrips::at(i)->id;return p;}
 p.trip=wdtrips::Loose;return p;
}
void openChoice(){tab=0;row=0;if(!on)set(true,false);if(versus)choose(Pick());unsigned n=choices();if(filterSize&&wdtrips::grid()){int k=groupOf(*wdtrips::grid());for(unsigned i=0;i<n;i++)if(buf->order[i]==k)row=i+1;}}
int choiceRows(){return tab?int(pickRows()):1+int(choices());}
void sourceRow(int y,int h,bool focus,unsigned group){
 auto& grid=*wdtrips::grid();auto& s=grid.sources[group];auto e=entry(grid,group);
 text(38,y+h/2+5,::fit(sourceName(s.hash,s.size),146),focus?ink:dim);
 textRight(234,y+h/2+4,String(e.count),faint,small);textRight(300,y+h/2+5,signedDb(e.mean),scaleColor(e.mean),bold);
}
void drawChoice(bool tabs=true){
 for(int i=0;i<(tabs?2:0);i++){int x=8+i*153;panel(x,25,151,22,i==tab?cardHi:card,7);textCenter(x+75,40,i?t("Trips","Поездки"):t("Repeaters","Ретрансляторы"),i==tab?accent:dim,bold);}
 int rows=choiceRows();row=constrain(row,0,rows-1);int first=constrain(row-3,0,max(0,rows-6));selected=row;
 for(int i=first;i<rows&&i<first+6;i++){
  int y=(tabs?51:28)+(i-first)*28;bool focus=i==row,chosen=tab?!versus&&pickAt(i)==pickA:i?viewGroup==buf->order[i-1]:!filterSize;listRow(y,27,focus);
  g().drawCircle(24,y+13,5,chosen?accent:faint);if(chosen)g().fillCircle(24,y+13,3,accent);
  if(!tab){if(!i)text(38,y+18,tabs?t("All repeaters: the best one","Все: лучший ретранслятор"):t("All repeaters","Все ретрансляторы"),focus?ink:dim);else sourceRow(y,27,focus,buf->order[i-1]);continue;}
  Pick p=pickAt(i);text(38,y+18,::fit(pickName(p),180),focus?ink:dim);
  auto* trip=p.scope==Pick::OneTrip?wdtrips::find(p.trip):nullptr;
  textRight(300,y+17,trip?timeText(trip->started):p.scope==Pick::OneAntenna?t("antenna","антенна"):String(),faint,small);
 }
 scrollbar(first,6,rows,tabs?51:28,168);
 if(!tab&&rows==1)textCenter(160,130,wdtrips::loading()?t("Reading trips...","Читаю поездки..."):t("No repeaters measured yet","Замеров ретрансляторов пока нет"),faint,small);
 if(!tabs)footer({{"OK",t("Choose","Выбрать")},{"BACK",t("Back","Назад")}});
 else footer({{"OK",t("Show","Показать")},{"<>",tab?t("Repeaters","Ретрансляторы"):t("Trips","Поездки")},{"BACK",t("Back","Назад")}});
}
// true: chosen, back to the map.
bool choiceKey(int k){
 int rows=choiceRows();
 if(k==KeyLeft||k==KeyRight){tab=!tab;row=0;if(tab)for(unsigned i=0;i<pickRows();i++)if(pickAt(i)==pickA)row=i;}
 if(k==KeyUp||k==KeyDown)row=(row+rows+(k==KeyDown?1:-1))%rows;
 if(k!=Enter)return false;
 row=min(row,rows-1);
 if(tab){choose(pickAt(row));fit=pickA.scope!=Pick::All;return true;}
 if(!row)filterSize=0;else{auto& s=wdtrips::grid()->sources[buf->order[row-1]];memcpy(filter,s.hash,3);filterSize=s.size;}
 touch();return true;
}
}
