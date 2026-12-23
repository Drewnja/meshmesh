// Included by M9Files.cpp inside namespace m9files.
namespace {
namespace sdusage {

constexpr unsigned MaxDepth=33;  // SD root plus 32 levels.
constexpr size_t PathCapacity=4096;
constexpr unsigned StepsPerTick=8;
constexpr unsigned PageBytes=4096;

Usage totals;

#if MM_UI_PREVIEW
using Handle=::DIR*;
#else
using Handle=FF_DIR;
static_assert(FF_VOLUMES<=10 && FF_STR_VOLUME_ID==0,"Expected numeric FatFs drive IDs");
#endif

struct Frame {
  Handle dir;
  uint64_t startBytes;
  uint32_t startSkipped;
  size_t pathEnd;
  bool maps, system;
};

Frame* stack=nullptr;
unsigned depth=0;
// POSIX: /mount/child. FatFs: N:/child.
char* path=nullptr;
size_t prefixLength=0, pathEnd=0;
bool rootComplete=false;

// Compare paths to disambiguate hash collisions. Allocate incrementally and
// keep the root and ordinary folders in separate caches from map subfolders.
template<unsigned BucketCount,unsigned MaxPages>
class FolderCache {
  struct CachedFolder {
    CachedFolder* next;
    uint64_t bytes;
    const char* name() const { return reinterpret_cast<const char*>(this+1); }
  };
  struct Page {
    Page* next;
    alignas(CachedFolder) char data[PageBytes-sizeof(Page*)-alignof(CachedFolder)];
  };

  CachedFolder* buckets[BucketCount]{};
  Page* page=nullptr;
  unsigned pages=0;
  size_t used=0;

  static unsigned bucket(const char* name) {
    uint32_t hash=2166136261U;
    for(;*name;++name) {
      const unsigned char c=*name;
      hash=(hash^((c>='A' && c<='Z') ? c+('a'-'A') : c))*16777619U;
    }
    return hash%BucketCount;
  }

public:
  void clear() {
    while(page) {
      Page* old=page;
      page=page->next;
      free(old);
    }
    pages=0;
    used=0;
    for(auto& head : buckets) head=nullptr;
  }

  void add(const char* name,uint64_t bytes) {
    const size_t length=strlen(name)+1;
    constexpr size_t alignment=alignof(CachedFolder);
    const size_t needed=(sizeof(CachedFolder)+length+alignment-1)&~(alignment-1);
    if(needed>sizeof(Page::data)) return;
    if(!page || used+needed>sizeof(page->data)) {
      if(pages==MaxPages) return;
#if MM_UI_PREVIEW
      void* memory=malloc(sizeof(Page));
#else
      void* memory=ps_malloc(sizeof(Page));
#endif
      if(!memory) return;
      auto* next=new (memory) Page;
      next->next=page;
      page=next;
      ++pages;
      used=0;
    }
    auto& head=buckets[bucket(name)];
    auto* entry=new (page->data+used) CachedFolder{head,bytes};
    memcpy(reinterpret_cast<char*>(entry+1),name,length);
    head=entry;
    used+=needed;
  }

  bool find(const char* name,uint64_t& bytes) const {
    for(auto* entry=buckets[bucket(name)];entry;entry=entry->next) {
      if(strcasecmp(entry->name(),name)==0) {
        bytes=entry->bytes;
        return true;
      }
    }
    return false;
  }
};

struct FolderSizes {
  FolderCache<256,128> root;
  FolderCache<512,24> nested;
  FolderCache<128,8> nestedMaps;
};
FolderSizes* sizes=nullptr;
// One block of PSRAM, taken on the first scan.
struct Scratch {
  Frame stack[MaxDepth];
  FolderSizes sizes;
  char path[PathCapacity];
};

bool preparePath() {
#if MM_UI_PREVIEW
  if(!available()) return false;
  const String root=rootPath();
  prefixLength=root.length();
  if(!prefixLength || prefixLength+2>PathCapacity) return false;
  memcpy(path,root.c_str(),prefixLength);
#else
  // Arduino SD assigns its SPI card a free FatFs drive slot at initialization.
  // Match that card using the SD driver's active slots. Flash filesystems are
  // not in these slots. Refuse an ambiguous match instead of guessing a drive.
  const auto type=SD.cardType();
  if(type==CARD_NONE) return false;
  const auto sectors=SD.numSectors();
  if(!sectors) return false;
  int drive=-1;
  for(unsigned slot=0;slot<FF_VOLUMES;++slot) {
    if(sdcard_type(slot)!=type || sdcard_num_sectors(slot)!=sectors) continue;
    if(drive>=0) return false;
    drive=slot;
  }
  if(drive<0) return false;
  path[0]=char('0'+drive);
  path[1]=':';
  prefixLength=2;
#endif
  path[prefixLength]='/';
  path[prefixLength+1]='\0';
  pathEnd=prefixLength+1;
  return true;
}

bool openFolder(Handle& dir) {
#if MM_UI_PREVIEW
  dir=::opendir(path);
  return dir!=nullptr;
#else
  return f_opendir(&dir,path)==FR_OK;
#endif
}

bool closeFolder(Handle& dir) {
#if MM_UI_PREVIEW
  return ::closedir(dir)==0;
#else
  return f_closedir(&dir)==FR_OK;
#endif
}

bool pushFolder(bool maps,bool system) {
  if(depth==MaxDepth) return false;
  auto& frame=stack[depth];
  if(!openFolder(frame.dir)) return false;
  frame.startBytes=totals.bytes;
  frame.startSkipped=totals.skipped;
  frame.pathEnd=pathEnd;
  frame.maps=maps;
  frame.system=system;
  ++depth;
  return true;
}

void popFolder(bool complete) {
  auto& frame=stack[--depth];
  if(!closeFolder(frame.dir)) ++totals.skipped;
  if(complete && frame.startSkipped==totals.skipped) {
    const uint64_t bytes=totals.bytes-frame.startBytes;
    const char* relative=path+prefixLength;
    if(depth==0) rootComplete=true;
    else if(depth==1) sizes->root.add(relative,bytes);
    else if(frame.maps) sizes->nestedMaps.add(relative,bytes);
    else sizes->nested.add(relative,bytes);
  }
  if(depth) {
    pathEnd=stack[depth-1].pathEnd;
    path[pathEnd]='\0';
  }
}

template<size_t N>
bool matches(const char* value,const char* const (&choices)[N]) {
  for(const char* choice : choices) if(strcasecmp(value,choice)==0) return true;
  return false;
}

unsigned fileCategory(const Frame& frame,const char* name,bool system) {
  const char* ext=strrchr(name,'.');
  static const char* const maps[]={".mmt",".mbtiles",".pmtiles",".gpx",".kml",".kmz",".geojson",".tif",".tiff",".dem",".hgt",".osm",".pbf"};
  static const char* const documents[]={".txt",".md",".rtf",".pdf",".doc",".docx",".odt",".xls",".xlsx",".ods",".csv",".ppt",".pptx",".odp",".epub",".html",".htm",".json",".xml"};
  static const char* const media[]={".png",".jpg",".jpeg",".gif",".webp",".bmp",".heic",".svg",".mp3",".wav",".flac",".ogg",".opus",".m4a",".mp4",".m4v",".mov",".avi",".mkv",".webm"};
  static const char* const archives[]={".zip",".7z",".rar",".tar",".gz",".tgz",".xz",".bz2",".zst"};
  static const char* const systemFiles[]={".bin",".ini",".inf",".cfg",".conf",".log",".bak",".tmp",".part",".elf",".uf2"};

  if(frame.maps || (ext && matches(ext,maps))) return 0;
  if(frame.system || system) return 4;
  if(ext && matches(ext,documents)) return 1;
  if(ext && matches(ext,media)) return 2;
  if(ext && matches(ext,archives)) return 3;
  if(name[0]=='.' || (ext && matches(ext,systemFiles))) return 4;
  return 5;
}

bool appendName(const Frame& frame,const char* name) {
  const size_t start=frame.pathEnd+(depth!=1);
  const size_t length=strlen(name);
  if(start+length+1>PathCapacity) return false;
  if(depth!=1) path[frame.pathEnd]='/';
  memcpy(path+start,name,length+1);
  pathEnd=start+length;
  return true;
}

void countFile(const Frame& frame,const char* name,uint64_t bytes,bool system) {
  ++totals.files;
  totals.bytes+=bytes;
  totals.category[fileCategory(frame,name,system)]+=bytes;
}

void visitFolder(const Frame& frame,bool system) {
  static const char* const maps[]={"/tiles","/maps","/meshmesh/maps"};
  static const char* const systemDirs[]={"/meshmesh","/System Volume Information","/$RECYCLE.BIN",
    "/.Trashes","/.Spotlight-V100","/.fseventsd","/__MACOSX","/LOST.DIR","/System","/boot","/firmware"};
  const char* relative=path+prefixLength;
  ++totals.dirs;
  if(!pushFolder(frame.maps || matches(relative,maps),frame.system || system || matches(relative,systemDirs))) {
    ++totals.skipped;
  }
}

void step() {
  auto& frame=stack[depth-1];
  pathEnd=frame.pathEnd;
  path[pathEnd]='\0';
#if MM_UI_PREVIEW
  errno=0;
  const auto* entry=::readdir(frame.dir);
  if(!entry) {
    if(errno) ++totals.skipped;
    popFolder(true);
    return;
  }
  const char* name=entry->d_name;
#else
  FILINFO entry;
  const auto result=f_readdir(&frame.dir,&entry);
  if(result!=FR_OK || !entry.fname[0]) {
    if(result!=FR_OK) ++totals.skipped;
    popFolder(true);
    return;
  }
  const char* name=entry.fname;
#endif
  if(strcmp(name,".")==0 || strcmp(name,"..")==0) return;

#if MM_UI_PREVIEW
  struct stat st;
  if(!appendName(frame,name) || ::lstat(path,&st)!=0) {
    ++totals.skipped;
  } else if(S_ISDIR(st.st_mode)) {
    visitFolder(frame,false);
  } else if(S_ISREG(st.st_mode)) {
    countFile(frame,name,st.st_size,false);
  } else {
    ++totals.skipped;
  }
#else
  const bool system=(entry.fattrib&AM_SYS)!=0;
  if(!(entry.fattrib&AM_DIR)) {
    countFile(frame,name,entry.fsize,system);
  } else if(appendName(frame,name)) {
    visitFolder(frame,system);
  } else {
    ++totals.dirs;
    ++totals.skipped;
  }
#endif
}

}
}

const Usage& usage() { return sdusage::totals; }

void scanStart() {
  scanStop();
  using namespace sdusage;
  // Keep the walk's scratch space out of internal RAM, including at boot.
  if(!stack){
#if MM_UI_PREVIEW
    void* memory=malloc(sizeof(Scratch));
#else
    void* memory=ps_malloc(sizeof(Scratch));
#endif
    if(!memory){totals.skipped=1;totals.done=true;return;}
    auto* scratch=new(memory) Scratch{};
    stack=scratch->stack;
    sizes=&scratch->sizes;
    path=scratch->path;
  }
  totals.running=true;
}

void scanStop() {
  using namespace sdusage;
  while(depth) popFolder(false);
  if(sizes) {
    sizes->root.clear();
    sizes->nested.clear();
    sizes->nestedMaps.clear();
  }
  rootComplete=false;
  totals={};
}

void scanTick() {
  using namespace sdusage;
  if(!totals.running) return;
  if(!depth) {
    if(preparePath() && pushFolder(false,false)) return;
    ++totals.skipped;
  }
#if !MM_UI_PREVIEW
  const uint32_t started=micros();
#endif
  for(unsigned n=0;n<StepsPerTick && depth;++n) {
    step();
#if !MM_UI_PREVIEW
    if(uint32_t(micros()-started)>=2500) break;
#endif
  }
  if(!depth) {
    totals.running=false;
    totals.done=true;
  }
}

bool folderSize(const String& folder,uint64_t& bytes) {
  using namespace sdusage;
  const char* name=folder.c_str();
  if(name[0]!='/') return false;
  if(!name[1]) {
    if(!rootComplete) return false;
    bytes=totals.bytes;
    return true;
  }
  if(!sizes) return false;
  if(!strchr(name+1,'/')) return sizes->root.find(name,bytes);
  return sizes->nested.find(name,bytes) || sizes->nestedMaps.find(name,bytes);
}
