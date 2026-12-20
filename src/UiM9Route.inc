// The route of a message on the M9 (included by UiMapPath.inc, MM_BOARD_M9): a scrollable scheme with every stop of
// the path and the same stops on the map. A stop is shown even when no contact answers to its hash: it is marked
// as unknown or ambiguous and never gets a position it was not given. Dashes mean "not proven": a link with an
// end that is not an identified node.
// Integration: m9RouteDraw() draws the whole route UI (call it when mapPathShown; with m9RouteMapVisible() false
// drawMap() need not run), m9RouteKey(k) takes the keys (false: not ours, pan/zoom/back as usual).
bool routeMap = false;                  // false: the scheme, true: the map
int routeSel = 0, routeFirst = 0;       // the stop in focus and the first row on the screen
constexpr int rtTop = 62, rtPitch = 31, rtRows = 5;
void routeReset() {
  routeMap = false;
  routeSel = 0;
  routeFirst = 0;
}
// Stops that are not identified nodes: unresolved hashes, ambiguous ones and hops without a hash.
int routeUnresolved() {
  int n = 0;
  for(unsigned i = 0; i < mapPath.count; i++) {
    auto& s = mapPath.stop[i];
    if(s.kind != MapPath::Echo && (s.state == MapPath::Unknown || s.state == MapPath::Ambiguous || s.state == MapPath::Hidden)) n++;
  }
  return n;
}
String routeHex(const MapPath::Stop& s) {
  char b[9] = "";
  for(uint8_t i = 0; i < s.hashSize && i < 4; i++) snprintf(b + 2 * i, 3, "%02X", s.hash[i]);
  return String(b);
}
bool routeLinked(const MapPath::Stop& s) { return s.state == MapPath::Contact || s.state == MapPath::Own; }
// The two lines of a row: the name and "role · what is known".
void routeText(const MapPath::Stop& s, String& name, String& sub, uint16_t& color) {
  String role;
  if(s.kind == MapPath::Sender) role = t("Sender", "Отправитель");
  else if(s.kind == MapPath::Receiver) role = t("Receiver", "Получатель");
  else if(s.kind == MapPath::Echo) role = t("Other copy", "Другая копия");
  else if(s.kind == MapPath::Hop) role = t("Hop", "Хоп") + " " + String(s.hop);
  String hex = routeHex(s), status;
  color = dim;
  if(s.kind == MapPath::Gap) {
    name = s.hop ? t("Not recorded: ", "Не сохранено: ") + count(s.hop, "hop", "hops", "хоп", "хопа", "хопов") : t("Hops unknown", "Хопы неизвестны");
    sub = s.hop ? t("Their hashes were not kept", "Хеши этих хопов не сохранены") : t("The path was not recorded", "Путь пакета не записан");
    return;
  }
  if(s.state == MapPath::Own) {
    name = t("You", "Вы");
    status = s.located ? t("GPS position", "позиция GPS") : t("no GPS fix", "нет GPS-фикса");
    color = s.located ? ok : dim;
  } else if(s.state == MapPath::Contact) {
    name = s.name[0] ? String(s.name) : String(t("Contact", "Контакт"));
    status = s.located ? t("on the map", "на карте") : t("no position", "нет позиции");
    color = s.located ? ok : dim;
  } else if(s.state == MapPath::Ambiguous) {
    name = t("Hash ", "Хеш ") + hex;
    status = t("matches ", "совпадений: ") + String(s.matches);
    color = warn;
  } else {
    name = s.name[0] ? String(s.name) : hex.length() ? t("Hash ", "Хеш ") + hex : String(t("Unknown node", "Неизвестный узел"));
    status = t("not in contacts", "нет в контактах");
  }
  if(s.hasSnr) status += " · SNR " + String(s.snr / 4.0f, 1);
  sub = role.length() ? role + " · " + status : status;
}
// The dots of a dashed ring.
void routeDashedRing(int cx, int cy, int r, uint16_t c) {
  for(int a = 0; a < 360; a += 45) {
    arc(cx, cy, r, a, a + 22, c);
    arc(cx, cy, r - 1, a, a + 22, c);
  }
}
// The marker of a stop: as on the map where it has a position, a ring where it has none, dashed where not even the
// node is identified.
void routeMarker(int cx, int cy, const MapPath::Stop& s, uint16_t under) {
  auto& d = g();
  if(s.kind == MapPath::Gap) {
    for(int k = -1; k <= 1; k++) d.fillCircle(cx, cy + k * 5, 1, dim);
    return;
  }
  if(s.state == MapPath::Own) {
    d.fillCircle(cx, cy, 8, ink);
    d.fillCircle(cx, cy, 6, info);
    return;
  }
  uint16_t c = s.kind == MapPath::Echo ? warn : mapRoute;
  if(s.state == MapPath::Contact && s.located) {
    if(s.kind == MapPath::Hop) {
      d.fillCircle(cx, cy, 9, bar);
      d.fillCircle(cx, cy, 8, c);
      textCenter(cx + 1, cy + 4, String(s.hop), bg, small);
    } else {
      d.fillCircle(cx, cy, 5, c);
      d.drawCircle(cx, cy, 8, c);
      d.drawCircle(cx, cy, 9, bar);
    }
  } else if(s.state == MapPath::Contact) {
    d.drawCircle(cx, cy, 8, c);
    d.drawCircle(cx, cy, 7, c);
    if(s.kind == MapPath::Hop) textCenter(cx + 1, cy + 4, String(s.hop), c, small);
  } else {
    uint16_t q = s.state == MapPath::Ambiguous ? warn : dim;
    routeDashedRing(cx, cy, 8, q);
    textCenter(cx + 1, cy + 4, "?", q, small);
  }
  (void)under;
}
// What the header says about the path as a whole.
String routeTitle() {
  if(mapPath.hops) return count(mapPath.hops, "hop", "hops", "хоп", "хопа", "хопов") + t(" via repeaters", " через репитеры");
  if(mapPath.known) return t("Direct, no repeaters", "Напрямую, без репитеров");
  return t("Path not recorded", "Путь не сохранён");
}
String routeDetail() {
  String r;
  auto add = [&](const String& part) {
    if(r.length()) r += " · ";
    r += part;
  };
  if(mapPath.hops) add(String(mapPath.hopsLocated) + "/" + String(mapPath.hops) + t(" on the map", " на карте"));
  else if(!mapPath.located) add(t("no coordinates", "нет координат"));
  if(int u = routeUnresolved()) add(String(u) + t(" unresolved", " не опознано"));
  if(mapPath.signal) add("SNR " + String(mapPath.snr / 4.0f, 1) + " · RSSI " + String(mapPath.rssi));
  if(mapPath.heard > 1) add(count(mapPath.heard, "copy", "copies", "копия", "копии", "копий"));
  return r;
}
void routeFollowSelection() {
  if(routeSel < routeFirst) routeFirst = routeSel;
  if(routeSel >= routeFirst + rtRows) routeFirst = routeSel - rtRows + 1;
  routeFirst = max(0, min(routeFirst, int(mapPath.count) - rtRows));
}
void routeScheme() {
  auto& d = g();
  int n = mapPath.count;
  d.fillRect(0, 21, 320, 199, bg);
  panel(8, 24, 304, 34, card, 8);
  String route = mapPath.route == ChatMessage::RouteDirect ? String(t("Direct", "Прямой")) : mapPath.route == ChatMessage::RouteFlood ? String(t("Flood", "Флуд")) : String();
  int pill = route.length() ? measure(route, small) + 12 : 0;
  text(16, 39, fit(routeTitle(), 292 - pill - (pill ? 6 : 0), bold), ink, bold);
  text(16, 52, fit(routeDetail(), 292, small), dim, small);
  if(pill) {
    d.fillRoundRect(304 - pill, 28, pill, 14, 7, line);
    textCenter(304 - pill / 2, 38, route, ink, small);
  }
  routeFollowSelection();
  for(int i = routeFirst; i < n && i < routeFirst + rtRows; i++) listRow(rtTop + (i - routeFirst) * rtPitch, rtPitch - 2, i == routeSel);
  // The links first, so that the markers sit on them: solid between identified nodes, dashed otherwise.
  for(int i = routeFirst; i < n && i < routeFirst + rtRows; i++) {
    if(i + 1 >= n) break;
    auto &a = mapPath.stop[i], &b = mapPath.stop[i + 1];
    if(a.kind == MapPath::Echo || b.kind == MapPath::Echo) continue;
    bool solid = routeLinked(a) && routeLinked(b);
    int y0 = rtTop + (i - routeFirst) * rtPitch + 14 + 9, y1 = y0 + rtPitch - 18;
    for(int y = y0; y < y1; y++) {
      if(y > 218) break;
      if(solid || (y - y0) % 6 < 3) {
        d.drawFastHLine(26, y, 2, mapRoute);
      }
    }
  }
  for(int i = routeFirst; i < n && i < routeFirst + rtRows; i++) {
    auto& s = mapPath.stop[i];
    int y = rtTop + (i - routeFirst) * rtPitch;
    bool focus = i == routeSel;
    uint16_t rowBg = focus ? cardHi : bg;
    routeMarker(27, y + 13, s, rowBg);
    String name, sub;
    uint16_t color;
    routeText(s, name, sub, color);
    String hex = s.kind == MapPath::Gap || s.state == MapPath::Own ? String() : "#" + routeHex(s);
    int hw = hex.length() > 1 ? measure(hex, small) + 6 : 0;
    int right = s.located ? 290 : 304;
    text(46, y + 12, fit(name, right - 46 - hw, s.kind == MapPath::Gap ? body : bold), s.kind == MapPath::Gap ? dim : ink, s.kind == MapPath::Gap ? body : bold);
    if(hw) textRight(right - 2, y + 11, hex, faint, small);
    text(46, y + 24, fit(sub, 252, small), color, small);
    if(s.located) icon(IcPin, 302, y + 13, 6, ok, rowBg);
  }
  scrollbar(routeFirst, rtRows, n, rtTop, rtPitch * rtRows - 2);
  if(mapPath.located) footer({{"^v", t("Hop", "Хоп")}, {"OK", t("Map", "Карта")}, {"BACK", t("Back", "Назад")}});
  else footer({{"^v", t("Hop", "Хоп")}, {"BACK", t("Back", "Назад")}});
}
// The card of the stop in focus over the map, the attribution and the footer.
void routeMapOverlay() {
  auto& d = g();
  if(routeSel >= 0 && routeSel < mapPath.count) {
    auto& s = mapPath.stop[routeSel];
    panel(6, 166, 308, 28, cardHi, 7);
    d.drawRoundRect(6, 166, 308, 28, 7, line);
    routeMarker(24, 180, s, cardHi);
    String name, sub;
    uint16_t color;
    routeText(s, name, sub, color);
    text(42, 178, fit(name, 230, bold), ink, bold);
    text(42, 189, fit(sub, 230, small), color, small);
    int at = 0, of = 0;
    for(int i = 0; i < mapPath.count; i++)
      if(mapPath.stop[i].located) {
        of++;
        if(i <= routeSel) at++;
      }
    if(s.located) textRight(308, 178, String(at) + "/" + String(of), dim, small);
  }
  d.fillRoundRect(4, 203, 82, 12, 3, bar);
  text(8, 212, "© OpenStreetMap", dim, small);
  footer({{"OK", t("Scheme", "Схема")}, {"N/P", t("Hop", "Хоп")}, {"F", t("Whole route", "Весь путь")}, {"I/O", t("Zoom", "Масштаб")}});
}
bool m9RouteMapVisible() { return mapPathShown && routeMap; }
void m9RouteDraw() {
  if(!mapPathShown) return;
  if(routeSel >= mapPath.count) routeSel = max(0, int(mapPath.count) - 1);
  if(routeMap) routeMapOverlay();
  else routeScheme();
}
// Focus the next (dir > 0) or previous located stop and centre the map on it.
void routeStep(int dir) {
  int n = mapPath.count;
  for(int k = 1; k <= n; k++) {
    int i = ((routeSel + dir * k) % n + n) % n;
    if(!mapPath.stop[i].located) continue;
    routeSel = i;
    maps.follow = false;
    maps.center(mapPath.stop[i].lat, mapPath.stop[i].lon);
    return;
  }
}
bool m9RouteKey(int k) {
  if(!mapPathShown) return false;
  if(k >= 'A' && k <= 'Z') k += 32;
  int n = mapPath.count;
  if(!routeMap) {
    if(k == KeyUp || k == KeyDown) {
      if(n) routeSel = (routeSel + n + (k == KeyDown ? 1 : -1)) % n;
      dirty = true;
      return true;
    }
    if(k == Enter) {
      if(!mapPath.located) notice(t("No coordinates for the map", "Нет координат для карты"), warn);
      else {
        if(routeSel < n && !mapPath.stop[routeSel].located) routeStep(1);
        routeMap = true;
        mapPathFit();
      }
      dirty = true;
      return true;
    }
    // The map is not on the screen: its pan and zoom keys do nothing.
    return k == KeyLeft || k == KeyRight || k == '+' || k == '=' || k == '-' || k == '_' || k == 'i' || k == 'o';
  }
  if(k == Enter) {
    routeMap = false;
    dirty = true;
    return true;
  }
  if(k == 'n' || k == 'p') {
    routeStep(k == 'n' ? 1 : -1);
    dirty = true;
    return true;
  }
  if(k == 'f') {
    mapPathFit();
    dirty = true;
    return true;
  }
  return false;
}
