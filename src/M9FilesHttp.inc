// Included by Portal.cpp. One bounded read/write per request on the loop task.
// The WebServer and UI share the SD bus with maps and radio on that same task.
namespace fileHttp {
constexpr size_t Chunk=4096,Encoded=4*((Chunk+2)/3);
constexpr uint32_t MaxSize=64UL*1024*1024;
String upload;
// The local USB command and authenticated HTTP share the same validation.
String request(String body,int& status,bool usb){
 auto& share=m9share::session();
 status=200;
 auto error=[&](int code,const char* why){
  status=code;StaticJsonDocument<192> d;d["error"]=why;
  String s;serializeJson(d,s);return s;
 };
 if(!body.length()||body.length()>Encoded+1024||body.indexOf("\\u0000")>=0)return error(400,"request");
 DynamicJsonDocument req(1024);
 // Zero-copy deserialization keeps the base64 payload in the request buffer.
 if(deserializeJson(req,body.begin(),body.length())||!req["op"].is<const char*>())return error(400,"request");
 const char* op=req["op"];
 String path=req["path"]|"";
 auto valid=[](JsonVariantConst v){return v.is<const char*>()&&v.as<JsonString>().size()==strlen(v.as<const char*>());};
 bool transfer=!strcmp(op,"append")||!strcmp(op,"finish")||!strcmp(op,"cancel");
 if(transfer){
  if(!upload.length()||!valid(req["token"])||upload!=req["token"].as<const char*>())return error(400,"token");
 }else if(!valid(req["path"]))return error(400,"path");
 if((!strcmp(op,"read")||!strcmp(op,"list")||!strcmp(op,"append"))&&!req["offset"].is<uint32_t>())return error(400,"offset");
 uint32_t offset=req["offset"]|0u;
 if(!usb)share.last=millis();
 DynamicJsonDocument out(!strcmp(op,"list")?6144:768);
 bool ok=false;
 if(!strcmp(op,"usage")||!strcmp(op,"scan")){
  if(path!="/")return error(400,"path");
  if(!m9files::available())return error(400,m9files::error());
  const auto& u=m9files::usage();
  if(!strcmp(op,"scan")||(!u.running&&!u.done))m9files::scanStart();
  out["running"]=u.running;out["done"]=u.done;out["skipped"]=u.skipped;
  out["bytes"]=u.bytes;out["files"]=u.files;out["dirs"]=u.dirs;
  auto categories=out.createNestedObject("category");
  const char* names[]={"maps","documents","media","archives","system","other"};
  for(int i=0;i<6;i++)categories[names[i]]=u.category[i];
  ok=true;
 }else if(!strcmp(op,"list")){
  m9files::Listing rows;
  if(offset>65535)return error(400,"offset");
  if(m9files::list(path,offset,rows)){
   auto items=out.createNestedArray("items");
   for(unsigned i=0;i<rows.count;i++){
    auto& e=rows.items[i];auto item=items.createNestedObject();
    String child=(path=="/"?path:path+"/")+e.name;
    item["name"]=e.name;item["dir"]=e.dir;
    item["protected"]=m9files::protectedPath(child);item["private"]=m9files::privatePath(child);
    uint64_t size=e.size;
    if(!e.dir||m9files::folderSize(child,size))item["size"]=size;else item["size"]=nullptr;
   }
   out["protected"]=m9files::protectedPath(path);
   out["more"]=rows.more;out["total"]=rows.total;out["used"]=rows.used;ok=true;
  }
 }else if(!strcmp(op,"mkdir"))ok=m9files::mkdir(path);
 else if(!strcmp(op,"remove"))ok=m9files::remove(path);
 else if(!strcmp(op,"rename")){
  if(!valid(req["to"]))return error(400,"path");
  ok=m9files::rename(path,req["to"].as<const char*>());
 }else if(!strcmp(op,"begin")){
  if(!req["size"].is<uint32_t>()||req["size"].as<uint32_t>()>MaxSize)return error(400,"size");
  String token;ok=m9files::begin(path,req["size"].as<uint32_t>(),token);
  if(ok){upload=token;out["token"]=upload;}
 }else if(!strcmp(op,"finish")){
  ok=m9files::finish(upload);if(ok)upload="";
 }else if(!strcmp(op,"cancel")){
  m9files::cancel();upload="";ok=true;
 }else if(!strcmp(op,"append")||!strcmp(op,"read")){
  std::unique_ptr<uint8_t[]> bytes(new(std::nothrow) uint8_t[Chunk]);
  if(!bytes)return error(503,"memory");
  size_t n=0;
  if(!strcmp(op,"append")){
   if(!valid(req["data"]))return error(400,"data");
   const char* data=req["data"];size_t len=strlen(data);
   if(len>Encoded||mbedtls_base64_decode(bytes.get(),Chunk,&n,(const uint8_t*)data,len)||!n)return error(400,"data");
   ok=m9files::append(upload,offset,bytes.get(),n);
  }else{
   uint32_t size=0;
   bool preview=req["preview"]|false;
   if(preview&&offset)return error(400,"offset");
   if(m9files::read(path,offset,bytes.get(),preview?3072:Chunk,n,size)){
    if(!preview&&size>MaxSize)return error(400,"size");
    if(req.containsKey("revision")&&(!req["revision"].is<uint32_t>()||req["revision"].as<uint32_t>()!=share.revision))return error(409,"changed");
    String reply="{\"revision\":"+String(share.revision)+",\"size\":"+String(size)+",\"data\":\"";
    std::unique_ptr<uint8_t[]> encoded(new(std::nothrow) uint8_t[Encoded+1]);
    size_t written=0;
    if(!encoded||!reply.reserve(reply.length()+Encoded+3))return error(503,"memory");
    if(n&&mbedtls_base64_encode(encoded.get(),Encoded+1,&written,bytes.get(),n))return error(500,"encoding");
    encoded[written]=0;
    reply+=(char*)encoded.get();reply+="\"}";
    return reply;
   }
  }
 }else return error(400,"operation");
 if(!ok)return error(400,m9files::error());
 if(!strcmp(op,"mkdir")||!strcmp(op,"rename")||!strcmp(op,"remove")||!strcmp(op,"finish"))++share.revision;
 out["ok"]=true;
 if(out.overflowed())return error(503,"memory");
 String json;serializeJson(out,json);return json;
}
void api(){
 server.sendHeader("Cache-Control","no-store");
 if(!m9share::session().enabled()||server.header("X-M9-Files")!="1"){
  server.send(403,"application/json","{\"error\":\"disabled\"}");return;
 }
 if(!authorized())return;
 int status;String json=request(server.arg("plain"),status,false);
 server.send(status,"application/json",json);
}
void routes(){
 const char* headers[]={"X-M9-Files"};server.collectHeaders(headers,1);
 server.on("/files",HTTP_GET,[]{
  server.sendHeader("Cache-Control","no-store");
  server.sendHeader("X-Frame-Options","DENY");
  server.sendHeader("Referrer-Policy","no-referrer");
  server.sendHeader("Content-Encoding","gzip");
  server.send_P(200,"text/html; charset=utf-8",(PGM_P)portalFiles,sizeof(portalFiles));
 });
 server.on("/api/files",HTTP_POST,api);
}
}
