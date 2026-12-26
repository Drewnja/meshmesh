// The RTTTL parser, the melody library and the player of src/M9Tones.cpp with a simulated timer and buzzer.
#include "M9Tones.h"
#include "Config.h"
#include "BoardPins.h"
#include "esp_timer.h"
#include "freertos/semphr.h"
#include <vector>
#include <map>
#undef NDEBUG
#include <assert.h>
Config config;
// ---- Storage
static std::map<std::string,std::vector<uint8_t>> files;static bool diskFull=false;
bool readStored(const char* path,const char*,void* out,size_t size){auto f=files.find(path);if(f==files.end()||f->second.size()!=size)return false;memcpy(out,f->second.data(),size);return true;}
bool writeStored(const char* path,const char*,const void* data,size_t size){if(diskFull)return false;files[path].assign((const uint8_t*)data,(const uint8_t*)data+size);return true;}
// ---- Timer, lock and buzzer
struct esp_timer {void (*call)(void*)=nullptr;bool armed=false;int64_t at=0;};
static esp_timer theTimer;static int64_t clockUs=5000000;static int held=0,mutexObject=0;
uint32_t millis(){return uint32_t(clockUs/1000);}
int64_t esp_timer_get_time(){return clockUs;}
esp_err_t esp_timer_create(const esp_timer_create_args_t* a,esp_timer_handle_t* h){theTimer.call=a->callback;*h=&theTimer;return ESP_OK;}
esp_err_t esp_timer_start_once(esp_timer_handle_t t,uint64_t us){assert(!t->armed);t->armed=true;t->at=clockUs+int64_t(us);return ESP_OK;}
esp_err_t esp_timer_stop(esp_timer_handle_t t){t->armed=false;return ESP_OK;}
SemaphoreHandle_t xSemaphoreCreateMutex(){return &mutexObject;}
int xSemaphoreTake(SemaphoreHandle_t,uint32_t){assert(!held);held++;return 1;}
int xSemaphoreGive(SemaphoreHandle_t){assert(held);held--;return 1;}
struct Level{int64_t at;uint32_t hz;};static std::vector<Level> heard;static bool attached=false;
static uint32_t lastDuty;
uint32_t ledcSetup(uint8_t channel,uint32_t hz,uint8_t bits){assert(bits==10&&hz);return ledcWriteTone(channel,hz);}
void ledcWrite(uint8_t channel,uint32_t duty){assert(channel==0&&held&&duty<=511);lastDuty=duty;if(!duty)heard.push_back({clockUs,0});}
uint32_t ledcWriteTone(uint8_t channel,uint32_t hz){assert(channel==0&&held);heard.push_back({clockUs,hz});return hz;}
void ledcAttachPin(uint8_t pin,uint8_t channel){assert(pin==pins::buzzer&&pin==9&&channel==0);attached=true;}
void ledcDetachPin(uint8_t pin){assert(pin==9&&heard.back().hz==0);attached=false;}
static void run(int64_t us,int64_t late=0){ // time passes; each timer call comes late by this much
  int64_t end=clockUs+us;
  while(theTimer.armed&&theTimer.at+late<=end){clockUs=theTimer.at+late;theTimer.armed=false;theTimer.call(nullptr);}
  clockUs=end;
}
static std::vector<uint32_t> pitches(){std::vector<uint32_t> v;for(auto& l:heard)if(l.hz)v.push_back(l.hz);return v;}

static tones::Tune tune;
static void good(const char* text,std::vector<std::pair<int,int>> notes){
  if(!tones::parse(text,tune)){printf("FAIL %s: error %d at %d\n",text,tune.error,tune.at);exit(1);}
  assert(tune.count==notes.size());
  for(unsigned i=0;i<notes.size();i++)if(tune.notes[i].hz!=notes[i].first||tune.notes[i].ms!=notes[i].second){
    printf("FAIL %s: note %u is %u Hz %u ms\n",text,i,tune.notes[i].hz,tune.notes[i].ms);exit(1);}
}
static void wrong(const char* text,tones::Error error,unsigned at){
  if(tones::parse(text,tune)||tune.error!=error||tune.at!=at){printf("FAIL %s: error %d at %d, expected %d at %u\n",text,tune.error,tune.at,error,at);exit(1);}
}
static void parser(){
  good("a:d=4,o=4,b=60:a",{{440,1000}});assert(!strcmp(tune.name,"a")&&tune.ms==1000);
  good(" My tone : D=8, O=5, B=120 : C , 4e6. , p, 16f#., G#4 ,",{{523,250},{1319,750},{0,250},{740,188},{415,250}});assert(!strcmp(tune.name,"My tone"));
  good("x::a",{{1760,952}}); // the RTTTL defaults d=4, o=6, b=63
  good("x:b=60:8a.4,8a4.",{{440,750},{440,750}}); // the dot on either side of the octave
  good("x:b=60,o=4:b,h,b#,c5,e#,f",{{494,1000},{494,1000},{523,1000},{523,1000},{349,1000},{349,1000}});
  good("x:b=25:1p.",{{0,14400}});
  wrong("",tones::NoName,0);wrong("tone",tones::NoName,4);wrong(" :d=4:c",tones::NoName,1);
  wrong("0123456789abcdef::c",tones::LongName,15);good("0123456789abcde::c",{{1047,952}});
  wrong("x:",tones::BadSetting,2);wrong("x:d=4",tones::BadSetting,5);wrong("x:q=4:c",tones::BadSetting,2);wrong("x:d4:c",tones::BadSetting,3);
  wrong("x:b=:c",tones::BadSetting,4);wrong("x:b=24:c",tones::BadSetting,4);wrong("x:b=99999999999:c",tones::BadSetting,4);wrong("x:d=4 o=5:c",tones::BadSetting,6);
  wrong("x:d=3:c",tones::BadDuration,4);wrong("x:o=9:c",tones::BadOctave,4);
  wrong("x::",tones::NoNotes,3);wrong("x::c,,d",tones::BadNote,5);assert(tune.count==1);
  wrong("x::i",tones::BadNote,3);wrong("x::c d",tones::BadNote,5);wrong("x::p#",tones::BadNote,4);wrong("x::5c",tones::BadDuration,3);wrong("x::0c",tones::BadDuration,3);wrong("x::4",tones::BadNote,4);
  wrong("x::c3",tones::BadOctave,4);wrong("x::c44",tones::BadOctave,4);wrong("x::c4:d",tones::BadNote,5);
  wrong("x:b=25,d=1:c,c,c,c",tones::TooLong,17);
  std::string full="x:b=900,d=64:c";while(full.size()+2<=tones::MaxText)full+=",c";
  assert(tones::parse(full.c_str(),tune)&&tune.count<=tones::MaxNotes);
  full.resize(tones::MaxText+1,' ');wrong(full.c_str(),tones::TooMuchText,tones::MaxText);
  // Any bytes: the error stays inside the text.
  srand(9);const char set[]="abcdefghpx:=,.#0123456789 dob\xd0\xb0-";
  for(int i=0;i<300000;i++){char s[40];int n=rand()%39;for(int k=0;k<n;k++)s[k]=set[rand()%(sizeof set-1)];s[n]=0;
    if(i&1&&n>6)memcpy(s,"x:d=8:",6);bool ok=tones::parse(s,tune);assert(ok==(tune.error==tones::Fine)&&tune.at<=n&&tune.count<=tones::MaxNotes&&tune.ms<=tones::MaxMs);}
}
static void library(){
  // An empty library: the first built-in melody. Built-in ones are short and lie where this buzzer is loud.
  assert(tones::selected()==0&&files.empty());
  for(int i=0;i<tones::BuiltIn;i++){
    assert(tones::parse(tones::text(i),tune)&&tune.ms>=50&&tune.ms<=2500);
    printf("  %-9s %2u notes %4u ms\n",tune.name,tune.count,unsigned(tune.ms));
    for(unsigned n=0;n<tune.count;n++)assert(!tune.notes[n].hz||(tune.notes[n].hz>=1500&&tune.notes[n].hz<=5500));}
  assert(!tones::text(-1)&&!tones::text(tones::BuiltIn)&&!tones::text(tones::Own)&&!tones::select(tones::Own)&&!tones::remove(0));
  assert(tones::save(tones::Own,"bad")==tones::Invalid&&tones::save(3,"a::c")==tones::NoSlot);
  for(unsigned i=0;i<tones::Slots;i++){int id=tones::freeSlot();assert(id==tones::Own+int(i)&&tones::save(id,("T"+std::to_string(i)+"::c").c_str())==id);}
  assert(tones::freeSlot()==tones::NoSlot);
  int id=tones::Own+2;assert(tones::select(id)&&tones::selected()==id);
  // A failed write leaves everything as it was.
  diskFull=true;
  assert(!tones::select(1)&&tones::selected()==id);
  assert(tones::save(id,"New::d")==tones::NotStored&&!strcmp(tones::text(id),"T2::c"));
  assert(!tones::remove(id)&&tones::selected()==id&&!strcmp(tones::text(id),"T2::c"));
  diskFull=false;
  assert(tones::save(id,"New::d")==id&&!strcmp(tones::text(id),"New::d")&&tones::selected()==id);
  assert(tones::remove(id)&&!tones::text(id)&&tones::selected()==0&&tones::freeSlot()==id);
}
static void player(){
  assert(tones::volume()==100&&!tones::setVolume(0)&&!tones::setVolume(101));
  diskFull=true;assert(!tones::setVolume(50)&&tones::volume()==100);diskFull=false;
  assert(tones::setVolume(50));tones::ping(1000,30);assert(lastDuty==256);run(40000);
  assert(tones::previewClip(tones::Whoosh+1)&&lastDuty==102);tones::stop();
  assert(tones::setVolume(100));
  heard.clear();assert(tones::previewClip(tones::Whoosh+42));run(5000000);
  auto original=heard;
  heard.clear();int64_t start=clockUs;
  assert(tones::setVolume(tones::Boost)&&!tones::setVolume(120));
  assert(tones::select(tones::Whoosh+42)&&tones::notify());run(5000000);
  assert(heard.size()==original.size());
  for(unsigned i=0;i<heard.size();i++){
    assert(heard[i].hz==original[i].hz*32);
    assert(heard[i].at-start==original[i].at-original.front().at);
  }
  assert(tones::previewClip(tones::Whoosh+1)&&lastDuty==511&&heard.back().hz==4186);
  tones::stop();assert(tones::setVolume(100));
  unsigned events=0;
  for(int id=tones::Whoosh;id<tones::Whoosh+tones::WhooshCount;id++){
    tones::Tune t;assert(tones::describe(id,t)&&t.count&&t.ms&&t.count<=tones::MaxNotes);
    heard.clear();assert(tones::previewClip(id)&&!tones::notify());run(60000000);
    assert(!tones::playing()&&heard.size()==t.count+1);
    for(unsigned i=0;i<t.count;i++){
      assert(heard[i].hz==t.notes[i].hz);
      assert(std::abs(heard[i+1].at-heard[i].at-1000LL*t.notes[i].ms)<=500);
    }
    events+=t.count;
  }
  assert(events==1192&&tones::select(tones::Whoosh+57)&&tones::notify());
  run(60000000);assert(!tones::playing());

  heard.clear();
  assert(tones::save(tones::Own+2,"P:d=4,o=6,b=60:a,a,p,e")==tones::Own+2&&tones::select(tones::Own+2));
  // Equal notes are apart, the length is kept, the pin is free after the end.
  int64_t from=clockUs;assert(tones::notify()&&attached&&tones::playing()&&!tones::previewing());
  run(3900000);assert(tones::playing()&&tones::elapsed()==3900);run(200000);assert(!tones::playing()&&!attached&&!theTimer.armed);
  assert((pitches()==std::vector<uint32_t>{1760,1760,1319})&&heard[0].at==from&&heard[1].hz==0&&heard[1].at==from+975000&&heard[2].at==from+1000000);
  assert(heard.back().at==from+4000000);
  // Late timer calls do not add up.
  heard.clear();from=clockUs;assert(tones::notify());run(5000000,7000);assert(heard.back().at==from+4007000);
  // A stall over a whole note skips it instead of playing everything late.
  heard.clear();assert(tones::notify());run(4500000,1100000);assert(pitches().size()<3&&!tones::playing());
  // A second message does not restart the melody or cut a preview.
  heard.clear();assert(tones::notify());run(1500000);assert(!tones::notify()&&tones::elapsed()==1500);
  assert(tones::preview("q:b=60,o=5:c")&&tones::previewing()&&tones::elapsed()==0&&!tones::notify());
  // A timer call that was already waiting when the melody changed does nothing early.
  size_t n=heard.size();theTimer.call(nullptr);assert(heard.size()==n&&theTimer.armed&&tones::previewing());
  tones::stop();assert(!attached&&!theTimer.armed&&!tones::playing());theTimer.call(nullptr);assert(!attached&&!theTimer.armed);
  assert(!tones::preview("broken")&&!tones::playing());
  // Interface sounds follow one another without gaps, not over a melody, and the queue is bounded.
  heard.clear();from=clockUs;tones::ping(1400,12);tones::ping(1760,200);run(300000);
  assert((pitches()==std::vector<uint32_t>{1400,1760})&&heard[1].at==from+12000&&heard.back().at==from+212000&&!attached);
  heard.clear();for(int i=0;i<1000;i++)tones::ping(1000+i,10);run(1000000);assert(pitches().size()==17&&!tones::playing());
  heard.clear();tones::ping(900,10);for(int i=0;i<1000;i++){tones::ping(1000+i,10);run(10000);}run(200000);assert(pitches().size()==1001&&!tones::playing());
  tones::ping(0,10);tones::ping(900,0);assert(!tones::playing());
  heard.clear();tones::ping(900,500);assert(tones::notify());tones::ping(901,500);run(100000);assert((pitches()==std::vector<uint32_t>{900,1760}));tones::stop();
  // The start-up melody is short and gives way to a message.
  heard.clear();from=clockUs;assert(tones::startup()&&tones::playing()&&!tones::previewing());run(700000);
  assert((pitches()==std::vector<uint32_t>{1047,1568,1319,1568,1047})&&heard.back().at<from+600000&&!attached);
  heard.clear();assert(tones::startup());run(100000);assert(tones::notify());run(100000);assert(pitches().back()==1760);tones::stop();
  assert(tones::startup());config.sound=false;run(200000);assert(!tones::playing()&&!attached);
  heard.clear();assert(!tones::startup()&&heard.empty()&&!theTimer.armed);config.sound=true;
  // The device sound off: nothing starts, a melody under way ends at its next note.
  assert(tones::notify());config.sound=false;run(1000000);assert(!tones::playing()&&!attached);
  heard.clear();assert(!tones::notify()&&!tones::preview("q::c"));tones::ping(900,10);assert(heard.empty()&&!theTimer.armed);config.sound=true;
}
int main(int argc,char** argv){
  if(argc>1){ // a restart: the library written by the first run, then a damaged one
    FILE* f=fopen(argv[1],"rb");assert(f);std::vector<uint8_t> b(1<<16);b.resize(fread(b.data(),1,b.size(),f));fclose(f);
    if(argc>2)b[100]^=1;files["/meshmesh/tones.bin"]=b;tones::begin();
    if(argc>2)assert(tones::selected()==0&&tones::freeSlot()==tones::Own);
    else assert(tones::selected()==tones::Own+2&&!strcmp(tones::text(tones::Own+2),"P:d=4,o=6,b=60:a,a,p,e")&&tones::freeSlot()==tones::NoSlot);
    return 0;}
  assert(!tones::notify()&&!tones::startup());tones::ping(900,10);tones::stop();assert(!tones::playing()); // before begin()
  tones::begin();parser();library();player();
  if(const char* out=getenv("TONES_FILE")){auto& b=files["/meshmesh/tones.bin"];FILE* f=fopen(out,"wb");assert(f);fwrite(b.data(),1,b.size(),f);fclose(f);}
  puts("M9 melodies: parser, library and player passed");
}
