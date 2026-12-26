// Notification melodies of the M9 (M9Tones.h): the list with the choice, and an RTTTL editor with a cursor.
// The melody is edited as its whole text, "name:d=8,o=6,b=140:c,e,g": a melody copied from elsewhere is typed as it is.
// The M9 keyboard has no "=" key: "+", "-" and "_", which RTTTL notes do not use, type it after the name.
// Included by Ui.cpp inside its namespace, so M9Tones.h, <memory> and <new> are included at the top of Ui.cpp.
namespace tonesui {
enum Layer:uint8_t {List,Edit,Delete,Discard};
Layer layer=List;
constexpr int Draft=-2,Nothing=-1; // values of "sounding" besides the melody IDs
uint8_t ids[tones::BuiltIn+tones::Slots+tones::WhooshCount];int total=0,pos=0; // the row after the last melody is "New melody"
int editId=0,choice=0,sounding=Nothing;
String original,value;unsigned at=0; // the text being edited, the cursor's byte
int topRow=0;
std::unique_ptr<tones::Tune> tune,row; // the edited text and a list row, parsed
constexpr int Columns=48,Rows=8,Visible=6;

String builtInName(int id){
 switch(id){
 case 0:return t("Drop","Капля");
 case 1:return t("Doorbell","Дверной звонок");
 case 2:return t("Pulse","Пульс");
 case 3:return t("Ladder","Лесенка");
 case 4:return t("Echo","Эхо");
 case 5:return t("Chime","Перезвон");
 case 6:return t("Fanfare","Фанфары");
 case 7:return "Mesh";
 case 8:return t("Waltz","Вальс");
 default:return t("Short beep","Короткий сигнал");
 }
}
String nameOfTone(int id){
 if(tones::whoosh(id))return tones::title(id);
 if(id<tones::BuiltIn)return builtInName(id);
 String s=tones::text(id);s=s.substring(0,max(0,s.indexOf(':')));s.trim();return s;
}
String title(){return layer==Edit||layer==Discard?t("Melody editor","Редактор мелодии"):t("Melodies","Мелодии");}
String summary(){return nameOfTone(tones::selected())+(config.sound?String():" · "+t("sound is off","звук выключен"));}
String seconds(uint32_t ms){return String(ms/1000.f,1)+t(" s"," с");}
String errorText(tones::Error e){
 switch(e){
 case tones::NoName:return t("Start with a name and ':'","Сначала имя и «:»");
 case tones::LongName:return t("Name: up to 15 characters","Имя: до 15 символов");
 case tones::BadSetting:return t("Expected d=, o= or b=25-900, then ':'","Нужно d=, o= или b=25-900, затем «:»");
 case tones::NoNotes:return t("Type notes: c, 8e6, g#, p","Введите ноты: c, 8e6, g#, p");
 case tones::BadNote:return t("Expected a note a-g or p, then a comma","Нужна нота a-g или p, затем запятая");
 case tones::BadDuration:return t("Length: 1, 2, 4, 8, 16, 32 or 64","Длительность: 1, 2, 4, 8, 16, 32 или 64");
 case tones::BadOctave:return t("Octave: 4 to 8","Октава: от 4 до 8");
 case tones::TooLong:return t("Longer than 30 seconds","Длиннее 30 секунд");
 case tones::TooMuchText:return t("Text is too long","Текст слишком длинный");
 default:return "";
 }
}

bool searching=false;
String query;
void load(int focus){
 total=0;
 for(int i=0;i<tones::BuiltIn;i++)ids[total++]=i;
 for(unsigned i=0;i<tones::Slots;i++)if(tones::text(tones::Own+i))ids[total++]=tones::Own+i;
 for(int i=0;i<tones::WhooshCount;i++)ids[total++]=tones::Whoosh+i;
 if(searching){
  int n=0;
  for(int i=0;i<total;i++)if(inbox::kbMatch(nameOfTone(ids[i]),query))ids[n++]=ids[i];
  total=n;
 }
 pos=min(pos,total);for(int i=0;i<total;i++)if(ids[i]==focus)pos=i;
}
bool memory(){
 if(!tune)tune.reset(new(std::nothrow) tones::Tune);
 if(!row)row.reset(new(std::nothrow) tones::Tune);
 if(tune&&row)return true;
 notice(t("Not enough memory","Недостаточно памяти"),bad);return false;
}
bool changed(){return value!=original;}
// Before change(TonesView). A text left unsaved by HOME or another key is still here.
void open(){
 if((layer==Edit||layer==Discard)&&changed()){layer=Edit;notice(t("Unsaved melody","Несохранённая мелодия"),warn);return;}
 searching=false;query="";layer=List;load(tones::selected());
 if(!config.sound)notice(t("Device sound is off in settings","Звук устройства выключен в настройках"),warn);
}
void silence(){if(sounding!=Nothing){tones::stop();sounding=Nothing;}}
void play(int id,const char* text){
 if(sounding==id&&tones::previewing()){silence();return;}
 if(!config.sound){notice(t("Device sound is off in settings","Звук устройства выключен в настройках"),warn);return;}
 sounding=(tones::whoosh(id)?tones::previewClip(id):tones::preview(text))?id:Nothing;
 if(sounding==Nothing)notice(t("Cannot play the melody","Не удалось воспроизвести мелодию"),bad);
}
// Every uiTick. shown: this page is on a lit, unlocked screen; a preview does not outlive it.
void tick(bool shown){
 if(sounding==Nothing)return;
 if(!shown){silence();return;}
 static uint32_t last=0;
 if(!tones::previewing()){sounding=Nothing;dirty=true;}
 else if(millis()-last>=50){last=millis();dirty=true;} // the playhead
}

// ---- Editor
void parsed(){tones::parse(value.c_str(),*tune);dirty=true;}
void edit(int id){
 if(!memory())return;
 silence();const char* text=id==Nothing?nullptr:tones::text(id);
 bool own=id>=tones::Own;
 if(!own&&tones::freeSlot()<0){notice(t("All 8 slots are used: delete a melody","Все 8 мест заняты: удалите мелодию"),warn);return;}
 editId=own?id:tones::freeSlot();
 value=text?String(text):"Tone "+String(editId-tones::Own+1)+":d=8,o=7,b=140:";
 original=value;at=value.length();topRow=0;layer=Edit;parsed();
}
bool inName(){int colon=value.indexOf(':');return colon<0||int(at)<=colon;}
void insert(char c){
 if(!inName()&&(c=='+'||c=='-'||c=='_'))c='=';
 if(value.length()>=tones::MaxText){notice(errorText(tones::TooMuchText),warn);return;}
 value=value.substring(0,at)+String(c)+value.substring(at);at++;parsed();
}
void saveEdited(){
 if(tune->error!=tones::Fine){at=min<unsigned>(tune->at,value.length());notice(errorText(tune->error),bad);return;}
 int id=tones::save(editId,value.c_str());
 if(id<0){notice(id==tones::NoSlot?t("All 8 slots are used: delete a melody","Все 8 мест заняты: удалите мелодию"):t("Not saved: storage error","Не сохранено: ошибка хранилища"),bad);return;}
 silence();layer=List;load(id);
 notice(id==tones::selected()?t("Melody saved","Мелодия сохранена"):t("Saved. OK sets it for messages","Сохранено. OK — для сообщений"),ok);
}
bool editKey(int k){
 if(k==KeyBack){if(changed()){silence();layer=Discard;choice=0;}else{silence();layer=List;load(editId);}return true;}
 if(k==Enter){saveEdited();return true;}
 if(k==KeyHold||(k==' '&&!inName())){
  if(!tune->count)notice(errorText(tune->error),warn);
  else if(tune->error!=tones::Fine){at=min<unsigned>(tune->at,value.length());notice(errorText(tune->error),bad);}
  else play(Draft,value.c_str());
  return true;
 }
 if(k==KeyLeft){if(at)at--;}
 else if(k==KeyRight){if(at<value.length())at++;}
 else if(k==KeyUp)at=at>=unsigned(Columns)?at-Columns:0;
 else if(k==KeyDown)at=min<unsigned>(at+Columns,value.length());
 else if(k==Erase){if(at){value.remove(--at,1);silence();parsed();}}
 else if(k>=32&&k<127){silence();insert(char(k));}
 return true;
}
bool key(int k){
 if(k==KeyHome||k==KeyMsg||k==KeyMap||k==KeySet){silence();return false;}
 if(layer==Edit)return editKey(k);
 if(layer==Delete||layer==Discard){
  Layer back=layer==Delete?List:Edit;
  if(k==KeyLeft||k==KeyRight||k==KeyUp||k==KeyDown)choice=!choice;
  else if(k==KeyBack)layer=back;
  else if(k==Enter){
   if(!choice)layer=back;
   else if(layer==Discard){value=original="";layer=List;load(editId);}
   else{bool done=tones::remove(ids[pos]);layer=List;load(Nothing);notice(done?t("Melody deleted","Мелодия удалена"):t("Not saved: storage error","Не сохранено: ошибка хранилища"),done?ok:bad);}
  }
  return true;
 }
 int id=pos<total?ids[pos]:Nothing;
 if(k>='A'&&k<='Z')k+=32;
 if(!searching&&k=='/'){silence();searching=true;query="";pos=0;load(Nothing);return true;}
 if(searching){
  if(k==KeyBack){silence();searching=false;query="";load(id==Nothing?tones::selected():id);return true;}
  if(k==KeyUp||k==KeyDown){if(total)pos=(pos+total+(k==KeyUp?-1:1))%total;return true;}
  if(k==Enter||k==' '){if(!total)return true;}
  else if(k==Erase||(k>32&&k<127)){
   if(k==Erase){if(query.length())query.remove(query.length()-1);}
   else if(query.length()<24)query+=char(k);
   silence();pos=0;load(Nothing);return true;
  }else return true;
 }
 if(k==KeyBack){silence();change(Settings,true);selected=9;} // the Melodies row of the settings
 else if(k==KeyUp||k==KeyDown)pos=(pos+(k==KeyUp?total:1))%(total+1);
 else if(k=='i'||k=='o'||k=='-'||k=='+'){
  int value=constrain(tones::volume()+((k=='i'||k=='-')?-10:10),10,tones::Boost);
  if(!tones::setVolume(value))notice(t("Not saved: storage error","Не сохранено: ошибка хранилища"),bad);
  else if(config.sound){
   silence();int sample=id==Nothing||id==tones::Whoosh?tones::selected():id;
   if(sample==tones::Whoosh)sample=0;
   play(sample,tones::text(sample));
  }else notice(t("Device sound is off in settings","Звук устройства выключен в настройках"),warn);
 }
 else if(k=='w')load(tones::Whoosh);
 else if(k==KeyLeft)pos=max(0,pos-Visible);
 else if(k==KeyRight&&tones::whoosh(id))pos=min(total,pos+Visible);
 else if(k=='n'||(k==Enter&&id==Nothing))edit(Nothing);
 else if(id==Nothing)return k!=KeyAt&&k!=KeyAdv&&k!=KeyGps;
 else if(k==Enter){
  if(!tones::select(id))notice(t("Not saved: storage error","Не сохранено: ошибка хранилища"),bad);
  else if(sounding!=id||!tones::previewing())play(id,tones::text(id)); // the mark in the row shows the choice
 }
 else if(k==' ')play(id,tones::text(id));
 else if(tones::whoosh(id)&&(k=='e'||k==Erase))notice(t("Built-in melodies stay","Встроенные мелодии не удаляются"),dim);
 else if(k=='e'||k==KeyRight)edit(id);
 else if(k==Erase){
  if(id<tones::BuiltIn)notice(t("Built-in melodies stay","Встроенные мелодии не удаляются"),dim);
  else{silence();layer=Delete;choice=0;}
 }
 else return k!=KeyAt&&k!=KeyAdv&&k!=KeyGps;
 return true;
}

// ---- Drawing
// The melody as a piano roll in a box: time to the right, pitch upwards; while it plays, the notes already heard are lit.
void roll(const tones::Tune& m,int x,int y,int w,int h,uint16_t color,int heard){
 if(!m.count)return;
 unsigned low=65535,high=0;
 for(unsigned i=0;i<m.count;i++)if(auto hz=m.notes[i].hz){low=min<unsigned>(low,hz);high=max<unsigned>(high,hz);}
 if(!high)return;
 float span=log2f(float(high)/low);uint32_t start=0;
 for(unsigned i=0;i<m.count;i++){
  auto& n=m.notes[i];int x0=x+int(uint64_t(start)*w/m.ms),x1=x+int(uint64_t(start+n.ms)*w/m.ms);
  if(n.hz){int up=span>0?int(log2f(float(n.hz)/low)/span*(h-3)+.5f):(h-3)/2;g().fillRect(x0,y+h-3-up,max(1,x1-x0-1),3,heard>=int(start)?accent:color);}
  start+=n.ms;
 }
}
int heard(int id){return sounding==id&&tones::previewing()?int(tones::elapsed()):-1;}
void playMark(int x,int y,bool on){if(on)g().fillRect(x-4,y-4,8,8,accent);else tri(x,y,1,4,faint);}
void drawList(){
 int volume=tones::volume();bool boosted=volume==tones::Boost;
 panel(8,23,304,23,card,7);
 if(searching){
  text(16,39,fit(t("Search","Искать")+"  "+query,235),ink,small);
  textRight(304,39,String(total),accent,small);
 }else{
 g().fillRect(17,32,4,6,ink);g().fillTriangle(20,35,26,29,26,41,ink);
 if(!config.sound)g().drawLine(15,41,29,28,bad);
 text(35,39,"I −",dim,small);
 for(int i=0;i<10;i++)g().fillRoundRect(62+i*18,31,16,8,2,i*10<volume?(config.sound?(boosted?warn:accent):dim):faint);
 text(246,39,"O +",dim,small);textRight(305,39,boosted?String("MAX"):String(volume)+"%",boosted?warn:ink,small);
 }
 selected=pos; // the scrolling row for the compositor
 int rows=total+!searching,first=constrain(pos-Visible+1,0,max(0,rows-Visible)),chosen=tones::selected();
 for(int i=first;i<rows&&i<first+Visible;i++){
  int y=48+(i-first)*28;bool focus=i==pos;listRow(y,27,focus);uint16_t fill=focus?cardHi:bg;
  if(i==total){
   g().fillRect(20,y+14,13,3,accent);g().fillRect(25,y+9,3,13,accent);
   text(46,y+14,t("New melody","Новая мелодия"),ink,bold);text(46,y+24,t("Type it as RTTTL","Набрать в формате RTTTL"),dim,small);continue;
  }
  int id=ids[i];bool on=id==chosen;int played=heard(id);
  g().drawCircle(26,y+15,7,on?accent:faint);if(on)g().fillCircle(26,y+15,4,accent);
  text(46,y+14,fit(nameOfTone(id),142,bold),ink,bold);
  if(tones::describe(id,*row)){
   String detail=seconds(row->ms)+" · "+(tones::whoosh(id)?"Whoosh":id<tones::BuiltIn?t("built-in","встроенная"):t("yours","своя"));
   text(46,y+24,fit(detail,142,small),on?accent:dim,small);
   roll(*row,194,y+6,88,18,focus?dim:faint,played);
  }
  g().fillRect(286,y+8,20,14,fill);playMark(297,y+15,played>=0);
 }
 scrollbar(first,Visible,rows,48,167);
 if(searching)footer({{"OK",t("Choose","Выбрать")},{"SPC",t("Listen","Слушать")},{"BACK",t("Back","Назад")}});
 else if(pos==total)footer({{"OK",t("New melody","Новая мелодия")},{"BACK",t("Back","Назад")}});
 else if(tones::whoosh(ids[pos]))footer({{"OK",t("Choose","Выбрать")},{"SPC",sounding==ids[pos]?t("Stop","Стоп"):t("Listen","Слушать")},{"<>",t("Page","Страница")},{"N",t("New","Новая")}});
 else{bool builtIn=ids[pos]<tones::BuiltIn;footer({{"OK",t("Choose","Выбрать")},{"SPC",sounding==ids[pos]?t("Stop","Стоп"):t("Listen","Слушать")},{"E",builtIn?t("Copy","Копия"):t("Edit","Править")},{builtIn?"W":"DEL",builtIn?String("Whoosh"):t("Remove","Удалить")}});}
}
void drawEditor(){
 auto& c=g();bool good=tune->error==tones::Fine,empty=tune->error==tones::NoNotes;int played=heard(Draft);
 panel(8,24,304,58,card,9);
 String caption=good?String(tune->name)+" · "+count(tune->count,"note","notes","нота","ноты","нот")+" · "+seconds(tune->ms):errorText(tune->error);
 text(16,38,fit(caption,288,good?bold:body),good?ink:empty?dim:bad,good?bold:body);
 if(tune->count)roll(*tune,16,46,288,28,info,played);
 else c.drawFastHLine(16,60,288,line);
 // The text in fixed columns; the cursor stays in sight.
 int length=value.length(),lines=length/Columns+1,cy=int(at)/Columns;
 topRow=constrain(topRow,max(0,cy-Rows+1),cy);topRow=min(topRow,max(0,lines-Rows));
 int name=value.indexOf(':'),notes=name<0?-1:value.indexOf(':',name+1);if(name<0)name=length;if(notes<0)notes=length;
 for(int i=topRow*Columns;i<min(length,(topRow+Rows)*Columns);i++){
  int x=16+i%Columns*6,y=88+(i/Columns-topRow)*14;
  bool wrong=!good&&!empty&&i==tune->at;
  if(wrong)c.fillRect(x,y,6,13,bad);
  text(x,y+10,String(value[i]),wrong?ink:i<name?accent:i<=notes?dim:ink);
 }
 int x=16+int(at)%Columns*6,y=88+(cy-topRow)*14;c.fillRect(x-1,y-1,2,14,accent);
 if(!good&&!empty&&tune->at>=length)c.drawFastHLine(16+length%Columns*6,88+(length/Columns-topRow)*14+12,6,bad);
 scrollbar(topRow,Rows,lines,88,112);
 text(16,212,fit(t("+ types =   # sharp   . dotted   p pause","+ вводит =   # диез   . с точкой   p пауза"),236,small),faint,small);
 textRight(304,212,String(length)+"/"+String(tones::MaxText),length>=int(tones::MaxText)?warn:faint,small);
 footer({{"OK",t("Save","Сохранить")},{inName()?tr("hold OK","удерж. OK"):"SPC",played>=0?t("Stop","Стоп"):t("Listen","Слушать")},{"BACK",t("Back","Назад")}});
}
void drawQuestion(const String& question,const String& detail,const String& no,const String& yes){
 auto& c=g();mo::cur.focusCount=0;
 for(int i=21*320;i<220*320;i++)c.getBuffer()[i]=motion::half(c.getBuffer()[i]);
 mo::dialogAt(12,64,296,135,13);panel(12,64,296,135,card,13);
 text(26,90,fit(question,268,bold),bad,bold);text(26,116,fit(detail,268),ink);
 for(int i=0;i<2;i++){
  int x=23+i*140;panel(x,149,134,35,i==choice?cardHi:bg,8);if(i==choice){ring(x,149,134,35,8,i?bad:accent);focusCard(x,149,134,35,8);}
  textCenter(x+67,171,fit(i?yes:no,122,bold),i?bad:ink,bold);
 }
 footer({{"<>",t("Select","Выбор")},{"OK",choice?yes:no},{"BACK",t("Back","Назад")}});
}
void draw(){
 if(!memory())return;
 if(layer==List||layer==Delete)drawList();else drawEditor();
 if(layer==Delete)drawQuestion(t("Delete the melody?","Удалить мелодию?"),nameOfTone(ids[pos]),t("Cancel","Отмена"),t("Remove","Удалить"));
 if(layer==Discard)drawQuestion(t("Discard changes?","Отменить изменения?"),t("The melody is not saved","Мелодия не сохранена"),t("Keep editing","Продолжить"),t("Discard","Не сохранять"));
}
// For the UI status of the checks.
template<class D> void status(D& d){
 d["tones_volume"]=tones::volume();d["tones_layer"]=int(layer);d["tones_row"]=pos;d["tones_total"]=total;d["tones_selected"]=tones::selected();d["tones_playing"]=sounding!=Nothing;
 if(layer==Edit&&tune){
  d["tones_cursor"]=at;d["tones_error"]=int(tune->error);
#if defined(MM_UI_PREVIEW)
  d["tones_text"]=value; // the user's text stays out of the USB and web status
#endif
 }
}
}
