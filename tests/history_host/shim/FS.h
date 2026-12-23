#pragma once
// Arduino FS over HostFiles.h. As in the core, a failed buffered write shows only in the size after flush().
#include "Arduino.h"
#include "../HostFiles.h"
#include <memory>
#define FILE_READ "r"
#define FILE_WRITE "w"
#define FILE_APPEND "a"
class File { // copies share one handle, the last one closes it
  struct Handle {
    int fd;std::string path,buffer;
    void flush(){if(fd>=0&&buffer.size())io::write(fd,buffer.data(),buffer.size());buffer.clear();}
    void close(){flush();if(fd>=0)io::close(fd);fd=-1;}
    ~Handle(){close();}
  };
  std::shared_ptr<Handle> h;
 public:
  File()=default;File(int fd,const std::string& path):h(new Handle{fd,path,""}){}
  explicit operator bool() const{return h&&h->fd>=0;}
  size_t size() const{struct stat st;return *this&&!::stat(h->path.c_str(),&st)?size_t(st.st_size):0;}
  size_t read(uint8_t* out,size_t n){auto got=io::read(h->fd,out,n);return got<0?0:got;}
  size_t write(const uint8_t* p,size_t n){h->buffer.append(reinterpret_cast<const char*>(p),n);return n;}
  size_t write(uint8_t b){return write(&b,1);}
  size_t print(const String& s){return write(reinterpret_cast<const uint8_t*>(s.c_str()),s.length());}
  size_t println(const String& s){return print(s)+print("\r\n");}
  int available() const{return *this?int(size()-size_t(::lseek(h->fd,0,SEEK_CUR))):0;}
  String readStringUntil(char end){String s;uint8_t c;while(read(&c,1)&&c!=uint8_t(end))s+=char(c);return s;}
  bool seek(size_t at){return ::lseek(h->fd,at,SEEK_SET)==off_t(at);}
  void setTimeout(unsigned long){}
  void flush(){if(h)h->flush();}
  void close(){if(h)h->close();h.reset();}
};
namespace fs {
class FS {
  const std::string* root;std::string at(const char* p) const{return *root+p;}
 public:
  explicit FS(const std::string& root):root(&root){}
  File open(const char* p,const char* mode){
    std::string path=at(p);int fd=io::open(path.c_str(),*mode=='r'?O_RDONLY:*mode=='w'?O_WRONLY|O_CREAT|O_TRUNC:O_WRONLY|O_CREAT|O_APPEND,0600);
    return fd<0?File():File(fd,path);}
  bool mkdir(const char* p){return !io::mkdir(at(p).c_str(),0777);}
  bool exists(const char* p){struct stat st;return !io::stat(at(p).c_str(),&st);}
  bool remove(const char* p){return !io::unlink(at(p).c_str());}
  bool rename(const char* a,const char* b){return !io::rename(at(a).c_str(),at(b).c_str());}
};
}
