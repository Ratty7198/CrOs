#pragma once
#include "CrowBatteryBus.h"
#include "CrowBatteryArt.h"
// Start the existing read-only monitor after the desktop is ready. No I2C
// activity during boot or from the Arduino loop. All transactions retain the
// verified V5.9.82 bus and LVGL task, 30s period, and fail-stop behaviour.
namespace crowBattery {
using namespace crowBatteryMonitor;
static retro::BarGlyph glyph;
static Sample current{Result::Unavailable,0,0,Charge::Unknown};
static WarningTracker warnings;
static lv_obj_t *win=nullptr,*level=nullptr,*voltage=nullptr,*status=nullptr,*fill=nullptr,*detail=nullptr;
static lv_obj_t *readBtn=nullptr,*monitorBtn=nullptr,*fittedBtn=nullptr;
enum class Stage:uint8_t {Idle,Reading,Sampled,Failed};
static Stage stage=Stage::Idle;
static bool monitoring=false,fitted=false,hasRecord=false;
static uint32_t rawMv=0;
static uint8_t rawPercent=0,rawCharge=0,nextRegister=4,record[RECORD_SIZE]={};
static const char *failure="Battery communication failed";
static lv_timer_t *readTimer=nullptr,*pollTimer=nullptr,*blinkTimer=nullptr,*autoStartTimer=nullptr;
static constexpr uint32_t kMonitorPeriodMs=30000,kStepPeriodMs=100,kAutoStartDelayMs=8000;
// Valid controller data is enough for an estimated status icon, not proof of
// a physically fitted battery. Keep manual confirmation for alert eligibility.
static bool sampleReady(){return hasRecord&&current.result==Result::Ready;}
static bool verified(){return fitted&&sampleReady();}
static const lv_image_dsc_t* icon(){
  using namespace crowBatteryArt;
  if(!monitoring||!sampleReady()||current.charge==Charge::Unknown)return &unknown;
  if(current.charge==Charge::Charging)return &charging;
  if(current.percent<15)return &low;
  return &normal;
}
static bool shouldBlink(){
  return monitoring&&sampleReady()&&current.charge==Charge::NotCharging&&current.percent<=10;
}
static void blinkTick(lv_timer_t*){
  if(!glyph.obj)return;
  if(!shouldBlink()||lv_obj_has_flag(glyph.obj,LV_OBJ_FLAG_HIDDEN))lv_obj_clear_flag(glyph.obj,LV_OBJ_FLAG_HIDDEN);
  else lv_obj_add_flag(glyph.obj,LV_OBJ_FLAG_HIDDEN);
}
static const char* chargeText(){
  if(current.charge==Charge::Charging)return "Charging";
  if(current.charge==Charge::NotCharging)return "Not charging";
  return "Charging state unknown";
}
static void stopTimer(lv_timer_t*&t){if(t){auto*old=t;t=nullptr;lv_timer_delete(old);}}
static void stopAll(){
  stopTimer(autoStartTimer);stopTimer(readTimer);stopTimer(pollTimer);stopTimer(blinkTimer);
  monitoring=false;warnings=WarningTracker{};
}
static void render(){
  retro::updateGlyph(glyph,icon());
  if(glyph.obj&&!shouldBlink())lv_obj_clear_flag(glyph.obj,LV_OBJ_FLAG_HIDDEN);
  if(!win)return;
  char b[96];
  const bool ready=sampleReady();
  if(ready){
    snprintf(b,sizeof(b),"%u%% estimated",unsigned(current.percent));networkLabel(level,b);
    snprintf(b,sizeof(b),"%u.%03u V (reported)",unsigned(current.mv/1000),unsigned(current.mv%1000));networkLabel(voltage,b);
    networkLabel(status,chargeText());
    lv_obj_set_width(fill,(344*int(current.percent))/100);
    lv_obj_set_style_bg_color(fill,lv_color_hex(current.percent<15&&current.charge==Charge::NotCharging?0xAA1515:0x222222),0);
  }else{
    networkLabel(level,"--%");
    if(hasRecord&&rawMv<=10000){
      snprintf(b,sizeof(b),"%lu.%03lu V (controller)",(unsigned long)(rawMv/1000),(unsigned long)(rawMv%1000));networkLabel(voltage,b);
    }else networkLabel(voltage,"Voltage unavailable");
    if(stage==Stage::Failed)networkLabel(status,failure);
    else if(stage==Stage::Reading&&!hasRecord)networkLabel(status,"Reading battery registers...");
    else if(hasRecord)networkLabel(status,"Battery reading unverified");
    else networkLabel(status,"No battery reading yet");
  }
  if(ready&&current.percent)lv_obj_clear_flag(fill,LV_OBJ_FLAG_HIDDEN);
  else lv_obj_add_flag(fill,LV_OBJ_FLAG_HIDDEN);
  const bool config=crowBatteryBus::configured();
  const char* hint=!config?"Unverified touch bus. No reads allowed.":
      stage==Stage::Failed?"Stopped until reboot. No automatic retries.":
      autoStartTimer?"Automatic monitor starts shortly after boot.":
      !fitted?(monitoring?"Automatic status, every 30s. Set Battery Fitted to enable alerts.":"Monitor off. Set Battery Fitted only if one is installed."):
      !ready&&hasRecord?(monitoring?"Reading outside accepted range; monitoring stays on.":"Reading outside accepted range. No charge estimate."):
      monitoring?"Monitoring every 30s. Charge and voltage are estimates.":
      hasRecord?"Last manual snapshot. Live alerts off.":"Read once or start monitoring for this session.";
  networkLabel(detail,hint);
  if(monitorBtn)networkLabel(lv_obj_get_child(monitorBtn,0),monitoring?"Stop Monitor":"Start Monitor");
  if(fittedBtn)networkLabel(lv_obj_get_child(fittedBtn,0),fitted?"Battery Fitted: Yes":"Battery Fitted: No");
  netDisable(readBtn,!config||stage==Stage::Failed||stage==Stage::Reading||monitoring);
  netDisable(monitorBtn,!config||stage==Stage::Failed||(!monitoring&&stage==Stage::Reading));
  netDisable(fittedBtn,stage==Stage::Failed||stage==Stage::Reading);
}
static void fail(const char*why){
  stopAll();stage=Stage::Failed;hasRecord=false;current=Sample{Result::Unavailable,0,0,Charge::Unknown};failure=why;render();
}
static void warnIfQualified(){
  if(!monitoring||!verified()){
    // Invalid or unconfirmed samples must break the consecutive-low count.
    warnings.update(Sample{});return;
  }
  const Warning w=warnings.update(current);
  if(w!=Warning::None){
    char b[80];snprintf(b,sizeof(b),w==Warning::Critical?"Battery critical (%u%% estimated). Save your work.":"Battery low (%u%% estimated). Connect power.",unsigned(current.percent));
    crowCoreEvents::post(crowCoreEvents::Source::System,b,true,true);
  }
}
static void readStep(lv_timer_t*){
  if(stage!=Stage::Reading||(!monitoring&&!win)){stopTimer(readTimer);return;}
  using namespace crowBatteryBus;
  const uint8_t reg=nextRegister;
  const ReadResult transport=readReg(reg,record[reg]);
  if(transport!=ReadResult::Ok){
    Serial.printf("[CroS Battery] reg 0x%02X: %s (err %d). Monitoring stopped until reboot.\n",unsigned(reg),describe(transport),lastError);
    fail(describe(transport));return;
  }
  if(++nextRegister<=9)return;
  stopTimer(readTimer);
  rawMv=uint32_t(record[4])|(uint32_t(record[5])<<8)|(uint32_t(record[6])<<16)|(uint32_t(record[7])<<24);
  rawPercent=record[8];rawCharge=record[9];hasRecord=true;
  current=decode(record);stage=Stage::Sampled;
  // A complete register read with an out-of-range voltage is not a bus
  // failure. This includes the user's USB-only reading, 4581 mV/100/code 2.
  // Do not expand the accepted battery range or infer battery presence.
  Serial.printf("[CroS Battery] %s: raw=%lu mV, raw percent=%u, charger code=%u; %s\n",
    monitoring?"Monitor":"Snapshot",(unsigned long)rawMv,unsigned(rawPercent),unsigned(rawCharge),
    current.result!=Result::Ready?"unverified reading":chargeText());
  warnIfQualified();render();
}
static void beginRead(){
  if(stage==Stage::Reading||stage==Stage::Failed||!crowBatteryBus::configured()||(!monitoring&&!win))return;
  stage=Stage::Reading;nextRegister=4;memset(record,0,sizeof(record));render();
  readTimer=lv_timer_create(readStep,kStepPeriodMs,nullptr);
  if(!readTimer)fail("Could not allocate read timer");
}
static void readBattery(lv_event_t*){if(!monitoring)beginRead();}
static void pollTick(lv_timer_t*){if(monitoring)beginRead();}
static void startMonitor(){
  if(monitoring||stage==Stage::Failed||stage==Stage::Reading||!crowBatteryBus::configured())return;
  stopTimer(autoStartTimer);
  monitoring=true;hasRecord=false;current=Sample{};warnings=WarningTracker{};
  pollTimer=lv_timer_create(pollTick,kMonitorPeriodMs,nullptr);
  blinkTimer=lv_timer_create(blinkTick,500,nullptr);
  if(!pollTimer||!blinkTimer){fail("Could not allocate monitor timers");return;}
  Serial.println("[CroS Battery] Monitor started for this boot, one sample every 30 seconds.");
  beginRead();
}
static void automaticStartTick(lv_timer_t*){
  // A manual Read Once may already be in progress; let it finish.
  if(stage==Stage::Reading)return;
  stopTimer(autoStartTimer);
  startMonitor();render();
}
// Called once under the UI lock after crowBoot::finish(). Only schedules a
// timer; never accesses the touch bus here, during setup, or in loop().
static void scheduleAutomatic(){
  if(autoStartTimer||monitoring||stage==Stage::Failed||!crowBatteryBus::configured())return;
  autoStartTimer=lv_timer_create(automaticStartTick,kAutoStartDelayMs,nullptr);
  if(!autoStartTimer){Serial.println("[CroS Battery] Automatic start timer unavailable; manual start remains available.");return;}
  Serial.printf("[CroS Battery] Automatic monitor scheduled in %lu ms.\n",(unsigned long)kAutoStartDelayMs);
  render();
}
static void toggleMonitor(lv_event_t*){
  if(stage==Stage::Failed||!crowBatteryBus::configured())return;
  if(monitoring){
    stopAll();stage=hasRecord?Stage::Sampled:Stage::Idle;
    Serial.println("[CroS Battery] Monitor stopped by user.");render();return;
  }
  startMonitor();
}
static void toggleFitted(lv_event_t*){
  if(stage==Stage::Reading||stage==Stage::Failed)return;
  fitted=!fitted;hasRecord=false;current=Sample{};stage=Stage::Idle;warnings=WarningTracker{};
  Serial.printf("[CroS Battery] Battery fitted (user setting): %s\n",fitted?"yes":"no");
  if(monitoring)beginRead();else render();
}
static void deleted(lv_event_t*e){
  if(lv_event_get_target(e)!=win)return;
  if(g_active_window==win)g_active_window=nullptr;
  if(!monitoring&&stage==Stage::Reading){stopTimer(readTimer);stage=hasRecord?Stage::Sampled:Stage::Idle;}
  win=level=voltage=status=fill=detail=readBtn=monitorBtn=fittedBtn=nullptr;
}
static lv_obj_t* box(lv_obj_t*p,int x,int y,int w,int h,uint32_t color,bool border){
  auto*o=lv_obj_create(p);lv_obj_set_pos(o,x,y);lv_obj_set_size(o,w,h);
  lv_obj_set_style_bg_color(o,lv_color_hex(color),0);lv_obj_set_style_bg_opa(o,LV_OPA_COVER,0);
  lv_obj_set_style_border_width(o,border?1:0,0);lv_obj_set_style_border_color(o,C_BLACK,0);
  lv_obj_set_style_radius(o,0,0);lv_obj_set_style_shadow_width(o,0,0);lv_obj_set_style_pad_all(o,0,0);
  lv_obj_clear_flag(o,LV_OBJ_FLAG_SCROLLABLE);lv_obj_clear_flag(o,LV_OBJ_FLAG_CLICKABLE);return o;
}
static void open(){
  if(win){set_active(win);return;}
  win=make_window("Battery Settings",277,80,470,414);
  lv_obj_add_event_cb(win,deleted,LV_EVENT_DELETE,nullptr);
  auto*art=retro::image(win,&crowBatteryArt::settings);lv_obj_set_pos(art,14,44);
  level=crowSuite::label(win,"--%",70,43,375,&lv_font_montserrat_24);
  auto*frame=box(win,70,78,348,24,0xF9F9F9,true);
  fill=box(frame,1,1,344,20,0x222222,false);
  voltage=crowSuite::label(win,"",70,110,375);
  status=crowSuite::label(win,"",70,138,375);
  detail=crowSuite::label(win,"",14,170,424);
  readBtn=crowCoreUI::button(win,"Read Once",14,237,207,38,readBattery);
  monitorBtn=crowCoreUI::button(win,"Start Monitor",235,237,207,38,toggleMonitor);
  fittedBtn=crowCoreUI::button(win,"Battery Fitted: No",14,286,428,38,toggleFitted);
  crowCoreUI::button(win,"Brightness",14,337,207,38,[](lv_event_t*){brightness::request(nullptr);});
  crowCoreUI::button(win,"Screensaver",235,337,207,38,[](lv_event_t*){crowDesktopTools::openSaver();});
  render();
}
static void createMenu(lv_obj_t*bar,lv_event_cb_t cb){
  retro::makeStatusIcon(glyph,bar,5,&crowBatteryArt::unknown,cb);
  Serial.printf("[CroS Battery] Host=%d SDA=%d SCL=%d configured=%s. No reads until desktop ready.\n",
                crowBatteryBus::kHost,crowBatteryBus::kTouchSda,crowBatteryBus::kTouchScl,crowBatteryBus::configured()?"yes":"no");
}
// No independent task can use the I2C bus.
static void service(){}
}
