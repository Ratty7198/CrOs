#pragma once
// CrowPanel V5.3: actual PWM backlight, using the initialized Elecrow board driver.
// Preview changes on the LVGL task. Save only on explicit confirmation; NVS I/O
// runs in the Arduino loop. No GPIO or LEDC reconfiguration is required.
#include <Preferences.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>

namespace brightness {
static constexpr uint8_t MIN_LEVEL=20, MAX_LEVEL=100;
static constexpr uint32_t PREVIEW_MS=20000;
static Preferences prefs;
static QueueHandle_t saveQueue=nullptr;
static bool available=false,prefsOk=false,requested=false,previewing=false;
static uint8_t saved=MAX_LEVEL,current=MAX_LEVEL;
static uint32_t deadline=0;
static lv_obj_t *win=nullptr,*slider=nullptr,*value=nullptr,*status=nullptr,*saveButton=nullptr;

static uint8_t clampLevel(int level) {
  return (uint8_t)(level<MIN_LEVEL?MIN_LEVEL:level>MAX_LEVEL?MAX_LEVEL:level);
}
static bool applyLevel(uint8_t level) {
  auto *backlight=g_board?g_board->getBacklight():nullptr;
  if(!backlight) return false;
  level=clampLevel(level);
  backlight->setBrightness((int)level);
  return backlight->getBrightness()==(int)level;
}
static void init() {
  auto *backlight=g_board?g_board->getBacklight():nullptr;
  if(!backlight) {
    Serial.println("Brightness: backlight driver unavailable.");
    return;
  }
  prefsOk=prefs.begin("crow-bright",false);
  saved=prefsOk?clampLevel(prefs.getUChar("level",MAX_LEVEL)):MAX_LEVEL;
  available=applyLevel(saved);
  if(!available){
    // Don't keep an unusable saved level if the driver rejects it.
    saved=MAX_LEVEL;
    available=applyLevel(MAX_LEVEL);
  }
  current=saved;
  if(prefsOk) saveQueue=xQueueCreate(1,sizeof(uint8_t));
  Serial.printf("Brightness: %u%% (%s)\n",(unsigned)current,
                available?"PWM ready":"driver unavailable");
}
static void setStatus(const char *s) {
  if(status) networkLabel(status,s);
}
static void updateValue() {
  if(value) {
    char buf[16];
    snprintf(buf,sizeof(buf),"%u%%",(unsigned)current);
    networkLabel(value,buf);
  }
#if LV_USE_SLIDER
  if(slider && lv_slider_get_value(slider)!=current)
    lv_slider_set_value(slider,current,LV_ANIM_OFF);
#endif
  netDisable(saveButton,!available || !previewing);
}
static bool restoreSaved() {
  previewing=false;
  if(!applyLevel(saved)) {
    // Full brightness is the safest recovery if the previous setting fails.
    if(applyLevel(MAX_LEVEL)) { saved=current=MAX_LEVEL; return true; }
    return false;
  }
  current=saved;
  return true;
}
static void preview(int level) {
  if(!available || !win) return;
  uint8_t desired=clampLevel(level);
  if(desired==current) return;
  if(!applyLevel(desired)) {
    bool restored=restoreSaved();
    updateValue();
    setStatus(restored?"Driver rejected brightness; restored previous level.":"Backlight driver did not accept brightness.");
    return;
  }
  current=desired;
  previewing=current!=saved;
  deadline=millis()+PREVIEW_MS;
  updateValue();
  setStatus(previewing?"Tap Keep & save within 20 seconds. Otherwise the old level returns.":"Previous brightness restored.");
}
#if LV_USE_SLIDER
static void sliderChanged(lv_event_t *e) {
  preview(lv_slider_get_value((lv_obj_t *)lv_event_get_target(e)));
}
#endif
static void presetCb(lv_event_t *e) {
  preview((int)(intptr_t)lv_event_get_user_data(e));
}
#if !LV_USE_SLIDER
static void stepCb(lv_event_t *e) {
  preview((int)current+(int)(intptr_t)lv_event_get_user_data(e));
}
#endif
static void saveCb(lv_event_t *) {
  if(!available || !previewing) return;
  saved=current;
  previewing=false;
  updateValue();
  if(saveQueue && xQueueOverwrite(saveQueue,&saved)==pdPASS)
    setStatus("Saving brightness...");
  else setStatus("Brightness kept for this session; flash storage unavailable.");
}
static void cancelCb(lv_event_t *) {
  bool restored=restoreSaved();
  updateValue();
  setStatus(restored?"Previous brightness restored.":"Backlight driver could not restore brightness.");
}
static void deleted(lv_event_t *e) {
  if(lv_event_get_target(e)!=win) return;
  if(previewing) restoreSaved();
  win=slider=value=status=saveButton=nullptr;
}
static void request(lv_event_t *) { requested=true; }
static void uiService(lv_timer_t *) {
  if(previewing && (int32_t)(millis()-deadline)>=0) {
    bool restored=restoreSaved();
    updateValue();
    setStatus(restored?"Preview timed out. Previous brightness restored.":"Backlight driver could not restore brightness.");
  }
  if(!requested) return;
  requested=false;
  if(g_menu_dropdown) { lv_obj_del(g_menu_dropdown); g_menu_dropdown=nullptr; }
  if(win) { set_active(win); return; }
  win=make_window("Display brightness",257,122,510,308);
  lv_obj_add_event_cb(win,deleted,LV_EVENT_DELETE,nullptr);
  if(!available) {
    make_label(win,"PWM backlight driver unavailable.",16,48,&lv_font_montserrat_16,C_BLACK);
    make_label(win,"Check the existing board backlight configuration.",16,84,&lv_font_montserrat_14,C_DARK);
    return;
  }
  make_label(win,"Backlight brightness",16,48,&lv_font_montserrat_16,C_BLACK);
  value=make_label(win,"",398,45,&lv_font_montserrat_24,C_BLACK);
#if LV_USE_SLIDER
  slider=lv_slider_create(win);
  lv_obj_set_size(slider,438,22);
  lv_obj_set_pos(slider,28,92);
  lv_slider_set_range(slider,MIN_LEVEL,MAX_LEVEL);
  lv_slider_set_value(slider,current,LV_ANIM_OFF);
  lv_obj_set_style_bg_color(slider,lv_color_hex(0x929C9C),0);
  lv_obj_set_style_bg_color(slider,lv_color_hex(0x477B79),LV_PART_INDICATOR);
  lv_obj_set_style_bg_color(slider,lv_color_hex(0xF5F3E9),LV_PART_KNOB);
  crowPlatinum::sliderStyle(slider);
  lv_obj_set_style_pad_all(slider,4,LV_PART_KNOB);
  lv_obj_add_event_cb(slider,sliderChanged,LV_EVENT_VALUE_CHANGED,nullptr);
#else
  netButton(win,"- 5%",28,83,208,42,stepCb,(void *)(intptr_t)-5);
  netButton(win,"+ 5%",254,83,208,42,stepCb,(void *)(intptr_t)5);
#endif
  static const uint8_t levels[]={25,50,75,100};
  static const char *labels[]={"25%","50%","75%","100%"};
  for(unsigned i=0;i<4;++i)
    netButton(win,labels[i],16+116*i,139,108,40,presetCb,(void *)(intptr_t)levels[i]);
  saveButton=netButton(win,"Keep & save",16,196,218,42,saveCb);
  netButton(win,"Restore previous",250,196,218,42,cancelCb);
  status=make_label(win,"Preview a level, then tap Keep & save.",16,249,&lv_font_montserrat_14,C_DARK);
  lv_obj_set_width(status,452);
  lv_label_set_long_mode(status,LV_LABEL_LONG_WRAP);
  updateValue();
}
static void startUi() { lv_timer_create(uiService,150,nullptr); }
static void service() {
  if(!saveQueue) return;
  uint8_t level=MAX_LEVEL;
  if(xQueueReceive(saveQueue,&level,0)!=pdPASS) return;
  if(level<MIN_LEVEL || level>MAX_LEVEL) return;
  bool ok=prefsOk && prefs.putUChar("level",level)==sizeof(uint8_t);
  if(!lvgl_port_lock(-1)) return;
  if(saved==level && !previewing)
    setStatus(ok?"Brightness saved.":"Brightness kept for this session; flash save failed.");
  lvgl_port_unlock();
}
} // namespace brightness
