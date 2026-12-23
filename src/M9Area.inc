// Worker jobs own the geometry and raster buffers until result()/release().
// The main loop is the only SD writer. A region enters the library only
// after its last tile was successfully renamed.
bool Maps::setStyle(Style next,uint32_t id){
 if(next==Region&&!id)return false;
 if(next==style&&(next!=Region||regionId==id))return true;
 if(working()||output||cacheOut||terrainBusy||(!internet.idle()&&internet.online()))return false;
 if(next>=Yandex&&next<=Transit&&!internet.hasYandex)return false;
 // One NVS entry per explicit change, independent of the delayed camera save.
 Preferences p;
 if(!p.begin("mm-map",false))return false;
 uint64_t layer=(uint64_t(next==Region?id:0)<<8)|uint8_t(next);
 bool stored=p.putULong64("layer",layer)==sizeof layer;
 p.end();
 if(!stored)return false;
 regionId=next==Region?id:0;
 style=next;internet.style=unsigned(next);
 invalidate();for(auto& f:failed)f={};dirty=true;error="";
 return true;
}
bool Maps::download(const M9Area& box){
 if(!available||output||cacheOut||working()||terrainBusy||
    !box.count||box.count>400||!internet.idle())return false;
 checkOsm=!isYandex();
 areaRetries=0;retryTileAt=millis();
 area=box;areaZ=box.first;areaX=floor(box.west*(1<<areaZ));areaY=floor(box.north*(1<<areaZ));
 completed=0;error="";stage=Render;dirty=true;return true;
}
void Maps::endRegion(Stage state){
 checking.close();m9vector::clear();stage=state;dirty=true;
}
bool Maps::regionTick(){
 if(cacheOut||!internet.idle())return true;
 if(stage==Cancel){endRegion(Idle);return true;}
 if(stage==Writing){
  if(!stored){error="SD write";endRegion(Failed);return true;}
  areaRetries=0;retryTileAt=millis();
  ++completed;dirty=true;
  if(completed==area.count){
    StaticJsonDocument<768> d;
    double lat=M9Area::lat((area.north+area.south)/2),lon=M9Area::lon((area.west+area.east)/2);
    String label=String(isYandex()?(style==Driving?"Yandex Auto z":style==Transit?"Yandex Transit z":"Yandex z"):"OSM z")+String(area.first)+"–"+String(area.last)+" · "+String(lat,4)+", "+String(lon,4);
    d["version"]=1;d["name"]=label;d["latitude"]=lat;d["longitude"]=lon;
    d["default_zoom"]=area.first;d["tiles"]=completed;if(isYandex())d["ya_style"]=unsigned(style);else if(!checkOsm)d["vector_id"]=writingId;
    d["attribution"]=isYandex()?"© Яндекс":"© OpenStreetMap contributors";
    auto zooms=d.createNestedArray("zooms");for(int z=area.first;z<=area.last;z++)zooms.add(z);
    auto b=d.createNestedArray("bounds");b.add(M9Area::lat(area.south));b.add(M9Area::lon(area.west));
    b.add(M9Area::lat(area.north));b.add(M9Area::lon(area.east));
    String value;serializeJson(d,value);
    if(d.overflowed()||!storeCatalog(catalogName(label,lat,lon,area.first),value)){
      error="SD catalog";endRegion(Failed);
    }else{
      catalogScan.close();offlineCount=0;catalogScan=SD.open("/meshmesh/maps/areas");
      endRegion(Finished);
      if(!isYandex()&&(!checkOsm||style==Region)&&!setStyle(checkOsm?Standard:Region,writingId))error="Map layer";
      invalidate();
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
 if(stage==Render&&(checkOsm||isYandex())){
  if(int32_t(millis()-retryTileAt)<0)return true;
  // Check a cached tile in batches before counting it toward a complete area.
  if(!checking){
   if(checkOsm)checking=openTile(areaZ,areaX,areaY);
   else{String saved=yaSaved(style,areaZ,areaX,areaY);if(saved.length())checking=SD.open(saved);}
   uint8_t h[24];
   if(checking&&checking.read(h,24)==24&&!memcmp(h,"MMT1",4)&&h[4]==areaZ&&
      u32(h+8)==unsigned(areaX)&&u32(h+12)==unsigned(areaY)&&u32(h+16)>0&&
      u32(h+16)<=Pixels*4&&u32(h+16)%4==0&&checking.size()==24+u32(h+16)){
    checkCrc=0xffffffff;checkExpected=u32(h+20);checkPixels=0;
   }else checking.close();
  }
  if(checking){
   uint8_t small[512];
   uint8_t* data=tileBuffer()?sdBuffer:small;
   size_t n=min<size_t>(sdBuffer?4096:sizeof(small),checking.size()-checking.position());
   bool valid=n&&checking.read(data,n)==n;
   for(size_t i=0;valid&&i<n;i+=4){
    unsigned run=data[i]|unsigned(data[i+1])<<8;
    valid=run&&(checkPixels+=run)<=Pixels;
   }
   if(valid)checkCrc=mapCrc(checkCrc,data,n);
   if(valid&&checking.position()<checking.size())return true;
   checking.close();
   if(valid&&checkPixels==Pixels&&(checkCrc^0xffffffff)==checkExpected){
    stored=true;stage=Writing;return true;
   }
  }
  if(!internet.online()){error="Wi-Fi";endRegion(Failed);return true;}
  if(checkOsm){
   // A partial raster view cannot represent the whole area. Start a separate
   // vector render from tile zero without modifying any cached raster tiles.
   checkOsm=false;completed=0;areaZ=area.first;
   areaX=floor(area.west*(1<<areaZ));areaY=floor(area.north*(1<<areaZ));
   writingId=esp_random();
   if(!writingId||SD.exists(vectorRoot(writingId))){
    error="SD directory";endRegion(Failed);return true;
   }
   SD.mkdir("/meshmesh/maps/osm");
   if(!internet.queryVector(m9vector::query(M9Area::lat(area.south),M9Area::lon(area.west),
       M9Area::lat(area.north),M9Area::lon(area.east),area.last))){
    error=internet.idle()?String("Overpass unavailable"):internet.error;endRegion(Failed);return true;
   }
   stage=Query;dirty=true;return true;
  }
  if(!internet.fetchTile(areaZ,areaX,areaY)){
   error=internet.idle()?String(internet.online()?"Tile unavailable":"Wi-Fi"):internet.error;endRegion(Failed);
  }
  return true;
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
