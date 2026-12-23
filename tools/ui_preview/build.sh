#!/bin/sh
# Build and render the screen UI on the host: tools/ui_preview/build.sh m9|tdeck|t5|heltec|gat562|t114 OUTDIR [LANG]
# t5: the M9 interface as the T5 e-paper board builds it (MM_BOARD_T5, MM_TOUCH_UI); frames are the composed 960x540
# gray panel images (T5Screen.h) as PGM, <name>-panel.pgm next to them: what the panel shows (PaperFrame.h: 1-bit dither or 16 levels),
# and PNG of both when Python has PIL; then the T5 touch and keyboard checks.
# tdeck: the M9 interface with the T-Deck keys and the touch checks (it stops at the first failure).
# t5 also serves the interactive browser simulator: tools/ui_preview/live.py (the program in "--live" mode, see live.inc).
# LANG is a code of include/I18n.h (ru by default); a list with spaces ("ru en de") renders each into OUTDIR/<code>/.
set -e
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
LIB=$ROOT/.pio/libdeps/m9
# Adafruit GFX 2.x keeps its sources in src/, 1.x in the library root.
GFX="$LIB/Adafruit GFX Library";if [ -d "$GFX/src" ];then GFX="$GFX/src";fi
BOARD=${1:-m9};OUT=${2:-$ROOT/artifacts/ui-preview};mkdir -p "$OUT"
DEF="-DARDUINO=10819 -DMM_UI_PREVIEW=1 -DARDUINOJSON_ENABLE_PROGMEM=0 -DARDUINOJSON_ENABLE_ARDUINO_STREAM=0 -DARDUINOJSON_ENABLE_ARDUINO_PRINT=0 -DARDUINOJSON_ENABLE_STD_STRING=0 -DARDUINOJSON_ENABLE_STD_STREAM=0"
# M9_PANEL_CHECK=1 runs the engineering build with a simulated panel clock.
if [ "$BOARD" = m9 ] && [ "${M9_PANEL_CHECK:-0}" = 1 ];then DEF="$DEF -DMM_M9_PANEL_LAB=1";fi
SRC=$ROOT/src/Ui.cpp
if [ "$BOARD" = tdeck ];then DEF="$DEF -DMM_BOARD_TDECK=1";fi
if [ "$BOARD" = t5 ];then DEF="$DEF -DMM_BOARD_T5=1";fi
if [ "$BOARD" = heltec ];then DEF="$DEF -DMM_HELTEC_V4=1 -DMM_COMPACT=1";SRC=$ROOT/src/UiHeltec.cpp;fi
# GAT562: the 128x64 interface with the joystick, without Wi-Fi.
if [ "$BOARD" = gat562 ];then DEF="$DEF -DMM_HELTEC_V4=1 -DMM_COMPACT=1 -DMM_JOYSTICK=1 -DMM_NO_WIFI=1";SRC=$ROOT/src/UiHeltec.cpp;fi
# T114: the one-button 128x64 interface drawn at 240x135 on the colour TFT (HiresCanvas), without Wi-Fi.
if [ "$BOARD" = t114 ];then DEF="$DEF -DMM_HELTEC_V4=1 -DMM_COMPACT=1 -DMM_HIRES=1 -DMM_NO_WIFI=1";SRC=$ROOT/src/UiHeltec.cpp;fi
INC="-I$LIB/Crypto -I$ROOT/tools/ui_preview/shim -I$ROOT/include -I$ROOT/lib/MeshProtocol -I$LIB/ArduinoJson/src -I\"$GFX\" -I$LIB/U8g2_for_Adafruit_GFX/src"
B=$(mktemp -d)
cc -c -O1 -w "$LIB/U8g2_for_Adafruit_GFX/src/u8g2_fonts.c" -o "$B/fonts.o"
eval c++ -std=gnu++17 -O1 -w $DEF $INC -c "\"$GFX/Adafruit_GFX.cpp\"" -o "$B/gfx.o"
eval c++ -std=gnu++17 -O1 -w $DEF $INC -c "$LIB/U8g2_for_Adafruit_GFX/src/U8g2_for_Adafruit_GFX.cpp" -o "$B/u8g2.o"
eval c++ -std=gnu++17 -O1 -Wall -Wno-unused-function $DEF $INC -c "$SRC" -o "$B/ui.o"
eval c++ -std=gnu++17 -O1 -w $DEF $INC -c "$ROOT/tools/ui_preview/preview.cpp" -o "$B/preview.o"
eval c++ -std=gnu++17 -O1 -Wall $DEF $INC -c "$ROOT/src/I18n.cpp" -o "$B/i18n.o"
eval c++ -std=gnu++17 -O1 -Wall $DEF $INC -c "$ROOT/src/UiIcons.cpp" -o "$B/icons.o"
eval c++ -std=gnu++17 -O1 -Wall -Wextra $DEF $INC -c "$ROOT/src/Emoji.cpp" -o "$B/emoji.o"
eval c++ -std=gnu++17 -O1 -Wall -Wextra $DEF $INC -c "$ROOT/src/Apps.cpp" -o "$B/apps.o"
eval c++ -std=gnu++17 -O1 -Wall $DEF $INC -c "$ROOT/src/RadarModel.cpp" -o "$B/radar.o"
eval c++ -std=gnu++17 -O1 -Wall -Wextra $DEF $INC -c "$ROOT/src/Solitaire.cpp" -o "$B/solitaire.o"
eval c++ -std=gnu++17 -O1 -Wall -Wextra $DEF $INC -c "$ROOT/src/Chess.cpp" -o "$B/chess.o"
eval c++ -std=gnu++17 -O1 -Wall $DEF $INC -c "$ROOT/src/ChessNet.cpp" -o "$B/chessnet.o"
eval c++ -std=gnu++17 -O1 -Wall -Wextra $DEF $INC -c "$ROOT/src/Checkers.cpp" -o "$B/checkers.o"
eval c++ -std=gnu++17 -O1 -Wall -Wextra $DEF $INC -c "$ROOT/src/Sea.cpp" -o "$B/sea.o"
eval c++ -std=gnu++17 -O1 -Wall $DEF $INC -c "$ROOT/src/Duel.cpp" -o "$B/duel.o"
eval c++ -std=gnu++17 -O1 -Wall $DEF $INC -I$LIB/Crypto -c "$ROOT/src/ChessRating.cpp" -o "$B/chessrating.o"
eval c++ -std=gnu++17 -O1 -Wall $DEF $INC -c "$ROOT/src/ChessTour.cpp" -o "$B/chesstour.o"
eval c++ -std=gnu++17 -O1 -Wall $DEF $INC -c "$ROOT/src/ChessSync.cpp" -o "$B/chesssync.o"
eval c++ -std=gnu++17 -O1 -Wall $DEF $INC -c "$ROOT/src/Pet.cpp" -o "$B/pet.o"
eval c++ -std=gnu++17 -O1 -Wall -Wextra $DEF $INC -c "$ROOT/src/Dice.cpp" -o "$B/dice.o"
eval c++ -std=gnu++17 -O1 -Wall $DEF $INC -I$LIB/Crypto -c "$ROOT/src/Channels.cpp" -o "$B/channels.o"
eval c++ -std=gnu++17 -O1 -Wall $DEF $INC -I$LIB/Crypto -c "$ROOT/src/Regions.cpp" -o "$B/regions.o"
eval c++ -std=gnu++17 -O1 -Wall $DEF $INC -c "$ROOT/src/Notifications.cpp" -o "$B/notifications.o"
eval c++ -std=gnu++17 -O1 -Wall $DEF $INC -c "$ROOT/src/ChannelPolicy.cpp" -o "$B/policy.o"
eval c++ -std=gnu++17 -O1 -Wall $DEF $INC -c "$ROOT/src/QuickSend.cpp" -o "$B/quick.o"
eval c++ -std=gnu++17 -O1 -Wall $DEF $INC -c "$ROOT/src/People.cpp" -o "$B/people.o"
eval c++ -std=gnu++17 -O1 -Wall $DEF $INC -c "$ROOT/src/Wardrive.cpp" -o "$B/wardrive.o"
eval c++ -std=gnu++17 -O1 -Wall $DEF $INC -c "$ROOT/src/Spectrum.cpp" -o "$B/spectrum.o"
eval c++ -std=gnu++17 -O1 -Wall $DEF $INC -c "$ROOT/src/PacketLog.cpp" -o "$B/packetlog.o"
eval c++ -std=gnu++17 -O1 -Wall $DEF $INC -c "$ROOT/src/History.cpp" -o "$B/history.o"
eval c++ -std=gnu++17 -O1 -Wall $DEF $INC -c "$ROOT/src/HistoryStorage.cpp" -o "$B/history-storage.o"
eval c++ -std=gnu++17 -O1 -Wall $DEF $INC -c "$ROOT/src/HistoryReply.cpp" -o "$B/history-reply.o"
eval c++ -std=gnu++17 -O1 -Wall $DEF $INC -c "$ROOT/src/Clock.cpp" -o "$B/clock.o"
if [ "$BOARD" = t5 ];then
 eval c++ -std=gnu++17 -O1 -Wall -Wextra $DEF $INC -c "$ROOT/src/T5Screen.cpp" -o "$B/t5screen.o"
 eval c++ -std=gnu++17 -O1 -Wall -Wextra $DEF $INC -c "$ROOT/src/TouchKeyboard.cpp" -o "$B/touchkb.o"
 eval c++ -std=gnu++17 -O1 -Wall -Wextra $DEF $INC -c "$ROOT/src/PaperFrame.cpp" -o "$B/paperframe.o"
fi
if [ "$BOARD" = m9 ];then eval c++ -std=gnu++17 -O1 -Wall $DEF $INC -c "$ROOT/src/M9Files.cpp" -o "$B/files.o";fi
for f in SHA256 Hash Crypto;do eval c++ -std=gnu++17 -O1 -w $DEF $INC -c "$LIB/Crypto/$f.cpp" -o "$B/crypto-$f.o";done
for f in GroupMap GroupMapRadio;do eval c++ -std=gnu++17 -O1 -w $DEF $INC -c "$ROOT/src/$f.cpp" -o "$B/$f.o";done
if [ "$BOARD" = m9 ];then
 for src in HistoryArchive NodeBook M9Tones WardriveTrips;do
  eval c++ -std=gnu++17 -O1 -Wall $DEF $INC -c "$ROOT/src/$src.cpp" -o "$B/$src.o"
 done
fi
c++ "$B"/*.o -o "$B/preview"
# KEEP=PATH: keep the program (tools/ui_preview/preview.cpp "--dice" serves the dice to the web page checks).
if [ -n "$KEEP" ];then rm -f "$KEEP";cp "$B/preview" "$KEEP";fi # a new file: macOS kills a binary overwritten in place
# KEEP_ONLY=1: stop after keeping the program (tools/ui_preview/live.py needs the binary, not the scenario run).
if [ -n "$KEEP_ONLY" ];then rm -rf "$B";exit 0;fi
if [ "$BOARD" = m9 ] && [ -n "$M9_STORAGE_CHECK" ];then
 export M9_TEST_STORAGE="$B/synthetic"
 mkdir -p "$M9_TEST_STORAGE/sd" "$M9_TEST_STORAGE/flash"
fi
# Several languages ("ru en de"): one build, a folder per language.
case "${3:-ru}" in
*" "*)for L in $3;do mkdir -p "$OUT/$L";"$B/preview" "$OUT/$L" $L >/dev/null;done;;
*)"$B/preview" "$OUT" ${3:-ru};;
esac
rm -rf "$B"
# T5: PNG copies of the gray frames for viewing (optional: needs PIL).
if [ "$BOARD" = t5 ]&&python3 -c "import PIL" 2>/dev/null;then
 python3 -c "import sys,pathlib;from PIL import Image
for p in pathlib.Path(sys.argv[1]).rglob('*.pgm'):Image.open(p).save(p.with_suffix('.png'))" "$OUT"
fi
