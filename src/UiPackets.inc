// Packet log presentation for the existing M9/T-Deck/T5 canvas. Backend port: Murmur 599bb0c / bd930ac (MIT).
packetlog::Entry packetDetails;
packetlog::Entry* packetFrozen=nullptr;
unsigned packetFrozenCount=0;bool packetInfo=false;uint32_t packetDrawn=0;
unsigned packetCount(){return packetFrozen?packetFrozenCount:packetlog::count();}
const packetlog::Entry& packetAt(unsigned i){return packetFrozen?packetFrozen[i]:packetlog::at(i);}
String packetHex(const uint8_t* b,unsigned n){String s;for(unsigned i=0;i<n;i++){char v[3];snprintf(v,sizeof v,"%02X",b[i]);s+=v;}return s;}
void packetClose(){free(packetFrozen);packetFrozen=nullptr;packetFrozenCount=0;packetInfo=false;}
void drawPackets(){
 packetDrawn=packetlog::total();
 if(packetInfo){
  const auto& e=packetDetails;String rows[14];unsigned n=0;
  rows[n++]=String(e.tx?"TX  ":"RX  ")+packetlog::typeName(e.type)+"  "+String(e.len)+" B";
  if(e.who[0])rows[n++]=e.who;
  rows[n++]=String("F/D: ")+(packetlog::flood(e)?"F":"D")+"  "+String(e.hops)+"  "+(packetlog::scoped(e)?"*":"");
  rows[n++]=packetHex(e.path,min<unsigned>(sizeof e.path,e.hops*e.hashSize));
  if(!e.tx)rows[n++]=String("SNR ")+String(e.snr4/4.f,1)+" dB  RSSI "+String(e.rssi)+" dBm";
  if(e.type==packetlog::Advert){const auto& a=e.d.advert;rows[n++]=String("ADVERT ")+String(a.kind)+"  "+packetHex(a.key,sizeof a.key);rows[n++]=String("UTC ")+String(a.time);if(a.position)rows[n++]=String(a.lat/1e6,5)+", "+String(a.lon/1e6,5);}
  else if(e.type==packetlog::Trace){const auto& a=e.d.trace;rows[n++]=String("TRACE ")+String(a.hops)+"  "+packetHex(a.hash,min<unsigned>(sizeof a.hash,a.hops));String snr="SNR ";for(unsigned i=0;i<min<unsigned>(sizeof e.path,e.hops);i++)snr+=String(int8_t(e.path[i])/4.f,1)+" ";rows[n++]=snr;}
  else if(e.type==packetlog::Msg||e.type==packetlog::Req||e.type==packetlog::Resp||e.type==packetlog::Path||e.type==packetlog::Anon)rows[n++]=packetHex(&e.d.direct.from,1)+" -> "+packetHex(&e.d.direct.to,1);
  for(unsigned i=0;i<n&&i<10;i++)text(10,38+i*18,fit(rows[i],300,small),i?dim:ink,small);
  footer({{"BACK",t("Back","Назад")}});return;
 }
 unsigned count=packetCount();selected=constrain(selected,0,max(0,int(count)-1));unsigned first=selected/7*7;
 for(unsigned row=0;row<7&&first+row<count;row++){
  unsigned i=first+row;const auto& e=packetAt(i);int y=28+row*24;bool sel=i==unsigned(selected);
  if(sel)panel(4,y,312,23,card,4);
  String s=String(e.tx?"TX ":"RX ")+packetlog::typeName(e.type)+" "+String(packetlog::flood(e)?"F":"D")+String(e.hops)+" "+e.who;
  text(9,y+10,fit(s,290,small),sel?ink:dim,small);
  text(9,y+20,String((millis()-e.at)/1000)+t("s","с")+"  "+(e.tx?String(e.len)+" B":String(e.snr4/4.f,1)+" dB / "+String(e.rssi)+" dBm"),faint,small);
  target(4,y,312,24,i);
 }
 scrollbar(first,7,count,25,170);
 footer({{"OK",t("Details","Карточка")},{"ADV",packetFrozen?t("Run","Запуск"):t("Pause","Пауза")},{"BACK",t("Back","Назад")}});
}
bool packetsKey(int key){
 if(packetInfo){if(key==KeyBack||key==Enter){packetInfo=false;return true;}return key==KeyUp||key==KeyDown;}
 if(key==KeyUp||key==KeyDown){unsigned n=packetCount();if(n)selected=(selected+(key==KeyUp?-1:1)+n)%n;return true;}
 if(key==Enter){if(packetCount()){packetDetails=packetAt(selected);packetInfo=true;}return true;}
 if(key==KeyAdv){if(packetFrozen){packetClose();selected=0;}else{
  packetFrozenCount=packetlog::count();packetFrozen=(packetlog::Entry*)malloc(sizeof(packetlog::Entry)*max(1u,packetFrozenCount));
  if(packetFrozen)for(unsigned i=0;i<packetFrozenCount;i++)packetFrozen[i]=packetlog::at(i);
 }return true;}return false;
}
