#pragma once
// V5.2: solid white/black backgrounds as a workaround for color-dependent panel flicker.
// All UI changes take place on the LVGL task;
// Preferences writes happen from the Arduino loop.
#include <Preferences.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>

namespace appearance {
struct Theme {
  const char *name;
  const lv_image_dsc_t *tile;
  uint32_t background;
};
static const Theme themes[]={
  {"Harbor",&retro_art::tile_harbor,0x526B7A},
  {"Graphite",&retro_art::tile_graphite,0x555E65},
  {"Lagoon",&retro_art::tile_lagoon,0x386F6B},
  {"Sandstone",&retro_art::tile_sandstone,0x897965},
  {"Paper",nullptr,0xFFFFFF},
  {"Ink",nullptr,0x000000}
};
static constexpr uint8_t themeCount=sizeof(themes)/sizeof(themes[0]);
static Preferences prefs;
static QueueHandle_t choiceQueue=nullptr;
static bool prefsOk=false, requested=false;
static constexpr uint8_t paperTheme=4;
static uint8_t current=paperTheme;
static bool textured=false;
struct WallpaperChoice { uint8_t theme; uint8_t texture; };
static_assert(sizeof(WallpaperChoice)==2,"Wallpaper queue item size");
static lv_obj_t *textureBox=nullptr;
static lv_obj_t *win=nullptr,*status=nullptr;
static lv_obj_t *swatches[themeCount]={};
static void init() {
  prefsOk=prefs.begin("crow-ui",false);
  if(prefsOk) {
    // Use new keys so the first V5.2 boot is white even if a flickering
    // wallpaper was previously saved. Old V5.1 preferences remain untouched.
    current=prefs.getUChar("wall52",paperTheme);
    if(current>=themeCount) current=paperTheme;
    textured=themes[current].tile && prefs.getUChar("texture52",0)==1;
    choiceQueue=xQueueCreate(1,sizeof(WallpaperChoice));
  }
}
static void setTile(lv_obj_t *obj,const Theme &theme) {
  const bool useTexture=textured && theme.tile;
  lv_obj_set_style_bg_image_src(obj,useTexture?theme.tile:nullptr,0);
  lv_obj_set_style_bg_image_opa(obj,useTexture?LV_OPA_COVER:LV_OPA_TRANSP,0);
  lv_obj_set_style_bg_image_tiled(obj,useTexture,0);
}
static void apply() {
  if(!g_desktop) return;
  const Theme &t=themes[current];
  lv_obj_set_style_bg_color(g_desktop,lv_color_hex(t.background),0);
  // Remove the image source entirely in solid mode; no bitmap tiling or
  // fine pixel dithering on the desktop. No new framebuffer allocated.
  setTile(g_desktop,t);
  lv_obj_invalidate(g_desktop);
}
static void setStatus(const char *s) {
  if(status) networkLabel(status,s);
}
static void updateSelection() {
  for(uint8_t i=0;i<themeCount;++i) {
    if(!swatches[i]) continue;
    lv_obj_set_style_border_color(swatches[i],
        i==current?lv_color_hex(0x2D7373):lv_color_hex(0x939B9E),0);
    lv_obj_set_style_border_width(swatches[i],i==current?3:1,0);
  }
}
static void updateSamples() {
  // Reflect the selected display mode in each small swatch, too.
  for(uint8_t i=0;i<themeCount;++i) {
    if(!swatches[i]) continue;
    lv_obj_t *sample=lv_obj_get_child(swatches[i],0);
    if(!sample) continue;
    setTile(sample,themes[i]);
  }
}
static void saveChoice() {
  WallpaperChoice choice{current,(uint8_t)(textured?1:0)};
  if(choiceQueue && xQueueOverwrite(choiceQueue,&choice)==pdPASS)
    setStatus("Saving wallpaper...");
  else setStatus("Wallpaper set for this session; flash storage unavailable.");
}
static void updateTextureBox() {
  if(!textureBox) return;
  if(themes[current].tile) lv_obj_clear_state(textureBox,LV_STATE_DISABLED);
  else lv_obj_add_state(textureBox,LV_STATE_DISABLED);
  if(textured) lv_obj_add_state(textureBox,LV_STATE_CHECKED);
  else lv_obj_clear_state(textureBox,LV_STATE_CHECKED);
}
static void textureChanged(lv_event_t *e) {
  if(!themes[current].tile) return;
  bool value=lv_obj_has_state((lv_obj_t *)lv_event_get_target(e),LV_STATE_CHECKED);
  if(value==textured) return;
  textured=value;
  apply();
  updateSamples();
  saveChoice();
}
static void selected(lv_event_t *e) {
  uint8_t i=(uint8_t)(uintptr_t)lv_event_get_user_data(e);
  if(i>=themeCount || i==current) return;
  current=i;
  if(!themes[current].tile) textured=false;
  apply();
  updateTextureBox();
  updateSamples();
  updateSelection();
  saveChoice();
}
static void deleted(lv_event_t *e) {
  if(lv_event_get_target(e)!=win) return;
  win=status=textureBox=nullptr;
  for(auto &s:swatches) s=nullptr;
}
static void request(lv_event_t *) { requested=true; }
static void uiService(lv_timer_t *) {
  if(!requested) return;
  requested=false;
  if(g_menu_dropdown) { lv_obj_del(g_menu_dropdown); g_menu_dropdown=nullptr; }
  if(win) { set_active(win); return; }
  win=make_window("Desktop appearance",160,100,704,325);
  lv_obj_add_event_cb(win,deleted,LV_EVENT_DELETE,nullptr);
  make_label(win,"Select a wallpaper",12,40,&lv_font_montserrat_16,C_BLACK);
  for(uint8_t i=0;i<themeCount;++i) {
    lv_obj_t *b=lv_button_create(win);
    swatches[i]=b;
    lv_obj_set_pos(b,12+110*i,69);
    lv_obj_set_size(b,104,140);
    lv_obj_set_style_bg_color(b,lv_color_hex(0xECEDE5),0);
    lv_obj_set_style_bg_opa(b,LV_OPA_COVER,0);
    lv_obj_set_style_shadow_width(b,0,0);
    lv_obj_set_style_pad_all(b,0,0);
    lv_obj_set_style_radius(b,3,0);
    lv_obj_clear_flag(b,LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(b,selected,LV_EVENT_CLICKED,(void *)(uintptr_t)i);
    lv_obj_t *sample=lv_obj_create(b);
    lv_obj_set_size(sample,84,96);
    lv_obj_align(sample,LV_ALIGN_TOP_MID,0,7);
    lv_obj_set_style_bg_color(sample,lv_color_hex(themes[i].background),0);
    setTile(sample,themes[i]);
    lv_obj_set_style_border_width(sample,0,0);
    lv_obj_set_style_pad_all(sample,0,0);
    lv_obj_set_style_radius(sample,0,0);
    lv_obj_clear_flag(sample,LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(sample,LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t *label=lv_label_create(b);
    lv_label_set_text(label,themes[i].name);
    lv_obj_set_style_text_font(label,&lv_font_montserrat_14,0);
    lv_obj_set_style_text_color(label,C_BLACK,0);
    lv_obj_align(label,LV_ALIGN_BOTTOM_MID,0,-7);
    lv_obj_clear_flag(label,LV_OBJ_FLAG_CLICKABLE);
  }
  textureBox=lv_checkbox_create(win);
  lv_checkbox_set_text(textureBox,"Textured wallpaper (untick if screen flickers)");
  lv_obj_set_pos(textureBox,12,221);
  lv_obj_set_style_text_font(textureBox,&lv_font_montserrat_14,0);
  lv_obj_set_style_text_color(textureBox,C_BLACK,0);
  updateTextureBox();
  lv_obj_add_event_cb(textureBox,textureChanged,LV_EVENT_VALUE_CHANGED,nullptr);
  status=make_label(win,choiceQueue?"Wallpaper is saved automatically.":"Session only: wallpaper storage unavailable.",
                    12,260,&lv_font_montserrat_14,C_DARK);
  lv_obj_set_width(status,650);
  lv_label_set_long_mode(status,LV_LABEL_LONG_WRAP);
  updateSelection();
}
static void startUi() { lv_timer_create(uiService,150,nullptr); }
static void service() {
  if(!choiceQueue) return;
  WallpaperChoice choice{};
  if(xQueueReceive(choiceQueue,&choice,0)!=pdPASS ||
     choice.theme>=themeCount || choice.texture>1) return;
  bool ok=false;
  if(prefsOk) {
    // Restore both choices after boot, without touching existing Wi-Fi or Mesh NVS.
    bool wallOk=prefs.putUChar("wall52",choice.theme)==sizeof(uint8_t);
    bool textureOk=prefs.putUChar("texture52",choice.texture)==sizeof(uint8_t);
    ok=wallOk && textureOk;
  }
  if(!lvgl_port_lock(-1)) return;
  if(current==choice.theme && textured==(choice.texture!=0))
    setStatus(ok?"Wallpaper saved.":"Wallpaper set for this session; flash save failed.");
  lvgl_port_unlock();
}
} // namespace appearance
