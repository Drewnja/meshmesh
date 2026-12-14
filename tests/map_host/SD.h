#pragma once
#include <FS.h>
struct FakeSD {
  uint64_t space=64000000;
  uint64_t totalBytes(){return space;}
  uint64_t usedBytes(){return 0;}
  bool mkdir(const String&){return true;}
  bool exists(const String& s){return LittleFS.exists(s.c_str());}
  bool rename(const String& a,const String& b){return LittleFS.rename(a.c_str(),b.c_str());}
  bool remove(const String& s){return LittleFS.remove(s.c_str());}
  File open(const String& s,const char* m=FILE_READ){if(s=="/meshmesh/maps/areas")return File::directory(s.c_str());return LittleFS.open(s.c_str(),m);}
};
inline FakeSD SD;
