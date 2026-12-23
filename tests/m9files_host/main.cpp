#include "M9Files.h"
#include <cassert>
#include <csignal>
#include <set>
#include <string>
#include <sys/resource.h>

static uint32_t now;
uint32_t millis() { return now; }

static bool code(const char* expected) {
  return strcmp(m9files::error(),expected)==0;
}

int main() {
  using namespace m9files;
  assert(available());
  Listing listing;
  assert(list("/",0,listing));
  assert(listing.count && listing.total>listing.used);
  assert(list("/Documents/Полевые записи",0,listing) && !listing.count);

  for(const char* bad: {"", "Files", "/../meshmesh", "/./test", "/.. /meshmesh",
                        "/x/../../meshmesh", "/x//y", "/x/", "/x\\y", "/0:/meshmesh",
                        "/hidden.", "/space ", "/ leading", "/FILEMA~1.TMP",
                        "/99999999.123", "/a/99999999.321/x", "/\xED\xA0\x80", "/\xC0\xAF",
                        "/\xF4\x90\x80\x80", "/\xF0\x9F", "/\t"}) {
    assert(!list(bad,0,listing) && code("bad_path"));
  }
  std::string nul("/abc\0def",8);
  assert(!list(String(nul),0,listing) && code("bad_path"));
  assert(!mkdir(String("/")+String(std::string(97,'a'))) && code("bad_path"));
  assert(!mkdir("/") && code("bad_path"));
  assert(!m9files::remove("/") && code("bad_path"));
  assert(!m9files::rename("/Documents","/") && code("bad_path"));

  for(const char* locked:{"/MeShMeSh","/.private","/System Volume Information","/maps","/tiles","/Boot"}){
    assert(!mkdir(locked) && code("protected"));
    assert(!m9files::rename("/Documents",locked) && code("protected"));
    assert(!m9files::remove(locked) && code("protected"));
    String tok; assert(!begin(String(locked)+"/x",1,tok) && code("protected"));
  }
  assert(mkdir("/Pages"));
  for(unsigned i=0;i<27;++i) assert(mkdir(String("/Pages/")+String(i)));
  std::set<std::string> seen;
  for(unsigned offset=0;offset<=36;offset+=12) {
    assert(list("/Pages",offset,listing));
    assert(listing.count==(offset<24 ? 12 : offset==24 ? 3 : 0));
    assert(listing.more==(offset<24));
    for(unsigned i=0;i<listing.count;++i) {
      assert(listing.items[i].dir && !listing.items[i].size);
      assert(seen.insert(listing.items[i].name.c_str()).second);
    }
  }
  assert(seen.size()==27);
  assert(!list("/Pages",1024,listing) && code("limit"));
  assert(!m9files::remove("/Pages") && code("not_empty"));
  assert(!m9files::rename("/Pages","/Pages/0/move") && code("bad_path"));
  assert(m9files::rename("/Pages/0","/Pages/Ноль"));
  assert(!m9files::rename("/Pages/Ноль","/Pages/1") && code("exists"));

  const String file="/Pages/Данные.bin";
  String token, other;
  {
  uint8_t buf[8];size_t n;uint32_t size;
  for(const char* item:{"/meshmesh-sdtest-a7b45678.tmp","/MESHmesh-SDTest-A7b45678.TMP"}){
    assert(!read(item,0,buf,sizeof(buf),n,size)&&code("protected"));
    assert(!m9files::remove(item)&&code("protected"));
    assert(!m9files::rename(item,"/copy")&&code("protected"));
    assert(!m9files::rename("/Documents",item)&&code("protected"));
    assert(!begin(item,1,other)&&code("protected"));
  }
  assert(!privatePath("/meshmesh-sdtest-notes.txt"));
  assert(!privatePath("/Documents/meshmesh-sdtest-a7b45678.tmp"));
  // The host SD has no history or map cache. Only local reads may reach stat().
  for(const char* item:{"/meshmesh/history.jsonl","/MeShMeSh/HISTORY.JSONL",
                        "/meshmesh/maps/area.json","/meshmesh/maps/areas/09acb123.json",
                        "/meshmesh/maps/ya3/14/123_456.mmt","/MeshMesh/MAPS/14/123_456.MMT","/meshmesh/maps/osm/a19/18/220000_120000.mmt"}){
    assert(!readLocal(item,0,buf,sizeof(buf),n,size) && code("not_found"));
    assert(!read(item,0,buf,sizeof(buf),n,size) && code("protected"));
    assert(!m9files::remove(item) && code("protected"));
    assert(!m9files::rename(item,"/copy") && code("protected"));
    assert(!begin(item,1,other) && code("protected"));
  }
  for(const char* item:{"/meshmesh/history.next.jsonl","/meshmesh/history.previous.jsonl",
                        "/meshmesh/history.jsonl.bak","/meshmesh/history.jsonl/other",
                        "/meshmesh/contacts.bin","/meshmesh/maps/keys.json",
                        "/meshmesh/maps/areas/identity.json","/meshmesh/maps/1/1_1.mmt.part",
                        "/meshmesh/maps/.private/1_1.mmt","/System Volume Information/a.txt"}){
    assert(!readLocal(item,0,buf,sizeof(buf),n,size) && code("protected"));
  }
  }
  const uint8_t bytes[]={0,128,255};
  assert(!begin("/missing/bad",0,token) && code("not_found") && !token.length());
  assert(!begin("/file",UINT32_MAX,token) && code("limit"));
  assert(begin(file,sizeof(bytes),token) && token.length()==16);
  assert(!begin("/other",0,other) && code("busy"));
  assert(!mkdir("/busy") && code("busy"));
  assert(!append("wrong",0,bytes,1) && code("token"));
  assert(!append(token,1,bytes,1) && code("offset"));
  assert(!append(token,0,bytes,sizeof(bytes)+1) && code("chunk"));
  assert(!finish(token) && code("incomplete"));
  assert(append(token,0,bytes,1));
  assert(list("/",0,listing));
  for(unsigned i=0;i<listing.count;++i) assert(!listing.items[i].name.startsWith("99999999."));
  uint8_t buf[4097];
  size_t n;
  uint32_t size;
  assert(!read(file,0,buf,sizeof(buf),n,size) && code("not_found"));
  assert(append(token,1,bytes+1,2));
  assert(finish(token));
  assert(!finish(token) && code("token"));
  assert(!begin(file,0,token) && code("exists"));
  assert(read(file,0,nullptr,0,n,size) && n==0 && size==3);
  assert(read(file,1,buf,sizeof(buf),n,size) && n==2 && size==3 && buf[0]==128 && buf[1]==255);
  assert(read(file,3,buf,sizeof(buf),n,size) && n==0);
  assert(!read(file,4,buf,sizeof(buf),n,size) && code("offset"));
  assert(m9files::rename(file,"/Documents/Data.bin"));
  assert(m9files::remove("/Documents/Data.bin"));

  memset(buf,53,sizeof(buf));
  assert(begin("/chunks",sizeof(buf),token));
  assert(!append(token,0,buf,sizeof(buf)) && code("chunk"));
  assert(append(token,0,buf,4096));
  assert(append(token,4096,buf+4096,1));
  assert(finish(token));
  assert(read("/chunks",0,buf,sizeof(buf),n,size) && n==4096 && size==sizeof(buf));
  assert(read("/chunks",4096,buf,sizeof(buf),n,size) && n==1 && buf[0]==53);

  now=UINT32_MAX-100;
  assert(begin("/timeout",sizeof(bytes),token));
  now+=29999;
  tick();
  assert(append(token,0,bytes,1));
  now+=30000;
  assert(!append(token,1,bytes+1,2) && code("timeout"));
  assert(!read("/timeout",0,buf,sizeof(buf),n,size) && code("not_found"));
  assert(begin("/timeout",0,token));
  now+=30000;
  tick();
  assert(code("timeout"));
  assert(!finish(token) && code("timeout"));
  assert(begin("/timeout",0,token));
  cancel();
  assert(begin("/timeout",0,token));
  assert(finish(token));
  assert(read("/timeout",0,buf,sizeof(buf),n,size) && n==0 && size==0);

  // Force a partial write without filling the host filesystem.
  struct rlimit original;
  assert(getrlimit(RLIMIT_FSIZE,&original)==0);
  const struct rlimit shortFile={2,original.rlim_max};
  const auto handler=signal(SIGXFSZ,SIG_IGN);
  assert(handler!=SIG_ERR && setrlimit(RLIMIT_FSIZE,&shortFile)==0);
  assert(begin("/short",sizeof(bytes),token));
  assert(!append(token,0,bytes,sizeof(bytes)) && code("no_space"));
  assert(setrlimit(RLIMIT_FSIZE,&original)==0 && signal(SIGXFSZ,handler)!=SIG_ERR);
  assert(!read("/short",0,buf,sizeof(buf),n,size) && code("not_found"));
  assert(begin("/short",sizeof(bytes),token));
  assert(append(token,0,bytes,sizeof(bytes)) && finish(token));

  puts("m9files: host checks passed");
}
