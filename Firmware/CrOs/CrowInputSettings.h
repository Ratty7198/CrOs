#pragma once
// Bluetooth and keyboard settings have independent window lifetimes.
namespace crowBluetoothSettings {
static lv_obj_t *win=nullptr,*savedLabel=nullptr,*autoBtn=nullptr,*scanBtn=nullptr,*reconnectBtn=nullptr,
                *disconnectBtn=nullptr,*forgetBtn=nullptr,*status=nullptr,*message=nullptr,*rows[8]={};
static int previous=-1,previousErr=0,previousPass=-2,previousSave=-99;
static unsigned previousFlags=0,previousCount=0;
static void deleted(lv_event_t*e){
 if(lv_event_get_target(e)==win){
   win=savedLabel=autoBtn=scanBtn=reconnectBtn=disconnectBtn=forgetBtn=status=message=nullptr;
   for(auto&r:rows)r=nullptr;previous=-1;
 }
}
static void scanCb(lv_event_t*){crowBluetooth::scan();}
static void pairCb(lv_event_t*e){crowBluetooth::pair((unsigned)(uintptr_t)lv_event_get_user_data(e));}
static void reconnectCb(lv_event_t*){crowBluetooth::reconnect();}
static void disconnectCb(lv_event_t*){crowBluetooth::disconnect();}
static void forgetCb(lv_event_t*){crowBluetooth::forget();}
static void autoCb(lv_event_t*){crowBluetooth::setAutoReconnect(!crowBluetooth::autoReconnect.load());}
static void tick(lv_timer_t*){
 if(!win)return;
 using namespace crowBluetooth;
 int p=phase.load(),e=err.load(),pin=passkey.load(),saved=saveState.load();
 bool known=remembered.load(),automatic=autoReconnect.load(),pause=paused.load();
 unsigned flags=(known?1u:0u)|(automatic?2u:0u)|(pause?4u:0u)|
       (keyboardReady.load()?8u:0u)|(mouseReady.load()?16u:0u)|(authenticated.load()?32u:0u)|(autoAttempt.load()?64u:0u);
 unsigned n=p==Results?count.load():0;
 if(p==previous&&e==previousErr&&pin==previousPass&&saved==previousSave&&flags==previousFlags&&n==previousCount)return;
 previous=p;previousErr=e;previousPass=pin;previousSave=saved;previousFlags=flags;previousCount=n;
 networkLabel(savedLabel,known?"Remembered device: yes":"Remembered device: none");
 networkLabel(lv_obj_get_child(autoBtn,0),automatic?"On":"Off");
 char b[190];
 if(pin>=0&&p==Pairing)snprintf(b,sizeof(b),"Type %06d on the Bluetooth keyboard, then Enter.",pin);
 else if(p==Failed&&e!=ERR_NO_BOND)snprintf(b,sizeof(b),"Bluetooth error %d. %s",e,autoAllowed()?"Will retry in 30 seconds.":"Use Scan / Pair or Reconnect.");
 else if(p==Connected)snprintf(b,sizeof(b),"Connected: %s%s%s. %s",keyboardReady.load()?"keyboard":"",
  keyboardReady.load()&&mouseReady.load()?" + ":"",mouseReady.load()?"mouse":"",
  authenticated.load()?"PIN authenticated.":"Encrypted.");
 else snprintf(b,sizeof(b),"%s",crowBluetooth::status());
 networkLabel(status,b);
 const char *hint="";
 if(saved==-1)hint="Unable to save the device or preferences to flash.";
 else if(saved==-2)hint="This HID device did not create a bond; pair again if needed.";
 else if(saved==-3)hint="Saved profile removed; native bond removal failed. Clear pairing on the device.";
 else if(p==Connected&&known)hint=automatic?"Device remembered. Reconnects after restart.":"Device remembered. Auto reconnect is off.";
 else if(known&&pause)hint="Reconnection paused for this session. Tap Reconnect.";
 else if(known&&automatic)hint="The latest bonded device is restored automatically.";
 else if(known)hint="Tap Reconnect to use the remembered device.";
 networkLabel(message,hint);
 bool working=busy(),available=CROW_BT_AVAILABLE;
 netDisable(autoBtn,!available);
 netDisable(scanBtn,!available||working||p==Connected);
 netDisable(reconnectBtn,!available||!known||working||p==Connected);
 netDisable(disconnectBtn,!available||!(p==Connected||p==Pairing||p==Discovering||p==Connecting||p==Scanning||p==Starting||p==Failed));
 netDisable(forgetBtn,!available||!known||working||p==Connected);
 for(unsigned i=0;i<8;i++){
   if(i<n){networkLabel(lv_obj_get_child(rows[i],0),names[i]);lv_obj_remove_flag(rows[i],LV_OBJ_FLAG_HIDDEN);}
   else lv_obj_add_flag(rows[i],LV_OBJ_FLAG_HIDDEN);
 }
}
static void open(){
 if(win){set_active(win);return;}
 win=make_window("Bluetooth",103,4,818,539);
 lv_obj_add_event_cb(win,deleted,LV_EVENT_DELETE,nullptr);
 savedLabel=make_label(win,"",16,45,&lv_font_montserrat_16,C_BLACK);
 make_label(win,"Auto reconnect",461,45,&lv_font_montserrat_16,C_BLACK);
 autoBtn=netButton(win,crowBluetooth::autoReconnect.load()?"On":"Off",632,37,154,42,autoCb);
 scanBtn=netButton(win,"Scan / Pair",16,91,180,42,scanCb);
 reconnectBtn=netButton(win,"Reconnect",210,91,180,42,reconnectCb);
 disconnectBtn=netButton(win,"Disconnect",404,91,180,42,disconnectCb);
 forgetBtn=netButton(win,"Forget device",598,91,188,42,forgetCb);
 status=make_label(win,"",16,147,&lv_font_montserrat_14,C_BLACK);
 lv_obj_set_width(status,768);lv_label_set_long_mode(status,LV_LABEL_LONG_WRAP);
 message=make_label(win,"",16,184,&lv_font_montserrat_14,C_DARK);
 lv_obj_set_width(message,768);lv_label_set_long_mode(message,LV_LABEL_LONG_WRAP);
 for(unsigned i=0;i<8;i++){
   rows[i]=netButton(win,"",16+(i/4)*394,226+(i%4)*58,378,50,pairCb,(void*)(uintptr_t)i);
   lv_obj_set_width(lv_obj_get_child(rows[i],0),356);
   lv_label_set_long_mode(lv_obj_get_child(rows[i],0),LV_LABEL_LONG_DOT);
   lv_obj_add_flag(rows[i],LV_OBJ_FLAG_HIDDEN);
 }
 auto*footer=make_label(win,"BLE HID only, one device at a time. Disconnect before forgetting a device.",16,481,&lv_font_montserrat_14,C_DARK);
 lv_obj_set_width(footer,768);lv_label_set_long_mode(footer,LV_LABEL_LONG_WRAP);
 previous=-1;tick(nullptr);
}
static void request(lv_event_t*){open();}
static void startUi(){lv_timer_create(tick,120,nullptr);}
} // namespace crowBluetoothSettings

namespace crowInputSettings {
static lv_obj_t *win=nullptr,*osk=nullptr,*layout=nullptr,*message=nullptr;
static void deleted(lv_event_t*e){
 if(lv_event_get_target(e)==win)win=osk=layout=message=nullptr;
}
static void toggle(lv_event_t*){
 crowInput::setEnabled(!crowInput::enabled);
 networkLabel(lv_obj_get_child(osk,0),crowInput::enabled?"On":"Off");
 networkLabel(message,"Saving input preferences...");
}
static void changeLayout(lv_event_t*){
 crowInput::setLayout(!crowInput::ukLayout);
 networkLabel(lv_obj_get_child(layout,0),crowInput::ukLayout?"UK":"US");
 networkLabel(message,"Saving input preferences...");
}
static void tick(lv_timer_t*){
 if(!win)return;
 int saved=crowInput::saved.exchange(0);
 if(saved)networkLabel(message,saved>0?"Input preferences saved.":"Changed in RAM; preference save failed.");
}
static void open(){
 if(win){set_active(win);return;}
 win=make_window("Keyboard",260,147,504,235);
 lv_obj_add_event_cb(win,deleted,LV_EVENT_DELETE,nullptr);
 make_label(win,"Onscreen keyboard",16,48,&lv_font_montserrat_16,C_BLACK);
 osk=netButton(win,crowInput::enabled?"On":"Off",306,37,160,42,toggle);
 make_label(win,"Physical keyboard layout",16,105,&lv_font_montserrat_16,C_BLACK);
 layout=netButton(win,crowInput::ukLayout?"UK":"US",306,94,160,42,changeLayout);
 message=make_label(win,"",16,153,&lv_font_montserrat_14,C_DARK);
 lv_obj_set_width(message,450);lv_label_set_long_mode(message,LV_LABEL_LONG_WRAP);
}
static void request(lv_event_t*){open();}
static void startUi(){lv_timer_create(tick,120,nullptr);crowBluetoothSettings::startUi();}
} // namespace crowInputSettings
