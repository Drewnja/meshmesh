#pragma once
// Files of the host test: two folders stand for the card and LittleFS. The card follows ESP-IDF 4.4 vfs_fat, not POSIX:
// O_CREAT alone does not create a file, and rename does not replace one. Any call can be made to fail.
#include <cerrno>
#include <fcntl.h>
#include <map>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>
namespace host {
struct Fault {std::string name;char op;int error;int times;off_t from,to;}; // op: o r w f s n; error 0: a short read or write
inline std::string sd,flash;
inline std::vector<Fault> faults;
inline bool cardDead=false;
inline unsigned calls=0;inline size_t mostOpen=0;
inline std::map<int,std::string> opened;
inline bool card(const std::string& p){return !p.compare(0,sd.size(),sd);}
// 0: go on; 1: fail with errno; 2: a short transfer
inline int trouble(const std::string& path,char op,off_t from=0,off_t to=1){
  calls++;
  if(cardDead&&card(path)){errno=EIO;return 1;}
  for(auto& f:faults)if(f.times&&f.op==op&&path.size()>=f.name.size()&&path.find(f.name)!=path.npos&&from<f.to&&to>f.from){
    if(f.times>0)f.times--;
    if(!f.error)return 2;
    errno=f.error;return 1;}
  return 0;
}
inline void fail(const std::string& name,char op,int error,int times=-1,off_t from=0,off_t to=off_t(1)<<40){faults.push_back({name,op,error,times,from,to});}
}
namespace io {
inline int open(const char* path,int flags,int mode){
  if(host::trouble(path,'o'))return -1;
  if(host::card(path)&&!(flags&(O_EXCL|O_TRUNC|O_APPEND)))flags&=~O_CREAT;
  int fd=::open(path,flags,mode);if(fd>=0){host::opened[fd]=path;host::mostOpen=std::max(host::mostOpen,host::opened.size());}return fd;
}
inline ssize_t read(int fd,void* out,size_t n){
  off_t at=::lseek(fd,0,SEEK_CUR);int t=host::trouble(host::opened[fd],'r',at,at+off_t(n));return t==1?-1:t?0: ::read(fd,out,n);
}
inline ssize_t write(int fd,const void* in,size_t n){
  off_t at=::lseek(fd,0,SEEK_CUR);int t=host::trouble(host::opened[fd],'w',at,at+off_t(n));return t==1?-1: ::write(fd,in,t?n/2:n);
}
inline off_t lseek(int fd,off_t at,int way){return ::lseek(fd,at,way);}
inline int fsync(int fd){return host::trouble(host::opened[fd],'f')?-1:0;}
inline int close(int fd){host::opened.erase(fd);return ::close(fd);}
inline int stat(const char* path,struct ::stat* st){return host::trouble(path,'s')?-1: ::stat(path,st);}
inline int rename(const char* a,const char* b){
  if(host::trouble(a,'n'))return -1;
  struct ::stat st;if(host::card(b)&&!::stat(b,&st)){errno=EEXIST;return -1;}
  return ::rename(a,b);
}
inline int unlink(const char* path){return host::trouble(path,'u')?-1: ::unlink(path);}
inline int mkdir(const char* path,int mode){return host::trouble(path,'m')?-1: ::mkdir(path,mode);}
}
