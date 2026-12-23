#pragma once
#include <FS.h>
#include <set>
#include <string>
struct FakeSD {
  uint64_t space=64000000;
  uint64_t totalBytes(){return space;}
  uint64_t usedBytes(){return 0;}
  // As on FAT: a file or a folder can be created only inside an existing folder.
  std::set<std::string> folders{""};
  unsigned mkdirs=0;
  static std::string parent(const String& s){std::string p=s.c_str();return p.substr(0,p.rfind('/'));}
  bool mkdir(const String& s){++mkdirs;if(!folders.count(parent(s)))return false;folders.insert(s.c_str());return true;}
  bool exists(const String& s){return LittleFS.exists(s.c_str());}
  bool rename(const String& a,const String& b){return LittleFS.rename(a.c_str(),b.c_str());}
  bool remove(const String& s){return LittleFS.remove(s.c_str());}
  std::string truncated;
  bool loseTail=false;
  File open(const String& s,const char* m=FILE_READ){
    if(loseTail&&*m=='r'&&s.endsWith(".part")&&exists(s)){
      loseTail=false;
      truncated=std::string(s.c_str(),s.length()-5);
      previewFs::files()[s.c_str()].pop_back();
      previewFs::files()[truncated]={1,2,3}; // previous version must survive
    }
    if(*m=='w'&&!folders.count(parent(s)))return File();if(s=="/meshmesh/maps/areas")return File::directory(s.c_str());return LittleFS.open(s.c_str(),m);}
};
inline FakeSD SD;
