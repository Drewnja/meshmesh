// Displayed over the saved trip. The only path from review to a public POST is OK, then P.
namespace wdshare {
using coverage::State;
bool visible=false,confirm=false;
State shown=State::Idle;
uint32_t countShown=0;
void open(uint32_t trip){
 if(coverage::report().busy()&&coverage::report().trip!=trip)return;
 coverage::inspect(trip);visible=dirty=true;confirm=false;
}
void close(){coverage::cancel();visible=confirm=false;dirty=true;}
void tick(){
 if(!visible)return;
 if(page!=WardriveView){close();return;}
 if(locked)confirm=false;
#ifdef MM_UI_PREVIEW
 coverage::tick();
#endif
 const auto& r=coverage::report();
 if(r.state!=shown||r.sent!=countShown){dirty=true;shown=r.state;countShown=r.sent;}
}
bool key(int k){
 if(!visible)return false;
 const auto& r=coverage::report();
 if(k==KeyHome){close();return false;}
 if(k==KeyBack){if(confirm)confirm=false;else close();}
 else if(confirm){
  if(k=='p'||k=='P'){confirm=false;coverage::publish();}
 }else if(k==Enter&&!r.busy()){
  if(r.state==State::Ready)confirm=true;
  else if(r.state==State::Sent||r.state==State::Empty||r.state==State::Recording)close();
  else coverage::inspect(r.trip);
 }
 dirty=true;return true;
}
bool draw(){
 if(!visible)return false;
 const auto& r=coverage::report();
 g().fillRect(0,21,320,199,bg);
 panel(8,28,304,86,card,12);
 const auto tone=confirm?warn:r.state==State::Sent?ok:accent;
 g().fillCircle(41,57,21,cardHi);
 if(r.busy())spinner(41,57,12,tone,cardHi);
 else icon(confirm?IcPin:IcTower,41,57,12,tone,cardHi);
 text(74,51,"MeshCoreTel",ink,big);textRight(298,49,"Wi-Fi",tone,bold);
 text(74,72,"meshcoretel.ru",dim);textRight(298,72,String(r.sent-r.skipped)+" / "+String(r.total-r.skipped),ink,bold);
 panel(20,89,280,7,line,3);
 int w=r.total?int(280ULL*r.sent/r.total):0;
 if(w)panel(20,89,w,7,tone,min(w/2,3));
 String label;
 switch(r.state){
 case State::Ready:label=confirm?t("Publish this trip?","Опубликовать поездку?"):t("Public coverage map","Публичная карта покрытия");break;
 case State::Sending:case State::Waiting:label=t("Sending...","Отправка...");break;
 case State::Sent:label=t("Upload complete","Выгрузка завершена");break;
 case State::Offline:label=t("Connect to Wi-Fi","Подключитесь к Wi-Fi");break;
 case State::Clock:label=t("Set the clock","Установите время");break;
 case State::Storage:label=t("SD card error","Ошибка SD-карты");break;
 case State::Network:label=t("Connection failed","Ошибка соединения");break;
 case State::Rejected:label=t("Server refused data","Сервер отклонил данные")+String(" · HTTP ")+String(r.http);break;
 case State::Recording:label=t("Stop recording first","Сначала остановите запись");break;
 case State::Cancelled:label=t("Cancelled","Отменено");break;
 default:label=t("No samples","Нет замеров");break;
 }
 textCenter(160,139,fit(label,304,bold),confirm?warn:ink,bold);
 if(r.skipped)textCenter(160,205,t("Damaged samples","Повреждено замеров")+String(" · ")+String(r.skipped),warn,small);
 if(r.state==State::Ready||r.busy()){
  textCenter(160,163,fit(t("Public GPS positions and times","Координаты GPS и время станут публичными"),306),warn);
  textCenter(160,182,fit(t("Repeater ID, reply and signal","Ключ репитера, ответ и уровень сигнала"),306),dim);
 }
 if(confirm)footer({{"P",t("Publish","Опубликовать")},{"BACK",t("Cancel","Отмена")}});
 else if(r.busy())footer({{"BACK",t("Stop","Стоп")}});
 else if(r.state==State::Sent||r.state==State::Empty||r.state==State::Recording)footer({{"BACK",t("Back","Назад")}});
 else footer({{"OK",r.state==State::Ready?t("Next","Далее"):t("Retry","Повторить")},{"BACK",t("Back","Назад")}});
 return true;
}
}
