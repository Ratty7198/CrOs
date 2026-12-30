#pragma once
// CroS startup overlay. Include after RetroVisual.h and lock_ui/unlock_ui.
// No new display buffer, files or changes to radio setup.
#include <esp_heap_caps.h>
#include "CrowBootArt.h"

namespace crowBoot {
static lv_obj_t *overlay=nullptr, *track=nullptr, *fill=nullptr;
static uint16_t *logoPixels=nullptr;
static lv_image_dsc_t logoDesc{};
static unsigned current=0;
static uint32_t bootAt=0;
// Time from first boot overlay to 100%, followed by a short completed hold.
// Slow startup services naturally extend the duration.
static constexpr uint32_t MIN_FILL_MS=4500,HOLD_MS=600,START_HOLD_MS=200,FRAME_MS=50;
static constexpr int BAR_W=252,BAR_H=13,INNER_W=BAR_W-4, INNER_H=BAR_H-4;
static constexpr int LOGO_X=(1024-crowBootArt::width)/2, LOGO_Y=205;
static constexpr int BAR_X=(1024-BAR_W)/2, BAR_Y=LOGO_Y+crowBootArt::height+28;

static bool decode(){
  if(logoPixels)return true;
  logoPixels=(uint16_t*)heap_caps_malloc(crowBootArt::pixels*sizeof(uint16_t),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
  if(!logoPixels)return false;
  size_t pos=0;
  for(size_t i=0;i+2<sizeof(crowBootArt::rle);i+=3){
    unsigned count=crowBootArt::rle[i];
    uint16_t v=uint16_t(crowBootArt::rle[i+1])|(uint16_t(crowBootArt::rle[i+2])<<8);
    if(!count||count>crowBootArt::pixels-pos){heap_caps_free(logoPixels);logoPixels=nullptr;return false;}
    for(unsigned j=0;j<count;++j)logoPixels[pos++]=v;
  }
  if(pos!=crowBootArt::pixels){heap_caps_free(logoPixels);logoPixels=nullptr;return false;}
  logoDesc=retro_art::imageDescriptor((const uint8_t*)logoPixels,crowBootArt::width,crowBootArt::height,
          crowBootArt::width*sizeof(uint16_t),LV_COLOR_FORMAT_RGB565,crowBootArt::pixels*sizeof(uint16_t));
  return true;
}
static lv_obj_t *rect(lv_obj_t *parent,int x,int y,int w,int h,uint32_t rgb,int radius){
  auto *obj=lv_obj_create(parent);
  lv_obj_remove_style_all(obj);
  lv_obj_set_pos(obj,x,y);
  lv_obj_set_size(obj,w,h);
  lv_obj_set_style_bg_color(obj,lv_color_hex(rgb),0);
  lv_obj_set_style_bg_opa(obj,LV_OPA_COVER,0);
  lv_obj_set_style_radius(obj,radius,0);
  lv_obj_set_style_pad_all(obj,0,0);
  lv_obj_remove_flag(obj,LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_remove_flag(obj,LV_OBJ_FLAG_CLICKABLE);
  return obj;
}
static void begin(){
  if(overlay)return;
  bool art=decode(); // PSRAM; no LVGL calls outside the existing UI lock.
  lock_ui();
  overlay=rect(lv_layer_top(),0,0,1024,600,0x000000,0);
  lv_obj_add_flag(overlay,LV_OBJ_FLAG_CLICKABLE); // Swallow taps during startup.
  lv_obj_move_foreground(overlay);
  if(art){
    auto *logo=retro::image(overlay,&logoDesc);
    lv_obj_set_pos(logo,LOGO_X,LOGO_Y);
  }else{
    auto *logo=lv_label_create(overlay);
    lv_label_set_text(logo,"CroS");
    lv_obj_set_style_text_font(logo,&lv_font_montserrat_24,0);
    lv_obj_set_style_text_color(logo,lv_color_hex(0xEEEEEE),0);
    lv_obj_align(logo,LV_ALIGN_TOP_MID,0,LOGO_Y+35);
    Serial.println("[CroS boot] Logo PSRAM unavailable; continuing with text.");
  }
  // Flat white border and fill; black well, no gradients or rounded ends.
  track=rect(overlay,BAR_X,BAR_Y,BAR_W,BAR_H,0xFFFFFF,0);
  auto *well=rect(track,2,2,INNER_W,INNER_H,0x000000,0);
  fill=rect(well,0,0,1,INNER_H,0xFFFFFF,0);
  current=5;
  bootAt=millis();
  lv_obj_set_width(fill,INNER_W*current/100);
  unlock_ui();
  Serial.println("[CroS boot] 5% display ready");
  delay(START_HOLD_MS); // Permit existing LVGL task to show the first frame.
}
static void paintProgress(unsigned percent){
  lock_ui();
  current=percent;
  lv_obj_set_width(fill,INNER_W*current/100);
  unlock_ui();
}
static void step(unsigned percent,const char *stage){
  if(!overlay)return;
  if(percent>100)percent=100;
  if(percent<current)percent=current;
  const unsigned initial=current;
  const uint32_t elapsed=millis()-bootAt;
  const uint32_t scheduled=MIN_FILL_MS*percent/100;
  const uint32_t duration=elapsed<scheduled?scheduled-elapsed:0;
  // Only animate up to the latest completed real startup milestone.
  // Yield outside the LVGL lock; never force a panel refresh.
  if(duration && percent>initial){
    unsigned segments=(duration+FRAME_MS-1)/FRAME_MS;
    if(segments>percent-initial)segments=percent-initial;
    const uint32_t started=millis();
    for(unsigned i=1;i<=segments;++i){
      uint32_t due=duration*i/segments;
      uint32_t passed=millis()-started;
      if(due>passed)delay(due-passed);
      paintProgress(initial+(percent-initial)*i/segments);
    }
  }else if(percent>initial)paintProgress(percent);
  Serial.printf("[CroS boot] %u%% %s\n",current,stage);
}
static void finish(){
  if(!overlay)return;
  step(100,"desktop ready");
  delay(HOLD_MS);
  lock_ui();
  lv_obj_del(overlay);
  overlay=track=fill=nullptr;
  if(logoPixels){
    lv_image_cache_drop(&logoDesc);
    heap_caps_free(logoPixels);
    logoPixels=nullptr;
  }
  logoDesc={};
  current=0;
  bootAt=0;
  unlock_ui();
}
} // namespace crowBoot
