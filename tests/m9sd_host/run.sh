#!/bin/sh
# The whole SD driver of the M9 build (tools/pio_m9_sd.py) against a byte-level SPI card with a noisy bus.
set -eu
cd "$(dirname "$0")/../.."
sd=${SD_LIBRARY:-$HOME/.platformio/packages/framework-arduinoespressif32/libraries/SD/src}
test -s "$sd/sd_diskio.cpp" || { echo "Install the PlatformIO packages first" >&2; exit 1; }
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
mkdir "$tmp/freertos" "$tmp/soc"
for name in Arduino SPI esp_system ff diskio diskio_impl esp_vfs_fat esp_heap_caps Board freertos/semphr soc/spi_struct;do
  echo '#include "fake.h"' > "$tmp/$name.h"
done
python3 tools/pio_m9_sd.py "$sd/sd_diskio.cpp" "$tmp/driver.cpp"
flags="-g -O1 -fsanitize=address,undefined -fno-sanitize=alignment -funsigned-char -DESP_IDF_VERSION_MAJOR=4 -DARDUHAL_LOG_LEVEL=0 -DARDUHAL_LOG_LEVEL_ERROR=1"
cc $flags -c "$sd/sd_diskio_crc.c" -o "$tmp/crc.o"
c++ -std=gnu++17 $flags -Wall -Wno-misleading-indentation -Wno-unused-function -Wno-unused-lambda-capture -Wno-tautological-constant-out-of-range-compare -Wno-unknown-pragmas -Wno-unknown-attributes -Wno-ignored-attributes \
 -I"$tmp" -Itests/m9sd_host -Iinclude -I"$sd" tests/m9sd_host/main.cpp "$tmp/crc.o" -o "$tmp/test"
"$tmp/test"

# Benchmark and clock choice (src/M9SdCard.cpp): a temporary folder plays the card.
mkdir "$tmp/bench" "$tmp/card"
cat > "$tmp/bench/SD.h" <<'CPP'
#pragma once
#include <stdint.h>
enum {CARD_NONE,CARD_SDHC=3};
struct FakeCard {
  uint64_t space=64000000;
  uint32_t sectors=1000000;
  int cardType(){return CARD_SDHC;}
  uint32_t numSectors(){return sectors;}
  uint64_t totalBytes(){return space;}
  uint64_t usedBytes(){return 0;}
};
extern FakeCard SD;
CPP
cat > "$tmp/bench/Hardware.h" <<'CPP'
#pragma once
#include <Arduino.h>
struct FakeHardware {bool sdOk=true;};
extern FakeHardware hardware;
uint32_t esp_random();
uint32_t micros();
CPP
cat > "$tmp/bench/Maps.h" <<'CPP'
#pragma once
#include <stdint.h>
#include <stddef.h>
uint32_t mapCrc(uint32_t crc,const uint8_t* bytes,size_t size);
CPP
cat > "$tmp/bench/esp_heap_caps.h" <<'CPP'
#pragma once
#include <stdlib.h>
#define MALLOC_CAP_SPIRAM 1
#define MALLOC_CAP_8BIT 2
inline void* heap_caps_malloc(size_t n,int){return malloc(n);}
inline void heap_caps_free(void* p){free(p);}
CPP
json=.pio/libdeps/m9/ArduinoJson/src
c++ -std=gnu++17 -g -O1 -fsanitize=address,undefined -Wall -DARDUINO=10819 -DARDUINO_ARCH_ESP32=1 -DARDUINOJSON_ENABLE_PROGMEM=0 \
 -DARDUINOJSON_ENABLE_ARDUINO_STREAM=0 -DARDUINOJSON_ENABLE_ARDUINO_PRINT=0 -DM9SD_ROOT="\"$tmp/card\"" \
 -I"$tmp/bench" -Itools/ui_preview/shim -Iinclude -I"$json" tests/m9sd_host/bench.cpp src/M9SdCard.cpp -o "$tmp/bench/test"
"$tmp/bench/test"

# Both together: the clock choice on the real driver, with cards that fail in High Speed.
host="-std=gnu++17 -g -O1 -fsanitize=address,undefined -DARDUINO=10819 -DARDUINOJSON_ENABLE_PROGMEM=0 -DARDUINOJSON_ENABLE_ARDUINO_STREAM=0 -DARDUINOJSON_ENABLE_ARDUINO_PRINT=0"
for f in src/M9SdCard.cpp tests/m9sd_host/env.cpp;do
  c++ $host -DARDUINO_ARCH_ESP32=1 -Wall -I"$tmp/bench" -Itools/ui_preview/shim -Iinclude -I"$json" -c "$f" -o "$tmp/$(basename "$f").o" &
done
c++ -std=gnu++17 $flags -w -I"$tmp" -Itests/m9sd_host -Iinclude -I"$sd" -c tests/m9sd_host/tune.cpp -o "$tmp/tune.o"
wait
c++ $host "$tmp/tune.o" "$tmp/M9SdCard.cpp.o" "$tmp/env.cpp.o" "$tmp/crc.o" -o "$tmp/tune"
"$tmp/tune"
python3 tests/m9sd_host/tool_test.py
