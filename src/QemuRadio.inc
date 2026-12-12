// MM_QEMU only. UART2 packet transport (UART1 carries the paravirtual screen); not an SX1262/RadioLib model.
namespace qradio {
HardwareSerial uart(2);
RadioProfile profile;
uint32_t done=0,announced=0;
uint16_t crc(const uint8_t* b,size_t n){uint16_t c=0xffff;while(n--){c^=uint16_t(*b++)<<8;for(int i=0;i<8;i++)c=c&0x8000?(c<<1)^0x1021:c<<1;}return c;}
void send(uint8_t type,const uint8_t* b,unsigned n){uint8_t f[266]={0x4d,0x52,type,uint8_t(n),uint8_t(n>>8)};memcpy(f+5,b,n);uint16_t c=crc(f+2,n+3);f[n+5]=c;f[n+6]=c>>8;uart.write(f,n+7);}
void announce(){uint32_t p[4]={uint32_t(lroundf(profile.frequency*1000000)),uint32_t(lroundf(profile.bandwidth*1000)),profile.sf,profile.cr};send(1,(uint8_t*)p,sizeof p);announced=millis();}
void begin(const RadioProfile& p){static bool started=false;if(!started){uart.setRxBufferSize(4096);uart.begin(115200,SERIAL_8N1,18,17);started=true;}profile=p;announce();}
uint32_t airtime(int n){float symbol=powf(2,profile.sf)/profile.bandwidth;int de=symbol>=16;float payload=8+max(0.0f,ceilf((8*n-4*profile.sf+44.0f)/(4*(profile.sf-2*de)))*profile.cr);return max(1U,uint32_t(ceilf(( (profile.sf<=8?32:16)+4.25f+payload)*symbol)));}
int receive(uint8_t* out,int cap,float& rssi,float& snr){
 if(millis()-announced>1000)announce();
 static uint8_t f[266];static unsigned used=0;static uint32_t lastByte=0;
 if(used&&millis()-lastByte>1000)used=0;
 while(uart.available()){
  uint8_t b=uart.read();lastByte=millis();if(!used&&b!=0x4d)continue;if(used==1&&b!=0x52){used=b==0x4d?1:0;continue;}f[used++]=b;
  if(used<5)continue;unsigned n=f[3]|unsigned(f[4])<<8;if(n>259){used=0;continue;}if(used<n+7)continue;used=0;
  if(crc(f+2,n+3)!=(f[n+5]|uint16_t(f[n+6])<<8)||f[2]!=3||n<4||n-4>unsigned(cap))continue;
  int16_t rs=int16_t(f[5]|uint16_t(f[6])<<8),sn=int16_t(f[7]|uint16_t(f[8])<<8);rssi=rs/4.0f;snr=sn/4.0f;memcpy(out,f+9,n-4);return n-4;
 }return 0;
}
}
