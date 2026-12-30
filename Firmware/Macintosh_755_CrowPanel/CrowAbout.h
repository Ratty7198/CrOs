#pragma once
// CroS System Information: original Inkline title and OK-only dialog.
// Existing boot artwork is decoded into a small monochrome inverse logo in PSRAM.
#include "CrowBootArt.h"
#include <esp_heap_caps.h>

namespace crowAbout {
static constexpr int W=566,H=355,CW=W-4,LOGO_W=264,LOGO_H=91;
static lv_obj_t *window=nullptr;
static uint16_t *pixels=nullptr;
static lv_image_dsc_t logoDesc{};

static void releaseLogo(){
  if(pixels){
    lv_image_cache_drop(&logoDesc);
    heap_caps_free(pixels);
    pixels=nullptr;
  }
  logoDesc={};
}
static void logoDeleted(lv_event_t*){releaseLogo();}
static size_t sourceIndex(size_t i){
  const size_t x=((i%LOGO_W)*crowBootArt::width+LOGO_W/2)/LOGO_W;
  const size_t y=((i/LOGO_W)*crowBootArt::height+LOGO_H/2)/LOGO_H;
  return y*crowBootArt::width+x;
}
static bool decodeLogo(){
  if(pixels)return true;
  constexpr size_t count=size_t(LOGO_W)*LOGO_H;
  pixels=(uint16_t*)heap_caps_malloc(count*sizeof(uint16_t),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
  if(!pixels)return false;
  size_t pos=0,dst=0;
  for(size_t i=0;i+2<sizeof(crowBootArt::rle);i+=3){
    unsigned run=crowBootArt::rle[i];
    if(!run||run>crowBootArt::pixels-pos){releaseLogo();return false;}
    uint16_t src=uint16_t(crowBootArt::rle[i+1])|(uint16_t(crowBootArt::rle[i+2])<<8);
    // The existing logo is bright lettering on black. Map its luminance to
    // dark ink on pure white, preserving antialiased edges.
    unsigned g=(src>>5)&63;
    unsigned shade=255-(g*255/63);
    if(shade>=243)shade=255;
    else if(shade<=48)shade=22;
    uint16_t ink=uint16_t((shade>>3)<<11)|uint16_t((shade>>2)<<5)|uint16_t(shade>>3);
    pos+=run;
    while(dst<count&&sourceIndex(dst)<pos)pixels[dst++]=ink;
  }
  if(pos!=crowBootArt::pixels||dst!=count){releaseLogo();return false;}
  logoDesc=retro_art::imageDescriptor((const uint8_t*)pixels,LOGO_W,LOGO_H,
         LOGO_W*sizeof(uint16_t),LV_COLOR_FORMAT_RGB565,count*sizeof(uint16_t));
  return true;
}

static void deleted(lv_event_t *e){
  if(lv_event_get_target(e)!=window)return;
  if(g_active_window==window)g_active_window=nullptr;
  window=nullptr;
}
static lv_obj_t *centered(const char *txt,int y,const lv_font_t *font){
  lv_obj_t *l=make_label(window,txt,10,y,font,C_BLACK);
  lv_obj_set_width(l,CW-20);
  lv_obj_set_style_text_align(l,LV_TEXT_ALIGN_CENTER,0);
  lv_obj_remove_flag(l,LV_OBJ_FLAG_CLICKABLE);
  lv_obj_remove_flag(l,LV_OBJ_FLAG_SCROLLABLE);
  return l;
}
static void open(){
  if(window){set_active(window);return;}
  window=make_window("System Information",(1024-W)/2,(547-H)/2,W,H);
  lv_obj_add_event_cb(window,deleted,LV_EVENT_DELETE,nullptr);
  // Use the existing title bar and drag handling. The standard constructor's
  // first title-bar child is the X button; remove it only from this dialog.
  lv_obj_t *bar=lv_obj_get_child(window,0);
  lv_obj_del(lv_obj_get_child(bar,0));
  lv_obj_set_style_pad_all(window,0,0);
  lv_obj_set_size(bar,CW,32);
  lv_obj_set_pos(bar,0,0);
  crowPlatinum::titleLabel(lv_obj_get_child(bar,0),CW,"System Information");

  if(decodeLogo()){
    lv_obj_t *logo=retro::image(window,&logoDesc);
    lv_obj_set_pos(logo,(CW-LOGO_W)/2,42);
    lv_obj_add_event_cb(logo,logoDeleted,LV_EVENT_DELETE,nullptr);
  }else{
    centered("CroS",72,&lv_font_montserrat_24);
  }
  centered("Version (Beta)",146,&lv_font_montserrat_16);
  centered("ESP32-P4 | 32MB PSRAM | 16MB Flash | 360MHz CPU",181,&lv_font_montserrat_16);
  centered("1024 x 600 Touchscreen",207,&lv_font_montserrat_16);
  centered("WiFi + LoRa + Bluetooth",233,&lv_font_montserrat_16);
  centered("LVGL Desktop Environment",267,&lv_font_montserrat_14);

  lv_obj_t *ok=lv_button_create(window);
  lv_obj_set_size(ok,112,36);
  lv_obj_set_pos(ok,(CW-112)/2,299);
  crowPlatinum::button(ok);
  lv_obj_set_style_pad_all(ok,0,0);
  lv_obj_remove_flag(ok,LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_event_cb(ok,close_window_cb,LV_EVENT_CLICKED,window);
  crowWindows::setClose(window,ok);
  lv_obj_t *caption=lv_label_create(ok);
  lv_label_set_text(caption,"OK");
  lv_obj_set_style_text_font(caption,&lv_font_montserrat_16,0);
  lv_obj_set_style_text_color(caption,C_BLACK,0);
  lv_obj_center(caption);
  lv_obj_remove_flag(caption,LV_OBJ_FLAG_CLICKABLE);
  lv_obj_remove_flag(caption,LV_OBJ_FLAG_SCROLLABLE);
}
} // namespace crowAbout
