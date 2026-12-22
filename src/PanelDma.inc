// M9 panel experiment, included only by Hardware.cpp in the m9_panel_lab build.
// SPI2 is shared by the Arduino SPI stack (display, LR1110 and SD) and the IDF DMA driver.
// Keep the Arduino transaction locked, finish DMA before deasserting LCD CS, then restore
// the peripheral registers. The pin routing stays with Arduino. This follows the ESP32-S3
// bus handoff in Adafruit_SPITFT's arch/esp32/arch_dma.h.
#include <driver/spi_master.h>
#include <esp_heap_caps.h>
#include <soc/spi_struct.h>

namespace {
// One DMA descriptor per chunk, 5 KiB total even alongside BLE and TLS.
constexpr int ChunkPixels = 4 * 320;
constexpr uint32_t DefaultPanelHz = 40000000;
constexpr uint32_t FastPanelHz = 80000000;

volatile uint32_t* const spiRegisters[] = {
  &GPSPI2.ctrl.val, &GPSPI2.clock.val, &GPSPI2.user.val, &GPSPI2.user1.val,
  &GPSPI2.user2.val, &GPSPI2.misc.val, &GPSPI2.dma_conf.val, &GPSPI2.ms_dlen.val,
  &GPSPI2.clk_gate.val, &GPSPI2.slave.val,
};

struct SpiState {
  uint32_t values[sizeof(spiRegisters) / sizeof(*spiRegisters)] = {};

  void save() {
    for (size_t i = 0; i < sizeof(values) / sizeof(*values); ++i) values[i] = *spiRegisters[i];
  }

  void restore() const {
    for (size_t i = 0; i < sizeof(values) / sizeof(*values); ++i) *spiRegisters[i] = values[i];
    GPSPI2.cmd.update = 1;
    const uint32_t started = micros();
    while (GPSPI2.cmd.update) {
      if (micros() - started > 2000) abort();
    }
  }
};

struct PanelDevice {
  spi_device_handle_t handle = nullptr;
  SpiState state;
  bool cached = false;
  bool vectorSwap = false;
  bool acquired = false;
};

PanelDevice devices[2];
SpiState arduinoState;
spi_transaction_t transfer;
uint16_t* buffers = nullptr;
uint32_t panelFrequency = DefaultPanelHz;
uint32_t dmaChunks = 0;
bool dmaOn = false, inFlight = false;
int bufferIndex = 0, pending = 0;
esp_err_t dmaError = ESP_OK;

PanelDevice& panelDevice(uint32_t hz) {
  return devices[hz == FastPanelHz];
}

void pollingPixelClock() {
  if (panelFrequency == FastPanelHz) GPSPI2.clock.val = spiFrequencyToClockDiv(FastPanelHz);
}

// ESP32-S3 PIE loads/stores require 16-byte alignment. Separate low and high
// bytes of 16 RGB565 pixels, then interleave them in reverse byte order.
// The Xtensa compiler doesn't allocate q registers; FreeRTOS saves q0..q7.
inline void swapPixels(uint16_t* out, const uint16_t* src, int count, bool vectorSwap) {
  const uintptr_t alignment = uintptr_t(out) | uintptr_t(src);
#if CONFIG_IDF_TARGET_ESP32S3
  if (vectorSwap && !(alignment & 15)) {
    while (count >= 16) {
      asm volatile(
        "ee.vld.128.ip q0, %0, 16\n"
        "ee.vld.128.ip q1, %0, 16\n"
        "ee.vunzip.8 q0, q1\n"
        "ee.vzip.8 q1, q0\n"
        "ee.vst.128.ip q1, %1, 16\n"
        "ee.vst.128.ip q0, %1, 16\n"
        : "+&a"(src), "+&a"(out) : : "memory");
      count -= 16;
    }
  }
#endif
  if (!(alignment & 3)) {
    auto* dst = static_cast<uint16_t*>(__builtin_assume_aligned(out, 4));
    auto* in = static_cast<const uint16_t*>(__builtin_assume_aligned(src, 4));
    for (; count >= 2; count -= 2, dst += 2, in += 2) {
      uint32_t pair;
      memcpy(&pair, in, sizeof pair);
      pair = ((pair & 0x00ff00ffu) << 8) | ((pair >> 8) & 0x00ff00ffu);
      memcpy(dst, &pair, sizeof pair);
    }
    out = dst;
    src = in;
  }
  while (count-- > 0) *out++ = __builtin_bswap16(*src++);
}

bool checkVectorSwap(uint16_t* scratch) {
  if (uintptr_t(scratch) & 15) return false;
  for (int i = 0; i < 32; ++i) {
    scratch[i] = 0xa000 + i * 0x101;
    scratch[32+i] = 0;
  }
  swapPixels(scratch + 32, scratch, 32, true);
  for (int i = 0; i < 32; ++i) {
    uint16_t original = 0xa000 + i * 0x101;
    if (scratch[i] != original || scratch[32+i] != __builtin_bswap16(original)) return false;
  }
  return true;
}

esp_err_t prepareDma(uint32_t hz) {
  auto& device = panelDevice(hz);
  if (device.handle) return ESP_OK;

  // Setup can reset SPI2. Lock out Arduino callers for the whole handoff.
  SPI.beginTransaction(SPISettings(DefaultPanelHz, MSBFIRST, SPI_MODE0));
  arduinoState.save();
  bool newBus = false;
  esp_err_t result = ESP_OK;
  if (!buffers) {
    buffers = static_cast<uint16_t*>(heap_caps_aligned_alloc(16, 2 * ChunkPixels * sizeof(uint16_t),
                                                    MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL));
    if (!buffers) {
      result = ESP_ERR_NO_MEM;
    } else {
      spi_bus_config_t bus = {};
      bus.mosi_io_num = bus.miso_io_num = bus.sclk_io_num = -1;
      bus.quadwp_io_num = bus.quadhd_io_num = -1;
      bus.data4_io_num = bus.data5_io_num = bus.data6_io_num = bus.data7_io_num = -1;
      bus.max_transfer_sz = ChunkPixels * sizeof(uint16_t);
      result = spi_bus_initialize(SPI2_HOST, &bus, SPI_DMA_CH_AUTO);
      newBus = result == ESP_OK;
    }
  }
  if (result == ESP_OK) {
    spi_device_interface_config_t config = {};
    config.clock_speed_hz = hz;
    config.spics_io_num = -1;
    config.queue_size = 1;
    config.flags = SPI_DEVICE_HALFDUPLEX | SPI_DEVICE_NO_DUMMY;
    result = spi_bus_add_device(SPI2_HOST, &config, &device.handle);
    if (result == ESP_OK) device.vectorSwap = checkVectorSwap(buffers);
  }
  if (result != ESP_OK && !devices[0].handle && !devices[1].handle) {
    if (newBus) spi_bus_free(SPI2_HOST);
    heap_caps_free(buffers);
    buffers = nullptr;
  }
  arduinoState.restore();
  SPI.endTransaction();
  return result;
}

void finishChunk() {
  if (!inFlight) return;
  // A full chunk takes about 1 ms at 40 MHz. If DMA stalls, restart at the
  // default panel settings instead of letting the Arduino stack use a busy SPI2.
  auto& device = panelDevice(panelFrequency);
  if (spi_device_polling_end(device.handle, pdMS_TO_TICKS(20)) != ESP_OK) abort();
  inFlight = false;
  if (!device.cached) {
    device.state.save();
    device.cached = true;
  }
}

void sendChunk(Adafruit_ST7789& panel) {
  const bool first = !inFlight;
  finishChunk();
  auto& device = panelDevice(panelFrequency);
  // IDF caches the last device configuration and can skip setup on this transaction.
  // The Arduino stack has used SPI2 since the previous window, so reapply that state.
  if (first && device.cached) device.state.restore();
  auto* pixels = buffers + bufferIndex * ChunkPixels;
  transfer = {};
  transfer.length = pending * 16;
  transfer.tx_buffer = pixels;
  // Hold IDF's bus lock across chunks in the same LCD window only. Arduino
  // owns the outer transaction throughout, including the fallback path.
  dmaError = ESP_OK;
  if (first && uiPanelRenderer()) {
    dmaError = spi_device_acquire_bus(device.handle, portMAX_DELAY);
    device.acquired = dmaError == ESP_OK;
  }
  if (dmaError == ESP_OK) dmaError = spi_device_polling_start(device.handle, &transfer, portMAX_DELAY);
  if (dmaError == ESP_OK) {
    inFlight = true;
    ++dmaChunks;
    bufferIndex ^= 1;
  } else {
    // All earlier chunks have completed. Send the unsent, byte-swapped chunk and
    // finish the rest of the window using the Arduino path.
    if (device.acquired) {
      spi_device_release_bus(device.handle);
      device.acquired = false;
    }
    arduinoState.restore();
    dmaOn = false;
    pollingPixelClock();
    panel.writePixels(pixels, pending, true, true);
  }
  pending = 0;
}
}  // namespace

void Hardware::panelBegin(int x, int y, int w, int h) {
  display.startWrite();
  display.setAddrWindow(x, y, w, h);
  // Keep the address and control commands at 40 MHz. The fast clock is for pixels only.
  if (dmaOn || panelFrequency == FastPanelHz) arduinoState.save();
  if (!dmaOn) pollingPixelClock();
}

void Hardware::panelRow(const uint16_t* pixels, int width) {
  if (dmaOn && pending + width > ChunkPixels) sendChunk(display);
  if (!dmaOn) {
    display.writePixels(const_cast<uint16_t*>(pixels), width);
    return;
  }
  auto* out = buffers + bufferIndex * ChunkPixels + pending;
  if (uiPanelRenderer()) swapPixels(out, pixels, width, panelDevice(panelFrequency).vectorSwap);
  else for (int x = 0; x < width; ++x) out[x] = __builtin_bswap16(pixels[x]);
  pending += width;
  if (pending == ChunkPixels) sendChunk(display);
}

void Hardware::panelEnd() {
  if (dmaOn && pending) sendChunk(display);
  finishChunk();
  auto& device = panelDevice(panelFrequency);
  if (device.acquired) {
    spi_device_release_bus(device.handle);
    device.acquired = false;
  }
  if (dmaOn || panelFrequency == FastPanelHz) arduinoState.restore();
  display.endWrite();
}

bool Hardware::panelDma(bool enable) {
  if (enable) {
    dmaError = prepareDma(panelFrequency);
    if (dmaError != ESP_OK) return false;
  }
  dmaOn = enable;
  return true;
}

bool Hardware::panelClock(uint32_t hz) {
  if (hz != DefaultPanelHz && hz != FastPanelHz) return false;
  if (dmaOn) {
    dmaError = prepareDma(hz);
    if (dmaError != ESP_OK) return false;
  }
  panelFrequency = hz;
  return true;
}

bool Hardware::panelDmaOn() const { return dmaOn; }
bool Hardware::panelVectorReady() const { return panelDevice(panelFrequency).vectorSwap; }
uint32_t Hardware::panelHz() const { return panelFrequency; }
uint32_t Hardware::panelDmaChunks() const { return dmaChunks; }
int Hardware::panelDmaError() const { return dmaError; }

// M9 uses the external serial bridge. Never drive the LCD TE line from the MCU.
namespace {
constexpr int PanelTePin=19;
volatile uint32_t teEdges=0,teLast=0,tePeriod=0;
uint8_t teMode=0;
void IRAM_ATTR panelEdge(){
 uint32_t now=micros();
 tePeriod=now-teLast;teLast=now;++teEdges;
}
}
void Hardware::panelTe(uint8_t divisor){
 if(!teMode&&divisor){
  pinMode(PanelTePin,INPUT);
  attachInterrupt(digitalPinToInterrupt(PanelTePin),panelEdge,RISING);
  uint8_t verticalOnly=0;
  display.sendCommand(0x35,&verticalOnly,1);
 }else if(teMode&&!divisor){
  detachInterrupt(digitalPinToInterrupt(PanelTePin));
  display.sendCommand(0x34);
  tePeriod=0;
 }
 teMode=divisor;
}
uint8_t Hardware::panelTeMode()const{return teMode;}
uint32_t Hardware::panelTeEdges()const{return teEdges;}
uint32_t Hardware::panelTePeriod()const{return tePeriod;}
bool Hardware::panelTeReady()const{
 return teMode&&tePeriod>=9000&&tePeriod<=35000&&micros()-teLast<50000;
}

// ST7789P3 FRCTRL2, normal dot inversion. Keep the stock porch settings.
void Hardware::panelRefresh(uint8_t code){
 if(code>=5&&code<=30)display.sendCommand(0xc6,&code,1);
}
