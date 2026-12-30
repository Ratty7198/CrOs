#pragma once
#include "CrowSystemArt.h"
#include "CrowInkArt.h"
#include "CrowFieldArt.h"
#include "CrowFileArt.h"
#include "CrowSystemFolderArt.h"
#include "CrowCoreArt.h"
#include "CrowDesktopArt.h"
#include "CrowBatteryArt.h"

// A separate, single-instance folder. Reuse the desktop window manager,
// native 48px art, existing System action IDs and the Applications tile style.
namespace crowSystemFolder {
struct Item {
  const char *name;
  const lv_image_dsc_t *icon;
  intptr_t action;
};
static const Item items[] = {
  {"Accessibility",         &crowDesktopArt::accessibility,       50},
  {"Alerts",                &crowCoreArt::notifications,          43},
  {"Appearance",            &crowSystemFolderArt::appearance,  9},
  {"Battery Settings",               &crowBatteryArt::settings,            56},
  {"Bluetooth",             &crowSystemFolderArt::bluetooth,  27},
  {"Brightness",            &crowSystemFolderArt::brightness, 10},
  {"Clipboard",             &crowCoreArt::clipboard,             42},
  {"Disk Settings",         &crowSystemFolderArt::disk,       11},
  {"Disk Usage",            &crowSystemFolderArt::diskUsage,  35},
  {"Keyboard",              &crowSystemFolderArt::keyboard,   19},
  {"LoRa Settings",         &crowSystemFolderArt::lora,        8},
  {"Network Utility",       &crowSystemFolderArt::network,        38},
  {"Package Manager",       &crowSystemFolderArt::packages,       40},
  {"Screensaver",           &crowDesktopArt::screensaver,         51},
  {"Sound settings",        &crowSystemFolderArt::sound,      12},
  {"Startup Manager",       &crowCoreArt::startup,                44},
  {"System Backup",         &crowDesktopArt::backup,              55},
  {"System Information",    &crowSystemFolderArt::about,       1},
  {"System Log",            &crowCoreArt::log,                    45},
  {"Task Manager",          &crowSystemFolderArt::task,       37},
  {"Wi-Fi settings",        &crowSystemFolderArt::wifi,        6}
};
static constexpr unsigned GRID_COLUMNS=5,GRID_ROWS=5;
static_assert(sizeof(items)/sizeof(items[0])<=GRID_COLUMNS*GRID_ROWS,"System folder: expand the grid or add pagination");
static lv_obj_t *window=nullptr;
static void deleted(lv_event_t *e) {
  if(lv_event_get_target(e)==window) {
    if(g_active_window==window)g_active_window=nullptr;
    window=nullptr;
  }
}

static void open(lv_event_cb_t launch) {
  if(window) {
    set_active(window);
    return;
  }
  window=make_window("System",202,42,620,448);
  lv_obj_add_event_cb(window,deleted,LV_EVENT_DELETE,nullptr);

  lv_obj_t *panel=lv_obj_create(window);
  lv_obj_set_size(panel,596,396);
  lv_obj_set_pos(panel,5,32);
  lv_obj_set_style_bg_color(panel,crowPlatinum::panel,0);
  lv_obj_set_style_bg_opa(panel,LV_OPA_COVER,0);
  lv_obj_set_style_border_width(panel,0,0);
  lv_obj_set_style_border_color(panel,C_BLACK,0);
  lv_obj_set_style_radius(panel,4,0);
  lv_obj_set_style_pad_all(panel,0,0);
  // Preserve the compact five-wide window; scroll to additional rows.
  lv_obj_add_flag(panel,LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_scroll_dir(panel,LV_DIR_VER);
  lv_obj_set_scrollbar_mode(panel,LV_SCROLLBAR_MODE_AUTO);
  lv_obj_add_flag(panel,LV_OBJ_FLAG_CLICKABLE);

  for(unsigned i=0;i<sizeof(items)/sizeof(items[0]);++i) {
    const Item &item=items[i];
    lv_obj_t *tile=lv_button_create(panel);
    lv_obj_set_size(tile,112,96);
    lv_obj_set_pos(tile,5+(i%GRID_COLUMNS)*116,5+(i/GRID_COLUMNS)*98);
    lv_obj_set_style_bg_opa(tile,LV_OPA_TRANSP,0);
    lv_obj_set_style_bg_color(tile,C_TITLE_ACTIVE,LV_STATE_PRESSED);
    lv_obj_set_style_bg_opa(tile,LV_OPA_COVER,LV_STATE_PRESSED);
    lv_obj_set_style_border_width(tile,0,0);
    lv_obj_set_style_shadow_width(tile,0,0);
    lv_obj_set_style_radius(tile,5,0);
    lv_obj_set_style_pad_all(tile,0,0);
    lv_obj_remove_flag(tile,LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(tile,launch,LV_EVENT_CLICKED,(void*)item.action);

    lv_obj_t *icon=retro::image(tile,item.icon);
    // All System icons are native 48x48; no run-time scaling is required.
    lv_obj_align(icon,LV_ALIGN_TOP_MID,0,8);
    lv_obj_t *label=lv_label_create(tile);
    lv_label_set_text(label,item.name);
    lv_obj_set_style_text_font(label,&lv_font_montserrat_14,0);
    lv_obj_set_style_text_color(label,C_BLACK,0);
    lv_obj_set_style_text_align(label,LV_TEXT_ALIGN_CENTER,0);
    lv_obj_set_width(label,108);
    lv_label_set_long_mode(label,LV_LABEL_LONG_WRAP);
    lv_obj_align(label,LV_ALIGN_TOP_MID,0,60);
    lv_obj_remove_flag(label,LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(label,LV_OBJ_FLAG_SCROLLABLE);
  }
}
} // namespace crowSystemFolder
