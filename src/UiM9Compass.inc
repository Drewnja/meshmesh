// The navigation screen uses the existing row-diff presenter (UiMotion.inc).
namespace compassUi {
constexpr uint32_t frameGap=40; // 25 fps while the needle is moving
uint32_t drawn=0;
bool localCalibration=false;

unsigned headingDegrees(){return unsigned(navigation.heading+.5f)%360;}

uint32_t frame(){
  if(navigation.calibrating)return 0x10000u|(uint32_t(navigation.quality)<<12)|navigation.coverage;
  if(navigation.headingValid)return headingDegrees();
  return 0x20000u|(uint32_t(navigation.quality)<<1)|navigation.calibrated;
}

bool available(){return hardware.compassOk&&hardware.imuOk;}

String calibrationHint(){
  if(navigation.ready())return t("OK to save","OK — сохранить");
  if(navigation.quality==Navigation::Tilted)return t("Keep the device flat","Держите устройство ровно");
  if(navigation.quality==Navigation::Disturbed)return t("Move away from metal","Отойдите от металла");
  if(navigation.quality==Navigation::Waiting)return t("Waiting for sensors","Ожидание датчиков");
  return t("Turn slowly 360°","Медленно на 360°");
}

void draw(){
  drawn=frame();
  constexpr int cx=62,cy=84,r=54;
  if(navigation.calibrating){
    auto& d=g();
    d.fillCircle(cx,cy,r,card);
    d.drawCircle(cx,cy,r,line);
    for(unsigned i=0;i<Navigation::sectors;++i){
      float a=i*2*M_PI/Navigation::sectors;
      d.fillCircle(cx+roundf((r-10)*sinf(a)),cy-roundf((r-10)*cosf(a)),4,
          navigation.coverage&(1u<<i)?accent:faint);
    }
    textCenter(cx,cy+5,String(navigation.progress())+"%",navigation.ready()?ok:ink,big);
    textCenter(cx,153,fit(t("BACK cancels","BACK — отмена"),112,small),dim,small);
    return;
  }
  compassRose(cx,cy,r);
  String label;
  if(!available())label=t("Unavailable","Недоступен");
  else if(navigation.headingValid)label=String(headingDegrees())+"°";
  else if(!navigation.calibrated)label=t("not calibrated","не откалиброван");
  else if(navigation.quality==Navigation::Tilted)label=t("hold flat","держите ровно");
  else if(navigation.quality==Navigation::Disturbed)label=t("Magnetic interference","Магнитные помехи");
  else label=t("Waiting for sensors","Ожидание датчиков");
  textCenter(cx,153,fit(label,112,small),navigation.headingValid?ink:warn,navigation.headingValid?bold:small);
}

void action(){
  if(!available()){notice(t("Compass unavailable","Компас недоступен"),warn);return;}
  if(!navigation.calibrating){
    navigation.start();
    localCalibration=true;
  }else if(!navigation.ready()){
    notice(calibrationHint(),warn);
  }else if(navigation.finish()){
    notice(t("Calibration saved","Калибровка сохранена"),ok);
  }else if(navigation.ready()){
    notice(t("Calibration save failed","Не удалось сохранить калибровку"),warn);
  }else notice(calibrationHint(),warn);
}

bool back(){
  if(!navigation.calibrating)return false;
  navigation.cancel();
  localCalibration=false;
  notice(t("Calibration cancelled","Калибровка отменена"));
  return true;
}

void tick(){
  navigation.foreground=page==Sensors&&!locked&&!wakeOnly&&!layoutHelp&&!powerOffPending();
  if(localCalibration&&(page!=Sensors||locked||wakeOnly||powerOffPending()))navigation.cancel();
  if(!navigation.calibrating)localCalibration=false;
}
}
