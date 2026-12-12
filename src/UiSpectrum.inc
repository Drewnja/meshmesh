// Spectrum analyser (included by Ui.cpp): the latest sweep with peak hold, a cursor, the mesh channel and a waterfall.
// apps/Spectrum.cpp sweeps while this page is shown; the mesh receives nothing meanwhile.
bool specWaterfall=true;
int specCursor = spectrum::Cols / 2;
constexpr int SpecX = 32, SpecTop = 40, SpecH = 96, SpecBase = SpecTop + SpecH, SpecFall = 152, SpecFallRows = 66;
constexpr int SpecMin = -130, SpecMax = -30; // the plot's dBm range
int specY(int dbm) { return SpecBase - (constrain(dbm, SpecMin, SpecMax) - SpecMin) * SpecH / (SpecMax - SpecMin); }
float specFreq(int col) { return spectrum::startMHz() + (spectrum::stopMHz() - spectrum::startMHz()) * col / (spectrum::Cols - 1); }
int specCol(float mhz) { return int(lroundf((mhz - spectrum::startMHz()) / (spectrum::stopMHz() - spectrum::startMHz()) * (spectrum::Cols - 1))); }
String specMHz(float f) { return String(f, spectrum::preset() == spectrum::Full ? 0 : 3); }
// Waterfall colours: the page for the floor, then the accent, warn and bad roles as a signal rises.
uint16_t specHeat(int dbm) {
#if defined(MM_BOARD_T5)
 int v=255-constrain((dbm+115)*255/65,0,255);return uint16_t((v>>3)<<11|(v>>2)<<5|(v>>3));
#else
 return mix(0x101a24,0x33e8c1,constrain((dbm+115)/65.f,0.f,1.f));
#endif
}
void drawSpectrum() {
  auto& d = g();
  using spectrum::Cols;
  // The grid: every 20 dB.
  for(int db = -120; db <= -40; db += 20) {
    d.drawFastHLine(SpecX, specY(db), Cols, faint);
    textRight(SpecX - 3, specY(db) + 3, String(db), faint, small);
  }
  // The mesh channel: its bandwidth shaded, its centre a line.
  int mc = specCol(config.frequency);
  if(mc >= 0 && mc < Cols) {
    int half = max(0, specCol(config.frequency + config.bandwidth / 2000.0f) - mc);
    if(half) d.fillRect(SpecX + mc - half, SpecTop, 2 * half + 1, SpecH, card);
    for(int y = SpecTop; y < SpecBase; y += 4) d.drawFastVLine(SpecX + mc, y, 2, ok);
  }
  // Peak hold as dots, the latest sweep as a line.
  int py = -1;
  for(int c = 0; c < Cols; c++) {
    int p = spectrum::peak(c), v = spectrum::level(c);
    if(p > -128) d.drawPixel(SpecX + c, specY(p), warn);
    if(v <= -128) {
      py = -1;
      continue;
    }
    int y = specY(v);
    if(py >= 0) d.drawLine(SpecX + c - 1, py, SpecX + c, y, accent);
    else d.drawPixel(SpecX + c, y, accent);
    py = y;
  }
  d.drawFastVLine(SpecX + specCursor, SpecTop, SpecH, dim);
  // The cursor's reading and the state.
  int v = spectrum::level(specCursor), p = spectrum::peak(specCursor);
  String at = specMHz(specFreq(specCursor)) + " MHz";
  if(v > -128) at += "  " + String(v) + " dBm";
  if(p > -128) at += t("  peak ","  пик ") + String(p);
  text(8, 33, at, ink);
  bool on = spectrum::sweeping();
  textRight(312, 33, spectrum::paused() ? t("Paused, mesh on","Пауза, сеть работает") : on ? t("Mesh paused","Сеть на паузе") : t("Starting...","Запуск..."), spectrum::paused() ? dim : warn, small);
  // The frequency axis.
  text(SpecX, 147, specMHz(spectrum::startMHz()), faint, small);
  textRight(SpecX + Cols, 147, specMHz(spectrum::stopMHz()), faint, small);
  String mid = (spectrum::preset() == spectrum::Full ? t("Full","Весь диапазон") : t("Mesh","Сеть")) + " · " + String(spectrum::measureKHz(), spectrum::measureKHz() < 100 ? 1 : 0) + " kHz";
  if(spectrum::sweepMs()) mid += " · " + String(spectrum::sweepMs() / 1000.0f, 1) + t(" s/sweep"," с/проход");
  textCenter(SpecX + Cols / 2, 147, mid, dim, small);
  // The waterfall: one row per sweep, the newest on top.
  for(int r = 0; specWaterfall && r < SpecFallRows; r++) {
    const int8_t* row = spectrum::waterfall(r);
    if(!row) break;
    for(int c = 0; c < Cols; c++) d.drawPixel(SpecX + c, SpecFall + r, specHeat(row[c]));
  }
  if(specWaterfall)d.drawFastVLine(SpecX + specCursor, SpecFall, SpecFallRows, dim);
#if defined(MM_BOARD_T5)
 if(specWaterfall){t5screen::view.grayFrame=true;t5screen::view.natX=SpecX;t5screen::view.natY=SpecFall;t5screen::view.natW=Cols;t5screen::view.natH=SpecFallRows;}
#endif
  textRight(SpecX - 3, SpecFall + 8, t("now","сейчас"), faint, small);
  if(const char* why = spectrum::blocked()) {
    panel(60, 70, 200, 40, card, 8);
    textCenter(160, 87, t("Waiting for the radio","Ожидание радио"), ink, bold);
    textCenter(160, 102, String(why), dim, small);
  }
  footer({{"<>", t("Cursor","Курсор")}, {"^v", spectrum::preset() == spectrum::Full ? t("Mesh","Сеть") : t("Full","Весь диапазон")}, {"OK", spectrum::paused() ? t("Run","Запуск") : t("Pause","Пауза")}, {"W", "WF"}});
}
// The page opens on the mesh channel.
void spectrumCursorHome() {
  int mc = specCol(config.frequency);
  specCursor = spectrum::preset() == spectrum::Mesh && mc >= 0 && mc < spectrum::Cols ? mc : spectrum::Cols / 2;
}
void spectrumEnter() {
  spectrum::open();
  spectrumCursorHome();
}
// Left/Right move the cursor 4 columns, Up/Down switch the preset, OK pauses (the mesh gets its radio back), DEL
// clears the peak hold.
bool spectrumKey(int key) {
  if(key=='w'||key=='W'){specWaterfall=!specWaterfall;return true;}
  if(key == KeyLeft || key == KeyRight) {
    specCursor = constrain(specCursor + (key == KeyLeft ? -4 : 4), 0, spectrum::Cols - 1);
    return true;
  }
  if(key == KeyUp || key == KeyDown) {
    spectrum::setPreset(spectrum::preset() == spectrum::Full ? spectrum::Mesh : spectrum::Full);
    spectrumCursorHome();
    return true;
  }
  if(key == Enter) {
    spectrum::togglePause();
    return true;
  }
  if(key == Erase) {
    spectrum::clearPeak();
    notice(t("Peak hold cleared","Пики сброшены"), dim);
    return true;
  }
  return false;
}
