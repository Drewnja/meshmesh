// Text model of the M9 file viewer: the file stays on SD and is read in
// windows. An index of segment starts (a line, or at most ~1 KiB of a long
// line) grows a few chunks per UI tick, so scrolling reaches the whole file
// without holding it. Small JSON files and .mmmap manifests are shown
// pretty-printed from a derived text in PSRAM. Every shown row passes the
// masks below: values of secret-looking keys, URL secrets and long hex runs
// (a MeshCore private key is 128 hex) are replaced by stars.
namespace m9text {

enum Kind:uint8_t{Plain,Json,Csv,Log,Markup,Hex};
constexpr uint32_t MaxSegments=65536,SoftBreak=480,HardBreak=1024,PrettyInput=128u*1024,PrettyOutput=512u*1024,ReadBuffer=4096;

inline String lower(const String& s){String r=s;r.toLowerCase();return r;}
inline String extension(const String& path){
 int slash=path.lastIndexOf('/'),dot=path.lastIndexOf('.');
 return dot>slash&&dot>=0?lower(path.substring(dot+1)):String();
}
inline bool hexChar(char c){return (c>='0'&&c<='9')||(c>='a'&&c<='f')||(c>='A'&&c<='F');}
inline bool identChar(char c){return isalnum(uint8_t(c))||c=='_'||c=='-';}

// Names that look like secrets anywhere in a key (private_key, wifi_password, ble_pin, psk...).
inline bool secretKey(const String& key){
 String k=lower(key);
 for(const char* w:{"private","secret","password","passwd","passphrase","psk","token","identity","prv_key","privkey","api_key","apikey"})
  if(k.indexOf(w)>=0)return true;
 return k=="pin"||k.endsWith("_pin")||k.endsWith("-pin")||k=="key_private"||k=="pass";
}

// Masks secrets inside one shown line.
inline String mask(const String& in){
 String s=in;String low=lower(s);
 // key = value, key: value, "key": "value" (also inside URLs: &secret=...)
 for(int at=0;at<int(s.length());){
  if(!identChar(s[at])||(at&&identChar(s[at-1]))){at++;continue;}
  int end=at;while(end<int(s.length())&&identChar(s[end]))end++;
  String key=s.substring(at,end);int p=end;
  if(p<int(s.length())&&(s[p]=='"'||s[p]=='\''))p++;
  while(p<int(s.length())&&s[p]==' ')p++;
  if(secretKey(key)&&p<int(s.length())&&(s[p]==':'||s[p]=='=')){
   p++;while(p<int(s.length())&&s[p]==' ')p++;
   char quote=p<int(s.length())&&(s[p]=='"'||s[p]=='\'')?s[p]:0;if(quote)p++;
   int v=p;
   while(v<int(s.length())&&(quote?s[v]!=quote:!(s[v]==','||s[v]==';'||s[v]=='&'||s[v]==' '||s[v]=='}'||s[v]=='<')))v++;
   if(v>p){s=s.substring(0,p)+"********"+s.substring(v);low=lower(s);end=p+8;}
  }
  at=end;
 }
 // long hex runs: private keys, raw secrets
 for(int at=0;at<int(s.length());){
  if(!hexChar(s[at])){at++;continue;}
  int end=at;while(end<int(s.length())&&hexChar(s[end]))end++;
  if(end-at>=96)s=s.substring(0,at)+s.substring(at,at+4)+"****"+s.substring(end),end=at+8;
  at=end;
 }
 return s;
}

// Pretty JSON with secret values dropped. Returns false on invalid JSON.
struct Pretty{
 const char* in;size_t n,at=0;char* out;size_t cap,len=0;bool full=false;
 void put(char c){if(len+1<cap)out[len++]=c;else full=true;}
 void put(const char* s){while(*s)put(*s++);}
 void indent(int d){put('\n');for(int i=0;i<d*2;i++)put(' ');}
 void ws(){while(at<n&&(in[at]==' '||in[at]=='\n'||in[at]=='\r'||in[at]=='\t'))at++;}
 bool str(String* key,bool emit){
  if(at>=n||in[at]!='"')return false;size_t start=at++;
  while(at<n&&in[at]!='"'){if(in[at]=='\\')at++;at++;}
  if(at>=n)return false;at++;
  if(key){*key="";for(size_t i=start+1;i+1<at&&i<start+81;i++)*key+=in[i];}
  if(emit)for(size_t i=start;i<at;i++)put(in[i]);
  return true;
 }
 bool skip(int depth){ // a value without output
  ws();if(at>=n||depth>32)return false;char c=in[at];
  if(c=='"')return str(nullptr,false);
  if(c=='{'||c=='['){char close=c=='{'?'}':']';at++;ws();if(at<n&&in[at]==close){at++;return true;}
   for(;;){if(c=='{'){ws();if(!str(nullptr,false))return false;ws();if(at>=n||in[at++]!=':')return false;}
    if(!skip(depth+1))return false;ws();if(at>=n)return false;if(in[at]==','){at++;continue;}if(in[at]==close){at++;return true;}return false;}}
  size_t s=at;while(at<n&&!strchr(",]}\n\r\t ",in[at]))at++;return at>s;
 }
 bool value(int depth){
  ws();if(at>=n||depth>32)return false;char c=in[at];
  if(c=='"')return str(nullptr,true);
  if(c=='{'||c=='['){
   char close=c=='{'?'}':']';put(c);at++;ws();
   if(at<n&&in[at]==close){put(close);at++;return true;}
   for(bool first=true;;first=false){
    if(!first)put(',');indent(depth+1);
    if(c=='{'){
     ws();String key;if(!str(&key,true))return false;ws();if(at>=n||in[at++]!=':')return false;put(": ");
     if(secretKey(key)){if(!skip(depth+1))return false;put("\"********\"");}
     else if(!value(depth+1))return false;
    }else if(!value(depth+1))return false;
    ws();if(at>=n)return false;
    if(in[at]==','){at++;continue;}
    if(in[at]==close){at++;indent(depth);put(close);return true;}
    return false;
   }
  }
  size_t s=at;while(at<n&&!strchr(",]}\n\r\t ",in[at]))put(in[at++]);return at>s;
 }
};

struct Doc{
 String path;uint32_t size=0;
 char* mem=nullptr;uint32_t memLen=0;
 uint32_t capacity=0;uint32_t* segs=nullptr;uint32_t segCount=0,scanned=0,segStart=0,lastSoft=0;bool indexed=false,capped=false;
 Kind kind=Plain;bool pretty=false,binary=false,failed=false,changed=false;
 bool broken()const{return failed||changed;}
 uint32_t length()const{return mem?memLen:size;}
 void close(){m9img::release(mem);m9img::release(segs);mem=nullptr;segs=nullptr;memLen=segCount=scanned=0;indexed=capped=failed=changed=false;}
 // A read error is not the end of the file: it sets failed; a different
 // size (replaced over the network) sets changed. Both stop indexing.
 bool read(uint32_t off,uint8_t* buf,size_t cap,size_t& got){
  got=0;uint32_t len=length();if(off>=len)return true;cap=min(cap,size_t(len-off));
  if(mem){memcpy(buf,mem+off,cap);got=cap;return true;}
  while(got<cap){size_t n=0;uint32_t total=0;
   if(!m9files::readLocal(path,off+got,buf+got,cap-got,n,total)){failed=true;return false;}
   if(total!=size||!n){changed=true;return false;}
   got+=n;}
  return true;
 }
 void resetIndex(){segCount=0;scanned=0;segStart=0;lastSoft=0;indexed=capped=false;if(segs){segs[segCount++]=0;}}
 // Scans up to budget bytes; segments end after '\n', or near SoftBreak at a
 // punctuation/space, or at HardBreak on a UTF-8 boundary.
 bool indexStep(uint32_t budget){
  if(indexed||!segs)return true;
  auto* buf=reinterpret_cast<uint8_t*>(segs+capacity);uint32_t len=length();
  while(budget&&scanned<len){
   size_t n=0;if(!read(scanned,buf,min<size_t>(ReadBuffer,budget),n)||!n)return false;
   for(size_t i=0;i<n;i++){
    uint32_t at=scanned+i;uint8_t c=buf[i];uint32_t run=at-segStart;
    bool cut=false;uint32_t next=0;
    if(c=='\n'){cut=true;next=at+1;}
    else if(run>=HardBreak&&(c&0xc0)!=0x80){cut=true;next=at;}
    else if(run>=SoftBreak&&(c==' '||c==','||c==';'||c=='>')){cut=true;next=at+1;}
    if(cut&&next<len){
     if(segCount>=capacity){capped=indexed=true;scanned=at;return true;}
     segs[segCount++]=next;segStart=next;
    }
   }
   scanned+=n;budget-=min<uint32_t>(budget,n);
  }
  if(scanned>=len)indexed=true;
  return indexed;
 }
 uint32_t segEnd(uint32_t i)const{return i+1<segCount?segs[i+1]:indexed?(capped?scanned:length()):scanned;}
 // A displayable line: invalid UTF-8 and control bytes become '?', tabs two spaces.
 String segment(uint32_t i){
  if(i>=segCount||!segs)return String();
  uint32_t a=segs[i],b=segEnd(i);size_t want=min<uint32_t>(b-a,HardBreak+8);
  static_assert(HardBreak+8<=ReadBuffer,"a segment fits the read buffer");
  auto* buf=reinterpret_cast<uint8_t*>(segs+capacity);size_t n=0;read(a,buf,want,n); // free between index steps
  while(n&&(buf[n-1]=='\n'||buf[n-1]=='\r'))n--;
  String s;s.reserve(n+8);
  for(size_t k=0;k<n;){
   uint8_t c=buf[k];size_t len=c<0x80?1:(c&0xe0)==0xc0?2:(c&0xf0)==0xe0?3:(c&0xf8)==0xf0?4:0;
   if(len>1&&k+len<=n&&meshmesh::validUtf8(buf+k,len)){for(size_t j=0;j<len;j++)s+=char(buf[k+j]);k+=len;continue;}
   if(c=='\t')s+="  ";else if(c=='\r'||(len==1&&c>=32&&c!=127))s+=char(c);else s+='?';
   k++;
  }
  return s;
 }
 // Initial checks: binary content becomes a hex view; small JSON becomes pretty.
 bool open(const String& p,uint32_t fileSize){
  close();path=p;size=fileSize;binary=false;pretty=false;
  String ext=extension(p);
  kind=ext=="json"||ext=="geojson"||ext=="jsonl"||ext=="ndjson"?Json:ext=="csv"||ext=="tsv"?Csv:
   ext=="log"?Log:ext=="xml"||ext=="kml"||ext=="gpx"||ext=="html"||ext=="htm"||ext=="svg"?Markup:Plain;
  constexpr size_t HeadBytes=1024;size_t n=0;
  std::unique_ptr<uint8_t,void(*)(void*)> start((uint8_t*)m9img::big(HeadBytes),m9img::release);
  uint8_t* head=start.get();
  if(!head||(size&&!read(0,head,HeadBytes,n)))return false;
  if(n>=6&&!memcmp(head,"MMAP1\n",6)&&n>=10){ // MeshMesh map package: show its manifest
   uint32_t ml=m9img::le32(head+6);
   if(ml<=2048){
    uint8_t* man=(uint8_t*)m9img::big(ml+1);size_t got=0;
    if(man&&read(10,man,ml,got)&&got==ml){man[ml]=0;prettyFrom((char*)man,ml,"MMAP1 · manifest\n");}
    m9img::release(man);
   }
  }
  if(!mem){
   size_t check=n;
   if(check==HeadBytes){while(check&&(head[check-1]&0xc0)==0x80)check--;if(check&&head[check-1]>=0xc0)check--;}
   for(size_t i=0;i<check;i++)if(!head[i]||(head[i]<32&&head[i]!='\n'&&head[i]!='\r'&&head[i]!='\t'&&head[i]!=12&&head[i]!=27)){binary=true;break;}
   if(!binary&&check&&!meshmesh::validUtf8(head,check))binary=true;
   if(binary)kind=Hex;
   else if(kind==Json&&ext!="jsonl"&&ext!="ndjson"&&size<=PrettyInput){
    char* raw=(char*)m9img::big(size+1);size_t got=0;
    if(raw&&read(0,(uint8_t*)raw,size,got)&&got==size){raw[size]=0;prettyFrom(raw,size,"");}
    m9img::release(raw);
   }
  }
  if(kind!=Hex){
   // At most one segment per input byte. The read buffer shares the allocation.
   capacity=min(MaxSegments,max(1u,length()));
   segs=(uint32_t*)m9img::big(capacity*sizeof(uint32_t)+ReadBuffer);if(!segs)return false;
   resetIndex();indexStep(16384);
  }
  return true;
 }
 void prettyFrom(const char* raw,size_t n,const char* prefix){
  char* out=(char*)m9img::big(PrettyOutput);if(!out)return;
  Pretty p{raw,n,0,out,PrettyOutput};p.put(prefix);
  size_t start=p.len;
  if(p.value(0)&&!p.full){p.ws();if(p.at==n){memLen=p.len;mem=out;pretty=true;kind=Json;return;}}
  (void)start;m9img::release(out);
 }
 // Row colour hint for log-like lines.
 static uint8_t tone(const String& line,Kind k){
  if(k==Log||k==Plain){
   String u=lower(line);
   if(u.indexOf("err")>=0||u.indexOf("fail")>=0||u.indexOf("panic")>=0||u.indexOf("abort")>=0)return 3;
   if(u.indexOf("warn")>=0)return 2;
  }
  String tr=line;tr.trim();
  if(tr.startsWith("#")||tr.startsWith("//")||tr.startsWith(";")||tr.startsWith("<!--"))return 1;
  return 0;
 }
};

// One hex row: offset, 8 bytes, their ASCII.
inline String hexRow(uint32_t off,const uint8_t* b,size_t n){
 char s[64];int p=snprintf(s,sizeof s,"%06lX ",(unsigned long)off);
 for(size_t i=0;i<8;i++)p+=i<n?snprintf(s+p,sizeof s-p,"%02X%s",b[i],i==3?"  ":" "):snprintf(s+p,sizeof s-p,i==3?"    ":"   ");
 s[p++]=' ';for(size_t i=0;i<n;i++)s[p++]=b[i]>=32&&b[i]<127?char(b[i]):'.';s[p]=0;return s;
}
}
