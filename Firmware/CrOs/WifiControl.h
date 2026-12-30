#pragma once

// Included after the desktop's make_window() and add_text() helpers.
// All Wi-Fi / Preferences calls run from the Arduino loop task.
// LVGL widgets are accessed from its callbacks or while holding its port lock.
#include <WiFi.h>
#include <Preferences.h>
#include <time.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>

// The successful Wi-Fi test used this reset pulse. Set to 0 to test
// using only the Arduino ESP-Hosted driver's own reset handling.
#ifndef CROWPANEL_MANUAL_C6_RESET
#define CROWPANEL_MANUAL_C6_RESET 1
#endif

// UK local time (GMT/BST), including automatic daylight-saving transitions.
static constexpr char NETWORK_TZ[] = "GMT0BST,M3.5.0/1,M10.5.0/2";
static constexpr unsigned MAX_SCAN_NETWORKS = 24;
static constexpr uint32_t CONNECT_TIMEOUT = 25000;
static constexpr uint32_t RETRY_DELAY = 30000;

struct NetworkProfile {
  char ssid[33];
  char password[65];
};
enum class NetworkAction : uint8_t { Scan, Connect, Disconnect, Forget };
struct NetworkCommand {
  NetworkAction action;
  NetworkProfile profile;
  bool remember;
};
struct ScanEntry {
  char ssid[33];
  int32_t rssi;
  bool secured;
};
enum class NetPhase : uint8_t { Idle, Scanning, Connecting };

static QueueHandle_t networkQueue = nullptr;
static Preferences networkPrefs;
static bool prefsReady = false;

// State owned by the Arduino loop task.
static NetworkProfile savedNetwork{}, activeNetwork{};
static bool radioReady = false, connectedBefore = false;
static bool rememberOnSuccess = false, savePending = false;
static bool retryAllowed = false, retryScheduled = false;
static uint32_t connectStarted = 0, retryAt = 0, lastRefresh = 0;
static NetPhase netPhase = NetPhase::Idle;
static String netStatus = "Ready. Scan for Wi-Fi networks.";
static ScanEntry scanEntries[MAX_SCAN_NETWORKS]{};
static unsigned scanCount = 0;
static uint32_t scanRevision = 1;

// UI state is only touched with the LVGL lock held.
static lv_obj_t *netWin = nullptr, *netList = nullptr, *netSsid = nullptr;
static lv_obj_t *netPass = nullptr, *netRemember = nullptr, *netStatusLabel = nullptr;
static lv_obj_t *netKeyboard = nullptr, *netScanButton = nullptr, *netConnectButton = nullptr;
static lv_obj_t *netDisconnectButton = nullptr, *netForgetButton = nullptr;
static retro::BarGlyph netMenuGlyph;
static NetworkProfile uiSavedNetwork{};
static ScanEntry uiEntries[MAX_SCAN_NETWORKS]{};
static unsigned uiCount = 0;
static uint32_t uiScanRevision = 0;
static bool uiBusy = false, uiConnected = false;
static uint32_t uiLocalMessageUntil = 0;
static String uiStatus = "Ready. Scan for Wi-Fi networks.";

static bool profileValid(const NetworkProfile &p) {
  if (p.ssid[sizeof(p.ssid) - 1] || p.password[sizeof(p.password) - 1]) return false;
  size_t n = strlen(p.password);
  if (!p.ssid[0]) return false;
  if (n == 0 || (n >= 8 && n <= 63)) return true;
  if (n != 64) return false;
  for (unsigned i = 0; i < n; ++i) {
    char c = p.password[i];
    if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') ||
          (c >= 'A' && c <= 'F'))) return false;
  }
  return true;
}

static void networkLabel(lv_obj_t *label, const char *s) {
  if (label && strcmp(lv_label_get_text(label), s) != 0) lv_label_set_text(label, s);
}

static void networkValidationMessage(const char *message) {
  networkLabel(netStatusLabel, message);
  uiLocalMessageUntil = millis() + 5000;
}

static void netDisable(lv_obj_t *obj, bool disable) {
  if (!obj) return;
  if (disable) lv_obj_add_state(obj, LV_STATE_DISABLED);
  else lv_obj_clear_state(obj, LV_STATE_DISABLED);
}

static lv_obj_t *netButton(lv_obj_t *parent, const char *title, int x, int y,
                          int w, int h, lv_event_cb_t cb, void *data = nullptr) {
  lv_obj_t *b = lv_button_create(parent);
  lv_obj_set_pos(b, x, y);
  lv_obj_set_size(b, w, h);
  lv_obj_set_style_bg_color(b, lv_color_hex(0xECEFEF), 0);
  lv_obj_set_style_bg_color(b, lv_color_hex(0xB2C9CF), LV_STATE_PRESSED);
  lv_obj_set_style_border_color(b, lv_color_hex(0x41636A), 0);
  lv_obj_set_style_border_width(b, 1, 0);
  lv_obj_set_style_radius(b, 4, 0);
  lv_obj_set_style_shadow_width(b, 0, 0);
  lv_obj_set_style_pad_all(b, 4, 0);
  lv_obj_clear_flag(b, LV_OBJ_FLAG_SCROLLABLE);
  crowPlatinum::button(b);
  lv_obj_t *l = lv_label_create(b);
  lv_label_set_text(l, title);
  lv_obj_set_style_text_font(l, &lv_font_montserrat_14, 0);
  lv_obj_set_style_text_color(l, C_BLACK, 0);
  lv_obj_center(l);
  lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, data);
  return b;
}

static void networkSelection(lv_event_t *e) {
  unsigned i = (unsigned)(uintptr_t)lv_event_get_user_data(e);
  if (!netWin || i >= uiCount) return;
  lv_textarea_set_text(netSsid, uiEntries[i].ssid);
  bool saved = strcmp(uiSavedNetwork.ssid, uiEntries[i].ssid) == 0;
  lv_textarea_set_text(netPass, saved ? uiSavedNetwork.password : "");
  if (saved) lv_obj_add_state(netRemember, LV_STATE_CHECKED);
  if (netKeyboard) {
    lv_keyboard_set_textarea(netKeyboard, netPass);
    lv_obj_clear_flag(netKeyboard, LV_OBJ_FLAG_HIDDEN);
  }
}

static void rebuildNetworkList() {
  if (!netList) return;
  lv_obj_clean(netList);
  if (!uiCount) {
    add_text(netList, "No networks listed. Tap Scan.", 7, 7);
    return;
  }
  for (unsigned i = 0; i < uiCount; ++i) {
    char line[100];
    snprintf(line, sizeof(line), "%s  |  %ld dBm%s", uiEntries[i].ssid,
             (long)uiEntries[i].rssi, uiEntries[i].secured ? "" : "  (open)");
    lv_obj_t *b = netButton(netList, line, 3, i * 38 + 3, 312, 34,
                            networkSelection, (void *)(uintptr_t)i);
    lv_obj_t *label = lv_obj_get_child(b, 0);
    lv_obj_set_size(label, 300, 21);
    lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_LEFT, 0);
    lv_obj_align(label, LV_ALIGN_LEFT_MID, 2, 0);
  }
  lv_obj_scroll_to_y(netList, 0, LV_ANIM_OFF);
}

static void networkActionCb(lv_event_t *e) {
  if (!netWin || !networkQueue) return;
  NetworkCommand cmd{};
  cmd.action = (NetworkAction)(uintptr_t)lv_event_get_user_data(e);
  if (cmd.action == NetworkAction::Connect) {
    const char *ssid = lv_textarea_get_text(netSsid);
    const char *password = lv_textarea_get_text(netPass);
    if (strlen(ssid) > 32 || strlen(password) > 64) {
      networkValidationMessage("SSID must be at most 32 bytes; password at most 64 bytes.");
      return;
    }
    strlcpy(cmd.profile.ssid, ssid, sizeof(cmd.profile.ssid));
    strlcpy(cmd.profile.password, password, sizeof(cmd.profile.password));
    cmd.remember = lv_obj_has_state(netRemember, LV_STATE_CHECKED);
    if (!profileValid(cmd.profile)) {
      networkValidationMessage("Enter an SSID and an 8-63 character password (or empty for open Wi-Fi).");
      return;
    }
  }
  if (xQueueSend(networkQueue, &cmd, 0) != pdPASS) {
    networkValidationMessage("Network busy. Please wait and try again.");
    return;
  }
  // Never block or perform radio operations inside the LVGL event handler.
  if (cmd.action == NetworkAction::Forget) {
    lv_textarea_set_text(netPass, "");
    lv_obj_clear_state(netRemember, LV_STATE_CHECKED);
  }
  uiLocalMessageUntil = 0;
  networkLabel(netStatusLabel, "Working...");
  netDisable(netScanButton, true);
  netDisable(netConnectButton, true);
}

static void networkFieldCb(lv_event_t *e) {
  if (netKeyboard && netWin)
    {
      lv_keyboard_set_textarea(netKeyboard, (lv_obj_t *)lv_event_get_target(e));
      lv_obj_clear_flag(netKeyboard, LV_OBJ_FLAG_HIDDEN);
    }
}

static lv_obj_t *networkField(lv_obj_t *parent, const char *placeholder, int x,
                              int y, int maxLen, bool password) {
  lv_obj_t *field = lv_textarea_create(parent);
  lv_obj_set_pos(field, x, y);
  lv_textarea_set_one_line(field, true);
  lv_obj_set_size(field, 350, 36);
  lv_textarea_set_max_length(field, maxLen);
  lv_textarea_set_placeholder_text(field, placeholder);
  lv_textarea_set_password_mode(field, password);
  if (password) lv_textarea_set_password_show_time(field, 0);
  lv_obj_set_style_text_font(field, &lv_font_montserrat_16, 0);
  lv_obj_set_style_text_color(field, C_BLACK, 0);
  lv_obj_set_style_bg_color(field, lv_color_white(), 0);
  lv_obj_set_style_border_color(field, lv_color_hex(0x75878C), 0);
  lv_obj_set_style_border_width(field, 1, 0);
  lv_obj_set_style_radius(field, 3, 0);
  lv_obj_set_style_pad_all(field, 6, 0);
  lv_obj_add_event_cb(field, networkFieldCb, LV_EVENT_PRESSED, nullptr);
  lv_obj_add_event_cb(field, networkFieldCb, LV_EVENT_CLICKED, nullptr);
  lv_obj_add_event_cb(field, networkFieldCb, LV_EVENT_FOCUSED, nullptr);
  crowPlatinum::field(field);
  return field;
}

static void networkWindowDeleted(lv_event_t *e) {
  if (lv_event_get_target(e) != netWin) return;
  if (netKeyboard) lv_keyboard_set_textarea(netKeyboard, nullptr);
  uiLocalMessageUntil = 0;
  netWin = netList = netSsid = netPass = netRemember = netStatusLabel = nullptr;
  netKeyboard = netScanButton = netConnectButton = netDisconnectButton = netForgetButton = nullptr;
}

static void open_network_panel() {
  if (netWin) { set_active(netWin); return; }
  netWin = make_window("Network settings", 115, 12, 768, 520);
  lv_obj_clear_flag(netWin, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_event_cb(netWin, networkWindowDeleted, LV_EVENT_DELETE, nullptr);
  lv_obj_set_style_bg_color(netWin, crowPlatinum::panel, 0);

  add_text(netWin, "Wireless networks", 12, 37);
  add_text(netWin, "Network name (SSID)", 374, 37);
  netList = lv_obj_create(netWin);
  lv_obj_set_pos(netList, 12, 61);
  lv_obj_set_size(netList, 343, 135);
  lv_obj_set_style_bg_color(netList, lv_color_white(), 0);
  lv_obj_set_style_border_color(netList, lv_color_hex(0x75878C), 0);
  lv_obj_set_style_border_width(netList, 1, 0);
  lv_obj_set_style_radius(netList, 3, 0);
  lv_obj_set_style_pad_all(netList, 2, 0);
  lv_obj_set_scroll_dir(netList, LV_DIR_VER);
  lv_obj_set_scrollbar_mode(netList, LV_SCROLLBAR_MODE_AUTO);

  netSsid = networkField(netWin, "Select or type network name", 374, 61, 32, false);
  add_text(netWin, "Password", 374, 102);
  netPass = networkField(netWin, "Wi-Fi password", 374, 124, 64, true);
  netRemember = lv_checkbox_create(netWin);
  lv_checkbox_set_text(netRemember, "Remember network");
  lv_obj_set_pos(netRemember, 374, 169);
  lv_obj_set_style_text_font(netRemember, &lv_font_montserrat_14, 0);
  lv_obj_set_style_text_color(netRemember, C_BLACK, 0);
  lv_obj_t *showPassword = lv_checkbox_create(netWin);
  lv_checkbox_set_text(showPassword, "Show");
  lv_obj_set_pos(showPassword, 600, 169);
  lv_obj_set_style_text_font(showPassword, &lv_font_montserrat_14, 0);
  lv_obj_add_event_cb(showPassword, [](lv_event_t *e) {
    if (netPass) lv_textarea_set_password_mode(netPass,
        !lv_obj_has_state((lv_obj_t *)lv_event_get_target(e), LV_STATE_CHECKED));
  }, LV_EVENT_VALUE_CHANGED, nullptr);
  if (uiSavedNetwork.ssid[0]) {
    lv_textarea_set_text(netSsid, uiSavedNetwork.ssid);
    lv_textarea_set_text(netPass, uiSavedNetwork.password);
    lv_obj_add_state(netRemember, LV_STATE_CHECKED);
  } else {
    lv_obj_add_state(netRemember, LV_STATE_CHECKED);
  }

  netStatusLabel = lv_label_create(netWin);
  lv_obj_set_pos(netStatusLabel, 12, 207);
  lv_obj_set_width(netStatusLabel, 720);
  lv_label_set_long_mode(netStatusLabel, LV_LABEL_LONG_WRAP);
  lv_obj_set_style_text_font(netStatusLabel, &lv_font_montserrat_14, 0);
  lv_obj_set_style_text_color(netStatusLabel, lv_color_hex(0x214B55), 0);
  lv_label_set_text(netStatusLabel, uiStatus.c_str());

  netScanButton = netButton(netWin, "Scan", 12, 253, 160, 35, networkActionCb, (void *)(uintptr_t)NetworkAction::Scan);
  netConnectButton = netButton(netWin, "Connect", 195, 253, 160, 35, networkActionCb, (void *)(uintptr_t)NetworkAction::Connect);
  netDisconnectButton = netButton(netWin, "Disconnect", 374, 253, 160, 35, networkActionCb, (void *)(uintptr_t)NetworkAction::Disconnect);
  netForgetButton = netButton(netWin, "Forget saved Wi-Fi", 550, 253, 174, 35, networkActionCb, (void *)(uintptr_t)NetworkAction::Forget);

  // Touchscreen keyboard remains well inside the window.
  netKeyboard = lv_keyboard_create(netWin);
  lv_obj_align(netKeyboard, LV_ALIGN_TOP_LEFT, 12, 298);
  lv_obj_set_size(netKeyboard, 712, 198);
  lv_obj_set_style_text_font(netKeyboard, crowAccess::keyFont(&lv_font_montserrat_16), 0);
  lv_obj_set_style_text_font(netKeyboard, crowAccess::keyFont(&lv_font_montserrat_16), LV_PART_ITEMS);
  lv_keyboard_set_mode(netKeyboard, LV_KEYBOARD_MODE_TEXT_LOWER);
  lv_keyboard_set_textarea(netKeyboard, netSsid);
  lv_obj_clear_flag(netKeyboard, LV_OBJ_FLAG_HIDDEN);
  rebuildNetworkList();
  netDisable(netScanButton, uiBusy);
  netDisable(netConnectButton, uiBusy);
  netDisable(netDisconnectButton, !uiBusy && !uiConnected);
}

static void networkMenuCb(lv_event_t *) {
  if (g_menu_dropdown) {
    lv_obj_del(g_menu_dropdown);
    g_menu_dropdown = nullptr;
  }
  open_network_panel();
}

static void createNetworkMenu(lv_obj_t *menubar) {
  retro::makeStatusIcon(netMenuGlyph,menubar,1,&retro_art::status_wifi_off,networkMenuCb);
}

// Below: only the Arduino setup()/loop() task accesses radio and storage.
static bool ensureRadio() {
  if (radioReady) return true;
#if defined(BOARD_SDIO_ESP_HOSTED_CLK) && defined(BOARD_SDIO_ESP_HOSTED_RESET)
  if (BOARD_SDIO_ESP_HOSTED_CLK != 18 || BOARD_SDIO_ESP_HOSTED_CMD != 19 ||
      BOARD_SDIO_ESP_HOSTED_D0 != 17 || BOARD_SDIO_ESP_HOSTED_D1 != 16 ||
      BOARD_SDIO_ESP_HOSTED_D2 != 15 || BOARD_SDIO_ESP_HOSTED_D3 != 14 ||
      BOARD_SDIO_ESP_HOSTED_RESET != 32) {
    netStatus = "Wrong ESP-Hosted SDIO pins. See README; radio was not started.";
    Serial.println(netStatus);
    return false;
  }
#endif
#if CROWPANEL_MANUAL_C6_RESET
  pinMode(32, OUTPUT);
  digitalWrite(32, LOW);
  delay(500);
  digitalWrite(32, HIGH);
  delay(2000);
  Serial.println("ESP32-C6 reset complete");
#endif
  WiFi.persistent(false);  // This app stores only the explicitly remembered profile.
  if (!WiFi.mode(WIFI_STA)) {
    netStatus = "Unable to start ESP32-C6 Wi-Fi.";
    Serial.println(netStatus);
    return false;
  }
  radioReady = true;
  WiFi.setAutoReconnect(false); // The state machine owns reconnection.
  Serial.println("ESP32-C6 Wi-Fi ready.");
  return true;
}

static bool clearSavedNetwork() {
  if (!prefsReady) return false;
  bool ok = !networkPrefs.isKey("profile") || networkPrefs.remove("profile");
  if (ok) memset(&savedNetwork, 0, sizeof(savedNetwork));
  return ok;
}

static bool storeSavedNetwork() {
  if (!prefsReady) return false;
  if (networkPrefs.putBytes("profile", &activeNetwork, sizeof(activeNetwork)) != sizeof(activeNetwork))
    return false;
  savedNetwork = activeNetwork;
  return true;
}

static void scheduleRetry() {
  retryScheduled = retryAllowed;
  retryAt = millis() + RETRY_DELAY;
}

static void startNetworkConnection(const NetworkProfile &profile, bool remember,
                                   bool saveAfterConnect, bool allowRetry) {
  if (netPhase == NetPhase::Scanning) {
    netStatus = "Wait for the scan to finish.";
    return;
  }
  retryScheduled = false;
  retryAllowed = allowRetry;
  if (!ensureRadio()) return;
  activeNetwork = profile;
  rememberOnSuccess = remember;
  savePending = saveAfterConnect;
  connectedBefore = false;
  netPhase = NetPhase::Connecting;
  netStatus = "Connecting to " + String(activeNetwork.ssid) + "...";
  Serial.println(netStatus);
  WiFi.disconnect(false, false);
  delay(50);
  WiFi.begin(activeNetwork.ssid, activeNetwork.password[0] ? activeNetwork.password : nullptr);
  connectStarted = millis();
}

static void collectScan(int16_t count) {
  scanCount = 0;
  if (count >= 0) {
    for (int i = 0; i < count && i < 255; ++i) {
      String ssid = WiFi.SSID(i);
      if (!ssid.length() || ssid.length() > 32) continue;
      int32_t rssi = WiFi.RSSI(i);
      bool secured = WiFi.encryptionType(i) != WIFI_AUTH_OPEN;
      int duplicate = -1;
      for (unsigned j = 0; j < scanCount; ++j) {
        if (!strcmp(scanEntries[j].ssid, ssid.c_str())) { duplicate = j; break; }
      }
      if (duplicate >= 0) {
        if (rssi > scanEntries[duplicate].rssi) {
          scanEntries[duplicate].rssi = rssi;
          scanEntries[duplicate].secured = secured;
        }
      } else if (scanCount < MAX_SCAN_NETWORKS) {
        strlcpy(scanEntries[scanCount].ssid, ssid.c_str(), sizeof(scanEntries[scanCount].ssid));
        scanEntries[scanCount].rssi = rssi;
        scanEntries[scanCount].secured = secured;
        ++scanCount;
      } else {
        unsigned weakest = 0;
        for (unsigned j = 1; j < scanCount; ++j)
          if (scanEntries[j].rssi < scanEntries[weakest].rssi) weakest = j;
        if (rssi > scanEntries[weakest].rssi) {
          strlcpy(scanEntries[weakest].ssid, ssid.c_str(), sizeof(scanEntries[weakest].ssid));
          scanEntries[weakest].rssi = rssi;
          scanEntries[weakest].secured = secured;
        }
      }
    }
    for (unsigned i = 0; i < scanCount; ++i)
      for (unsigned j = i + 1; j < scanCount; ++j)
        if (scanEntries[j].rssi > scanEntries[i].rssi) {
          ScanEntry temp = scanEntries[i]; scanEntries[i] = scanEntries[j]; scanEntries[j] = temp;
        }
    netStatus = scanCount ? String(scanCount) + " networks. Choose one or enter an SSID." : "No visible networks. Try Scan again or enter an SSID.";
  } else netStatus = "Wi-Fi scan failed. Try again.";
  WiFi.scanDelete();
  ++scanRevision;
  netPhase = NetPhase::Idle;
  Serial.println(netStatus);
}

static void startNetworkScan() {
  if (netPhase != NetPhase::Idle || !ensureRadio()) return;
  netPhase = NetPhase::Scanning;
  netStatus = "Scanning 2.4 GHz Wi-Fi...";
  Serial.println(netStatus);
  int16_t n = WiFi.scanNetworks(true, false);
  if (n != WIFI_SCAN_RUNNING) collectScan(n);
}

static void networkDisconnect(bool forget) {
  // The UI only permits these actions through the command queue.
  if (netPhase == NetPhase::Scanning) {
    netStatus = "Wait for the scan to finish.";
    return;
  }
  retryAllowed = retryScheduled = false;
  connectedBefore = savePending = false;
  netPhase = NetPhase::Idle;
  if (radioReady) WiFi.disconnect(false, false);
  memset(&activeNetwork, 0, sizeof(activeNetwork));
  if (forget) netStatus = clearSavedNetwork() ? "Saved Wi-Fi removed. Disconnected." : "Disconnected, but saved profile could not be removed.";
  else netStatus = savedNetwork.ssid[0] ? "Disconnected. Saved network retained." : "Disconnected.";
  Serial.println(netStatus);
}

static void publishNetworkUI(bool connected) {
  const lv_image_dsc_t *glyph=&retro_art::status_wifi_off;
  if(netPhase==NetPhase::Scanning || netPhase==NetPhase::Connecting)
    glyph=&retro_art::status_wifi_busy;
  else if(connected) glyph=&retro_art::status_wifi_ready;

  String detail = netStatus;
  if (connected) {
    // Limit the lengthy status to two lines.
    detail = "Connected: " + WiFi.SSID() + "  |  " + WiFi.localIP().toString() +
             "  |  " + String(WiFi.RSSI()) + " dBm";
    detail += "\n" + netStatus;
  }
  char clockText[40] = "Time not synced";
  time_t now = time(nullptr);
  if (now > 1700000000) {
    struct tm local{};
    localtime_r(&now, &local);
    strftime(clockText, sizeof(clockText), "%a %H:%M", &local);
  }

  if (!lvgl_port_lock(-1)) return;
  uiSavedNetwork = savedNetwork;
  uiBusy = netPhase != NetPhase::Idle;
  uiConnected = connected;
  uiStatus = detail;
  retro::updateGlyph(netMenuGlyph,glyph);
  if(g_clock_label && strcmp(lv_label_get_text(g_clock_label),clockText)) {
    networkLabel(g_clock_label, clockText);
    retro::layoutStatusIcons(g_clock_label);
  }
  if (scanRevision != uiScanRevision) {
    uiScanRevision = scanRevision;
    uiCount = scanCount;
    memcpy(uiEntries, scanEntries, sizeof(uiEntries));
    rebuildNetworkList();
  }
  if (netWin) {
    if (uiLocalMessageUntil && (int32_t)(millis() - uiLocalMessageUntil) >= 0) uiLocalMessageUntil = 0;
    if (!uiLocalMessageUntil) networkLabel(netStatusLabel, detail.c_str());
    netDisable(netScanButton, uiBusy);
    netDisable(netConnectButton, uiBusy);
    netDisable(netDisconnectButton, netPhase == NetPhase::Scanning || (!uiBusy && !connected && !retryScheduled));
    netDisable(netForgetButton, netPhase == NetPhase::Scanning);
  }
  lvgl_port_unlock();
}

static void networkInit(bool autoConnect=true) {
  networkQueue = xQueueCreate(4, sizeof(NetworkCommand));
  if (!networkQueue) {
    Serial.println("ERROR: cannot create Wi-Fi command queue.");
    netStatus = "Wi-Fi command queue unavailable. Restart the board.";
    publishNetworkUI(false);
    return;
  }
  prefsReady = networkPrefs.begin("crow-wifi", false);
  if (!prefsReady) Serial.println("Wi-Fi Preferences unavailable; credentials will not be saved.");
  if (prefsReady && networkPrefs.getBytesLength("profile") == sizeof(savedNetwork)) {
    networkPrefs.getBytes("profile", &savedNetwork, sizeof(savedNetwork));
    if (!profileValid(savedNetwork)) memset(&savedNetwork, 0, sizeof(savedNetwork));
  }
  // First boot without saved credentials: no automatic C6 initialization.
  // A user can first open and explore the desktop, then tap Scan or Connect.
  if (autoConnect && savedNetwork.ssid[0]) {
    retryAt = millis() + 1500;
    activeNetwork = savedNetwork;
    retryAllowed = retryScheduled = true;
    netStatus = "Saved network found. Auto-connect starting...";
  } else if (savedNetwork.ssid[0]) {
    netStatus = "Saved network available. Tap Connect when ready.";
  }
  publishNetworkUI(false);
}

static void networkService() {
  if (!networkQueue) return;
  NetworkCommand cmd{};
  if (xQueueReceive(networkQueue, &cmd, 0) == pdPASS) {
    switch (cmd.action) {
      case NetworkAction::Scan: startNetworkScan(); break;
      case NetworkAction::Connect: startNetworkConnection(cmd.profile, cmd.remember, true, false); break;
      case NetworkAction::Disconnect: networkDisconnect(false); break;
      case NetworkAction::Forget: networkDisconnect(true); break;
    }
    memset(&cmd, 0, sizeof(cmd));
  }

  if (netPhase == NetPhase::Scanning) {
    int16_t n = WiFi.scanComplete();
    if (n != WIFI_SCAN_RUNNING) collectScan(n);
  }
  bool connected = radioReady && WiFi.status() == WL_CONNECTED;
  if (netPhase == NetPhase::Connecting) {
    if (connected && WiFi.SSID() == String(activeNetwork.ssid)) {
      netPhase = NetPhase::Idle;
      connectedBefore = true;
      retryAllowed = true;
      retryScheduled = false;
      netStatus = "Connection established.";
      if (savePending) {
        bool ok = rememberOnSuccess ? storeSavedNetwork() : clearSavedNetwork();
        netStatus = ok ? (rememberOnSuccess ? "Network remembered." : "Credentials not retained for next boot.")
                       : "Connected, but could not update saved credentials.";
        savePending = false;
      }
      configTzTime(NETWORK_TZ, "pool.ntp.org", "time.cloudflare.com");
      Serial.printf("Wi-Fi connected! IP: %s, RSSI: %ld dBm\n",
                    WiFi.localIP().toString().c_str(), (long)WiFi.RSSI());
    } else if ((uint32_t)(millis() - connectStarted) >= CONNECT_TIMEOUT) {
      WiFi.disconnect(false, false);
      connected = false;
      netPhase = NetPhase::Idle;
      savePending = false;
      netStatus = retryAllowed ? "Connection timed out. Retrying in 30 seconds." :
                                 "Connection timed out. Check SSID and password, then try again.";
      scheduleRetry();
      Serial.println(netStatus);
    }
  } else if (netPhase == NetPhase::Idle && connectedBefore && !connected) {
    connectedBefore = false;
    netStatus = "Connection lost. Retrying in 30 seconds.";
    scheduleRetry();
  }
  if (netPhase == NetPhase::Idle && !connected && retryScheduled &&
      (int32_t)(millis() - retryAt) >= 0) {
    // Copy first: startNetworkConnection replaces activeNetwork.
    NetworkProfile retry = activeNetwork;
    startNetworkConnection(retry, false, false, true);
    memset(&retry, 0, sizeof(retry));
  }
  if ((uint32_t)(millis() - lastRefresh) >= 500) {
    lastRefresh = millis();
    publishNetworkUI(connected);
  }
}
