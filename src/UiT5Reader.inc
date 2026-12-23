// Read-only field notes. Never descend into system folders or the MeshMesh store.
namespace notes {
bool open=false;
String names[32],content;
int count=0,current=-1,offset=0;
uint16_t starts[1640];unsigned after=0;
int sheet=0;
void scan(){
 count=offset=0;current=-1;content="";
#if MM_UI_PREVIEW
 names[count++]="Field notes.txt";
#elif !MM_QEMU
 if(!hardware.sdOk)return;
 File dir=SD.open("/Documents");
 if(!dir||!dir.isDirectory())return;
 for(int i=0;i<96&&count<32;i++){
  File f=dir.openNextFile();if(!f)break;
  String name=f.name();
  if(f.isDirectory()||!name.length()||name.length()>96||name[0]=='.'||name.indexOf('/')>=0||name.indexOf('\\')>=0)continue;
  String ext=name;ext.toLowerCase();
  if(ext.endsWith(".txt")||ext.endsWith(".md")||ext.endsWith(".csv"))names[count++]=name;
 }
#endif
}
bool read(int i){
#if MM_UI_PREVIEW
 content="MeshMesh · Field notes\n\nA–B · 868 MHz\n";
 for(int n=0;n<40;n++)content+=String(n+1)+"  ·  SNR +4 dB\n";
 return true;
#elif MM_QEMU
 return false;
#else
 File f=SD.open("/Documents/"+names[i]);
 if(!f||f.isDirectory()||!f.size()||f.size()>16384)return false;
 size_t n=f.size();auto* bytes=(uint8_t*)malloc(n+1);if(!bytes)return false;
 bool ok=f.read(bytes,n)==n&&!memchr(bytes,0,n)&&meshmesh::validUtf8(bytes,n);
 if(ok){bytes[n]=0;content=(char*)bytes;ok=content.length()==n;content.replace("\r","");}
 free(bytes);return ok;
#endif
}
int rows(){return tall()?10:5;}
void tap(int i){
 if(i==-1){open=true;scan();}
 else if(i==-2){if(current>=0){current=-1;content="";}else open=false;}
 else if(i==-3){if(current<0)offset=max(0,offset-rows());else if(sheet)sheet--;}
 else if(i==-4){if(current<0)offset+=rows();else if(sheet<1639&&after<content.length())starts[++sheet]=after;}
 else if(i>=0&&i<count){
  if(read(i)){current=i;sheet=0;starts[0]=0;}
  else notice(t("File operation failed","Ошибка операции с файлом"),bad);
 }
}
void draw(){
 auto& d=screen();int w=d.width(),h=d.height();
 action(8,6,150,72,t("Back","Назад"),Reader,true,-2);
 caption(174,50,w-194,current<0?String("SD / Documents"):names[current]);
 d.fillRect(0,84,w,2,0);
 bool prev=false,more=false;
 if(current<0){
  int row=(h-172)/rows();
  for(int i=offset;i<min(count,offset+rows());i++){
   int y=88+(i-offset)*row;
   caption(28,y+row/2+8,w-104,names[i]);chevron(w-42,y+row/2,1);spot(0,y,w,row,Reader,i);
  }
  if(!count)caption(12,h/2,w-24,"/Documents · TXT / MD / CSV",1);
  prev=offset>0;more=count>offset+rows();
 }else{
  unsigned pos=starts[sheet];
  for(int y=126;y<h-86&&pos<content.length();y+=36){
   unsigned start=pos,space=start;int width=0;
   while(pos<content.length()&&content[pos]!='\n'){
    unsigned end=pos;int add=glyph(0,0,nextCp(content,end),body,0,false);
    if(width+add>(w-48)/2){if(space>start)pos=space;break;}
    width+=add;pos=end;if(content[pos-1]==' ')space=pos;
   }
   label(24,y,w-48,content.substring(start,pos));
   if(pos<content.length()&&content[pos]=='\n')pos++;
  }
  after=pos;prev=sheet>0;more=pos<content.length()&&sheet<1639;
 }
 d.fillRect(0,h-82,w,2,0);
 if(prev){chevron(64,h-40,-1);spot(0,h-80,132,80,Reader,-3);}
 if(more){chevron(w-64,h-40,1);spot(w-132,h-80,132,80,Reader,-4);}
 label(136,h-34,w-272,current<0?"TXT · MD · CSV ≤ 16 KiB":String(sheet+1),small,1);
}
}
