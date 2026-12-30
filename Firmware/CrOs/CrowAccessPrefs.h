#pragma once
#include <Preferences.h>
// Immutable boot settings: only a confirmed restart commits accessibility settings.
namespace crowAccess {
static Preferences prefs;
static bool ready=false;
static unsigned boot=0;
static unsigned saverMinutes=0,nightStart=21;
static bool validSaver(unsigned m){return m==0||m==1||m==3||m==5||m==10;}
static bool validNight(unsigned h){return h==24||h>=18&&h<=23||h==0||h==1;}
static bool nightRed(unsigned hour,unsigned start){
  if(hour>=24||start==24||!validNight(start))return false;
  return start>=18?(hour>=start||hour<7):(hour>=start&&hour<7);
}
static void init(){
  ready=prefs.begin("cros-access",false);
  boot=ready?(prefs.getUChar("flags",0)&3):0;
  saverMinutes=ready?prefs.getUChar("saver",0):0;nightStart=21;
  if(!validSaver(saverMinutes))saverMinutes=0;
  uint8_t cfg[2]={};
  if(ready&&prefs.getBytes("saver-v2",cfg,sizeof(cfg))==sizeof(cfg)&&validSaver(cfg[0])&&validNight(cfg[1])){
    saverMinutes=cfg[0];nightStart=cfg[1];
  }
}
static bool largeText(){return boot&1;}
static bool largeKeys(){return boot&2;}
static const lv_font_t* textFont(const lv_font_t *normal){return largeText()?&lv_font_montserrat_24:normal;}
static const lv_font_t* keyFont(const lv_font_t *normal){return largeKeys()?&lv_font_montserrat_24:normal;}
// Normal screen layouts are unchanged. Only spacious reading and keyboard regions use 24px.
static bool saveFlags(unsigned flags){return ready&&flags<4&&prefs.putUChar("flags",flags)==1;}
static bool saveSaver(unsigned minutes,unsigned night=nightStart){
  if(!validSaver(minutes)||!validNight(night))return false;
  uint8_t cfg[2]={(uint8_t)minutes,(uint8_t)night};
  if(!ready||prefs.putBytes("saver-v2",cfg,sizeof(cfg))!=sizeof(cfg))return false;
  saverMinutes=minutes;nightStart=night;return true;
}
#if LV_USE_KEYBOARD
static void styleKeys(lv_obj_t*k){if(largeKeys()){lv_obj_set_style_text_font(k,&lv_font_montserrat_24,0);lv_obj_set_style_text_font(k,&lv_font_montserrat_24,LV_PART_ITEMS);}}
#endif
}
