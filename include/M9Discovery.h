#pragma once
#include "Board.h"
#if defined(MM_BOARD_M9)
#include <stddef.h>
#include <stdint.h>
// Coverage by zero-hop node discovery (the MeshCoreTel wardrive): a ping asks the repeaters that hear this node
// directly for their full keys, with a random tag of its own. Each repeater that answers within the listening window (10–60 s) of the end of
// the transmission gives one coverage::sample; a ping that went on air and got no answer gives one with no key.
// Nothing else is sent: no advert, no channel message, no coordinates. Normal mode, saved radio profile only.
// Pings go by themselves between start() and stop(), by wardrive::settings.distance and interval.
namespace m9discovery {
#if defined(MM_UI_PREVIEW) && !defined(M9_DISCOVERY_TEST)
inline bool ping(){return true;}
inline bool pending(){return false;}
#else
void start();   // nothing is sent before it; the first ping waits for a trusted position and a set clock
void stop();    // a ping still queued is withdrawn; one on air gives no more samples
void tick();    // after meshRadio.tick()
bool ping();    // now, regardless of distance and interval; false: not started, no position or clock, radio busy,
                // another ping or a search under way, or 4 discoveries in the last 2 minutes (see M9Discovery.cpp)
bool pending(); // queued, on air or waiting for answers
// MeshRadio: control packets sent, failed and received (the whole payload), and a reset or retuned transceiver.
void transmitting();
bool ownResponse(const uint8_t* data,size_t size);
void onSent(const uint8_t* data,size_t size);
void onSendFailed(const uint8_t* data,size_t size);
bool onControl(const uint8_t* data,size_t size); // false: not an answer to our ping (the app may get it)
void abort(); // answers can no longer be heard: the ping ends without a negative sample
#endif
}
#endif
