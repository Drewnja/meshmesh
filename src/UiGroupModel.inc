// The channel and the edited revision are captured before drawing. Never redirect a
// draft if the channel list changes while the keyboard is open.
namespace gm {
using namespace groupmap;
enum Mode {Closed,Overview,Picker,Drawing,Review,Detail,Confirm};
Mode mode=Closed;
enum Action {Open,Close,Cycle,Add,Sync,Undo,Finish,Name,Send,Show,Modify,Delete,EraseObject,More,Resume,ReturnDetail,Choose=20,Row=40};
Object draft;
uint64_t channel=0,rows[12];
int offset=0;
String title(int k){
 switch(k){
 case Camp:return t("Camp","Лагерь");
 case Water:return t("Water","Вода");
 case Danger:return t("Danger","Опасность");
 case Meet:return t("Meet","Встреча");
 case Car:return t("Car","Машина");
 case Flag:return t("Flag","Флаг");
 case Route:return t("Route","Маршрут");
 default:return t("Zone","Зона");
 }
}
int index(){
 for(unsigned i=0;i<meshRadio.channelCount;i++)if(meshRadio.channelList[i].id==channel)return i;
 return -1;
}
void action(int a){
 if(!data||!meshRadio.channelCount)return;
 if(index()<0){channel=meshRadio.channelList[0].id;mode=Overview;offset=0;return;}
 if(a>=Row){auto o=data->find(channel,rows[a-Row]);if(o&&o->kind!=Removed){draft=*o;mode=Detail;}return;}
 if(a>=Choose&&a<Choose+8){draft={};draft.kind=a-Choose;draft.channel=channel;mode=Drawing;maps.follow=false;return;}
 switch(a){
 case Open:offset=0;mode=Overview;break;
 case Close:mode=Closed;break;
 case Cycle:channel=meshRadio.channelList[(index()+1)%meshRadio.channelCount].id;offset=0;break;
 case Add:if(maps.haveCenter)mode=Picker;else notice(t("Connect Wi-Fi or load a map","Подключите Wi-Fi или загрузите карту"));break;
 case More:{
  int n=0;for(unsigned i=0;i<data->size;i++)if(data->items[i].channel==channel&&data->items[i].kind!=Removed)n++;
  offset+=pageSize();if(offset>=n)offset=0;break;
 }
 case Undo:if(draft.count)draft.count--;break;
 case Finish:{Object test=draft;test.id=1;test.version=1;if(valid(test))mode=Review;else notice(t("Tap the map","Коснитесь карты"));break;}
 case Name:editing=true;edit=draft.label;break;
 case Modify:
  maps.follow=false;maps.center(draft.p[0].lat/1e5,draft.p[0].lon/1e5);mode=Drawing;break;
 case Delete:mode=Confirm;break;
 case ReturnDetail:mode=Detail;break;
 case Resume:mode=Drawing;break;
 case Show:maps.follow=false;maps.center(draft.p[0].lat/1e5,draft.p[0].lon/1e5);mode=Closed;break;
 case Send:case EraseObject:case Sync:{
  Object o=draft;if(a==EraseObject)o.kind=Removed;
  if(a==Sync?request(channel):publish(o)){mode=Overview;offset=0;notice(t("Queued","В очереди"),ok);}
  else if(time(nullptr)<1700000000)notice(t("Clock not set","Время не установлено"),warn);
  else if(waitSeconds())notice(t("Not sent","Не отправлено")+"  ·  "+String(waitSeconds())+t(" s"," с"),warn);
  else if(a!=Sync&&data->size==Capacity&&!draft.id)notice(t("Group map","Общая карта")+"  ·  64/64",warn);
  else notice(t("Not sent","Не отправлено"),bad);
  break;
 }
 }
}
}
