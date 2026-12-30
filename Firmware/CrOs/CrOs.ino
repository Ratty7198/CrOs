/*
  CrowPanel Advanced V5.9 - CrowPanel Advance 10.1" ESP32-P4 V1.3
  Original mid-1990s-inspired desktop (not Apple system software).

  Target: Elecrow CrowPanel Advance 10.1" ESP32-P4, V1.2/V1.3 hardware
  Display: 1024x600, EK79007 MIPI-DSI
  Touch: GT911
  Framework: Arduino + LVGL 9.1 + Elecrow ESP32_Display_Panel

  This build adds original pixel artwork, selectable wallpapers and compact status icons.
  Includes the working V4.1 MeshCore Channels stability fix.
  Touch input is provided by the panel's LVGL input driver.
*/

#include "board_config.h"
#include <Arduino.h>
#include <WiFiClientSecure.h> // CrowSuite TLS support, before PNGdec
#include <lwip/sockets.h> // SD Transfer
#include <lwip/inet.h>
#include <esp_random.h>
#include <esp_err.h>
#include <esp_system.h>
#include <esp_ldo_regulator.h>
#include "esp_panel_drivers_conf.h"
#include "esp_panel_board_custom_conf.h"
#include "ESP_Panel_Library.h"
#include <lvgl.h>
#include "lvgl_port.h"
#include "RetroVisual.h"
#include "CrowVolumeArt.h"
#include "CrowPlatinum.h"

using namespace esp_panel::board;

static Board *g_board = nullptr;
static lv_obj_t *g_desktop = nullptr;
static lv_obj_t *g_window_layer = nullptr;
static lv_obj_t *g_menu_dropdown = nullptr;
static lv_obj_t *g_clock_label = nullptr;
static lv_obj_t *g_active_window = nullptr;

static const lv_color_t C_DESKTOP = lv_color_hex(0x526B7A);
static const lv_color_t C_PLATINUM = lv_color_hex(0xFFFFFF);
static const lv_color_t C_LIGHT = lv_color_hex(0xF9F9F9);
static const lv_color_t C_DARK = lv_color_hex(0x535353);
static const lv_color_t C_BLACK = lv_color_hex(0x161616);
static const lv_color_t C_TITLE_ACTIVE = lv_color_hex(0xDDDDDD);
static const lv_color_t C_TITLE_INACTIVE = lv_color_hex(0xE7E7E7);
static const lv_color_t C_LABEL_BG = lv_color_hex(0x202020);

#include "CrowWindowRegistry.h"
static void lock_ui()   { lvgl_port_lock(-1); }
static void unlock_ui() { lvgl_port_unlock(); }

static void set_active(lv_obj_t *win) {
  if (!win) return;
  if(g_active_window && g_active_window!=win) {
    lv_obj_t *oldBar=lv_obj_get_child(g_active_window,0);
    if(oldBar) crowPlatinum::title(oldBar,false);
  }
  g_active_window = win;
  lv_obj_t *bar=lv_obj_get_child(win,0);
  if(bar) crowPlatinum::title(bar,true);
  lv_obj_move_foreground(win);
}

static void close_window_cb(lv_event_t *e) {
  lv_obj_t *win = (lv_obj_t *)lv_event_get_user_data(e);
  if (win) {
    if (g_active_window == win) g_active_window = nullptr;
    lv_obj_del(win);
  }
}

static void drag_window_cb(lv_event_t *e) {
  lv_obj_t *win = (lv_obj_t *)lv_event_get_user_data(e);
  lv_event_code_t code = lv_event_get_code(e);
  if (!win) return;

  if (code == LV_EVENT_PRESSED) {
    set_active(win);
  } else if (code == LV_EVENT_PRESSING) {
    lv_indev_t *indev = lv_event_get_indev(e);
    if (!indev) return;
    lv_point_t vect;
    lv_indev_get_vect(indev, &vect);
    int x = constrain((int)lv_obj_get_x(win) + vect.x, 0, max(0, 1024 - (int)lv_obj_get_width(win)));
    int y = constrain((int)lv_obj_get_y(win) + vect.y, 0, max(0, 547 - (int)lv_obj_get_height(win)));
    lv_obj_set_pos(win, x, y);
  }
}

static lv_obj_t *make_label(lv_obj_t *parent, const char *txt,
                            int x, int y, const lv_font_t *font,
                            lv_color_t color) {
  lv_obj_t *l = lv_label_create(parent);
  lv_label_set_text(l, txt);
  lv_obj_set_style_text_font(l, font, 0);
  lv_obj_set_style_text_color(l, color, 0);
  lv_obj_set_pos(l, x, y);
  return l;
}

static lv_obj_t *make_window_with_close(const char *title, int x, int y, int w, int h, lv_event_cb_t closeAction) {
  lv_obj_t *win = lv_obj_create(g_window_layer);
  lv_obj_set_size(win, w, h);
  lv_obj_set_pos(win, x, y);
  lv_obj_set_style_bg_color(win, C_PLATINUM, 0);
  lv_obj_set_style_bg_opa(win, LV_OPA_COVER, 0);
  lv_obj_set_style_border_color(win, C_BLACK, 0);
  lv_obj_set_style_border_width(win, 2, 0);
  lv_obj_set_style_radius(win, 3, 0);
  lv_obj_set_style_shadow_width(win, 8, 0);
  lv_obj_set_style_shadow_color(win, C_BLACK, 0);
  lv_obj_set_style_shadow_opa(win, LV_OPA_30, 0);
  lv_obj_set_style_pad_all(win, 5, 0);
  crowPlatinum::frame(win);
  lv_obj_set_scrollbar_mode(win, LV_SCROLLBAR_MODE_OFF);
  lv_obj_clear_flag(win, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_flag(win, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(win, [](lv_event_t *e) {
    if (lv_event_get_code(e) == LV_EVENT_PRESSED)
      set_active((lv_obj_t *)lv_event_get_target(e));
  }, LV_EVENT_PRESSED, NULL);

  lv_obj_t *bar = lv_obj_create(win);
  lv_obj_set_size(bar, w - 14, 28);
  lv_obj_set_pos(bar, 0, 0);
  lv_obj_set_style_bg_color(bar, C_TITLE_ACTIVE, 0);
  lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, 0);
  lv_obj_set_style_border_color(bar, C_DARK, 0);
  lv_obj_set_style_border_width(bar, 1, 0);
  lv_obj_set_style_radius(bar, 0, 0);
  lv_obj_set_style_pad_all(bar, 0, 0);
  lv_obj_add_flag(bar, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_clear_flag(bar, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_event_cb(bar, drag_window_cb, LV_EVENT_PRESSED, win);
  lv_obj_add_event_cb(bar, drag_window_cb, LV_EVENT_PRESSING, win);

  crowPlatinum::title(bar,true);
  crowPlatinum::titleDetails(bar,w-14);

  lv_obj_t *close = lv_button_create(bar);
  lv_obj_set_size(close, 24, 24);
  lv_obj_align(close, LV_ALIGN_RIGHT_MID, -3, 0);
  lv_obj_set_style_radius(close, 0, 0);
  lv_obj_set_style_bg_color(close, C_LIGHT, 0);
  lv_obj_set_style_shadow_width(close,0,0);
  lv_obj_set_style_pad_all(close,0,0);
  lv_obj_set_style_border_color(close, C_BLACK, 0);
  lv_obj_set_style_border_width(close, 1, 0);
  crowPlatinum::closeButton(close);
  lv_obj_add_event_cb(close, closeAction ? closeAction : close_window_cb, LV_EVENT_CLICKED, win);
  lv_obj_t *cross = lv_label_create(close);
  lv_label_set_text(cross, "X");
  lv_obj_set_style_text_color(cross,C_BLACK,0);
  lv_obj_set_style_text_font(cross,&lv_font_montserrat_16,0);
  lv_obj_center(cross);

  lv_obj_t *t = lv_label_create(bar);
  lv_label_set_text(t, title);
  lv_obj_set_style_text_color(t, C_BLACK, 0);
  lv_obj_set_style_text_font(t, &lv_font_montserrat_16, 0);
  crowPlatinum::titleLabel(t,w-14,title);

  crowWindows::add(win,close,title);
  set_active(win);
  return win;
}
static lv_obj_t *make_window(const char *title, int x, int y, int w, int h) { return make_window_with_close(title,x,y,w,h,nullptr); }
static void add_text(lv_obj_t *parent, const char *txt, int x, int y) {
  lv_obj_t *l = lv_label_create(parent);
  lv_label_set_text(l, txt);
  lv_obj_set_style_text_color(l, C_BLACK, 0);
  lv_obj_set_style_text_font(l, &lv_font_montserrat_16, 0);
  lv_obj_set_pos(l, x, y);
}

#include "CrowAccessPrefs.h"
#include "CrowInput.h"
#include "WifiControl.h"
#include "MeshMessenger.h"
#include "Appearance.h"
#include "Brightness.h"
#include "SDStorage.h"
#define CROWPLAYER_MP3 1 // ESP8266Audio library; set 0 for native WAV-only.
#include "SoundControl.h"
#include "CrowPlayerUI.h"
#define CROWVIEW_JPEG 1 // optional JPEGDEC library
#define CROWVIEW_PNG 1  // optional PNGdec library
#define CROWTERM_SSH 1  // optional LibSSH-ESP32; set to 1 after installing
#include "CrowApps.h"
#undef lv_textarea_create
#if LV_USE_KEYBOARD
#undef lv_keyboard_create
#endif
#undef lv_obj_add_flag
//#undef lv_obj_clear_flag
#define CROW_BT_HID 1

#ifdef local
#undef local
#endif

#include <BLEDevice.h>
#include "CrowNativeDoom.h"
#include "CrowTransfer.h"
#include "CrowBluetooth.h"
#include "CrowInputSettings.h"
#include "CrowMenuBar.h"
#include "CrowAppFolder.h"
#include "CrowSystemFolder.h"
#include "CrowSuite.h"
#include "CrowCspUI.h"
#include "CrowStorageApplet.h"
#include "CrowFieldApps.h"
#include "CrowFileAssociations.h"
#include "CrowUtilityUI.h"
#include "CrowCoreUI.h"
#include "CrowScreenshot.h"
#include "CrowDesktopTools.h"
#include "CrowBattery.h"
#include "CrowTrashUI.h"
#include "CrowBackup.h"
#include "CrowBoot.h"

#include "CrowAbout.h"
static void open_about() { crowAbout::open(); }

static void open_simpletext() { storage::requestNote(nullptr); }

static void open_calculator() {
  lv_obj_t *w = make_window("Calculator", 350, 150, 290, 320);
  static const char *btns[] = {
    "7","8","9","+",
    "4","5","6","-",
    "1","2","3","x",
    "C","0","=","/"
  };
  lv_obj_t *display = lv_label_create(w);
  lv_label_set_text(display, "0");
  lv_obj_set_style_text_font(display, &lv_font_montserrat_24, 0);
  lv_obj_set_style_text_color(display, C_BLACK, 0);
  lv_obj_align(display, LV_ALIGN_TOP_RIGHT, -12, 42);
  lv_obj_t *grid = lv_obj_create(w);
  lv_obj_set_size(grid, 250, 190);
  lv_obj_set_pos(grid, 10, 82);
  lv_obj_set_style_bg_opa(grid, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(grid, 0, 0);
  lv_obj_set_style_pad_all(grid, 0, 0);
  lv_obj_set_layout(grid, LV_LAYOUT_GRID);
  static lv_coord_t cols[] = {LV_GRID_FR(1),LV_GRID_FR(1),LV_GRID_FR(1),LV_GRID_FR(1),LV_GRID_TEMPLATE_LAST};
  static lv_coord_t rows[] = {LV_GRID_FR(1),LV_GRID_FR(1),LV_GRID_FR(1),LV_GRID_FR(1),LV_GRID_TEMPLATE_LAST};
  lv_obj_set_grid_dsc_array(grid, cols, rows);
  for (int i=0;i<16;i++) {
    lv_obj_t *b = lv_button_create(grid);
    lv_obj_set_grid_cell(b, LV_GRID_ALIGN_STRETCH, i%4, 1,
                            LV_GRID_ALIGN_STRETCH, i/4, 1);
    lv_obj_set_style_radius(b, 0, 0);
    lv_obj_set_style_bg_color(b, C_PLATINUM, 0);
    lv_obj_set_style_border_color(b, C_DARK, 0);
    lv_obj_set_style_border_width(b, 1, 0);
    crowPlatinum::button(b);
    lv_obj_t *l = lv_label_create(b);
    lv_label_set_text(l, btns[i]);
    lv_obj_set_style_text_color(l, C_BLACK, 0);
    lv_obj_center(l);
  }
  add_text(w, "Calculator layout preview", 10, 275);
}

static void open_control_panel() {
  lv_obj_t *w=make_window("Control Panel",260,32,500,486);
  struct Item {const lv_image_dsc_t *icon; const char *label; lv_event_cb_t cb;};
  const Item items[]={
    {&retro_art::icon_appearance,"Desktop appearance",appearance::request},
    {&retro_art::icon_control,"Display brightness",brightness::request},
    {&retro_art::icon_wifi,"Wi-Fi settings",networkMenuCb},
    {&crowSystemArt::lora,"LoRa Settings",mesh::settingsCb}, {&retro_art::icon_disk,"SD Card settings",storage::requestSettings},
    {&crowVolumeArt::icon_sound,"Sound settings",crowSound::request},
    {&retro_art::icon_control,"Keyboard & Bluetooth",crowInputSettings::request}
  };
  for(unsigned i=0;i<sizeof(items)/sizeof(items[0]);++i) {
    int y=44+i*61;
    lv_obj_t *ico=retro::image(w,items[i].icon);
    lv_obj_set_pos(ico,20,y);
    netButton(w,items[i].label,94,y+6,360,44,items[i].cb);
  }
}

static void open_disk() { storage::request(nullptr); }

static void menu_hide() {
  if (g_menu_dropdown) {
    lv_obj_del(g_menu_dropdown);
    g_menu_dropdown = nullptr;
  }
}

static void menu_item_cb(lv_event_t *e) {
  const intptr_t which = (intptr_t)lv_event_get_user_data(e);
  menu_hide();
  if (!crowPackage::enabled(which) && !(which==24&&crowPackage::enabled(25))) return;
  if (which == 36) crowUtilityUI::disk::open();
  if (which == 37) crowUtilityUI::task::open();
  if (which == 38) crowUtilityUI::net::open();
  if (which == 39) crowUtilityUI::ftp::open();
  if (which == 40) crowUtilityUI::packages::open();
  if (which == 41) crowPdf::open();
  if (which == 42) crowCoreUI::clipboard::open();
  if (which == 43) crowCoreUI::history::open(true);
  if (which == 44) crowCoreUI::startup::open();
  if (which == 45) crowCoreUI::history::open(false);
  if (which == 46) crowCoreUI::clipboard::copyField(false);
  if (which == 47) crowCoreUI::clipboard::copyField(true);
  if (which == 48) crowCoreUI::clipboard::pasteField();
  if (which == 50) crowDesktopTools::openAccess();
  if (which == 51) crowDesktopTools::openSaver();
  if (which == 52) crowDesktopTools::showSaver();
  if (which == 53) crowScreenshot::begin();
  if (which == 54) crowDesktopTools::askRestart(-1);
  if (which == 55) crowBackup::open();
  if (which == 56) crowBattery::open();
  if (which == 49) {crowCoreUI::clipboard::clearText();crowCoreUI::say("Text clipboard cleared.");}
  if (which == 1) open_about();
  if (which == 2) open_disk();
  if (which == 3) open_simpletext();
  if (which == 4) open_calculator();
  if (which == 5) open_control_panel();
  if (which == 6) open_network_panel();
  if (which == 7) mesh::open();
  if (which == 8) mesh::openSettings();
  if (which == 9) appearance::request(nullptr);
  if (which == 10) brightness::request(nullptr);
  if (which == 11) storage::requestSettings(nullptr);
  if (which == 35) crowStorageApplet::open();
  if (which == 12) crowSound::request(nullptr);
  if (which == 13) crowPlayer::open();
  if (which == 14) crowApps::view::open();
  if (which == 15) crowApps::paint::open();
  if (which == 16) crowApps::radio::open();
  if (which == 17) crowApps::term::open();
  if (which == 18) crowApps::monitor::open();
  if (which == 19) crowInputSettings::open();
  if (which == 27) crowBluetoothSettings::open();
  if (which == 20) crowSuite::web::open();
  if (which == 21) crowSuite::mail::open();
  if (which == 22) crowSuite::calendar::open();
  if (which == 23) crowSuite::weather::open();
  if (which == 24) crowSuite::games::open();
  if (which == 26) crowTransfer::open();
  if (which == 25) crowNativeDoom::open();
  if (which == 29) crowFieldApps::open(crowFieldApps::App::Map);
  if (which == 30) crowFieldApps::open(crowFieldApps::App::Find);
  if (which == 31) crowFieldApps::open(crowFieldApps::App::Monitor);
  if (which == 32) crowFieldApps::open(crowFieldApps::App::Contacts);
  if (which == 33) crowFieldApps::open(crowFieldApps::App::Recorder);
  if (which == 34) crowFieldApps::open(crowFieldApps::App::Sheet);
}

static void show_menu(lv_obj_t *anchor, const char *items[], int count,
                      const int actions[]) {
  menu_hide();
  lv_obj_t *menu = lv_obj_create(g_desktop);
  g_menu_dropdown = menu;
  lv_obj_set_size(menu, 230, count * 38 + 10);
  lv_obj_set_pos(menu, min(794,(int)lv_obj_get_x(anchor)), 29);
  lv_obj_set_style_bg_color(menu, C_PLATINUM, 0);
  lv_obj_set_style_bg_opa(menu, LV_OPA_COVER, 0);
  lv_obj_set_style_border_color(menu, C_BLACK, 0);
  lv_obj_set_style_border_width(menu, 1, 0);
  lv_obj_set_style_radius(menu, 5, 0);
  lv_obj_set_style_pad_all(menu, 4, 0);
  lv_obj_clear_flag(menu, LV_OBJ_FLAG_SCROLLABLE);
  for (int i=0;i<count;i++) {
    lv_obj_t *b = lv_button_create(menu);
    lv_obj_set_size(b, 218, 34);
    lv_obj_set_pos(b, 0, i*36);
    lv_obj_set_style_bg_color(b, C_PLATINUM, 0);
    lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(b,C_TITLE_ACTIVE,LV_STATE_PRESSED);
    lv_obj_set_style_shadow_width(b,0,0);
    lv_obj_set_style_border_width(b, 0, 0);
    lv_obj_set_style_radius(b, 0, 0);
    lv_obj_add_event_cb(b, menu_item_cb, LV_EVENT_CLICKED, (void *)(intptr_t)actions[i]);
    lv_obj_t *l = lv_label_create(b);
    lv_label_set_text(l, items[i]);
    lv_obj_set_style_text_color(l, C_BLACK, 0);
    lv_obj_set_style_text_font(l,&lv_font_montserrat_14,0);
    lv_obj_align(l, LV_ALIGN_LEFT_MID, 8, 0);
    if(actions[i]==53){auto*ico=retro::image(b,&crowDesktopArt::screenshot);lv_obj_align(ico,LV_ALIGN_RIGHT_MID,-5,0);}
  }
}

static void system_menu_cb(lv_event_t *) {
  menu_hide();
  crowSystemFolder::open(menu_item_cb);
}
static void apps_menu_cb(lv_event_t *) {
  menu_hide();
  crowFolder::open(menu_item_cb);
}

static void edit_menu_cb(lv_event_t *e) {
  const char *items[]={"Copy field text","Cut field text","Paste text","Clipboard","Clear text clipboard"};
  const int actions[]={46,47,48,42,49};
  show_menu((lv_obj_t*)lv_event_get_target(e),items,5,actions);
}
static void special_menu_cb(lv_event_t*e){
  const char*items[]={"Screensaver","Screenshot","Restart..."};const int actions[]={52,53,54};
  show_menu((lv_obj_t*)lv_event_get_target(e),items,3,actions);
}
static void notices_menu_cb(lv_event_t*){menu_hide();crowCoreUI::history::open(true);}
static lv_obj_t* make_menu_button(const char *txt, int x, int width,
                             lv_event_cb_t cb) {
  lv_obj_t *b = lv_button_create(g_desktop);
  lv_obj_set_size(b, width, 28);
  lv_obj_set_pos(b, x, 0);
  lv_obj_set_style_bg_color(b, C_PLATINUM, 0);
  lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
  lv_obj_set_style_bg_color(b,C_TITLE_ACTIVE,LV_STATE_PRESSED);
  lv_obj_set_style_shadow_width(b,0,0);
  lv_obj_set_style_border_width(b, 0, 0);
  lv_obj_set_style_radius(b, 0, 0);
  lv_obj_set_style_pad_all(b, 0, 0);
  lv_obj_clear_flag(b, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, NULL);
  lv_obj_t *l = lv_label_create(b);
  lv_label_set_text(l, txt);
  lv_obj_set_style_text_color(l, C_BLACK, 0);
  lv_obj_set_style_text_font(l, &lv_font_montserrat_16, 0);
  lv_obj_center(l);
  return l;
}

static void icon_event_cb(lv_event_t *e) {
  const intptr_t id = (intptr_t)lv_event_get_user_data(e);
  menu_hide();
  if (id == 1) open_disk();
  if (id == 2) open_simpletext();
  if (id == 3) open_calculator();
  if (id == 4) open_control_panel();
  if (id == 5) mesh::open();
  if (id == 6) open_network_panel();
  if (id == 7) appearance::request(nullptr);
  if (id == 8) crowUtilityUI::disk::open();
  if (id == 9) crowTrash::open();
}

static lv_obj_t *make_desktop_icon(const lv_image_dsc_t *art, const char *name,
                              int x, int y, intptr_t id) {
  lv_obj_t *b=lv_button_create(g_desktop);
  lv_obj_set_size(b,132,106);
  lv_obj_set_pos(b,x,y);
  lv_obj_set_style_bg_opa(b,LV_OPA_TRANSP,0);
  lv_obj_set_style_bg_color(b,C_LABEL_BG,LV_STATE_PRESSED);
  lv_obj_set_style_bg_opa(b,LV_OPA_30,LV_STATE_PRESSED);
  lv_obj_set_style_border_width(b,0,0);
  lv_obj_set_style_shadow_width(b,0,0);
  lv_obj_set_style_radius(b,4,0);
  lv_obj_set_style_pad_all(b,0,0);
  lv_obj_clear_flag(b,LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_event_cb(b,icon_event_cb,LV_EVENT_CLICKED,(void *)id);

  lv_obj_t *ico=retro::image(b,art);
  lv_obj_set_size(ico,art->header.w,art->header.h);
  lv_obj_align(ico,LV_ALIGN_TOP_MID,0,4);
  lv_obj_t *label=lv_label_create(b);
  lv_label_set_text(label,name);
  lv_obj_set_width(label,100);
  lv_label_set_long_mode(label,LV_LABEL_LONG_WRAP);
  lv_obj_set_style_text_align(label,LV_TEXT_ALIGN_CENTER,0);
  lv_obj_set_style_text_font(label,&lv_font_montserrat_14,0);
  lv_obj_set_style_text_color(label,C_BLACK,0);
  lv_obj_set_style_bg_color(label,lv_color_white(),0);
  lv_obj_set_style_bg_opa(label,LV_OPA_COVER,0);
  lv_obj_set_style_border_color(label,C_BLACK,0);
  lv_obj_set_style_border_width(label,1,0);
  lv_obj_set_style_radius(label,4,0);
  lv_obj_set_style_pad_all(label,3,0);
  // Resolve the image geometry first, then place the label below its bounds.
  lv_obj_update_layout(b);
  lv_obj_align_to(label,ico,LV_ALIGN_OUT_BOTTOM_MID,0,10);
  lv_obj_clear_flag(label,LV_OBJ_FLAG_CLICKABLE);
  return label;
}

static void build_desktop() {
  g_desktop = lv_screen_active();
  lv_obj_set_style_bg_color(g_desktop, C_DESKTOP, 0);
  lv_obj_set_style_bg_opa(g_desktop, LV_OPA_COVER, 0);
  lv_obj_set_style_pad_all(g_desktop, 0, 0);
  lv_obj_clear_flag(g_desktop,LV_OBJ_FLAG_SCROLLABLE);
  appearance::apply();

  // Menu bar
  lv_obj_t *menubar = lv_obj_create(g_desktop);
  lv_obj_set_size(menubar, 1024, 29);
  lv_obj_set_pos(menubar, 0, 0);
  lv_obj_set_style_bg_color(menubar, C_PLATINUM, 0);
  lv_obj_set_style_bg_opa(menubar, LV_OPA_COVER, 0);
  lv_obj_set_style_border_width(menubar, 1, 0);
  lv_obj_set_style_border_color(menubar,C_BLACK,0);
  lv_obj_set_style_border_side(menubar,LV_BORDER_SIDE_BOTTOM,0);
  lv_obj_set_style_radius(menubar, 0, 0);
  lv_obj_set_style_pad_all(menubar, 0, 0);
  lv_obj_clear_flag(menubar, LV_OBJ_FLAG_SCROLLABLE);

  crowBar::makeAppsMenu(g_desktop,apps_menu_cb);
  make_menu_button("System",87,80,system_menu_cb);
  make_menu_button("Edit",167,44,edit_menu_cb);
  // Fixed label; unread markers stay inside the Alerts window.
  crowCoreUI::badge=make_menu_button("Alerts",211,64,notices_menu_cb);
  lv_obj_align(crowCoreUI::badge,LV_ALIGN_LEFT_MID,6,0);
  crowCoreUI::feedback=make_label(g_desktop,"",284,7,&lv_font_montserrat_12,C_DARK);
  lv_obj_set_width(crowCoreUI::feedback,140);
  lv_label_set_long_mode(crowCoreUI::feedback,LV_LABEL_LONG_DOT);
  retro::menuFeedback=crowCoreUI::feedback;

  g_clock_label = lv_label_create(menubar);
  lv_label_set_text(g_clock_label, "Time not synced");
  lv_obj_set_style_text_color(g_clock_label, C_BLACK, 0);
  lv_obj_set_style_text_font(g_clock_label, &lv_font_montserrat_14, 0);
  retro::makeClockShortcut(g_clock_label,menu_item_cb,(void*)(intptr_t)22);
  lv_obj_align(g_clock_label, LV_ALIGN_CENTER, 0, 0);

  createNetworkMenu(menubar);
  mesh::createMenu(menubar);
  crowSound::createMenu(menubar);
  crowBar::createBluetoothMenu(menubar,[](lv_event_t*){menu_hide();crowBluetoothSettings::request(nullptr);});
  static retro::BarGlyph specialGlyph;
  retro::makeStatusIcon(specialGlyph,menubar,4,&crowDesktopArt::power,special_menu_cb);
  crowBattery::createMenu(menubar,[](lv_event_t*){menu_hide();crowBattery::open();});
  retro::layoutStatusIcons(g_clock_label);

  // Desktop: storage only. Communications remain in Applications and on the clock bar.
  // Dedicated 48px INT Disk artwork, always visible.
  make_desktop_icon(&crowVolumeArt::icon_int_disk,"INT Disk",868,50,8);
  lv_obj_t *extDiskLabel=make_desktop_icon(&crowVolumeArt::icon_ext_disk,"Ext Disk",868,166,1);
  // Keep make_desktop_icon label alignment; only attach SD visibility here.
  storage::attachDesktopLabel(extDiskLabel);
  auto*trashLabel=make_desktop_icon(&crowDesktopArt::trashEmpty,"Trash",868,465,9);
  crowTrash::attach(lv_obj_get_child(lv_obj_get_parent(trashLabel),0));

  // Bottom status strip
  lv_obj_t *status = lv_obj_create(g_desktop);
  lv_obj_set_size(status, 1024, 24);
  lv_obj_align(status, LV_ALIGN_BOTTOM_MID, 0, 0);
  lv_obj_set_style_bg_color(status, C_PLATINUM, 0);
  lv_obj_set_style_bg_opa(status, LV_OPA_COVER, 0);
  lv_obj_set_style_border_width(status, 1, 0);
  lv_obj_set_style_border_color(status,C_BLACK,0);
  lv_obj_set_style_border_side(status,LV_BORDER_SIDE_TOP,0);
  lv_obj_set_style_radius(status, 0, 0);
  lv_obj_t *s = lv_label_create(status);
  lv_label_set_text(s, "CrowPanel Advanced  |  ESP32-P4  |  1024 x 600");
  lv_obj_set_style_text_color(s, C_BLACK, 0);
  lv_obj_set_style_text_font(s, &lv_font_montserrat_12, 0);
  lv_obj_center(s);

  g_window_layer = lv_obj_create(g_desktop);
  lv_obj_set_size(g_window_layer, 1024, 547);
  lv_obj_set_pos(g_window_layer, 0, 29);
  lv_obj_set_style_bg_opa(g_window_layer, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(g_window_layer, 0, 0);
  lv_obj_set_style_pad_all(g_window_layer, 0, 0);
  lv_obj_set_style_radius(g_window_layer,0,0);
  lv_obj_clear_flag(g_window_layer, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_clear_flag(g_window_layer, LV_OBJ_FLAG_CLICKABLE);

  // Boot directly to the desktop. No modal welcome window.
  appearance::startUi();
  brightness::startUi();
  crowFileAssociations::init();
  crowPdf::startUi();
  storage::startUi();
  crowStorageApplet::startUi();
  crowSound::startUi();
  crowPlayer::startUi();
  crowApps::startUi();
  crowSuite::startUi();
  crowFieldApps::startUi();
  crowUtilityUI::startUi();
  crowCspUI::startUi();
  crowTransfer::startUi();
  crowNativeDoom::startUi();
  crowBluetooth::startUi();
  crowInputSettings::startUi();
  // Masked credentials remain ineligible even when Show is toggled on.
  crowCoreUI::clipboard::privateField=[](lv_obj_t*f){return f==netPass||f==mesh::channelKeyBox;};
  crowCoreUI::begin();
  crowFolder::launchCb=menu_item_cb;
  crowCspUI::launcherMessage=crowCoreUI::say;
  crowDesktopTools::begin();
  crowTrash::begin();crowBackup::begin();
  using crowCoreEvents::Source;
  switch(esp_reset_reason()){
    case ESP_RST_PANIC:crowCoreEvents::post(Source::System,"Previous reset: panic",true,true);break;
    case ESP_RST_INT_WDT:case ESP_RST_TASK_WDT:case ESP_RST_WDT:crowCoreEvents::post(Source::System,"Previous reset: watchdog",true,true);break;
    case ESP_RST_BROWNOUT:crowCoreEvents::post(Source::System,"Previous reset: brownout",true,true);break;
    case ESP_RST_SW:crowCoreEvents::post(Source::System,"Software restart");break;
    case ESP_RST_POWERON:crowCoreEvents::post(Source::System,"Power-on boot");break;
    default:crowCoreEvents::post(Source::System,"Other reset reason");break;
  }
}

void setup() {
  Serial.begin(115200);
  delay(300);

  Serial.println();
  Serial.println("CrowPanel Advanced V5.9");
  Serial.println("Starting ESP32-P4 display and touch...");

  // The Elecrow V1.2/V1.3 board requires the MIPI D-PHY rail.
  esp_ldo_channel_handle_t ldo3 = NULL;
  esp_ldo_channel_config_t ldo3_cfg = {
    .chan_id = 3,
    .voltage_mv = 2500
  };
  esp_err_t err = esp_ldo_acquire_channel(&ldo3_cfg, &ldo3);
  if (err != ESP_OK) {
    Serial.printf("LDO3 warning: %s\n", esp_err_to_name(err));
  }

  // The board driver configures EK79007 display and GT911 touch.
  g_board = new Board();
  if (!g_board) {
    Serial.println("ERROR: Could not allocate board driver.");
    while (true) delay(1000);
  }
  if (!g_board->init()) {
    Serial.println("ERROR: Board init failed.");
    while (true) delay(1000);
  }
  // Required for Elecrow's anti-tearing LVGL port.
#if defined(LVGL_PORT_AVOID_TEARING_MODE) && LVGL_PORT_AVOID_TEARING_MODE
  g_board->getLCD()->configFrameBufferNumber(LVGL_PORT_DISP_BUFFER_NUM);
#endif
  if (!g_board->begin()) {
    Serial.println("ERROR: Board begin failed.");
    while (true) delay(1000);
  }

  Serial.println("Display and touch initialised.");
  lvgl_port_init(g_board->getLCD(), g_board->getTouch());
  Serial.println("LVGL initialised.");
  crowBoot::begin();

  crowAccess::init();
  crowInput::init();
  appearance::init();
  brightness::init();
  crowBoot::step(20,"preferences loaded");
  crowStartupPrefs::init();
  storage::init();
  crowStorageApplet::init();
  crowBoot::step(36,"disk service initialised");
  crowSound::init();
  crowBoot::step(49,"audio service initialised");
  crowApps::init();
  crowSuiteNet::initTlsMemory();
  crowSuite::init();
  crowPackage::init();
  crowBoot::step(65,"apps initialised");
  lock_ui();
  build_desktop();
  unlock_ui();
  crowBoot::step(78,"desktop built");

  Serial.println("CrowPanel desktop ready.");
  setenv("TZ", NETWORK_TZ, 1);
  tzset();
  networkInit(crowStartupPrefs::autoWiFi());
  crowBoot::step(89,"Wi-Fi configured");
  mesh::begin();
  crowBoot::step(96,"LoRa service initialised");
  crowBluetooth::init();
  crowBoot::finish();
  lock_ui();
  crowBattery::scheduleAutomatic();
  unlock_ui();
}

void loop() {
  crowBattery::service();
  crowDesktopTools::service();
  crowStartupPrefs::service();
  crowInput::service();
  crowBluetooth::service();
  appearance::service();
  brightness::service();
  storage::service();
  crowPdf::service();
  crowCsp::service();
  crowApps::service();
  crowSuite::service();
  networkService();
  delay(40);
}
