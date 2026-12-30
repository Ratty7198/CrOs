#pragma once
// V4.1: low-stack Channels transition. Included at the end of MeshMessenger.h.
 // Keep LVGL_PORT_TASK_STACK_SIZE at (16 * 1024) in your active lvgl_port.h.
 // All LVGL operations run on its timer task, not the radio task.
namespace mesh {
static lv_obj_t *settingsWin=nullptr,*settingsPage=nullptr,*settingsStatus=nullptr;
static lv_obj_t *radioTab=nullptr,*chanTab=nullptr,*routingTab=nullptr,*generalTab=nullptr;
static lv_obj_t *regionBox=nullptr,*routingChannel=nullptr,*pathButton=nullptr,*routingApply=nullptr;
static lv_obj_t *regionPresets[5]={};
static uint8_t routingSlot=0,editHashBytes=1;
static lv_obj_t *settingsKeyboard=nullptr,*frequencyBox=nullptr,*enableBox=nullptr,*rxOnlyBox=nullptr;
static lv_obj_t *bwButton=nullptr,*sfButton=nullptr,*crButton=nullptr,*powerButton=nullptr,*preButton=nullptr;
static lv_obj_t *radioHint=nullptr,*applyButton=nullptr,*restoreButton=nullptr;
static lv_obj_t *presetButtons[3]={};
static lv_obj_t *channelNameBox=nullptr,*channelKeyBox=nullptr,*channelList=nullptr,*channelSelection=nullptr;
static lv_obj_t *addButton=nullptr,*removeButton=nullptr,*showKeyBox=nullptr;
static lv_obj_t *settingsDefaultButton=nullptr,*restorePublicButton=nullptr;
static lv_obj_t *nodeField=nullptr,*saveNodeButton=nullptr,*clearHistoryButton=nullptr,*historySummary=nullptr;
static lv_obj_t *channelRows[CHANNEL_MAX]={};
static RadioConfig editRadio{};
static bool showChannels=false, showRouting=false, showGeneral=false, settingsLoaded=false;
static uint8_t removeSlot=255;
static uint32_t settingsJob=0,listRev=UINT32_MAX,removeUntil=0,removeEpoch=0,clearHistoryUntil=0;
static uint8_t listDefault=NO_CHANNEL;
static Kind settingsKind=Kind::RadioSettings;
static bool clearHistoryArmed=false;
static char settingsNote[160]={};
// Touch callbacks request work. The existing LVGL refresh timer constructs
// pages and keyboards once the original input/event callback has unwound.
static int requestedPage=-1;
static lv_obj_t *requestedField=nullptr;
static bool updatingRadioForm=false;
static lv_obj_t *makeSettingsKeyboard(bool numeric);
static void settingsTrace(const char *stage) {
#if defined(INCLUDE_uxTaskGetStackHighWaterMark) && INCLUDE_uxTaskGetStackHighWaterMark
  Serial.printf("[MeshUI] %s | stack high-water: %u\n",stage,
                (unsigned)uxTaskGetStackHighWaterMark(nullptr));
#else
  Serial.printf("[MeshUI] %s\n",stage);
#endif
}

static void settingsNoteText(const char *s) {
  copyText(settingsNote,sizeof(settingsNote),s);
  networkLabel(settingsStatus,s);
}
static void settingsDetachKeyboard() {
  if(settingsKeyboard) lv_keyboard_set_textarea(settingsKeyboard,nullptr);
}
static void settingsFieldFocus(lv_event_t *e) {
  if(!settingsWin || pendingId) return;
  requestedField=(lv_obj_t*)lv_event_get_target(e);
}
static void serviceSettingsKeyboard() {
  if(!requestedField || pendingId || !settingsPage) return;
  lv_obj_t *target=requestedField;
  requestedField=nullptr;
  // Pending pointer is cleared before changing/closing pages. Only bind to
  // a currently existing field, never a destroyed textarea.
  if(target!=frequencyBox && target!=channelNameBox && target!=channelKeyBox && target!=regionBox && target!=nodeField) return;
  bool numeric=target==frequencyBox;
  if(!settingsKeyboard) {
    settingsTrace(numeric?"Creating frequency keyboard":"Creating channel keyboard");
    settingsKeyboard=makeSettingsKeyboard(numeric);
    settingsTrace("Keyboard created");
  } else lv_keyboard_set_mode(settingsKeyboard,numeric?LV_KEYBOARD_MODE_NUMBER:LV_KEYBOARD_MODE_TEXT_LOWER);
  lv_keyboard_set_textarea(settingsKeyboard,target);
  lv_obj_clear_flag(settingsKeyboard,LV_OBJ_FLAG_HIDDEN);
  settingsTrace("Keyboard attached");
}
static lv_obj_t *settingsField(lv_obj_t *parent,const char *hint,
                              int x,int y,int w,unsigned maxLen,bool masked=false) {
  lv_obj_t *f=lv_textarea_create(parent);
  lv_obj_set_pos(f,x,y); lv_obj_set_size(f,w,38);
  lv_textarea_set_one_line(f,true);
  lv_textarea_set_max_length(f,maxLen);
  lv_textarea_set_placeholder_text(f,hint);
  lv_textarea_set_password_mode(f,masked);
  if(masked) lv_textarea_set_password_show_time(f,0);
  lv_obj_set_style_text_font(f,&lv_font_montserrat_16,0);
  lv_obj_set_style_text_color(f,C_BLACK,0);
  lv_obj_set_style_bg_color(f,lv_color_white(),0);
  lv_obj_set_style_border_width(f,1,0);
  lv_obj_set_style_border_color(f,lv_color_hex(0x75878C),0);
  lv_obj_set_style_radius(f,3,0); lv_obj_set_style_pad_all(f,6,0);
  lv_obj_add_event_cb(f,settingsFieldFocus,LV_EVENT_CLICKED,nullptr);
  return f;
}
static void buttonText(lv_obj_t *button,const char *s) {
  if(button) networkLabel((lv_obj_t*)lv_obj_get_child(button,0),s);
}
static void radioFormUpdate(bool loadFrequency=false) {
  if(!frequencyBox || updatingRadioForm) return;
  updatingRadioForm=true;
  char buf[120];
  if(loadFrequency) {
    snprintf(buf,sizeof(buf),"%.3f",editRadio.freqKHz/1000.0);
    lv_textarea_set_text(frequencyBox,buf);
    if(editRadio.enabled) lv_obj_add_state(enableBox,LV_STATE_CHECKED);
    else lv_obj_clear_state(enableBox,LV_STATE_CHECKED);
    if(editRadio.rxOnly) lv_obj_add_state(rxOnlyBox,LV_STATE_CHECKED);
    else lv_obj_clear_state(rxOnlyBox,LV_STATE_CHECKED);
  }
  snprintf(buf,sizeof(buf),"%.1f kHz",editRadio.bw10/10.0); buttonText(bwButton,buf);
  snprintf(buf,sizeof(buf),"SF %u",editRadio.sf); buttonText(sfButton,buf);
  snprintf(buf,sizeof(buf),"4/%u",editRadio.cr); buttonText(crButton,buf);
  snprintf(buf,sizeof(buf),"%u dBm",editRadio.power); buttonText(powerButton,buf);
  snprintf(buf,sizeof(buf),"%u symbols",editRadio.preamble); buttonText(preButton,buf);
  RadioConfig preview=editRadio;
  preview.enabled=lv_obj_has_state(enableBox,LV_STATE_CHECKED);
  preview.rxOnly=lv_obj_has_state(rxOnlyBox,LV_STATE_CHECKED);
  if(!parseFrequency(lv_textarea_get_text(frequencyBox),preview.freqKHz))
    networkLabel(radioHint,"Enter a frequency from 863.000 to 870.000 MHz (3 decimal places max).");
  else if(!preview.enabled) networkLabel(radioHint,"LoRa will stop receiving and transmitting after Apply.");
  else if(!txBand(preview)) networkLabel(radioHint,"Outside this firmware's TX band: receive-only will be enforced.");
  else if(preview.rxOnly) networkLabel(radioHint,"Receive-only: sending is disabled.");
  else networkLabel(radioHint,"Manual TX only; channel check and airtime-based cooldown retained.");
  updatingRadioForm=false;
}
static void radioChanged(lv_event_t *) { radioFormUpdate(); }
static void cycleRadio(lv_event_t *e) {
  if(pendingId) return;
  switch((uintptr_t)lv_event_get_user_data(e)) {
    case 1: editRadio.bw10=editRadio.bw10==625?1250:editRadio.bw10==1250?2500:625; break;
    case 2: editRadio.sf=editRadio.sf==12?7:editRadio.sf+1; break;
    case 3: editRadio.cr=editRadio.cr==8?5:editRadio.cr+1; break;
    case 4: editRadio.power=editRadio.power>=22?0:editRadio.power+2; break;
    case 5: editRadio.preamble=editRadio.preamble>=32?8:editRadio.preamble+8; break;
  }
  radioFormUpdate();
}
static void presetCb(lv_event_t *e) {
  if(pendingId) return;
  unsigned p=(unsigned)(uintptr_t)lv_event_get_user_data(e);
  bool enabled=lv_obj_has_state(enableBox,LV_STATE_CHECKED);
  bool rxOnly=lv_obj_has_state(rxOnlyBox,LV_STATE_CHECKED);
  uint8_t power=editRadio.power;
  editRadio=defaults();
  editRadio.enabled=enabled; editRadio.rxOnly=rxOnly; editRadio.power=power;
  if(p==1 || p==2) {
    editRadio.freqKHz=869525; editRadio.bw10=2500;
    editRadio.sf=p==1?10:11; editRadio.cr=5;
  }
  radioFormUpdate(true);
  settingsNoteText("Preset loaded. Tap Apply & save to use it.");
}
static void restoreCb(lv_event_t *) {
  if(pendingId) return;
  editRadio=defaults();
  // Preserve explicit LoRa off and listen-only while resetting radio parameters.
  editRadio.enabled=lv_obj_has_state(enableBox,LV_STATE_CHECKED);
  editRadio.rxOnly=lv_obj_has_state(rxOnlyBox,LV_STATE_CHECKED);
  radioFormUpdate(true);
  settingsNoteText("Proven radio parameters restored. Tap Apply & save.");
}
static bool submitSetting(Command &cmd) {
  if(!queueCommand(cmd)) {
    settingsNoteText("Messenger is busy or not started. Try again."); return false;
  }
  settingsJob=cmd.id;settingsKind=cmd.kind;clearHistoryArmed=false;
  settingsDetachKeyboard();
  settingsNoteText("Working...");
  return true;
}
static void applyCb(lv_event_t *) {
  if(pendingId) return;
  RadioConfig c=editRadio;
  if(!parseFrequency(lv_textarea_get_text(frequencyBox),c.freqKHz)) {
    settingsNoteText("Invalid frequency. Enter 863.000 to 870.000 MHz."); return;
  }
  c.enabled=lv_obj_has_state(enableBox,LV_STATE_CHECKED);
  c.rxOnly=lv_obj_has_state(rxOnlyBox,LV_STATE_CHECKED);
  if(!validRadio(c)) { settingsNoteText("Invalid radio parameters."); return; }
  if(!txBand(c)) c.rxOnly=1;
  Command cmd{}; cmd.kind=Kind::RadioSettings; cmd.config=c;
  submitSetting(cmd);
}
static void addCb(lv_event_t *) {
  if(pendingId) return;
  const char *name=lv_textarea_get_text(channelNameBox);
  const char *key=lv_textarea_get_text(channelKeyBox);
  bool isPublic=!strcmp(name,"Public");
  if((!isPublic&&!validChannelName(name))||strlen(key)>32){
    settingsNoteText("Name: 1-24 bytes. Key: 32 hex or 24 Base64 characters."); return;
  }
  uint8_t parsed[16];
  if((isPublic||name[0]=='#')?strlen(key)!=0:!parseKey(key,parsed)){
    settingsNoteText("Public or hashtag: leave key empty. Shared channel: enter its key.");return;
  }
  Command cmd{}; cmd.kind=Kind::AddChannel;
  copyText(cmd.text,sizeof(cmd.text),name);
  copyText(cmd.keyText,sizeof(cmd.keyText),key);
  submitSetting(cmd);
  memset(&cmd,0,sizeof(cmd)); memset(parsed,0,sizeof(parsed));
}
static bool selectedSettingChannel(){
  return removeSlot<CHANNEL_MAX&&ui.channels[removeSlot][0]&&removeEpoch==ui.channelEpoch[removeSlot];
}
static void updateSettingsChannelRows(){
  if(!channelList)return;
  for(unsigned i=0;i<CHANNEL_MAX;++i)if(channelRows[i]){
    char b[64];snprintf(b,sizeof(b),"%s%s",ui.channels[i],i==ui.defaultSlot?" (*)":"");
    buttonText(channelRows[i],b);
    lv_obj_set_style_bg_color(channelRows[i],lv_color_hex(selectedSettingChannel()&&i==removeSlot?0xB8B8B8:0xFFFFFF),0);
  }
  char b[80];snprintf(b,sizeof(b),"Selected: %s",selectedSettingChannel()?ui.channels[removeSlot]:"Choose channel");
  networkLabel(channelSelection,b);
  listDefault=ui.defaultSlot;
}
static void channelRowCb(lv_event_t *e){
  if(pendingId)return;
  unsigned slot=(unsigned)(uintptr_t)lv_event_get_user_data(e);
  removeUntil=0;removeSlot=slot<CHANNEL_MAX&&ui.channels[slot][0]?slot:NO_CHANNEL;
  removeEpoch=removeSlot<CHANNEL_MAX?ui.channelEpoch[removeSlot]:0;
  updateSettingsChannelRows();
}
static void removeCb(lv_event_t *){
  if(pendingId||!selectedSettingChannel())return;
  if(!removeUntil||(int32_t)(millis()-removeUntil)>=0){
    removeUntil=millis()+5000;
    settingsNoteText("Tap Remove again within 5 seconds to confirm. History is retained.");return;
  }
  Command cmd{};cmd.kind=Kind::RemoveChannel;cmd.slot=removeSlot;cmd.channelEpoch=removeEpoch;
  copyText(cmd.text,sizeof(cmd.text),ui.channels[removeSlot]);
  removeUntil=0;submitSetting(cmd);
}
static void settingsDefaultCb(lv_event_t *){
  if(pendingId||!selectedSettingChannel()||ui.defaultSlot==removeSlot)return;
  if(emergencyChannel(ui.channels[removeSlot])){settingsNoteText("Emergency/SOS channels cannot be the default.");return;}
  Command cmd{};cmd.kind=Kind::DefaultChannel;cmd.slot=removeSlot;cmd.channelEpoch=removeEpoch;
  copyText(cmd.keyText,sizeof(cmd.keyText),ui.channels[removeSlot]);
  submitSetting(cmd);
}
static void restorePublicCb(lv_event_t *){
  if(pendingId)return;
  Command cmd{};cmd.kind=Kind::AddChannel;copyText(cmd.text,sizeof(cmd.text),"Public");
  submitSetting(cmd);
}
static void saveNodeCb(lv_event_t *){
  if(pendingId||!nodeField)return;
  const char *name=lv_textarea_get_text(nodeField);
  if(!validName(name)){settingsNoteText("Name: 1-24 bytes; no colon or control characters.");return;}
  Command cmd{};cmd.kind=Kind::Name;copyText(cmd.text,sizeof(cmd.text),name);
  submitSetting(cmd);
}
static void clearHistoryCb(lv_event_t *){
  if(pendingId||!settingsWin)return;
  if(!clearHistoryArmed||(int32_t)(millis()-clearHistoryUntil)>=0||g_active_window!=settingsWin){
    set_active(settingsWin);clearHistoryArmed=true;clearHistoryUntil=millis()+5000;
    settingsNoteText("Tap Confirm clear within 5 seconds to delete ALL local history.");
    buttonText(clearHistoryButton,"Confirm clear");return;
  }
  clearHistoryArmed=false;
  Command cmd{};cmd.kind=Kind::Clear;submitSetting(cmd);
  buttonText(clearHistoryButton,"Clear history");
}
static void showKeyCb(lv_event_t *) {
  if(channelKeyBox) lv_textarea_set_password_mode(channelKeyBox,
                        !lv_obj_has_state(showKeyBox,LV_STATE_CHECKED));
}
static void clearPagePointers() {
  requestedField=nullptr;
  settingsKeyboard=frequencyBox=enableBox=rxOnlyBox=nullptr;
  regionBox=routingChannel=pathButton=routingApply=nullptr;
  for(auto &b:regionPresets)b=nullptr;
  bwButton=sfButton=crButton=powerButton=preButton=radioHint=applyButton=restoreButton=nullptr;
  for(auto &b:presetButtons) b=nullptr;
  channelNameBox=channelKeyBox=channelList=channelSelection=addButton=removeButton=showKeyBox=nullptr;
  settingsDefaultButton=restorePublicButton=nodeField=saveNodeButton=clearHistoryButton=historySummary=nullptr;
  clearHistoryArmed=false;
  for(auto &b:channelRows) b=nullptr;
  listRev=UINT32_MAX;listDefault=NO_CHANNEL;removeSlot=NO_CHANNEL;removeEpoch=0;removeUntil=0;
}
static lv_obj_t *makeSettingsKeyboard(bool numeric) {
  lv_obj_t *kb=lv_keyboard_create(settingsPage);
  lv_obj_set_size(kb,832,145);
  lv_obj_align(kb,LV_ALIGN_TOP_LEFT,12,259);
  commKeyboardStyle(kb);
  lv_keyboard_set_mode(kb,numeric?LV_KEYBOARD_MODE_NUMBER:LV_KEYBOARD_MODE_TEXT_LOWER);
  return kb;
}
static void buildRadioPage() {
  enableBox=lv_checkbox_create(settingsPage);
  lv_checkbox_set_text(enableBox,"Enable LoRa (SX1262)");
  lv_obj_set_style_text_font(enableBox,&lv_font_montserrat_14,0); lv_obj_set_style_text_color(enableBox,C_BLACK,0);
  lv_obj_set_pos(enableBox,12,10);
  rxOnlyBox=lv_checkbox_create(settingsPage);
  lv_checkbox_set_text(rxOnlyBox,"Receive only");
  lv_obj_set_style_text_font(rxOnlyBox,&lv_font_montserrat_14,0); lv_obj_set_style_text_color(rxOnlyBox,C_BLACK,0);
  lv_obj_set_pos(rxOnlyBox,300,10);
  lv_obj_add_event_cb(enableBox,radioChanged,LV_EVENT_VALUE_CHANGED,nullptr);
  lv_obj_add_event_cb(rxOnlyBox,radioChanged,LV_EVENT_VALUE_CHANGED,nullptr);

  make_label(settingsPage,"EU/UK presets:",12,44,&lv_font_montserrat_14,C_BLACK);
  presetButtons[0]=netButton(settingsPage,"Narrow (tested)",140,36,170,36,presetCb,(void*)0);
  presetButtons[1]=netButton(settingsPage,"Medium range",321,36,165,36,presetCb,(void*)1);
  presetButtons[2]=netButton(settingsPage,"Long range",497,36,150,36,presetCb,(void*)2);
  make_label(settingsPage,"Frequency (MHz)",12,86,&lv_font_montserrat_14,C_BLACK);
  make_label(settingsPage,"Bandwidth",207,86,&lv_font_montserrat_14,C_BLACK);
  make_label(settingsPage,"Spread",345,86,&lv_font_montserrat_14,C_BLACK);
  make_label(settingsPage,"Coding rate",452,86,&lv_font_montserrat_14,C_BLACK);
  make_label(settingsPage,"TX power",577,86,&lv_font_montserrat_14,C_BLACK);
  make_label(settingsPage,"Preamble",703,86,&lv_font_montserrat_14,C_BLACK);
  frequencyBox=settingsField(settingsPage,"869.618",12,108,180,7);
  lv_textarea_set_accepted_chars(frequencyBox,"0123456789.");
  bwButton=netButton(settingsPage,"62.5 kHz",207,108,128,38,cycleRadio,(void*)1);
  sfButton=netButton(settingsPage,"SF 8",345,108,96,38,cycleRadio,(void*)2);
  crButton=netButton(settingsPage,"4/8",452,108,115,38,cycleRadio,(void*)3);
  powerButton=netButton(settingsPage,"0 dBm",577,108,116,38,cycleRadio,(void*)4);
  preButton=netButton(settingsPage,"16 symbols",703,108,141,38,cycleRadio,(void*)5);
  radioHint=make_label(settingsPage,"",12,158,&lv_font_montserrat_14,C_DARK);
  lv_obj_set_width(radioHint,832); lv_label_set_long_mode(radioHint,LV_LABEL_LONG_WRAP);
  applyButton=netButton(settingsPage,"Apply & save",12,206,180,40,applyCb);
  restoreButton=netButton(settingsPage,"Restore tested values",204,206,220,40,restoreCb);
  make_label(settingsPage,"Fixed: CRC on | private sync word | TCXO 1.6 V",442,214,&lv_font_montserrat_12,C_DARK);
  radioFormUpdate(true);
  lv_obj_add_event_cb(frequencyBox,radioChanged,LV_EVENT_VALUE_CHANGED,nullptr);
}
static void rebuildChannelRows() {
  if(!channelList) return;
  lv_obj_clean(channelList);
  removeUntil=0;removeSlot=NO_CHANNEL;removeEpoch=0;
  networkLabel(channelSelection,"Choose a channel");
  for(unsigned i=0;i<CHANNEL_MAX;++i) {
    channelRows[i]=nullptr;
    if(!ui.channels[i][0]) {
      char empty[40]; snprintf(empty,sizeof(empty),"Slot %u: empty",i+1);
      make_label(channelList,empty,8,i*33+7,&lv_font_montserrat_14,C_DARK);
    } else {
      channelRows[i]=netButton(channelList,ui.channels[i],2,i*33,306,31,channelRowCb,(void*)(uintptr_t)i);
    }
  }
  listRev=ui.channelRev;updateSettingsChannelRows();
}
static void buildChannelsPage() {
  settingsTrace("Channels: creating list");
  make_label(settingsPage,"Configured channels (* default)",12,8,&lv_font_montserrat_14,C_BLACK);
  channelList=lv_obj_create(settingsPage);
  lv_obj_set_pos(channelList,12,30); lv_obj_set_size(channelList,322,172);
  lv_obj_set_style_pad_all(channelList,2,0); lv_obj_set_style_radius(channelList,3,0);
  lv_obj_set_style_border_width(channelList,1,0);
  lv_obj_set_style_border_color(channelList,lv_color_hex(0x75878C),0);
  lv_obj_clear_flag(channelList,LV_OBJ_FLAG_SCROLLABLE);
  channelSelection=make_label(settingsPage,"Choose a channel",12,205,&lv_font_montserrat_12,C_DARK);
  lv_obj_set_width(channelSelection,322);lv_label_set_long_mode(channelSelection,LV_LABEL_LONG_DOT);
  settingsDefaultButton=netButton(settingsPage,"Set as default",12,224,159,30,settingsDefaultCb);
  removeButton=netButton(settingsPage,"Remove",180,224,154,30,removeCb);

  settingsTrace("Channels: creating name and key fields");
  make_label(settingsPage,"Channel name (e.g. #Sheffield)",352,8,&lv_font_montserrat_14,C_BLACK);
  channelNameBox=settingsField(settingsPage,"Channel name",352,30,492,CHANNEL_NAME_MAX);
  make_label(settingsPage,"Shared key (leave blank for #hashtag)",352,77,&lv_font_montserrat_14,C_BLACK);
  channelKeyBox=settingsField(settingsPage,"32 hex / 24 Base64 characters",352,98,492,32,true);
  showKeyBox=lv_checkbox_create(settingsPage);
  lv_checkbox_set_text(showKeyBox,"Show key"); lv_obj_set_pos(showKeyBox,352,145);
  lv_obj_set_style_text_font(showKeyBox,&lv_font_montserrat_14,0); lv_obj_set_style_text_color(showKeyBox,C_BLACK,0);
  lv_obj_add_event_cb(showKeyBox,showKeyCb,LV_EVENT_VALUE_CHANGED,nullptr);
  restorePublicButton=netButton(settingsPage,"Restore Public",524,143,156,38,restorePublicCb);
  addButton=netButton(settingsPage,"Add channel",688,143,156,38,addCb);
  lv_obj_t *tip=make_label(settingsPage,"Public and #hashtag channels are not private.\nFor a shared channel, enter the same key as on your M9.",352,190,&lv_font_montserrat_14,C_DARK);
  lv_obj_set_width(tip,492); lv_label_set_long_mode(tip,LV_LABEL_LONG_WRAP);
  settingsTrace("Channels: filling rows");
  rebuildChannelRows();
  settingsTrace("Channels: page complete; keyboard not allocated");
}
static void buildGeneralPage(){
  make_label(settingsPage,"Node name",12,12,&lv_font_montserrat_16,C_BLACK);
  nodeField=settingsField(settingsPage,"Your node name",12,38,550,MAX_NODE_BYTES);
  lv_textarea_set_text(nodeField,ui.name[0]?ui.name:DEFAULT_NAME);
  saveNodeButton=netButton(settingsPage,"Save name",574,38,180,38,saveNodeCb);
  make_label(settingsPage,"Local message history",12,104,&lv_font_montserrat_16,C_BLACK);
  historySummary=make_label(settingsPage,"",12,132,&lv_font_montserrat_14,C_DARK);
  clearHistoryButton=netButton(settingsPage,"Clear history",12,163,190,40,clearHistoryCb);
  auto *tip=make_label(settingsPage,"Deletes all locally retained messages, not channel membership or radio settings.",12,216,&lv_font_montserrat_14,C_DARK);
  lv_obj_set_width(tip,832);lv_label_set_long_mode(tip,LV_LABEL_LONG_WRAP);
}
// Included inside namespace mesh, after settings field/keyboard helpers.
#include "MeshRoutingUI.h"
static void buildSettingsPage() {
  requestedField=nullptr;
  settingsTrace("Releasing previous settings page");
  settingsDetachKeyboard();
  lv_obj_clean(settingsPage);
  clearPagePointers();
  if(showGeneral)buildGeneralPage();
  else if(showRouting) buildRoutingPage();
  else if(showChannels) buildChannelsPage();
  else { settingsTrace("Building Radio page"); buildRadioPage(); settingsTrace("Radio: page complete"); }
  buttonText(radioTab,(!showChannels&&!showRouting&&!showGeneral)?"Radio settings":"Radio");
  buttonText(chanTab,showChannels?"Channel settings":"Channels");
  buttonText(routingTab,showRouting?"Routing settings":"Routing");
  buttonText(generalTab,showGeneral?"General settings":"General");
}
static void tabCb(lv_event_t *e) {
  if(pendingId || !settingsLoaded) return;
  int page=(int)(uintptr_t)lv_event_get_user_data(e);
  if(page<0||page>3||page==(showGeneral?3:showRouting?2:showChannels?1:0))return;
  // Defer page construction until the timer (avoids nested-event stack exhaustion).
  requestedField=nullptr;
  requestedPage=page;
}
static void refreshSettings() {
  if(!settingsWin) return;
  if(requestedPage>=0 && settingsLoaded && !pendingId) {
    int page=requestedPage;
    requestedPage=-1;
    if(page!=(showGeneral?3:showRouting?2:showChannels?1:0)) {
      settingsTrace(page==3?"Deferred General tab":page==2?"Deferred Routing tab":page==1?"Deferred Channels tab":"Deferred Radio tab");
      showGeneral=page==3;showRouting=page==2;showChannels=page==1;
      editRadio=ui.config;
      settingsNoteText("Tap an input field to open the keyboard.");
      buildSettingsPage();
    }
  }
  if(!settingsLoaded && ui.channelRev && !pendingId) {
    settingsLoaded=true; editRadio=ui.config;
    buildSettingsPage(); settingsNoteText(ui.status);
  }
  if(settingsJob&&ui.resultId==settingsJob){
    settingsJob=0;
    if(ui.resultOk){
      editRadio=ui.config;
      if(showGeneral&&settingsKind==Kind::Name&&nodeField)lv_textarea_set_text(nodeField,ui.name);
      else if(showRouting)routingFormUpdate(true);
      else if(!showChannels&&!showGeneral)radioFormUpdate(true);
      else if(showChannels&&settingsKind==Kind::AddChannel){
        if(channelNameBox)lv_textarea_set_text(channelNameBox,"");
        if(channelKeyBox)lv_textarea_set_text(channelKeyBox,"");
      }
    }
    settingsNoteText(ui.status);
    if(settingsKeyboard)lv_keyboard_set_textarea(settingsKeyboard,showGeneral?nodeField:showRouting?regionBox:showChannels?channelNameBox:frequencyBox);
  }
  if(showChannels&&listRev!=ui.channelRev)rebuildChannelRows();
  else if(showChannels&&listDefault!=ui.defaultSlot)updateSettingsChannelRows();
  serviceSettingsKeyboard();
  bool busy=pendingId || !settingsLoaded || !commands;
  netDisable(radioTab,busy);netDisable(chanTab,busy);netDisable(routingTab,busy);netDisable(generalTab,busy);
  if(showGeneral){
    if(clearHistoryArmed&&(g_active_window!=settingsWin||(int32_t)(millis()-clearHistoryUntil)>=0)){
      clearHistoryArmed=false;buttonText(clearHistoryButton,"Clear history");
    }
    char b[64];snprintf(b,sizeof(b),"%u / %u messages retained",(unsigned)ui.history.count,HISTORY_MAX);
    networkLabel(historySummary,b);
    netDisable(nodeField,busy);netDisable(saveNodeButton,busy);netDisable(clearHistoryButton,busy||!commands);
  }else if(showRouting){routingControls(busy);}
  else if(showChannels) {
    netDisable(channelNameBox,busy); netDisable(channelKeyBox,busy);
    netDisable(showKeyBox,busy); netDisable(addButton,busy);
    for(auto *b:channelRows) netDisable(b,busy);
    bool selected=selectedSettingChannel(),hasPublic=false,hasSpace=false;
    for(unsigned i=0;i<CHANNEL_MAX;++i){hasPublic|=!strcmp(ui.channels[i],"Public");hasSpace|=!ui.channels[i][0];}
    netDisable(removeButton,busy||!selected);
    netDisable(settingsDefaultButton,busy||!selected||removeSlot==ui.defaultSlot||emergencyChannel(selected?ui.channels[removeSlot]:""));
    buttonText(settingsDefaultButton,selected&&ui.defaultSlot==removeSlot?"Default channel":"Set as default");
    netDisable(restorePublicButton,busy||hasPublic||!hasSpace);
    netDisable(addButton,busy||!hasSpace);
  } else {
    netDisable(enableBox,busy); netDisable(rxOnlyBox,busy); netDisable(frequencyBox,busy);
    netDisable(bwButton,busy); netDisable(sfButton,busy); netDisable(crButton,busy);
    netDisable(powerButton,busy); netDisable(preButton,busy);
    for(auto *b:presetButtons) netDisable(b,busy);
    netDisable(applyButton,busy); netDisable(restoreButton,busy);
  }
}
static void settingsDeleted(lv_event_t *e) {
  if(lv_event_get_target(e)!=settingsWin) return;
  requestedPage=-1;
  settingsDetachKeyboard();
  clearPagePointers();
  settingsWin=settingsPage=settingsStatus=radioTab=chanTab=routingTab=generalTab=nullptr;
  settingsLoaded=false;
}
static void openSettings() {
  if(g_menu_dropdown) { lv_obj_del(g_menu_dropdown); g_menu_dropdown=nullptr; }
  if(settingsWin) { set_active(settingsWin); return; }
  snapshot(ui);
  settingsWin=make_window("LoRa Settings",62,8,900,530);
  lv_obj_set_style_bg_color(settingsWin,crowPlatinum::panel,0);
  lv_obj_add_event_cb(settingsWin,settingsDeleted,LV_EVENT_DELETE,nullptr);
  radioTab=netButton(settingsWin,"Radio settings",12,36,166,32,tabCb,(void*)0);
  chanTab=netButton(settingsWin,"Channels",190,36,166,32,tabCb,(void*)1);
  routingTab=netButton(settingsWin,"Routing",368,36,184,32,tabCb,(void*)2);
  generalTab=netButton(settingsWin,"General",564,36,166,32,tabCb,(void*)3);
  settingsStatus=make_label(settingsWin,"Loading...",12,74,&lv_font_montserrat_14,lv_color_hex(0x214B55));
  lv_obj_set_width(settingsStatus,856); lv_label_set_long_mode(settingsStatus,LV_LABEL_LONG_WRAP);
  settingsPage=lv_obj_create(settingsWin);
  lv_obj_set_pos(settingsPage,6,103); lv_obj_set_size(settingsPage,868,408);
  lv_obj_set_style_bg_opa(settingsPage,LV_OPA_TRANSP,0);
  lv_obj_set_style_border_width(settingsPage,0,0); lv_obj_set_style_pad_all(settingsPage,0,0);
  lv_obj_clear_flag(settingsPage,LV_OBJ_FLAG_SCROLLABLE);
  settingsLoaded=ui.channelRev!=0;
  editRadio=settingsLoaded?ui.config:defaults();
  showChannels=false;showRouting=false;showGeneral=false;
  requestedPage=-1;
  buildSettingsPage();
  settingsNoteText(settingsLoaded?ui.status:"Waiting for radio task...");
  refreshSettings();
}
} // namespace mesh
