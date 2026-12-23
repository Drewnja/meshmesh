// Fixed-width private SD record, local native little endian. Do not write uninitialised padding.
namespace logdata {
constexpr unsigned Batch=12;
constexpr uint32_t Magic=0x3143544d;
struct Sample {
 uint32_t magic,trip,nonce,utc;
 int32_t lat,lon;
 uint8_t key[32],success;
 int8_t snr,rssi;
 uint8_t reserved;
 uint32_t crc;
};
static_assert(sizeof(Sample)==64,"coverage record format");
uint32_t checksum(const void* ptr,size_t n){
 const auto* data=static_cast<const uint8_t*>(ptr);uint32_t c=~0u;
 while(n--){c^=*data++;for(int i=0;i<8;i++)c=(c>>1)^((c&1)?0xedb88320u:0);}
 return ~c;
}
bool valid(const Sample& p,uint32_t trip){
 return p.magic==Magic&&p.trip==trip&&p.utc>=1735689600u&&p.success<=1&&
  p.lat>=-90000000&&p.lat<=90000000&&p.lon>=-180000000&&p.lon<=180000000&&
  p.crc==checksum(&p,offsetof(Sample,crc));
}
// MeshCoreTel uses the full repeater public key; the sender, Wi-Fi/BLE data and antenna label stay private.
// The reference sample ID ends with an eight-character geohash (20 bits per axis).
void geohash(int32_t lat,int32_t lon,char (&out)[9]){
 constexpr char alphabet[]="0123456789bcdefghjkmnpqrstuvwxyz";
 uint32_t x=uint64_t(lon+180000000)*(1<<20)/360000000;
 uint32_t y=uint64_t(lat+90000000)*(1<<20)/180000000;
 if(x==1u<<20)--x;
 if(y==1u<<20)--y;
 unsigned code=0;
 for(unsigned i=0;i<40;i++){
  code=code*2+(((i&1?y:x)>>(19-i/2))&1);
  if(i%5==4){out[i/5]=alphabet[code];code=0;}
 }
 out[8]=0;
}
bool format(const Sample& p,char* out,size_t cap){
 char cell[9];geohash(p.lat,p.lon,cell);
 time_t utc=p.utc;struct tm t{};
 char stamp[28];if(!gmtime_r(&utc,&t)||!strftime(stamp,sizeof stamp,"%Y-%m-%dT%H:%M:%S.000Z",&t))return false;
 char id[65]="Unknown",snr[16]="null",rssi[16]="null";
 if(p.success){
  constexpr char hex[]="0123456789ABCDEF";
  for(unsigned i=0;i<32;i++){id[2*i]=hex[p.key[i]>>4];id[2*i+1]=hex[p.key[i]&15];}
  id[64]=0;
  snprintf(snr,sizeof snr,"%d",int(lround(p.snr/4.0)));
  snprintf(rssi,sizeof rssi,"%d",int(p.rssi));
 }
 int n=snprintf(out,cap,"{\"id\":\"%lu000_%08lx_%s\",\"nodeId\":\"%s\",\"repeaterName\":\"%s\","
  "\"latitude\":%.6f,\"longitude\":%.6f,\"rssi\":%s,\"snr\":%s,\"pingSuccess\":%s,"
  "\"timestamp\":\"%s\",\"appVersion\":\"MeshMesh/" MESHMM_VERSION "\"}",
  (unsigned long)p.utc,(unsigned long)p.nonce,cell,id,id,
  p.lat/1e6,p.lon/1e6,rssi,snr,p.success?"true":"false",stamp);
 return n>0&&size_t(n)<cap;
}
struct Progress {uint32_t trip,count,last,skipped,crc;};
bool readAt(FILE* f,uint32_t i,uint32_t trip,Sample& p){
 return i<0x7fffffffu/sizeof p&&!fseek(f,long(i*sizeof p),SEEK_SET)&&fread(&p,1,sizeof p,f)==sizeof p&&valid(p,trip);
}
uint32_t resume(FILE* samples,FILE* saved,uint32_t trip,uint32_t count,uint32_t& skipped){
 if(!saved)return 0;
 Progress q;Sample p;uint32_t best=0;
 for(int i=0;i<2&&fread(&q,sizeof q,1,saved)==1;i++){
  if(q.trip==trip&&q.count>best&&q.count<=count&&q.crc==checksum(&q,offsetof(Progress,crc))&&
     readAt(samples,q.count-1,trip,p)&&p.crc==q.last&&q.skipped<q.count){best=q.count;skipped=q.skipped;}
 }
 return best;
}
bool commit(FILE* f){bool ok=!fflush(f)&&!fsync(fileno(f));return fclose(f)==0&&ok;}
bool checkpoint(const char* path,uint32_t trip,uint32_t count,uint32_t last,uint32_t skipped){
 // Two alternating slots. A torn write leaves the previous confirmed prefix intact.
 Progress q{trip,count,last,skipped,0};q.crc=checksum(&q,offsetof(Progress,crc));
 FILE* f=fopen(path,"r+b");if(!f&&errno==ENOENT)f=fopen(path,"w+b");if(!f)return false;
 unsigned slot=0;uint32_t newest=0;
 Progress old;
 for(unsigned i=0;i<2&&fread(&old,sizeof old,1,f)==1;i++){
  if(old.trip==trip&&old.count>newest&&old.crc==checksum(&old,offsetof(Progress,crc))){
   slot=1-i;newest=old.count;
  }
 }
 if(ferror(f)){fclose(f);return false;}
 bool ok=!fseek(f,slot*sizeof q,SEEK_SET)&&fwrite(&q,sizeof q,1,f)==1;
 return commit(f)&&ok;
}
}
