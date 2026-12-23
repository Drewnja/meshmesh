#include "UiM9Saved.inc"
// M9 contact details. Signal gauges show the latest observed packet.
void nodeSignal(int x,const char* label,const String& value,float level,uint16_t hue,bool heard){
 panel(x,70,148,45,card,9);
 text(x+9,86,label,dim,small);
 textRight(x+139,87,value,heard?hue:dim,bold);
 for(int i=0;i<12;i++){
  int height=3+i/4*3;
  g().fillRoundRect(x+10+11*i,106-height,8,height,1,heard&&i<level*12?hue:faint);
 }
}

// Same wrap and partial last row as the launcher. Keep columns aligned.
int nodeColumns(int count){return (count+1)/2;}
void moveNodeAction(int key,int count){
 int cols=nodeColumns(count);
 action=constrain(action,0,count-1);
 int row=action/cols,col=action%cols,n=min(cols,count-row*cols);
 if(key==KeyLeft)col=(col+n-1)%n;
 else if(key==KeyRight)col=(col+1)%n;
 else row=1-row;
 action=min(row*cols+col,count-1);
}

void drawNode(){
 const Peer* peer=anyPeer(focusNode);
 const nodebook::Node* saved=savedNode(focusNode);
 if(!peer){
  visibleNodeAction={};
  textCenter(160,110,t("Node was removed","Узел удалён"),dim);
  footer({{"BACK",t("Back","Назад")}});
  return;
 }
 const Peer& p=*peer;
 bool signal=p.heard||(saved&&saved->flags&nodebook::FlagSignal);
 avatar(29,43,16,p.id,p.name,p.type);
 text(53,42,fit(p.name,251,bold),ink,bold);
 String seen=p.heard?t("Heard ","Приём ")+ago(millis()-p.seen):t("Not heard since boot","После запуска не слышен");
 if(saved){seen=savedAge(*saved);seen=t("saved","сохранён")+(seen.length()?" · "+seen:String());}
 text(53,57,fit(typeText(p.type)+" · "+seen,250,small),typeColor(p.type),small);
 nodeSignal(8,"RSSI",signal?String(int(p.rssi))+" dBm":"–",constrain((p.rssi+130)/70,0.f,1.f),saved?dim:info,signal);
 nodeSignal(164,"SNR",signal?String(p.snr,1)+" dB":"–",constrain((p.snr+20)/32,0.f,1.f),saved?dim:snrColor(int8_t(constrain(p.snr*4,-127.f,127.f))),signal);

 panel(8,121,304,37,card,9);
 if(deleteArmed){
  // A bottom toast would hide the selected button and its confirmation.
  icon(IcPerson,23,139,7,warn,card);
  text(36,144,fit(t("OK again removes the contact","Нажмите OK ещё раз для удаления"),266),warn);
 }else{
  icon(IcMesh,23,134,6,accent,card);
  String path=p.pathLength==255?t("Flood · no saved route","Флуд · путь не сохранён"):pathText(p);
  text(35,137,fit(path,132,small),ink,small);
  textRight(301,137,meshRadio.idText(p.id),dim,small);
  float metres,bearing;
  String place=distanceTo(p,metres,bearing)?distanceText(metres,bearing):p.position?
    String(p.latitude,5)+", "+String(p.longitude,5):t("Position not shared","Позиция не передана");
  icon(IcPin,23,149,5,ok,card);
  text(35,152,fit(place,263,small),dim,small);
 }

 String names[NodeActionsMax];Icon icons[NodeActionsMax];bool dangers[NodeActionsMax]={};unsigned n;
 if(saved){
  const String labels[]={t("To contacts","В контакты"),p.type==3?t("Room","Комната"):t("Message","Написать"),t("On map","На карте"),deleteArmed?t("Sure?","Удалить?"):t("Forget","Удалить")};
  const Icon images[]={IcPerson,IcChat,IcPin,IcPerson};
  savedui::Action acts[4];n=savedui::actions(*saved,acts);
  action=constrain(action,0,int(n)-1);
  visibleNodeAction={Node,p.id,action,100+acts[action]};
  for(unsigned i=0;i<n;i++){names[i]=labels[acts[i]];icons[i]=images[acts[i]];dangers[i]=acts[i]==savedui::Forget;}
 }else{
 const String labels[]={p.type==3?t("Room","Комната"):t("Message","Написать"),t("On map","На карте"),
  t("Reset path","Сброс пути"),deleteArmed?t("Sure?","Удалить?"):t("Forget","Удалить"),
  t("Node access","Управление"),t("Saved route","По пути"),t("Play","Играть"),t("Discover path","Поиск пути")};
 const Icon images[]={IcChat,IcPin,IcMesh,IcPerson,IcKey,IcRadio,IcGamepad,IcRadar};
 NodeAction acts[NodeActionsMax];n=nodeActions(p,acts);
 action=constrain(action,0,int(n)-1);
 visibleNodeAction={Node,p.id,action,acts[action]};
 for(unsigned i=0;i<n;i++){names[i]=labels[acts[i]];icons[i]=images[acts[i]];dangers[i]=acts[i]==ActForget;}
 }
 for(unsigned i=0;i<n;i++){
  int per=nodeColumns(n),row=i/per,col=i%per;
  int width=(304-(per-1)*4)/per,x=8+col*(width+4),y=162+row*27;
  bool active=action==int(i),danger=dangers[i];
  uint16_t fill=active?(danger&&deleteArmed?bad:cardHi):card;
  panel(x,y,width,24,fill,6);
  // Keep the moving ring in the compositor's accent colour on every action.
  if(active){ring(x,y,width,24,6);focusCard(x,y,width,24,6);}
  icon(icons[i],x+9,y+12,5,danger?(active&&deleteArmed?ink:bad):active?accent:dim,fill);
  text(x+17,y+16,fit(names[i],width-19,small),danger&&!deleteArmed?bad:ink,small);
 }
 footer({{"<>",t("Action","Действие")},{"OK",deleteArmed?t("Forget","Удалить"):t("Open","Открыть")},{"BACK",t("Back","Назад")}});
 if(playMenu&&!saved)drawPlayMenu(p);
}
