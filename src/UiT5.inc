// LilyGO T5. Included inside Ui.cpp to use the same models, commands and translations as the other boards.
namespace paperui {
// Scale bitmap type only. Icons, rules, hit rectangles and keyboard use physical pixels.
struct TypeSurface : Adafruit_GFX {
 GFXcanvas8* panel=nullptr;
 int ox=0,oy=0,scale=2;
 TypeSurface():Adafruit_GFX(960,960){}
 void drawPixel(int16_t x,int16_t y,uint16_t c) override {
  panel->fillRect(ox+x*scale,oy+y*scale,scale,scale,c);
 }
} surface;
GFXcanvas8& screen(){return *surface.panel;}
void label(int x,int y,int width,const String& s,const Face& f=body,int align=0,bool inverse=false,int zoom=2){
 String line=fit(s,width/zoom,f);
 surface.scale=zoom;
 surface.ox=x+(width-measure(line,f)*zoom)*align/2;
 surface.oy=y;
 text(0,0,line,inverse?255:0,f);
}
bool tall(){return t5screen::view.portrait;}
void caption(int x,int y,int w,const String& s,int align=0,bool inverse=false){
 if(measure(s,bold)*2<=w)label(x,y,w,s,bold,align,inverse);
 else label(x,y-2,w,s,small,align,inverse);
}
void symbol(Icon i,int x,int y,int size=18,bool inverse=false){
 drawIcon(screen(),i,x,y,size,inverse?255:0,inverse?0:255,inverse?255:0);
}
enum Command { Pick=512, Path, Reply, OpenInput, Cursor, Place, Extra, Previous, Next, AdjustMinus, AdjustPlus, ChooseRole, Shortcuts, Shortcut, MapLocate, MapNetwork, MapContact, JoinWifi, ForgetWifi, RescanWifi, PickGame, NodeButton, SaveMap, RefitMap, Atlas, PaperStory, PaperFeeds, PaperToggle, Group, Layer, Reader };
struct Spot { int16_t x,y,w,h,cmd,arg,limit; };
Spot spots[48];int used=0,previous=-1,next=-1;
bool expanded=false,shortcuts=false;Page drawnPage=Home;
void spot(int x,int y,int w,int h,int cmd,int arg=0,int limit=0){
 if(used<48)spots[used++]={int16_t(x),int16_t(y),int16_t(w),int16_t(h),int16_t(cmd),int16_t(arg),int16_t(limit)};
}
void action(int x,int y,int w,int h,const String& s,int cmd,bool inv=false,int arg=0){
 if(inv)screen().fillRoundRect(x+5,y+6,w-10,h-12,12,0);
 caption(x+10,y+h/2+8,w-20,s,1,inv);
 spot(x,y,w,h,cmd,arg);
}
void chevron(int x,int y,int dir){
 for(int i=-2;i<=2;i++)for(int j=-12;j<=12;j++)screen().drawPixel(x+i+dir*(6-abs(j)),y+j,0);
}
void arrow(int x,int y,int w,int h,int code){
 int cx=x+w/2,cy=y+h/2;
 if(code==KeyLeft||code==KeyRight)chevron(cx,cy,code==KeyLeft?-1:1);
 else for(int i=-2;i<=2;i++)for(int j=-12;j<=12;j++)
  screen().drawPixel(cx+j,cy+i+(code==KeyUp?-1:1)*(6-abs(j)),0);
 spot(x,y,w,h,code);
}
// Reply to the most recent named incoming post at or above the scroll position.
int replyIndex(int offset){
 int index=0;
 for(int j=meshRadio.historyCount-1;j>=0;--j){
  const auto& m=meshRadio.history[j];
  if(!belongs(m,recipient))continue;
  if(index>=offset&&!m.outgoing&&m.name[0])return index;
  ++index;
 }
 return -1;
}
void replyTo(int index){
 if(index<0||replyIndex(index)!=index)return;
 if(!channelReply(index))return;
 caret=-1;kbHidden=false;
}
void header(){
 auto& d=screen();int w=d.width();
 if(page==Home){
  symbol(IcMesh,42,36,23);
  useFont(u8g2_font_helvB24_tr);hardware.font.setForegroundColor(0);
  surface.scale=1;surface.ox=tall()?73:80;surface.oy=48;hardware.font.setCursor(0,0);hardware.font.print("MeshMesh");
  if(!tall())label(308,45,310,config.name,bold);
 }else{
  chevron(40,36,-1);spot(0,0,76,74,KeyBack);
  int room=tall()?(page==Chat?440:264):526;
  String name=title();
  if(2*measure(name,big)<=room)label(80,48,room,name,big);
  else caption(80,45,room,name);
 }
 if(page==Chat){
  String left=chatLeftAction();
  int y=tall()?74:0,h=tall()?64:74;
  if(left.length())action(tall()?0:620,y,tall()?270:160,h,left,KeyLeft);
  if(channels::isChannel(recipient)){
   int index=replyIndex(chatOffset);
   if(index>=0)action(tall()?270:780,y,tall()?270:180,h,t("Reply","Ответить"),Reply,false,index);
  }
  if(tall()&&(left.length()||channels::isChannel(recipient)))d.drawFastHLine(20,138,w-40,0);
 }else if(page==Library){
  action(w-176,2,170,68,t("Files","Файлы"),Reader,true,-1);
 }else{
  int mv=hardware.batteryMv;
  if(!tall()||page==Home){
   if(meshRadio.ready)symbol(IcRadio,w-(tall()?272:306),36,15);
   if(bleActive())symbol(IcBle,w-(tall()?237:256),36,13);
   if(portalActive())symbol(IcWifi,w-(tall()?202:210),36,15);
  }
  label(w-184,44,74,clockText(),bold,1);
  String battery=mv?(config.batteryVolts?String(mv/1000.f,2)+"V":mv>4250?String("USB"):String(batteryPercent(mv))+"%"):String("--");
  d.drawRoundRect(w-100,18,80,36,6,0);d.fillRect(w-20,29,5,14,0);label(w-98,42,76,battery,small,1);
 }
 d.fillRect(20,72,w-40,2,0);
}
void pages(int count,int size){
 int first=min(selected,max(0,count-1))/size*size;
 previous=first?first-size:-1;next=first+size<count?first+size:-1;
 if(count<=size)return;
 int x=tall()?260:668,y=tall()?808:464,b=tall()?84:96;
 if(previous>=0){chevron(x+b/2,y+38,-1);spot(x,y,b,76,Previous);}
 caption(x+b,y+46,screen().width()-2*b-x,String(first/size+1)+" / "+String((count+size-1)/size),1);
 if(next>=0){chevron(screen().width()-b/2,y+38,1);spot(screen().width()-b,y,b,76,Next);}
}
void nav(){
 int y=screen().height()-76,w=tall()?108:88;
 screen().fillRect(20,y-2,screen().width()-40,2,0);
 Icon icons[]={IcRoom,IcChat,IcPin,IcGear,IcLock};
 int codes[]={KeyHome,KeyMsg,KeyMap,KeySet,KeyMic};
 for(int i=0;i<5;i++){
  int x=(tall()?0:20)+i*w;
  bool active=(i==0&&(page==Home||page==Folder))||(i==1&&page==Threads)||(i==3&&(page==Settings||page==Radio||page==Display));
  if(active)screen().fillRoundRect(x+6,y+6,w-12,62,14,0);
  symbol(icons[i],x+w/2,y+37,20,active);spot(x,y,w,76,codes[i]);
 }
}
void grid(){
 AppTile tiles[sizeof uiApps/sizeof *uiApps];appTiles(tiles);
 uint8_t order[AppEntriesMax];int n=page==Home?appsShown(order):appsShown(order,folderOpen);
 int cols=tall()?2:3,size=tall()?10:9,w=tall()?264:312,h=tall()?146:129;
 selected=constrain(selected,0,max(0,n-1));int first=selected/size*size;
 if(!n)label(20,screen().height()/2,screen().width()-40,t("No apps in this folder","В папке нет приложений"),bold,1);
 for(int i=first;i<min(first+size,n);i++){
  AppTile item=order[i]&AppFolder?folderTile(order[i]&~AppFolder,tiles):tiles[order[i]];
  int x=(tall()?6:12)+i%cols*w,y=74+(i-first)/cols*h;
  if(i%cols)screen().drawFastVLine(x,y+14,h-28,0);
  if(i-first>=cols)screen().drawFastHLine(x+14,y,w-28,0);
  symbol(item.ic,x+w/2,y+(tall()?38:34),25);
  if(tall()&&measure(item.detail,small)*2>w-16){
   caption(x+8,y+88,w-16,item.name,1);
   String lines[2];int count=wrap(item.detail,lines,2,(w-16)/2,small);
   for(int j=0;j<count;j++)label(x+8,y+112+j*22,w-16,lines[j],small,1);
  }else{
   caption(x+8,y+h-44,w-16,item.name,1);
   label(x+8,y+h-16,w-16,item.detail,small,1);
  }
  if(item.badge){screen().fillRoundRect(x+w-76,y+14,58,28,12,0);label(x+w-76,y+34,58,String(item.badge),small,1,true);}
  spot(x,y,w,h,Pick,i);
 }
 pages(n,size);
 if(page==Home){
  String radio=meshRadio.ready?String(config.frequency,3)+" SF"+String(config.sf):t("Radio offline","Радио недоступно");
  if(tall()){caption(16,835,238,config.name,1);label(16,864,238,radio,small,1);}
  else label(466,509,200,radio,small,1);
 }
}
void settings(){
 SettingsMenu menu;
 int cols=tall()?1:2,w=tall()?508:464;
 if(!tall())screen().drawFastVLine(480,86,364,0);
 for(int i=0;i<settingsCount;i++){
  int x=16+(i%cols)*w,y=74+i/cols*64;
  if(i>=cols)screen().drawFastHLine(x+12,y,w-24,0);
  symbol(menu.icons[i],x+34,y+32,18);
  if(menu.icons[i]==IcHelp)label(x+16,y+40,36,"?",bold,1);
  caption(x+68,y+27,w-122,menu.names[i]);
  // Long secondary labels can extend under the arrow on the first line.
  bool wide=measure(menu.details[i],small)*2>w-122;
  label(x+(wide?56:68),y+52,wide?w-62:w-122,menu.details[i],small);
  if(i==8){
   int l=x+w-64;
   screen().drawRoundRect(l,y+18,52,28,14,0);
   screen().fillCircle(l+(alternative?38:14),y+32,10,0);
  }else if(i==9||i==10){
   bool vertical=i==9?uiPortrait:kbPortrait;
   int a=vertical?10:17,b=vertical?17:10;
   screen().drawRoundRect(x+w-34-a,y+32-b,2*a,2*b,4,0);
   screen().fillRect(x+w-38,y+32+b-5,8,2,0);
  }else chevron(x+w-26,y+(wide?21:32),1);
  spot(x,y,w,64,Pick,i);
 }
}
void footerAction(const String& name,int code,bool active=false,int arg=0){
 action(tall()?8:460,tall()?808:464,tall()?244:206,76,name,code,active,arg);
}
void options(){
 int count=settingRows()-1,first=min(selected,count-1)/5*5;
 for(int i=first;i<min(first+5,count);i++){
  int y=74+(i-first)*(tall()?146:77);
  if(i!=first)screen().drawFastHLine(24,y,screen().width()-48,0);
  if(settingValue(draft,i)!=settingValue(config,i))screen().fillCircle(20,y+38,6,0);
  String hint=settingHint(i);
  if(page==Display&&i==0)hint="1-24 UTF-8"+t(" bytes"," байт");
  if(page==Display&&i==1)hint=langNames[draft.lang<LangCount?draft.lang:0];

  bool step=page==Display?i!=0:i<=RowRegion||i==RowNet;
  if(tall()){
   caption(36,y+32,484,settingName(i));label(36,y+60,484,hint,small);
   spot(16,y,508,70,Pick,i);
   if(step){action(16,y+70,84,76,"-",AdjustMinus,false,i);action(440,y+70,84,76,"+",AdjustPlus,false,i);}
   screen().drawRoundRect(step?100:20,y+76,step?340:500,64,12,0);
   action(step?100:16,y+70,step?340:508,76,settingValue(draft,i),Pick,false,i);
   continue;
  }
  caption(40,y+32,518,settingName(i));label(40,y+60,518,hint,small);
  if(step){action(562,y,80,77,"-",AdjustMinus,false,i);action(862,y,80,77,"+",AdjustPlus,false,i);}
  action(step?642:562,y,step?220:380,77,settingValue(draft,i),Pick,false,i);
  spot(20,y,540,77,Pick,i);
 }
 pages(count,5);
 footerAction(t("Save","Сохранить"),Pick,draftChanged(),count);
}
void directory(){
 bool chats=page==Threads;
 if(chats)threads();else sortNodes();
 int n=chats?conversationCount:nodeTotal;
 selected=constrain(selected,0,max(0,n-1));
 int size=tall()?8:5,h=tall()?91:77,w=screen().width();int first=selected/size*size;
 if(!n)label(20,screen().height()/2,w-40,t("No nodes discovered yet","Узлы пока не обнаружены"),bold,1);
 for(int i=first;i<min(first+size,n);i++){
  int y=74+(i-first)*h;
  String name,detail,age;unsigned badge=0;Icon ic=IcPerson;
  if(chats){
   uint64_t id=conversations[i];
   if(!id){name=t("Add a channel","Добавить канал");detail=t("Hashtag, name and key, new, heard on air","Хештег, ключ, новый, услышанный в эфире");ic=IcHash;}
   else{
    name=nameOf(id);badge=unread(id);if(channels::isChannel(id))ic=IcHash;
    detail=t("No messages yet","Сообщений ещё нет");
    for(int j=meshRadio.historyCount-1;j>=0;j--){
     auto& m=meshRadio.history[j];if(!belongs(m,id))continue;
     detail=(m.outgoing?t("You: ","Вы: "):String(m.name)+": ")+bubbleText(m);
     detail.replace("\n"," ");age=timeText(m.timestamp);break;
    }
   }
  }else{
   auto& p=meshRadio.peers[nodeOrder[i]];name=p.name;ic=p.type==2?IcTower:p.type==3?IcRoom:IcPerson;
   age=p.heard?ago(millis()-p.seen):t("saved","сохранён");
   detail=typeText(p.type)+" · "+pathText(p);
   if(p.heard)detail+=" · "+String(int(p.rssi))+" dBm";
   float m,b;if(distanceTo(p,m,b))detail+=" · "+distanceText(m,b);else if(p.position)detail+=" · GPS";
  }
  int mid=y+h/2;
  if(i>first)screen().drawFastHLine(94,y,w-118,0);
  screen().drawCircle(50,mid,28,0);symbol(ic,50,mid,15);
  int ageW=min(156,measure(age,small)*2+12);
  caption(96,mid-6,w-166-ageW,name);label(w-64-ageW,mid-6,ageW,age,small,2);
  if(tall()&&chats&&!conversations[i]){
   String lines[2];int count=wrap(detail,lines,2,(w-160)/2,small);
   for(int j=0;j<count;j++)label(96,mid+14+j*21,w-160,lines[j],small);
  }else label(96,mid+24,w-(badge?230:160),detail,tall()?small:body);
  if(badge){screen().fillRoundRect(w-120,mid+3,56,28,12,0);label(w-120,mid+23,56,String(badge),small,1,true);}
  chevron(w-36,mid,1);spot(8,y,w-16,h,Pick,i);
 }
 footerAction(chats?t("Read all","Прочитать всё"):t("Announce","Объявить"),KeyAdv);
 pages(n,size);
}
void chat(){
 auto& d=screen();
 const auto* channel=meshRadio.channel(recipient);
 String sub=channel?(!channels::isPublic(channel->secret)&&!channels::isHashtag(*channel)?
  t("Private channel · senders unverified · no ACK","Закрытый канал · без подтверждений"):
  t("Open channel · senders unverified · no ACK","Открытый канал · без подтверждений")):
  peerOf(recipient)?pathText(*peerOf(recipient)):t("Not in contacts","Нет в контактах");
 int edge=tall()?448:836,top=tall()&&(channels::isChannel(recipient)||chatLeftAction().length())?176:110,bottom=d.height()-96;
 label(20,top-12,d.width()-40,sub,small);
 int total=0;
 for(int j=meshRadio.historyCount-1;j>=0;j--){
  auto& m=meshRadio.history[j];if(!belongs(m,recipient))continue;
  int index=total++;if(index<chatOffset||bottom<top+70)continue;
  String lines[16];int rows=wrap(bubbleText(m),lines,tall()?16:10,tall()?194:330);
  int h=44+rows*27;if(bottom-h<top){bottom=0;continue;}
  int y=bottom-h;
  String state=m.status==ChatMessage::Failed?t("not confirmed","не подтверждено"):meshRadio.routeText(m);
  String meta=(m.outgoing?t("You: ","Вы: "):String(m.name)+"  ")+timeText(m.timestamp)+"  "+state;
  int w=min(tall()?432:724,max(220,measure(meta,small)*2+84));
  for(int i=0;i<rows;i++)w=max(w,measure(lines[i])*2+42);
  int x=m.outgoing?edge-w:16;
  d.drawRoundRect(x,y,w,h,16,0);
  if(m.outgoing){
   d.fillRect(x+w-8,y+14,8,h-28,0);
   if(m.status==ChatMessage::Queued)d.drawCircle(x+w-36,y+18,7,0);
   else if(m.status==ChatMessage::Failed)label(x+w-62,y+25,44,"!",bold,1);
   else if(m.status==ChatMessage::Sent||m.status==ChatMessage::Delivered){
    for(int k=0;k<(m.status==ChatMessage::Delivered?2:1);k++)for(int a=0;a<3;a++){
     int l=x+w-48+k*9;d.drawLine(l,y+18+a,l+5,y+23+a,0);d.drawLine(l+5,y+23+a,l+15,y+12+a,0);
    }
   }
  }
  label(x+20,y+24,w-84,meta,small);
  for(int i=0;i<rows;i++)label(x+20,y+51+i*27,w-38,lines[i]);
  spot(x,y,w,h,Path,index);bottom=y-10;
 }
 int mid=(top+d.height()-96)/2;
 if(!total){symbol(IcChat,edge/2,mid-40,40);label(12,mid+52,edge-24,t("No messages yet","Сообщений пока нет"),bold,1);}
 int right=d.width()-edge;
 if(chatOffset+1<total)arrow(edge,mid-160,right,120,KeyUp);
 if(total>1)caption(edge,mid+8,right,String(total-chatOffset)+"/"+String(total),1);
 if(chatOffset>0)arrow(edge,mid+40,right,120,KeyDown);
 int y=d.height()-92,left=tall()?80:110;
 d.drawRoundRect(left,y+10,edge-left,70,16,0);
 label(left+18,y+54,edge-left-36,composer.length()?composer:t("Message...","Сообщение..."));
 spot(left,y,edge-left,92,OpenInput);
 symbol(composer.length()?IcKeyboard:IcMail,left/2,y+46,21);
 spot(0,y,left,92,composer.length()?int(OpenInput):KeyRight);
 if(composer.length()){
  d.fillRoundRect(edge+10,y+10,right-20,70,16,0);symbol(IcSend,edge+right/2,y+45,21,true);
  spot(edge,y,right,92,Enter);
 }else{
  symbol(IcKeyboard,edge+right/2,y+45,21);spot(edge,y,right,92,OpenInput);
 }
}
unsigned position(const String& s){
 if(caret<0||caret>int(s.length()))return s.length();
 while(caret>0&&caret<int(s.length())&&(uint8_t(s[caret])&192)==128)caret--;
 return caret;
}
void insert(String& s,const String& typed){
 unsigned pos=position(s);
 if(pos==s.length()){s+=typed;caret=-1;}
 else {s=s.substring(0,pos)+typed+s.substring(pos);caret=pos+typed.length();}
}
void erase(String& s){
 unsigned pos=position(s);if(!pos)return;
 unsigned prev=meshmesh::previousCharacter(s.c_str(),pos);
 s.remove(prev,pos-prev);caret=prev==s.length()?-1:int(prev);
}
// Keep byte ranges for cursor placement. A soft wrap shares a position with
// the next line, whereas a newline has a position of its own.
String fieldHint(){
 if(page==ChannelAdd)return channelEditHint();
 if(page==DiceView)return diceEditHint();
 if(page==ServerHome)return serverEditHint();
 if(page==NetList)return t("Password: 8-63 characters","Пароль: 8-63 символа");
 if(page==Remote)return remoteEdit==EditPassword?t("Saved after a successful login","Сохраняется после удачного входа"):t("As in the MeshCore app: ver, get name, neighbors...","Как в приложении MeshCore: ver, get name, neighbors...");
 if(page==Radio)return t("As on repeaters: msk, sao...; empty: none","Как на репитерах: msk, sao...; пусто - нет");
 if(page==ChannelInfo)return t("As on repeaters: msk, sao...; empty: default","Как на репитерах: msk, sao...; пусто - по умолчанию");
 return "";
}
String submitLabel(){
 if(!editing)return t("Send","Отпр.");
 if(page==ChannelAdd)return addStep==AddName?t("Next","Далее"):addStep==AddCreate?t("Create","Создать"):t("Join","Вступить");
 if(page==NetList)return t("Connect","Подключить");
 if(page==Remote&&remoteEdit==EditPassword)return t("Log in","Войти");
 if(page==Remote||serverPostEdit())return t("Send","Отпр.");
 if(page==DiceView){
  if(diceEditing==EditQuick)return t("Roll","Бросок");
  if(diceEditing==EditNewFormula||diceEditing==EditHeroNew)return t("Next","Далее");
 }
 return t("Save","Сохранить");
}
bool maskedField(){return editing&&page==NetList;}
int fieldAdvance(const String& s,unsigned& at){
 auto cp=nextCp(s,at);
 return maskedField()?18:2*glyph(0,0,cp,body,0,false);
}
void input(){
 auto& d=screen();bool shown=t5screen::view.keyboard;
 int w=d.width(),end=shown?(tall()?512:240):d.height();
 int controls=end-84,top=tall()?124:78,pitch=tall()?34:32;
 String hint=editing?fieldHint():String();
 if(hint.length()){
  if(tall()){
   String lines[3];int count=wrap(hint,lines,3,242,small);
   for(int i=0;i<count;i++)label(24,top+16+i*23,w-48,lines[i],small);
   top+=count*23+4;
  }else{
   label(24,top+18,w-48,hint,small);top+=26;
  }
 }
 int visible=(controls-top-(shown?0:96))/pitch;
 String& s=editing?edit:composer;
 unsigned pos=position(s);
 chevron(38,36,-1);spot(0,0,76,74,editing?KeyBack:int(OpenInput));
 caption(80,46,w-(tall()?96:330),editing?editingTitle():title());
 d.fillRect(16,72,w-32,2,0);
 int limit=editing?editLimit():meshRadio.messageLimit(recipient);
 label(w-240,tall()?108:44,216,String(s.length())+"/"+String(limit)+t(" bytes"," байт"),small,2);
 // A sliding window also covers pasted text with many explicit line breaks.
 struct Line{unsigned begin,end;};
 Line rows[24];int n=0,row=-1;
 unsigned start=0;
 while(n<visible||row<0){
  unsigned at=start;int width=0;
  while(at<s.length()&&s[at]!='\n'){
   unsigned next=at;
   int advance=fieldAdvance(s,next);
   if(width+advance>w-56)break;
   at=next;width+=advance;
  }
  if(n==visible){
   for(int i=1;i<n;i++)rows[i-1]=rows[i];
   n--;
  }
  rows[n]={start,at};
  bool hard=at<s.length()&&s[at]=='\n';
  if(pos>=start&&(pos<at||(pos==at&&(hard||at==s.length()))))row=n;
  n++;
  if(at>=s.length())break;
  start=at+hard;
 }
 for(int i=0;i<n;i++){
  int y=top+i*pitch;
  if(maskedField()){
   int x=33;
   for(unsigned p=rows[i].begin;p<rows[i].end;){
    d.fillCircle(x,y+15,5,0);x+=fieldAdvance(s,p);
   }
  }else label(24,y+24,w-48,s.substring(rows[i].begin,rows[i].end));
  spot(0,y,w,pitch,Place,rows[i].begin,rows[i].end);
 }
 if(row>=0){
  int x=24;
  for(unsigned p=rows[row].begin;p<pos;)x+=fieldAdvance(s,p);
  d.fillRect(x,top+row*pitch+3,3,26,0);
 }
 if(rows[0].begin)chevron(10,top+16,-1);
 if(rows[n-1].end<s.length())chevron(w-12,top+(n-1)*pitch+16,1);
 int y=controls;
 d.drawFastHLine(16,y,w-32,0);
 for(int i=0;i<4;i++){
  int cx=54+i*100,dir=i<2?-1:1;
  chevron(cx,y+42,dir);
  if(i==0||i==3)d.fillRect(cx+dir*15-2,y+28,4,28,0);
  spot(i*100,y,100,84,Cursor,i<2?i-2:i-1);
 }
 if(editing||s.length()){
  int button=tall()?136:230;
  action(w-button,y,button-4,84,submitLabel(),Enter,true);
 }
 if(!shown){
  // Hidden keyboard follows the UI orientation, independent of the editor.
  action(w/2-160,controls-92,320,84,t("Type","Ввести"),OpenInput,true);
  symbol(IcKeyboard,w/2-114,controls-50,18,true);
  spot(0,top,w,controls-top,OpenInput);
 }
}
void role(){
 for(int i=0;i<RoleCount;i++){
  int y=84+i*(tall()?226:114);
  bool active=selected==i;
  if(tall()){
   if(active)screen().fillRoundRect(16,y,508,214,16,0);
   symbol(i==RoleNormal?IcChat:i==RoleRepeater?IcTower:IcRoom,270,y+44,27,active);
   caption(32,y+104,476,roleTitle(i),1,active);
   if(i==config.role)label(352,y+50,152,t("running","сейчас"),small,1,active);
  }else{
   if(active)screen().fillRoundRect(22,y,916,104,14,0);
   symbol(i==RoleNormal?IcChat:i==RoleRepeater?IcTower:IcRoom,76,y+50,27,active);
   caption(132,y+44,650,roleTitle(i),0,active);
   if(i==config.role)label(782,y+44,132,t("running","сейчас"),small,1,active);
  }
  String detail=i==RoleNormal?t("Screen, chats, maps, radar and games","Экран, чаты, карты, радар и игры"):
    i==RoleRepeater?t("Relays the network's packets; no chats","Пересылает пакеты сети; без чатов"):
    t("Keeps posts and hands them to members","Хранит посты и раздаёт их участникам");
  if(tall()){
   String lines[3];int n=wrap(detail,lines,3,234);
   for(int j=0;j<n;j++)label(34,y+144+j*28,472,lines[j],body,1,active);
   spot(16,y,508,214,ChooseRole,i);continue;
  }
  label(132,y+77,778,detail,body,0,active);
  spot(22,y,916,104,ChooseRole,i);
 }
 String note=bootPick?t("Continues as now in ","Продолжение в текущем режиме через ")+String((bootPickMs-min(bootPickMs,uint32_t(millis()-bootPickAt))+999)/1000)+t(" s"," с"):
 t("A change restarts; data and settings stay","Смена перезапускает; данные и настройки сохраняются");
 if(tall()){
  String lines[3];int n=wrap(note,lines,3,240);
  for(int j=0;j<n;j++)label(26,788+j*28,488,lines[j],body,1);
  action(16,860,508,92,t("Choose","Выбрать"),Enter,true);return;
 }
 label(26,486,652,note,small);
 action(688,438,252,88,t("Choose","Выбрать"),Enter,true);
}
// The shared canvas occupies 540x405 above the controls, or 640x480 beside them.
void shared(){
 auto& d=screen();
 if(shortcuts){
  d.fillScreen(255);
  const char keys[]="1234567890qwertyuiopasdfghjkl+zxcvbnm-@ ";
  int cols=tall()?5:10,w=d.width()/cols;
  for(int i=0;i<40;i++){
   String name=keys[i]==' '?t("space","пробел"):String(char(toupper(keys[i])));
   int x=i%cols*w,y=92+i/cols*108;
   d.drawRoundRect(x+5,y+6,w-10,96,12,0);
   if(keys[i]==' ')caption(x+8,y+62,w-16,name,1);
   else label(x+8,y+66,w-16,name,big,1);
   spot(x,y,w,108,Shortcut,keys[i]);
  }
  action(10,4,tall()?164:236,80,t("Back","Назад"),Shortcuts,true);
  int x=tall()?188:260;
  caption(x,52,d.width()-x-20,title(),2);return;
 }
 int x=tall()?0:660,w=d.width()-x,top=tall()?408:8,bottom=tall()?874:456;
 if(tall())d.fillRect(12,405,516,2,0);
 else d.drawFastVLine(650,22,494,0);
 if(locked){
  int cy=(top+d.height())/2;
  symbol(IcLock,x+w/2,cy-44,40);
  caption(x+12,cy+44,w-24,t("Twice or hold: unlock","Дважды или удерж.: вход"),1);return;
 }
 int col=w/3;
 chevron(x+col/2,top+45,-1);spot(x,top,col,90,KeyBack);
 symbol(IcRoom,x+col+col/2,top+45,21);spot(x+col,top,col,90,KeyHome);
 symbol(IcGear,x+2*col+col/2,top+45,21);spot(x+2*col,top,col,90,KeySet);
 d.drawFastHLine(x+12,top+90,w-24,0);
 int y=top+96;
 if(expanded){
  int codes[]={Erase,KeyUp,KeyAdv,KeyLeft,Enter,KeyRight,KeyMsg,KeyDown,KeyMap};
  const char* names[]={"DEL","","ADV","","OK","","MSG","","MAP"};
  int h=(bottom-y)/3;
  for(int i=0;i<9;i++){
   int a=x+i%3*col,b=y+i/3*h;
   if(i%2)arrow(a,b,col,h,codes[i]);
   else if(i==6||i==8){symbol(i==6?IcChat:IcPin,a+col/2,b+h/2,20);spot(a,b,col,h,codes[i]);}
   else action(a,b,col,h,names[i],codes[i],i==4);
  }
  action(x,bottom,w/2,d.height()-bottom,"ABC",Shortcuts);
  action(x+w/2,bottom,w/2,d.height()-bottom,"x",Extra);
 }else{
  int h=(bottom-y)/max(touchCount,1);
  for(int i=0;i<touchCount;i++)action(x,y+h*i,w,h,touchHints[i],touchCodes[i],i==0);
  action(x,bottom,w,d.height()-bottom,"...",Extra);
 }
 d.drawFastHLine(x+12,bottom,w-24,0);
}
#include "UiT5Map.inc"
#include "UiT5Connections.inc"
#include "UiT5Reader.inc"
#include "UiT5Gazette.inc"
bool direct(){return !locked&&(tracePage()||page==Gazette||editing||page==Home||page==Folder||page==Settings||page==Threads||page==Chat||
 page==Library||page==Network||page==NetList||page==Node||page==Nodes||page==Map||page==Radio||page==Display||page==RolePick);}
void render(GFXcanvas8& d){
 surface.panel=&d;hardware.font.begin(surface);
 if(page!=drawnPage||locked||editing)expanded=shortcuts=false;
 if(page!=Library||locked){notes::open=false;notes::content="";}
 if(page!=NetList||locked||editing)forgetSsid="";
 if(page!=Map||locked){pinId=0;layers::sheet=layers::Closed;}
 maps.selectingArea=layers::sheet==layers::Area;
 if(page!=Map||mapPathShown)gm::mode=gm::Closed;
 if(page==Map&&mapPathShown&&drawnPage==Chat)fitPaperRoute();
 if(page==Gazette&&drawnPage!=Gazette&&drawnPage!=Chat)gazette::resetView();
 drawnPage=page;used=0;next=previous=-1;
 if(!direct())shared();
 else{
  if(editing||t5screen::view.keyboard)input();
  else if(tracePage())traceCard();
  else if(page==Library&&notes::open)notes::draw();
  else if(page==Gazette)gazette::draw();
  else if(page==Map)paperMap();
  else{
   header();
   if(page!=Chat&&page!=RolePick)nav();
   switch(page){
   case Home:case Folder:grid();break;
   case Settings:settings();break;
   case Radio:case Display:options();break;
   case Nodes:case Threads:directory();break;
   case Node:nodeCard();break;
   case Library:libraryList();break;
   case Network:connections();break;
   case NetList:wifiList();break;
   case Chat:chat();break;
   case RolePick:role();break;
   default:break;
   }
  }
  if(toast.length()&&millis()-toastAt<3500){
   int w=d.width();d.fillRoundRect(78,6,w-86,60,12,0);
   caption(88,44,w-106,toast,1,true);
  }
 }
 hardware.font.begin(g());
}
void jump(int index){
 if(index<0)return;
 selected=index;if(page==Nodes&&index<int(nodeTotal))focusNode=meshRadio.peers[nodeOrder[index]].id;
 dirty=true;lastInput=millis();
}
bool swipe(char gesture){
 if(shortcuts)return true;
 if(locked||wakeOnly||!direct())return false;
 if(editing||t5screen::view.keyboard)return true;
 if(dirty)return true;
 forgetSsid="";
 if(page==Library&&notes::open)return true;
 if(page==Map){
  if(layers::sheet!=layers::Closed)return true;
  if(scan.mode>=LinkScan::Running&&!scan.overlay)return true;
  if(gm::mode!=gm::Closed&&gm::mode!=gm::Drawing)return true;
  int dx=tall()?180:320,dy=tall()?320:180;
  if(maps.haveCenter)maps.pan(gesture=='l'?dx:gesture=='r'?-dx:0,gesture=='u'?dy:gesture=='d'?-dy:0);
  pinId=0;lastInput=millis();dirty=true;return true;
 }
 if(page==Gazette){lastInput=millis();gazette::key(gesture=='r'||gesture=='d'?KeyLeft:KeyRight);dirty=true;return true;}
 if(page==Chat){if(gesture!='l')uiKey(gesture=='d'?KeyUp:gesture=='u'?KeyDown:KeyBack);return true;}
 if(gesture=='r'&&previous<0&&page!=Home)uiKey(KeyBack);
 else jump(gesture=='l'||gesture=='u'?next:previous);
 return true;
}
bool tap(char gesture,int x,int y){
 if(drawnPage!=page)return true;
 if(direct()&&toast.length()&&millis()-toastAt<3500&&x>=78&&y<72){
  toast="";dirty=true;return true;
 }
 for(int i=0;i<used;i++){
  auto& r=spots[i];if(x<r.x||y<r.y||x>=r.x+r.w||y>=r.y+r.h)continue;
  lastInput=millis();dirty=true;
  if(r.cmd!=ForgetWifi)forgetSsid="";
  switch(r.cmd){
  case PaperStory:case PaperFeeds:case PaperToggle:gazette::tap(r.cmd,r.arg);break;
  case PickGame:if(playMenu){playSel=r.arg;uiKey(Enter);}break;
  case NodeButton:nodeTap(r.arg);break;
  case Atlas:scan.command(r.arg);break;
  case Reader:notes::tap(r.arg);break;
  case Layer:layers::tap(r.arg);break;
  case Group:gm::action(r.arg);break;
  case RefitMap:pinId=0;fitPaperRoute();break;
  case SaveMap:
   if(maps.savePaperView(t("Map","Карта")))notice(t("View saved on SD","Вид сохранён на SD"),ok);
   else notice(t("Could not save view","Не удалось сохранить вид"),bad);
   break;
  case JoinWifi:case ForgetWifi:networkTap(r.arg,r.cmd==ForgetWifi);break;
  case RescanWifi:selected=0;uiKey(Erase);break;
  case MapContact:if(meshRadio.findContact(pinId)){focusNode=pinId;change(Node);}break;
  case MapNetwork:change(Network);selected=1;uiKey(Enter);break;
  case MapLocate:
   pinId=0;
   if(!config.gps)uiKey(KeyGps);
   uiKey(Enter);maps.changeZoom(0);break;
  case Previous:jump(previous);break;
  case Next:jump(next);break;
  case Pick:
   selected=r.arg;
   if(page==Nodes&&selected<int(nodeTotal))focusNode=meshRadio.peers[nodeOrder[selected]].id;
   if(page==Threads&&gesture=='h'&&channels::isChannel(conversations[selected]))uiKey(KeyRight);
   else uiKey(Enter);
   break;
  case ChooseRole:bootPick=false;selected=r.arg;break;
  case AdjustMinus:case AdjustPlus:selected=r.arg;uiKey(r.cmd==AdjustMinus?KeyLeft:KeyRight);break;
  case Reply:replyTo(r.arg);break;
  case Path:
   if(gesture=='h'&&channels::isChannel(recipient)&&replyIndex(r.arg)==r.arg)replyTo(r.arg);
   else if(!openMessagePath(r.arg))notice(t("This node has not shared GPS","Узел пока не передал GPS"),warn);
   break;
  case OpenInput:kbHidden=!kbHidden;break;
  case Place:{
   String& s=editing?edit:composer;unsigned p=r.arg;
   int remaining=x-24;
   while(p<unsigned(r.limit)&&p<s.length()){
    unsigned end=p;int width=fieldAdvance(s,end);
    if(remaining<width/2||s[p]=='\n')break;
    remaining-=width;p=end;
   }
   caret=p==s.length()?-1:int(p);kbHidden=false;break;
  }
  case Cursor:{
   String& s=editing?edit:composer;unsigned p=position(s);
   if(r.arg==-2)p=0;else if(r.arg==2)p=s.length();
   else if(r.arg<0&&p)p=meshmesh::previousCharacter(s.c_str(),p);
   else if(r.arg>0&&p<s.length())nextCp(s,p);
   caret=p==s.length()?-1:int(p);break;
  }
  case Shortcuts:shortcuts=!shortcuts;break;
  case Shortcut:shortcuts=expanded=false;uiKey(r.arg);break;
  case Extra:expanded=!expanded;break;
  case Enter:uiKey(gesture=='h'?KeyHold:Enter);if(page==Chat&&!composer.length()){kbHidden=true;caret=-1;}break;
  default:uiKey(r.cmd);break;
  }
  return true;
 }
 if(page==Map&&!locked&&!editing&&gm::mode!=gm::Closed)gm::point(x,y);
 else if(page==Map&&!locked&&!editing&&layers::sheet==layers::Closed)mapTap(gesture,x,y);
 return shortcuts||direct()||(tall()?y>=405:x>=640||y<30||y>=510);
}
} // namespace paperui
