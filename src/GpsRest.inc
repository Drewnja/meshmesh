// Adapted from BasOnTech/meshcore-murmur-firmware (MIT): 2e238c8 and 5ac36ec.
// Included by M9/T5 hardware only. No standby change while clock acquisition or wardrive needs UART data.
void Hardware::setGps(bool enabled){gpsEnabled=enabled;gpsHeldUntil=0;gpsRest=300000;gpsPower(enabled);}
void Hardware::gpsSave(){
 if(!gpsEnabled)return;
 uint32_t now=millis();bool keep=time(nullptr)<1735689600||!uiScreenOff()||wardrive::running();
 if(!gpsPowered){
  bool due=now-gpsRestAt>=gpsRest;
#if !defined(MM_BOARD_T5)
  if(due&&!keep&&imuOk&&accelPrimed&&!movedSinceRest&&now-gpsRestAt<3600000){
   if(gpsHeld())gpsHeldUntil=(now+600000)|1;
   if(!stillCounted)gpsStillRests++;stillCounted=true;return;
  }
#endif
  if(keep||due)gpsPower(true);return;
 }
 bool fixed=gpsTime()&&!clockConflict;
 if(!fixed)gpsFixAt=0;else if(!gpsFixAt)gpsFixAt=now;
 if(keep)return;
 if(fixed?now-gpsFixAt>=5000:now-gpsWokeAt>=300000){
  gpsRest=fixed?300000:min(gpsRest*2,900000u);
  if(fixed)gpsHeldUntil=(now+600000)|1;
  gpsPower(false);
 }
}
