// Incremental SD terrain scan shared by the keyboard and touch views.
struct LinkModel {
 enum Mode {Off,PickA,PickB,Running,Ready,Missing,Range} mode=Off;
 atlas::Point a{},b{};
 String target;
 bool overlay=false;
 int ha=2,hb=10;
 float mhz=0;
 static constexpr int N=256;
 float raw[N+1];
 atlas::Sample profile[N+1];
 atlas::Clearance result;
 struct Step {int metres,degrees;float score;};
 Step best[3];
 int count=0,trial=0,index=0;
 atlas::Path path{{0,0},{0,0}};
 void close(){overlay=false;mode=Off;maps.resetHeights();}
 void open(){
  Preferences p;
  if(p.begin("mm-map",true)){ha=constrain(int(p.getUChar("antA",2)),1,100);hb=constrain(int(p.getUChar("antB",10)),1,100);p.end();}
  int32_t lat,lon;bool phone;
  mode=PickA;
  if(wardrive::position(lat,lon,phone)&&abs(lat)<=85051128){a={lat/1e6,lon/1e6};mode=PickB;}
 }
 void start(){
  overlay=false;count=trial=index=0;mhz=config.frequency;path=atlas::Path(a,b);
  mode=path.length<100||path.length>50000||!(mhz>0)?Range:Running;
 }
 void next(){
  index=0;
  if(++trial>16){mode=Ready;dirty=true;return;}
  path=atlas::Path(atlas::step(a,trial<=8?150:300,(trial-1)%8*45),b);
 }
 void tick(){
  if(mode<Running)return;
  if(mhz!=config.frequency){start();dirty=true;}
  if(mode!=Running)return;
  if(path.length<100){next();return;}
  for(int n=0;n<16;n++){
   auto pt=path.at(double(index)/N);
   if(!maps.heightAt(pt.lat,pt.lon,raw[index]))return;
   if(!isfinite(raw[index])){
    if(!trial){mode=Missing;maps.resetHeights();dirty=true;}else next();
    return;
   }
   if(++index>N){
    atlas::Clearance c;
    for(int i=0;i<=N;i++){
     auto s=atlas::sample(path.length,double(i)/N,mhz,raw[0]+ha,raw[N]+hb,raw[i]);
     if(!trial)profile[i]=s;
     if(i&&i<N)c.add(s,i);
    }
    if(!trial)result=c;
    else{
     int at=0;while(at<count&&best[at].score>=c.los)at++;
     if(at<3){
      for(int j=2;j>at;j--)best[j]=best[j-1];
      best[at]={trial<=8?150:300,(trial-1)%8*45,c.los};
      if(count<3)count++;
     }
    }
    next();return;
   }
  }
 }
 void adjust(int arg){
  int& val=abs(arg)==1?ha:hb;
  val=constrain(val+(arg>0?1:-1),1,100);
  Preferences p;if(p.begin("mm-map",false)){p.putUChar(abs(arg)==1?"antA":"antB",val);p.end();}
  if(mode>=Running)start();
 }
};
