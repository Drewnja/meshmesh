#include "Board.h"
#if defined(MM_BOARD_M9)
#include "M9Tones.h"
#include "Config.h"
#include <memory>
#include <atomic>
#include <new>
#if !defined(MM_UI_PREVIEW)
#include "BoardPins.h"
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#endif
// MeshRadio.cpp: a temporary file renamed over the old one.
bool readStored(const char* path,const char* temp,void* out,size_t size);
bool writeStored(const char* path,const char* temp,const void* data,size_t size);
namespace tones {
// ---- RTTTL
namespace {
struct Reader {
  const char* s;unsigned i=0;
  void space(){while(s[i]==' ')i++;}
  char peek(){space();return s[i]>='A'&&s[i]<='Z'?s[i]+32:s[i];}
  bool digit() const {return s[i]>='0'&&s[i]<='9';}
  unsigned number(){unsigned v=0;while(digit()){if(v<10000)v=v*10+(s[i]-'0');i++;}return v;}
};
bool durationOk(unsigned v){return v&&v<=64&&!(v&(v-1));}
bool octaveOk(unsigned v){return v>=4&&v<=8;}
uint16_t pitch(int semitone,unsigned octave){return uint16_t(lroundf(440.f*powf(2.f,(semitone-9)/12.f+int(octave)-4)));}
}
bool parse(const char* text,Tune& out){
  out=Tune();Reader r{text};
  auto fail=[&](Error e,unsigned at){out.error=e;out.at=uint16_t(at);return false;};
  if(strlen(text)>MaxText)return fail(TooMuchText,MaxText);
  const char* colon=strchr(text,':');unsigned end=colon?unsigned(colon-text):strlen(text),from=0,to=end;
  while(from<to&&text[from]==' ')from++;
  while(to>from&&text[to-1]==' ')to--;
  if(from==to||!colon)return fail(NoName,end);
  if(to-from>NameMax)return fail(LongName,from+NameMax);
  memcpy(out.name,text+from,to-from);out.name[to-from]=0;
  unsigned duration=4,octave=6,tempo=63; // the RTTTL defaults
  r.i=end+1;
  while(r.peek()!=':'){
    unsigned at=r.i;char key=r.peek();if(key!='d'&&key!='o'&&key!='b')return fail(BadSetting,at);
    r.i++;if(r.peek()!='=')return fail(BadSetting,r.i);
    r.i++;r.space();at=r.i;if(!r.digit())return fail(BadSetting,at);
    unsigned v=r.number();
    if(key=='d'){if(!durationOk(v))return fail(BadDuration,at);duration=v;}
    else if(key=='o'){if(!octaveOk(v))return fail(BadOctave,at);octave=v;}
    else{if(v<25||v>900)return fail(BadSetting,at);tempo=v;}
    char next=r.peek();if(next==',')r.i++;else if(next!=':')return fail(BadSetting,r.i);
  }
  r.i++;
  while(r.peek()){
    unsigned at=r.i,d=duration,o=octave;bool dotted=false,sharp=false;
    if(r.digit()){d=r.number();if(!durationOk(d))return fail(BadDuration,at);}
    char c=r.peek();if(c=='h')c='b'; // the German B
    if((c<'a'||c>'g')&&c!='p')return fail(BadNote,r.i);
    r.i++;
    if(r.peek()=='#'){if(c=='p')return fail(BadNote,r.i);sharp=true;r.i++;}
    if(r.peek()=='.'){dotted=true;r.i++;} // the dot may stand before or after the octave
    r.space();if(r.digit()){at=r.i;o=r.number();if(!octaveOk(o))return fail(BadOctave,at);}
    if(!dotted&&r.peek()=='.'){dotted=true;r.i++;}
    char next=r.peek();if(next&&next!=',')return fail(BadNote,r.i);
    static const uint8_t semitones[]={9,11,0,2,4,5,7}; // a..g
    Note n;n.ms=uint16_t((240000u*(dotted?3:2)+tempo*d)/(tempo*d*2));if(c!='p')n.hz=pitch(semitones[c-'a']+sharp,o);
    if(out.count==MaxNotes||out.ms+n.ms>MaxMs)return fail(TooLong,at);
    out.notes[out.count++]=n;out.ms+=n.ms;
    if(next)r.i++; // a comma after the last note is allowed
  }
  if(!out.count)return fail(NoNotes,r.i);
  out.error=Fine;out.at=0;return true;
}

// ---- Library
namespace {
const char* const builtIn[BuiltIn]={
  "Drop:d=16,o=7,b=160:e,8a",
  "Doorbell:d=8,o=7,b=170:4e,4c.",
  "Pulse:d=32,o=7,b=140:c,p,c,p,g",
  "Ladder:d=16,o=7,b=170:c,e,g,8c8",
  "Echo:d=16,o=7,b=150:8a,p,a,p,32a",
  "Chime:d=8,o=7,b=170:g,e,4c",
  "Fanfare:d=16,o=7,b=150:g6,g6,g6,8c,g6,4c",
  "Mesh:d=16,o=7,b=140:8a,p,8a,8p,e8",
  "Waltz:d=8,o=7,b=230:c,g,g,d,g,g,4c8",
  "Beep:d=32,o=7,b=120:c#"};
#include "M9Whoosh.inc"
struct Library {
  uint32_t version=1;int32_t selected=0;
  char own[Slots][MaxText+1]={};
  uint32_t check=0;
};
Library* library=nullptr;
std::atomic<uint8_t> levelPercent{100};
constexpr const char* VolumePath="/meshmesh/volume.bin";
constexpr const char* VolumeTemp="/meshmesh/volume.tmp";
constexpr const char* Path="/meshmesh/tones.bin";
constexpr const char* Temp="/meshmesh/tones.tmp";
uint32_t checksum(const Library& l){const auto* p=(const uint8_t*)&l;uint32_t h=2166136261u;for(size_t n=offsetof(Library,check);n--;)h=(h^*p++)*16777619u;return h;}
bool own(int id){return id>=Own&&id<Own+int(Slots);}
bool store(){library->check=checksum(*library);return writeStored(Path,Temp,library,sizeof *library);}
}
const char* text(int id){
  if(id>=0&&id<BuiltIn)return builtIn[id];
  return library&&own(id)&&library->own[id-Own][0]?library->own[id-Own]:nullptr;
}
const char* title(int id){return whoosh(id)?clips[id-Whoosh].title:nullptr;}
bool describe(int id,Tune& out){
  if(!whoosh(id))return text(id)&&parse(text(id),out);
  const auto& c=clips[id-Whoosh];
  out.count=c.count;out.ms=0;out.error=Fine;
  for(unsigned i=0;i<c.count;i++){
    auto& e=events[c.first+i];auto& n=out.notes[i];
    n.hz=e.hz;n.ms=(e.us+500)/1000;out.ms+=n.ms;
  }
  return true;
}
int volume(){return levelPercent.load();}
bool setVolume(int percent){
  if(percent<10||percent>Boost||percent%10)return false;
  if(percent==volume())return true;
  uint8_t bytes[]={uint8_t(percent),uint8_t(~percent)};
  if(!writeStored(VolumePath,VolumeTemp,bytes,sizeof bytes))return false;
  levelPercent.store(bytes[0]);return true;
}
int selected(){return library&&(whoosh(library->selected)||text(library->selected))?library->selected:0;}
bool select(int id){
  if(!library||(!whoosh(id)&&!text(id)))return false;
  if(id==selected())return true;
  int before=library->selected;library->selected=id;if(store())return true;
  library->selected=before;return false;
}
int freeSlot(){if(library)for(unsigned i=0;i<Slots;i++)if(!library->own[i][0])return Own+i;return NoSlot;}
int save(int id,const char* value){
  std::unique_ptr<Tune> tune(new(std::nothrow) Tune);
  if(!tune||!library)return NotStored;
  if(!parse(value,*tune))return Invalid;
  if(!own(id))return NoSlot;
  char* slot=library->own[id-Own];std::unique_ptr<char[]> before(new(std::nothrow) char[MaxText+1]);if(!before)return NotStored;
  memcpy(before.get(),slot,MaxText+1);memset(slot,0,MaxText+1);strcpy(slot,value);
  if(store())return id;
  memcpy(slot,before.get(),MaxText+1);return NotStored;
}
bool remove(int id){
  if(!own(id)||!text(id))return false;
  char* slot=library->own[id-Own];int chosen=library->selected;std::unique_ptr<char[]> before(new(std::nothrow) char[MaxText+1]);if(!before)return false;
  memcpy(before.get(),slot,MaxText+1);memset(slot,0,MaxText+1);if(chosen==id)library->selected=0;
  if(store())return true;
  memcpy(slot,before.get(),MaxText+1);library->selected=chosen;return false;
}

// ---- Player
// Everything below is shared with the timer task and is touched under the lock only.
namespace {
enum Source:uint8_t {Silent,Effect,Alert,Preview};
constexpr unsigned Waiting=16; // interface sounds in the queue
struct Player {
  uint8_t octaves=0;
  const Event* clip=nullptr;Source source=Silent;Note notes[MaxNotes];unsigned count=0,at=0;uint16_t rest=0;
  int64_t started=0,due=0;
  // The next stretch of one level: a note of a melody ends with a short silence, or equal notes would run together.
  bool next(uint16_t& hz,uint16_t& ms){
    if(rest){hz=0;ms=rest;rest=0;return true;}
    if(at>=count)return false;
    Note n=notes[at++];hz=n.hz;ms=n.ms;
    if(source!=Effect&&hz){rest=min<uint16_t>(25,n.ms/6);ms-=rest;}
    return true;
  }
} player;
#if defined(MM_UI_PREVIEW)
// On the host the melody follows millis(): playing() and elapsed() move it.
struct Lock {};
int64_t now(){return int64_t(millis())*1000;}
void output(uint16_t,uint8_t){}void pinOn(){}void pinOff(){}void arm(int64_t){}void disarm(){}
bool ready(){return true;}
#else
constexpr uint8_t Channel=0; // LEDC timer 0; the backlight has channel 7 (timer 3)
SemaphoreHandle_t mutex=nullptr;esp_timer_handle_t timer=nullptr;
struct Lock {Lock(){xSemaphoreTake(mutex,portMAX_DELAY);}~Lock(){xSemaphoreGive(mutex);}};
int64_t now(){return esp_timer_get_time();}
void output(uint16_t hz,uint8_t volume){
  // Set the duty directly. ledcWriteTone would briefly start every note at full level.
  if(!hz||!ledcSetup(Channel,hz,10)){ledcWrite(Channel,0);return;}
  unsigned master=levelPercent.load();
  uint32_t duty=master==Boost&&volume?511u:(511u*volume*master+5000)/10000;
  ledcWrite(Channel,duty);
}
void pinOn(){ledcAttachPin(pins::buzzer,Channel);}
void pinOff(){ledcWriteTone(Channel,0);ledcDetachPin(pins::buzzer);pinMode(pins::buzzer,OUTPUT);digitalWrite(pins::buzzer,LOW);}
void arm(int64_t us){esp_timer_start_once(timer,us>50?us:50);}
void disarm(){esp_timer_stop(timer);}
bool ready(){return timer;}
#endif
void finish(){if(player.source!=Silent){player.source=Silent;pinOff();}}
void advance(){
  if(player.source==Silent)return;
  if(!config.sound){finish();return;}
  int64_t t=now();uint16_t hz=0,ms=0;uint8_t level=100;bool changed=false;
  // Notes start by the plan, not by the time of the call: a delayed timer does not stretch the melody.
  while(t>=player.due){
    if(player.clip){
      if(player.at>=player.count){finish();return;}
      const auto& e=player.clip[player.at++];hz=e.hz;level=e.volume;player.due+=e.us;
    }else{
      if(!player.next(hz,ms)){finish();return;}
      player.due+=int64_t(ms)*1000;
    }
    changed=true;
  }
  if(changed)output(uint16_t(hz<<player.octaves),level);
  arm(player.due-t);
}
void start(Source source,const Event* clip=nullptr){
  player.clip=clip;
  player.octaves=0;
  if(volume()==Boost&&source!=Effect){
    // Shift the entire melody together, keeping intervals, rests and timing intact.
    // Aim the highest note at the octave around the buzzer's 4 kHz resonance.
    unsigned peak=0;
    for(unsigned i=0;i<player.count;i++){
      unsigned hz=clip?clip[i].hz:player.notes[i].hz;
      if(hz>peak)peak=hz;
    }
    while(peak&&peak<2828){peak*=2;player.octaves++;}
  }
  disarm();player.source=source;player.at=0;player.rest=0;player.started=player.due=now();pinOn();advance();
}
bool playClip(Source source,int id){
  if(!whoosh(id)||!ready()||!config.sound)return false;
  Lock lock;(void)lock;
  if(source==Alert&&(player.source==Alert||player.source==Preview))return false;
  const auto& c=clips[id-Whoosh];player.count=c.count;start(source,events+c.first);return true;
}
bool play(Source source,const char* value){
  if(!ready()||!config.sound||!value)return false;
  std::unique_ptr<Tune> tune(new(std::nothrow) Tune);if(!tune||!parse(value,*tune))return false;
  Lock lock;(void)lock;
  if(source==Alert&&(player.source==Alert||player.source==Preview))return false;
  memcpy(player.notes,tune->notes,sizeof(Note)*tune->count);player.count=tune->count;start(source);return true;
}
}
void begin(){
  if(!library){
    uint8_t bytes[2];
    if(readStored(VolumePath,VolumeTemp,bytes,sizeof bytes)&&uint8_t(~bytes[0])==bytes[1]&&
       bytes[0]>=10&&bytes[0]<=Boost&&bytes[0]%10==0)levelPercent.store(bytes[0]);
    library=new(std::nothrow) Library;
    if(library&&(!readStored(Path,Temp,library,sizeof *library)||library->version!=1||library->check!=checksum(*library)))new(library) Library(); // in place: a temporary would take 3 KB of the stack
    if(library)for(auto& s:library->own)s[MaxText]=0;
  }
#if !defined(MM_UI_PREVIEW)
  if(timer)return;
  if(!mutex)mutex=xSemaphoreCreateMutex();
  if(!mutex)return;
  esp_timer_create_args_t args{};args.name="tones";args.dispatch_method=ESP_TIMER_TASK;
  // A call that was already on its way when the melody was replaced finds nothing due and only arms the timer again.
  args.callback=[](void*){Lock lock;disarm();advance();};
  if(esp_timer_create(&args,&timer)!=ESP_OK)timer=nullptr;
#endif
}
bool notify(){int id=selected();return whoosh(id)?playClip(Alert,id):play(Alert,text(id));}
bool previewClip(int id){return playClip(Preview,id);}
bool preview(const char* value){return play(Preview,value);}
// As an interface sound: a message is heard over it. Five notes for the five nodes of the mark (BootSplash.cpp).
bool startup(){return play(Effect,"Start:d=16,o=6,b=180:c,g,e,g,8c.");}
void ping(uint16_t hz,uint16_t ms){
  if(!ready()||!config.sound||!hz||!ms)return;
  Lock lock;(void)lock;auto& p=player;
  if(p.source==Alert||p.source==Preview)return;
  Note n;n.hz=hz;n.ms=ms;
  if(p.source==Silent){p.notes[0]=n;p.count=1;start(Effect);return;}
  if(p.count-p.at>=Waiting)return;
  if(p.count==MaxNotes){memmove(p.notes,p.notes+p.at,sizeof(Note)*(p.count-p.at));p.count-=p.at;p.at=0;}
  p.notes[p.count++]=n;
}
void stop(){if(!ready())return;Lock lock;(void)lock;disarm();finish();}
bool playing(){
  if(!ready())return false;
  Lock lock;(void)lock;
#if defined(MM_UI_PREVIEW)
  advance();
#endif
  return player.source!=Silent;
}
bool previewing(){return playing()&&player.source==Preview;}
uint32_t elapsed(){if(!playing())return 0;Lock lock;(void)lock;return uint32_t((now()-player.started)/1000);}
}
#endif
