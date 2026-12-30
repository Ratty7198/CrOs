#pragma once
// LVGL-task-only widget tracking; preferences saved from Arduino loop.
#include <Preferences.h>
#include <atomic>
namespace crowInput {
static Preferences prefs;
static bool prefOK=false, enabled=true, ukLayout=true;
static std::atomic<int> pending{-1}, layoutPending{-1}, saved{0};
struct Pad {lv_obj_t *obj=nullptr;bool wanted=true;};
static Pad pads[32];
static lv_obj_t *focused=nullptr;
static lv_obj_t *fields[64]={};
static void padDeleted(lv_event_t*e){
  auto*p=(lv_obj_t*)lv_event_get_target(e);
  for(auto &k:pads)if(k.obj==p){k.obj=nullptr;break;}
}
static void apply(Pad &k){
  if(!k.obj)return;
  if(enabled&&k.wanted)lv_obj_clear_flag(k.obj,LV_OBJ_FLAG_HIDDEN);
  else lv_obj_add_flag(k.obj,LV_OBJ_FLAG_HIDDEN);
}
static void registerPad(lv_obj_t *p){
  for(auto &k:pads)if(!k.obj){k={p,true};lv_obj_add_event_cb(p,padDeleted,LV_EVENT_DELETE,nullptr);apply(k);return;}
  // Safe behaviour if an unexpectedly large number of windows are open.
  if(!enabled)lv_obj_add_flag(p,LV_OBJ_FLAG_HIDDEN);
}
static void clearFlag(lv_obj_t *p,lv_obj_flag_t f){
  if(f&LV_OBJ_FLAG_HIDDEN){
    for(auto &k:pads)if(k.obj==p){k.wanted=true;if(!enabled)f=(lv_obj_flag_t)(f&~LV_OBJ_FLAG_HIDDEN);break;}
  }
  if(f)lv_obj_clear_flag(p,f);
}
static void addFlag(lv_obj_t *p,lv_obj_flag_t f){
  if(f&LV_OBJ_FLAG_HIDDEN)for(auto &k:pads)if(k.obj==p){k.wanted=false;break;}
  lv_obj_add_flag(p,f);
}
#if LV_USE_KEYBOARD
static lv_obj_t* createKeyboard(lv_obj_t*p){auto*k=lv_keyboard_create(p);registerPad(k);return k;}
#endif
static void fieldDeleted(lv_event_t*e){
  auto*f=(lv_obj_t*)lv_event_get_target(e);if(focused==f)focused=nullptr;
  for(auto &p:fields)if(p==f){p=nullptr;break;}
}
static bool belongs(lv_obj_t *f,lv_obj_t *w){
  if(!w||!f)return false;
  for(auto*p=f;p;p=lv_obj_get_parent(p))if(p==w)return true;
  return false;
}
static bool usable(lv_obj_t*f){
  if(!f||!belongs(f,g_active_window))return false;
  for(auto*p=f;p;p=lv_obj_get_parent(p)){
    if(lv_obj_has_flag(p,LV_OBJ_FLAG_HIDDEN)||lv_obj_has_state(p,LV_STATE_DISABLED))return false;
  }
  return true;
}
static void fieldFocus(lv_event_t*e){
  auto*f=(lv_obj_t*)lv_event_get_target(e); focused=f;
  // Activate containing window, including a previously inactive one.
  for(auto*p=f;p;p=lv_obj_get_parent(p)){
    if(lv_obj_get_parent(p)==g_window_layer){if(g_active_window!=p)set_active(p);break;}
  }
}
static lv_obj_t* createField(lv_obj_t*p){
  auto*f=lv_textarea_create(p);for(auto &v:fields)if(!v){v=f;break;}
  lv_obj_add_event_cb(f,fieldDeleted,LV_EVENT_DELETE,nullptr);
  lv_obj_add_event_cb(f,fieldFocus,LV_EVENT_FOCUSED,nullptr);
  lv_obj_add_event_cb(f,fieldFocus,LV_EVENT_PRESSED,nullptr);
  // First text field in a new window is ready for physical typing.
  if(!usable(focused))focused=f;
  crowPlatinum::field(f);
  return f;
}
static lv_obj_t *target(){
  if(usable(focused))return focused;
  for(auto*p:fields)if(usable(p)){focused=p;return p;}
  return nullptr;
}
static void tab(bool back){
  int i=-1;for(int n=0;n<64;n++)if(fields[n]&&fields[n]==focused){i=n;break;}
  for(int n=1;n<=64;n++){int j=(i+(back?-n:n)+128)%64;if(usable(fields[j])){focused=fields[j];lv_obj_send_event(focused,LV_EVENT_FOCUSED,nullptr);return;}}
}
static void setEnabled(bool b){enabled=b;for(auto &k:pads)apply(k);pending.store(b?1:0);}
static void init(){prefOK=prefs.begin("crow-input",false);enabled=!prefOK||prefs.getUChar("osk",1)!=0;ukLayout=!prefOK||prefs.getUChar("uk",1)!=0;}
static void setLayout(bool b){ukLayout=b;layoutPending.store(b?1:0);}
static void service(){
 int p=pending.exchange(-1),l=layoutPending.exchange(-1);if(p<0&&l<0)return;
 bool ok=prefOK;if(p>=0&&prefOK)ok=prefs.putUChar("osk",p)==1;
 if(l>=0&&prefOK)ok=(prefs.putUChar("uk",l)==1)&&ok;
 saved.store(ok?1:-1);
}
}
// Scope wrappers to this sketch's app headers. All widget creation is on LVGL task.
#define lv_textarea_create(p) crowInput::createField(p)
#if LV_USE_KEYBOARD
#define lv_keyboard_create(p) crowInput::createKeyboard(p)
#endif
#define lv_obj_clear_flag(p,f) crowInput::clearFlag(p,f)
#define lv_obj_add_flag(p,f) crowInput::addFlag(p,f)
