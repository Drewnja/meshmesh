#pragma once
#include <Arduino.h>
// Spectrum analyser (ESP32, LR1110/SX1262/SX1276): steps the LoRa transceiver through a span and reads its instantaneous RSSI at
// each step. While it sweeps, the mesh receives nothing: the radio is taken from MeshRadio (hold) and given back
// with the mesh settings (release) when the page closes, pauses, locks or the screen goes off. Not a calibrated
// instrument: the RSSI is a few dB off, the antenna is tuned for 868 MHz, a short packet shows only when it is on
// air at the moment its step is measured (peak hold keeps it).
namespace spectrum {
constexpr int Cols = 280; // the screen's columns; every point maps to one
constexpr int Rows = 72;  // waterfall rows, newest first
enum Preset : uint8_t { Mesh, Full };
void open(bool command = false);  // the page opened: start sweeping (the radio is taken on the next tick)
void close(); // the page closed: give the radio back
void tick();  // main loop: a few milliseconds of steps per call
void setPreset(Preset p);
Preset preset();
void togglePause();
bool paused();
bool sweeping(); // the radio is held right now
const char* blocked(); // why it does not sweep (nullptr: it does): a send waiting, another mode, no radio
void clearPeak();
float startMHz();
float stopMHz();
float stepMHz();
float measureKHz(); // the receive bandwidth each step measures
int8_t level(int col);    // dBm, the latest sweep (the strongest point of the column)
int8_t peak(int col);     // dBm, peak hold
int8_t floorDbm();        // the median of the latest sweep: the noise floor
const int8_t* waterfall(int row); // Cols levels of a past sweep, row 0 the newest; nullptr when not there
unsigned sweeps();
uint32_t sweepMs();
bool fresh(); // a sweep finished since the last call: the page redraws
String json(); // "spectrum" over USB/BLE: the state, the floor and the strongest columns of the latest sweep
}
