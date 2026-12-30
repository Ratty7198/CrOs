#pragma once
#include "RetroArt.h"

// The raw artwork is compiled into flash. No SD card, PNG decoder, or separate framebuffer.
namespace retro {
static void setImage(lv_obj_t *obj,const lv_image_dsc_t *src) {
  if(!obj || !src) return;
#if LV_USE_IMAGE
  lv_image_set_src(obj,src);
#else
  // The background-image renderer also supports variable-backed images.
  lv_obj_set_size(obj,src->header.w,src->header.h);
  lv_obj_set_style_bg_image_src(obj,src,0);
  lv_obj_set_style_bg_image_tiled(obj,false,0);
  lv_obj_set_style_bg_image_opa(obj,LV_OPA_COVER,0);
#endif
}
static lv_obj_t *image(lv_obj_t *parent,const lv_image_dsc_t *src) {
#if LV_USE_IMAGE
  lv_obj_t *obj=lv_image_create(parent);
#else
  lv_obj_t *obj=lv_obj_create(parent);
  lv_obj_set_style_bg_opa(obj,LV_OPA_TRANSP,0);
  lv_obj_set_style_border_width(obj,0,0);
  lv_obj_set_style_radius(obj,0,0);
  lv_obj_set_style_pad_all(obj,0,0);
#endif
  setImage(obj,src);
  lv_obj_clear_flag(obj,LV_OBJ_FLAG_CLICKABLE);
  lv_obj_clear_flag(obj,LV_OBJ_FLAG_SCROLLABLE);
  return obj;
}
struct BarGlyph {
  lv_obj_t *obj=nullptr;
  const lv_image_dsc_t *current=nullptr;
};
static void updateGlyph(BarGlyph &g,const lv_image_dsc_t *src) {
  if(g.obj && src && g.current!=src) {
    g.current=src;
    setImage(g.obj,src);
  }
}
static lv_obj_t *statusButtons[6]={}; // Mesh, Wi-Fi, speaker, Bluetooth, Special, Battery
static lv_obj_t *menuFeedback=nullptr;
static void makeClockShortcut(lv_obj_t *clock,lv_event_cb_t launch,void *action){
  if(!clock)return;
  // Expand the clickable clock label without altering its text or clock service.
  lv_obj_set_style_pad_all(clock,4,0);
  lv_obj_add_flag(clock,LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(clock,launch,LV_EVENT_CLICKED,action);
}
static void layoutStatusIcons(lv_obj_t *clock) {
  if(!clock) return;
  // Independent anchors: clock is centred on the entire 1024px bar;
  // all status buttons are packed from the right, with Power outermost.
  lv_obj_align(clock,LV_ALIGN_CENTER,0,0);
  lv_obj_update_layout(clock);
  static constexpr unsigned rightToLeft[]={4,0,1,3,5,2};
  int inset=3;
  for(unsigned i:rightToLeft) {
    if(!statusButtons[i])continue;
    lv_obj_align(statusButtons[i],LV_ALIGN_RIGHT_MID,-inset,0);
    lv_obj_update_layout(statusButtons[i]);
    inset+=lv_obj_get_width(statusButtons[i])+2;
  }
  // Leave room for the clock even when it shows the longer startup string.
  // The existing feedback label uses dot truncation for long messages.
  if(menuFeedback){
    lv_obj_update_layout(menuFeedback);
    int available=lv_obj_get_x(clock)-lv_obj_get_x(menuFeedback)-8;
    lv_obj_set_width(menuFeedback,available>1?available:1);
  }
}
static void makeStatusIcon(BarGlyph &g,lv_obj_t *bar,unsigned slot,
                           const lv_image_dsc_t *src,lv_event_cb_t cb) {
  lv_obj_t *b=lv_button_create(bar);
  if(slot<sizeof(statusButtons)/sizeof(statusButtons[0])) statusButtons[slot]=b;
  lv_obj_set_pos(b,810+slot*40,0);
  lv_obj_set_size(b,36,28);
  lv_obj_set_style_bg_opa(b,LV_OPA_TRANSP,0);
  lv_obj_set_style_bg_color(b,lv_color_hex(0xDADADA),LV_STATE_PRESSED);
  lv_obj_set_style_bg_opa(b,LV_OPA_COVER,LV_STATE_PRESSED);
  lv_obj_set_style_border_width(b,0,0);
  lv_obj_set_style_radius(b,3,0);
  lv_obj_set_style_shadow_width(b,0,0);
  lv_obj_set_style_pad_all(b,0,0);
  lv_obj_clear_flag(b,LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_event_cb(b,cb,LV_EVENT_CLICKED,nullptr);
  g.obj=image(b,src);
  g.current=src;
  lv_obj_center(g.obj);
}
} // namespace retro
