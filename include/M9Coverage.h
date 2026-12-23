#pragma once
#include "Board.h"
#if defined(MM_BOARD_M9)
#include <stdint.h>
namespace coverage {
// Only direct, tagged discovery samples enter this journal. Never export the general RX or Wi-Fi logs.
enum class State:uint8_t {Idle,Empty,Ready,Waiting,Sending,Sent,Offline,Clock,Storage,Network,Rejected,Cancelled,Recording};
struct Report {
 State state=State::Idle;
 uint32_t trip=0,total=0,sent=0,skipped=0;
 int http=0;
 bool busy()const{return state==State::Waiting||state==State::Sending;}
};
#if defined(MM_UI_PREVIEW)
inline void flush(){}
inline bool forget(uint32_t){return true;}
inline Report mock;
inline bool collecting=false;
inline bool begin(uint32_t){return collecting=true;}
inline void stop(){collecting=false;}
inline bool recording(){return collecting;}
inline bool failed(){return false;}
inline void inspect(uint32_t trip){mock=Report{};mock.trip=trip;mock.total=42;mock.state=collecting?State::Recording:State::Ready;}
inline void publish(){mock.state=State::Sending;}
inline void tick(){if(mock.busy()&&++mock.sent>=mock.total)mock.state=State::Sent;}
inline void cancel(){mock.state=State::Cancelled;}
inline const Report& report(){return mock;}
#else
void flush();
bool forget(uint32_t trip);
bool begin(uint32_t trip);
void stop();
void tick();
void sample(uint32_t utc,int32_t lat,int32_t lon,const uint8_t* key,int8_t snr,int8_t rssi);
bool recording();
bool failed();
void inspect(uint32_t trip);
void publish();
void cancel();
const Report& report();
void completed(int code,bool accepted); // Internet worker only
#endif
}
#endif
