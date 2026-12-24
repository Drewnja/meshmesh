// Public identity only. MeshCore One parses meshcore://contact/add with a
// form-decoded name, 32-byte public_key in hex, and numeric contact type.
namespace myProfile {
String link(const String& key){
 if(key.length()!=64||!config.name[0])return "";
 for(int i=0;i<64;i++)if(!isxdigit(uint8_t(key[i])))return "";
 String url;
 if(!url.reserve(196))return "";
 url="meshcore://contact/add?name=";
 for(const char* p=config.name;*p;++p){
  unsigned char c=*p;
  if((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||strchr("-._~",c))url+=char(c);
  else{char code[4];snprintf(code,sizeof code,"%%%02X",c);url+=code;}
 }
 url+="&public_key=";url+=key;url+="&type=";
 url+=config.role==RoleRepeater?'2':config.role==RoleRoom?'3':'1';
 return url;
}
void qr(const String& key){
 static uint8_t bits[channels::QrBytes];
 static String previous;
 static int size=0;
 const String url=link(key);
 if(url!=previous){size=url.length()?channels::qr(url,bits):0;previous=url;}
 if(size){
  // Integer modules and a white quiet zone at least four modules wide.
  const int scale=198/(size+8),side=(size+8)*scale,x0=(320-side)/2,y0=(240-side)/2;
  auto& d=g();d.fillRect(x0,y0,side,side,0xffff);
  for(int y=0;y<size;y++)for(int x=0;x<size;x++)
   if(channels::qrDark(bits,size,x,y))d.fillRect(x0+(4+x)*scale,y0+(4+y)*scale,scale,scale,0);
 }else textCenter(160,121,t("Unavailable","Недоступен"),warn);
 footer({{"BACK",t("Back","Назад")}});
}
void draw(){
 String key=meshRadio.publicKeyText();
 if(page==ContactQr){qr(key);return;}
 auto& d=g();
 panel(10,30,300,139,card,14);
 // A small mesh motif and a circular monogram.
 d.fillCircle(47,65,24,rgb(0x134945));
 d.drawCircle(47,65,25,accent);
 textCenter(47,72,initial(config.name),ink,big);
 text(85,62,fit(config.name,176,big),ink,big);
 text(86,82,roleTitle(config.role),dim,small);
 icon(IcMesh,281,64,15,accent,card);
 d.drawFastHLine(24,97,272,line);
 icon(IcKey,32,113,7,accent,card);
 text(48,117,t("Public key","Открытый ключ"),dim);
 if(key.length()==64){
  for(int row=0;row<2;row++){
   String lineText;
   for(int col=0;col<4;col++){
    int i=row*32+col*8;
    if(col)lineText+="  ";
    lineText+=key.substring(i,i+8);
   }
   text(25,137+row*18,lineText,ink,bold);
  }
  panel(10,178,300,34,accent,11);
  for(int i=0;i<3;i++){
   int x=25+(i==1?9:0),y=187+(i==2?9:0);
   d.drawRect(x,y,7,7,bg);d.fillRect(x+2,y+2,3,3,bg);
  }
  d.fillRect(34,196,3,3,bg);d.fillRect(38,200,3,3,bg);
  textCenter(160,200,fit(t("Share contact","Поделиться контактом"),214,bold),bg,bold);
  tri(290,195,1,4,bg);
 }else text(25,144,t("Unavailable","Недоступен"),warn);
 footer({{"OK","QR"},{"BACK",t("Back","Назад")}});
}
}
