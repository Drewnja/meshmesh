#include "M9Files.h"

#if defined(MM_BOARD_M9)
#include "Mm1Packet.h"
#include <algorithm>
#include <cerrno>
#include <dirent.h>
#include <fcntl.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>
#include <utility>
#if MM_UI_PREVIEW
#include <filesystem>
#else
#include <SD.h>
#include <esp_system.h>
#endif

namespace m9files {
namespace {

constexpr size_t MaxPath=240, MaxName=96, Chunk=4096;
constexpr unsigned MaxScan=1024;
constexpr uint32_t MaxFile=INT32_MAX, IdleMs=30000;
constexpr uint64_t SpaceReserve=64*1024;
// An exact numeric 8.3 name has no alternative FAT spelling. Reserve the
// prefix in every component and exclude generated short aliases of long names.
constexpr char StagePrefix[]="99999999.";
#if MM_UI_PREVIEW
char mountPoint[]="/tmp/meshmesh-m9files-XXXXXX";
#else
constexpr char mountPoint[]="/sd";
#endif


const char* lastError="";
bool rootReady=false;
String expiredToken;
struct Upload {
  String target, stage, token;
  int fd=-1;
  uint32_t size=0, written=0, activeAt=0;
} upload;

bool fail(const char* code) { lastError=code; return false; }
bool ok() { lastError=""; return true; }
const char* fsError(const char* fallback="io") {
  switch(errno) {
    case ENOENT: return "not_found";
    case ENOTDIR: return "not_dir";
    case EISDIR: return "is_dir";
    case EEXIST: return "exists";
    case ENOTEMPTY: return "not_empty";
    case ENOSPC: return "no_space";
    default: return fallback;
  }
}

bool validName(const char* name,size_t n) {
  if(!n || n>MaxName || name[0]==' ' ||
     name[n-1]=='.' || name[n-1]==' ' ||
     (n>=sizeof(StagePrefix)-1 && !memcmp(name,StagePrefix,sizeof(StagePrefix)-1))) return false;
  for(size_t i=0;i<n;++i) {
    const uint8_t c=name[i];
    if(c<32 || c==127 || strchr("/\\:\"*?<>|~",c)) return false;
  }
  return meshmesh::validUtf8(reinterpret_cast<const uint8_t*>(name),n);
}

bool validPath(const String& path) {
  if(!path.length() || path.length()>MaxPath || path[0]!='/') return fail("bad_path");
  if(path.length()==1) return true;
  size_t start=1;
  for(size_t i=1;i<=path.length();++i) {
    if(i!=path.length() && path[i]!='/') continue;
    if(!validName(path.c_str()+start,i-start)) return fail("bad_path");
    start=i+1;
  }
  return true;
}

String rootPath() { return String(mountPoint); }

bool makePath(const String& path,String& full,bool allowRoot=false) {
  if(!validPath(path) || (!allowRoot && path=="/")) return fail("bad_path");
  if(!available()) return false;
  full=rootPath();
  const size_t rootLen=sizeof(mountPoint)-1;
  if(full.length()!=rootLen || (path!="/" && !full.concat(path))) return fail("io");
  return true;
}

bool absent(const String& full) {
  struct stat st;
  if(::stat(full.c_str(),&st)==0) return fail("exists");
  if(errno==ENOENT) return true;
  return fail(fsError());
}

bool storage(uint64_t& total,uint64_t& used) {
#if MM_UI_PREVIEW
  total=8ULL*1024*1024*1024;
  used=512ULL*1024*1024;
#else
  total=SD.totalBytes();
  used=SD.usedBytes();
#endif
  return (total && used<=total) || fail("io");
}

#if MM_UI_PREVIEW
void previewCleanup() {
  std::error_code ec;
  std::filesystem::remove_all(mountPoint,ec);
}

bool previewSeed(const String& root) {
  const String dir=root+"/Documents";
  if(::mkdir(dir.c_str(),0777)!=0 || ::mkdir((root+"/Photos").c_str(),0777)!=0 ||
     ::mkdir((dir+"/Полевые записи").c_str(),0777)!=0) return fail("io");
  const char* const names[]={"README.txt", "Documents/Маршрут.txt", "Documents/Список.txt",
                           "Photos/Панорама.txt", "Notes.txt", "Contacts.csv"};
  constexpr char contents[]="Synthetic file for the M9 preview.\n";
  for(const char* name:names) {
    const String path=root+"/"+name;
    const int fd=::open(path.c_str(),O_WRONLY|O_CREAT|O_EXCL,0600);
    if(fd<0) return fail("io");
    const auto n=::write(fd,contents,sizeof(contents)-1);
    const int closed=::close(fd);
    if(n!=sizeof(contents)-1 || closed!=0) return fail("io");
  }
  return true;
}
#endif

bool discard() {
  bool closed=true;
  if(upload.fd>=0) closed=::close(upload.fd)==0;
  upload.fd=-1;
  upload.token="";
  upload.target="";
  if(upload.stage.length()) {
    if(::unlink(upload.stage.c_str())!=0 && errno!=ENOENT) return fail(fsError());
    upload.stage="";
  }
  return closed || fail("io");
}

bool expire() {
  expiredToken=std::move(upload.token);
  return discard() && fail("timeout");
}

bool match(const String& token) {
  if(!token.length()) return fail("token");
  if(upload.fd<0 || token!=upload.token) return fail(token==expiredToken ? "timeout" : "token");
  if(uint32_t(millis()-upload.activeAt)<IdleMs) return true;
  return expire();
}

uint32_t tokenWord() {
#if MM_UI_PREVIEW
  static uint32_t seq=0;
  return ++seq;
#else
  return esp_random();
#endif
}

}

// Match whole components, including case variants on FAT. Short aliases
// containing ~ are rejected by validName before any file operation.
bool privatePath(const String& path) {
  if(strstr(path.c_str(),"/.")) return true;
  // FatFs permits unlinking an open file. Reserve the benchmark's scratch
  // names for the entire transfer, including its close/reopen for readback.
  constexpr char prefix[]="/meshmesh-sdtest-";
  if(!strncasecmp(path.c_str(),prefix,sizeof prefix-1)){
    const char* id=path.c_str()+sizeof prefix-1;
    if(strspn(id,"0123456789abcdefABCDEF")==8&&!strcasecmp(id+8,".tmp"))return true;
  }
  for(const char* root:{"/meshmesh","/System Volume Information","/$RECYCLE.BIN","/LOST.DIR","/System","/autorun.inf"}){
    size_t n=strlen(root);
    if(!strncasecmp(path.c_str(),root,n) && (!path[n] || path[n]=='/')) return true;
  }
  return false;
}
// The screen may show the active chat log, finished map tiles and area
// manifests. Network and USB reads always use privatePath() instead.
bool localReadable(const String& path) {
  if(!privatePath(path)) return true;
  const char* p=path.c_str();
  if(!strcasecmp(p,"/meshmesh/history.jsonl")) return true;
  if(strncasecmp(p,"/meshmesh/maps/",15)) return false;
  p+=15;
  if(!strcasecmp(p,"area.json")) return true;
  auto digits=[&](const char* alphabet,size_t max,char separator){
    size_t n=strspn(p,alphabet);
    if(!n || n>max || p[n]!=separator) return false;
    p+=n+1;
    return true;
  };
  constexpr auto hex="0123456789abcdefABCDEF";
  constexpr auto dec="0123456789";
  if(!strncasecmp(p,"areas/",6)){
    p+=6;
    return strspn(p,hex)==8 && !strcasecmp(p+8,".json");
  }
  if(!strncasecmp(p,"ya",2)&&p[2]>='3'&&p[2]<='5'&&p[3]=='/')p+=4;
  else if(!strncasecmp(p,"osm/",4)){
    p+=4;
    if(!digits(hex,8,'/')) return false;
  }
  return digits(dec,2,'/') && digits(dec,6,'_') && digits(dec,6,'.') && !strcasecmp(p,"mmt");
}
bool protectedPath(const String& path) {
  if(privatePath(path)) return true;
  for(const char* root:{"/maps","/tiles","/boot","/firmware","/firmware.bin","/update.bin"}){
    size_t n=strlen(root);
    if(!strncasecmp(path.c_str(),root,n) && (!path[n] || path[n]=='/')) return true;
  }
  return false;
}
static bool writable(const String& path,String& full){
  return makePath(path,full) && (!protectedPath(path)||fail("protected"));
}
static bool changed(){scanStart();return ok();}

const char* error() { return lastError; }

bool available() {
#if !MM_UI_PREVIEW
  if(SD.cardType()==CARD_NONE) {
    rootReady=false;
    return fail("no_sd");
  }
#endif
  if(rootReady) return ok();
#if MM_UI_PREVIEW
  static bool attempted=false;
  if(attempted) return fail("io");
  attempted=true;
  if(!::mkdtemp(mountPoint)) return fail("io");
  atexit(previewCleanup);
#endif
  const String root=rootPath();
  if(root.length()!=sizeof(mountPoint)-1) return fail("io");
#if MM_UI_PREVIEW
  if(!previewSeed(root)) return false;
#endif
  rootReady=true;
  return ok();
}

bool list(const String& path,unsigned offset,Listing& out) {
  out.count=0;
  out.more=false;
  out.total=out.used=0;
  if(offset>=MaxScan) return fail("limit");
  String full;
  if(!makePath(path,full,true)) return false;
  DIR* dir=::opendir(full.c_str());
  if(!dir) return fail(fsError());
  constexpr unsigned PageSize=sizeof(out.items)/sizeof(out.items[0]);
  const char* issue=nullptr;
  unsigned seen=0, visible=0;
  for(;seen<MaxScan;++seen) {
    errno=0;
    const auto* entry=::readdir(dir);
    if(!entry) {
      if(errno) issue=fsError();
      break;
    }
    const size_t len=strlen(entry->d_name);
    if(!validName(entry->d_name,len) || path.length()+len+(path!="/")>MaxPath) continue;
    if(entry->d_type!=DT_DIR && entry->d_type!=DT_REG && entry->d_type!=DT_UNKNOWN) continue;
    if(visible++<offset) continue;
    if(out.count==PageSize) {
      out.more=true;
      break;
    }
    String child=full+"/"+entry->d_name;
    struct stat st;
    if(child.length()!=full.length()+1+len || ::stat(child.c_str(),&st)!=0) {
      issue="io";
      break;
    }
    if(!S_ISDIR(st.st_mode) && !S_ISREG(st.st_mode)) { issue="io"; break; }
    Entry& item=out.items[out.count];
    item.name=entry->d_name;
    if(item.name.length()!=len) { issue="io"; break; }
    item.dir=S_ISDIR(st.st_mode);
    item.size=item.dir ? 0 : uint32_t(st.st_size);
    ++out.count;
  }
  if(::closedir(dir)!=0 && !issue) issue="io";
  if(seen==MaxScan && !issue) issue="limit";
  if(issue || !storage(out.total,out.used)) {
    out.count=0;
    out.more=false;
    return issue ? fail(issue) : false;
  }
  return ok();
}

bool mkdir(const String& path) {
  tick();
  if(upload.fd>=0) return fail("busy");
  String full;
  if(!writable(path,full) || !absent(full)) return false;
  return ::mkdir(full.c_str(),0777)==0 ? changed() : fail(fsError());
}

bool rename(const String& path,const String& to) {
  tick();
  if(upload.fd>=0) return fail("busy");
  String from, dest;
  if(!writable(path,from) || !writable(to,dest)) return false;
  struct stat st;
  if(::stat(from.c_str(),&st)!=0) return fail(fsError());
  // FatFs can move a directory into its own subtree. It also matches paths
  // case-insensitively, so string-prefix checks alone cannot prevent that.
  if(S_ISDIR(st.st_mode) && path.substring(0,path.lastIndexOf('/'))!=
                            to.substring(0,to.lastIndexOf('/'))) return fail("bad_path");
  if(!absent(dest)) return false;
  return ::rename(from.c_str(),dest.c_str())==0 ? changed() : fail(fsError());
}

bool remove(const String& path) {
  tick();
  if(upload.fd>=0) return fail("busy");
  String full;
  if(!writable(path,full)) return false;
  struct stat st;
  if(::stat(full.c_str(),&st)!=0) return fail(fsError());
  if(!S_ISDIR(st.st_mode)) return ::unlink(full.c_str())==0 ? changed() : fail(fsError());
  DIR* dir=::opendir(full.c_str());
  if(!dir) return fail(fsError());
  const struct dirent* item;
  do {
    errno=0;
    item=::readdir(dir);
  } while(item && (!strcmp(item->d_name,".") || !strcmp(item->d_name,"..")));
  const bool nonempty=item!=nullptr;
  const int e=errno;
  if(::closedir(dir)!=0 || e) return fail("io");
  if(nonempty) return fail("not_empty");
  return ::rmdir(full.c_str())==0 ? changed() : fail(fsError());
}

static bool readFile(const String& path,uint32_t offset,uint8_t* data,size_t capacity,size_t& n,uint32_t& size,bool local) {
  n=0;
  size=0;
  String full;
  if(!makePath(path,full)) return false;
  if(local ? !localReadable(path) : privatePath(path)) return fail("protected");
  struct stat st;
  if(::stat(full.c_str(),&st)!=0) return fail(fsError());
  if(!S_ISREG(st.st_mode)) return fail("is_dir");
  if(uint64_t(st.st_size)>MaxFile) return fail("limit");
  size=uint32_t(st.st_size);
  if(offset>size) return fail("offset");
  if(!capacity || offset==size) return ok();
  if(!data) return fail("chunk");
  const int fd=::open(full.c_str(),O_RDONLY);
  if(fd<0) return fail(fsError());
  const size_t want=std::min(std::min(capacity,Chunk),size_t(size-offset));
  const auto got=::lseek(fd,offset,SEEK_SET)==off_t(offset) ? ::read(fd,data,want) : -1;
  const int closed=::close(fd);
  if(got<0 || size_t(got)!=want || closed!=0) return fail("io");
  n=want;
  return ok();
}

bool read(const String& path,uint32_t offset,uint8_t* data,size_t capacity,size_t& n,uint32_t& size) {
  return readFile(path,offset,data,capacity,n,size,false);
}
bool readLocal(const String& path,uint32_t offset,uint8_t* data,size_t capacity,size_t& n,uint32_t& size) {
  return readFile(path,offset,data,capacity,n,size,true);
}

bool begin(const String& path,uint32_t size,String& token) {
  tick();
  if(upload.fd>=0) { token=""; return fail("busy"); }
  String dest;
  if(!writable(path,dest)) { token=""; return false; }
  token="";
  if(size>MaxFile) return fail("limit");
  if(!discard() || !absent(dest)) return false;
  const String parent=dest.substring(0,dest.lastIndexOf('/'));
  struct stat st;
  if(parent!=mountPoint){
    if(::stat(parent.c_str(),&st)!=0) return fail(fsError());
    if(!S_ISDIR(st.st_mode)) return fail("not_dir");
  }
  uint64_t total=0, used=0;
  if(!storage(total,used)) return false;
  if(total-used<uint64_t(size)+SpaceReserve) return fail("no_space");

  char id[17];
  const uint32_t a=tokenWord(), b=tokenWord();
  snprintf(id,sizeof(id),"%08lx%08lx",(unsigned long)a,(unsigned long)b);
  String idValue(id);
  token=idValue;
  if(token.length()!=sizeof(id)-1 || idValue.length()!=sizeof(id)-1) {
    token="";
    return fail("io");
  }
  for(unsigned i=0;i<16;++i) {
    char name[13];
    snprintf(name,sizeof(name),"%s%03u",StagePrefix,unsigned((a+i)%1000));
    String stage=rootPath()+"/"+name;
    if(stage.length()!=sizeof(mountPoint)-1+sizeof(name)) break;
    const int fd=::open(stage.c_str(),O_CREAT|O_EXCL|O_WRONLY,0600);
    if(fd>=0) {
      upload.fd=fd;
      upload.stage=std::move(stage);
      upload.target=std::move(dest);
      upload.token=std::move(idValue);
      upload.size=size;
      upload.written=0;
      upload.activeAt=millis();
      return ok();
    }
    if(errno!=EEXIST) { token=""; return fail(fsError()); }
  }
  token="";
  return fail("io");
}

bool append(const String& token,uint32_t offset,const uint8_t* data,size_t n) {
  if(!match(token)) return false;
  if(offset!=upload.written) return fail("offset");
  if(!data || !n || n>Chunk || n>upload.size-upload.written) return fail("chunk");
  const auto wrote=::write(upload.fd,data,n);
  if(wrote<0 || size_t(wrote)!=n) {
    const char* issue=wrote<0 ? fsError() : "no_space";
    discard();
    return fail(issue);
  }
  upload.written+=n;
  upload.activeAt=millis();
  return ok();
}

bool finish(const String& token) {
  if(!match(token)) return false;
  if(upload.written!=upload.size) return fail("incomplete");
  const int fd=upload.fd;
  upload.fd=-1;
  const char* issue=::fsync(fd)==0 ? nullptr : fsError();
  if(::close(fd)!=0 && !issue) issue=fsError();
  if(!issue && !absent(upload.target)) issue=error();
  if(!issue && ::rename(upload.stage.c_str(),upload.target.c_str())!=0) issue=fsError();
  if(issue) { discard(); return fail(issue); }
  upload={};
  return changed();
}

void cancel() { if(discard()) ok(); }

void tick() {
  scanTick();
  if(upload.fd>=0 && uint32_t(millis()-upload.activeAt)>=IdleMs) expire();
}

#include "M9Usage.inc"
}
#endif
