// M9: Advanced settings > SD card (UiM9Advanced.inc has the contract). The owner's read limit and a file test
// with the card's own numbers. The work is done by M9SdCard.cpp in Maps::tick(), one portion per loop.
namespace sdlab {
constexpr uint32_t limits[]={m9sd::Fast,m9sd::Medium,m9sd::Base,m9sd::Slow};
constexpr int Limits=sizeof limits/sizeof *limits;
int row=0,draft=0;
bool started=false; // by this page: a test started over USB survives leaving it
m9sd::Phase shown=m9sd::Idle;
uint32_t drawnAt=0;

int current(){for(int i=0;i<Limits;i++)if(limits[i]==m9sd::limit())return i;return 0;}
String mhz(uint32_t hz){
 if(!hz)return "-";
 return (hz%1000000?String(hz/1e6f,1):String(unsigned(hz/1000000)))+" "+t("MHz","МГц");
}
String limitName(int i){return i?mhz(limits[i]):t("Auto","Авто")+" · 40 "+t("MHz","МГц");}
String speed(float v){return v>0?String(v,2)+" "+t("MB/s","МБ/с"):String("-");}
String problem(m9sd::Fault f){
 switch(f){
 case m9sd::NoCard:return t("No SD card","Нет SD-карты");
 case m9sd::NoSpace:return t("Not enough free space","Мало свободного места");
 case m9sd::NoMemory:return t("Not enough memory","Не хватает памяти");
 case m9sd::WrongData:return t("The card returned wrong data","Карта вернула неверные данные");
 default:return t("SD card error","Ошибка SD-карты");
 }
}

void open(){
 row=0;draft=current();shown=m9sd::bench().phase;dirty=true;
}
void leave(){
 if(started)m9sd::cancel();
 started=false;
}
void tick(uint32_t now){
#if defined(MM_UI_PREVIEW)
 m9sd::tick();
#endif
 const auto& b=m9sd::bench();
 const bool ended=b.phase!=shown&&!m9sd::running();
 if(ended&&started){
  started=false;
  if(b.phase==m9sd::Done)notice(b.leftover?problem(m9sd::CardError):t("SD test passed","Тест SD пройден"),b.leftover?warn:ok);
  else if(b.phase==m9sd::Failed)notice(problem(b.fault),bad);
 }
 if(ended&&b.fault==m9sd::WrongData)draft=current(); // the test has lowered the limit
 if(b.phase!=shown||(m9sd::running()&&now-drawnAt>=120)){shown=b.phase;drawnAt=now;dirty=true;}
}

void apply(){
 if(!hardware.sdOk){notice(problem(m9sd::NoCard),bad);return;}
 const auto result=m9sd::setLimit(limits[draft]);
 if(result==m9sd::Refused){
  notice(t("The card failed the check","Карта не прошла проверку"),bad);draft=current();return;
 }
 const uint32_t hz=m9sd::stats().readHz;
 // The check may settle on a slower clock than the limit.
 notice(t("Checked: ","Проверено: ")+mhz(hz),result==m9sd::Lowered?warn:ok);
}
void begin(){
 started=m9sd::startBench();
 shown=m9sd::bench().phase;dirty=true;
 if(!started)notice(problem(m9sd::bench().fault),bad);
}
bool key(int k){
 if(m9sd::running()){
  // The speed must not change under the test.
  if(k==KeyBack||k==Erase||k==Enter){m9sd::cancel();started=false;shown=m9sd::bench().phase;notice(t("SD test stopped","Тест SD остановлен"),warn);}
  return true;
 }
 switch(k){
 case KeyBack:case Erase:return false;
 case KeyUp:case KeyDown:row^=1;break;
 case KeyLeft:case KeyRight:
  if(!row)draft=(draft+(k==KeyRight?1:Limits-1))%Limits;
  break;
 case Enter:case ' ':
  if(row)begin();else apply();
  break;
 default:return true;
 }
 dirty=true;
 return true;
}

// One line of the test: name, what the bus ran at, progress and the card's speed.
void result(int y,const String& name,uint32_t hz,float value,int state,uint32_t done,uint32_t size){
 const uint16_t c=state==2?ok:state==1?accent:faint;
 text(20,y,name,state?ink:dim,state==1?bold:body);
 if(hz)text(20,y+11,mhz(hz),faint,small);
 g().fillRoundRect(112,y-7,104,6,3,line);
 const int w=state==2?104:state==1&&size?int(uint64_t(done)*104/size):0;
 if(w>=6)g().fillRoundRect(112,y-7,w,6,3,c);
 textRight(300,y,speed(value),state?ink:faint,bold);
}
void draw(){
 const auto s=m9sd::stats();
 const auto& b=m9sd::bench();
 const bool busy=m9sd::running();
 // Read speed
 listRow(24,36,!busy&&row==0);target(8,24,304,36,0);
 text(20,39,t("Read clock","Частота чтения"),busy?dim:ink);
 const String value=limitName(draft);
 const bool changed=draft!=current();
 const uint16_t vc=busy?dim:changed?warn:row==0?accent:ink;
 const int w=measure(value,bold);
 text(292-w,39,value,vc,bold);
 if(!busy&&row==0){tri(300,34,1,4,accent);tri(284-w,34,3,4,accent);}
 String now=!hardware.sdOk?problem(m9sd::NoCard):
  changed&&!busy?t("OK checks the card and saves","OK проверит карту и сохранит"):
  t("Now ","Сейчас ")+mhz(s.readHz)+" · "+t("writing ","запись ")+mhz(s.writeHz)+(s.highSpeed?" · High Speed":"");
 text(20,53,fit(now,284,small),!hardware.sdOk?bad:dim,small);
 // Test
 listRow(63,36,!busy&&row==1);target(8,63,304,36,1);
 text(20,78,t("Speed test","Тест скорости"),busy?dim:ink);
 text(20,92,fit(t("Temporary file up to 4 MB, removed afterwards","Временный файл до 4 МБ, затем удаляется"),284,small),dim,small);
 if(!busy)tri(300,81,1,4,row==1?accent:dim);
 // Results of the last run
 panel(8,103,304,111,card,8);
 const auto p=b.phase;
 const bool file=!b.raw;
 auto state=[&](m9sd::Phase phase){return p==phase?1:p==m9sd::Done||(busy&&p>phase)?2:0;};
 result(121,t("Write","Запись"),b.write>0?s.writeHz:0,b.write,file?state(m9sd::Writing):0,b.done,b.size);
 result(147,t("Read","Чтение"),b.readHz,b.read,file?state(m9sd::Reading):p==m9sd::Comparing?1:p==m9sd::Done?2:0,b.done,b.size);
 result(173,t("Check","Сверка"),b.checkHz,b.check,file?state(m9sd::Checking):p==m9sd::Comparing?1:p==m9sd::Done?2:0,b.done,b.size);
 String status;uint16_t sc=dim;
 if(busy)status=p==m9sd::Writing?t("Writing test data","Запись тестовых данных"):
  p==m9sd::Reading?t("Reading and comparing","Чтение и сравнение"):t("Control read at the safe clock","Контрольное чтение на безопасной частоте");
 else if(p==m9sd::Done){status=t("All data matched","Все данные совпали");sc=ok;}
 else if(p==m9sd::Failed){status=problem(b.fault);sc=bad;}
 else if(p==m9sd::Cancelled&&(b.raw||b.leftover))status=t("SD test stopped","Тест SD остановлен");
 else if(p==m9sd::Cancelled)status=t("Stopped, test file removed","Остановлено, тестовый файл удалён");
 else status=t("Not run yet","Ещё не запускался");
 if(b.leftover&&!busy&&p!=m9sd::Failed){status+=" · "+problem(m9sd::CardError);sc=warn;} // the file is still there
 if(b.errors&&p!=m9sd::Idle){
  status+=" · "+t("clock lowered: ","снижений частоты: ")+String(b.errors);
  if(sc!=bad)sc=warn;
 }
 text(20,204,fit(status,280,small),sc,small);
 if(busy)footer({{"BACK",t("Stop","Стоп")}});
 else if(row)footer({{"OK",t("Start","Пуск")},{"^v",t("Select","Выбор")},{"BACK",t("Back","Назад")}});
 else footer({{"<>",t("Change","Изменить")},{"OK",changed?t("Apply","Применить"):t("Check","Проверить")},{"BACK",t("Back","Назад")}});
}
}
