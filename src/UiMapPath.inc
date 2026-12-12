// Adapted from BasOnTech/meshcore-murmur-firmware aae6719, src/ui/UiMap.inc (MIT).
// Copyright (c) 2026 IKrasnodymov and MeshMesh contributors. See LICENSE.
// MAP opens the bottom message. Touch opens the tapped bubble.
const uint16_t mapRoute=rgb(0xff60cf);
struct MapPath {
  enum Kind : uint8_t { Sender,
                        Hop,
                        Receiver,
                        Echo };
  struct Stop {
    float lat = 0, lon = 0;
    bool located = false, self = false;
    Kind kind = Hop;
    uint8_t hop = 0;
  } stop[2 + sizeof(ChatMessage::path) + 4];
  uint8_t count = 0, hops = 0, hopsLocated = 0;
  uint8_t located = 0; // stops on the map other than this node
} mapPath;
// The one repeater or room among the contacts whose key starts with this hash; nullptr: none or several.
const Peer* repeaterByHash(const uint8_t* hash, uint8_t size) {
  if(!size || size>3) return nullptr;
  const Peer* found = nullptr;
  for(unsigned i = 0; i < meshRadio.peerCount; i++) {
    const Peer& p = meshRadio.peers[i];
    if((p.type != 2 && p.type != 3) || memcmp(p.publicKey, hash, size)) continue;
    if(found) return nullptr;
    found = &p;
  }
  return found;
}
// A channel post carries only a name: the one contact of that name, if there is exactly one.
const Peer* contactNamed(const char* name) {
  const Peer* found = nullptr;
  for(unsigned i = 0; name[0] && i < meshRadio.peerCount; i++) {
    if(strcmp(meshRadio.peers[i].name, name)) continue;
    if(found) return nullptr;
    found = &meshRadio.peers[i];
  }
  return found;
}
void mapPathAdd(MapPath::Kind kind, const Peer* p, uint8_t hop = 0, bool self = false) {
  if(mapPath.count >= sizeof(mapPath.stop) / sizeof(mapPath.stop[0])) return;
  auto& s = mapPath.stop[mapPath.count++];
  s = MapPath::Stop();
  s.kind = kind;
  s.hop = hop;
  s.self = self;
  if(self && hardware.gpsFix()) {
    s.lat = hardware.gps.location.lat();
    s.lon = hardware.gps.location.lng();
    s.located = true;
  } else if(p && p->position) {
    s.lat = p->latitude;
    s.lon = p->longitude;
    s.located = true;
  }
  if(!isfinite(s.lat)||!isfinite(s.lon)||fabs(s.lat)>85.05112878||fabs(s.lon)>180) s.located=false;
  if(s.located && !self) mapPath.located++;
}
// Fills mapPath from a message of chat `chat`; the number of stops on the map other than this node.
int mapPathBuild(const ChatMessage& m, uint64_t chat) {
  mapPath = MapPath();
  bool channel = channels::isChannel(chat);
  const Peer* other = channel ? (m.outgoing ? nullptr : contactNamed(m.name)) : meshRadio.findContact(m.outgoing ? chat : m.source);
  if(m.outgoing) mapPathAdd(MapPath::Sender, nullptr, 0, true);
  else mapPathAdd(MapPath::Sender, other);
  uint8_t size = (m.pathLen >> 6) + 1, hops = m.pathLen == 255 ? 0 : m.pathLen & 63;
  mapPath.hops = m.hops==255 ? hops : max(hops,m.hops);
  for(uint8_t k = 0; k < hops && (k + 1) * size <= sizeof(m.path); k++) {
    const Peer* p = repeaterByHash(m.path + k * size, size);
    mapPathAdd(MapPath::Hop, p, k + 1);
    if(mapPath.stop[mapPath.count-1].located) mapPath.hopsLocated++;
  }
  if(!m.outgoing) mapPathAdd(MapPath::Receiver, nullptr, 0, true);
  else if(!channel) mapPathAdd(MapPath::Receiver, other);
  for(uint8_t k = 0; k < m.echoes && k < 4; k++) mapPathAdd(MapPath::Echo, repeaterByHash(m.echo[k].hash, m.echo[k].size));
  return mapPath.located;
}
double mercatorY(double lat) {
  double r = lat * M_PI / 180;
  return (1 - log(tan(r) + 1 / cos(r)) / M_PI) / 2; // 0 at the top of the world, 1 at the bottom
}
// Picks the closest zoom that shows all the path's stops and places them in the map area below the HUD chips
// (rows 85-205: the chips reach row 78, the scale bar starts at 196 on the right).
void mapPathFit() {
  double lat0 = 90, lat1 = -90, lon0 = 180, lon1 = -180;
  unsigned n = 0;
  for(unsigned i = 0; i < mapPath.count; i++) {
    auto& s = mapPath.stop[i];
    if(!s.located) continue;
    lat0 = min(lat0, double(s.lat));
    lat1 = max(lat1, double(s.lat));
    lon0 = min(lon0, double(s.lon));
    lon1 = max(lon1, double(s.lon));
    n++;
  }
  if(!n) return;
  maps.follow = false;
  double y0 = mercatorY(lat1), y1 = mercatorY(lat0), ym = (y0 + y1) / 2;
  maps.center(atan(sinh(M_PI * (1 - 2 * ym))) * 180 / M_PI, (lon0 + lon1) / 2);
  double w = (lon1 - lon0) / 360 * 256, h = (y1 - y0) * 256;
  int z = 15;
  while(z > Maps::MinZoom && (w * (1UL << z) > 270 || h * (1UL << z) > 110)) z--;
  maps.changeZoom(z - maps.zoom);
  maps.pan(0, -25); // the view's centre (row 120) 25 px north of the stops' centre: they sit at row 145
}
// Clips the segment to the map area (Liang-Barsky); false: none of it is there.
bool clipToMap(double& x0, double& y0, double& x1, double& y1) {
  double t0 = 0, t1 = 1, dx = x1 - x0, dy = y1 - y0;
  double p[4] = {-dx, dx, -dy, dy}, q[4] = {x0 - 1, 318 - x0, y0 - 22, 218 - y0};
  for(int i = 0; i < 4; i++) {
    if(p[i] == 0) {
      if(q[i] < 0) return false;
      continue;
    }
    double r = q[i] / p[i];
    if(p[i] < 0) t0 = max(t0, r);
    else t1 = min(t1, r);
    if(t0 > t1) return false;
  }
  x1 = x0 + t1 * dx;
  y1 = y0 + t1 * dy;
  x0 += t0 * dx;
  y0 += t0 * dy;
  return true;
}
// A 2 px line in mapRoute on a dark 4 px edge; dashed: 6 px drawn, 4 px left out.
void pathSegment(double x0, double y0, double x1, double y1, bool dashed) {
  if(!clipToMap(x0, y0, x1, y1)) return;
  auto& d = g();
  double len = max(1.0, hypot(x1 - x0, y1 - y0)), ux = (x1 - x0) / len, uy = (y1 - y0) / len;
  for(int pass = 0; pass < 2; pass++)
    for(double a = 0; a < len; a += dashed ? 10 : len) {
      double b = dashed ? min(len, a + 6) : len;
      int ax = lround(x0 + ux * a), ay = lround(y0 + uy * a), bx = lround(x0 + ux * b), by = lround(y0 + uy * b);
      for(int ox = pass ? 0 : -1; ox <= (pass ? 1 : 2); ox++)
        for(int oy = pass ? 0 : -1; oy <= (pass ? 1 : 2); oy++) d.drawLine(ax + ox, ay + oy, bx + ox, by + oy, pass ? mapRoute : bar);
    }
}
void drawMapPathLines() {
  double scale = 256.0 * (1UL << maps.zoom), cy = mercatorY(maps.latitude);
  int prev = -1;
  for(unsigned i = 0; i < mapPath.count; i++) {
    auto& s = mapPath.stop[i];
    if(s.kind == MapPath::Echo || !s.located) continue;
    if(prev >= 0) {
      auto& p = mapPath.stop[prev];
      pathSegment(160 + (p.lon - maps.longitude) / 360 * scale, 120 + (mercatorY(p.lat) - cy) * scale,
                  160 + (s.lon - maps.longitude) / 360 * scale, 120 + (mercatorY(s.lat) - cy) * scale, int(i) - prev > 1 || (s.kind==MapPath::Receiver && i<=mapPath.hops));
    }
    prev = i;
  }
}
// The stops over the node dots: numbered repeaters, a ring on the other end, rings on the repeaters of other copies.
void drawMapPathStops() {
  auto& d = g();
  double scale = 256.0 * (1UL << maps.zoom), cy = mercatorY(maps.latitude);
  for(int pass = 0; pass < 2; pass++) // the loose rings first: the chain stays on top
    for(unsigned i = 0; i < mapPath.count; i++) {
      auto& s = mapPath.stop[i];
      if(!s.located || (s.kind == MapPath::Echo) != !pass) continue;
      double fx = 160 + (s.lon - maps.longitude) / 360 * scale, fy = 120 + (mercatorY(s.lat) - cy) * scale;
      if(fx < 6 || fx >= 314 || fy < 26 || fy >= 216) continue;
      int x = int(fx), y = int(fy);
      if(s.self) {
        d.fillCircle(x,y,7,ink);d.fillCircle(x,y,5,info);
      } else if(s.kind == MapPath::Echo) {
        d.drawCircle(x, y, 6, warn);
        d.drawCircle(x, y, 7, warn);
      } else if(s.kind == MapPath::Hop) {
        d.fillCircle(x, y, 8, bar);
        d.fillCircle(x, y, 7, mapRoute);
        textCenter(x + 1, y + 4, String(s.hop), bg, small);
      } else {
        d.drawCircle(x, y, 6, mapRoute);
        d.drawCircle(x, y, 7, mapRoute);
        d.drawCircle(x, y, 8, bar);
      }
    }
}
void mapStatus(JsonDocument& d) {
  if(!mapPathShown) return;
  JsonObject o = d["map_path"].to<JsonObject>();
  o["stops"] = mapPath.count;
  o["located"] = mapPath.located;
  o["hops"] = mapPath.hops;
  o["hops_located"] = mapPath.hopsLocated;
}

bool openMessagePath(int offset) {
  for(int i=int(meshRadio.historyCount)-1;i>=0;i--){
    const auto& m=meshRadio.history[i];
    if(!belongs(m,recipient)||offset-->0) continue;
    if(!mapPathBuild(m,recipient)) return false;
    mapChatOffset=chatOffset;
    change(Map);
    mapPathShown=true;
    mapPathFit();
    return true;
  }
  return false;
}
