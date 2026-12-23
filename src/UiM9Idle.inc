// The periodic tick still evaluates live values every second. If nothing
// visible changed, skip canvas fill, font rasterization and the PSRAM diff.
// Used only for quiet launcher pages and a non-animated lock screen.
namespace idleDisplay {
uint32_t drawn=0,skipped=0,checked=0;
uint64_t previous=0;
bool valid=false;
struct Snapshot {
 uint64_t value=14695981039346656037ULL;
 void bytes(const void* ptr,size_t n){
  auto p=static_cast<const uint8_t*>(ptr);
  while(n--){value^=*p++;value*=1099511628211ULL;}
 }
 template<class T> void add(const T& field){bytes(&field,sizeof field);}
 void label(const String& s){bytes(s.c_str(),s.length()+1);}
};
void menu(Snapshot& s){
 uint8_t order[AppEntriesMax];
 int shown=page==Home?appsShown(order):appsShown(order,folderOpen);
 int first=max(0,selected/tileColumns-1)*tileColumns;
 int end=min(shown,first+2*int(tileColumns));
 uint32_t mask=0;
 // Folder headers sum badges for all their children.
 for(int i=page==Folder?0:first;i<(page==Folder?shown:end);i++){
  if(order[i]&AppFolder){
   uint8_t ids[AppEntriesMax];unsigned n=appsShown(ids,order[i]&~AppFolder);
   for(unsigned j=0;j<n;j++)mask|=1u<<ids[j];
  }else mask|=1u<<order[i];
 }
 AppTile tiles[uiAppCount];appTiles(tiles,mask);
 s.add(config.apps);s.add(folderOpen);s.add(selected);
 s.add(config.name);s.add(config.frequency);s.add(config.sf);s.add(config.bandwidth);s.add(config.cr);
 s.add(meshRadio.radioError);s.add(meshRadio.txCount);s.add(meshRadio.rxCount);
 auto put=[&](const AppTile& t){s.add(t.ic);s.add(t.hue);s.add(t.badge);s.label(t.name);s.label(t.detail);};
 for(int i=0;i<shown;i++){
  if(i<first||i>=end){if(page==Folder)s.add(tiles[order[i]].badge);continue;}
  if(order[i]&AppFolder)put(folderTile(order[i]&~AppFolder,tiles));else put(tiles[order[i]]); // read in place, no copies
 }
}
bool unchanged(uint32_t now){
 checked=now;
 if(!uiPanelIdle()||powerOffPending()||farewell||editing||layoutHelp||toast.length()||
    (!locked&&page!=Home&&page!=Folder)||
    (locked&&(lockGame()||(creature.alive()&&creature.s.stage!=pet::Egg)))){
  valid=false;return false;
 }
 Snapshot s;
 s.add(page);s.add(locked);s.label(title());s.label(clockText());
 auto mv=hardware.batteryMv;
 s.add(mv>4250);s.add(mv!=0);s.add(config.batteryVolts);
 if(config.batteryVolts)s.label(String(mv/1000.f,2));else s.add(batteryPercent(mv));
 s.add(meshRadio.ready);s.add(meshRadio.busy());s.add(snrLevel(meshRadio.lastSnr));
 s.add(meshRadio.lastRxAt&&now-meshRadio.lastRxAt<600000);
 s.add(config.sound);s.add(energy::active);
 s.add(config.gps);s.add(hardware.gpsFix());s.add(hardware.clockConflict);
 s.add(portalActive());s.add(internet.state);s.add(internet.online());s.add(bleActive());
 s.add(unreadTotal());
 if(locked){s.label(dateText());s.add(config.lockDetails);s.add(config.role);s.add(meshRadio.rxCount);}
 else menu(s);
 bool same=valid&&previous==s.value;
 previous=s.value;valid=true;
 if(same)skipped++;
 return same;
}
}
