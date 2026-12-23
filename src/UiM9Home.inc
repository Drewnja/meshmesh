// M9: arranging the home screen, as on a phone. Hold OK on an icon (at home or in a folder): all of them start to
// shake (UiM9Grid.inc) and the held one is taken at once. The arrows carry it and the others make room, OK puts it
// down and takes another, D hides it after a question. Hidden icons keep their places in the menu but do not take part
// here; H lists them, dimmed, after the others, where D brings one back. HOME saves and leaves, BACK returns the taken
// icon or leaves without saving (after a question). Only the "apps" value is written (appsSave); a failed write keeps
// the layout here.
namespace homeedit {
enum Ask:uint8_t{Nothing,Leaving,Standard,Hiding}; // the question over the page
AppMenu plan;             // the layout being edited
char seen[sizeof config.apps]; // config.apps it was read from
String before;            // the layout then, as text
bool active=false;        // plan holds a visit that was neither saved nor given up
bool showAll=false;       // the hidden icons are listed too
Page origin=Home;         // where BACK goes: the home screen or a folder
int scope=-1,parent=0;    // a folder of plan whose apps are shown (-1: the home screen); its row there
int lifted=-1;            // where the taken tile was
Ask ask=Nothing;int leaveBy=KeyBack;
constexpr int Rows=3,TileW=96,TileH=58,Pitch=64,TopY=27;

uint8_t* list(){return scope<0?plan.top:plan.folder[scope].apps;}
bool isFolder(uint8_t e){return e&AppFolder;}
bool& mark(uint8_t e){return isFolder(e)?plan.folder[e&~AppFolder].hidden:plan.hidden[e];}
unsigned appsIn(uint8_t e){unsigned n=0;auto& f=plan.folder[e&~AppFolder];for(uint8_t j=0;j<f.count;j++)n+=!plan.hidden[f.apps[j]];return n;}
bool hidden(uint8_t e){return mark(e)||(isFolder(e)&&!appsIn(e));} // as the home screen: a folder without a shown app is not there
bool fixed(uint8_t e){return !isFolder(e)&&!strcmp(uiApps[e],"settings");}
unsigned tileId(uint8_t e){return isFolder(e)?AppsMax+(e&~AppFolder):e;}
// The tiles on the screen: places in list(), the shown ones first, then the hidden ones when they are listed.
struct View{uint8_t at[AppEntriesMax];int shown=0,n=0;uint8_t entry(int i)const{return list()[at[i]];}};
View view(){
 View v;int all=scope<0?plan.topCount:plan.folder[scope].count;
 for(int i=0;i<all;i++)if(!hidden(list()[i]))v.at[v.n++]=i;
 v.shown=v.n;
 if(showAll)for(int i=0;i<all;i++)if(hidden(list()[i]))v.at[v.n++]=i;
 return v;
}
int total(){return view().n;}
uint8_t current(){View v=view();return v.n?v.entry(constrain(selected,0,v.n-1)):0;}
bool changed(){return appsText(plan)!=before;}
void load(){
 strlcpy(seen,config.apps,sizeof seen);appsParse(seen,plan,false);before=appsText(plan);
 scope=lifted=-1;parent=0;ask=Nothing;showAll=false;active=true;
}
int folderNamed(const AppMenu& m,const String& name){for(uint8_t f=0;f<m.folders;f++)if(name==m.folder[f].name)return f;return -1;}
// The entry e of menu a, where menu b has it: folders are numbered by their order, so by name.
int sameEntry(const AppMenu& a,uint8_t e,const AppMenu& b){
 if(!isFolder(e))return e;int f=folderNamed(b,a.folder[e&~AppFolder].name);return f<0?-1:AppFolder|f;
}
bool select(int entry){View v=view();for(int i=0;i<v.n;i++)if(v.entry(i)==entry){selected=i;return true;}selected=constrain(selected,0,max(0,v.n-1));return false;}
void enter(int folder){parent=selected;scope=folder;selected=0;lifted=-1;}
// Hold OK on the selected tile of the home screen or of a folder.
void open(Page back){
 int inFolder=back==Folder?folderOpen:-1;uint8_t shown[AppEntriesMax];
 int n=appsShown(shown,inFolder),entry=selected<n?shown[max(0,selected)]:-1;
 bool resume=active&&!strcmp(seen,config.apps)&&changed();
 change(HomeEdit);origin=back;appFolder=-1;
#if MM_MOTION
 mo::intent=2; // the same tiles in the same place: a fade, not a slide
#endif
 if(resume){scope=lifted=-1;ask=Nothing;showAll=false;notice(t("Unsaved layout restored","Восстановлена несохранённая раскладка"),info);}else load();
 const AppMenu& menu=appsMenu();
 if(inFolder>=0){int f=sameEntry(menu,uint8_t(AppFolder|inFolder),plan);if(f>=0){select(f);enter(f&~AppFolder);}}
 if(entry>=0&&select(sameEntry(menu,uint8_t(entry),plan)))lifted=selected;
}
// Leaves with nothing to lose: BACK to the page before, HOME to the home screen, another key as if it was pressed there.
void leave(int by){
 ask=Nothing;lifted=-1;active=false;before=appsText(plan);
 if(by!=KeyBack&&by!=KeyHome){uiKey(by);return;}
 const AppMenu& menu=appsMenu();uint8_t shown[AppEntriesMax];Page to=by==KeyHome?Home:origin;int entry=total()?sameEntry(plan,current(),menu):-1;
 if(to==Folder){folderOpen=scope>=0?folderNamed(menu,plan.folder[scope].name):-1;if(folderOpen<0||!appsShown(shown,folderOpen))to=Home;}
 if(to==Home&&scope>=0)entry=sameEntry(plan,uint8_t(AppFolder|scope),menu);
 change(to,true);
 int n=appsShown(shown,to==Folder?folderOpen:-1);selected=constrain(selected,0,max(0,n-1));
 for(int i=0;i<n;i++)if(shown[i]==entry)selected=i;
#if MM_MOTION
 mo::intent=2;
#endif
}
void save(int by){
 bool confirmed=ask==Leaving;ask=Nothing;
 if(!confirmed&&changed()&&strcmp(seen,config.apps)){ask=Leaving;leaveBy=by;return;} // saved elsewhere meanwhile
 if(appsText(plan).length()>=sizeof config.apps){notice(t("Text is too long","Текст слишком длинный"),bad);return;}
 if(!changed()){leave(by);return;}
 if(!appsSave(plan)){notice(t("Not saved: storage error","Не сохранено: ошибка хранилища"),bad);return;}
 strlcpy(seen,config.apps,sizeof seen);
 leave(by);notice(t("Home screen saved","Главный экран сохранён"),ok);
}
void carry(int to){ // the selected tile goes to another shown place, the ones between step aside; hidden ones stay put
 View v=view();if(selected<0||selected>=v.shown||to<0||to>=v.shown)return;
 uint8_t* places=list();uint8_t e=v.entry(selected);
 while(selected<to){places[v.at[selected]]=places[v.at[selected+1]];selected++;}
 while(selected>to){places[v.at[selected]]=places[v.at[selected-1]];selected--;}
 places[v.at[selected]]=e;
}
void step(int k){
 View v=view();int n=lifted>=0?v.shown:v.n,to=selected;if(!n)return;
 if(k==KeyLeft)to--;else if(k==KeyRight)to++;else if(k==KeyUp)to-=tileColumns;else to+=tileColumns;
 if(k==KeyDown&&to>=n&&selected/tileColumns<(n-1)/tileColumns)to=n-1; // a shorter last row
 if(to<0||to>=n)return;
 if(lifted>=0)carry(to);else selected=to;
}
void restore(){ // a hidden tile takes its place among the shown ones again
 uint8_t e=current();mark(e)=false;
 if(hidden(e)){notice(t("No apps in this folder","В папке нет приложений"),warn);return;}
 select(e);
}
void hide(){uint8_t e=current();ask=Nothing;lifted=-1;if(!total()||fixed(e))return;mark(e)=true;selected=constrain(selected,0,max(0,total()-1));}
void listHidden(){
 lifted=-1;showAll=!showAll;View v=view();
 if(showAll&&v.n==v.shown){showAll=false;notice(t("No hidden icons","Скрытых значков нет"),info);return;}
 selected=showAll?v.shown:constrain(selected,0,max(0,v.n-1)); // the first hidden one
}
bool key(int k){
 if(k>='A'&&k<='Z')k+=32;
 if(k==KeyHold)return true; // repeats of the hold that opened this page
 if(ask!=Nothing){
  Ask what=ask;
  if(k==KeyBack)ask=Nothing;
  else if(k==KeyHome&&what!=Leaving){ask=Nothing;save(k);}
  else if(what==Leaving&&k==Enter)save(leaveBy);
  else if(what==Leaving&&k==Erase)leave(leaveBy);
  else if(what==Hiding&&k==Enter)hide();
  else if(what==Standard&&k==Enter){appsParse("",plan,false);scope=lifted=-1;parent=selected=0;showAll=false;ask=Nothing;}
  return true;
 }
 const bool any=total()>0,off=any&&hidden(current());
 switch(k){
 case KeyLeft:case KeyRight:case KeyUp:case KeyDown:step(k);return true;
 case Enter:if(off)restore();else if(any)lifted=lifted<0?selected:-1;return true;
 case 'd':case Erase:
  if(off)restore();
  else if(any&&fixed(current()))notice(t("Settings always stay on the screen","Настройки всегда остаются на экране"),warn);
  else if(any)ask=Hiding;
  return true;
 case 'h':listHidden();return true;
 case 'r':ask=Standard;return true;
 case 'f':if(scope<0&&any&&isFolder(current()))enter(current()&~AppFolder);return true;
 case KeyHome:save(k);return true;
 case KeyBack:
  if(lifted>=0){carry(lifted);lifted=-1;return true;}
  if(scope>=0&&origin!=Folder){int folder=AppFolder|scope;scope=-1;selected=parent;select(folder);return true;}
  break;
 case KeyMsg:case KeyMap:case KeySet:case KeyAt:break;
 case KeyGps:case KeyAdv:return false;
 default:return true;
 }
 if(changed()){ask=Leaving;leaveBy=k;return true;}
 active=false;
 if(k!=KeyBack)return false;
 leave(k);return true;
}

// ---- Drawing
void gridIcon(int cx,int cy,uint16_t c){for(int i=0;i<4;i++)g().fillRoundRect(cx-7+i%2*8,cy-7+i/2*8,6,6,2,i==3?accent:c);}
void eyeOff(int cx,int cy,uint16_t c,uint16_t under){
 auto& d=g();d.drawRoundRect(cx-6,cy-3,13,8,4,c);d.fillCircle(cx,cy+1,1,c);
 for(int k=-1;k<3;k++)d.drawLine(cx-6+k,cy+6,cx+4+k,cy-5,k==0||k==1?c:under);
}
struct Badge{Icon ic;uint16_t hue;String name;};
Badge badgeOf(uint8_t e,const AppTile* tiles){
 if(!isFolder(e))return {tiles[e].ic,tiles[e].hue,tiles[e].name};
 const char* name=plan.folder[e&~AppFolder].name;bool games=!strcmp(name,"games");
 return {games?IcGamepad:IcFolder,games?violet:warn,appsFolderTitle(name)};
}
void drawTile(uint8_t e,const AppTile* tiles,int x,int y,bool focus,bool up){
 auto& d=g();bool off=hidden(e),folder=isFolder(e);
 const Badge face=badgeOf(e,tiles);const Icon ic=face.ic;const uint16_t hue=face.hue;const String& name=face.name;
 int w=TileW,h=TileH;
 if(up){ // its place below, the tile above it
  panel(x,y,w,h,bar,8);d.drawRoundRect(x,y,w,h,8,line);x--;y-=5;w+=2;h++;
 }
 uint16_t fill=focus?cardHi:card;panel(x,y,w,h,fill,8);
 if(focus)ring(x,y,w,h,8);
 int cx=x+w/2,cy=y+21;
 d.fillRoundRect(cx-15,cy-14,30,28,8,off?fill:bg);icon(ic,cx,cy,off?8:9,off?faint:hue,off?fill:bg);
 String rows[2];uint16_t c=off?faint:ink;int room=w-10;
 if(measure(name,bold)<=room)textCenter(cx,y+49,name,c,bold);
 else if(measure(name,small)<=room||wrap(name,rows,2,room,small)<2)textCenter(cx,y+48,fit(name,room,small),c,small);
 else{textCenter(cx,y+44,rows[0],c,small);textCenter(cx,y+53,fit(rows[1],room,small),c,small);}
 if(off)eyeOff(x+w-14,y+11,dim,fill);
 else if(fixed(e))icon(IcLock,x+w-13,y+12,6,faint,fill);
 if(folder)text(x+9,y+15,String(appsIn(e)),off?faint:dim,small);
 if(up){int i=selected,n=view().shown;
  if(i>0)tri(x+8,y+h/2-6,3,4,accent);if(i<n-1)tri(x+w-9,y+h/2-6,1,4,accent);
 }
}
void drawAsk(const AppTile* tiles){
 uint16_t* px=g().getBuffer();for(int i=0;i<320*240;i++)px[i]=motion::half(px[i]);
 constexpr int X=24,Y=72,DW=272,DH=94;
 mo::dialogAt(X,Y,DW,DH,10);
 panel(X,Y,DW,DH,cardHi,10);g().drawRoundRect(X,Y,DW,DH,10,line);
 if(ask==Hiding){
  const Badge face=badgeOf(current(),tiles);String about[2];
  g().fillRoundRect(X+14,Y+14,34,34,8,bg);icon(face.ic,X+31,Y+31,10,face.hue,bg);
  text(X+60,Y+28,fit(t("Hide this icon?","Скрыть этот значок?"),DW-72,bold),ink,bold);text(X+60,Y+44,fit(face.name,DW-72),dim);
  unsigned n=wrap(t("H lists hidden icons, D brings one back.","H покажет скрытые значки, D вернёт значок."),about,2,DW-32);
  for(unsigned i=0;i<n;i++)text(X+16,Y+67+i*15,about[i],dim);
  footer({{"OK",t("Hide","Скрыть")},{"BACK",t("Cancel","Отмена")}});return;
 }
 gridIcon(X+24,Y+26,ink);
 bool leaving=ask==Leaving;int own=0;for(uint8_t f=0;f<plan.folders;f++)own+=strcmp(plan.folder[f].name,"games")!=0;
 text(X+44,Y+30,fit(leaving?t("Save the new layout?","Сохранить новую раскладку?"):t("Standard layout?","Стандартная раскладка?"),DW-56,bold),ink,bold);
 String rows[3];unsigned n=wrap(leaving&&strcmp(seen,config.apps)?t("Layout changed elsewhere. Replace it?","Раскладку изменили на другом устройстве. Заменить её?"):
  leaving?t("The home screen has unsaved changes.","На главном экране есть несохранённые изменения."):
  own?t("Icons return to their places. Your own folders will be removed.","Значки вернутся на свои места. Ваши папки исчезнут."):
  t("Icons return to their places. HOME then saves it.","Значки вернутся на свои места. Затем HOME сохранит."),rows,3,DW-32);
 for(unsigned i=0;i<n;i++)text(X+16,Y+54+i*15,rows[i],dim);
 if(leaving)footer({{"OK",t("Save","Сохранить")},{"DEL",t("Discard","Не сохранять")},{"BACK",t("Keep editing","Продолжить")}});
 else footer({{"OK",t("Reset","Сбросить")},{"BACK",t("Cancel","Отмена")}});
}
void draw(){
 if(!active||(strcmp(seen,config.apps)&&!changed()))load(); // saved elsewhere meanwhile, nothing edited here
 mo::cur.fileDepth=scope>=0;
 const View v=view();int n=v.n,rows=(n+tileColumns-1)/tileColumns;selected=constrain(selected,0,max(0,n-1));
 int first=constrain(selected/tileColumns-1,0,max(0,rows-Rows));
 uint32_t mask=0;for(int i=0;i<n;i++)if(uint8_t e=v.entry(i);!isFolder(e))mask|=1u<<e;
 AppTile tiles[uiAppCount];appTiles(tiles,mask);
 mo::grid::begin(!energy::active);
 for(int pass=0;pass<2;pass++)for(int i=0;i<n;i++){ // the lifted tile last, over the others
  bool focus=i==selected,up=focus&&lifted>=0;if(up!=(pass==1))continue;
  int row=i/tileColumns-first,x=8+i%tileColumns*104,y=TopY+row*Pitch;bool visible=row>=0&&row<Rows;uint8_t e=v.entry(i);
  uint8_t look=(focus?mo::grid::Focused:0)|(hidden(e)?mo::grid::Dimmed:0);
  if(up)mo::grid::put(tileId(e),x-1,y-5,TileW+2,TileH+1,visible,look,true);else mo::grid::put(tileId(e),x,y,TileW,TileH,visible,look);
  if(!visible)continue;
  drawTile(e,tiles,x,y,focus,up);
  if(lifted<0){mo::rowAt(8,y,TileW,TileH);if(focus)focusCard(x,y,TileW,TileH,8);}
 }
 if(!n)textCenter(160,124,t("No apps in this folder","В папке нет приложений"),dim);
 scrollbar(first,Rows,rows,TopY,Rows*Pitch-6);
 if(ask!=Nothing){drawAsk(tiles);return;}
 const String hideText=t("Hide","Скрыть"),done=t("Save","Сохранить"),others=t("Hidden icons","Скрытые");
 const Hint open={"F",t("Open","Открыть")};const bool folder=n&&isFolder(current());
 if(lifted>=0)footer({{"OK",t("Put","Положить")},{"<>",t("Move","Двигать")},{"D",hideText},{"HOME",done},{"BACK",t("Cancel","Отмена")}});
 else if(n&&hidden(current())){Hint back={"D",t("Show","Показать")};if(folder)footer({back,open,{"H",others},{"HOME",done}});else footer({back,{"H",others},{"HOME",done},{"BACK",t("Back","Назад")}});}
 else if(folder)footer({{"OK",t("Take","Взять")},open,{"D",hideText},{"H",others},{"HOME",done}});
 else footer({{"OK",t("Take","Взять")},{"D",hideText},{"H",others},{"HOME",done},{"R",t("Reset","Сброс")}});
}
String menuTitle(){return t("Home screen","Главный экран");}
String title(){return scope>=0?appsFolderTitle(plan.folder[scope].name):changed()?menuTitle()+" *":menuTitle();}
template<class Doc> void status(Doc& d){
 if(total())d["edit_app"]=isFolder(current())?String("{")+plan.folder[current()&~AppFolder].name:String(uiApps[current()]);
 d["edit_lifted"]=lifted>=0;d["edit_hidden"]=total()&&hidden(current());d["edit_changed"]=changed();d["edit_ask"]=int(ask);d["edit_folder"]=scope;d["edit_all"]=showAll;
}
}
