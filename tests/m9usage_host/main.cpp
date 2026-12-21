#include "M9Usage.h"

#include <cassert>
#include <cerrno>
#include <dirent.h>
#include <fcntl.h>
#include <filesystem>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

namespace {

char mountPoint[]="/tmp/meshmesh-usage-XXXXXX";
constexpr uint64_t LargeFile=3ULL*1024*1024*1024;
constexpr uint32_t TileFiles=1500, TileFolders=2800, ExtraRoots=400;

#if !MM_UI_PREVIEW
constexpr uint32_t Sectors=32*1024*1024;
uint8_t cardSlot=1;
bool mounted=true, ambiguous=false;
unsigned reads=0, openHandles=0, peakHandles=0;
const char* unreadable=nullptr;

struct Card {
  sdcard_type_t cardType() const { return mounted ? CARD_SDHC : CARD_NONE; }
  uint32_t numSectors() const { return Sectors; }
} SD;

void* ps_malloc(size_t size) { return malloc(size); }
uint32_t micros() { return 0; }
#endif

}

#if !MM_UI_PREVIEW
sdcard_type_t sdcard_type(uint8_t slot) {
  return (slot==cardSlot || ambiguous) && mounted ? CARD_SDHC : CARD_NONE;
}

uint32_t sdcard_num_sectors(uint8_t slot) {
  return sdcard_type(slot)==CARD_SDHC ? Sectors : 0;
}

FRESULT f_opendir(FF_DIR* out,const char* path) {
  assert(path[0]=='0'+cardSlot && path[1]==':' && path[2]=='/');
  if(unreadable && strcmp(path+2,unreadable)==0) return FR_DISK_ERR;
  const int len=snprintf(out->path,sizeof(out->path),"%s%s",mountPoint,path+2);
  assert(len>0 && size_t(len)<sizeof(out->path));
  out->dir=opendir(out->path);
  if(!out->dir) return FR_DISK_ERR;
  ++openHandles;
  peakHandles=std::max(peakHandles,openHandles);
  return FR_OK;
}

FRESULT f_readdir(FF_DIR* in,FILINFO* out) {
  ++reads;
  errno=0;
  auto* ent=readdir(in->dir);
  if(!ent) {
    out->fname[0]=0;
    return errno ? FR_DISK_ERR : FR_OK;
  }
  assert(strlen(ent->d_name)<sizeof(out->fname));
  strcpy(out->fname,ent->d_name);
  const std::string full=std::string(in->path)+"/"+ent->d_name;
  struct stat st;
  if(lstat(full.c_str(),&st)!=0) return FR_DISK_ERR;
  out->fsize=uint32_t(st.st_size);
  out->fattrib=S_ISDIR(st.st_mode) ? AM_DIR : 0;
  if(ent->d_name[0]=='.') out->fattrib|=AM_HID;
  if(strcmp(ent->d_name,"system-data")==0) out->fattrib|=AM_SYS;
  return FR_OK;
}

FRESULT f_closedir(FF_DIR* in) {
  assert(openHandles && in->dir);
  --openHandles;
  const int rc=closedir(in->dir);
  in->dir=nullptr;
  return rc ? FR_DISK_ERR : FR_OK;
}
#endif

namespace m9files {
#if MM_UI_PREVIEW
namespace {
String rootPath() { return String(mountPoint); }
}
bool available() { return std::filesystem::is_directory(mountPoint); }
#endif
#include "M9Usage.inc"
}

namespace {

void directory(const std::string& path) {
  assert(std::filesystem::create_directories(std::string(mountPoint)+path));
}

void file(const std::string& path,uint64_t size) {
  const int fd=open((std::string(mountPoint)+path).c_str(),O_WRONLY|O_CREAT|O_EXCL,0000);
  assert(fd>=0);
  assert(ftruncate(fd,size)==0);
  assert(close(fd)==0);
}

void expectFolder(const String& name,uint64_t expected) {
  uint64_t bytes=UINT64_MAX;
  assert(m9files::folderSize(name,bytes) && bytes==expected);
}

void finish() {
  unsigned ticks=0;
  while(m9files::usage().running) {
#if !MM_UI_PREVIEW
    reads=0;
#endif
    m9files::scanTick();
#if !MM_UI_PREVIEW
    assert(reads<=8);
#endif
    assert(++ticks<100000);
  }
  assert(m9files::usage().done);
}

}

int main() {
  using namespace m9files;
  assert(mkdtemp(mountPoint));
  directory("/Documents/Полевые записи");
  directory("/.hidden");
  directory("/maps");
  directory("/meshmesh/maps");
  directory("/tiles/bulk");
  directory("/Empty");
  file("/Documents/Полевые записи/note.PDF",7);
  file("/.hidden/.data",11);
  file("/maps/road.PNG",13);
  file("/meshmesh/maps/area.json",17);
  file("/meshmesh/other.txt",19);
  file("/route.GPX",23);
  file("/song.mp3",29);
  file("/archive.ZIP",31);
  file("/extensionless",37);
  file("/firmware.bin",LargeFile);
  file("/image.bin",LargeFile);
  for(unsigned i=0;i<TileFiles;++i) file("/tiles/bulk/"+std::to_string(i)+".png",1);
  for(unsigned i=0;i<TileFolders;++i) {
    const auto path="/tiles/tile-folder-"+std::to_string(i);
    directory(path);
    file(path+"/tile.png",1);
  }
  for(unsigned i=0;i<ExtraRoots;++i) directory("/Side-"+std::to_string(i));

  assert(!usage().running && !usage().done);
  scanStart();
  assert(usage().running && !usage().done && usage().files==0);
  scanTick();
#if !MM_UI_PREVIEW
  assert(openHandles==1 && reads==0);
#endif
  scanStop();
  assert(!usage().running && !usage().done);
#if !MM_UI_PREVIEW
  assert(openHandles==0);
#endif
  uint64_t unset=123;
  assert(!folderSize("/",unset) && unset==123);

  scanStart();
  finish();
  const auto& result=usage();
  assert(result.files==11+TileFiles+TileFolders);
  assert(result.dirs==9+TileFolders+ExtraRoots && result.skipped==0);
  const uint64_t expected[]={13+17+23+TileFiles+TileFolders,7,29,31,2*LargeFile+11+19,37};
  uint64_t sum=0;
  for(unsigned i=0;i<6;++i) {
    assert(result.category[i]==expected[i]);
    sum+=expected[i];
  }
  assert(result.bytes==sum);
  expectFolder("/",sum);
  expectFolder("/Documents",7);
  expectFolder("/.hidden",11);
  expectFolder("/MAPS",13);
  expectFolder("/meshmesh",17+19);
  expectFolder("/tiles",TileFiles+TileFolders);
  expectFolder("/Empty",0);
  expectFolder("/Documents/Полевые записи",7);
  for(unsigned i=0;i<ExtraRoots;++i) expectFolder("/Side-"+String(i),0);
  unsigned cachedTiles=0;
  for(unsigned i=0;i<TileFolders;++i) {
    uint64_t bytes;
    if(folderSize("/tiles/tile-folder-"+String(i),bytes)) {
      assert(bytes==1);
      ++cachedTiles;
    }
  }
  assert(cachedTiles>0 && cachedTiles<TileFolders);
  assert(!folderSize("Documents",unset) && !folderSize("/tiles/../",unset));
  scanStop();
  assert(!usage().running && !usage().done && usage().bytes==0);
  assert(!folderSize("/Empty",unset) && !folderSize("/",unset));

  std::filesystem::remove_all(std::string(mountPoint)+"/tiles");
#if MM_UI_PREVIEW
  const std::string link=std::string(mountPoint)+"/.hidden/link";
  assert(symlink("..",link.c_str())==0);
#else
  unreadable="/.hidden";
  cardSlot=0;
#endif
  scanStart();
  assert(!folderSize("/Empty",unset));
  finish();
  assert(usage().skipped==1);
  assert(!folderSize("/",unset) && !folderSize("/.hidden",unset));
  expectFolder("/Documents/Полевые записи",7);
  expectFolder("/meshmesh/maps",17);
#if !MM_UI_PREVIEW
  assert(openHandles==0 && peakHandles>=3 && peakHandles<=4);
  unreadable=nullptr;
  file("/system-data",41);
  scanStart();
  finish();
  assert(usage().skipped==0 && usage().category[4]==2*LargeFile+11+19+41);
  ambiguous=true;
  scanStart();
  finish();
  assert(usage().skipped==1 && usage().files==0);
  mounted=false;
  scanStart();
  finish();
  assert(usage().skipped==1 && openHandles==0);
#endif
  scanStop();
  std::filesystem::remove_all(mountPoint);
  puts(MM_UI_PREVIEW ? "M9 usage POSIX checks passed" : "M9 usage FatFs checks passed");
}
