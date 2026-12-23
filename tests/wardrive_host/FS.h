#pragma once
// Two in-memory cards with a power cut: after `budget` storage operations every write stops, a write that is cut
// keeps an arbitrary part of its bytes, and nothing changes until the "restart". A card may also be pulled out (gone),
// refuse writes (full), or fail for a moment: `misses` lookups say "no such file", `failRead` cannot be opened `fails`
// times. Every file operation costs `cost` ms of the clock.
#include <Arduino.h>
#include <map>
#include <memory>
#include <vector>
#define FILE_READ "r"
#define FILE_WRITE "w"
#define FILE_APPEND "a"
namespace power {
inline long budget=-1;inline bool cut=false;inline size_t torn=0;inline uint32_t cost=0,spent=0;inline unsigned opened=0,most=0,bytes=0;
inline bool spend(){if(cut)return false;if(budget<0)return true;if(!budget--){cut=true;budget=0;return false;}return true;}
}
using Disk=std::map<std::string,std::vector<uint8_t>>;
class File {
 struct Handle {Disk* disk;std::string path;size_t at;bool write;~Handle(){--power::opened;}};
 std::shared_ptr<Handle> h;std::string folder;size_t entry=0;
 public:
 File()=default;
 File(Disk& d,const char* path,const char* mode){
  if(*mode=='r'){if(!d.count(path)){std::string p=std::string(path)+"/";auto i=d.lower_bound(p);if(i==d.end()||i->first.compare(0,p.size(),p))return;folder=p;h=std::make_shared<Handle>(Handle{&d,path,0,false});power::opened=1;return;}}
  else{if(!d.count(path)||*mode=='w'){if(!power::spend())return;d[path].clear();}}
  h=std::make_shared<Handle>(Handle{&d,path,*mode=='a'?d[path].size():0,*mode!='r'||mode[1]=='+'});
  power::opened=1;power::most=std::max(power::most,power::opened);
 }
 explicit operator bool() const{return bool(h);}
 size_t size() const{return (*h->disk)[h->path].size();}
 bool seek(uint32_t p){if(!h||p>size())return false;h->at=p;return true;}
 size_t read(uint8_t* out,size_t n){
  if(!h)return 0;auto& b=(*h->disk)[h->path];n=std::min(n,b.size()-h->at);memcpy(out,b.data()+h->at,n);h->at+=n;power::bytes=std::max<unsigned>(power::bytes,n);return n;}
 size_t write(const uint8_t* data,size_t n){
  if(!h||!h->write||power::cut)return 0;
  if(!power::spend())n=std::min(n,power::torn);
  auto& b=(*h->disk)[h->path];if(b.size()<h->at+n)b.resize(h->at+n);if(n)memcpy(b.data()+h->at,data,n);h->at+=n;power::bytes=std::max<unsigned>(power::bytes,n);return n;}
 void close(){h.reset();}
 const char* name() const{return h->path.c_str();}
 File openNextFile(){size_t i=0;for(auto& e:*h->disk){if(e.first.compare(0,folder.size(),folder)||e.first.find('/',folder.size())!=std::string::npos)continue;if(i++==entry){entry++;return File(*h->disk,e.first.c_str(),"r");}}return File();}
};
namespace fs {
class FS {
 public:
 Disk disk;bool full=false,gone=false;unsigned misses=0,fails=0;std::string failRead;
 bool lookup(){power::spent+=power::cost;if(gone)return false;if(misses){misses--;return false;}return true;}
 File open(const char* path,const char* mode){
  if(*mode=='r'?!lookup():(power::spent+=power::cost,gone||full))return File();
  if(fails&&*mode=='r'&&failRead==path){fails--;return File();}
  return File(disk,path,mode);}
 bool exists(const char* path){return lookup()&&disk.count(path);}
 bool mkdir(const char*){return true;}
 File open(const String& p,const char* m){return open(p.c_str(),m);}bool exists(const String& p){return exists(p.c_str());}
 bool remove(const char* path){return lookup()&&power::spend()&&disk.erase(path);}
 bool rename(const char* a,const char* b){ // FAT does not rename over a file
  if(!disk.count(a)||disk.count(b)||!power::spend())return false;disk[b]=disk[a];disk.erase(a);return true;}
};
}
