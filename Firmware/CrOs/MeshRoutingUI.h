#pragma once
// Included inside namespace mesh by MeshSettings.h, following its common form helpers.
// Page is created on the deferred refresh timer, with lazy keyboard creation.
static const char *routingPresets[]={"","yorkshire","eng-yh","northwest","eng-ne"};
static void routingFormUpdate(bool reload){
  if(!regionBox)return;
  if(routingSlot>=CHANNEL_MAX||!ui.channels[routingSlot][0]){
    routingSlot=NO_CHANNEL;
    for(unsigned i=0;i<CHANNEL_MAX;++i)if(ui.channels[i][0]){routingSlot=i;break;}
    reload=true;
  }
  if(reload){
    editHashBytes=ui.routing.hashBytes>=1&&ui.routing.hashBytes<=3?ui.routing.hashBytes:1;
    lv_textarea_set_text(regionBox,routingSlot<CHANNEL_MAX?routeRegion(ui.routing,routingSlot,ui.channels[routingSlot]):"");
  }
  char b[80];
  snprintf(b,sizeof(b),"Channel: %s",routingSlot<CHANNEL_MAX?ui.channels[routingSlot]:"None configured");
  buttonText(routingChannel,b);
  snprintf(b,sizeof(b),"%u-byte path%s",editHashBytes,editHashBytes==1?" (compatible)":"");
  buttonText(pathButton,b);
}
static void routingSelect(lv_event_t*){
  if(pendingId)return;
  for(unsigned i=1;i<=CHANNEL_MAX;++i){
    unsigned slot=routingSlot<CHANNEL_MAX?(routingSlot+i)%CHANNEL_MAX:i-1;
    if(ui.channels[slot][0]){routingSlot=slot;break;}
  }
  settingsDetachKeyboard();routingFormUpdate(true);
  settingsNoteText("Select region for this channel. Tap Apply & save.");
}
static void routingPath(lv_event_t*){
  if(pendingId)return;
  editHashBytes=editHashBytes==3?1:editHashBytes+1;
  routingFormUpdate(false);
  settingsNoteText(editHashBytes==1?"1 byte is recommended for mixed repeater firmware.":
    "Warning: repeaters before MeshCore 1.14 reject 2/3-byte paths.");
}
static void routingPreset(lv_event_t*e){
  if(pendingId)return;
  unsigned i=(unsigned)(uintptr_t)lv_event_get_user_data(e);
  if(i>=sizeof(routingPresets)/sizeof(routingPresets[0]))return;
  lv_textarea_set_text(regionBox,routingPresets[i]);
  settingsNoteText(i?"Region selected. Tap Apply & save.":"Unscoped selected. Some repeaters block unscoped traffic.");
}
static void routingSave(lv_event_t*){
  if(pendingId||routingSlot>=CHANNEL_MAX||!ui.channels[routingSlot][0])return;
  char canonical[REGION_MAX+1]={};
  if(!normalizeRegion(lv_textarea_get_text(regionBox),canonical)){
    settingsNoteText("Use a named public region (letters, digits, hyphen), or blank for unscoped.");
    return;
  }
  Command cmd{};cmd.kind=Kind::RoutingSettings;cmd.slot=routingSlot;cmd.hashBytes=editHashBytes;
  copyText(cmd.text,sizeof(cmd.text),canonical);
  copyText(cmd.keyText,sizeof(cmd.keyText),ui.channels[routingSlot]);
  submitSetting(cmd);
}
static void buildRoutingPage(){
  if(sendSlot<CHANNEL_MAX&&ui.channels[sendSlot][0])routingSlot=sendSlot;
  routingChannel=netButton(settingsPage,"Channel: None",12,6,374,38,routingSelect);
  pathButton=netButton(settingsPage,"1-byte path (compatible)",504,6,340,38,routingPath);
  make_label(settingsPage,"Region scope (per channel)",12,55,&lv_font_montserrat_14,C_BLACK);
  regionBox=settingsField(settingsPage,"Blank = unscoped",12,77,500,REGION_MAX+1);
  lv_textarea_set_accepted_chars(regionBox,"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-*#");
  routingApply=netButton(settingsPage,"Apply & save",524,77,320,38,routingSave);
  static const char*labels[]={"Unscoped","yorkshire","eng-yh","northwest","eng-ne"};
  for(unsigned i=0;i<5;++i)regionPresets[i]=netButton(settingsPage,labels[i],12+i*168,129,158,36,routingPreset,(void*)(uintptr_t)i);
  auto *tip=make_label(settingsPage,"Yorkshire: choose yorkshire or eng-yh for #yorkshire.\nRegion is saved separately for each channel; the path size applies to all outgoing messages.",12,178,&lv_font_montserrat_14,C_DARK);
  lv_obj_set_width(tip,832);lv_label_set_long_mode(tip,LV_LABEL_LONG_WRAP);
  auto *warning=make_label(settingsPage,"1 byte is safest for mixed repeater firmware. Tap the scope field for a custom region.",12,227,&lv_font_montserrat_14,C_DARK);
  lv_obj_set_width(warning,832);lv_label_set_long_mode(warning,LV_LABEL_LONG_WRAP);
  routingFormUpdate(true);
}
static void routingControls(bool busy){
  bool any=routingSlot<CHANNEL_MAX&&ui.channels[routingSlot][0];
  netDisable(regionBox,busy||!any);netDisable(routingChannel,busy||!any);netDisable(pathButton,busy||!any);netDisable(routingApply,busy||!any);
  for(auto*b:regionPresets)netDisable(b,busy||!any);
}
