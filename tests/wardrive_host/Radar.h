#pragma once
struct FakeRadar {bool active=false;void open(){active=true;}void close(){active=false;}};
extern FakeRadar radar;
inline bool uiRadarPage(){return false;}
inline bool webRadarActive(){return false;}
