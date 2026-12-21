// Worker jobs own the geometry and raster buffers until result()/release().
// The main loop is the only SD writer. A region enters the library only
// after its last tile was successfully renamed.
bool Maps::setStyle(Style next){
 if(next>=Yandex&&next<=Transit&&!internet.online()){error="Wi-Fi";return false;}
 if(next==style)return true;
 if(working()||output||cacheOut||terrainBusy||(!internet.idle()&&internet.online()))return false;
 if(next>=Yandex&&next<=Transit&&!internet.hasYandex)return false;
 style=next;internet.style=unsigned(next);
 invalidate();for(auto& f:failed)f={};dirty=true;error="";
 return true;
}
bool Maps::download(const M9Area& box){
 if(!available||!internet.online()||output||cacheOut||working()||terrainBusy||
    !box.count||box.count>400||!internet.idle()||internet.backingOff())return false;
 // Independent staging directory. A failed request never replaces live tiles.
 writingId=esp_random();
 if(!writingId||SD.exists(vectorRoot(writingId)))return false;
 SD.mkdir("/meshmesh/maps/osm");
 if(!internet.queryVector(m9vector::query(M9Area::lat(box.south),M9Area::lon(box.west),
       M9Area::lat(box.north),M9Area::lon(box.east),box.last)))return false;
 area=box;areaZ=box.first;areaX=floor(box.west*(1<<areaZ));areaY=floor(box.north*(1<<areaZ));
 completed=0;error="";stage=Query;dirty=true;return true;
}
void Maps::endRegion(Stage state){
 m9vector::clear();stage=state;dirty=true;
}
bool Maps::regionTick(){
 if(cacheOut||!internet.idle())return true;
 if(stage==Cancel){endRegion(Idle);return true;}
 if(stage==Writing){
  if(!stored){error="SD write";endRegion(Failed);return true;}
  ++completed;dirty=true;
  if(completed==area.count){
    StaticJsonDocument<768> d;
    double lat=M9Area::lat((area.north+area.south)/2),lon=M9Area::lon((area.west+area.east)/2);
    String label="OSM z"+String(area.first)+"–"+String(area.last)+" · "+String(lat,4)+", "+String(lon,4);
    d["version"]=1;d["name"]=label;d["latitude"]=lat;d["longitude"]=lon;
    d["default_zoom"]=area.first;d["tiles"]=completed;d["vector_id"]=writingId;
    d["attribution"]="© OpenStreetMap contributors";
    auto zooms=d.createNestedArray("zooms");for(int z=area.first;z<=area.last;z++)zooms.add(z);
    auto b=d.createNestedArray("bounds");b.add(M9Area::lat(area.south));b.add(M9Area::lon(area.west));
    b.add(M9Area::lat(area.north));b.add(M9Area::lon(area.east));
    String value;serializeJson(d,value);
    if(d.overflowed()||!storeCatalog(catalogName(label,lat,lon,area.first),value)){
      error="SD catalog";endRegion(Failed);
    }else{
      catalogScan.close();offlineCount=0;catalogScan=SD.open("/meshmesh/maps/areas");
      regionId=writingId;endRegion(Finished);setStyle(Region);invalidate();
      title=label;tileCount=completed;readBounds(d.as<JsonVariantConst>());
    }
    return true;
  }
  int scale=1<<areaZ;
  if(++areaX>=ceil(area.east*scale)){
    if(++areaY>=ceil(area.south*scale)){++areaZ;scale*=2;areaY=floor(area.north*scale);}
    areaX=floor(area.west*scale);
  }
  stage=Render;
 }
 if(stage==Render&&!completed&&!SD.exists(vectorRoot(writingId))&&!SD.mkdir(vectorRoot(writingId))){
  error="SD directory";endRegion(Failed);return true;
 }
 if(stage==Render&&!output)internet.renderVector(areaZ,areaX,areaY);
 return true;
}

// Index at most one library entry per loop. Ignore unfinished staging folders.
void Maps::scanOffline(){
 File f=catalogScan.openNextFile();
 if(!f||offlineCount>=24){catalogScan.close();return;}
 if(!String(f.name()).endsWith(".json")||f.size()>2048)return;
 StaticJsonDocument<2048> doc;
 if(deserializeJson(doc,f))return;
 uint32_t id=doc["vector_id"]|0u;
 auto b=doc["bounds"].as<JsonArrayConst>();
 auto z=doc["zooms"].as<JsonArrayConst>();
 if(!id||b.size()!=4||!z.size())return;
 int first=z[0]|0,last=z[z.size()-1]|0;
 if(first<10||last>18||first>last)return;
 offline[offlineCount++]={id,px(b[1],0)/256,py(b[2],0)/256,px(b[3],0)/256,py(b[0],0)/256,first,last};
 if(!internet.online()&&style!=Region){
  for(auto& t:tiles)if(t.missing)t.z=-1;
  dirty=true;
 }
}
