// The reference service returns totalCells. Do not advance the SD cursor on HTML,
// proxy errors, malformed replies, or an explicit application-level failure.
bool coverageAccepted(const uint8_t* bytes,size_t size){
 StaticJsonDocument<256> filter;
 for(auto key:{"ok","success","error","totalCells"})filter[key]=true;
 StaticJsonDocument<768> doc;
 if(deserializeJson(doc,bytes,size,DeserializationOption::Filter(filter))||!doc.is<JsonObject>()||!doc["error"].isNull())return false;
 bool accepted=doc["totalCells"].is<uint32_t>();
 for(auto key:{"ok","success"}){
  if(!doc.containsKey(key))continue;
  if(!doc[key].is<bool>()||!doc[key].as<bool>())return false;
  accepted=true;
 }
 return accepted;
}
