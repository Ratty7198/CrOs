#pragma once
// CroS Inkline: original, high-contrast desktop chrome. App geometry,
// window lifetime, drag/close events and image sizes are unchanged.
namespace crowPlatinum {
static const lv_color_t ink=lv_color_hex(0x161616);
static const lv_color_t edge=lv_color_hex(0x202020);
static const lv_color_t highlight=lv_color_hex(0xFFFFFF);
static const lv_color_t panel=lv_color_hex(0xFFFFFF);
static const lv_color_t accent=lv_color_hex(0x202020);
static void flat(lv_obj_t *obj,uint32_t color,lv_style_selector_t selector=0) {
  lv_obj_set_style_bg_color(obj,lv_color_hex(color),selector);
  lv_obj_set_style_bg_grad_dir(obj,LV_GRAD_DIR_NONE,selector);
  lv_obj_set_style_bg_opa(obj,LV_OPA_COVER,selector);
}
static void frame(lv_obj_t *win) {
  // Retain 2px border and 5px content inset to respect every app's coordinates.
  flat(win,0xFFFFFF);
  lv_obj_set_style_border_color(win,ink,0);
  lv_obj_set_style_border_width(win,2,0);
  lv_obj_set_style_radius(win,7,0);
  lv_obj_set_style_outline_width(win,0,0);
  lv_obj_set_style_shadow_width(win,0,0);
}
static void title(lv_obj_t *bar,bool active) {
  if(!bar)return;
  flat(bar,active?0xFFFFFF:0xEEEEEE);
  lv_obj_set_style_border_color(bar,active?ink:lv_color_hex(0x808080),0);
  lv_obj_set_style_border_width(bar,1,0);
  lv_obj_set_style_border_side(bar,LV_BORDER_SIDE_BOTTOM,0);
  lv_obj_set_style_radius(bar,0,0);
}
static void titleDetails(lv_obj_t *bar,int) {
  // No wallpaper-like stripes or gradient; the title sits on a flat strip.
  lv_obj_set_style_bg_image_src(bar,nullptr,0);
  lv_obj_set_style_bg_image_opa(bar,LV_OPA_TRANSP,0);
  lv_obj_set_style_bg_image_tiled(bar,false,0);
}
static void titleLabel(lv_obj_t *label,int barWidth,const char *) {
  // Left-aligned label leaves the circular right-side close target clear.
  // Dot truncation is driven by LVGL font metrics, rather than guessing.
  const int width=barWidth>52?barWidth-52:32;
  lv_obj_set_width(label,width);
  lv_label_set_long_mode(label,LV_LABEL_LONG_DOT);
  lv_obj_set_style_text_align(label,LV_TEXT_ALIGN_LEFT,0);
  lv_obj_set_style_text_color(label,ink,0);
  lv_obj_set_style_bg_opa(label,LV_OPA_TRANSP,0);
  lv_obj_set_style_border_width(label,0,0);
  lv_obj_set_style_pad_all(label,0,0);
  lv_obj_align(label,LV_ALIGN_LEFT_MID,8,0);
  lv_obj_remove_flag(label,LV_OBJ_FLAG_CLICKABLE);
  lv_obj_remove_flag(label,LV_OBJ_FLAG_SCROLLABLE);
}
static void button(lv_obj_t *obj) {
  flat(obj,0xFFFFFF);
  flat(obj,0xDDDDDD,LV_STATE_PRESSED);
  flat(obj,0xEFEFEF,LV_STATE_DISABLED);
  lv_obj_set_style_border_color(obj,edge,0);
  lv_obj_set_style_border_color(obj,ink,LV_STATE_PRESSED);
  lv_obj_set_style_border_color(obj,lv_color_hex(0xAAAAAA),LV_STATE_DISABLED);
  lv_obj_set_style_border_width(obj,1,0);
  lv_obj_set_style_outline_width(obj,0,0);
  lv_obj_set_style_radius(obj,4,0);
  lv_obj_set_style_shadow_width(obj,0,0);
}
static void closeButton(lv_obj_t *obj) {
  button(obj);
  lv_obj_set_style_radius(obj,LV_RADIUS_CIRCLE,0);
}
static void field(lv_obj_t *obj) {
  flat(obj,0xFFFFFF);
  lv_obj_set_style_border_color(obj,edge,0);
  lv_obj_set_style_border_width(obj,1,0);
  lv_obj_set_style_border_color(obj,ink,LV_STATE_FOCUSED);
  lv_obj_set_style_radius(obj,3,0);
  lv_obj_set_style_outline_width(obj,0,0);
}
#if LV_USE_SLIDER
static void sliderStyle(lv_obj_t *slider) {
  flat(slider,0xE4E4E4,LV_PART_MAIN);
  lv_obj_set_style_border_color(slider,ink,LV_PART_MAIN);
  lv_obj_set_style_border_width(slider,1,LV_PART_MAIN);
  lv_obj_set_style_radius(slider,3,LV_PART_MAIN);
  flat(slider,0x202020,LV_PART_INDICATOR);
  lv_obj_set_style_radius(slider,2,LV_PART_INDICATOR);
  flat(slider,0xFFFFFF,LV_PART_KNOB);
  lv_obj_set_style_border_color(slider,ink,LV_PART_KNOB);
  lv_obj_set_style_border_width(slider,2,LV_PART_KNOB);
  lv_obj_set_style_radius(slider,3,LV_PART_KNOB);
  lv_obj_set_style_outline_width(slider,0,LV_PART_KNOB);
}
#endif
static void checkboxStyle(lv_obj_t *obj) {
  flat(obj,0xFFFFFF,LV_PART_INDICATOR);
  lv_obj_set_style_border_color(obj,ink,LV_PART_INDICATOR);
  lv_obj_set_style_border_width(obj,1,LV_PART_INDICATOR);
  lv_obj_set_style_radius(obj,3,LV_PART_INDICATOR);
  flat(obj,0x202020,LV_PART_INDICATOR|LV_STATE_CHECKED);
}
} // namespace crowPlatinum
