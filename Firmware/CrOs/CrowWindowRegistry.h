#pragma once
// GUI task only. Close through the original button, never terminate a FreeRTOS task.
namespace crowWindows {
struct Item {lv_obj_t *win,*close;char title[48];};
static Item items[40]{};
static uint32_t revision=0;
static void gone(lv_event_t*e){
  auto*o=(lv_obj_t*)lv_event_get_target(e);
  for(auto&i:items)if(i.win==o){i={};++revision;return;}
  for(auto&i:items)if(i.close==o){i.close=nullptr;++revision;return;}
}
static void setClose(lv_obj_t*w,lv_obj_t*b){
  for(auto&i:items)if(i.win==w){
    i.close=b;if(b)lv_obj_add_event_cb(b,gone,LV_EVENT_DELETE,nullptr);++revision;return;
  }
}
static void add(lv_obj_t*w,lv_obj_t*b,const char*title){
  for(auto&i:items)if(!i.win){
    i.win=w;snprintf(i.title,sizeof(i.title),"%s",title);
    lv_obj_add_event_cb(w,gone,LV_EVENT_DELETE,nullptr);
    setClose(w,b);return;
  }
}
static bool requestClose(lv_obj_t*w){
  for(auto&i:items)if(i.win==w&&i.close){
    // Some applications asynchronously stop or prompt before closing.
    lv_obj_send_event(i.close,LV_EVENT_CLICKED,nullptr);return true;
  }
  return false;
}
}
