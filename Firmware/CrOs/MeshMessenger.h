#pragma once
// Two-pane LoRa Comm UI. Include after desktop helpers and WifiControl.h.
#include "MeshRadio.h"

namespace mesh {
// All widgets, drafts and read markers belong to the LVGL task.
static Snapshot ui{};
static lv_obj_t *window=nullptr,*logBox=nullptr,*logLabel=nullptr,*chatTitle=nullptr;
static lv_obj_t *message=nullptr,*keyboard=nullptr;
static lv_obj_t *sendButton=nullptr,*defaultButton=nullptr;
static lv_obj_t *statusLabel=nullptr,*countLabel=nullptr; // compact feedback within chat header
static lv_obj_t *channelTiles[CHANNEL_MAX]={},*channelMarks[CHANNEL_MAX]={};
static bool tileSelected[CHANNEL_MAX]={};
static retro::BarGlyph menuGlyph;
static uint32_t displayedRev=UINT32_MAX, seen=0, nextId=0, pendingId=0;
static Kind pendingKind=Kind::Send;
static uint8_t pendingSlot=255,sendSlot=255;
static uint32_t pendingEpoch=0,sendEpoch=0;
static char sendChannel[CHANNEL_NAME_MAX+1]={};
static uint32_t draftEpoch[CHANNEL_MAX]={}, channelSeen[CHANNEL_MAX]={};
static char drafts[CHANNEL_MAX][4*MAX_TEXT_BYTES+1]={};
static bool loadingDraft=false,chooseDefault=false;
static bool emergencyArmed=false, blinkActive=false;
static uint32_t localUntil=0,emergencyAt=0,blinkAt=0;
static char localStatus[128]={};
static char confirmedText[MAX_TEXT_BYTES+1]={};

static void openSettings();
static void refreshSettings();
static void refresh(lv_timer_t *);
static void settingsCb(lv_event_t *) { emergencyArmed=false;openSettings(); }
static bool queueCommand(Command &cmd) {
  if(!commands || pendingId) return false;
  if(++nextId==0) ++nextId;
  cmd.id=nextId;
  if(xQueueSend(commands,&cmd,0)!=pdPASS) return false;
  pendingId=cmd.id; pendingKind=cmd.kind;pendingSlot=cmd.slot;pendingEpoch=cmd.channelEpoch;
  emergencyArmed=false;
  if(keyboard) lv_keyboard_set_textarea(keyboard,nullptr);
  return true;
}
static void inform(const char *s) {
  copyText(localStatus,sizeof(localStatus),s);
  localUntil=millis()+5000;
  networkLabel(statusLabel,s);
}
static bool selectedValid(){
  return sendSlot<CHANNEL_MAX&&ui.channelRev&&ui.channels[sendSlot][0]&&
    sendEpoch==ui.channelEpoch[sendSlot]&&!strcmp(sendChannel,ui.channels[sendSlot]);
}
static void bindDestination(Command &cmd){
  cmd.slot=sendSlot;cmd.channelEpoch=sendEpoch;
  copyText(cmd.keyText,sizeof(cmd.keyText),sendChannel);
}
static void syncDrafts(){
  for(unsigned i=0;i<CHANNEL_MAX;++i){
    if(draftEpoch[i]==ui.channelEpoch[i])continue;
    draftEpoch[i]=ui.channelEpoch[i];drafts[i][0]=0;channelSeen[i]=0;
  }
}
static void rememberDraft(lv_event_t *) {
  if(loadingDraft||!message)return;
  if(emergencyArmed)localUntil=0;
  emergencyArmed=false;
  if(selectedValid()&&draftEpoch[sendSlot]==sendEpoch)
    copyText(drafts[sendSlot],sizeof(drafts[sendSlot]),lv_textarea_get_text(message));
}
static void loadDraft(){
  if(!message)return;
  loadingDraft=true;
  lv_textarea_set_text(message,selectedValid()?drafts[sendSlot]:"");
  loadingDraft=false;
}
static void updateTitle(){
  char buf[88];
  if(!selectedValid())copyText(buf,sizeof(buf),"Choose a channel");
  else if(emergencyChannel(sendChannel))snprintf(buf,sizeof(buf),"EMERGENCY | %s",sendChannel);
  else snprintf(buf,sizeof(buf),"Chat: %s",sendChannel);
  networkLabel(chatTitle,buf);
}
static void chooseChannel(unsigned slot) {
  if(slot>=CHANNEL_MAX||!ui.channelRev||!ui.channels[slot][0])return;
  if(selectedValid()&&sendSlot==slot)return;
  rememberDraft(nullptr);
  sendSlot=slot;sendEpoch=ui.channelEpoch[slot];
  copyText(sendChannel,sizeof(sendChannel),ui.channels[slot]);
  chooseDefault=false;emergencyArmed=false;localUntil=0;
  loadDraft();updateTitle();
  // Never leave the previous channel visible while a deferred redraw is pending.
  networkLabel(logLabel,"");
  displayedRev=UINT32_MAX;
  if(keyboard&&!pendingId)lv_keyboard_set_textarea(keyboard,message);
}
static void selectChannel(lv_event_t *e) {
  if(!e||pendingId||ui.sending||!window)return;
  set_active(window);
  chooseChannel((unsigned)(uintptr_t)lv_event_get_user_data(e));
  // The timer rebuilds history and row markers after the touch callback unwinds.
}
static void defaultCb(lv_event_t *){
  if(pendingId||ui.sending||!selectedValid())return;
  if(emergencyChannel(sendChannel)){inform("Emergency/SOS channels cannot be the default.");return;}
  if(sendSlot==ui.defaultSlot)return;
  Command cmd{};cmd.kind=Kind::DefaultChannel;bindDestination(cmd);
  if(queueCommand(cmd))inform("Saving default channel...");
  else inform("Command queue busy. Try again.");
}
static void bindKeyboard(lv_event_t *e) {
  if(keyboard&&window&&!pendingId&&!ui.sending){
    set_active(window);
    lv_keyboard_set_textarea(keyboard,(lv_obj_t *)lv_event_get_target(e));
    lv_obj_clear_flag(keyboard,LV_OBJ_FLAG_HIDDEN);
  }
}
static lv_obj_t *field(const char *hint,int x,int y,int w,unsigned maxLen) {
  lv_obj_t *ta=lv_textarea_create(window);
  lv_obj_set_pos(ta,x,y);lv_obj_set_size(ta,w,38);
  lv_textarea_set_one_line(ta,true);
  lv_textarea_set_max_length(ta,maxLen);
  lv_textarea_set_placeholder_text(ta,hint);
  lv_obj_set_style_radius(ta,4,0);
  lv_obj_set_style_border_width(ta,1,0);
  lv_obj_set_style_border_color(ta,C_BLACK,0);
  lv_obj_set_style_bg_color(ta,lv_color_white(),0);
  lv_obj_set_style_text_color(ta,C_BLACK,0);
  lv_obj_set_style_text_font(ta,crowAccess::textFont(&lv_font_montserrat_16),0);
  if(crowAccess::largeText())lv_obj_set_style_pad_all(ta,3,0);
  lv_obj_set_style_pad_all(ta,crowAccess::largeText()?3:7,0);
  lv_obj_add_event_cb(ta,bindKeyboard,LV_EVENT_PRESSED,nullptr);
  lv_obj_add_event_cb(ta,bindKeyboard,LV_EVENT_CLICKED,nullptr);
  lv_obj_add_event_cb(ta,bindKeyboard,LV_EVENT_FOCUSED,nullptr);
  return ta;
}
static void action(lv_event_t *) {
  if(!window||!commands||pendingId||ui.sending){inform("Messenger is busy or still starting.");return;}
  Command cmd{};cmd.kind=Kind::Send;
  if(g_active_window!=window)emergencyArmed=false;
  set_active(window);
  const char *text=lv_textarea_get_text(message);
  if(!validMessage(text)){emergencyArmed=false;inform("Enter 1-128 bytes of text.");return;}
  if(!selectedValid()){inform("Choose a channel first.");return;}
  if(!ui.ready||!clockReady()||!txAllowed(ui.config)||
     (ui.attempted&&(uint32_t)(millis()-ui.lastAttempt)<ui.cooldown)){
    emergencyArmed=false;inform("Sending unavailable. Check radio, time or TX cooldown.");return;
  }
  copyText(cmd.text,sizeof(cmd.text),text);bindDestination(cmd);
  if(emergencyChannel(sendChannel)){
    if(!emergencyArmed||(uint32_t)(millis()-emergencyAt)>=5000||strcmp(confirmedText,text)){
      emergencyArmed=true;emergencyAt=millis();
      copyText(confirmedText,sizeof(confirmedText),text);
      inform("Emergency: Confirm within 5 seconds only if intended.");
      networkLabel(lv_obj_get_child(sendButton,0),"Confirm");
      return;
    }
    cmd.emergencyConfirmed=true;
  }
  rememberDraft(nullptr);
  if(!queueCommand(cmd)){inform("Command queue busy. Try again.");return;}
  localUntil=0;networkLabel(statusLabel,"Working...");
  netDisable(sendButton,true);netDisable(defaultButton,true);netDisable(message,true);
  for(auto *row:channelTiles)netDisable(row,true);
}
static void timeLabel(uint32_t epoch,char *out,size_t cap) {
  if(epoch<1700000000UL){copyText(out,cap,"--:--");return;}
  time_t t=(time_t)epoch;struct tm tm{};
  if(!localtime_r(&t,&tm)||!strftime(out,cap,"%d %b %H:%M",&tm))copyText(out,cap,"--:--");
}
static void redrawHistory(){
  if(!logLabel)return;
  bool atBottom=displayedRev==UINT32_MAX||lv_obj_get_scroll_bottom(logBox)<12;
  displayedRev=ui.historyRev;
  String text;text.reserve(6400);
  unsigned count=0;
  if(selectedValid())for(uint32_t i=0;i<ui.history.count;++i){
    const Record &r=ui.history.records[i];
    if(strcmp(r.channel,sendChannel))continue;
    char when[32],info[120];timeLabel(r.timestamp,when,sizeof(when));
    if(r.direction==Direction::Incoming)
      snprintf(info,sizeof(info),"%s | RX | %u hops | %.0f dBm | %.1f dB",when,r.hops,r.rssi,r.snr);
    else if(r.direction==Direction::Relayed)
      snprintf(info,sizeof(info),"%s | TX forwarded (%u hops; delivery unconfirmed)",when,r.hops);
    else snprintf(info,sizeof(info),"%s | TX (delivery unconfirmed)",when);
    if(count++)text+="\n\n";
    text+=info;text+="\n";text+=r.text;
  }
  if(!count){
    bool any=false;for(unsigned i=0;i<CHANNEL_MAX;++i)any|=bool(ui.channels[i][0]);
    text=selectedValid()?"No messages on this channel yet.":any?"Select a channel from the left.":
      "No channels configured. Add or restore one in System > LoRa Settings.";
  }
  lv_label_set_text(logLabel,text.c_str());
  if(atBottom){
    lv_obj_update_layout(logBox);
    lv_obj_scroll_to_y(logBox,lv_obj_get_scroll_y(logBox)+lv_obj_get_scroll_bottom(logBox),LV_ANIM_OFF);
  }
}
static void statusIcon(){
  bool foreground=window&&g_active_window==window;
  if(foreground)seen=ui.received;
  bool unread=ui.received!=seen;
  if(unread&&!blinkActive){blinkActive=true;blinkAt=millis();}
  if(!unread)blinkActive=false;
  const lv_image_dsc_t *glyph=unread?
    (ui.ready?&retro_art::status_mesh_unread:&retro_art::status_mesh_off_unread):
    (ui.ready?&retro_art::status_mesh_ready:&retro_art::status_mesh_off);
  retro::updateGlyph(menuGlyph,glyph);
  // Hide only the graphic; the clock-side button remains tappable throughout.
  if(menuGlyph.obj){
    bool hide=unread&&((uint32_t)(millis()-blinkAt)/500)%2;
    if(hide!=lv_obj_has_flag(menuGlyph.obj,LV_OBJ_FLAG_HIDDEN)){
      if(hide)lv_obj_add_flag(menuGlyph.obj,LV_OBJ_FLAG_HIDDEN);
      else lv_obj_clear_flag(menuGlyph.obj,LV_OBJ_FLAG_HIDDEN);
    }
  }
}
static void renderChannels(bool busy){
  if(!window)return;
  for(unsigned i=0;i<CHANNEL_MAX;++i){
    auto *row=channelTiles[i];
    bool configured=ui.channelRev&&ui.channels[i][0];
    bool selected=configured&&selectedValid()&&i==sendSlot;
    if(configured){
      if(lv_obj_has_flag(row,LV_OBJ_FLAG_HIDDEN))lv_obj_clear_flag(row,LV_OBJ_FLAG_HIDDEN);
      networkLabel(lv_obj_get_child(row,0),ui.channels[i]);
      unsigned unread=(unsigned)(ui.channelReceived[i]-channelSeen[i]);
      char mark[20];
      if(unread)snprintf(mark,sizeof(mark),"%s%u",i==ui.defaultSlot?"* ":"",unread>99?99:unread);
      else copyText(mark,sizeof(mark),i==ui.defaultSlot?"*":"");
      networkLabel(channelMarks[i],mark);
      if(tileSelected[i]!=selected){
        tileSelected[i]=selected;
        lv_obj_set_style_bg_color(row,lv_color_hex(selected?0xB8B8B8:0xFFFFFF),0);
      }
    }else if(!lv_obj_has_flag(row,LV_OBJ_FLAG_HIDDEN))lv_obj_add_flag(row,LV_OBJ_FLAG_HIDDEN);
    netDisable(row,busy||!configured);
  }
  bool valid=selectedValid();
  networkLabel(lv_obj_get_child(defaultButton,0),valid&&sendSlot==ui.defaultSlot?"Default channel":valid&&emergencyChannel(sendChannel)?"SOS - not default":"Set as default");
  netDisable(defaultButton,busy||!valid||sendSlot==ui.defaultSlot||emergencyChannel(sendChannel));
}
static void refresh(lv_timer_t *){
  snapshot(ui);
  syncDrafts();
  if(pendingId&&ui.resultId==pendingId){
    if(ui.resultOk&&pendingKind==Kind::Send&&pendingSlot<CHANNEL_MAX&&draftEpoch[pendingSlot]==pendingEpoch){
      drafts[pendingSlot][0]=0;
      if(sendSlot==pendingSlot&&sendEpoch==pendingEpoch)loadDraft();
    }
    if(ui.resultOk&&pendingKind==Kind::Clear){
      seen=ui.received;
      for(unsigned i=0;i<CHANNEL_MAX;++i)channelSeen[i]=ui.channelReceived[i];
    }
    pendingId=0;
    if(keyboard&&message&&g_active_window==window)lv_keyboard_set_textarea(keyboard,message);
    localUntil=0;
    // Keep send and save results visible in the compact chat header.
    if(window&&(pendingKind==Kind::DefaultChannel||pendingKind==Kind::Send))inform(ui.status);
  }
  statusIcon();refreshSettings();
  if(!window)return;
  if(chooseDefault&&ui.channelRev){
    // A deliberately unset default means no selected destination on open.
    chooseDefault=false;
    if(ui.defaultSlot<CHANNEL_MAX&&ui.channels[ui.defaultSlot][0]&&!emergencyChannel(ui.channels[ui.defaultSlot]))
      chooseChannel(ui.defaultSlot);
  }
  if(sendSlot<CHANNEL_MAX&&!selectedValid()){
    // An identity change invalidates the draft. Never silently reroute it.
    sendSlot=255;sendEpoch=0;sendChannel[0]=0;emergencyArmed=false;loadDraft();displayedRev=UINT32_MAX;
    inform("Selected channel changed. Choose a channel again.");
  }
  if(g_active_window==window&&selectedValid())channelSeen[sendSlot]=ui.channelReceived[sendSlot];
  if(emergencyArmed&&(g_active_window!=window||(uint32_t)(millis()-emergencyAt)>=5000)){
    emergencyArmed=false;localUntil=0;
  }
  updateTitle();
  if(displayedRev!=ui.historyRev)redrawHistory();
  // No separate radio metrics or history-count rows. Keep only a small
  // composer byte count and a RAM-only warning within the chat header.
  char buf[180];
  unsigned bytes=(unsigned)strlen(lv_textarea_get_text(message));
  if(bytes)snprintf(buf,sizeof(buf),"%u/128 bytes%s",bytes,ui.storageOk?"":" | RAM only");
  else copyText(buf,sizeof(buf),ui.storageOk?"":"RAM only");
  networkLabel(countLabel,buf);

  bool clock=clockReady();
  uint32_t elapsed=millis()-ui.lastAttempt;
  bool cooling=ui.attempted&&elapsed<ui.cooldown;
  bool busy=pendingId||ui.sending;
  renderChannels(busy);
  netDisable(sendButton,busy||!ui.ready||!clock||cooling||!txAllowed(ui.config)||!selectedValid()||!validMessage(lv_textarea_get_text(message)));
  networkLabel(lv_obj_get_child(sendButton,0),emergencyArmed?"Confirm":"Send");
  netDisable(message,busy||!selectedValid());
  if(localUntil&&(int32_t)(millis()-localUntil)>=0)localUntil=0;
  if(localUntil)networkLabel(statusLabel,localStatus);
  else if(ui.sending)networkLabel(statusLabel,"Sending...");
  else if(pendingId)networkLabel(statusLabel,"Working...");
  else if(!ui.ready||!clock||cooling||!txAllowed(ui.config)){
    if(!ui.config.enabled)copyText(buf,sizeof(buf),"LoRa disabled. Enable in LoRa Settings.");
    else if(!ui.ready)copyText(buf,sizeof(buf),ui.status[0]?ui.status:"Starting SX1262...");
    else if(!txAllowed(ui.config))copyText(buf,sizeof(buf),"Receive-only profile. Change LoRa Settings to transmit.");
    else if(!clock)copyText(buf,sizeof(buf),"Receive works offline; sync time to send.");
    else snprintf(buf,sizeof(buf),"Next TX in %lu s",(unsigned long)((ui.cooldown-elapsed+999)/1000));
    networkLabel(statusLabel,buf);
  }else networkLabel(statusLabel,"");
}
static void deleted(lv_event_t *e){
  if(lv_event_get_target(e)!=window)return;
  rememberDraft(nullptr);
  if(keyboard)lv_keyboard_set_textarea(keyboard,nullptr);
  if(g_active_window==window)g_active_window=nullptr;
  window=logBox=logLabel=chatTitle=message=keyboard=nullptr;
  sendButton=defaultButton=statusLabel=countLabel=nullptr;
  for(unsigned i=0;i<CHANNEL_MAX;++i){channelTiles[i]=channelMarks[i]=nullptr;tileSelected[i]=false;}
  displayedRev=UINT32_MAX;sendSlot=255;sendEpoch=0;sendChannel[0]=0;
  emergencyArmed=chooseDefault=false;localUntil=0;
}
static lv_obj_t *commPanel(int x,int y,int w,int h){
  lv_obj_t *p=lv_obj_create(window);lv_obj_set_pos(p,x,y);lv_obj_set_size(p,w,h);
  lv_obj_set_style_bg_color(p,lv_color_white(),0);lv_obj_set_style_bg_opa(p,LV_OPA_COVER,0);
  lv_obj_set_style_border_width(p,1,0);lv_obj_set_style_border_color(p,C_BLACK,0);
  lv_obj_set_style_pad_all(p,0,0);lv_obj_set_style_radius(p,3,0);
  lv_obj_clear_flag(p,LV_OBJ_FLAG_SCROLLABLE);lv_obj_clear_flag(p,LV_OBJ_FLAG_CLICKABLE);
  return p;
}
// Match regular and special (checked/control) keys in every LoRa keyboard mode.
static void commKeyboardStyle(lv_obj_t *kb){
  crowPlatinum::flat(kb,0xEEEEEE,LV_PART_MAIN);
  crowPlatinum::flat(kb,0xD0D0D0,LV_PART_ITEMS);
  crowPlatinum::flat(kb,0xD0D0D0,LV_PART_ITEMS|LV_STATE_CHECKED);
  crowPlatinum::flat(kb,0xADADAD,LV_PART_ITEMS|LV_STATE_PRESSED);
  crowPlatinum::flat(kb,0xADADAD,LV_PART_ITEMS|LV_STATE_CHECKED|LV_STATE_PRESSED);
  lv_obj_set_style_text_color(kb,C_BLACK,LV_PART_ITEMS);
  lv_obj_set_style_text_color(kb,C_BLACK,LV_PART_ITEMS|LV_STATE_CHECKED);
  lv_obj_set_style_text_color(kb,C_BLACK,LV_PART_ITEMS|LV_STATE_PRESSED);
  lv_obj_set_style_text_color(kb,C_BLACK,LV_PART_ITEMS|LV_STATE_CHECKED|LV_STATE_PRESSED);
  lv_obj_set_style_border_color(kb,C_DARK,LV_PART_ITEMS);
  lv_obj_set_style_border_width(kb,1,LV_PART_ITEMS);
  lv_obj_set_style_radius(kb,4,LV_PART_ITEMS);
  lv_obj_set_style_shadow_width(kb,0,LV_PART_ITEMS);
  lv_obj_set_style_text_font(kb,crowAccess::keyFont(&lv_font_montserrat_16),0);
  lv_obj_set_style_text_font(kb,crowAccess::keyFont(&lv_font_montserrat_16),LV_PART_ITEMS);
}
static void open(){
  if(g_menu_dropdown){lv_obj_del(g_menu_dropdown);g_menu_dropdown=nullptr;}
  if(window){set_active(window);refresh(nullptr);return;}
  snapshot(ui);syncDrafts();
  chooseDefault=true;sendSlot=255;sendEpoch=0;sendChannel[0]=0;
  window=make_window("LoRa Comm",8,0,1008,547);
  lv_obj_set_style_bg_color(window,crowPlatinum::panel,0);
  lv_obj_add_event_cb(window,deleted,LV_EVENT_DELETE,nullptr);

  // Left: 198px pane, exactly 25% narrower than the old 264px pane.
  // Larger row targets make use of the reclaimed vertical space.
  auto *sidebar=commPanel(6,32,198,308);
  make_label(sidebar,"Channels (* default)",9,6,&lv_font_montserrat_14,C_BLACK);
  for(unsigned i=0;i<CHANNEL_MAX;++i){
    auto *row=channelTiles[i]=netButton(sidebar,"",6,26+46*i,184,44,selectChannel,(void*)(uintptr_t)i);
    lv_obj_set_style_bg_color(row,lv_color_white(),0);
    auto *title=lv_obj_get_child(row,0);lv_obj_set_width(title,128);
    lv_label_set_long_mode(title,LV_LABEL_LONG_DOT);lv_obj_set_style_text_align(title,LV_TEXT_ALIGN_LEFT,0);
    lv_obj_align(title,LV_ALIGN_LEFT_MID,3,0);
    channelMarks[i]=lv_label_create(row);lv_obj_set_style_text_font(channelMarks[i],&lv_font_montserrat_12,0);
    lv_obj_set_style_text_color(channelMarks[i],C_BLACK,0);lv_obj_set_width(channelMarks[i],39);
    lv_obj_set_style_text_align(channelMarks[i],LV_TEXT_ALIGN_CENTER,0);
    lv_obj_align(channelMarks[i],LV_ALIGN_RIGHT_MID,-2,0);lv_label_set_text(channelMarks[i],"");
    lv_obj_add_flag(row,LV_OBJ_FLAG_HIDDEN);
  }
  defaultButton=netButton(sidebar,"Set as default",6,266,184,35,defaultCb);

  // Right: selected channel only, with an explicit recipient heading and composer.
  commPanel(214,32,770,308);
  chatTitle=make_label(window,"Choose a channel",223,39,&lv_font_montserrat_16,C_BLACK);
  lv_obj_set_width(chatTitle,345);lv_label_set_long_mode(chatTitle,LV_LABEL_LONG_DOT);
  // Feedback sits in the existing chat heading (no extra rows above or below).
  // Preserve explicit emergency confirmation, send failures and cooldown guidance.
  statusLabel=make_label(window,"Starting LoRa...",574,35,&lv_font_montserrat_12,C_DARK);
  lv_obj_set_width(statusLabel,402);lv_label_set_long_mode(statusLabel,LV_LABEL_LONG_DOT);
  lv_obj_set_style_text_align(statusLabel,LV_TEXT_ALIGN_RIGHT,0);
  countLabel=make_label(window,"",574,53,&lv_font_montserrat_12,C_DARK);
  lv_obj_set_width(countLabel,402);lv_label_set_long_mode(countLabel,LV_LABEL_LONG_DOT);
  lv_obj_set_style_text_align(countLabel,LV_TEXT_ALIGN_RIGHT,0);
  logBox=lv_obj_create(window);lv_obj_set_pos(logBox,222,73);lv_obj_set_size(logBox,754,217);
  lv_obj_set_style_bg_color(logBox,lv_color_white(),0);
  lv_obj_set_style_border_width(logBox,1,0);lv_obj_set_style_border_color(logBox,C_BLACK,0);
  lv_obj_set_style_radius(logBox,3,0);lv_obj_set_style_pad_all(logBox,7,0);
  lv_obj_set_scroll_dir(logBox,LV_DIR_VER);lv_obj_set_scrollbar_mode(logBox,LV_SCROLLBAR_MODE_AUTO);
  logLabel=lv_label_create(logBox);lv_obj_set_width(logLabel,728);lv_label_set_long_mode(logLabel,LV_LABEL_LONG_WRAP);
  lv_obj_set_style_text_font(logLabel,crowAccess::textFont(&lv_font_montserrat_14),0);lv_obj_set_style_text_color(logLabel,C_BLACK,0);
  lv_obj_set_pos(logLabel,0,0);
  message=field("Type a channel message...",222,296,632,MAX_TEXT_BYTES);
  lv_obj_add_event_cb(message,rememberDraft,LV_EVENT_VALUE_CHANGED,nullptr);
  sendButton=netButton(window,"Send",862,296,114,38,action);
  keyboard=lv_keyboard_create(window);lv_obj_set_size(keyboard,978,189);lv_obj_align(keyboard,LV_ALIGN_TOP_LEFT,6,344);
  commKeyboardStyle(keyboard);
  lv_keyboard_set_mode(keyboard,LV_KEYBOARD_MODE_TEXT_LOWER);
  lv_keyboard_set_textarea(keyboard,pendingId?nullptr:message);
  displayedRev=UINT32_MAX;refresh(nullptr);
}
static void menuCb(lv_event_t *){open();}
static void createMenu(lv_obj_t *bar){
  retro::makeStatusIcon(menuGlyph,bar,0,&retro_art::status_mesh_off,menuCb);
  statusIcon();
}
static void begin() {
  // Publish startup state and initialize shared handles while LVGL is locked.
  lock_ui();
  worker.history.magic=HISTORY_MAGIC;
  worker.config=defaults();
  worker.routing=defaultRouting();
  copyText(worker.status,sizeof(worker.status),"Starting SX1262...");
  snapshotLock=xSemaphoreCreateMutex();
  commands=xQueueCreate(2,sizeof(Command));
  if (!snapshotLock || !commands) {
    copyText(worker.status,sizeof(worker.status),"Mesh task allocation failed. Restart CrowPanel.");
    published=worker; ui=worker; commands=nullptr;
  } else {
    published=worker;
    if(xTaskCreate(radioTask,"mesh-radio",12288,nullptr,2,nullptr)!=pdPASS) {
      commands=nullptr;
      copyText(worker.status,sizeof(worker.status),"Mesh task could not start.");
      publish();
    }
  }
  lv_timer_create(refresh,200,nullptr);
  unlock_ui();
}
} // namespace mesh

#include "MeshSettings.h"
