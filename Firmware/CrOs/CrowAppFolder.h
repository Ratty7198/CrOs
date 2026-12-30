#pragma once
#include "CrowAppArt.h"
#include "CrowSuiteArt.h"
#include "CrowNativeDoomArt.h"
#include "CrowInkArt.h"
#include "CrowFieldArt.h"
#include "CrowFileArt.h"
#include "CrowPackage.h"
#include "CrowLauncherArt.h"

namespace crowCspUI { static void appendTiles(unsigned); static void launcherOpened(); static void launcherClosed(); }

// Use the existing desktop window manager and app action IDs.
// All LVGL calls run on the GUI task, via the Apps button event.
namespace crowFolder {
struct Item {
  const char *name;
  const lv_image_dsc_t *icon;
  intptr_t action;
};
static const Item items[] = {
  {"File Manager", &crowLauncherArt::files, 2},
  {"Text Pad",    &crowLauncherArt::textpad, 3},
  {"Calculator",  &crowInkArt::calc, 4},
  {"LoRa Comm",   &crowLauncherArt::lora, 7},
  {"Player",  &crowLauncherArt::player,  13},
  {"View",    &crowLauncherArt::view,    14},
  {"Paint",   &crowInkArt::paint,   15},
  {"Radio",   &crowLauncherArt::radio,   16},
  {"Term",    &crowLauncherArt::terminal,    17},
  {"Monitor", &crowLauncherArt::monitor, 18},
  {"Web",     &crowInkArt::web,      20},
  {"Mail",    &crowInkArt::mail,     21},
  {"Calendar",&crowLauncherArt::calendar, 22},
  {"Weather", &crowLauncherArt::weather,  23},
  {"Games",   &crowLauncherArt::games,    24},
  {"File Transfer", &crowLauncherArt::transfer, 26},
  {"Mesh Map", &crowFieldArt::map, 29},
  {"Find", &crowFieldArt::find, 30},
  {"LoRa Monitor", &crowFieldArt::monitor, 31},
  {"Contacts", &crowLauncherArt::contacts, 32},
  {"Recorder", &crowFieldArt::recorder, 33},
  {"Spreadsheet", &crowFieldArt::sheet, 34},
  {"FTP Client", &crowLauncherArt::transfer, 39},
  {"PDF Viewer", &crowLauncherArt::pdf, 41},
};
static lv_obj_t *window=nullptr,*panel=nullptr;
static lv_event_cb_t launchCb=nullptr;
static const Item doomItem={"DOOM",&crowNativeDoomArt::icon,25};
static const Item* app(unsigned id){
  if(id==25)return &doomItem; // Package catalogue metadata, not an Applications tile.
  for(const auto&i:items)if((unsigned)i.action==id)return &i;
  return nullptr;
}
static void deleted(lv_event_t *e){
  if(lv_event_get_target(e)==window){
    if(g_active_window==window)g_active_window=nullptr;
    window=panel=nullptr;crowCspUI::launcherClosed();
  }
}
static lv_obj_t* tile(const char*name,const lv_image_dsc_t*art,unsigned pos,lv_event_cb_t action,intptr_t id){
  lv_obj_t *b=lv_button_create(panel);
  lv_obj_set_size(b,112,96);
  lv_obj_set_pos(b,5+(pos%5)*116,5+(pos/5)*98);
  lv_obj_set_style_bg_opa(b,LV_OPA_TRANSP,0);
  lv_obj_set_style_bg_color(b,C_TITLE_ACTIVE,LV_STATE_PRESSED);
  lv_obj_set_style_bg_opa(b,LV_OPA_COVER,LV_STATE_PRESSED);
  lv_obj_set_style_border_width(b,0,0);
  lv_obj_set_style_shadow_width(b,0,0);
  lv_obj_set_style_radius(b,5,0);
  lv_obj_set_style_pad_all(b,0,0);
  lv_obj_remove_flag(b,LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_event_cb(b,action,LV_EVENT_CLICKED,(void*)id);

  lv_obj_t *icon=retro::image(b,art);
  static constexpr int ICON_SLOT=48,ICON_TOP=8;
  int nativeW=art->header.w,nativeH=art->header.h;
#if LV_USE_IMAGE
  int extent=nativeW>nativeH?nativeW:nativeH;
  if(extent>0&&extent!=ICON_SLOT){
    lv_image_set_pivot(icon,nativeW/2,nativeH/2);
    lv_image_set_scale(icon,256*ICON_SLOT/extent);
  }
#endif
  lv_obj_align(icon,LV_ALIGN_TOP_MID,0,ICON_TOP+(ICON_SLOT-nativeH)/2);
  lv_obj_t *label=lv_label_create(b);
  lv_label_set_text(label,name);
  lv_obj_set_style_text_font(label,&lv_font_montserrat_14,0);
  lv_obj_set_style_text_color(label,C_BLACK,0);
  lv_obj_set_style_text_align(label,LV_TEXT_ALIGN_CENTER,0);
  lv_obj_set_width(label,108);
  lv_label_set_long_mode(label,LV_LABEL_LONG_WRAP);
  lv_obj_align(label,LV_ALIGN_TOP_MID,0,60);
  lv_obj_remove_flag(label,LV_OBJ_FLAG_CLICKABLE);
  lv_obj_remove_flag(label,LV_OBJ_FLAG_SCROLLABLE);
  return b;
}
static void render(){
  if(!window||!panel||!launchCb)return;
  lv_obj_clean(panel);
  unsigned pos=0;
  for(const auto&i:items)if(crowPackage::enabled(i.action)||(i.action==24&&crowPackage::enabled(25)))tile(i.name,i.icon,pos++,launchCb,i.action);
  crowCspUI::appendTiles(pos);
  lv_obj_scroll_to_y(panel,0,LV_ANIM_OFF);
}
static void refresh(){if(window)render();}
static void open(lv_event_cb_t launch){
  if(window){
    launchCb=launch;
    set_active(window);crowCspUI::launcherOpened();return;
  }
  launchCb=launch;
  window=make_window("Applications",202,65,620,350);
  lv_obj_add_event_cb(window,deleted,LV_EVENT_DELETE,nullptr);
  panel=lv_obj_create(window);
  lv_obj_set_size(panel,596,298);lv_obj_set_pos(panel,5,32);
  lv_obj_set_style_bg_color(panel,crowPlatinum::panel,0);
  lv_obj_set_style_bg_opa(panel,LV_OPA_COVER,0);
  lv_obj_set_style_border_width(panel,0,0);
  lv_obj_set_style_border_color(panel,C_BLACK,0);
  lv_obj_set_style_radius(panel,4,0);lv_obj_set_style_pad_all(panel,0,0);
  lv_obj_add_flag(panel,LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_scroll_dir(panel,LV_DIR_VER);lv_obj_set_scrollbar_mode(panel,LV_SCROLLBAR_MODE_AUTO);
  lv_obj_remove_flag(panel,LV_OBJ_FLAG_CLICKABLE);
  render();crowCspUI::launcherOpened();
}
} // namespace crowFolder
